#pragma once

#include "core/types.hpp"
#include "ecs/manager/manager.hpp"
#include "ecs/utils/packs.hpp"
#include "game/queries/motion.hpp"
#include "game/queries/render.hpp"
#include "game/resources/render_target.hpp"
#include "game/resources/time.hpp"
#include "game/tables.hpp"

namespace game {

// Responsible for configuration of the world which is executed. Queries run in the order listed,
// resource only ones first. Construct with the resources in order: World(time, camera, target)
using World = compecs::Manager<
    compecs::TypePack<DriftingGlyphTable>,  // Tables
    compecs::TypePack<ClearSurface,         // Queries
                      ApplyAcceleration, Integrate, WrapToView, Render>,
    compecs::TypePack<Time, types::Camera, RenderTarget>>;  // Resources

}  // namespace game
