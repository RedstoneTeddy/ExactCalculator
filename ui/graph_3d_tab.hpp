#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "imgui/imgui.h"

#include "../engine/scene_canvas.hpp"
#include "../engine/window.hpp"
#include "../graph/implicit_3d.hpp"
#include "../graph/plotter_3d.hpp"
#include "../graph/scene_3d.hpp"
#include "../language/console.hpp"
#include "graph_tools.hpp"

namespace ui {

    // One 3D graph tab (/graph3d): the list of functions on the left, the box with the surfaces and curves on the
    // right (docs/PLAN.md, section 8.1)
    class Graph_3d_tab : public Graph_window {
    public:
        Graph_3d_tab(int console_number, int graph_id);

        bool Draw(lang::Console& console, const std::string& console_title, ImGuiID dock_id) override;
        void Save_picture(const engine::Window& window) override;
        int Get_console_number() const override { return this->console_number; }
        int Get_graph_id() const override { return this->graph_id; }
        bool Is_busy() const override;
        bool Used_wheel() const override { return this->used_wheel; }

    private:
        int console_number;
        int graph_id;
        graph::Plotter_3d plotter;
        // Equations like x^2 + y^2 + z^2 = 1: implicit surfaces (docs/PLAN.md, section 8.9)
        graph::Implicit_plotter implicit;
        std::vector<std::string> errors;       // Of both plotters and of the equations, for the list of functions
        std::vector<std::string> slider_names; // Of both plotters
        bool focus_window = true;
        bool used_wheel = false;
        Slider_panel slider_panel;
        bool keys_held = false; // A key moves the view (Read_graph_keys): the frames must keep coming
        std::optional<std::size_t> focus_function; // A new function gets the keyboard
        Picture_export picture_export;

        // The scene is made again only when something changed: thousands of triangles
        struct Scene_key {
            dGraph::View_3d view;
            graph::Screen_area area;
            graph::Box_3d box;
            graph::Grid_3d grid;
            std::uint64_t version = 0;
            std::uint64_t implicit_version = 0;
            std::size_t function_count = 0;
            bool busy = false; // Made while points came in: made again in the next frame
            int min_step = 1;  // Coarser while the view moves
            bool operator==(const Scene_key& other) const;
        };
        std::optional<Scene_key> scene_key;
        std::vector<graph::Scene_item> scene;
        std::size_t full_pieces = 0; // Of the last scene with every line, to choose the step while the view moves
        // The picture of the scene, drawn by the graphics card with a depth buffer: made again when the scene or
        // the colors change
        engine::Scene_canvas scene_canvas;
        GLuint scene_texture = 0;
        std::vector<float> picture_key;

        Range_fields range_fields; // x from / to, y from / to

        void Set_inputs(const dGraph::Graph& graph, lang::Console& console);
        bool Is_calculating() const { return this->plotter.Is_busy() || this->implicit.Is_busy(); }
        void Draw_functions(dGraph::Graph& graph, const lang::Variables& variables, lang::Console& console);
        void Draw_canvas(dGraph::Graph& graph);
        // The point under the mouse, with its x, y and z at the top left
        void Draw_trace(const dGraph::Graph& graph, const graph::Box_3d& box, const graph::Screen_area& area, ImDrawList* draw_list);
    };
}
