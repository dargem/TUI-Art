#include "tui/ansi/ansi_printer.hpp"

#include <cassert>
#include <cstddef>
#include <iostream>
#include <string_view>

#include "tui/ansi/ansi_constants.hpp"
#include "tui/terminal_status.hpp"
#include "utils/logger.hpp"

namespace tui::ansi {

using types::Cell;
using types::GridLocation;
using types::RGB;

Printer::Printer(TerminalStatus& terminal_status) :
        dimension_subscription_token{terminal_status.add_dimension_listener(this)},
        current_terminal_dimension{terminal_status.query_terminal_size()} {
    // centre the cursor to a known position as its at an
    // unknown position at the start of the application
    // do an unchecked move
    move_to<false>(GridLocation{0, 0});

    // resets the colour to something known
    reset_colour();
}

void Printer::receive_terminal_size(TerminalDimension terminal_dimension) {
    current_terminal_dimension = terminal_dimension;
}

void Printer::print_cell(const Cell cell, GridLocation insertion_location) {
    move_to(insertion_location);

    const RGB top{cell.style.fg};
    const RGB bottom{cell.style.bg};

    if (top == bottom) {
        // One colour fills the cell, so a space (background) or a full block (foreground) does it.
        // Pick whichever has the colour loaded already to skip a colour escape
        if (loaded_bg_rgb != top && loaded_fg_rgb == top) {
            std::cout << FULL_BLOCK;
        } else {
            load_background(top);
            std::cout << ' ';
        }
    } else {
        load_foreground(top);
        load_background(bottom);
        std::cout << UPPER_HALF_BLOCK;
    }

    // printing a character moves the cursor one to the right
    cursor_location.x += 1;
}

void Printer::load_foreground(const RGB rgb) {
    if (loaded_fg_rgb == rgb) {
        return;
    }
    std::cout << SET_FOREGROUND_RGB << (int)rgb.r << ";" << (int)rgb.g << ";" << (int)rgb.b << "m";
    loaded_fg_rgb = rgb;
}

void Printer::load_background(const RGB rgb) {
    if (loaded_bg_rgb == rgb) {
        return;
    }
    std::cout << SET_BACKGROUND_RGB << (int)rgb.r << ";" << (int)rgb.g << ";" << (int)rgb.b << "m";
    loaded_bg_rgb = rgb;
}

void Printer::insert_cell_right_shift(const Cell cell, const GridLocation insert_location) {
    move_to(insert_location);
    std::cout << INSERT_SPACE;
    print_cell(cell, insert_location);
}

// Delete 1 character at cursor (shifts same left)
void Printer::remove_cell_left_shift(const GridLocation delete_location) {
    move_to(delete_location);
    std::cout << REMOVE_CELL;
}

// Y values are "inverted" when it comes to ANSI escape codes
// A y value of 0 is going to be at the top not at the bottom
// Rendering obviously expects 0, 0 to be at the bottom left though
// So this must be inverted. ANSI columns are also one based but input
// x is 0 based, so needs an offset by one
template <bool checked>
void Printer::move_to(const GridLocation destination) {
    // option of an unchecked move for setup
    if constexpr (checked) {
        // check if a movmement is actually needed, if the cursors in
        // the right position already then it can just be skipped
        if (cursor_location == destination) {
            return;
        }
    }

    size_t surface_height{current_terminal_dimension.char_height};

    assert(surface_height > destination.y && "surface height must be larger than y pos to move to");
    std::cout << "\033[" << surface_height - destination.y << ";" << destination.x + 1 << "H";
    cursor_location = destination;
}

void Printer::row_shift_down(size_t shifts) {
    move_to({0, current_terminal_dimension.char_height - 1});
    for (size_t i{}; i < shifts; ++i) {
        std::cout << INSERT_LINE;
    }
}

// Resets the printers colour, rewriting last colour to null to guarantee
// the printer will always output the change colour ansi for the next one
void Printer::reset_colour() {
    std::cout << SET_FOREGROUND_RGB << (int)FG_COLOUR_DEFAULT.r << ";" << (int)FG_COLOUR_DEFAULT.g
              << ";" << (int)FG_COLOUR_DEFAULT.b << "m";
    loaded_fg_rgb = FG_COLOUR_DEFAULT;  // set to a known colour

    std::cout << SET_BACKGROUND_RGB << (int)BG_COLOUR_DEFAULT.r << ";" << (int)BG_COLOUR_DEFAULT.g
              << ";" << (int)BG_COLOUR_DEFAULT.b << "m";
    loaded_bg_rgb = BG_COLOUR_DEFAULT;  // set to a known colour
}

void Printer::print_debug_cell() {
    Cell cell;
    cell.style.fg = RGB{{255, 255, 255}};
    cell.style.bg = RGB{{0, 0, 1}};
    print_cell(cell, DEBUG_LOCATION);
}

}  // namespace tui::ansi