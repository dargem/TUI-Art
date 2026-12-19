#pragma once

#include <cmath>
#include <cstddef>

#include "core/types.hpp"
#include "ecs/lanes/lanes.hpp"
#include "ecs/simd/float_vec.hpp"
#include "game/components/motion.hpp"
#include "game/resources/render_target.hpp"
#include "game/resources/time.hpp"

namespace game {

// v += a * dt. List before Integrate so positions use this step's velocity (semi implicit Euler)
struct ApplyAcceleration {
    template <typename S>
    static void execute(compecs::Lanes<VX, S>& vx, compecs::Lanes<VY, S>& vy,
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
    static void execute(compecs::Lanes<X, S>& x, compecs::Lanes<Y, S>& y,
                        const compecs::Lanes<VX, S>& vx, const compecs::Lanes<VY, S>& vy,
                        const Time& time) {
        const auto dt = compecs::FloatVec<S>::splat(time.dt);
        x += vx * dt;
        y += vy * dt;
    }
};

// Wraps positions that leave the camera's view back around to the other side, so a fixed set of
// entities can drift forever. A stand in until there's spawning and despawning around the camera
struct WrapToView {
    void operator()(X& x, Y& y, const types::Camera& camera, const RenderTarget& target) const {
        const types::PixelSurface& surface = target.surface;
        x = X{wrap(x, camera.x, surface.width)};
        y = Y{wrap(y, camera.y, surface.height)};
    }

   private:
    // value wrapped into [origin, origin + extent)
    static float wrap(float value, int origin, std::size_t extent) {
        if (extent == 0) {
            return value;
        }
        const float size = static_cast<float>(extent);
        const float local = value - static_cast<float>(origin);
        return static_cast<float>(origin) + (local - size * std::floor(local / size));
    }
};

}  // namespace game
