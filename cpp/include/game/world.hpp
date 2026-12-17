#pragma once

#include "ecs/manager/manager.hpp"
#include "ecs/utils/packs.hpp"

namespace game {

// Responsible for configuration of the world which is executed
using World = compecs::Manager<compecs::TypePack<>,   // Tables
                               compecs::TypePack<>,   // Queries
                               compecs::TypePack<>>;  // Resources
}  // namespace game