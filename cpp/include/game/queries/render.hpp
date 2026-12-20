#pragma once

#include <algorithm>

#include "core/surface.hpp"
#include "core/types.hpp"
#include "game/resources/render_target.hpp"

namespace game {

// Colour every frame starts from. main also sets the terminal's default background to this, so the
// padding around the cell grid shows the same colour
inline constexpr types::RGB BACKDROP{{0, 0, 0}};

// Fills the surface with the backdrop. Resource only, so it runs once per execute, before every
// query that takes components
struct ClearSurface {
    void operator()(RenderTarget& target) const {
        std::ranges::fill(target.surface.get_view(), BACKDROP);
    }
};

}  // namespace game
