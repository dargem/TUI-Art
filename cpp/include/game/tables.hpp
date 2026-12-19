#pragma once

#include "ecs/archetype/archetype.hpp"
#include "game/components/dot.hpp"
#include "game/components/motion.hpp"

namespace game {

// A dot moving at a constant velocity, e.g. a star or a dust mote
using DriftingDotTable = compecs::ArchetypeTable<X, Y, VX, VY, Dot>;

}  // namespace game
