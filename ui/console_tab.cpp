#include "console_tab.hpp"

#include <algorithm>
#include <cfloat>
#include <format>
#include <optional>

#include "../language/input_help.hpp"
#include "../utilities/file_handler.hpp"
#include "colors.hpp"
#include "highlighted_text.hpp"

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
        } else if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways) {
            tab->Remember_cursor(data);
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

    // Text in the popup above the input field, at "position"; moves "position" to the end of the text
    void Add_popup_text(ImDrawList* draw_list, ImVec2& position, const ImVec4& color, std::string_view text) {
        draw_list->AddText(position, ImGui::GetColorU32(color), text.data(), text.data() + text.size());
        position.x += ImGui::CalcTextSize(text.data(), text.data() + text.size()).x;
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
        if (!this->console.Get_name().empty()) {
            return this->console.Get_name();
        }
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
        this->Draw_tab_menu(); // Right after Begin, so a right-click on the tab (or title bar) opens it
        this->focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        if (visible) {
            this->Draw_lines();
            this->Draw_input(defaults);
        }
        ImGui::End();
        return open;
    }

    void Console_tab::Draw_tab_menu() {
        if (!ImGui::BeginPopupContextItem("tab_menu")) {
            return;
        }
        if (ImGui::IsWindowAppearing()) {
            const std::string& name = this->console.Get_name().empty() ? this->Get_title() : this->console.Get_name();
            this->name_buffer.fill('\0');
            name.copy(this->name_buffer.data(), std::min(name.size(), this->name_buffer.size() - 1));
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::TextUnformatted("Name of this console:");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16.0f);
        const bool entered = ImGui::InputText("##name", this->name_buffer.data(), this->name_buffer.size(),
                                              ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (entered || ImGui::Button("Rename")) {
            this->console.Set_name(this->name_buffer.data());
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        if (!this->console.Get_name().empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Remove the name")) {
                this->console.Set_name("");
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::TextDisabled("It is saved with the session (Ctrl+S)");
        ImGui::EndPopup();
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
        if (lines.size() != this->drawn_line_count) { // New, removed or loaded lines: the numbers of the selection are wrong
            this->selection_start.reset();
            this->selecting = false;
        }
        // The selection is drawn behind the text (channel 0), but only known after the text (channel 1)
        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        draw_list->ChannelsSplit(2);
        draw_list->ChannelsSetCurrent(1);
        const float half_gap = ImGui::GetFontSize() * LINE_GAP * 0.5f;
        std::vector<float> line_tops;
        std::vector<float> line_bottoms;
        line_tops.reserve(lines.size());
        line_bottoms.reserve(lines.size());
        for (std::size_t i = 0; i < lines.size(); i++) {
            const dConsole::Line& line = lines[i];
            const float left = ImGui::GetCursorScreenPos().x;
            const float right = left + ImGui::GetContentRegionAvail().x;
            ImGui::BeginGroup(); // The line and its note, so a click on either is a click on the line
            // "> " before an input, two spaces before everything else, so "^" marks are under the input
            if (line.kind == dConsole::Line_kind::INPUT) {
                Highlighted_text("> ", line.text, this->console.Get_session().Get_variables(), Color_of(line.kind));
            } else {
                const std::string text = "  " + line.text;
                ImGui::PushStyleColor(ImGuiCol_Text, Color_of(line.kind));
                ImGui::TextUnformatted(text.c_str(), text.c_str() + text.size());
                ImGui::PopStyleColor();
            }
            if (!line.note.empty()) {
                Draw_note(line.note);
            }
            ImGui::EndGroup();
            line_tops.push_back(ImGui::GetItemRectMin().y);
            line_bottoms.push_back(ImGui::GetItemRectMax().y);
            if (this->Is_selected(i)) {
                draw_list->ChannelsSetCurrent(0);
                draw_list->AddRectFilled(ImVec2(left - style.ItemSpacing.x * 0.5f, line_tops.back() - half_gap),
                                         ImVec2(right, line_bottoms.back() + half_gap), ImGui::GetColorU32(ImGuiCol_TextSelectedBg));
                draw_list->ChannelsSetCurrent(1);
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                this->menu_line = i;
                ImGui::OpenPopup(LINE_MENU);
            }
            if (line.kind == dConsole::Line_kind::INPUT && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                this->Use_input(line.text);
            }
        }
        draw_list->ChannelsMerge();
        this->Select_lines(line_tops, line_bottoms);

        if (ImGui::BeginPopup(LINE_MENU)) {
            if (this->menu_line < lines.size()) {
                const dConsole::Line& line = lines[this->menu_line];
                const bool in_selection = this->Is_selected(this->menu_line) && this->selection_end != *this->selection_start;
                if (in_selection && ImGui::MenuItem("Copy the selected lines", "Ctrl+C")) {
                    this->Copy_selection();
                } else if (!in_selection && ImGui::MenuItem("Copy", this->Is_selected(this->menu_line) ? "Ctrl+C" : nullptr)) {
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

    void Console_tab::Select_lines(const std::vector<float>& line_tops, const std::vector<float>& line_bottoms) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const float half_gap = ImGui::GetFontSize() * LINE_GAP * 0.5f;
        // The line at the height y. Past the first or last line only while dragging: then it is that line.
        const auto line_at = [&](float y) -> std::optional<std::size_t> {
            if (line_tops.empty() || (y < line_tops.front() - half_gap && !this->selecting)) {
                return std::nullopt;
            }
            for (std::size_t i = 0; i < line_bottoms.size(); i++) {
                if (y < line_bottoms[i] + half_gap) {
                    return i;
                }
            }
            return this->selecting ? std::optional<std::size_t>(line_bottoms.size() - 1) : std::nullopt;
        };

        // A click on the lines, not on the scrollbar or into an open menu
        const float right = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - ImGui::GetStyle().ScrollbarSize;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() && mouse.x < right
            && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) {
            const std::optional<std::size_t> line = line_at(mouse.y);
            if (!line) {
                this->selection_start.reset(); // A click below the lines
            } else if (ImGui::GetIO().KeyShift && this->selection_start) {
                this->selection_end = *line;
            } else {
                this->selection_start = *line;
                this->selection_end = *line;
            }
            this->selecting = line.has_value();
            this->selection_input = this->input;
        }
        if (!this->selecting) {
            return;
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            this->selecting = false;
            return;
        }
        if (const std::optional<std::size_t> line = line_at(mouse.y)) {
            this->selection_end = *line;
        }
        // Dragging above or below the lines scrolls, faster the farther away the mouse is
        const float top = ImGui::GetWindowPos().y;
        const float bottom = top + ImGui::GetWindowSize().y;
        const float speed = 10.0f * ImGui::GetIO().DeltaTime;
        if (mouse.y < top) {
            ImGui::SetScrollY(ImGui::GetScrollY() - (top - mouse.y) * speed);
        } else if (mouse.y > bottom) {
            ImGui::SetScrollY(ImGui::GetScrollY() + (mouse.y - bottom) * speed);
        }
    }

    bool Console_tab::Is_selected(std::size_t line) const {
        return this->selection_start && std::min(*this->selection_start, this->selection_end) <= line
            && line <= std::max(*this->selection_start, this->selection_end);
    }

    void Console_tab::Copy_selection() const {
        if (this->selection_start) {
            const std::string text = lang::Lines_to_text(this->console.Get_lines(), *this->selection_start, this->selection_end);
            ImGui::SetClipboardText(text.c_str());
        }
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
        // Typing, or Escape, ends the selection of lines
        if (this->selection_start && (this->input != this->selection_input
                                      || (this->focused && ImGui::IsKeyPressed(ImGuiKey_Escape, false)))) {
            this->selection_start.reset();
        }
        // Ctrl+C copies the selected lines. Not when text in the input field is selected: then that is copied.
        // Over the active input field, which would otherwise copy its whole text.
        if (this->focused && this->selection_start && !this->input_has_selection
            && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_C, ImGuiInputFlags_RouteGlobal | ImGuiInputFlags_RouteOverActive)) {
            this->Copy_selection();
        }

        ImGui::SetNextItemWidth(-1.0f);
        if (this->focus_input) {
            ImGui::SetKeyboardFocusHere();
            this->focus_input = false;
        }
        const ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackResize
                                        | ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_EscapeClearsAll
                                        | ImGuiInputTextFlags_CallbackAlways;
        // The text field has the same font, so the "> " of older lines lines up with it
        const bool entered = Highlighted_input("##input", "Type a calculation or /help", this->input, flags, Input_callback, this,
                                               this->console.Get_session().Get_variables(), this->input_cursor);
        if (ImGui::IsItemActive()) {
            this->Draw_signature_help(ImGui::GetItemRectMin(), ImGui::GetItemRectSize().x);
        } else {
            this->input_has_selection = false;
        }
        if (entered) {
            // While a calculation runs, Enter does nothing and the text stays
            if (this->console.Submit(this->input, defaults)) {
                this->input.clear();
                this->draft.clear();
                this->input_position = this->console.Get_inputs().size();
            }
            this->focus_input = true; // Enter takes the focus away from the field
        }
    }

    // Like in a code editor: while the cursor is in a call, its arguments are shown above the input field, the one
    // being typed highlighted. Drawn in front of everything, so it takes no clicks and no focus.
    void Console_tab::Draw_signature_help(ImVec2 input_min, float input_width) const {
        const std::optional<lang::Signature_help> help
            = lang::Get_signature_help(this->input, this->input_cursor, this->console.Get_session().Get_variables());
        if (!help) {
            return;
        }
        const ImGuiStyle& style = ImGui::GetStyle();
        const float line_height = ImGui::GetTextLineHeightWithSpacing();
        const float wrap_width = std::max(input_width - 2.0f * style.WindowPadding.x, ImGui::GetFontSize() * 10.0f);
        ImFont* font = ImGui::GetFont();
        const float font_size = ImGui::GetFontSize();

        // The size first: the box ends just above the input field
        float width = 0.0f;
        for (const std::vector<lang::Signature_part>& form : help->forms) {
            float form_width = 0.0f;
            for (const lang::Signature_part& part : form) {
                form_width += ImGui::CalcTextSize(part.text.c_str()).x;
            }
            width = std::max(width, form_width);
        }
        float height = line_height * static_cast<float>(help->forms.size());
        ImVec2 parameter_size(0.0f, 0.0f);
        if (!help->active_parameter.empty()) {
            parameter_size = font->CalcTextSizeA(font_size, FLT_MAX, wrap_width, help->active_parameter.c_str());
            width = std::max(width, parameter_size.x);
            height += parameter_size.y + style.ItemSpacing.y;
        }
        const ImVec2 description_size = font->CalcTextSizeA(font_size, FLT_MAX, wrap_width, help->description.c_str());
        width = std::max(width, description_size.x);
        height += description_size.y + style.ItemSpacing.y;

        const ImVec2 box_max(input_min.x + width + 2.0f * style.WindowPadding.x, input_min.y - style.ItemSpacing.y);
        const ImVec2 box_min(input_min.x, box_max.y - height - 2.0f * style.WindowPadding.y);
        ImDrawList* draw_list = ImGui::GetForegroundDrawList(ImGui::GetWindowViewport());
        draw_list->AddRectFilled(box_min, box_max, ImGui::GetColorU32(ImGuiCol_PopupBg), style.PopupRounding);
        draw_list->AddRect(box_min, box_max, ImGui::GetColorU32(ImGuiCol_Border), style.PopupRounding);

        ImVec2 position(box_min.x + style.WindowPadding.x, box_min.y + style.WindowPadding.y);
        for (const std::vector<lang::Signature_part>& form : help->forms) {
            ImVec2 part_position = position;
            for (const lang::Signature_part& part : form) {
                const ImVec2 start = part_position;
                Add_popup_text(draw_list, part_position, part.active ? COLOR_ACTIVE : COLOR_INFO, part.text);
                if (part.active) { // Underlined too, for those who do not see the color well
                    draw_list->AddLine(ImVec2(start.x, start.y + font_size), ImVec2(part_position.x, start.y + font_size),
                                       ImGui::GetColorU32(COLOR_ACTIVE));
                }
            }
            position.y += line_height;
        }
        if (!help->active_parameter.empty()) {
            position.y += style.ItemSpacing.y;
            draw_list->AddText(font, font_size, position, ImGui::GetColorU32(COLOR_RESULT), help->active_parameter.c_str(), nullptr,
                               wrap_width);
            position.y += parameter_size.y;
        }
        position.y += style.ItemSpacing.y;
        draw_list->AddText(font, font_size, position, ImGui::GetColorU32(COLOR_NOTE), help->description.c_str(), nullptr, wrap_width);
    }

    void Console_tab::Remember_cursor(const ImGuiInputTextCallbackData* data) {
        this->input_cursor = static_cast<std::size_t>(std::max(data->CursorPos, 0));
        this->input_has_selection = data->HasSelection();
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
