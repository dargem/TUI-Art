#pragma once

#include "core/types.hpp"
#include "ecs/components/component.hpp"

namespace game {

// A single character drawn at an entity's position. Only sets the foreground, the background
// already on the surface shows through, so glyphs layer over whatever was drawn before them
struct Glyph : compecs::ComponentTag {
    char character{' '};
    types::RGB colour{};
    bool bold{false};
};

}  // namespace game
