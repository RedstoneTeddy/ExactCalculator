#include "graph_tools.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../graph/curves.hpp"
#include "../graph/evaluation.hpp"
#include "../graph/relations.hpp"
#include "../graph/sliders.hpp"
#include "../language/commands.hpp"
#include "../utilities/file_handler.hpp"
#include "../utilities/png_file.hpp"
#include "highlighted_text.hpp"

// "Library-private" functions
namespace {
    const char* const EXPORT_TITLE = "Export PNG";
    constexpr std::int32_t FIELD_DIGITS = 16; // A double has about 16
    constexpr double MAX_PLAY_STEP = 0.1;     // Seconds: a slow graph plays slower instead of jumping

    // The value of a field like "x from", or nothing with "error" set
    std::optional<double> Field_value(const std::string& text, const std::string& name, const lang::Variables& variables,
                                      std::string& error) {
        try {
            const auto tree = graph::Parse_range_end(text, name);
            const std::optional<num::Number> number = graph::Evaluate_range_end(*tree, variables, graph::Graph_precision(FIELD_DIGITS),
                                                                                name, error);
            if (!number) {
                return std::nullopt;
            }
            const double value = number->To_double();
            if (!std::isfinite(value)) {
                error = name + " is too big";
                return std::nullopt;
            }
            return value;
        } catch (const std::runtime_error& parse_error) {
            error = parse_error.what();
            return std::nullopt;
        }
    }

    // One function: color, shown or not, the text and a button to remove it, the range of t for a curve, the error.
    // Returns true when it is removed.
    bool Draw_function_row(dGraph::Function& function, std::size_t index, const lang::Variables& variables, const std::string& error,
                           bool three_d, std::optional<std::size_t>& focus_function, const ui::Area_text* area,
                           const graph::Function_note* note) {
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

        // A curve (x(t), y(t)), or (x(t), y(t), z(t)) in 3D: the range of t. A parametric surface: the ranges of u and v.
        const auto parts = lang::Split_point(function.text);
        if (parts && parts->size() == (three_d ? 3u : 2u)) {
            const float indent = ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemSpacing.x * 2.0f;
            const float field_width = ImGui::GetFontSize() * 5.0f;
            const auto range_row = [&](const char* name, std::string& from, const char* from_hint, std::string& to, const char* to_hint) {
                ImGui::PushID(name);
                ImGui::AlignTextToFramePadding();
                ImGui::Text("%s from", name);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(field_width);
                ui::Highlighted_input("##from", from_hint, from, ImGuiInputTextFlags_None, ui::Resize_string_callback, &from, variables,
                                      std::nullopt);
                ImGui::SameLine();
                ImGui::TextUnformatted("to");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(field_width);
                ui::Highlighted_input("##to", to_hint, to, ImGuiInputTextFlags_None, ui::Resize_string_callback, &to, variables, std::nullopt);
                ImGui::PopID();
            };
            // Points like (1, 2) or [1, 2, 3], [2, 4, 5] do not read t: no range
            bool reads_t = true;
            try {
                const lang::Graph_trees trees = lang::Parse_graph_function(function.text, three_d);
                reads_t = graph::Reads_name({trees.x, trees.y, trees.z}, variables, graph::CURVE_VARIABLE);
            } catch (const std::exception&) {
                // An error: keep the range, its text may have been changed
            }
            ImGui::Indent(indent);
            if (three_d && lang::Is_parametric_surface_text(function.text)) {
                range_row("u", function.u_from, "0", function.u_to, "2*Pi");
                range_row("v", function.v_from, "0", function.v_to, "Pi");
            } else if (reads_t) {
                range_row("t", function.t_from, "0", function.t_to, "2*Pi");
            }
            ImGui::Unindent(indent);
        }

        // A function of x (2D): the area under it
        const std::optional<lang::Relation> relation = area != nullptr ? lang::Split_relation(function.text) : std::nullopt;
        if (area != nullptr && !parts && (!relation || relation->Is_function_of_x()) && function.text.find_first_not_of(" \t") != std::string::npos) {
            const float indent = ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemSpacing.x * 2.0f;
            const float field_width = ImGui::GetFontSize() * 4.5f;
            ImGui::Indent(indent);
            ImGui::Checkbox("Area", &function.area);
            ImGui::SetItemTooltip("Shade the area between the curve and the x axis, and show its integral");
            if (function.area) {
                ImGui::SameLine();
                ImGui::TextUnformatted("from");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(field_width);
                ui::Highlighted_input("##area_from", "0", function.area_from, ImGuiInputTextFlags_None, ui::Resize_string_callback,
                                      &function.area_from, variables, std::nullopt);
                ImGui::SameLine();
                ImGui::TextUnformatted("to");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(field_width);
                ui::Highlighted_input("##area_to", "1", function.area_to, ImGuiInputTextFlags_None, ui::Resize_string_callback,
                                      &function.area_to, variables, std::nullopt);
                if (!area->text.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, area->error ? ui::Colors().error : ui::Curve_color(function.color));
                    ImGui::TextWrapped("%s", area->text.c_str());
                    ImGui::PopStyleColor();
                }
            }
            ImGui::Unindent(indent);
        }

