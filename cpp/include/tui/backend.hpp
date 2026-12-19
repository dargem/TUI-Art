#pragma once

#include <cstddef>
#include <iostream>

#include "core/surface.hpp"
#include "core/types.hpp"
#include "setup/app_context.hpp"
#include "setup/configs.hpp"
#include "tui/ansi/ansi_printer.hpp"
#include "tui/terminal_status.hpp"

namespace tui {

class TerminalBackend : TerminalDimensionListener {
   public:
    TerminalBackend(AppContext& context);

    // gets the draw surface, pixels the terminal's width and PIXEL_ROWS_PER_CELL times its height
    [[nodiscard]] types::PixelSurface& getDrawSurface();

    // renders the draw surface, packing it into the back buffer's cells first
    // backBufferCamera is the camera (in pixels) that was used in drawing it
    // after presenting a new draw surface should be retrieved for use
    void present(const types::Camera backBufferCamera);

    void receiveTerminalSize(TerminalDimension dimension) override;

   private:
    // Should be called when presentation ends
    void cleanupPresentation(types::Camera backBufferCamera);

    // logger
    setup::AppLogger& logger;

    // subscription for receiving terminal dimensions
    TerminalDimensionToken dimensionSubscriptionToken;

    // current size of the terminal
    TerminalDimension currentDimension;

    // the front buffer is the buffer that is currently displayed
    types::CellSurface frontBuffer;

    // the back buffer is the next frame as cells, packed from the canvas when presenting
    types::CellSurface backBuffer;

    // the canvas is where the next frame is being drawn
    types::PixelSurface canvas;

    // the camera that was used in rendering the front buffer
    types::Camera frontBufferCamera;

    ansi::Printer& printer;
};

}  // namespace tui
