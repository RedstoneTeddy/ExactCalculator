#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "../data_classes/data_graph.hpp"
#include "scene_3d.hpp"

// The 3D picture as triangles for the graphics card (docs/PLAN.md, section 8.1): the graphics card keeps for every
// pixel what is nearest (a depth buffer), so surfaces that cross each other are drawn right, pixel by pixel. Lines
// (grid, curves) are thin rectangles, dots small circles: all of it triangles with a depth at each corner.
// Only numbers here; engine/scene_canvas.cpp draws them.

namespace graph {

    // 0xAABBGGRR, each part from 0 to 1
    std::uint32_t Pack_color(double red, double green, double blue, double alpha = 1.0);

    struct Scene_mesh {
        std::vector<dGraph::Mesh_vertex> fill;  // The surfaces: pushed back a little, so lines on them are in front
        std::vector<dGraph::Mesh_vertex> lines; // Grid lines, curves, dots and the back walls of the box
    };

    // Depth of the back walls of the box: behind everything inside it
    constexpr double BACK_DEPTH = -2.0;

    struct Mesh_style {
        std::vector<std::array<double, 3>> colors; // Of each function, red, green and blue from 0 to 1
        double line_width = 2.0;                    // Of curves, in pixels. Grid lines are 1 pixel.
        double dot_radius = 4.0;
        // "Color by height": a surface from blue (z_min, the bottom of the box) to red (z_max), instead of the color of
        // its function
        bool height_colors = false;
        double z_min = 0.0;
        double z_max = 1.0;
        // Contour lines at every multiple of this z (0: none), dark, on the surfaces
        double contour_step = 0.0;
    };

    // The color at "part" of the height (0 bottom, 1 top): blue, cyan, green, yellow, red. Outside 0 to 1 the end.
    std::array<double, 3> Height_color(double part);
    // The z of the contour lines between "low" and "high" (not at them): the multiples of "step". Empty for step <= 0
    // or more than 1000 of them.
    std::vector<double> Contour_levels(double low, double high, double step);

    // The scene (Build_scene) in "area": its pieces in pixels from the top left of the area
    void Add_scene(Scene_mesh& mesh, const std::vector<Scene_item>& scene, const Screen_area& area, const Mesh_style& style);
    // A line from "a" to "b" (screen pixels) "width" wide, with square ends half its width long, so the pieces of a
    // curve meet without gaps
    void Add_line(std::vector<dGraph::Mesh_vertex>& vertices, const Projected& a, const Projected& b, const Screen_area& area,
                  double width, std::uint32_t color);
    // The back walls of the box with their grid lines, behind everything
    void Add_back_lines(Scene_mesh& mesh, const std::vector<Box_line>& lines, const Screen_area& area, std::uint32_t edge_color,
                        std::uint32_t grid_color);
}
