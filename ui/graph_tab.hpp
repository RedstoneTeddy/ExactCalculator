#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>

#include "imgui/imgui.h"

#include "../engine/window.hpp"
#include "../graph/areas.hpp"
#include "../graph/markers.hpp"
#include "../graph/plotter.hpp"
#include "../graph/plotter_3d.hpp"
#include "../graph/relations.hpp"
#include "../graph/tangents.hpp"
#include "../language/console.hpp"
#include "graph_tools.hpp"

namespace ui {

    // One graph tab (/graph): the list of functions on the left, the curves on the right (docs/PLAN.md, section 8).
    // The graph itself belongs to a console; this tab shows it and changes it there.
    class Graph_tab : public Graph_window {
    public:
        Graph_tab(int console_number, int graph_id);

        // Returns false when the user closed the tab. "console" must still have the graph.
        // "dock_id": where a new tab appears.
        bool Draw(lang::Console& console, const std::string& console_title, ImGuiID dock_id) override;
        // After ImGui rendered the frame, before it is shown: saves the picture if this frame was drawn for it
        void Save_picture(const engine::Window& window) override;

        int Get_console_number() const override { return this->console_number; }
        int Get_graph_id() const override { return this->graph_id; }
        bool Is_busy() const override;
        bool Used_wheel() const override { return this->used_wheel; }

    private:
        int console_number;
        int graph_id;
        graph::Plotter plotter;
        // Relations like x^2 + y^2 = 4 or y < x^2 (docs/PLAN.md, section 8.5): left - right as a surface on the
        // lattice of the visible area. "relations": of each function, nothing for a function of x.
        graph::Plotter_3d relation_plotter;
        std::vector<std::optional<lang::Relation>> relations;
        std::vector<std::string> errors;       // Of both plotters, for the list of functions
        std::vector<std::string> slider_names; // Of both plotters
        graph::Grid_3d relation_grid;          // Of the last request
        bool focus_window = true;
        bool used_wheel = false;
        Slider_panel slider_panel;
        bool keys_held = false; // A key moves the view (Read_graph_keys): the frames must keep coming
        std::optional<std::size_t> focus_function; // A new function gets the keyboard
        Picture_export picture_export;
        Range_fields range_fields;            // x from / to, y from / to
        graph::Screen_area last_area;         // Of the last frame: the fields are drawn before the graph
        // The integral of each function with "Area" on (null for the others), and its text in the sidebar
        std::vector<std::unique_ptr<graph::Area_integral>> areas;
        std::vector<Area_text> area_texts;
        dNumber::Output_settings area_output{};

        void Update_areas(const dGraph::Graph& graph, lang::Console& console);
        // The shaded areas under the curves, and their integrals ("labels": the texts in the graph, after the curves)
        void Draw_areas(const dGraph::Graph& graph, const graph::Sample_range& range, const graph::Screen_area& area,
                        ImDrawList* draw_list, bool labels);

        void Set_inputs(const dGraph::Graph& graph, lang::Console& console);
        // Points or an integral are still coming: a picture waits for them, and so does a slider that plays
        bool Is_calculating() const;
        // The shaded regions ("lines" false) or the lines of the relations
        void Draw_relations(const dGraph::Graph& graph, const graph::Screen_area& area, ImDrawList* draw_list, bool lines);
        void Draw_functions(dGraph::Graph& graph, const lang::Variables& variables, lang::Console& console);
        void Draw_canvas(dGraph::Graph& graph);
        // The zeros, crossings, minima and maxima, and the exact value of the one under the mouse. Returns that one.
        std::optional<graph::Marker> Draw_markers(const dGraph::Graph& graph, const graph::Sample_range& range,
                                                  const graph::Screen_area& area, ImDrawList* draw_list, bool hovered);
        // Right-click (docs/PLAN.md, section 8.8): the menu with the tangent and the exact value of a mark
        void Open_menu(const dGraph::Graph& graph, const graph::Sample_range& range, const graph::Screen_area& area,
                       const std::optional<graph::Marker>& marker);
        void Draw_menu(const dGraph::Graph& graph);
        // The tangent: calculated again when the points start over, gone when its function changed
        void Update_tangent(const dGraph::Graph& graph);
        void Draw_tangent(const dGraph::Graph& graph, const graph::Screen_area& area, ImDrawList* draw_list) const;
        // Its equation in a box at the bottom left, with "Add as function"
        void Draw_tangent_box(dGraph::Graph& graph, const graph::Screen_area& area);
        // The y of each curve at the mouse: dots on the curves, and the values in the box at the top left
        void Draw_trace(const dGraph::Graph& graph, const graph::Sample_range& range, const graph::Screen_area& area,
                        ImDrawList* draw_list);

        // The exact values of markers, calculated when the mouse is on one. Made again when the points start over.
        using Marker_key = std::tuple<std::size_t, std::size_t, std::size_t, std::size_t, std::int64_t, bool, int, int>;
        std::map<Marker_key, std::optional<graph::Marker_value>> marker_values;
        std::uint64_t marker_values_version = 0;

        // What was under the mouse at the right-click
        std::optional<graph::Marker> menu_marker;
        int menu_level = 0;
        std::optional<graph::Curve_choice> menu_curve;
        num::Number menu_x;
        // The tangent the user asked for: of this function (with this text) and item, at x
        struct Tangent_at {
            std::size_t function = 0;
            std::size_t item = 0;
            std::string text;
            num::Number x;
        };
        std::optional<Tangent_at> tangent_at;
        std::optional<graph::Tangent> tangent; // Nothing while there is none at that place
        std::uint64_t tangent_version = 0;     // Of the plotter, when the tangent was calculated
        bool tangent_new = false;              // Calculate it at the next frame
        ImVec2 tangent_box_size{};             // Of the last frame, to place it
    };
}