        if (!error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::Colors().error);
            ImGui::TextUnformatted(error.c_str());
            ImGui::PopStyleColor();
        } else if (note != nullptr && !note->text.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s (?)", note->text.c_str());
            ImGui::PopStyleColor();
            ImGui::SetItemTooltip("%s", note->detail.c_str());
        }
        ImGui::PopID();
        return remove;
    }
}

namespace ui {

    graph::Key_motion Read_graph_keys(bool three_d) {
        const ImGuiIO& io = ImGui::GetIO();
        graph::Key_motion keys;
        if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows | ImGuiFocusedFlags_NoPopupHierarchy) || io.WantTextInput || io.KeyCtrl || io.KeyAlt) {
            return keys;
        }
        const auto pair = [](ImGuiKey plus, ImGuiKey minus) {
            return (ImGui::IsKeyDown(plus) ? 1 : 0) - (ImGui::IsKeyDown(minus) ? 1 : 0);
        };
        const bool shift = three_d && io.KeyShift;
        const int zoom = pair(ImGuiKey_E, ImGuiKey_Q);
        (shift ? keys.picture : keys.zoom) = zoom;
        keys.right = pair(ImGuiKey_RightArrow, ImGuiKey_LeftArrow);
        (shift ? keys.lift : keys.forward) = pair(ImGuiKey_UpArrow, ImGuiKey_DownArrow);
        if (three_d) {
            keys.turn = pair(ImGuiKey_D, ImGuiKey_A);
            keys.tilt = pair(ImGuiKey_W, ImGuiKey_S);
        }
        return keys;
    }

    void Slider_panel::Draw(dGraph::Graph& graph, lang::Console& console, const std::vector<std::string>& names, bool ready) {
        if (this->playing && std::ranges::find(names, *this->playing) == names.end()) {
            this->playing.reset(); // Not used any more
        }
        if (std::ranges::find(names, this->error_name) == names.end()) {
            this->error.clear(); // Its slider is gone
        }
        if (names.empty()) {
            return;
        }
        const ImGuiIO& io = ImGui::GetIO();
        this->waited += io.DeltaTime;
        ImGui::Spacing();
        ImGui::TextUnformatted("Sliders");
        // Its own copy: setting a variable gives the console new ones
        const std::shared_ptr<const lang::Variables> snapshot = console.Get_session().Get_variables_snapshot();
        const lang::Variables& variables = *snapshot;
        const float range_width = ImGui::GetFontSize() * 4.0f;
        for (const std::string& name : names) {
            const auto found = variables.values.find(name);
            if (found == variables.values.end() || found->second.Is_list() || found->second.Is_complex()) {
                continue;
            }
            const double value = found->second.Get_number().To_double();
            if (!std::isfinite(value)) {
                continue;
            }
            auto slider = std::ranges::find(graph.sliders, name, &dGraph::Slider::name);
            if (slider == graph.sliders.end()) {
                const auto [from, to] = graph::Default_slider_range(value);
                graph.sliders.push_back(dGraph::Slider{name, from, to});
                slider = std::prev(graph.sliders.end());
            }
            // The variable gets the value rounded to about 1/10000 of the range, exactly as that decimal ("2.37")
            const auto set = [&](double new_value) {
                const std::string text = graph::Range_end_text(new_value, slider->to - slider->from);
                std::string ignored;
                const std::optional<num::Number> number = graph::Evaluate_range_end(*graph::Parse_range_end(text, name), variables,
                                                                                    graph::Graph_precision(FIELD_DIGITS), name, ignored);
                if (number) {
                    console.Set_variable(name, lang::Value(*number));
                }
            };
            ImGui::PushID(name.c_str());
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(name.c_str());
            ImGui::SameLine();
            const bool is_playing = this->playing == name;
            if (is_playing ? ImGui::Button("||") : ImGui::ArrowButton("##play", ImGuiDir_Right)) {
                if (is_playing) {
                    this->playing.reset();
                } else {
                    this->playing = name;
                    this->direction = value >= slider->to ? -1 : 1;
                    this->waited = 0.0;
                }
            }
            ImGui::SetItemTooltip(is_playing ? "Stop" : "Play: move %s back and forth", name.c_str());
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-FLT_MIN);
            double dragged = value;
            const std::string shown = graph::Range_end_text(value, slider->to - slider->from);
            if (ImGui::SliderScalar("##value", ImGuiDataType_Double, &dragged, &slider->from, &slider->to, shown.c_str())
                && dragged != value) {
                set(dragged);
            }
            if (is_playing && ready) {
                const graph::Slider_motion motion = graph::Animate_slider(value, this->direction, slider->from, slider->to,
                                                                          std::min(this->waited, MAX_PLAY_STEP));
                this->direction = motion.direction;
                this->waited = 0.0;
                set(motion.value);
            }

            // The range: "from" and "to", written in like the x and y fields
            ImGui::Indent(ImGui::GetFontSize() * 1.5f);
            std::array<std::string, 2>& texts = this->range_texts[name];
            const std::array<double, 2> ends = {slider->from, slider->to};
            for (std::size_t k = 0; k < 2; k++) {
                if (this->editing != std::pair(name, k)) {
                    texts[k] = graph::Range_end_text(ends[k], slider->to - slider->from);
                }
                if (k == 1) {
                    ImGui::SameLine();
                }
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled(k == 0 ? "from" : "to");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(range_width);
                Highlighted_input(k == 0 ? "##from" : "##to", "", texts[k], ImGuiInputTextFlags_None, Resize_string_callback, &texts[k],
                                  variables, std::nullopt);
                if (ImGui::IsItemActivated() && this->error_name == name) {
                    this->error.clear(); // A new try
                }
                if (ImGui::IsItemActive()) {
                    this->editing = std::pair(name, k);
                } else if (this->editing == std::pair(name, k)) {
                    this->editing.reset();
                }
                if (!ImGui::IsItemDeactivatedAfterEdit() || texts[k].find_first_not_of(' ') == std::string::npos) {
                    continue;
                }
                std::string field_error;
                const std::string field_name = name + (k == 0 ? " from" : " to");
                const std::optional<double> end = Field_value(texts[k], field_name, variables, field_error);
                const double from = k == 0 && end ? *end : slider->from;
                const double to = k == 1 && end ? *end : slider->to;
                this->error_name = name;
                if (!end) {
                    this->error = field_error;
                } else if (!(from < to)) {
                    this->error = name + " from must be smaller than " + name + " to";
                } else {
                    slider->from = from;
                    slider->to = to;
                    this->error.clear();
                }
            }
            ImGui::Unindent(ImGui::GetFontSize() * 1.5f);
            if (!this->error.empty() && this->error_name == name) {
                ImGui::PushStyleColor(ImGuiCol_Text, Colors().error);
                ImGui::TextWrapped("%s", this->error.c_str());
                ImGui::PopStyleColor();
            }
            ImGui::PopID();
        }
    }

    std::optional<Range_fields::Change> Range_fields::Draw(const std::array<double, 4>& ends, const lang::Variables& variables) {
        if (ends != this->error_ends) {
            this->error.clear();
        }
        const float field_width = ImGui::GetFontSize() * 5.0f;
        constexpr std::array<const char*, 4> NAMES = {"x from", "x to", "y from", "y to"};
        constexpr std::array<const char*, 4> IDS = {"##x_from", "##x_to", "##y_from", "##y_to"};
        std::optional<Change> change;
        for (std::size_t k = 0; k < 4; k++) {
            const bool y_axis = k >= 2;
            const bool to = k % 2 == 1;
            const std::size_t first = y_axis ? 2 : 0;
            if (this->editing != k) {
                this->texts[k] = graph::Range_end_text(ends[k], ends[first + 1] - ends[first]);
            }
            if (to) {
                ImGui::SameLine();
                ImGui::TextUnformatted("to");
            } else {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(NAMES[k]);
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(field_width);
            std::string& text = this->texts[k];
            Highlighted_input(IDS[k], "", text, ImGuiInputTextFlags_None, Resize_string_callback, &text, variables, std::nullopt);
            if (ImGui::IsItemActive()) {
                this->editing = k;
            } else if (this->editing == k) {
                this->editing.reset();
            }
            if (!ImGui::IsItemDeactivatedAfterEdit() || text.find_first_not_of(' ') == std::string::npos) {
                continue; // An emptied field shows the area again
            }
            // Left after a change: the other end stays
            std::string field_error;
            const std::optional<double> value = Field_value(text, NAMES[k], variables, field_error);
            if (!value) {
                this->error = field_error;
                continue;
            }
            const double from = to ? ends[k - 1] : *value;
            const double until = to ? *value : ends[k + 1];
            if (!(from < until)) {
                const std::string axis = y_axis ? "y" : "x";
                this->error = axis + " from must be smaller than " + axis + " to";
                continue;
            }
            change = Change{y_axis, from, until};
            this->error.clear();
        }
        this->error_ends = ends;
        if (!this->error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, Colors().error);
            ImGui::TextUnformatted(this->error.c_str());
            ImGui::PopStyleColor();
        }
        return change;
    }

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
                            bool three_d, std::optional<std::size_t>& focus_function, const std::vector<Area_text>* areas,
                            const std::vector<graph::Function_note>* notes) {
        std::optional<std::size_t> remove;
        for (std::size_t i = 0; i < graph.functions.size(); i++) {
            const std::string& error = i < errors.size() ? errors[i] : "";
            const Area_text* area = areas != nullptr && i < areas->size() ? &(*areas)[i] : nullptr;
            const graph::Function_note* note = notes != nullptr && i < notes->size() ? &(*notes)[i] : nullptr;
            if (Draw_function_row(graph.functions[i], i, variables, error, three_d, focus_function, area, note)) {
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

    bool Graph_window::Check_close() {
        this->focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        const bool close = this->close_requested || (this->focused && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_W));
        this->close_requested = false;
        return close;
    }

    void Graph_window::Update_history(dGraph::Graph& graph) {
        if (this->focused && !ImGui::GetIO().WantTextInput) { // In a text field, Ctrl+Z belongs to the field
            std::optional<std::vector<dGraph::Function>> changed;
            if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) {
                changed = this->history.Undo(graph.functions);
            } else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) {
                changed = this->history.Redo(graph.functions);
            }
            if (changed) {
                graph.functions = std::move(*changed);
            }
        }
        this->history.Observe(graph.functions, ImGui::IsAnyItemActive());
    }

    void Graph_window::Draw_undo_buttons(dGraph::Graph& graph) {
        std::optional<std::vector<dGraph::Function>> changed;
        ImGui::SameLine();
        ImGui::BeginDisabled(!this->history.Can_undo());
        if (ImGui::Button("Undo")) {
            changed = this->history.Undo(graph.functions);
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Undo the last change of the functions (Ctrl+Z)");
        ImGui::SameLine();
        ImGui::BeginDisabled(!this->history.Can_redo());
        if (ImGui::Button("Redo")) {
            changed = this->history.Redo(graph.functions);
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Do it again (Ctrl+Y)");
        if (changed) {
            graph.functions = std::move(*changed);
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
