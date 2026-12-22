#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../data_classes/data_graph.hpp"
#include "../number/number.hpp"

// The math of the visible area of a graph: pixels and plane, moving and zooming, the grid, and where the curve is
// calculated. No drawing here (that is ui/graph_tab.cpp), so all of it is tested.

namespace graph {

    // How far one can zoom: smaller steps than this are below the precision of a double near 1
    constexpr double MIN_SCALE = 1e-12; // Units per pixel
    constexpr double MAX_SCALE = 1e12;

    // The area of the graph on the screen, in pixels. y of the screen goes down, y of the plane goes up.
    struct Screen_area {
        double left = 0.0;
        double top = 0.0;
        double width = 800.0;
        double height = 600.0;
    };

    double To_screen_x(const dGraph::View& view, const Screen_area& area, double x);
    double To_screen_y(const dGraph::View& view, const Screen_area& area, double y);
    double To_plane_x(const dGraph::View& view, const Screen_area& area, double screen_x);
    double To_plane_y(const dGraph::View& view, const Screen_area& area, double screen_y);

    // The view moved by pixels: dragging the mouse 10 pixels right shows what was 10 pixels left
    dGraph::View Move_by_pixels(const dGraph::View& view, double dx, double dy);
    // Zoomed around a point of the screen, which stays where it is (the mouse). factor > 1 shows more (zooms out).
    // The scale stays between MIN_SCALE and MAX_SCALE.
    dGraph::View Zoom_at(const dGraph::View& view, const Screen_area& area, double screen_x, double screen_y,
                         double factor_x, double factor_y);

    // A round distance for grid lines: 1, 2 or 5 times a power of 10, so about "count" lines fit into "span"
    double Nice_step(double span, double count);
    // The multiples of "step" from "min" to "max". At most 1000 (an empty list for a broken step).
    std::vector<double> Grid_lines(double min, double max, double step);
    // The text of a grid line, with as many digits as the step needs: "0.5", "-3", "1.5e6", "2e-7". Never "-0".
    std::string Axis_label(double value, double step);

    // The curve is calculated at x = i * 2^level for whole i: the same points after moving, so they can be reused.
    // The level gives at least one point per pixel.
    struct Sample_range {
        int level = 0;
        std::int64_t first = 0;
        std::int64_t last = -1; // Empty when last < first
    };
    Sample_range Get_sample_range(const dGraph::View& view, const Screen_area& area);
    double Sample_x(int level, std::int64_t index);
    num::Number Sample_x_number(int level, std::int64_t index); // Exact: a fraction with a power of 2 below
}
