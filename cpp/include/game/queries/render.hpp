#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "core/surface.hpp"
#include "core/types.hpp"
#include "game/components/glyph.hpp"
#include "game/components/motion.hpp"
#include "game/resources/render_target.hpp"

namespace game {

// Background every frame starts from. main also sets the terminal's default background to this,
// so cells kitty treats as default and the padding around the grid all show the same colour
inline constexpr types::RGB BACKDROP{{0, 0, 0}};

// Fills the surface with the backdrop. Resource only, so it runs once per execute, before every
// query that takes components
struct ClearSurface {
    void operator()(RenderTarget& target) const {
        types::Cell backdrop{};
        backdrop.style.bg = BACKDROP;
        std::ranges::fill(target.get().getView(), backdrop);
    }
};

// Draws each glyph at its position relative to the camera (screen = world - camera), skipping any
// off screen. No depth ordering yet, later glyphs in a table overwrite earlier ones
struct Render {
    void operator()(const X& x, const Y& y, const Glyph& glyph, const types::Camera& camera,
                    RenderTarget& target) const {
        types::CellSurface& surface = target.get();

        const int64_t screenX = static_cast<int64_t>(std::floor(static_cast<float>(x))) - camera.x;
        const int64_t screenY = static_cast<int64_t>(std::floor(static_cast<float>(y))) - camera.y;
        if (screenX < 0 || screenY < 0 || screenX >= static_cast<int64_t>(surface.width) ||
            screenY >= static_cast<int64_t>(surface.height)) {
            return;
        }

        const types::GridLocation location{static_cast<std::size_t>(screenX),
                                           static_cast<std::size_t>(screenY)};
        types::Cell cell = surface.getElement(location);
        cell.character = glyph.character;
        cell.style.fg = glyph.colour;
        cell.style.bold = glyph.bold;
        surface.writeElement(cell, location);
    }
};

}  // namespace game
