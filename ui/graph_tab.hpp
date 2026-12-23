#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>

#include "imgui/imgui.h"

#include "../engine/window.hpp"
#include "../graph/markers.hpp"
#include "../graph/plotter.hpp"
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
        bool focus_window = true;
        bool used_wheel = false;
        std::optional<std::size_t> focus_function; // A new function gets the keyboard
        Picture_export picture_export;

        void Draw_functions(dGraph::Graph& graph, const lang::Variables& variables);
        void Draw_canvas(dGraph::Graph& graph);
        // The zeros, crossings, minima and maxima, and the exact value of the one under the mouse
        void Draw_markers(const dGraph::Graph& graph, const graph::Sample_range& range, const graph::Screen_area& area,
                          ImDrawList* draw_list, bool hovered);
        // The y of each curve at the mouse: dots on the curves, and the values in the box at the top left
        void Draw_trace(const dGraph::Graph& graph, const graph::Sample_range& range, const graph::Screen_area& area,
                        ImDrawList* draw_list);

        // The exact values of markers, calculated when the mouse is on one. Made again when the points start over.
        using Marker_key = std::tuple<std::size_t, std::size_t, std::size_t, std::size_t, std::int64_t, bool, int, int>;
        std::map<Marker_key, std::optional<graph::Marker_value>> marker_values;
        std::uint64_t marker_values_version = 0;
    };
}
