#include "console_tab.hpp"

#include <format>

#include "../utilities/file_handler.hpp"
#include "colors.hpp"

// "Library-private" functions
namespace {
    const char* const LINE_MENU = "line_menu";
    constexpr float LINE_GAP = 0.3f; // Space between two console lines, in font sizes

    // ImGui only knows char buffers. This lets the input field grow a std::string.
    int Input_callback(ImGuiInputTextCallbackData* data) {
        auto* tab = static_cast<ui::Console_tab*>(data->UserData);
        if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
            std::string* text = tab->Resize_target();
            text->resize(static_cast<std::size_t>(data->BufTextLen));
            data->Buf = text->data();
        } else if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
            tab->Move_in_inputs(data);
        }
        return 0;
    }

    // The note of a line ("(2.5 ms)"), dimmed: behind the line when it fits, otherwise under it
    void Draw_note(const std::string& note) {
        const ImVec2 line_end = ImGui::GetItemRectMax();
        const float one_line = ImGui::GetTextLineHeight() * 1.5f;
        const float space = ImGui::GetFontSize();
        const float note_width = ImGui::CalcTextSize(note.c_str()).x;
        const float right_edge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x; // The cursor is on the next row
        if (ImGui::GetItemRectSize().y < one_line && line_end.x + space + note_width <= right_edge) {
            ImGui::SameLine(0.0f, space);
        } else {
            ImGui::TextUnformatted("  "); // Under the line, indented like the line itself
            ImGui::SameLine(0.0f, 0.0f);
        }
        ImGui::PushStyleColor(ImGuiCol_Text, ui::COLOR_NOTE);
        ImGui::TextUnformatted(note.c_str(), note.c_str() + note.size());
        ImGui::PopStyleColor();
    }

    ImVec4 Color_of(dConsole::Line_kind kind) {
        switch (kind) {
            case dConsole::Line_kind::INPUT:   return ui::COLOR_INPUT;
            case dConsole::Line_kind::RESULT:  return ui::COLOR_RESULT;
            case dConsole::Line_kind::ROUNDED: return ui::COLOR_ROUNDED;
            case dConsole::Line_kind::ERROR:   return ui::COLOR_ERROR;
            default:                           return ui::COLOR_INFO;
        }
    }
}

namespace ui {

    Console_tab::Console_tab(int number)
        : number(number), input_position(0) {}

    std::string Console_tab::Get_title() const {
        const std::filesystem::path& file = this->console.Get_file();
        return file.empty() ? "Console " + std::to_string(this->number) : util::Path_to_text(file.stem());
    }

    bool Console_tab::Draw(const dSettings::Calculation_settings& defaults, ImGuiID dock_id) {
        this->console.Update();
        ImGui::SetNextWindowDockID(dock_id, ImGuiCond_FirstUseEver);
        if (this->focus_window) {
            ImGui::SetNextWindowFocus();
            this->focus_window = false;
        }
        bool open = true;
        // The part after ### stays the same when the title changes, so ImGui knows it is the same window
        const std::string window_name = this->Get_title() + "###console_" + std::to_string(this->number);
        const bool visible = ImGui::Begin(window_name.c_str(), &open);
        this->focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        if (visible) {
            this->Draw_lines();
            this->Draw_input(defaults);
        }
        ImGui::End();
        return open;
    }

