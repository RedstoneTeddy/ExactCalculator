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

    // The fields "x from / to" and "y from / to": that axis fills the area from "from" to "to" (from < to)
    dGraph::View With_x_range(const dGraph::View& view, const Screen_area& area, double from, double to);
    dGraph::View With_y_range(const dGraph::View& view, const Screen_area& area, double from, double to);
    // "Equal scale": a unit is as long in x as in y, so circles are round. The bigger scale of the two is used, so all
    // that was visible stays visible, around the same middle.
    dGraph::View Equal_scale(const dGraph::View& view);

    // An end of a range as the text of its field (x from, z to, ...): rounded to about 1/10000 of the length "size",
    // short, and readable by the calculator: "3.142", "-1.235e8", "0"
    std::string Range_end_text(double value, double size);

    // The keys that are held down over a graph (docs/PLAN.md, section 8.2), each -1, 0 or 1. Holding a key moves the
    // view at a steady speed, the same at any number of frames per second.
    struct Key_motion {
        int turn = 0;    // 3D: D (1) and A (-1) turn around the z axis, like dragging right and left
        int tilt = 0;    // 3D: W (1) shows it more from above, S (-1) more from the side or below
        int zoom = 0;    // E (1) shows less (closer), Q (-1) more, like the mouse wheel
        int picture = 0; // 3D: Shift + E (1) and Shift + Q (-1): a bigger or smaller picture, like Ctrl + wheel
        int right = 0;   // The arrows Right (1) and Left (-1) move the view (in 3D along the x axis)
        int forward = 0; // Up (1) and Down (-1): in 2D up and down, in 3D along the y axis
        int lift = 0;    // 3D: Shift + Up (1) and Shift + Down (-1) move the z range (along the z axis)
        bool Any() const {
            return this->turn != 0 || this->tilt != 0 || this->zoom != 0 || this->picture != 0 || this->right != 0
                || this->forward != 0 || this->lift != 0;
        }
    };
    // A frame longer than this (the window waited for input) moves the view only this far
    constexpr double MAX_KEY_SECONDS = 0.1;
    // The arrows move the view by this part of the visible area per second; E and Q show half or twice of it
    constexpr double KEY_MOVE_PER_SECOND = 0.5;
    constexpr double KEY_ZOOM_PER_SECOND = 0.5;
    // The 2D view after holding the keys for "seconds"
    dGraph::View Apply_keys(const dGraph::View& view, const Screen_area& area, const Key_motion& keys, double seconds);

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
