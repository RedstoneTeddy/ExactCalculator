#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "imgui/imgui.h"

#include "../data_classes/data_settings.hpp"
#include "../language/console.hpp"
#include "../language/input_help.hpp"
#include "../language/math_layout.hpp"

namespace ui {

    // One console tab: the lines above, the input line at the bottom
    class Console_tab {
    public:
        explicit Console_tab(int number);

        // Returns false when the user closed the tab. "dock_id": where a new tab appears.
        // "textbook_math": older inputs and results as formulas (fractions stacked, ...), see lang::Math_of_input
        bool Draw(const dSettings::Calculation_settings& defaults, ImGuiID dock_id, bool textbook_math = true);

        lang::Console& Get_console() { return this->console; }
        const lang::Console& Get_console() const { return this->console; }
        // The name the user gave it; otherwise the name of the session file after /save or /load ("my_session");
        // otherwise "Console 1"
        std::string Get_title() const;
        int Get_number() const { return this->number; }
        bool Is_focused() const { return this->focused; }
        void Focus(bool focus = true) { this->focus_window = focus; } // false: not at the next frame either
        void Request_close() { this->close_requested = true; } // Closes at the next Draw, like with its x
        // True once after /save or /load gave the console another file (for the recent sessions)
        bool Take_file_change() {
            if (this->console.Get_file() == this->seen_file) {
                return false;
            }
            this->seen_file = this->console.Get_file();
            return true;
        }

        void Insert_in_input(const std::string& text); // At the cursor of the input line (at the next frame)

        // For the callback of the input field
        void Move_in_inputs(ImGuiInputTextCallbackData* data);
        std::string* Resize_target();
        void Remember_cursor(ImGuiInputTextCallbackData* data); // Also puts the cursor where it should go
        void Filter_char(const ImGuiInputTextCallbackData* data);
        void Complete(ImGuiInputTextCallbackData* data); // Tab

    private:
        int number;
        lang::Console console;
        std::filesystem::path seen_file; // The file of the console when Take_file_change was called last
        std::string input;
        std::string draft;            // What was typed before going through older inputs with the up key
        std::size_t input_position;   // Index in the older inputs; their count means "the new line"
        std::size_t drawn_line_count = 0;
        bool focus_input = true;
        bool focus_window = true;
        bool focused = false;
        bool close_requested = false;
        std::size_t menu_line = 0;    // The line of the right-click menu

        // Where the text cursor is in the input field, for the popup with the arguments of a call
        std::size_t input_cursor = 0;
        bool input_has_selection = false; // Then Ctrl+C copies from the input field, not the selected lines
        std::optional<std::size_t> set_cursor; // Where the cursor goes at the next callback of the input field
        struct Replacement {
            std::string text;
            std::size_t cursor;
        };
        std::optional<Replacement> replace_text; // The whole input line (double-click, completion), at the next callback
        std::optional<std::string> insert_text;  // Put in at the cursor (double-click on a result), at the next callback
        bool insert_ans = false;          // "*" was typed into the empty line: "ans " comes before it
        // The list of completions (Tab), while it is open, and the chosen item
        std::optional<lang::Completion_result> completion;
        std::size_t completion_index = 0;
        bool completion_requested = false; // Tab found several: open the list after the field is drawn
        std::string selection_input;      // The input when the lines were selected: typing ends the selection

        // Selected lines (click, shift+click, drag): from "selection_start" to "selection_end", in any order
        std::optional<std::size_t> selection_start;
        std::size_t selection_end = 0;
        bool selecting = false;           // The mouse button is held down after a click on the lines

        std::array<char, 256> name_buffer = {}; // The name being typed in the right-click menu of the tab

        // Lines as formulas, by their text: reading and placing them every frame would cost too much
        struct Math_line {
            std::optional<lang::Math_box> box; // Nothing: the line stays text
            lang::Math_layout layout;
            float layout_size = -1.0f;         // The font size of "layout"
        };
        std::unordered_map<std::string, Math_line> math_lines;
        bool textbook_math = true;
        const lang::Math_layout* Math_of_line(std::size_t line);

        void Draw_tab_menu();
        void Draw_lines();
        void Select_lines(const std::vector<float>& line_tops, const std::vector<float>& line_bottoms);
        bool Is_selected(std::size_t line) const;
        void Copy_selection() const;
        void Draw_input(const dSettings::Calculation_settings& defaults);
        void Draw_signature_help(ImVec2 input_min, float input_width) const;
        void Handle_completion_keys(); // Before the input field: Up, Down, Enter and Escape belong to the open list
        void Update_completion();      // After the input field: the list follows what is typed
        void Draw_completion(ImVec2 input_min) const;
        void Use_input(const std::string& text);
    };
}
