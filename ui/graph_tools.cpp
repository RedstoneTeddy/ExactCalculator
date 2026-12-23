#include "graph_tools.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../graph/curves.hpp"
#include "../language/commands.hpp"
#include "../utilities/file_handler.hpp"
#include "../utilities/png_file.hpp"
#include "highlighted_text.hpp"

// "Library-private" functions
namespace {
    const char* const EXPORT_TITLE = "Export PNG";

    // One function: color, shown or not, the text and a button to remove it, the range of t for a curve, the error.
    // Returns true when it is removed.
    bool Draw_function_row(dGraph::Function& function, std::size_t index, const lang::Variables& variables, const std::string& error,
                           bool three_d, std::optional<std::size_t>& focus_function) {
        ImGui::PushID(static_cast<int>(index));

        // The color: a click chooses another one
        if (ImGui::ColorButton("##color", ui::Curve_color(function.color), ImGuiColorEditFlags_NoTooltip,
                               ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()))) {
            ImGui::OpenPopup("colors");
        }
        if (ImGui::BeginPopup("colors")) {
            for (int color = 0; color < dGraph::COLOR_COUNT; color++) {
                ImGui::PushID(color);
                if (color > 0) {
                    ImGui::SameLine();
                }
                if (ImGui::ColorButton("##choice", ui::Curve_color(color), ImGuiColorEditFlags_NoTooltip)) {
                    function.color = color;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopID();
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::Checkbox("##visible", &function.visible);
        ImGui::SetItemTooltip(three_d ? "Show or hide it" : "Show or hide the curve");
        ImGui::SameLine();

        const float remove_width = ImGui::GetFrameHeight();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - remove_width - ImGui::GetStyle().ItemSpacing.x);
        if (focus_function == index) {
            ImGui::SetKeyboardFocusHere();
            focus_function.reset();
        }
        ui::Highlighted_input("##text", three_d ? "x^2 - y^2" : "x^2", function.text, ImGuiInputTextFlags_None,
                              ui::Resize_string_callback, &function.text, variables, std::nullopt);
        ImGui::SameLine();
        bool remove = false;
        if (ImGui::Button("x", ImVec2(remove_width, 0))) {
            remove = true;
        }
        ImGui::SetItemTooltip("Remove this function");

        // A curve (x(t), y(t)), or (x(t), y(t), z(t)) in 3D: the range of t
        const auto parts = lang::Split_point(function.text);
        if (parts && parts->size() == (three_d ? 3u : 2u)) {
            const float indent = ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemSpacing.x * 2.0f;
            const float field_width = ImGui::GetFontSize() * 5.0f;
            ImGui::Indent(indent);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("t from");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(field_width);
            ui::Highlighted_input("##from", "0", function.t_from, ImGuiInputTextFlags_None, ui::Resize_string_callback, &function.t_from,
                                  variables, std::nullopt);
            ImGui::SameLine();
            ImGui::TextUnformatted("to");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(field_width);
            ui::Highlighted_input("##to", "2*Pi", function.t_to, ImGuiInputTextFlags_None, ui::Resize_string_callback, &function.t_to,
                                  variables, std::nullopt);
            ImGui::Unindent(indent);
        }

        if (!error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::Colors().error);
            ImGui::TextUnformatted(error.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::PopID();
        return remove;
    }
}

namespace ui {

    int Resize_string_callback(ImGuiInputTextCallbackData* data) {
        if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
            std::string* text = static_cast<std::string*>(data->UserData);
            text->resize(static_cast<std::size_t>(data->BufTextLen));
            data->Buf = text->data();
        }
        return 0;
    }

    int Free_color(const std::vector<dGraph::Function>& functions) {
        for (int color = 0; color < dGraph::COLOR_COUNT; color++) {
            if (std::ranges::none_of(functions, [&](const dGraph::Function& f) { return f.color == color; })) {
                return color;
            }
        }
        return static_cast<int>(functions.size() % dGraph::COLOR_COUNT);
    }

    ImVec4 Curve_color(int color) {
        return Colors().curves[static_cast<std::size_t>(std::clamp(color, 0, dGraph::COLOR_COUNT - 1))];
    }

    void Draw_box_lines(ImDrawList* draw_list, ImVec2 corner, const std::vector<Box_text>& lines, bool right) {
        if (lines.empty()) {
            return;
        }
        const float font = ImGui::GetFontSize();
        const float swatch_width = font * 1.2f;
        float width = 0.0f;
        for (const Box_text& line : lines) {
            width = std::max(width, ImGui::CalcTextSize(line.text.c_str()).x + (line.swatch ? swatch_width + font * 0.4f : 0.0f));
        }
        const float line_height = ImGui::GetTextLineHeightWithSpacing();
        const float height = line_height * static_cast<float>(lines.size()) - (line_height - font);
        const ImVec2 position(right ? corner.x - width : corner.x, corner.y);
        const float pad = font * 0.3f;
        draw_list->AddRectFilled(ImVec2(position.x - pad, position.y - pad), ImVec2(position.x + width + pad, position.y + height + pad),
                                 ImGui::GetColorU32(Colors().box_background), 4.0f);
        float y = position.y;
        for (const Box_text& line : lines) {
            float x = position.x;
            if (line.swatch) {
                const float middle = std::round(y + font / 2.0f);
                draw_list->AddLine(ImVec2(x, middle), ImVec2(x + swatch_width, middle), ImGui::GetColorU32(line.color),
                                   std::max(2.0f, font / 7.0f));
                x += swatch_width + font * 0.4f;
            }
            draw_list->AddText(ImVec2(x, y), ImGui::GetColorU32(line.swatch ? Colors().box_text : line.color), line.text.c_str());
            y += line_height;
        }
    }

    void Draw_box_text(ImDrawList* draw_list, ImVec2 position, const std::string& text) {
        Draw_box_lines(draw_list, position, {Box_text{text}});
    }

    void Draw_legend(ImDrawList* draw_list, ImVec2 top_right, const std::vector<dGraph::Function>& functions) {
        std::vector<Box_text> legend;
        for (const dGraph::Function& function : functions) {
            if (function.visible && function.text.find_first_not_of(" \t") != std::string::npos) {
                legend.push_back(Box_text{Function_label(function.text), Curve_color(function.color), true});
            }
        }
        Draw_box_lines(draw_list, top_right, legend, true);
    }

    std::string Function_label(const std::string& text, std::optional<std::size_t> item) {
        const std::size_t start = text.find_first_not_of(" \t");
        std::string label = start == std::string::npos ? "" : text.substr(start, text.find_last_not_of(" \t") + 1 - start);
        constexpr std::size_t MAX_LENGTH = 30;
        if (label.size() > MAX_LENGTH) {
            std::size_t end = MAX_LENGTH - 3;
            while (end > 0 && (static_cast<unsigned char>(label[end]) & 0xC0) == 0x80) {
                end--; // Not inside a character that has several bytes
            }
            label = label.substr(0, end) + "...";
        }
        return item ? label + " [" + std::to_string(*item) + "]" : label;
    }

    void Draw_function_list(dGraph::Graph& graph, const lang::Variables& variables, const std::vector<std::string>& errors,
                            bool three_d, std::optional<std::size_t>& focus_function) {
        std::optional<std::size_t> remove;
        for (std::size_t i = 0; i < graph.functions.size(); i++) {
            const std::string& error = i < errors.size() ? errors[i] : "";
            if (Draw_function_row(graph.functions[i], i, variables, error, three_d, focus_function)) {
                remove = i;
            }
        }
        if (remove) {
            graph.functions.erase(graph.functions.begin() + static_cast<std::ptrdiff_t>(*remove));
        }
        if (ImGui::Button("+ Add function")) {
            graph.functions.push_back(dGraph::Function{"", Free_color(graph.functions), true});
            focus_function = graph.functions.size() - 1;
        }
    }

    Picture_export::Picture_export() {
        const char* const default_name = "graph";
        std::strncpy(this->name.data(), default_name, this->name.size() - 1);
    }

    void Picture_export::Draw_status() {
        if (this->step != Step::NONE) {
            ImGui::TextDisabled("Saving the picture when the graph is done ...");
        } else if (!this->message.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, this->failed ? Colors().error : Colors().info);
            ImGui::TextWrapped("%s", this->message.c_str());
            ImGui::PopStyleColor();
        }
    }