    void Console_tab::Draw_lines() {
        const ImGuiStyle& style = ImGui::GetStyle();
        float footer = ImGui::GetFrameHeightWithSpacing();
        if (this->console.Is_busy()) {
            footer += ImGui::GetFrameHeightWithSpacing();
        }
        ImGui::BeginChild("lines", ImVec2(0, -footer), ImGuiChildFlags_None, ImGuiWindowFlags_None);
        ImGui::PushTextWrapPos(0.0f); // Long results wrap
        // A little space between the lines, so they are easy to read. Relative to the font, so it grows with it.
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x, ImGui::GetFontSize() * LINE_GAP));

        const std::vector<dConsole::Line>& lines = this->console.Get_lines();
        for (std::size_t i = 0; i < lines.size(); i++) {
            const dConsole::Line& line = lines[i];
            // "> " before an input, two spaces before everything else, so "^" marks are under the input
            const std::string text = (line.kind == dConsole::Line_kind::INPUT ? "> " : "  ") + line.text;
            ImGui::PushStyleColor(ImGuiCol_Text, Color_of(line.kind));
            ImGui::TextUnformatted(text.c_str(), text.c_str() + text.size());
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                this->menu_line = i;
                ImGui::OpenPopup(LINE_MENU);
            }
            if (line.kind == dConsole::Line_kind::INPUT && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                this->Use_input(line.text);
            }
            if (!line.note.empty()) {
                Draw_note(line.note);
            }
        }

        if (ImGui::BeginPopup(LINE_MENU)) {
            if (this->menu_line < lines.size()) {
                const dConsole::Line& line = lines[this->menu_line];
                if (ImGui::MenuItem("Copy")) {
                    ImGui::SetClipboardText(line.text.c_str());
                }
                if (line.kind == dConsole::Line_kind::INPUT && ImGui::MenuItem("Use again", "double-click")) {
                    this->Use_input(line.text);
                }
            }
            ImGui::EndPopup();
        }

        ImGui::PopStyleVar();
        ImGui::PopTextWrapPos();
        if (lines.size() != this->drawn_line_count) { // Something new: show the end
            this->drawn_line_count = lines.size();
            ImGui::SetScrollHereY(1.0f);
        }
        ImGui::EndChild();
    }

    void Console_tab::Draw_input(const dSettings::Calculation_settings& defaults) {
        if (this->console.Is_busy()) {
            ImGui::TextUnformatted(std::format("Calculating ... {:.1f} s", this->console.Get_running_seconds()).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Cancel (Esc)")
                || (this->focused && ImGui::IsKeyPressed(ImGuiKey_Escape, false))) {
                this->console.Cancel();
            }
        }

        // Typing always goes into the input line: after Escape, after a click on the lines, after Enter.
        // Not while something else is used (scrollbar, the right-click menu, a mouse button held down).
        if (this->focused && !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)
            && !ImGui::IsAnyMouseDown()) {
            this->focus_input = true;
        }
        ImGui::SetNextItemWidth(-1.0f);
        if (this->focus_input) {
            ImGui::SetKeyboardFocusHere();
            this->focus_input = false;
        }
        const ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackResize
                                        | ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_EscapeClearsAll;
        // The text field has the same font, so the "> " of older lines lines up with it
        if (ImGui::InputTextWithHint("##input", "Type a calculation or /help", this->input.data(), this->input.capacity() + 1,
                                     flags, Input_callback, this)) {
            // While a calculation runs, Enter does nothing and the text stays
            if (this->console.Submit(this->input, defaults)) {
                this->input.clear();
                this->draft.clear();
                this->input_position = this->console.Get_inputs().size();
            }
            this->focus_input = true; // Enter takes the focus away from the field
        }
    }

    std::string* Console_tab::Resize_target() {
        return &this->input;
    }

    void Console_tab::Move_in_inputs(ImGuiInputTextCallbackData* data) {
        const std::vector<std::string>& inputs = this->console.Get_inputs();
        this->input_position = std::min(this->input_position, inputs.size());
        const std::size_t before = this->input_position;
        if (data->EventKey == ImGuiKey_UpArrow && this->input_position > 0) {
            if (this->input_position == inputs.size()) {
                this->draft.assign(data->Buf, static_cast<std::size_t>(data->BufTextLen));
            }
            this->input_position--;
        } else if (data->EventKey == ImGuiKey_DownArrow && this->input_position < inputs.size()) {
            this->input_position++;
        }
        if (this->input_position == before) {
            return;
        }
        const std::string& text = this->input_position == inputs.size() ? this->draft : inputs[this->input_position];
        data->DeleteChars(0, data->BufTextLen);
        data->InsertChars(0, text.c_str(), text.c_str() + text.size());
    }

    void Console_tab::Use_input(const std::string& text) {
        this->input = text;
        this->input_position = this->console.Get_inputs().size();
        this->focus_input = true;
    }
}
