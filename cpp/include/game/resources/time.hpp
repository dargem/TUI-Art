#pragma once

#include <cstdint>

namespace game {

// Simulation clock handed to queries as a resource. The game loop advances it once before each
// execute, so dt is the time that execute covers
struct Time {
    // Seconds covered by the current step
    float dt{};
    // Seconds simulated since the start. Double so it keeps precision over long runs
    double elapsed{};
    // Steps advanced so far, including the current one
    uint64_t frame{};

    void advance(float seconds) {
        dt = seconds;
        elapsed += seconds;
        ++frame;
    }
};

}  // namespace game
