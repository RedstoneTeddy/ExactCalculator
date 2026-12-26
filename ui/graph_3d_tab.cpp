#include "graph_3d_tab.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "../graph/curves.hpp"
#include "../graph/scene_mesh.hpp"
#include "../graph/view_3d.hpp"
#include "../language/commands.hpp"
#include "colors.hpp"
#include "highlighted_text.hpp"

// "Library-private" functions
namespace {
    // Digits of the points. A double has about 16, so more would not change the picture.
    constexpr std::int32_t GRAPH_DIGITS = 16;
    constexpr double AREA_PER_WHEEL_STEP = 0.85; // One step of the wheel shows 85 % of the x-y area
    constexpr double PICTURE_PER_WHEEL_STEP = 1.15; // Ctrl + wheel: the picture gets 15 % bigger
    constexpr double TRACE_DISTANCE = 6.0;          // Pixels from a curve to the mouse that still count
    constexpr double CONTOUR_COUNT = 10.0;          // About this many contour lines from the bottom to the top of the box
    constexpr float DOT_RADIUS = 2.0f;              // A curve at one place, like (1, 2, 3): a dot, in line widths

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
            && this->version == other.version && this->implicit_version == other.implicit_version
            && this->function_count == other.function_count && this->busy == other.busy
            && this->min_step == other.min_step;
    }

    Graph_3d_tab::Graph_3d_tab(int console_number, int graph_id)
        : console_number(console_number), graph_id(graph_id) {}

    bool Graph_3d_tab::Is_busy() const {
        return this->Is_calculating() || this->picture_export.Is_busy() || this->keys_held || this->slider_panel.Is_playing();
    }

    void Graph_3d_tab::Set_inputs(const dGraph::Graph& graph, lang::Console& console) {
        // Hidden functions are left out (an empty text), so they cost no time. An equation goes to the implicit
        // plotter, "z = f(x, y)" to the plotter as f(x, y).
        const std::shared_ptr<const lang::Variables> variables = console.Get_session().Get_variables_snapshot();
        const std::size_t count = graph.functions.size();
        std::vector<graph::Function_input> inputs(count);
        std::vector<std::string> differences(count);
        std::vector<std::string> relation_errors(count);
        for (std::size_t i = 0; i < count; i++) {
            const dGraph::Function& function = graph.functions[i];
            const std::optional<lang::Relation> relation = lang::Split_relation(function.text);
            if (relation) {
                relation_errors[i] = lang::Relation_error(function.text, *relation, true, variables.get());
            }
            if (!function.visible || !relation_errors[i].empty()) {
                continue;
            }
            const graph::Function_input input{function.text, function.t_from, function.t_to, function.u_from,
                                              function.u_to, function.v_from, function.v_to};
            if (relation && relation->Is_function_of_xy()) {
                inputs[i] = input;
                inputs[i].text = relation->right;
            } else if (relation) {
                differences[i] = relation->Difference();
            } else {
                inputs[i] = input;
            }
        }
        this->plotter.Set_input(inputs, graph.z_from, graph.z_to, variables, graph::Graph_precision(GRAPH_DIGITS));
        this->plotter.Update();
        this->implicit.Set_input(differences, variables, graph::Graph_precision(GRAPH_DIGITS));
        this->implicit.Update();

        this->errors = relation_errors;
        for (std::size_t i = 0; i < count; i++) {
            for (const std::vector<std::string>* others : {&this->implicit.Get_errors(), &this->plotter.Get_errors()}) {
                if (this->errors[i].empty() && i < others->size()) {
                    this->errors[i] = (*others)[i];
                }
            }
        }
        this->slider_names = this->plotter.Get_slider_names();
        this->slider_names.insert(this->slider_names.end(), this->implicit.Get_slider_names().begin(), this->implicit.Get_slider_names().end());
        std::ranges::sort(this->slider_names);
        const auto [first, last] = std::ranges::unique(this->slider_names);
        this->slider_names.erase(first, last);
    }

    bool Graph_3d_tab::Draw(lang::Console& console, const std::string& console_title, ImGuiID dock_id) {
        this->focused = false; // Until Check_close finds the window drawn and focused
        this->used_wheel = false;
        this->keys_held = false;
        dGraph::Graph* graph = console.Find_graph(this->graph_id);
        if (graph == nullptr) {
            return false;
        }
        this->Set_inputs(*graph, console);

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
            if (this->Check_close()) {
                open = false; // Ctrl+W, or "Close tab" in the File menu
            }
            const float panel_width = ImGui::GetFontSize() * 20.0f;
            ImGui::BeginChild("functions", ImVec2(panel_width, 0), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
            // A copy of the variables: a slider gives the console new ones
            const std::shared_ptr<const lang::Variables> variables = console.Get_session().Get_variables_snapshot();
            this->Draw_functions(*graph, *variables, console);
            this->Update_history(*graph);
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

    void Graph_3d_tab::Draw_functions(dGraph::Graph& graph, const lang::Variables& variables, lang::Console& console) {
        ImGui::TextWrapped("Surfaces z = f(x, y), curves (x(t), y(t), z(t)), surfaces (x(u, v), y(u, v), z(u, v)), or "
                           "equations like x^2 + y^2 + z^2 = 1");
        Draw_function_list(graph, variables, this->errors, true, this->focus_function, nullptr, &this->plotter.Get_notes());
        this->Draw_undo_buttons(graph);
        this->slider_panel.Draw(graph, console, this->slider_names, !this->Is_calculating());

        // The x and y range, from the view
        ImGui::Spacing();
        const dGraph::View_3d& view = graph.view_3d;
        const std::optional<Range_fields::Change> change = this->range_fields.Draw(
            {view.center_x - view.range_x, view.center_x + view.range_x, view.center_y - view.range_y, view.center_y + view.range_y},
            variables);
        if (change) {
            graph.view_3d = change->y_axis ? graph::With_y_range(view, change->from, change->to)
                                           : graph::With_x_range(view, change->from, change->to);
        }
        // The z range: empty fields are chosen from the values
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
        ImGui::Checkbox("Color by height", &graph.height_colors);
        ImGui::SetItemTooltip("Surfaces from blue at the bottom of the box to red at the top");
        ImGui::SameLine();
        ImGui::Checkbox("Contours", &graph.contours);
        ImGui::SetItemTooltip("Lines on the surfaces where z is a round number, like on a map");
        this->picture_export.Draw_status();
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, Colors().note);
        ImGui::TextWrapped("Drag or W A S D to turn, Shift + drag to move. The arrow keys move along x (Left, Right) and y (Up, "
                           "Down), with Shift Up and Down along z. Mouse wheel or E and Q show more or less of x and y, Ctrl + "
                           "wheel or Shift + E and Q make the picture bigger. The x and y fields show the view and can be "
                           "written in. Variables and functions of the console can be used; x and y are the variables of "
                           "the graph. A curve is written like a point with three parts, (Cos(t), Sin(t), t/5), with the range of t "
                           "below it. A point that uses u or v is a surface, with the ranges of u and v below it: "
                           "(Cos(u)*Sin(v), Sin(u)*Sin(v), Cos(v)) is a ball. An equation with x, y and z is the surface where "
                           "both sides are equal: x^2 + y^2 + z^2 = 1 is a ball too. An empty z field is chosen from the values "
                           "(with only equations: like the x range).");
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
        bool moving = false; // The view changes in this frame: a big scene is made coarser, so it follows the mouse
        if (ImGui::IsItemActive() && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)) {
            moving = true;
            graph.view_3d = io.KeyShift ? graph::Move_3d(graph.view_3d, area, io.MouseDelta.x, io.MouseDelta.y)
                                        : graph::Turn_3d(graph.view_3d, io.MouseDelta.x, io.MouseDelta.y);
        }
        const float wheel = io.MouseWheel != 0.0f ? io.MouseWheel : io.MouseWheelH;
        if (ImGui::IsItemHovered() && wheel != 0.0f) {
            this->used_wheel = true; // So Ctrl + wheel zooms here, and does not change the font size
            moving = true;
            graph.view_3d = io.KeyCtrl ? graph::Zoom_picture_3d(graph.view_3d, std::pow(PICTURE_PER_WHEEL_STEP, wheel))
                                       : graph::Zoom_area_3d(graph.view_3d, std::pow(AREA_PER_WHEEL_STEP, wheel));
        }
        const graph::Key_motion keys = Read_graph_keys(true);
        this->keys_held = keys.Any();
        if (this->keys_held) {
            moving = true;
            graph.view_3d = graph::Apply_keys_3d(graph.view_3d, keys, io.DeltaTime);
        }

        const std::size_t function_count = graph.functions.size();
        const graph::Grid_3d grid = graph::Get_grid_3d(graph.view_3d);
        // With only equations there are no values to choose z from: then z goes like x
        bool only_equations = false;
        for (std::size_t function = 0; function < function_count; function++) {
            if (this->plotter.Is_surface(function) || this->plotter.Is_curve(function) || this->plotter.Is_parametric(function)) {
                only_equations = false;
                break;
            }
            only_equations = only_equations || this->implicit.Has_surface(function);
        }
        const graph::Box_3d box = graph::Get_scene_box(this->plotter, function_count, grid, graph.view_3d, only_equations);
        if (keys.lift != 0) {
            // Shift + Up / Down: the z range of this picture moves, written into the fields (empty ones too), so it stays
            const auto [z_from, z_to] = graph::Lift_z_range(box.z_min, box.z_max, keys.lift, io.DeltaTime);
            graph.z_from = graph::Range_end_text(z_from, box.z_max - box.z_min);
            graph.z_to = graph::Range_end_text(z_to, box.z_max - box.z_min);
        }
        this->plotter.Request(grid, &box);
        this->implicit.Request(box);
        const int min_step = moving ? graph::Step_while_moving(this->full_pieces) : 1;
        const Scene_key key{graph.view_3d, area, box, grid, this->plotter.Get_version(), this->implicit.Get_version(), function_count,
                            this->Is_calculating(), min_step};
        bool scene_changed = false;
        if (!this->scene_key || !(*this->scene_key == key) || key.busy) {
            scene_changed = true;
            this->scene = graph::Build_scene(this->plotter, function_count, grid, graph.view_3d, area, box, min_step, &this->implicit);
            this->scene_key = key;
            if (min_step == 1) {
                this->full_pieces = this->scene.size();
            }
        }
        const bool clean = this->picture_export.Is_picture_frame(!this->Is_calculating(), min, max);

        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        draw_list->PushClipRect(min, max, true);
        const graph::Box_picture box_picture = graph::Get_box_picture(graph.view_3d, area, box, 5.0);

        // The back walls, surfaces and curves: drawn by the graphics card with a depth buffer, so surfaces that cross
        // each other are right pixel by pixel. Again only when something changed.
        const float thickness = std::max(1.0f, ImGui::GetFontSize() / 7.0f);
        const ImVec4 background = Colors().graph_background;
        const float scale = io.DisplayFramebufferScale.x > 0.0f ? io.DisplayFramebufferScale.x : 1.0f;
        std::vector<float> picture_key = {background.x, background.y, background.z, thickness, scale, size.x, size.y,
                                          graph.height_colors ? 1.0f : 0.0f, graph.contours ? 1.0f : 0.0f};
        graph::Mesh_style style;
        style.line_width = thickness;
        style.dot_radius = DOT_RADIUS * thickness;
        style.height_colors = graph.height_colors;
        style.z_min = box.z_min;
        style.z_max = box.z_max;
        style.contour_step = graph.contours ? graph::Nice_step(box.z_max - box.z_min, CONTOUR_COUNT) : 0.0;
        for (const dGraph::Function& function : graph.functions) {
            const ImVec4 color = Curve_color(function.color);
            style.colors.push_back({color.x, color.y, color.z});
            picture_key.insert(picture_key.end(), {color.x, color.y, color.z});
        }
        if (scene_changed || picture_key != this->picture_key || this->scene_texture == 0) {
            graph::Scene_mesh mesh;
            const ImVec4 edge = Colors().axis;
            const ImVec4 grid_color = Colors().grid;
            graph::Add_back_lines(mesh, box_picture.back, area, graph::Pack_color(edge.x, edge.y, edge.z, edge.w),
                                  graph::Pack_color(grid_color.x, grid_color.y, grid_color.z, grid_color.w));
            graph::Add_scene(mesh, this->scene, area, style);
            this->scene_texture = this->scene_canvas.Render(mesh.fill, mesh.lines, size.x, size.y, scale,
                                                            {background.x, background.y, background.z, 1.0f});
            this->picture_key = std::move(picture_key);
        }
        draw_list->AddImage(ImTextureRef(static_cast<ImTextureID>(this->scene_texture)), min, max, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));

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
            if (this->Is_calculating()) {
                const double progress = this->plotter.Is_busy() && this->implicit.Is_busy()
                                      ? std::min(this->plotter.Get_progress(), this->implicit.Get_progress())
                                      : (this->plotter.Is_busy() ? this->plotter.Get_progress() : this->implicit.Get_progress());
                const std::string text = std::format("Calculating ... {:.0f} %", progress * 100.0);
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
