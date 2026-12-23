#include "graph_tab.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>

#include "../graph/curves.hpp"
#include "../graph/markers.hpp"
#include "../graph/graph_view.hpp"
#include "../language/commands.hpp"
#include "colors.hpp"
#include "graph_tools.hpp"

// "Library-private" functions
namespace {
    // Digits of the curves. A double has about 16, so more would not change the picture.
    constexpr std::int32_t GRAPH_DIGITS = 16;
    constexpr float ZOOM_PER_WHEEL_STEP = 0.85f; // One step of the wheel shows 85 % of the area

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
}

namespace ui {

    Graph_tab::Graph_tab(int console_number, int graph_id)
        : console_number(console_number), graph_id(graph_id) {}

    bool Graph_tab::Is_busy() const {
        return this->plotter.Is_busy() || this->picture_export.Is_busy();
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
        if (!canvas_drawn) {
            this->picture_export.Not_drawn();
        }
        return open;
    }

    void Graph_tab::Draw_functions(dGraph::Graph& graph, const lang::Variables& variables) {
        ImGui::TextUnformatted("Functions of x, or curves (x(t), y(t))");
        Draw_function_list(graph, variables, this->plotter.Get_errors(), false, this->focus_function);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("Reset view")) {
            graph.view = dGraph::View();
        }
        ImGui::SameLine();
        if (ImGui::Button("Export PNG ...")) {
            this->picture_export.Open();
        }
        ImGui::Checkbox("Legend", &graph.legend);
        ImGui::SetItemTooltip("The functions and their colors at the top right of the graph, also in the PNG");
        this->picture_export.Draw_status();
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, Colors().note);
        ImGui::TextWrapped("Drag to move, mouse wheel to zoom (with Shift only x, with Ctrl only y). "
                           "Variables and functions of the console can be used; x is the variable of the graph. "
                           "A curve is written like a point, (Cos(t), Sin(t)), with the range of t below it. "
                           "Zeros, crossings, minima and maxima are marked: the mouse on a mark shows its exact place.");
        ImGui::PopStyleColor();
        this->picture_export.Draw_dialog();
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
        const bool clean = this->picture_export.Is_picture_frame(!this->plotter.Is_busy(), min, max);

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
            Draw_legend(draw_list, ImVec2(max.x - pad, min.y + pad), graph.functions);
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

        std::vector<Box_text> lines{Box_text{"x = " + graph::Axis_label(x, graph.view.scale_x) + "   y = "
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
            lines.push_back(Box_text{Function_label(graph.functions[point.function].text, list ? std::optional<std::size_t>(point.item) : std::nullopt)
                                     + " = " + graph::Axis_label(point.y, graph.view.scale_y), color});
        }
        const float pad = ImGui::GetFontSize() * 0.6f;
        Draw_box_lines(draw_list, ImVec2(static_cast<float>(area.left) + pad, top + pad), lines);
    }

    void Graph_tab::Save_picture(const engine::Window& window) {
        this->picture_export.Save(window);
    }
}
