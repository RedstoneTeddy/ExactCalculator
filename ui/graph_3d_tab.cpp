#include "graph_3d_tab.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "../graph/curves.hpp"
#include "../graph/view_3d.hpp"
#include "colors.hpp"
#include "highlighted_text.hpp"

// "Library-private" functions
namespace {
    // Digits of the points. A double has about 16, so more would not change the picture.
    constexpr std::int32_t GRAPH_DIGITS = 16;
    constexpr double AREA_PER_WHEEL_STEP = 0.85; // One step of the wheel shows 85 % of the x-y area
    constexpr double PICTURE_PER_WHEEL_STEP = 1.15; // Ctrl + wheel: the picture gets 15 % bigger
    constexpr double TRACE_DISTANCE = 6.0;          // Pixels from a curve to the mouse that still count

    ImU32 Shaded(const ImVec4& color, double shade) {
        const float factor = static_cast<float>(shade);
        return ImGui::GetColorU32(ImVec4(color.x * factor, color.y * factor, color.z * factor, 1.0f));
    }

    ImVec2 To_imgui(const graph::Point& point) {
        return ImVec2(static_cast<float>(point.x), static_cast<float>(point.y));
    }

    // "front": the edges in front of the surfaces are faint, so they do not cut through them
    void Draw_box_lines_3d(ImDrawList* draw_list, const std::vector<graph::Box_line>& lines, bool front) {
        const ImU32 grid = ImGui::GetColorU32(ui::Colors().grid);
        ImVec4 edge_color = ui::Colors().axis;
        edge_color.w *= front ? 0.35f : 1.0f;
        const ImU32 edge = ImGui::GetColorU32(edge_color);
        for (const graph::Box_line& line : lines) {
            draw_list->AddLine(To_imgui(line.from), To_imgui(line.to), line.edge ? edge : grid, 1.0f);
        }
    }

    void Draw_labels(ImDrawList* draw_list, const std::vector<graph::Box_label>& labels) {
        const ImU32 color = ImGui::GetColorU32(ui::Colors().axis_label);
        const ImU32 name_color = ImGui::GetColorU32(ui::Colors().box_text);
        const float gap = ImGui::GetFontSize() * 0.9f;
        for (const graph::Box_label& label : labels) {
            // The middle of the text a little away from the box, so it does not cover the edge
            const ImVec2 size = ImGui::CalcTextSize(label.text.c_str());
            const float x = static_cast<float>(label.at.x + label.away.x * (gap + size.x * 0.5f * std::fabs(label.away.x)));
            const float y = static_cast<float>(label.at.y + label.away.y * gap);
            draw_list->AddText(ImVec2(std::round(x - size.x / 2.0f), std::round(y - size.y / 2.0f)), label.name ? name_color : color,
                               label.text.c_str());
        }
    }
}

namespace ui {

    bool Graph_3d_tab::Scene_key::operator==(const Scene_key& other) const {
        const auto same_area = [](const graph::Screen_area& a, const graph::Screen_area& b) {
            return a.left == b.left && a.top == b.top && a.width == b.width && a.height == b.height;
        };
        const auto same_box = [](const graph::Box_3d& a, const graph::Box_3d& b) {
            return a.x_min == b.x_min && a.x_max == b.x_max && a.y_min == b.y_min && a.y_max == b.y_max && a.z_min == b.z_min
                && a.z_max == b.z_max;
        };
        return this->view == other.view && same_area(this->area, other.area) && same_box(this->box, other.box) && this->grid == other.grid
            && this->version == other.version && this->function_count == other.function_count && this->busy == other.busy;
    }

    Graph_3d_tab::Graph_3d_tab(int console_number, int graph_id)
        : console_number(console_number), graph_id(graph_id) {}

    bool Graph_3d_tab::Is_busy() const {
        return this->plotter.Is_busy() || this->picture_export.Is_busy();
    }

