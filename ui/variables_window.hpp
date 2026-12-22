#pragma once

#include <memory>
#include <vector>

#include "../data_classes/data_number.hpp"
#include "../data_classes/data_settings.hpp"
#include "../language/input_help.hpp"
#include "console_tab.hpp"

namespace ui {

    // The variables panel: ans, the variables and the functions of the focused console, always up to date.
    // A click on a row puts the name into the input line of that console.
    class Variables_window {
    public:
        // "tab" is the focused console, or null. "open" becomes false when the user closes the panel.
        void Draw(Console_tab* tab, const dSettings::Calculation_settings& defaults, bool& open);

    private:
        // The rows are made again only when the variables (a new copy for every change) or the settings change
        std::shared_ptr<const lang::Variables> shown_variables;
        dNumber::Output_settings shown_output;
        std::vector<lang::Variable_row> rows;
    };
}
