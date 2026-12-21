#pragma once

#include <cstddef>
#include <string>

#include "imgui/imgui.h"

#include "../data_classes/data_settings.hpp"
#include "../language/console.hpp"

namespace ui {

    // One console tab: the lines above, the input line at the bottom
    class Console_tab {
    public:
        explicit Console_tab(int number);

        // Returns false when the user closed the tab. "dock_id": where a new tab appears.
        bool Draw(const dSettings::Calculation_settings& defaults, ImGuiID dock_id);

        lang::Console& Get_console() { return this->console; }
        const std::string& Get_title() const { return this->title; }
        int Get_number() const { return this->number; }
        bool Is_focused() const { return this->focused; }
        void Focus() { this->focus_window = true; }

        // For the callback of the input field
        void Move_in_inputs(ImGuiInputTextCallbackData* data);
        std::string* Resize_target();

    private:
        int number;
        std::string title;       // "Console 1"
        std::string window_name; // "Console 1###console_1": the part after ### stays the same
        lang::Console console;
        std::string input;
        std::string draft;            // What was typed before going through older inputs with the up key
        std::size_t input_position;   // Index in the older inputs; their count means "the new line"
        std::size_t drawn_line_count = 0;
        bool focus_input = true;
        bool focus_window = true;
        bool focused = false;
        std::size_t menu_line = 0;    // The line of the right-click menu

        void Draw_lines();
        void Draw_input(const dSettings::Calculation_settings& defaults);
        void Use_input(const std::string& text);
    };
}