    void Picture_export::Draw_dialog() {
        if (this->open_dialog) {
            ImGui::OpenPopup(EXPORT_TITLE);
        }
        const bool just_opened = this->open_dialog;
        this->open_dialog = false;
        if (!ImGui::BeginPopupModal(EXPORT_TITLE, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }
        ImGui::TextUnformatted("Name of the picture:");
        if (just_opened) {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 25.0f);
        const bool enter = ImGui::InputText("##name", this->name.data(), this->name.size(),
                                            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        const std::filesystem::path folder = graph::Get_default_graphs_folder();
        ImGui::TextDisabled("Saved in %s (a full path works too)", util::Path_to_text(folder).c_str());
        ImGui::TextDisabled("The picture shows the graph as it is on the screen now.");
        const std::string text = this->name.data();
        if ((ImGui::Button("Save") || enter) && !text.empty()) {
            this->path = graph::Get_png_path(folder, text);
            this->step = Step::WAITING;
            this->frame = ImGui::GetFrameCount() + 2; // The dialog is still drawn in this frame
            this->message.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    bool Picture_export::Is_picture_frame(bool ready, ImVec2 min, ImVec2 max) {
        if (this->step == Step::WAITING && ready && ImGui::GetFrameCount() >= this->frame) {
            this->step = Step::CAPTURE; // This frame is the picture: no mouse coordinates in it
            this->capture_min = min;
            this->capture_max = max;
        }
        return this->step == Step::CAPTURE;
    }

    void Picture_export::Not_drawn() {
        if (this->step == Step::CAPTURE) {
            this->step = Step::WAITING; // Another tab is in front: wait until this one is shown again
        }
    }

    void Picture_export::Save(const engine::Window& window) {
        if (this->step != Step::CAPTURE) {
            return;
        }
        this->step = Step::NONE;
        const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
        int left = static_cast<int>(std::lround(this->capture_min.x * scale.x));
        int top = static_cast<int>(std::lround(this->capture_min.y * scale.y));
        int width = static_cast<int>(std::lround(this->capture_max.x * scale.x)) - left;
        int height = static_cast<int>(std::lround(this->capture_max.y * scale.y)) - top;
        try {
            const std::vector<std::uint8_t> pixels = window.Read_pixels(left, top, width, height);
            if (width == 0 || height == 0) {
                throw std::runtime_error("The graph is not on the screen");
            }
            std::filesystem::create_directories(this->path.parent_path());
            util::Write_png(this->path, width, height, pixels);
            this->message = "Saved as " + util::Path_to_text(this->path);
            this->failed = false;
        } catch (const std::exception& e) {
            this->message = std::string("Could not save the picture: ") + e.what();
            this->failed = true;
        }
    }
}
