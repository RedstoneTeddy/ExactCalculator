#pragma once

#include <optional>

#include "imgui/imgui.h"

// The inside of the Help window: a tab "Basics" (what you can type, commands, keys) and a tab "Functions"
// (by category, each one can be opened and closed, with a search field)

namespace ui {

    enum class Help_page { BASICS, FUNCTIONS };

    struct Help_state {
        Help_page current = Help_page::BASICS;   // The tab that was shown last
        std::optional<Help_page> select;         // Switch to this tab in the next frame
        std::optional<bool> open_all;            // "Open all" or "Close all" was pressed, or the window was opened (false)
        ImGuiTextFilter filter;                  // The search field of the functions
        bool was_searching = false;              // The search was used in the last frame: closed again when it is cleared
    };

    void Draw_help(Help_state& state);
}
