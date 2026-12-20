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
    // back_buffer_camera is the camera (in pixels) that was used in drawing it
    void present(const types::PixelSurface& canvas, const types::Camera back_buffer_camera);

    void receive_terminal_size(TerminalDimension dimension) override;

   private:
    // Should be called when presentation ends
    void cleanup_presentation(types::Camera back_buffer_camera);

    // logger
    setup::AppLogger& logger;

    // subscription for receiving terminal dimensions
    TerminalDimensionToken dimension_subscription_token;

    // the front buffer is the buffer that is currently displayed
    types::CellSurface front_buffer;

    // the back buffer is the next frame as cells, packed from the canvas when presenting
    types::CellSurface back_buffer;

    // the camera that was used in rendering the front buffer
    types::Camera front_buffer_camera;

    ansi::Printer& printer;
};

}  // namespace tui
