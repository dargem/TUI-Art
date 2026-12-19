#pragma once

#include <cstddef>

#include "core/surface.hpp"

namespace game {

// The pixels render queries draw to each frame. The game loop sizes it to the terminal before
// executing the world, then hands the surface to the backend to present
struct RenderTarget {
    types::PixelSurface surface;

    // Makes the surface width by height, wiping it if that's a change. Call before drawing a frame
    void resize(std::size_t width, std::size_t height) {
        if (surface.width != width || surface.height != height) {
            surface = types::PixelSurface(width, height);
        }
    }
};

}  // namespace game
