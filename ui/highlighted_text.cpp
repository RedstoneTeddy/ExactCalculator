#include "highlighted_text.hpp"

#include <algorithm>
#include <cfloat>
#include <string>
#include <vector>

#include "imgui/imgui_internal.h" // ImFontCalcWordWrapPositionEx, GetInputTextState: the same wrapping and scroll as ImGui

#include "../language/highlight.hpp"
#include "colors.hpp"

// "Library-private" functions
namespace {
    using lang::Highlight;
    using lang::Highlight_kind;

    ImU32 Color_of(Highlight_kind kind, ImU32 plain) {
        switch (kind) {
            case Highlight_kind::NUMBER:  return ImGui::GetColorU32(ui::Colors().number);
            case Highlight_kind::BUILTIN: return ImGui::GetColorU32(ui::Colors().builtin);
            case Highlight_kind::COMMAND: return ImGui::GetColorU32(ui::Colors().command);
            case Highlight_kind::BRACKET: return ImGui::GetColorU32(ui::Colors().bracket);
            default:                      return plain;
        }
    }

    float Text_width(const char* begin, const char* end) {
        return ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, begin, end).x;
    }

    // The parts of "text" from "begin" to "end" (byte positions), drawn one after another from "position".
    // "parts" start at "offset" in the text (before that: "plain").
    void Draw_parts(ImDrawList* draw_list, ImVec2 position, std::string_view text, std::size_t begin, std::size_t end,
                    const std::vector<Highlight>& parts, std::size_t offset, ImU32 plain) {
        const float font_size = ImGui::GetFontSize();
        std::size_t i = begin;
        while (i < end) {
            ImU32 color = plain;
            Highlight_kind kind = Highlight_kind::PLAIN;
            std::size_t piece_end = std::min(end, offset);
            if (i >= offset) {
                piece_end = end;
                for (const Highlight& part : parts) {
                    const std::size_t part_start = offset + part.position;
                    const std::size_t part_end = part_start + part.length;
                    if (i >= part_start && i < part_end) {
                        kind = part.kind;
                        color = Color_of(part.kind, plain);
                        piece_end = std::min(end, part_end);
                        break;
                    }
                }
            }
            const char* piece_begin = text.data() + i;
            const char* piece_stop = text.data() + piece_end;
            const float width = Text_width(piece_begin, piece_stop);
            if (kind == Highlight_kind::BRACKET) {
                draw_list->AddRectFilled(position, ImVec2(position.x + width, position.y + font_size),
                                         ImGui::GetColorU32(ui::Colors().bracket_background), 2.0f);
            }
            draw_list->AddText(ImGui::GetFont(), font_size, position, color, piece_begin, piece_stop);
            position.x += width;
            i = piece_end;
        }
    }
}

namespace ui {

    void Highlighted_text(std::string_view prefix, std::string_view text, const lang::Variables& variables, const ImVec4& color) {
        const std::string full = std::string(prefix) + std::string(text);
        ImFont* font = ImGui::GetFont();
        const float font_size = ImGui::GetFontSize();
        const float line_height = ImGui::GetTextLineHeight();
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float wrap_width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);

        // The lines, wrapped like ImGui wraps text
        struct Line { std::size_t begin; std::size_t end; };
        std::vector<Line> lines;
        float width = 0.0f;
        const char* const text_end = full.data() + full.size();
        const char* s = full.data();
        do {
            const char* line_end = ImFontCalcWordWrapPositionEx(font, font_size, s, text_end, wrap_width);
            if (line_end == s && s < text_end && *s != '\n') {
                line_end = s + 1; // A letter wider than the window: still one per line
            }
            lines.push_back(Line{static_cast<std::size_t>(s - full.data()), static_cast<std::size_t>(line_end - full.data())});
            width = std::max(width, Text_width(s, line_end));
            s = ImTextCalcWordWrapNextLineStart(line_end, text_end);
        } while (s < text_end);

        const ImVec2 size(width, line_height * static_cast<float>(lines.size()));
        if (ImGui::IsRectVisible(start, ImVec2(start.x + size.x, start.y + size.y))) {
            const std::vector<Highlight> parts = lang::Get_highlights(text, variables);
            ImDrawList* draw_list = ImGui::GetWindowDrawList();
            const ImU32 plain = ImGui::GetColorU32(color);
            for (std::size_t i = 0; i < lines.size(); i++) {
                const ImVec2 position(start.x, start.y + line_height * static_cast<float>(i));
                Draw_parts(draw_list, position, full, lines[i].begin, lines[i].end, parts, prefix.size(), plain);
            }
        }
        ImGui::Dummy(size);
    }

    bool Highlighted_input(const char* label, const char* hint, std::string& input,
                           ImGuiInputTextFlags flags, ImGuiInputTextCallback callback, void* user_data,
                           const lang::Variables& variables, std::optional<std::size_t> cursor) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 0.0f)); // ImGui's own text: invisible
        const bool result = ImGui::InputTextWithHint(label, hint, input.data(), input.capacity() + 1,
                                                     flags | ImGuiInputTextFlags_CallbackResize, callback, user_data);
        ImGui::PopStyleColor();

        const std::string_view text(input); // After the callback resized it: the text as it is now
        if (text.empty()) {
            return result; // The hint stays as ImGui draws it
        }
        const ImGuiInputTextState* state = ImGui::GetInputTextState(ImGui::GetItemID());
        const float scroll = state != nullptr ? state->Scroll.x : 0.0f;
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        const ImVec2 padding = ImGui::GetStyle().FramePadding;
        const ImVec2 position(min.x + padding.x - scroll, min.y + padding.y);

        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        draw_list->PushClipRect(min, max, true);
        const std::vector<Highlight> parts = lang::Get_highlights(text, variables, ImGui::IsItemActive() ? cursor : std::nullopt);
        Draw_parts(draw_list, position, text, 0, text.size(), parts, 0, ImGui::GetColorU32(ImGuiCol_Text));
        if (const std::optional<dLanguage::Span> error = lang::Find_token_error(text)) {
            const float left = position.x + Text_width(text.data(), text.data() + error->position);
            const float right = left + Text_width(text.data() + error->position, text.data() + std::min(error->End(), text.size()));
            const float y = position.y + ImGui::GetFontSize() + 1.0f;
            draw_list->AddLine(ImVec2(left, y), ImVec2(right, y), ImGui::GetColorU32(Colors().error), 2.0f);
        }
        draw_list->PopClipRect();
        return result;
    }
}
