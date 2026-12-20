#include "tui/terminal_status.hpp"

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <format>
#include <stdexcept>

#if defined(__linux__) || defined(__unix__)
// linux or unix like machine
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

#elif defined(_WIN32) || defined(_WIN64)
// windows machine
#include "windows.h"

#endif

using utils::ID;

namespace tui {

TerminalDimensionToken TerminalStatus::add_dimension_listener(
    TerminalDimensionListener* new_listener) {
    ID id = listeners.push_back(new_listener);
    return TerminalDimensionToken{*this, id};
}

void TerminalStatus::remove_dimension_listener(ID discarded_id) { listeners.erase(discarded_id); }

TerminalDimension TerminalStatus::publish_terminal_size() {
    TerminalDimension terminal_dimension{get_terminal_dimension()};
    // iterate over the underlying sparse vector array
    for (TerminalDimensionListener* listener : listeners.get_data()) {
        listener->receive_terminal_size(terminal_dimension);
    }

    return terminal_dimension;
}

size_t TerminalStatus::get_number_listeners() const { return listeners.size(); }

TerminalDimension TerminalStatus::query_terminal_size() { return get_terminal_dimension(); }

// Checks the current size of the terminal
TerminalDimension TerminalStatus::get_terminal_dimension() {
#if defined(__linux__) || defined(__unix__)
    struct winsize dimension;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &dimension) == -1) {
        throw std::runtime_error(std::format(
            "Failed ioctl querying for terminal size (errno {}: {})", errno, std::strerror(errno)));
    }
    return {dimension.ws_col, dimension.ws_row};
#elif defined(_WIN32) || defined(_WIN64)
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi)) {
        const DWORD error = GetLastError();
        throw std::runtime_error(
            std::format("Failed querying console screen size (GetLastError {})", error));
    }

    int columns = csbi.srWindow.Right - csbi.srWindow.Left + 1;
    int rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
    return TerminalDimension{columns, rows};

#else  // not supported systems
#error \
    "unsupported operating system, detected to not be linux or windows so the program is unable to query size of the terminal"

#endif
}

}  // namespace tui