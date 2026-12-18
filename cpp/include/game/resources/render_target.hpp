#pragma once

#include <cassert>

#include "core/surface.hpp"

namespace game {

// The surface render queries draw to this frame. The manager holds resources by reference for its
// whole life, but the backend wants its draw surface fetched fresh each frame (after the terminal
// size is published), so the game loop points this at backend.getDrawSurface() before executing
struct RenderTarget {
    types::CellSurface* surface{};

    [[nodiscard]] types::CellSurface& get() const {
        assert(surface && "RenderTarget used before being pointed at a surface this frame");
        return *surface;
    }
};

}  // namespace game
