#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

#include "core/types.hpp"
#include "tui/terminal_status.hpp"

namespace tui::ansi {
// A printer used to print objects to screen
// This is a singleton as only one terminal will be in use
// and to prevent misuse with multiple printers
class Printer : TerminalDimensionListener {
   public:
    Printer(TerminalStatus&);

    // Prints a cell at the GridLocation inputted as its two pixels: an upper half block with the
    // foreground as the top pixel and the background as the bottom one
    void print_cell(const types::Cell cell, types::GridLocation print_location);

    // Inserts a cell at the GridLocation, shifts same line cells right by one
    void insert_cell_right_shift(const types::Cell cell, types::GridLocation insert_location);

    // Deletes 1 cell at the cell_location,
    // this shifts same line cells left by one
    void remove_cell_left_shift(types::GridLocation delete_location);

    // Shift down the whole display by shift rows
    void row_shift_down(size_t shifts);

    // Reset the colour of the cursor
    void reset_colour();

    // Print a debug cell at the bottom left, white over near black
    void print_debug_cell();

    // Receive a new terminal dimension size on update
    void receive_terminal_size(TerminalDimension) override;

   private:
    // Moves the cursor to the grid location
    template <bool checked = true>
    void move_to(types::GridLocation grid_location);

    // Set the colour the next character prints in, outputting nothing if it's already loaded
    void load_foreground(types::RGB rgb);
    void load_background(types::RGB rgb);

    types::GridLocation cursor_location;

    // Holds the last colour the terminal has printed
    // Is updated when the terminal has printed something new
    types::RGB loaded_fg_rgb;
    types::RGB loaded_bg_rgb;

    TerminalDimensionToken dimension_subscription_token;
    TerminalDimension current_terminal_dimension;

    constexpr static types::RGB FG_COLOUR_DEFAULT{255, 255, 255};
    constexpr static types::RGB BG_COLOUR_DEFAULT{0, 0, 0};
    constexpr static types::GridLocation DEBUG_LOCATION{0, 0};
};

};  // namespace tui::ansi