#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "imgui/imgui.h"

#include "../language/evaluator.hpp"

// Syntax highlighting on the screen (docs/PLAN.md, section 7). Which part gets which color is decided in
// language/highlight.hpp; this only draws it.

namespace ui {

    // A text item like ImGui::TextUnformatted that wraps at the end of the window, with "text" highlighted as an
    // input. "prefix" ("> ") comes before it in "color", which is also the color of plain parts.
    void Highlighted_text(std::string_view prefix, std::string_view text, const lang::Variables& variables, const ImVec4& color);

    // Draws a single-line input field (like ImGui::InputText) whose text is highlighted. ImGui draws the field with
    // its text invisible, then the colored text is drawn at the same place (also when it is scrolled sideways).
    // "cursor": where the text cursor is, for the matching bracket. Text that can never be read is underlined in red.
    // "callback" must handle ImGuiInputTextFlags_CallbackResize for "text" (the flag is added here).
    // Returns what ImGui::InputTextWithHint returns.
    bool Highlighted_input(const char* label, const char* hint, std::string& text,
                           ImGuiInputTextFlags flags, ImGuiInputTextCallback callback, void* user_data,
                           const lang::Variables& variables, std::optional<std::size_t> cursor);
}
