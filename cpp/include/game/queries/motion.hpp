#pragma once

#include "ecs/lanes/lanes.hpp"
#include "ecs/simd/float_vec.hpp"
#include "game/components/motion.hpp"
#include "game/resources/time.hpp"

namespace game {

// v += a * dt. List before Integrate so positions use this step's velocity (semi implicit Euler)
struct ApplyAcceleration {
    template <typename S>
    static void operator()(compecs::Lanes<VX, S>& vx, compecs::Lanes<VY, S>& vy,
                           const compecs::Lanes<AX, S>& ax, const compecs::Lanes<AY, S>& ay,
                           const Time& time) {
        const auto dt = compecs::FloatVec<S>::splat(time.dt);
        vx += ax * dt;
        vy += ay * dt;
    }
};

// p += v * dt
struct Integrate {
    template <typename S>
    static void operator()(compecs::Lanes<X, S>& x, compecs::Lanes<Y, S>& y,
                           const compecs::Lanes<VX, S>& vx, const compecs::Lanes<VY, S>& vy,
                           const Time& time) {
        const auto dt = compecs::FloatVec<S>::splat(time.dt);
        x += vx * dt;
        y += vy * dt;
    }
};

}  // namespace game
