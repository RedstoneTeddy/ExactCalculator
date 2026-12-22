#pragma once

#include <string>

#include "../data_classes/data_settings.hpp"

namespace ui {

    // The two tabs of the settings window (docs/PLAN.md, section 6.1):
    // "Default" for every console, and the own values of the current console ("session" may be null).
    void Draw_settings(dSettings::App_settings& settings, dSettings::Session_settings* session, const std::string& session_title);
}
