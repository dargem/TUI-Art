#pragma once

#include <string_view>

namespace tui::ansi {

// ---------------------------------------------
// COLOURS

// Resets the colour of the next output
constexpr std::string_view RESET_COLOUR{"\033[0m"};

// Use before sending RGB of foreground colour
constexpr std::string_view SET_FOREGROUND_RGB{"\033[38;2;"};

// Use before sending RGB of background colour
constexpr std::string_view SET_BACKGROUND_RGB{"\033[48;2;"};

// Use before sending a colour spec (e.g. rgb:rr/gg/bb) and STRING_TERMINATOR to change the
// terminal's default background. Unlike SET_BACKGROUND_RGB this also paints the padding around
// the cell grid, which no cell can reach
constexpr std::string_view SET_DEFAULT_BACKGROUND{"\033]11;"};

// Restores the terminal's default background to the user's configured one
constexpr std::string_view RESET_DEFAULT_BACKGROUND{"\033]111\033\\"};

// Ends an OSC sequence
constexpr std::string_view STRING_TERMINATOR{"\033\\"};
// ---------------------------------------------
// CURSOR

// Moves the cursor to home
constexpr std::string_view GO_HOME{"\033[H"};

// Hides the cursor
constexpr std::string_view HIDE_CURSOR{"\u001b[?25l"};

// Shows the cursor
constexpr std::string_view SHOW_CURSOR{"\u001b[?25h"};
// ---------------------------------------------
// BLOCKS (UTF-8 bytes, a narrow literal's encoding of \u isn't guaranteed)

// Upper half block, the foreground colours the top half of the cell and the background the bottom
constexpr std::string_view UPPER_HALF_BLOCK{"\xE2\x96\x80"};

// Full block, the foreground colours the whole cell
constexpr std::string_view FULL_BLOCK{"\xE2\x96\x88"};
// ---------------------------------------------
// OTHERS

// Clears the whole screen
constexpr std::string_view CLEAR_SCREEN{"\033[2J"};

// Removes the cell, shifts everything on the same line left by one
// in order to fill the gap by the removal, not like a space overwrite
constexpr std::string_view REMOVE_CELL{"\x1b[P"};

// Creates a cell of space, shifting everything on the same line left by one
// NOTE DOES NOT ADVANCE THE CURSOR
constexpr std::string_view INSERT_SPACE{"\x1b[@"};

// Inserts a blank line, moving everything down a line
constexpr std::string_view INSERT_LINE{"\u001b[L"};
};  // namespace tui::ansi