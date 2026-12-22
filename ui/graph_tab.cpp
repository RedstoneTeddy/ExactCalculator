#include "graph_tab.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <format>

#include "../graph/curves.hpp"
#include "../graph/markers.hpp"
#include "../graph/graph_view.hpp"
#include "../language/commands.hpp"
#include "../utilities/file_handler.hpp"
#include "../utilities/png_file.hpp"
#include "colors.hpp"
#include "highlighted_text.hpp"

// "Library-private" functions
namespace {
    const char* const EXPORT_TITLE = "Export PNG";
    // Digits of the curves. A double has about 16, so more would not change the picture.
    constexpr std::int32_t GRAPH_DIGITS = 16;
    constexpr float ZOOM_PER_WHEEL_STEP = 0.85f; // One step of the wheel shows 85 % of the area

    // ImGui only knows char buffers. This lets an input field grow a std::string.
    int Input_callback(ImGuiInputTextCallbackData* data) {
        if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
            std::string* text = static_cast<ui::Graph_tab*>(data->UserData)->Resize_target();
            text->resize(static_cast<std::size_t>(data->BufTextLen));
            data->Buf = text->data();
        }
        return 0;
    }

    // The first color no function uses yet, so a new curve looks different
    int Free_color(const std::vector<dGraph::Function>& functions) {
        for (int color = 0; color < dGraph::COLOR_COUNT; color++) {
            if (std::ranges::none_of(functions, [&](const dGraph::Function& f) { return f.color == color; })) {
                return color;
            }
        }
        return static_cast<int>(functions.size() % dGraph::COLOR_COUNT);
    }

    ImVec4 Curve_color(int color) {
        return ui::Colors().curves[static_cast<std::size_t>(std::clamp(color, 0, dGraph::COLOR_COUNT - 1))];
    }

    void Draw_grid(ImDrawList* draw_list, const dGraph::View& view, const graph::Screen_area& area) {
        const float font = ImGui::GetFontSize();
        const double left = graph::To_plane_x(view, area, area.left);
        const double right = graph::To_plane_x(view, area, area.left + area.width);
        const double bottom = graph::To_plane_y(view, area, area.top + area.height);
        const double top = graph::To_plane_y(view, area, area.top);
        const double step_x = graph::Nice_step(right - left, area.width / (font * 6.0));
        const double step_y = graph::Nice_step(top - bottom, area.height / (font * 3.5));
        const std::vector<double> lines_x = graph::Grid_lines(left, right, step_x);
        const std::vector<double> lines_y = graph::Grid_lines(bottom, top, step_y);

        const ImU32 grid = ImGui::GetColorU32(ui::Colors().grid);
        const ImU32 axis = ImGui::GetColorU32(ui::Colors().axis);
        const ImU32 label = ImGui::GetColorU32(ui::Colors().axis_label);
        const float area_left = static_cast<float>(area.left);
        const float area_top = static_cast<float>(area.top);
        const float area_right = static_cast<float>(area.left + area.width);
        const float area_bottom = static_cast<float>(area.top + area.height);
        for (double x : lines_x) {
            const float screen_x = std::round(static_cast<float>(graph::To_screen_x(view, area, x))) + 0.5f;
            draw_list->AddLine(ImVec2(screen_x, area_top), ImVec2(screen_x, area_bottom), grid);
        }
        for (double y : lines_y) {
            const float screen_y = std::round(static_cast<float>(graph::To_screen_y(view, area, y))) + 0.5f;
            draw_list->AddLine(ImVec2(area_left, screen_y), ImVec2(area_right, screen_y), grid);
        }

        // The axes, and the labels next to them. An axis outside the area: the labels stay at the edge.
        const float axis_x = std::round(static_cast<float>(graph::To_screen_x(view, area, 0.0))) + 0.5f;
        const float axis_y = std::round(static_cast<float>(graph::To_screen_y(view, area, 0.0))) + 0.5f;
        if (axis_x >= area_left && axis_x <= area_right) {
            draw_list->AddLine(ImVec2(axis_x, area_top), ImVec2(axis_x, area_bottom), axis);
        }
        if (axis_y >= area_top && axis_y <= area_bottom) {
            draw_list->AddLine(ImVec2(area_left, axis_y), ImVec2(area_right, axis_y), axis);
        }
        const float gap = font * 0.25f;
        const float label_y = std::clamp(axis_y + gap, area_top + gap, area_bottom - font - gap);
        for (double x : lines_x) {
            if (x == 0.0) {
                continue;
            }
            const std::string text = graph::Axis_label(x, step_x);
            const float width = ImGui::CalcTextSize(text.c_str()).x;
            const float screen_x = static_cast<float>(graph::To_screen_x(view, area, x));
            const float label_x = std::clamp(screen_x - width / 2.0f, area_left + gap, area_right - width - gap);
            draw_list->AddText(ImVec2(label_x, label_y), label, text.c_str());
        }
        for (double y : lines_y) {
            if (y == 0.0) {
                continue;
            }
            const std::string text = graph::Axis_label(y, step_y);
            const float width = ImGui::CalcTextSize(text.c_str()).x;
            const float label_x = std::clamp(axis_x - gap - width, area_left + gap, area_right - width - gap);
            const float screen_y = static_cast<float>(graph::To_screen_y(view, area, y));
            draw_list->AddText(ImVec2(label_x, screen_y - font / 2.0f), label, text.c_str());
        }
        if (axis_x >= area_left && axis_x <= area_right && axis_y >= area_top && axis_y <= area_bottom) {
            draw_list->AddText(ImVec2(axis_x - gap - ImGui::CalcTextSize("0").x, axis_y + gap), label, "0");
        }
    }

    struct Box_line {
        std::string text;
        ImVec4 color = ui::Colors().box_text;
        bool swatch = false; // A short line in the color before the text (the legend)
    };

    // Lines of text with a dark box behind them, so they can be read over the curves. "corner" is the top left
    // corner of the text, or its top right corner when "right" is true.
    void Draw_box_lines(ImDrawList* draw_list, ImVec2 corner, const std::vector<Box_line>& lines, bool right = false) {
        if (lines.empty()) {
            return;
        }
        const float font = ImGui::GetFontSize();
        const float swatch_width = font * 1.2f;
        float width = 0.0f;
        for (const Box_line& line : lines) {
            width = std::max(width, ImGui::CalcTextSize(line.text.c_str()).x + (line.swatch ? swatch_width + font * 0.4f : 0.0f));
        }
        const float line_height = ImGui::GetTextLineHeightWithSpacing();
        const float height = line_height * static_cast<float>(lines.size()) - (line_height - font);
        const ImVec2 position(right ? corner.x - width : corner.x, corner.y);
        const float pad = font * 0.3f;
        draw_list->AddRectFilled(ImVec2(position.x - pad, position.y - pad), ImVec2(position.x + width + pad, position.y + height + pad),
                                 ImGui::GetColorU32(ui::Colors().box_background), 4.0f);
        float y = position.y;
        for (const Box_line& line : lines) {
            float x = position.x;
            if (line.swatch) {
                const float middle = std::round(y + font / 2.0f);
                draw_list->AddLine(ImVec2(x, middle), ImVec2(x + swatch_width, middle), ImGui::GetColorU32(line.color),
                                   std::max(2.0f, font / 7.0f));
                x += swatch_width + font * 0.4f;
            }
            draw_list->AddText(ImVec2(x, y), ImGui::GetColorU32(line.swatch ? ui::Colors().box_text : line.color), line.text.c_str());
            y += line_height;
        }
    }

    void Draw_box_text(ImDrawList* draw_list, ImVec2 position, const std::string& text) {
        Draw_box_lines(draw_list, position, {Box_line{text}});
    }

    // The text of a function for the legend and the trace: without spaces at the ends, cut after about 30 letters.
    // "item": the item of a list, shown as "[1]" when the function gives more than one curve.
    std::string Function_label(const std::string& text, std::optional<std::size_t> item = std::nullopt) {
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
}

