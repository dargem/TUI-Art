#pragma once

#include "ecs/archetype/archetype.hpp"
#include "game/components/glyph.hpp"
#include "game/components/motion.hpp"

namespace game {

// A glyph moving at a constant velocity, e.g. a star or a dust mote
using DriftingGlyphTable = compecs::ArchetypeTable<X, Y, VX, VY, Glyph>;

}  // namespace game
