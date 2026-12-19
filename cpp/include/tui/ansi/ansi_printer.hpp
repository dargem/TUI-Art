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
    void printCell(const types::Cell cell, types::GridLocation printLocation);

    // Inserts a cell at the GridLocation, shifts same line cells right by one
    void insertCellRightShift(const types::Cell cell, types::GridLocation insertLocation);

    // Deletes 1 cell at the cellLocation,
    // this shifts same line cells left by one
    void removeCellLeftShift(types::GridLocation deleteLocation);

    // Shift down the whole display by shift rows
    void rowShiftDown(size_t shifts);

    // Reset the colour of the cursor
    void resetColour();

    // Print a debug cell at the bottom left, white over near black
    void printDebugCell();

    // Receive a new terminal dimension size on update
    void receiveTerminalSize(TerminalDimension) override;

   private:
    // Moves the cursor to the grid location
    template <bool checked = true>
    void moveTo(types::GridLocation gridLocation);

    // Set the colour the next character prints in, outputting nothing if it's already loaded
    void loadForeground(types::RGB rgb);
    void loadBackground(types::RGB rgb);

    types::GridLocation cursorLocation;

    // Holds the last colour the terminal has printed
    // Is updated when the terminal has printed something new
    types::RGB loadedFgRGB;
    types::RGB loadedBgRGB;

    TerminalDimensionToken dimensionSubscriptionToken;
    TerminalDimension currentTerminalDimension;

    constexpr static types::RGB FG_COLOUR_DEFAULT{255, 255, 255};
    constexpr static types::RGB BG_COLOUR_DEFAULT{0, 0, 0};
    constexpr static types::GridLocation DEBUG_LOCATION{0, 0};
};

};  // namespace tui::ansi