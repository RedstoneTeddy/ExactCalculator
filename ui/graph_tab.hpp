#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <tuple>

#include "imgui/imgui.h"

#include "../engine/window.hpp"
#include "../graph/markers.hpp"
#include "../graph/plotter.hpp"
#include "../language/console.hpp"

namespace ui {

    // One graph tab (/graph): the list of functions on the left, the curves on the right (docs/PLAN.md, section 8).
    // The graph itself belongs to a console; this tab shows it and changes it there.
    class Graph_tab {
    public:
        Graph_tab(int console_number, int graph_id);

        // Returns false when the user closed the tab. "console" must still have the graph.
        // "dock_id": where a new tab appears.
        bool Draw(lang::Console& console, const std::string& console_title, ImGuiID dock_id);
        // After ImGui rendered the frame, before it is shown: saves the picture if this frame was drawn for it
        void Save_picture(const engine::Window& window);

        int Get_console_number() const { return this->console_number; }
        int Get_graph_id() const { return this->graph_id; }
        bool Is_busy() const; // A curve is being calculated, or a picture waits to be saved
        bool Used_wheel() const { return this->used_wheel; } // The mouse wheel zoomed the graph in this frame

        // For the callback of the input fields
        std::string* Resize_target() { return this->resize_target; }

    private:
        int console_number;
        int graph_id;
        graph::Plotter plotter;
        bool focus_window = true;
        bool used_wheel = false;
        std::optional<std::size_t> focus_function; // A new function gets the keyboard
        std::string* resize_target = nullptr;

        // "Export PNG": the dialog, then a frame without the mouse coordinates, then the pixels of that frame
        enum class Export_step { NONE, WAITING, CAPTURE };
        Export_step export_step = Export_step::NONE;
        bool open_export_dialog = false;
        std::array<char, 512> export_name = {};
        std::filesystem::path export_path;
        int export_frame = 0; // The picture is taken from this frame on
        ImVec2 capture_min;
        ImVec2 capture_max;
        std::string export_message;
        bool export_failed = false;

        void Draw_functions(dGraph::Graph& graph, const lang::Variables& variables);
        void Draw_function_row(dGraph::Graph& graph, std::size_t index, const lang::Variables& variables, bool& remove);
        void Draw_export_dialog();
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
