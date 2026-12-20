#pragma once

#include "setup/configs.hpp"
#include "tui/ansi/ansi_printer.hpp"
#include "tui/terminal_status.hpp"
#include "utils/logger.hpp"

class AppContext {
   public:
    AppContext() : terminal_status{}, printer{terminal_status}, logger{setup::LOG_LOCATION} {}

    [[nodiscard]]
    tui::TerminalStatus& get_terminal_status() {
        return terminal_status;
    }

    [[nodiscard]]
    tui::ansi::Printer& get_printer() {
        return printer;
    }

    [[nodiscard]]
    setup::AppLogger& get_logger() {
        return logger;
    }

   private:
    tui::TerminalStatus terminal_status;
    tui::ansi::Printer printer;
    setup::AppLogger logger;
};