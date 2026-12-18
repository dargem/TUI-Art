#pragma once

#include <chrono>

#include "utils/logger.hpp"

namespace setup {
// Log level of the program
inline constexpr utils::LogLevel APP_LOG_LEVEL = utils::LogLevel::DEBUG;
// Default log file of the program
inline constexpr std::string_view LOG_LOCATION{"log.txt"};
// Concrete logger object using the preset
using AppLogger = utils::Logger<APP_LOG_LEVEL>;

// Frames per second the game loop aims for
inline constexpr int TARGET_FPS = 10;
// Wall clock time one frame is given
inline constexpr std::chrono::nanoseconds FRAME_DURATION{1'000'000'000 / TARGET_FPS};
// Longest step the simulation takes in one frame, so a stall (e.g. a suspended terminal) doesn't
// fling everything across the screen when it resumes
inline constexpr float MAX_STEP_SECONDS = 0.1f;
}  // namespace setup