    bool Graph_3d_tab::Draw(lang::Console& console, const std::string& console_title, ImGuiID dock_id) {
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
        this->plotter.Set_input(inputs, graph->z_from, graph->z_to, console.Get_session().Get_variables_snapshot(),
                                graph::Graph_precision(GRAPH_DIGITS));
        this->plotter.Update();

        ImGui::SetNextWindowDockID(dock_id, ImGuiCond_FirstUseEver);
        if (this->focus_window) {
            ImGui::SetNextWindowFocus();
            this->focus_window = false;
        }
        bool open = true;
        const std::string title = graph::Graph_title(graph->functions);
        const std::string window_name = (title == "Graph" ? std::string("3D graph") : "3D: " + title) + " - " + console_title + "###graph_"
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

    void Graph_3d_tab::Draw_functions(dGraph::Graph& graph, const lang::Variables& variables) {
        ImGui::TextWrapped("Surfaces z = f(x, y), or curves (x(t), y(t), z(t))");
        Draw_function_list(graph, variables, this->plotter.Get_errors(), true, this->focus_function);

        // The z range: empty fields are chosen from the values
        ImGui::Spacing();
        const float field_width = ImGui::GetFontSize() * 5.0f;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("z from");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(field_width);
        Highlighted_input("##z_from", "auto", graph.z_from, ImGuiInputTextFlags_None, Resize_string_callback, &graph.z_from, variables,
                          std::nullopt);
        ImGui::SameLine();
        ImGui::TextUnformatted("to");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(field_width);
        Highlighted_input("##z_to", "auto", graph.z_to, ImGuiInputTextFlags_None, Resize_string_callback, &graph.z_to, variables,
                          std::nullopt);
        if (!this->plotter.Get_z_error().empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, Colors().error);
            ImGui::TextUnformatted(this->plotter.Get_z_error().c_str());
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("Reset view")) {
            graph.view_3d = dGraph::View_3d();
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
        ImGui::TextWrapped("Drag to turn, Shift + drag to move, mouse wheel to show more or less of x and y, Ctrl + wheel to make "
                           "the picture bigger. Variables and functions of the console can be used; x and y are the variables of "
                           "the graph. A curve is written like a point with three parts, (Cos(t), Sin(t), t/5), with the range of t "
                           "below it. An empty z field is chosen from the values.");
        ImGui::PopStyleColor();
        this->picture_export.Draw_dialog();
    }

    void Graph_3d_tab::Draw_canvas(dGraph::Graph& graph) {
        ImGui::BeginChild("canvas", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImVec2 size(std::max(ImGui::GetContentRegionAvail().x, 1.0f), std::max(ImGui::GetContentRegionAvail().y, 1.0f));
        const ImVec2 max(min.x + size.x, min.y + size.y);
        const graph::Screen_area area{min.x, min.y, size.x, size.y};

        // Turning, moving and zooming
        ImGui::InvisibleButton("area", size);
        const ImGuiIO& io = ImGui::GetIO();
        if (ImGui::IsItemActive() && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)) {
            graph.view_3d = io.KeyShift ? graph::Move_3d(graph.view_3d, area, io.MouseDelta.x, io.MouseDelta.y)
                                        : graph::Turn_3d(graph.view_3d, io.MouseDelta.x, io.MouseDelta.y);
        }
        const float wheel = io.MouseWheel != 0.0f ? io.MouseWheel : io.MouseWheelH;
        if (ImGui::IsItemHovered() && wheel != 0.0f) {
            this->used_wheel = true; // So Ctrl + wheel zooms here, and does not change the font size
            graph.view_3d = io.KeyCtrl ? graph::Zoom_picture_3d(graph.view_3d, std::pow(PICTURE_PER_WHEEL_STEP, wheel))
                                       : graph::Zoom_area_3d(graph.view_3d, std::pow(AREA_PER_WHEEL_STEP, wheel));
        }

        const std::size_t function_count = graph.functions.size();
        const graph::Grid_3d grid = graph::Get_grid_3d(graph.view_3d);
        const graph::Box_3d box = graph::Get_scene_box(this->plotter, function_count, grid, graph.view_3d);
        this->plotter.Request(grid, &box);
        const Scene_key key{graph.view_3d, area, box, grid, this->plotter.Get_version(), function_count, this->plotter.Is_busy()};
        if (!this->scene_key || !(*this->scene_key == key) || key.busy) {
            this->scene = graph::Build_scene(this->plotter, function_count, grid, graph.view_3d, area, box);
            this->scene_key = key;
        }
        const bool clean = this->picture_export.Is_picture_frame(!this->plotter.Is_busy(), min, max);

        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        draw_list->PushClipRect(min, max, true);
        draw_list->AddRectFilled(min, max, ImGui::GetColorU32(Colors().graph_background));
        const graph::Box_picture box_picture = graph::Get_box_picture(graph.view_3d, area, box, 5.0);
        Draw_box_lines_3d(draw_list, box_picture.back, false);

        // Without smoothed edges the triangles of a surface meet without thin gaps between them
        const ImDrawListFlags flags = draw_list->Flags;
        draw_list->Flags &= ~ImDrawListFlags_AntiAliasedFill;
        const float thickness = std::max(1.0f, ImGui::GetFontSize() / 7.0f);
        std::vector<ImVec2> points;
        for (const graph::Scene_item& item : this->scene) {
            const ImVec4 color = Curve_color(graph.functions[item.function].color);
            if (item.kind == graph::Scene_kind::LINE) {
                draw_list->AddLine(To_imgui(item.points[0]), To_imgui(item.points[1]), ImGui::GetColorU32(color), thickness);
                continue;
            }
            points.clear();
            for (const graph::Point& point : item.points) {
                points.push_back(To_imgui(point));
            }
            draw_list->AddConvexPolyFilled(points.data(), static_cast<int>(points.size()), Shaded(color, item.shade));
            for (const auto& [from, to] : item.grid_lines) {
                draw_list->AddLine(To_imgui(from), To_imgui(to), Shaded(color, item.shade * 0.6), 1.0f);
            }
        }
        draw_list->Flags = flags;

        Draw_box_lines_3d(draw_list, box_picture.front, true);
        Draw_labels(draw_list, box_picture.labels);

        const bool hovered = ImGui::IsItemHovered();
        const bool dragged = ImGui::IsItemActive();
        const float pad = ImGui::GetFontSize() * 0.6f;
        if (graph.legend) {
            Draw_legend(draw_list, ImVec2(max.x - pad, min.y + pad), graph.functions);
        }
        if (!clean) {
            if (hovered && !dragged) {
                this->Draw_trace(graph, box, area, draw_list);
            }
            if (this->plotter.Is_busy()) {
                const std::string text = std::format("Calculating ... {:.0f} %", this->plotter.Get_progress() * 100.0);
                Draw_box_text(draw_list, ImVec2(min.x + pad, max.y - pad - ImGui::GetFontSize()), text);
            }
        }
        draw_list->PopClipRect();
        ImGui::EndChild();
    }

    void Graph_3d_tab::Draw_trace(const dGraph::Graph& graph, const graph::Box_3d& box, const graph::Screen_area& area, ImDrawList* draw_list) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const std::optional<graph::Scene_hit> hit = graph::Find_hit(this->scene, mouse.x, mouse.y, TRACE_DISTANCE);
        if (!hit) {
            return;
        }
        const ImVec4 color = Curve_color(graph.functions[hit->function].color);
        const float radius = std::max(3.0f, ImGui::GetFontSize() * 0.2f);
        draw_list->AddCircleFilled(To_imgui(hit->screen), radius + 1.5f, ImGui::GetColorU32(Colors().graph_background));
        draw_list->AddCircleFilled(To_imgui(hit->screen), radius, ImGui::GetColorU32(color));

        // As many digits as about one pixel needs
        const double pixels = graph::Pixels_per_unit(graph.view_3d, area);
        const double step_xy = (box.x_max - box.x_min) / 2.0 / pixels;
        const double step_z = (box.z_max - box.z_min) / (2.0 * graph::BOX_HALF_HEIGHT) / pixels;
        const bool list = std::ranges::any_of(this->scene, [&](const graph::Scene_item& item) {
            return item.function == hit->function && item.item > 0;
        });
        const std::vector<Box_text> lines{
            Box_text{Function_label(graph.functions[hit->function].text, list ? std::optional<std::size_t>(hit->item) : std::nullopt), color},
            Box_text{"x = " + graph::Axis_label(hit->point.x, step_xy) + "   y = " + graph::Axis_label(hit->point.y, step_xy)},
            Box_text{"z = " + graph::Axis_label(hit->point.z, step_z)}};
        const float pad = ImGui::GetFontSize() * 0.6f;
        Draw_box_lines(draw_list, ImVec2(static_cast<float>(area.left) + pad, static_cast<float>(area.top) + pad), lines);
    }

    void Graph_3d_tab::Save_picture(const engine::Window& window) {
        this->picture_export.Save(window);
    }
}