namespace ui {

    Graph_tab::Graph_tab(int console_number, int graph_id)
        : console_number(console_number), graph_id(graph_id) {
        const char* const name = "graph";
        std::strncpy(this->export_name.data(), name, this->export_name.size() - 1);
    }

    bool Graph_tab::Is_busy() const {
        return this->plotter.Is_busy() || this->export_step != Export_step::NONE;
    }

    bool Graph_tab::Draw(lang::Console& console, const std::string& console_title, ImGuiID dock_id) {
        this->used_wheel = false;
        dGraph::Graph* graph = console.Find_graph(this->graph_id);
        if (graph == nullptr) {
            return false;
        }
        // Hidden functions are left out (an empty text), so they cost no time
        std::vector<graph::Function_input> inputs;
        for (const dGraph::Function& function : graph->functions) {
            inputs.push_back(function.visible ? graph::Function_input{function.text, function.t_from, function.t_to} : graph::Function_input{});
        }
        this->plotter.Set_input(inputs, console.Get_session().Get_variables_snapshot(), graph::Graph_precision(GRAPH_DIGITS));
        this->plotter.Update();

        ImGui::SetNextWindowDockID(dock_id, ImGuiCond_FirstUseEver);
        if (this->focus_window) {
            ImGui::SetNextWindowFocus();
            this->focus_window = false;
        }
        bool open = true;
        const std::string window_name = graph::Graph_title(graph->functions) + " - " + console_title + "###graph_"
                                      + std::to_string(this->console_number) + "_" + std::to_string(this->graph_id);
        bool canvas_drawn = false;
        if (ImGui::Begin(window_name.c_str(), &open)) {
            const float panel_width = ImGui::GetFontSize() * 20.0f;
            ImGui::BeginChild("functions", ImVec2(panel_width, 0), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
            this->Draw_functions(*graph, console.Get_session().Get_variables());
            ImGui::EndChild();
            ImGui::SameLine();
            this->Draw_canvas(*graph);
            canvas_drawn = true;
        }
        ImGui::End();
        if (!canvas_drawn && this->export_step == Export_step::CAPTURE) {
            this->export_step = Export_step::WAITING; // Another tab is in front: wait until this one is shown again
        }
        return open;
    }

    void Graph_tab::Draw_functions(dGraph::Graph& graph, const lang::Variables& variables) {
        ImGui::TextUnformatted("Functions of x, or curves (x(t), y(t))");
        std::optional<std::size_t> remove;
        for (std::size_t i = 0; i < graph.functions.size(); i++) {
            bool remove_this = false;
            this->Draw_function_row(graph, i, variables, remove_this);
            if (remove_this) {
                remove = i;
            }
        }
        if (remove) {
            graph.functions.erase(graph.functions.begin() + static_cast<std::ptrdiff_t>(*remove));
        }
        if (ImGui::Button("+ Add function")) {
            graph.functions.push_back(dGraph::Function{"", Free_color(graph.functions), true});
            this->focus_function = graph.functions.size() - 1;
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("Reset view")) {
            graph.view = dGraph::View();
        }
        ImGui::SameLine();
        if (ImGui::Button("Export PNG ...")) {
            this->open_export_dialog = true;
        }
        ImGui::Checkbox("Legend", &graph.legend);
        ImGui::SetItemTooltip("The functions and their colors at the top right of the graph, also in the PNG");
        if (this->export_step != Export_step::NONE) {
            ImGui::TextDisabled("Saving the picture when the curves are done ...");
        } else if (!this->export_message.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, this->export_failed ? Colors().error : Colors().info);
            ImGui::TextWrapped("%s", this->export_message.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, Colors().note);
        ImGui::TextWrapped("Drag to move, mouse wheel to zoom (with Shift only x, with Ctrl only y). "
                           "Variables and functions of the console can be used; x is the variable of the graph. "
                           "A curve is written like a point, (Cos(t), Sin(t)), with the range of t below it. "
                           "Zeros, crossings, minima and maxima are marked: the mouse on a mark shows its exact place.");
        ImGui::PopStyleColor();
        this->Draw_export_dialog();
    }

    void Graph_tab::Draw_function_row(dGraph::Graph& graph, std::size_t index, const lang::Variables& variables, bool& remove) {
        dGraph::Function& function = graph.functions[index];
        ImGui::PushID(static_cast<int>(index));

        // The color: a click chooses another one
        if (ImGui::ColorButton("##color", Curve_color(function.color), ImGuiColorEditFlags_NoTooltip,
                               ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()))) {
            ImGui::OpenPopup("colors");
        }
        if (ImGui::BeginPopup("colors")) {
            for (int color = 0; color < dGraph::COLOR_COUNT; color++) {
                ImGui::PushID(color);
                if (color > 0) {
                    ImGui::SameLine();
                }
                if (ImGui::ColorButton("##choice", Curve_color(color), ImGuiColorEditFlags_NoTooltip)) {
                    function.color = color;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopID();
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::Checkbox("##visible", &function.visible);
        ImGui::SetItemTooltip("Show or hide the curve");
        ImGui::SameLine();

        const float remove_width = ImGui::GetFrameHeight();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - remove_width - ImGui::GetStyle().ItemSpacing.x);
        if (this->focus_function == index) {
            ImGui::SetKeyboardFocusHere();
            this->focus_function.reset();
        }
        this->resize_target = &function.text;
        Highlighted_input("##text", "x^2", function.text, ImGuiInputTextFlags_None, Input_callback, this, variables, std::nullopt);
        ImGui::SameLine();
        if (ImGui::Button("x", ImVec2(remove_width, 0))) {
            remove = true;
        }
        ImGui::SetItemTooltip("Remove this function");

        // A curve (x(t), y(t)): the range of t
        if (lang::Split_curve(function.text)) {
            const float indent = ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemSpacing.x * 2.0f;
            const float field_width = ImGui::GetFontSize() * 5.0f;
            ImGui::Indent(indent);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("t from");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(field_width);
            this->resize_target = &function.t_from;
            Highlighted_input("##from", "0", function.t_from, ImGuiInputTextFlags_None, Input_callback, this, variables, std::nullopt);
            ImGui::SameLine();
            ImGui::TextUnformatted("to");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(field_width);
            this->resize_target = &function.t_to;
            Highlighted_input("##to", "2*Pi", function.t_to, ImGuiInputTextFlags_None, Input_callback, this, variables, std::nullopt);
            ImGui::Unindent(indent);
        }

        const std::vector<std::string>& errors = this->plotter.Get_errors();
        if (index < errors.size() && !errors[index].empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, Colors().error);
            ImGui::TextUnformatted(errors[index].c_str());
            ImGui::PopStyleColor();
        }
        ImGui::PopID();
    }

    void Graph_tab::Draw_export_dialog() {
        if (this->open_export_dialog) {
            ImGui::OpenPopup(EXPORT_TITLE);
        }
        const bool just_opened = this->open_export_dialog;
        this->open_export_dialog = false;
        if (!ImGui::BeginPopupModal(EXPORT_TITLE, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }
        ImGui::TextUnformatted("Name of the picture:");
        if (just_opened) {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 25.0f);
        const bool enter = ImGui::InputText("##name", this->export_name.data(), this->export_name.size(),
                                            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        const std::filesystem::path folder = graph::Get_default_graphs_folder();
        ImGui::TextDisabled("Saved in %s (a full path works too)", util::Path_to_text(folder).c_str());
        ImGui::TextDisabled("The picture shows the curves as they are on the screen now.");
        const std::string name = this->export_name.data();
        if ((ImGui::Button("Save") || enter) && !name.empty()) {
            this->export_path = graph::Get_png_path(folder, name);
            this->export_step = Export_step::WAITING;
            this->export_frame = ImGui::GetFrameCount() + 2; // The dialog is still drawn in this frame
            this->export_message.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void Graph_tab::Draw_canvas(dGraph::Graph& graph) {
        ImGui::BeginChild("canvas", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImVec2 size(std::max(ImGui::GetContentRegionAvail().x, 1.0f), std::max(ImGui::GetContentRegionAvail().y, 1.0f));
        const ImVec2 max(min.x + size.x, min.y + size.y);
        const graph::Screen_area area{min.x, min.y, size.x, size.y};

        // Moving and zooming
        ImGui::InvisibleButton("area", size);
        const ImGuiIO& io = ImGui::GetIO();
        if (ImGui::IsItemActive() && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)) {
            graph.view = graph::Move_by_pixels(graph.view, io.MouseDelta.x, io.MouseDelta.y);
        }
        const float wheel = io.MouseWheel != 0.0f ? io.MouseWheel : io.MouseWheelH;
        if (ImGui::IsItemHovered() && wheel != 0.0f) {
            this->used_wheel = true; // So Ctrl + wheel zooms y here, and does not change the font size
            const double factor = std::pow(ZOOM_PER_WHEEL_STEP, wheel);
            const double factor_x = io.KeyCtrl ? 1.0 : factor;
            const double factor_y = io.KeyShift ? 1.0 : factor;
            graph.view = graph::Zoom_at(graph.view, area, io.MousePos.x, io.MousePos.y, factor_x, factor_y);
        }

        const graph::Sample_range range = graph::Get_sample_range(graph.view, area);
        this->plotter.Request(range, &graph.view, &area);
        if (this->export_step == Export_step::WAITING && !this->plotter.Is_busy() && ImGui::GetFrameCount() >= this->export_frame) {
            this->export_step = Export_step::CAPTURE; // This frame is the picture: no mouse coordinates in it
            this->capture_min = min;
            this->capture_max = max;
        }
        const bool clean = this->export_step == Export_step::CAPTURE;

        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        draw_list->PushClipRect(min, max, true);
        draw_list->AddRectFilled(min, max, ImGui::GetColorU32(Colors().graph_background));
        Draw_grid(draw_list, graph.view, area);

        const float thickness = std::max(1.0f, ImGui::GetFontSize() / 9.0f);
        std::vector<ImVec2> points;
        for (std::size_t i = 0; i < graph.functions.size(); i++) {
            if (!graph.functions[i].visible) {
                continue;
            }
            const ImU32 color = ImGui::GetColorU32(Curve_color(graph.functions[i].color));
            for (const graph::Polyline& line : graph::Get_curves(this->plotter, i, range, graph.view, area)) {
                points.clear();
                for (const graph::Point& point : line) {
                    points.emplace_back(static_cast<float>(point.x), static_cast<float>(point.y));
                }
                draw_list->AddPolyline(points.data(), static_cast<int>(points.size()), color, ImDrawFlags_None, thickness);
            }
        }

        const bool hovered = ImGui::IsItemHovered();
        const bool dragged = ImGui::IsItemActive(); // Read before the tooltip of a marker, which is another window
        this->Draw_markers(graph, range, area, draw_list, hovered && !clean);
        const float pad = ImGui::GetFontSize() * 0.6f;
        if (graph.legend) {
            std::vector<Box_line> legend;
            for (const dGraph::Function& function : graph.functions) {
                if (function.visible && function.text.find_first_not_of(" \t") != std::string::npos) {
                    legend.push_back(Box_line{Function_label(function.text), Curve_color(function.color), true});
                }
            }
            Draw_box_lines(draw_list, ImVec2(max.x - pad, min.y + pad), legend, true);
        }
        if (!clean) {
            if (hovered && !dragged) {
                this->Draw_trace(graph, range, area, draw_list);
            }
            if (this->plotter.Is_busy()) {
                const std::string text = std::format("Calculating ... {:.0f} %", this->plotter.Get_progress() * 100.0);
                Draw_box_text(draw_list, ImVec2(min.x + pad, max.y - pad - ImGui::GetFontSize()), text);
            }
        }
        draw_list->PopClipRect();
        ImGui::EndChild();
    }

    void Graph_tab::Draw_markers(const dGraph::Graph& graph, const graph::Sample_range& range, const graph::Screen_area& area,
                                 ImDrawList* draw_list, bool hovered) {
        const std::vector<graph::Marker> markers = graph::Find_markers(this->plotter, graph.functions, range, graph.view, area);
        const float radius = std::max(3.0f, ImGui::GetFontSize() * 0.22f);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const graph::Marker* under_mouse = nullptr;
        float best_distance = radius * 2.0f;
        for (const graph::Marker& marker : markers) {
            const ImVec2 center(static_cast<float>(marker.point.x), static_cast<float>(marker.point.y));
            // A zero, minimum or maximum in the color of its curve, a crossing in gray: all hollow, so the curve
            // stays visible. A ring for a zero or crossing, a triangle for a maximum (up) or minimum (down).
            const ImVec4 color = marker.other ? Colors().axis_label : Curve_color(graph.functions[marker.function].color);
            const float line = std::max(1.5f, radius / 2.5f);
            if (marker.kind == graph::Marker_kind::MAXIMUM || marker.kind == graph::Marker_kind::MINIMUM) {
                const float size = radius * 1.25f;
                const float tip = marker.kind == graph::Marker_kind::MAXIMUM ? -size : size;
                const ImVec2 a(center.x, center.y + tip);
                const ImVec2 b(center.x - size, center.y - tip * 0.6f);
                const ImVec2 c(center.x + size, center.y - tip * 0.6f);
                draw_list->AddTriangleFilled(a, b, c, ImGui::GetColorU32(Colors().graph_background));
                draw_list->AddTriangle(a, b, c, ImGui::GetColorU32(color), line);
            } else {
                draw_list->AddCircleFilled(center, radius, ImGui::GetColorU32(Colors().graph_background));
                draw_list->AddCircle(center, radius, ImGui::GetColorU32(color), 0, line);
            }
            const float distance = std::hypot(mouse.x - center.x, mouse.y - center.y);
            if (hovered && distance <= best_distance) {
                best_distance = distance;
                under_mouse = &marker;
            }
        }
        if (under_mouse == nullptr) {
            return;
        }
        const graph::Marker& marker = *under_mouse;
        const ImVec2 center(static_cast<float>(marker.point.x), static_cast<float>(marker.point.y));
        draw_list->AddCircle(center, radius * 1.8f, ImGui::GetColorU32(Colors().input), 0, 1.5f);

        // The exact place: calculated once, when the mouse first comes to it
        if (this->marker_values_version != this->plotter.Get_version()) {
            this->marker_values.clear();
            this->marker_values_version = this->plotter.Get_version();
        }
        const Marker_key key{marker.function, marker.item, marker.other.value_or(SIZE_MAX), marker.other_item, marker.index,
                             marker.on_point, range.level, static_cast<int>(marker.kind)};
        auto found = this->marker_values.find(key);
        if (found == this->marker_values.end()) {
            found = this->marker_values.emplace(key, graph::Get_marker_value(this->plotter, marker, range.level)).first;
        }
        const auto label = [&](std::size_t function, std::size_t item) {
            const bool list = std::ranges::any_of(graph::Get_trace(this->plotter, graph.functions, range,
                                                                   graph::To_plane_x(graph.view, area, marker.point.x)),
                                                  [&](const graph::Trace_point& point) { return point.function == function && point.item > 0; });
            return Function_label(graph.functions[function].text, list ? std::optional<std::size_t>(item) : std::nullopt);
        };
        ImGui::BeginTooltip();
        switch (marker.kind) {
            case graph::Marker_kind::CROSSING:
                ImGui::Text("%s and %s cross", label(marker.function, marker.item).c_str(), label(*marker.other, marker.other_item).c_str());
                break;
            case graph::Marker_kind::MINIMUM:
                ImGui::Text("Minimum of %s", label(marker.function, marker.item).c_str());
                break;
            case graph::Marker_kind::MAXIMUM:
                ImGui::Text("Maximum of %s", label(marker.function, marker.item).c_str());
                break;
            default:
                ImGui::Text("Zero of %s", label(marker.function, marker.item).c_str());
                break;
        }
        if (found->second) {
            ImGui::TextUnformatted(found->second->x.c_str());
            ImGui::TextUnformatted(found->second->y.c_str());
        } else {
            ImGui::TextDisabled("Could not be found more exactly");
        }
        ImGui::EndTooltip();
    }

    void Graph_tab::Draw_trace(const dGraph::Graph& graph, const graph::Sample_range& range, const graph::Screen_area& area,
                               ImDrawList* draw_list) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const double x = graph::To_plane_x(graph.view, area, mouse.x);
        const double y = graph::To_plane_y(graph.view, area, mouse.y);
        const float top = static_cast<float>(area.top);
        const float bottom = static_cast<float>(area.top + area.height);
        draw_list->AddLine(ImVec2(mouse.x, top), ImVec2(mouse.x, bottom), ImGui::GetColorU32(Colors().grid), 1.0f);

        std::vector<Box_line> lines{Box_line{"x = " + graph::Axis_label(x, graph.view.scale_x) + "   y = "
                                             + graph::Axis_label(y, graph.view.scale_y)}};
        const std::vector<graph::Trace_point> points = graph::Get_trace(this->plotter, graph.functions, range, x);
        const float radius = std::max(3.0f, ImGui::GetFontSize() * 0.2f);
        for (const graph::Trace_point& point : points) {
            const bool list = std::ranges::any_of(points, [&](const graph::Trace_point& other) {
                return other.function == point.function && other.item > 0;
            });
            const ImVec4 color = Curve_color(graph.functions[point.function].color);
            const float screen_y = static_cast<float>(graph::To_screen_y(graph.view, area, point.y));
            if (screen_y >= top && screen_y <= bottom) {
                draw_list->AddCircleFilled(ImVec2(mouse.x, screen_y), radius, ImGui::GetColorU32(color));
            }
            lines.push_back(Box_line{Function_label(graph.functions[point.function].text, list ? std::optional<std::size_t>(point.item) : std::nullopt)
                                     + " = " + graph::Axis_label(point.y, graph.view.scale_y), color});
        }
        const float pad = ImGui::GetFontSize() * 0.6f;
        Draw_box_lines(draw_list, ImVec2(static_cast<float>(area.left) + pad, top + pad), lines);
    }

    void Graph_tab::Save_picture(const engine::Window& window) {
        if (this->export_step != Export_step::CAPTURE) {
            return;
        }
        this->export_step = Export_step::NONE;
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
            std::filesystem::create_directories(this->export_path.parent_path());
            util::Write_png(this->export_path, width, height, pixels);
            this->export_message = "Saved as " + util::Path_to_text(this->export_path);
            this->export_failed = false;
        } catch (const std::exception& e) {
            this->export_message = std::string("Could not save the picture: ") + e.what();
            this->export_failed = true;
        }
    }
}
