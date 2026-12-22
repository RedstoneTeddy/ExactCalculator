#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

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
        const lang::Console& Get_console() const { return this->console; }
        // The name the user gave it; otherwise the name of the session file after /save or /load ("my_session");
        // otherwise "Console 1"
        std::string Get_title() const;
        int Get_number() const { return this->number; }
        bool Is_focused() const { return this->focused; }
        void Focus() { this->focus_window = true; }

        // For the callback of the input field
        void Move_in_inputs(ImGuiInputTextCallbackData* data);
        std::string* Resize_target();
        void Remember_cursor(const ImGuiInputTextCallbackData* data);

    private:
        int number;
        lang::Console console;
        std::string input;
        std::string draft;            // What was typed before going through older inputs with the up key
        std::size_t input_position;   // Index in the older inputs; their count means "the new line"
        std::size_t drawn_line_count = 0;
        bool focus_input = true;
        bool focus_window = true;
        bool focused = false;
        std::size_t menu_line = 0;    // The line of the right-click menu

        // Where the text cursor is in the input field, for the popup with the arguments of a call
        std::size_t input_cursor = 0;
        bool input_has_selection = false; // Then Ctrl+C copies from the input field, not the selected lines
        std::string selection_input;      // The input when the lines were selected: typing ends the selection

        // Selected lines (click, shift+click, drag): from "selection_start" to "selection_end", in any order
        std::optional<std::size_t> selection_start;
        std::size_t selection_end = 0;
        bool selecting = false;           // The mouse button is held down after a click on the lines

        std::array<char, 256> name_buffer = {}; // The name being typed in the right-click menu of the tab

        void Draw_tab_menu();
        void Draw_lines();
        void Select_lines(const std::vector<float>& line_tops, const std::vector<float>& line_bottoms);
        bool Is_selected(std::size_t line) const;
        void Copy_selection() const;
        void Draw_input(const dSettings::Calculation_settings& defaults);
        void Draw_signature_help(ImVec2 input_min, float input_width) const;
        void Use_input(const std::string& text);
    };
}
