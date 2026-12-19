#pragma once

#include "core/types.hpp"
#include "ecs/components/component.hpp"

namespace game {

// A single pixel drawn at an entity's position, overwriting whatever was drawn there before it.
// A stand in until entities are rasterized sprites
struct Dot : compecs::ComponentTag {
    types::RGB colour{};
};

}  // namespace game
