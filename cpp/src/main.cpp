#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <format>
#include <thread>

#include "core/surface.hpp"
#include "core/types.hpp"
#include "game/queries/render.hpp"
#include "game/resources/render_target.hpp"
#include "game/resources/time.hpp"
#include "game/world.hpp"
#include "setup/app_context.hpp"
#include "setup/configs.hpp"
#include "tui/ansi/ansi_constants.hpp"
#include "tui/backend.hpp"

using setup::AppLogger;
using tui::TerminalBackend;
using tui::TerminalDimension;
using tui::ansi::CLEAR_SCREEN;
using tui::ansi::HIDE_CURSOR;
using tui::ansi::RESET_COLOUR;
using tui::ansi::RESET_DEFAULT_BACKGROUND;
using tui::ansi::SET_DEFAULT_BACKGROUND;
using tui::ansi::SHOW_CURSOR;
using tui::ansi::STRING_TERMINATOR;
using utils::LogLevel;

std::atomic<bool> running{true};

void signal_handler(int) {
    // has received a signal interrupt (ctrl C)
    running = false;
}

int main() {
    using Clock = std::chrono::steady_clock;

    // 1. Setup
    std::signal(SIGINT, signal_handler);

    AppContext app_context;
    TerminalBackend backend(app_context);
    AppLogger& logger = app_context.get_logger();
    logger.log<LogLevel::INFO>("Program starting up");

    // Resources the world's queries are given, the world only holds references to them. The render
    // target is a pixel per cell across and PIXEL_ROWS_PER_CELL per cell down
    const TerminalDimension start_size = app_context.get_terminal_status().query_terminal_size();
    game::Time time;
    types::Camera camera{0, 0};
    game::RenderTarget render_target{types::PixelSurface{
        start_size.char_width, start_size.char_height * types::PIXEL_ROWS_PER_CELL}};
    game::World world(time, camera, render_target);

    // Match the terminal's default background to the backdrop, so the padding around the cell
    // grid (leftover pixels no cell covers) blends in instead of showing as a border
    std::cout << std::format("{}rgb:{:02x}/{:02x}/{:02x}{}", SET_DEFAULT_BACKGROUND,
                             game::BACKDROP.r, game::BACKDROP.g, game::BACKDROP.b,
                             STRING_TERMINATOR);
    std::cout << CLEAR_SCREEN;
    std::cout << HIDE_CURSOR;

    // Game Loop
    logger.log<LogLevel::INFO>("Starting game loop");
    Clock::time_point last_frame = Clock::now();
    while (running) {
        const Clock::time_point frame_start = Clock::now();
        const float elapsed = std::chrono::duration<float>(frame_start - last_frame).count();
        last_frame = frame_start;
        time.advance(std::min(elapsed, setup::MAX_STEP_SECONDS));

        // Size the canvas to the terminal before drawing, the backend presents at this size too
        const TerminalDimension size = app_context.get_terminal_status().publish_terminal_size();
        render_target.resize(size.char_width, size.char_height * types::PIXEL_ROWS_PER_CELL);

        // Update + render
        world.execute();

        // Present
        backend.present(render_target.surface, camera);

        logger.log<LogLevel::DEBUG>(std::format(
            "Frame {} took {:.2f}ms", time.frame,
            std::chrono::duration<float, std::milli>(Clock::now() - frame_start).count()));

        std::this_thread::sleep_until(frame_start + setup::FRAME_DURATION);
    }

    // user has done a signal interrupt so main loop exited gracefully
    std::cout << SHOW_CURSOR << RESET_COLOUR << RESET_DEFAULT_BACKGROUND << CLEAR_SCREEN
              << std::endl;
    return 0;
}
