#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "core/surface.hpp"
#include "core/types.hpp"
#include "game/components/dot.hpp"
#include "game/components/motion.hpp"
#include "game/resources/render_target.hpp"

namespace game {

// Colour every frame starts from. main also sets the terminal's default background to this, so the
// padding around the cell grid shows the same colour
inline constexpr types::RGB BACKDROP{{0, 0, 0}};

// Fills the surface with the backdrop. Resource only, so it runs once per execute, before every
// query that takes components
struct ClearSurface {
    void operator()(RenderTarget& target) const {
        std::ranges::fill(target.surface.getView(), BACKDROP);
    }
};

// Draws each dot at its position relative to the camera (screen = world - camera), skipping any
// off screen. Positions and the camera are in pixels. No depth ordering yet, later dots in a table
// overwrite earlier ones
struct Render {
    void operator()(const X& x, const Y& y, const Dot& dot, const types::Camera& camera,
                    RenderTarget& target) const {
        types::PixelSurface& surface = target.surface;

        const int64_t screenX = static_cast<int64_t>(std::floor(static_cast<float>(x))) - camera.x;
        const int64_t screenY = static_cast<int64_t>(std::floor(static_cast<float>(y))) - camera.y;
        if (screenX < 0 || screenY < 0 || screenX >= static_cast<int64_t>(surface.width) ||
            screenY >= static_cast<int64_t>(surface.height)) {
            return;
        }

        surface.writeElement(dot.colour, {static_cast<std::size_t>(screenX),
                                          static_cast<std::size_t>(screenY)});
    }
};

}  // namespace game
