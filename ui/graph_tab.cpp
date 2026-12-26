#include "graph_tab.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>

#include "../graph/curves.hpp"
#include "../graph/markers.hpp"
#include "../graph/graph_view.hpp"
#include "../language/commands.hpp"
#include "../language/settings.hpp"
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
        return this->Is_calculating() || this->picture_export.Is_busy() || this->keys_held || this->slider_panel.Is_playing();
    }

    bool Graph_tab::Is_calculating() const {
        return this->plotter.Is_busy() || this->relation_plotter.Is_busy()
            || std::ranges::any_of(this->areas, [](const auto& area) { return area && area->Is_busy(); });
    }

    void Graph_tab::Set_inputs(const dGraph::Graph& graph, lang::Console& console) {
        // Hidden functions are left out (an empty text), so they cost no time. A relation goes to the relation
        // plotter, "y = f(x)" to the plotter as f(x).
        const std::shared_ptr<const lang::Variables> variables = console.Get_session().Get_variables_snapshot();
        const std::size_t count = graph.functions.size();
        std::vector<graph::Function_input> inputs(count);
        std::vector<graph::Function_input> relation_inputs(count);
        std::vector<std::string> relation_errors(count);
        this->relations.assign(count, std::nullopt);
        for (std::size_t i = 0; i < count; i++) {
            const dGraph::Function& function = graph.functions[i];
            std::optional<lang::Relation> relation = lang::Split_relation(function.text);
            if (relation) {
                relation_errors[i] = lang::Relation_error(function.text, *relation, false, variables.get());
            }
            if (!function.visible) {
                continue;
            }
            if (relation && relation->Is_function_of_x()) {
                inputs[i] = graph::Function_input{relation->right, function.t_from, function.t_to};
            } else if (relation) {
                if (relation_errors[i].empty()) {
                    relation_inputs[i] = graph::Function_input{relation->Difference()};
                }
                this->relations[i] = std::move(relation);
            } else {
                inputs[i] = graph::Function_input{function.text, function.t_from, function.t_to};
            }
        }
        this->plotter.Set_input(inputs, variables, graph::Graph_precision(GRAPH_DIGITS));
        this->plotter.Update();
        this->relation_plotter.Set_input(relation_inputs, "", "", variables, graph::Graph_precision(GRAPH_DIGITS));
        this->relation_plotter.Update();
        // The errors of both, an error of a side of a relation marked in the whole text
        this->errors.assign(count, "");
        for (std::size_t i = 0; i < count; i++) {
            const std::vector<std::string>& found = this->relations[i] ? this->relation_plotter.Get_errors() : this->plotter.Get_errors();
            this->errors[i] = !relation_errors[i].empty() ? relation_errors[i] : (i < found.size() ? found[i] : "");
        }
        this->slider_names = this->plotter.Get_slider_names();
        const std::vector<std::string>& more = this->relation_plotter.Get_slider_names();
        this->slider_names.insert(this->slider_names.end(), more.begin(), more.end());
        std::ranges::sort(this->slider_names);
        const auto [first, last] = std::ranges::unique(this->slider_names);
        this->slider_names.erase(first, last);
    }

    void Graph_tab::Draw_relations(const dGraph::Graph& graph, const graph::Screen_area& area, ImDrawList* draw_list, bool lines) {
        const float thickness = std::max(1.0f, ImGui::GetFontSize() / 9.0f);
        for (std::size_t i = 0; i < this->relations.size() && i < graph.functions.size(); i++) {
            if (!this->relations[i]) {
                continue;
            }
            const lang::Relation_kind kind = this->relations[i]->kind;
            const graph::Relation_picture picture = graph::Get_relation_picture(this->relation_plotter, i, kind, this->relation_grid,
                                                                                graph.view, area);
            ImVec4 color = Curve_color(graph.functions[i].color);
            if (lines) {
                // The border of a region: thinner where it does not belong to it (< and >)
                const bool strict = kind == lang::Relation_kind::LESS || kind == lang::Relation_kind::GREATER;
                const ImU32 line_color = ImGui::GetColorU32(color);
                for (const auto& [from, to] : picture.lines) {
                    draw_list->AddLine(ImVec2(static_cast<float>(from.x), static_cast<float>(from.y)),
                                       ImVec2(static_cast<float>(to.x), static_cast<float>(to.y)), line_color,
                                       strict ? std::max(1.0f, thickness * 0.5f) : thickness);
                }
                continue;
            }
            color.w = 0.28f;
            const ImU32 fill = ImGui::GetColorU32(color);
            // Without anti-aliasing the cells join without thin lines between them
            const ImDrawListFlags flags = draw_list->Flags;
            draw_list->Flags &= ~ImDrawListFlags_AntiAliasedFill;
            std::vector<ImVec2> corners;
            for (const graph::Polyline& piece : picture.region) {
                corners.clear();
                for (const graph::Point& point : piece) {
                    corners.emplace_back(static_cast<float>(point.x), static_cast<float>(point.y));
                }
                draw_list->AddConvexPolyFilled(corners.data(), static_cast<int>(corners.size()), fill);
            }
            draw_list->Flags = flags;
        }
    }

    void Graph_tab::Update_areas(const dGraph::Graph& graph, lang::Console& console) {
        // The digits and the notation of the console (its own settings, else the usual ones)
        const dSettings::Effective_settings settings = lang::Get_effective_settings(dSettings::Calculation_settings{}, console.Get_settings());
        this->area_output = settings.output;
        this->areas.resize(graph.functions.size());
        this->area_texts.assign(graph.functions.size(), Area_text{});
        for (std::size_t i = 0; i < graph.functions.size(); i++) {
            const dGraph::Function& function = graph.functions[i];
            // A function of x, also written as y = f(x)
            const std::optional<lang::Relation> relation = lang::Split_relation(function.text);
            if (!function.visible || !function.area || lang::Split_point(function.text) || (relation && !relation->Is_function_of_x())) {
                this->areas[i].reset();
                continue;
            }
            if (!this->areas[i]) {
                this->areas[i] = std::make_unique<graph::Area_integral>();
            }
            graph::Area_integral& integral = *this->areas[i];
            integral.Set_input(graph::Area_input{relation ? relation->right : function.text, function.area_from, function.area_to},
                               console.Get_session().Get_variables_snapshot(), settings.precision);
            integral.Update();
            if (!integral.Get_error().empty()) {
                this->area_texts[i] = Area_text{integral.Get_error(), true};
            } else if (integral.Get_value()) {
                this->area_texts[i].text = "Integral " + lang::Result_to_text(*integral.Get_value(), settings.output, settings.precision);
            } else if (integral.Is_busy()) {
                this->area_texts[i].text = "Integral: calculating ...";
            }
            // Sliders also for the ends, like "a" of "from 0 to a"
            const std::vector<std::string>& names = integral.Get_slider_names();
            this->slider_names.insert(this->slider_names.end(), names.begin(), names.end());
        }
        std::ranges::sort(this->slider_names);
        const auto [first, last] = std::ranges::unique(this->slider_names);
        this->slider_names.erase(first, last);
    }

    void Graph_tab::Draw_areas(const dGraph::Graph& graph, const graph::Sample_range& range, const graph::Screen_area& area,
                               ImDrawList* draw_list, bool labels) {
        const double bottom = area.top + area.height;
        const double zero_y = std::clamp(graph::To_screen_y(graph.view, area, 0.0), area.top - 10.0, bottom + 10.0);
        std::vector<std::tuple<double, double, double>> placed; // Texts of integrals: left, top, width
        for (std::size_t i = 0; i < graph.functions.size() && i < this->areas.size(); i++) {
            if (!this->areas[i] || !this->areas[i]->Get_ends()) {
                continue;
            }
            const auto [from, to] = *this->areas[i]->Get_ends();
            const double from_x = graph::To_screen_x(graph.view, area, from);
            const double to_x = graph::To_screen_x(graph.view, area, to);
            ImVec4 color = Curve_color(graph.functions[i].color);
            if (!labels) {
                color.w = 0.28f;
                // Without anti-aliasing the pieces join without thin lines between them
                const ImDrawListFlags flags = draw_list->Flags;
                draw_list->Flags &= ~ImDrawListFlags_AntiAliasedFill;
                std::vector<ImVec2> corners;
                for (const graph::Polyline& piece :
                     graph::Get_area_shape(graph::Get_curves(this->plotter, i, range, graph.view, area), from_x, to_x, zero_y)) {
                    corners.clear();
                    for (const graph::Point& point : piece) {
                        corners.emplace_back(static_cast<float>(point.x), static_cast<float>(point.y));
                    }
                    draw_list->AddConvexPolyFilled(corners.data(), static_cast<int>(corners.size()), ImGui::GetColorU32(color));
                }
                draw_list->Flags = flags;
                continue;
            }
            // The integral in the middle of the area, on the other side of the x axis than most of the area (so it
            // does not cover it), and not over the text of another area
            const std::optional<lang::Value>& value = this->areas[i]->Get_value();
            if (!value) {
                continue;
            }
            const std::string text = "Integral " + lang::Result_to_text(*value, this->area_output, this->areas[i]->Get_precision());
            const ImVec2 size = ImGui::CalcTextSize(text.c_str());
            const float pad = ImGui::GetFontSize() * 0.6f;
            const double box_height = size.y + 2.0 * pad;
            const bool positive = !value->Is_list() && !value->Is_complex() && value->Get_number().To_double() > 0.0;
            const double middle = std::clamp((from_x + to_x) / 2.0, area.left + size.x / 2.0 + pad, area.left + area.width - size.x / 2.0 - pad);
            double top = positive ? zero_y + pad : zero_y - pad - box_height;
            for (bool moved = true; moved;) {
                moved = false;
                for (const auto& [left, other_top, width] : placed) {
                    const bool overlaps = middle - size.x / 2.0 - pad < left + width && left < middle + size.x / 2.0 + pad
                                       && top < other_top + box_height && other_top < top + box_height;
                    if (overlaps) {
                        top = positive ? other_top + box_height : other_top - box_height;
                        moved = true;
                    }
                }
            }
            top = std::clamp(top, area.top + pad, bottom - box_height - pad);
            placed.emplace_back(middle - size.x / 2.0 - pad, top, size.x + 2.0 * pad);
            Draw_box_lines(draw_list, ImVec2(static_cast<float>(middle - size.x / 2.0), static_cast<float>(top)), {Box_text{text, color}});
        }
    }

    bool Graph_tab::Draw(lang::Console& console, const std::string& console_title, ImGuiID dock_id) {
        this->focused = false; // Until Check_close finds the window drawn and focused
        this->used_wheel = false;
        this->keys_held = false;
        dGraph::Graph* graph = console.Find_graph(this->graph_id);
        if (graph == nullptr) {
            return false;
        }
        this->Set_inputs(*graph, console);
        this->Update_areas(*graph, console);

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

    void Graph_tab::Draw_functions(dGraph::Graph& graph, const lang::Variables& variables, lang::Console& console) {
        ImGui::TextWrapped("Functions of x, curves (x(t), y(t)), or relations like x^2 + y^2 = 4 and y < x^2");
        Draw_function_list(graph, variables, this->errors, false, this->focus_function, &this->area_texts);
        this->Draw_undo_buttons(graph);
        this->slider_panel.Draw(graph, console, this->slider_names, !this->Is_calculating());

        // The visible area, as numbers that can be written in
        ImGui::Spacing();
        const graph::Screen_area& area = this->last_area;
        const std::optional<Range_fields::Change> change = this->range_fields.Draw(
            {graph::To_plane_x(graph.view, area, area.left), graph::To_plane_x(graph.view, area, area.left + area.width),
             graph::To_plane_y(graph.view, area, area.top + area.height), graph::To_plane_y(graph.view, area, area.top)},
            variables);
        if (change) {
            graph.view = change->y_axis ? graph::With_y_range(graph.view, area, change->from, change->to)
                                        : graph::With_x_range(graph.view, area, change->from, change->to);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("Reset view")) {
            graph.view = dGraph::View();
        }
        ImGui::SameLine();
        if (ImGui::Button("Equal scale")) {
            graph.view = graph::Equal_scale(graph.view);
        }
        ImGui::SetItemTooltip("A unit as long in x as in y, so circles are round");
        ImGui::SameLine();
        if (ImGui::Button("Export PNG ...")) {
            this->picture_export.Open();
        }
        ImGui::Checkbox("Legend", &graph.legend);
        ImGui::SetItemTooltip("The functions and their colors at the top right of the graph, also in the PNG");
        this->picture_export.Draw_status();
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, Colors().note);
        ImGui::TextWrapped("Drag or the arrow keys to move, E and Q or the mouse wheel to zoom (wheel with Shift: only x, with Ctrl: only y). "
                           "The x and y fields show the visible area and can be written in. "
                           "Variables and functions of the console can be used; x is the variable of the graph. "
                           "A curve is written like a point, (Cos(t), Sin(t)), with the range of t below it. "
                           "With =, the points where both sides are equal are drawn (x^2 + y^2 = 4 is a circle); with <, <=, > "
                           "or >= the region where it holds is shaded. \"Area\" below a function shades the area under it and "
                           "shows its integral. "
                           "Zeros, crossings, minima and maxima are marked: the mouse on a mark shows its exact place. "
                           "Right-click on a curve for its tangent, on a mark to calculate it with all digits in the console.");
        ImGui::PopStyleColor();
        this->picture_export.Draw_dialog();
    }

    void Graph_tab::Draw_canvas(dGraph::Graph& graph) {
        ImGui::BeginChild("canvas", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImVec2 size(std::max(ImGui::GetContentRegionAvail().x, 1.0f), std::max(ImGui::GetContentRegionAvail().y, 1.0f));
        const ImVec2 max(min.x + size.x, min.y + size.y);
        const graph::Screen_area area{min.x, min.y, size.x, size.y};
        this->last_area = area;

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
        const graph::Key_motion keys = Read_graph_keys(false);
        this->keys_held = keys.Any();
        if (this->keys_held) {
            graph.view = graph::Apply_keys(graph.view, area, keys, io.DeltaTime);
        }

        const graph::Sample_range range = graph::Get_sample_range(graph.view, area);
        this->plotter.Request(range, &graph.view, &area);
        const graph::Grid_3d relation_grid = graph::Get_relation_grid(graph.view, area);
        this->relation_plotter.Request(relation_grid);
        this->relation_grid = relation_grid;
        const bool clean = this->picture_export.Is_picture_frame(!this->Is_calculating(), min, max);

        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        draw_list->PushClipRect(min, max, true);
        draw_list->AddRectFilled(min, max, ImGui::GetColorU32(Colors().graph_background));
        Draw_grid(draw_list, graph.view, area);

        this->Draw_relations(graph, area, draw_list, false);
        this->Draw_areas(graph, range, area, draw_list, false);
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
                if (points.size() == 1) { // A curve that stays at one place, like (1, 2)
                    draw_list->AddCircleFilled(points[0], 2.0f * thickness, color);
                    continue;
                }
                draw_list->AddPolyline(points.data(), static_cast<int>(points.size()), color, ImDrawFlags_None, thickness);
            }
        }

        this->Draw_relations(graph, area, draw_list, true);
        this->Draw_areas(graph, range, area, draw_list, true);
        this->Update_tangent(graph);
        this->Draw_tangent(graph, area, draw_list);
        const bool hovered = ImGui::IsItemHovered();
        const bool dragged = ImGui::IsItemActive(); // Read before the tooltip of a marker, which is another window
        const std::optional<graph::Marker> marker = this->Draw_markers(graph, range, area, draw_list, hovered && !clean);
        if (hovered && !clean && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
            this->Open_menu(graph, range, area, marker);
        }
        this->Draw_menu(graph);
        const float pad = ImGui::GetFontSize() * 0.6f;
        if (graph.legend) {
            Draw_legend(draw_list, ImVec2(max.x - pad, min.y + pad), graph.functions);
        }
        if (!clean) {
            if (hovered && !dragged) {
                this->Draw_trace(graph, range, area, draw_list);
            }
            if (this->plotter.Is_busy() || this->relation_plotter.Is_busy()) {
                const double progress = this->plotter.Is_busy() && this->relation_plotter.Is_busy()
                                      ? std::min(this->plotter.Get_progress(), this->relation_plotter.Get_progress())
                                      : (this->plotter.Is_busy() ? this->plotter.Get_progress() : this->relation_plotter.Get_progress());
                const std::string text = std::format("Calculating ... {:.0f} %", progress * 100.0);
                Draw_box_text(draw_list, ImVec2(min.x + pad, max.y - pad - ImGui::GetFontSize()), text);
            } else if (this->Is_calculating()) {
                Draw_box_text(draw_list, ImVec2(min.x + pad, max.y - pad - ImGui::GetFontSize()), "Calculating the integral ...");
            }
        }
        draw_list->PopClipRect();
        if (!clean) {
            this->Draw_tangent_box(graph, area);
        }
        ImGui::EndChild();
    }

    std::optional<graph::Marker> Graph_tab::Draw_markers(const dGraph::Graph& graph, const graph::Sample_range& range,
                                                         const graph::Screen_area& area, ImDrawList* draw_list, bool hovered) {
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
            return std::nullopt;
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
        ImGui::TextDisabled("Right-click: with all digits in the console");
        ImGui::EndTooltip();
        return marker;
    }

    void Graph_tab::Open_menu(const dGraph::Graph& graph, const graph::Sample_range& range, const graph::Screen_area& area,
                              const std::optional<graph::Marker>& marker) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const double pixels = ImGui::GetFontSize() * 0.8;
        this->menu_marker = marker;
        this->menu_level = range.level;
        this->menu_curve = graph::Nearest_curve(this->plotter, graph.functions, range, graph.view, area, mouse.x, mouse.y, pixels);
        this->menu_x = graph::Tangent_place(graph::To_plane_x(graph.view, area, mouse.x), graph.view.scale_x);
        ImGui::OpenPopup("graph menu");
    }

    void Graph_tab::Draw_menu(const dGraph::Graph& graph) {
        if (!ImGui::BeginPopup("graph menu")) {
            return;
        }
        if (this->menu_marker) {
            if (ImGui::MenuItem("Calculate exactly in the console")) {
                this->console_command = graph::Marker_command(this->plotter, *this->menu_marker, this->menu_level);
            }
            ImGui::SetItemTooltip("Solve finds this place with all N digits of the console, exact when it is a fraction");
        }
        if (this->menu_curve && this->menu_curve->function < graph.functions.size()) {
            const graph::Curve_choice& curve = *this->menu_curve;
            const bool list = curve.item > 0 || (this->plotter.Find(curve.function, this->menu_level, 0) != nullptr
                                                 && this->plotter.Find(curve.function, this->menu_level, 0)->size() > 1);
            const std::string label = Function_label(graph.functions[curve.function].text, list ? std::optional(curve.item) : std::nullopt);
            const std::string at = graph::Number_input_text(this->menu_x, dNumber::Precision{});
            if (ImGui::MenuItem(("Tangent of " + label + " at x = " + at).c_str())) {
                this->tangent_at.emplace(curve.function, curve.item, graph.functions[curve.function].text, this->menu_x);
                this->tangent_new = true;
            }
        } else {
            ImGui::MenuItem("Tangent: right-click on a curve", nullptr, false, false);
        }
        if (this->tangent_at && ImGui::MenuItem("Remove the tangent")) {
            this->tangent_at.reset();
            this->tangent.reset();
        }
        ImGui::EndPopup();
    }

    void Graph_tab::Update_tangent(const dGraph::Graph& graph) {
        if (!this->tangent_at) {
            return;
        }
        const Tangent_at& at = *this->tangent_at;
        if (at.function >= graph.functions.size() || graph.functions[at.function].text != at.text || !graph.functions[at.function].visible) {
            this->tangent_at.reset(); // Its function changed, moved or was hidden
            this->tangent.reset();
            return;
        }
        if (this->tangent_new || this->tangent_version != this->plotter.Get_version()) {
            this->tangent = graph::Get_tangent(this->plotter, at.function, at.item, at.x);
            this->tangent_version = this->plotter.Get_version();
            this->tangent_new = false;
        }
    }

    void Graph_tab::Draw_tangent(const dGraph::Graph& graph, const graph::Screen_area& area, ImDrawList* draw_list) const {
        if (!this->tangent_at || !this->tangent) {
            return;
        }
        const double x0 = this->tangent->x.To_double();
        const double y0 = this->tangent->y.To_double();
        const double slope = this->tangent->slope.To_double();
        // The line through the area: from its left to its right side, or from its top to its bottom when it is steep
        const double screen_x0 = graph::To_screen_x(graph.view, area, x0);
        const double screen_y0 = graph::To_screen_y(graph.view, area, y0);
        const double screen_slope = -slope * graph.view.scale_x / graph.view.scale_y; // Pixels down per pixel right
        const double half = std::max(area.width, area.height) * 2.0;
        double dx = half;
        double dy = screen_slope * half;
        if (std::abs(dy) > half) {
            dx = half / std::abs(screen_slope);
            dy = std::copysign(half, dy);
        }
        const ImVec4 curve = Curve_color(graph.functions[this->tangent_at->function].color);
        const ImU32 color = ImGui::GetColorU32(ImVec4(curve.x, curve.y, curve.z, 0.75f));
        const float thickness = std::max(1.0f, ImGui::GetFontSize() / 12.0f);
        draw_list->AddLine(ImVec2(static_cast<float>(screen_x0 - dx), static_cast<float>(screen_y0 - dy)),
                           ImVec2(static_cast<float>(screen_x0 + dx), static_cast<float>(screen_y0 + dy)), color, thickness);
        const ImVec2 point(static_cast<float>(screen_x0), static_cast<float>(screen_y0));
        const float radius = std::max(3.0f, ImGui::GetFontSize() * 0.22f);
        draw_list->AddCircleFilled(point, radius, ImGui::GetColorU32(curve));
    }

    void Graph_tab::Draw_tangent_box(dGraph::Graph& graph, const graph::Screen_area& area) {
        if (!this->tangent_at) {
            return;
        }
        const float pad = ImGui::GetFontSize() * 0.6f;
        // Above the "Calculating ..." line at the bottom left
        const float bottom = static_cast<float>(area.top + area.height) - pad * 2.0f - ImGui::GetFontSize();
        ImGui::SetCursorScreenPos(ImVec2(static_cast<float>(area.left) + pad, std::max(static_cast<float>(area.top) + pad, bottom - this->tangent_box_size.y)));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, Colors().graph_background);
        ImGui::BeginChild("tangent", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY,
                          ImGuiWindowFlags_NoScrollbar);
        const Tangent_at& at = *this->tangent_at;
        const std::string label = Function_label(at.text, at.item > 0 ? std::optional(at.item) : std::nullopt);
        if (this->tangent) {
            const graph::Tangent& tangent = *this->tangent;
            ImGui::Text("Tangent of %s", label.c_str());
            ImGui::Text("y = %s", tangent.line.c_str());
            ImGui::PushStyleColor(ImGuiCol_Text, Colors().note);
            ImGui::Text("At %s, %s, %s", tangent.x_text.c_str(), tangent.y_text.c_str(), tangent.slope_text.c_str());
            ImGui::PopStyleColor();
            if (ImGui::Button("Add as function")) {
                dGraph::Function function{tangent.line, Free_color(graph.functions), true};
                graph.functions.push_back(std::move(function));
            }
            ImGui::SetItemTooltip(tangent.exact ? "Draw it as a function of its own" : "Draw it as a function of its own (with rounded numbers)");
            ImGui::SameLine();
            if (ImGui::Button("Copy")) {
                ImGui::SetClipboardText(("y = " + tangent.line).c_str());
            }
            ImGui::SameLine();
        } else {
            ImGui::Text("%s has no tangent at x = %s", label.c_str(), graph::Number_input_text(at.x, dNumber::Precision{}).c_str());
        }
        if (ImGui::Button("Close")) {
            this->tangent_at.reset();
            this->tangent.reset();
        }
        this->tangent_box_size = ImGui::GetWindowSize();
        ImGui::EndChild();
        ImGui::PopStyleColor();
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
