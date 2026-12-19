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

    // renders the canvas, packing it into the back buffer's cells first. The canvas must be the
    // terminal's width and PIXEL_ROWS_PER_CELL times its height, as last published
    // backBufferCamera is the camera (in pixels) that was used in drawing it
    void present(const types::PixelSurface& canvas, const types::Camera backBufferCamera);

    void receiveTerminalSize(TerminalDimension dimension) override;

   private:
    // Should be called when presentation ends
    void cleanupPresentation(types::Camera backBufferCamera);

    // logger
    setup::AppLogger& logger;

    // subscription for receiving terminal dimensions
    TerminalDimensionToken dimensionSubscriptionToken;

    // the front buffer is the buffer that is currently displayed
    types::CellSurface frontBuffer;

    // the back buffer is the next frame as cells, packed from the canvas when presenting
    types::CellSurface backBuffer;

    // the camera that was used in rendering the front buffer
    types::Camera frontBufferCamera;

    ansi::Printer& printer;
};

}  // namespace tui
