#pragma once

#include <string_view>
#include <vector>

#include "../data_classes/data_console.hpp"
#include "../data_classes/data_settings.hpp"
#include "session.hpp"

namespace lang {

    // What a command may read and change
    struct Command_context {
        Session& session;
        dSettings::Session_settings& session_settings;
        const dSettings::Calculation_settings& defaults;
    };

    struct Command_result {
        std::vector<dConsole::Line> lines;
        bool clear_console = false; // /clear
        bool exit = false;          // /exit
    };

    // A line that starts with "/": "/digits 50", "/why", ... Never throws; errors are ERROR lines.
    Command_result Run_command(std::string_view line, Command_context& context);

    // The texts of /help and /func, also for the Help menu
    std::string Get_help_text();
    std::string Get_syntax_text();
}
