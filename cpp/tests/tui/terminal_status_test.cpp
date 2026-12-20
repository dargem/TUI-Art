#include "tui/terminal_status.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>

#include "setup/app_context.hpp"

#if defined(__linux__) || defined(__unix__)
#include <unistd.h>
#elif defined(_WIN32) || defined(_WIN64)
#include <io.h>
#endif

using tui::TerminalDimension;
using tui::TerminalDimensionListener;
using tui::TerminalDimensionToken;
using tui::TerminalStatus;

static bool is_stdout_tty() {
#if defined(__linux__) || defined(__unix__)
    return ::isatty(STDOUT_FILENO);
#elif defined(_WIN32) || defined(_WIN64)
    return ::_isatty(_fileno(stdout));
#else
    return false;
#endif
}

namespace {

struct ExampleTerminalListener : public TerminalDimensionListener {
    void receive_terminal_size(TerminalDimension dimension) override {
        terminal_dimension = dimension;
    }

    std::optional<TerminalDimension> terminal_dimension{std::nullopt};
};

}  // namespace

TEST(TerminalStatus, TerminalDimensionQueryable) {
    if (!is_stdout_tty()) {
        GTEST_SKIP() << "stdout is not a TTY; terminal size query is expected to fail";
    }

    AppContext app_context;
    TerminalStatus& terminal_status{app_context.get_terminal_status()};

    EXPECT_NO_THROW(std::ignore = terminal_status.query_terminal_size())
        << "Querying terminal dimension throws an error";
}

TEST(TerminalStatus, StatusAcceptsAndRemovesSubscribers) {
    if (!is_stdout_tty()) {
        GTEST_SKIP() << "stdout is not a TTY; terminal size query is expected to fail";
    }

    AppContext app_context;
    TerminalStatus& terminal_status{app_context.get_terminal_status()};
    // may not start at 0 due to printer subbing at startup of appcontext
    const size_t starting_listeners{terminal_status.get_number_listeners()};

    // add a listener
    ExampleTerminalListener listener;

    {
        TerminalDimensionToken token{terminal_status.add_dimension_listener(&listener)};
        EXPECT_TRUE(terminal_status.get_number_listeners() == (starting_listeners + 1))
            << "Terminal status should gain exactly one listener after adding just one";

    }  // token gets destroyed, unsubscribing it fom listeners
    EXPECT_TRUE(terminal_status.get_number_listeners() == starting_listeners)
        << "Terminal status should have original number of listeners after deleting access token";
}

TEST(TerminalStatus, StatusUpdatesOnlySubscribers) {
    if (!is_stdout_tty()) {
        GTEST_SKIP() << "stdout is not a TTY; terminal size query is expected to fail";
    }

    AppContext app_context;
    TerminalStatus& terminal_status{app_context.get_terminal_status()};
    ExampleTerminalListener listener;
    {
        TerminalDimensionToken token{terminal_status.add_dimension_listener(&listener)};
        EXPECT_FALSE(listener.terminal_dimension.has_value())
            << "Listener should start with no value";

        // check updates work
        terminal_status.publish_terminal_size();  // should update listener with a terminal size
        EXPECT_TRUE(listener.terminal_dimension.has_value()) << "Listener should have a value";

        // check unsubscribing stops updates, remove the listeners value
        listener.terminal_dimension.reset();
    }  // tokens lifetime ends
    terminal_status.publish_terminal_size();
    EXPECT_FALSE(listener.terminal_dimension.has_value())
        << "Listener shouldn't be updated after unsubscribing";
}

TEST(TerminalStatus, TerminalDimensionSizesLogical) {
    // throw out if its doing some illogically large sizes for some reasons
    constexpr static size_t MAX_WIDTH{1000};
    constexpr static size_t MAX_HEIGHT{1000};

    if (!is_stdout_tty()) {
        GTEST_SKIP() << "stdout is not a TTY; terminal size query is expected to fail";
    }

    AppContext app_context;
    TerminalStatus& terminal_status{app_context.get_terminal_status()};

    TerminalDimension terminal_dimension{terminal_status.query_terminal_size()};
    EXPECT_LT(terminal_dimension.char_width, MAX_WIDTH);
    EXPECT_LT(terminal_dimension.char_height, MAX_HEIGHT);
}