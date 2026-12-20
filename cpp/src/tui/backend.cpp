#include "tui/backend.hpp"

#include <cstddef>
#include <format>
#include <iostream>
#include <utility>

#include "tui/ansi/ansi_printer.hpp"
#include "utils/logger.hpp"

namespace tui {

using ansi::Printer;
using types::Camera;
using types::Cell;
using types::CellSurface;
using types::PIXEL_ROWS_PER_CELL;
using types::PixelSurface;
using utils::LogLevel;

namespace {
// Blank cells covering the terminal
CellSurface cells_for(const TerminalDimension dimension) {
    return CellSurface{dimension.char_width, dimension.char_height};
}
}  // namespace

TerminalBackend::TerminalBackend(AppContext& context) :
        logger{context.get_logger()},
        dimension_subscription_token{context.get_terminal_status().add_dimension_listener(this)},
        front_buffer{cells_for(context.get_terminal_status().query_terminal_size())},
        back_buffer{front_buffer.width, front_buffer.height},
        front_buffer_camera{0, 0},
        printer{context.get_printer()} {}

// Presents the back buffer through overwriting the front buffer
// Swaps the back buffer to the front.
// The back_buffer_camera allows for optimisation as it indicates
// the new back buffer is a partial translation of the front buffer.
// The front buffer can then be translated that amount before diffing,
// this minimizes the amount of rewriting required improving speeds.
// Back buffer and front buffer are not necessarily the same size if the users
// terminal has resized, so checking for this is required as a special print case
// Cameras are in pixels. Rows only shift by whole cells, so a rise that isn't a whole number of
// cells doesn't shift at all and is left to the diffing, which is correct for any shift just slower
void TerminalBackend::present(const PixelSurface& canvas, const Camera back_buffer_camera) {
    // abort if the new camera is not equal or above the last in height
    assert(back_buffer_camera.y >= front_buffer_camera.y &&
           "Downwards camera movement not supported currently");

    types::pack_half_blocks(canvas, back_buffer);

    const size_t pixel_rise{static_cast<size_t>(back_buffer_camera.y - front_buffer_camera.y)};
    const size_t cell_rise{pixel_rise % PIXEL_ROWS_PER_CELL == 0 ? pixel_rise / PIXEL_ROWS_PER_CELL
                                                                : 0};
    assert(back_buffer.height > cell_rise);
    // assert(back_buffer.width > (back_buffer_camera.x - front_buffer_camera.x));

    logger.log<LogLevel::INFO>("Started rendering back buffer");

    // if the terminal gets resized it should just reprint the whole screen without dif checks as
    // current state can get messed up by resizes so there's no point in diffing
    if (!back_buffer.same_size(front_buffer)) {
        logger.log<LogLevel::INFO>("Screen resize detected, doing a diffless screen reprint");
        logger.log<LogLevel::DEBUG>(std::format("Backbuffer has width and height of {},{}",
                                                back_buffer.width, back_buffer.height));
        logger.log<LogLevel::DEBUG>(std::format("front_buffer has width and height of {},{}",
                                                front_buffer.width, front_buffer.height));

        for (size_t y{}; y < back_buffer.height; ++y) {
            for (size_t x{}; x < back_buffer.width; ++x) {
                Cell cell = back_buffer.get_element({x, y});
                logger.log<LogLevel::TRACE>(std::format("Printing cell at x: {}, y: {}", x, y));
                printer.print_cell(cell, {x, y});
            }
        }
        cleanup_presentation(back_buffer_camera);
        return;
    }

    const size_t y_increase{cell_rise};

    if (y_increase != 0) {
        logger.log<LogLevel::INFO>(std::format(
            "Different camera locs, back buffer cam at {},{} and front buffer cam at {},{}",
            back_buffer_camera.x, back_buffer_camera.y, front_buffer_camera.x, front_buffer_camera.y));
    }

    // row shift down one, this leads the top row empty
    // then print out without dif checks and this row is empty
    // lie to the printer and tell it to print to the top row here using the correct tiles
    // then shift down that top row again if necessary
    for (size_t i{}; i < y_increase && i < back_buffer.height; ++i) {
        const size_t top_row{back_buffer.height - 1};
        const size_t actual_y{back_buffer.height - (std::min(y_increase, back_buffer.height) - i)};

        printer.row_shift_down(1);

        for (size_t x{}; x < back_buffer.width; ++x) {
            const Cell new_cell = back_buffer.get_element({x, actual_y});
            printer.print_cell(new_cell, {x, top_row});
        }
    }

    // After the shift has been noted and overwritten, diffing behaviour can be implemented
    // It starts iterating after what has already been printed from the back buffer (top y_increase
    // rows) to avoid needless diffing logic
    const size_t diff_height{back_buffer.height - y_increase};
    int x_change{back_buffer_camera.x - front_buffer_camera.x};

    for (size_t y{}; y < diff_height; ++y) {
        // Printing when the camera has moved left
        if (x_change < 0) {
            // shift this to the left by removing x_change tiles from left
            for (size_t i{}; i < std::abs(x_change); ++i) {
                printer.remove_cell_left_shift({0, y});
            }

            // diff everything < back_buffer.width - |x_change| considering the translation
            for (size_t x{}; x < back_buffer.width - std::abs(x_change); ++x) {
                Cell old_cell = front_buffer.get_element({x + std::abs(x_change), y + y_increase});
                Cell new_cell = back_buffer.get_element({x, y});

                if (old_cell != new_cell) {
                    printer.print_cell(new_cell, {x, y});
                }
            }

            for (size_t x{back_buffer.width - std::abs(x_change)}; x < back_buffer.width; ++x) {
                // print this part diffless
                const Cell new_cell = back_buffer.get_element({x, y});
                printer.print_cell(new_cell, {x, y});
            }
            continue;
        }

        // printing when the cameras moved right
        if (x_change > 0) {
            // Insert the first first tiles without dif checking, these shift the whole line right
            for (size_t x{}; x < x_change; ++x) {
                const Cell new_cell = back_buffer.get_element({x, y});
                printer.insert_cell_right_shift(new_cell, {x, y});
            }

            // diff everything < back_buffer.width considering the translated start position when
            // taking from the front buffer
            for (size_t x{x_change}; x < back_buffer.width; ++x) {
                Cell old_cell =
                    front_buffer.get_element({static_cast<size_t>(x - x_change), y + y_increase});
                Cell new_cell = back_buffer.get_element({x, y});

                if (old_cell != new_cell) {
                    printer.print_cell(new_cell, {x, y});
                }
            }

            continue;
        }

        // default behaviour no camera move
        for (size_t x{}; x < back_buffer.width; ++x) {
            // optimize this later this code is buggish right now

            if (x_change > 0) {
                return;
            }

            const Cell new_cell = back_buffer.get_element({x, y});
            // Includes the translation from the front buffer as its been shifted down by y_increase
            // So the old front buffer at y = 1 with a shift of 1 goes down to y = 0,
            // so compare back_buffer with front_buffer + y_increase
            const Cell old_cell = front_buffer.get_element({x, y + y_increase});

            if (new_cell != old_cell) {
                // Print the cell, noting the cursor will advance by one automatically
                printer.print_cell(new_cell, {x, y});
            }
        }
    }

    cleanup_presentation(back_buffer_camera);
}

void TerminalBackend::cleanup_presentation(const Camera back_buffer_camera) {
    std::cout.flush();

    // Swap buffers. The back buffer needs no clear, packing overwrites it all
    std::swap(front_buffer, back_buffer);
    front_buffer_camera = back_buffer_camera;
}

void TerminalBackend::receive_terminal_size(TerminalDimension dimension) {
    // Sizes are published every frame, so only reallocate on a change. Checked against the back
    // buffer as after a resize the swap leaves it the old size, which then gets replaced next frame.
    // Its contents don't matter, present packs over all of it
    if (back_buffer.width != dimension.char_width || back_buffer.height != dimension.char_height) {
        back_buffer = cells_for(dimension);
    }
}

}  // namespace tui
