#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <format>
#include <random>
#include <thread>

#include "core/surface.hpp"
#include "core/types.hpp"
#include "game/components/dot.hpp"
#include "game/components/motion.hpp"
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

void signalHandler(int) {
    // has received a signal interrupt (ctrl C)
    running = false;
}

namespace {

// Demo content until there's procedural generation: stars in three depth bands, the further ones
// dimmer and slower, drifting left and wrapped around the view. Positions are in pixels
void spawnStarfield(game::World& world, const types::PixelSurface& view, uint32_t seed) {
    struct Band {
        types::RGB colour;
        float speed;  // pixels per second
        int count;
    };
    constexpr Band bands[]{
        {{{70, 70, 110}}, 2.0f, 240},
        {{{140, 140, 190}}, 5.0f, 100},
        {{{255, 255, 255}}, 10.0f, 40},
    };

    const float width = static_cast<float>(view.width);
    const float height = static_cast<float>(view.height);

    std::mt19937 rng{seed};
    std::uniform_real_distribution<float> randomX{0.0f, width};
    std::uniform_real_distribution<float> randomY{0.0f, height};
    std::uniform_real_distribution<float> jitter{0.8f, 1.2f};

    for (const Band& band : bands) {
        for (int i{}; i < band.count; ++i) {
            // Mostly leftwards with a slight downward drift
            const float speed = band.speed * jitter(rng);
            (void)world.push_entity(game::X{randomX(rng)}, game::Y{randomY(rng)}, game::VX{-speed},
                                    game::VY{speed * 0.1f},
                                    game::Dot{{}, band.colour});
        }
    }
}

}  // namespace

int main() {
    using Clock = std::chrono::steady_clock;

    // 1. Setup
    std::signal(SIGINT, signalHandler);

    AppContext appContext;
    TerminalBackend backend(appContext);
    AppLogger& logger = appContext.getLogger();
    logger.log<LogLevel::INFO>("Program starting up");

    // Resources the world's queries are given, the world only holds references to them. The render
    // target is a pixel per cell across and PIXEL_ROWS_PER_CELL per cell down
    const TerminalDimension startSize = appContext.getTerminalStatus().queryTerminalSize();
    game::Time time;
    types::Camera camera{0, 0};
    game::RenderTarget renderTarget{types::PixelSurface{
        startSize.charWidth, startSize.charHeight * types::PIXEL_ROWS_PER_CELL}};
    game::World world(time, camera, renderTarget);

    spawnStarfield(world, renderTarget.surface, 1);

    // Match the terminal's default background to the backdrop, so the padding around the cell
    // grid (leftover pixels no cell covers) blends in instead of showing as a border
    std::cout << std::format("{}rgb:{:02x}/{:02x}/{:02x}{}", SET_DEFAULT_BACKGROUND,
                             game::BACKDROP.r, game::BACKDROP.g, game::BACKDROP.b,
                             STRING_TERMINATOR);
    std::cout << CLEAR_SCREEN;
    std::cout << HIDE_CURSOR;

    // Game Loop
    logger.log<LogLevel::INFO>("Starting game loop");
    Clock::time_point lastFrame = Clock::now();
    while (running) {
        const Clock::time_point frameStart = Clock::now();
        const float elapsed = std::chrono::duration<float>(frameStart - lastFrame).count();
        lastFrame = frameStart;
        time.advance(std::min(elapsed, setup::MAX_STEP_SECONDS));

        // Size the canvas to the terminal before drawing, the backend presents at this size too
        const TerminalDimension size = appContext.getTerminalStatus().publishTerminalSize();
        renderTarget.resize(size.charWidth, size.charHeight * types::PIXEL_ROWS_PER_CELL);

        // Update + render
        world.execute();

        // Present
        backend.present(renderTarget.surface, camera);

        logger.log<LogLevel::DEBUG>(std::format(
            "Frame {} took {:.2f}ms", time.frame,
            std::chrono::duration<float, std::milli>(Clock::now() - frameStart).count()));

        std::this_thread::sleep_until(frameStart + setup::FRAME_DURATION);
    }

    // user has done a signal interrupt so main loop exited gracefully
    std::cout << SHOW_CURSOR << RESET_COLOUR << RESET_DEFAULT_BACKGROUND << CLEAR_SCREEN
              << std::endl;
    return 0;
}
