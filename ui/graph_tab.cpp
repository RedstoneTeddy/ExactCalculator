#include "graph_tab.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>

#include "../graph/curves.hpp"
#include "../graph/graph_view.hpp"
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
        return ui::CURVE_COLORS[static_cast<std::size_t>(std::clamp(color, 0, dGraph::COLOR_COUNT - 1))];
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

        const ImU32 grid = ImGui::GetColorU32(ui::COLOR_GRID);
        const ImU32 axis = ImGui::GetColorU32(ui::COLOR_AXIS);
        const ImU32 label = ImGui::GetColorU32(ui::COLOR_AXIS_LABEL);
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

    // Text with a dark box behind it, so it can be read over the curves
    void Draw_box_text(ImDrawList* draw_list, ImVec2 position, const std::string& text) {
        const ImVec2 size = ImGui::CalcTextSize(text.c_str());
        const float pad = ImGui::GetFontSize() * 0.3f;
        draw_list->AddRectFilled(ImVec2(position.x - pad, position.y - pad),
                                 ImVec2(position.x + size.x + pad, position.y + size.y + pad),
                                 ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.6f)), 4.0f);
        draw_list->AddText(position, ImGui::GetColorU32(ui::COLOR_INPUT), text.c_str());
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
        std::vector<std::string> texts;
        for (const dGraph::Function& function : graph->functions) {
            texts.push_back(function.visible ? function.text : "");
        }
        this->plotter.Set_input(texts, console.Get_session().Get_variables_snapshot(), graph::Graph_precision(GRAPH_DIGITS));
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
        ImGui::TextUnformatted("Functions of x");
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
        if (this->export_step != Export_step::NONE) {
            ImGui::TextDisabled("Saving the picture when the curves are done ...");
        } else if (!this->export_message.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, this->export_failed ? COLOR_ERROR : COLOR_INFO);
            ImGui::TextWrapped("%s", this->export_message.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, COLOR_NOTE);
        ImGui::TextWrapped("Drag to move, mouse wheel to zoom (with Shift only x, with Ctrl only y). "
                           "Variables and functions of the console can be used; x is the variable of the graph.");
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

        const std::vector<std::string>& errors = this->plotter.Get_errors();
        if (index < errors.size() && !errors[index].empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, COLOR_ERROR);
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
        this->plotter.Request(range);
        if (this->export_step == Export_step::WAITING && !this->plotter.Is_busy() && ImGui::GetFrameCount() >= this->export_frame) {
            this->export_step = Export_step::CAPTURE; // This frame is the picture: no mouse coordinates in it
            this->capture_min = min;
            this->capture_max = max;
        }
        const bool clean = this->export_step == Export_step::CAPTURE;

        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        draw_list->PushClipRect(min, max, true);
        draw_list->AddRectFilled(min, max, ImGui::GetColorU32(COLOR_GRAPH_BACKGROUND));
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

        if (!clean) {
            const float pad = ImGui::GetFontSize() * 0.6f;
            if (ImGui::IsItemHovered()) {
                const double x = graph::To_plane_x(graph.view, area, io.MousePos.x);
                const double y = graph::To_plane_y(graph.view, area, io.MousePos.y);
                const std::string text = "x = " + graph::Axis_label(x, graph.view.scale_x) + "   y = "
                                       + graph::Axis_label(y, graph.view.scale_y);
                Draw_box_text(draw_list, ImVec2(min.x + pad, min.y + pad), text);
            }
            if (this->plotter.Is_busy()) {
                const std::string text = std::format("Calculating ... {:.0f} %", this->plotter.Get_progress() * 100.0);
                Draw_box_text(draw_list, ImVec2(min.x + pad, max.y - pad - ImGui::GetFontSize()), text);
            }
        }
        draw_list->PopClipRect();
        ImGui::EndChild();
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
