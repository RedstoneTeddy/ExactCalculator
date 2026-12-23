#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../data_classes/data_graph.hpp"
#include "graph_view.hpp"

// The math of a 3D graph (docs/PLAN.md, section 8.1): where its points are calculated, the box it is drawn in, how a
// point of the box gets onto the screen, turning, moving and zooming, the automatic z range and clipping at the box.
// No drawing here (that is ui/graph_3d_tab.cpp), so all of it is tested.

namespace graph {

    struct Vec3 {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
    };

    // The part of space that is shown, in plane units
    struct Box_3d {
        double x_min = -1.0;
        double x_max = 1.0;
        double y_min = -1.0;
        double y_max = 1.0;
        double z_min = -1.0;
        double z_max = 1.0;
    };

    // The box is scaled to x and y from -1 to 1 and z from -BOX_HALF_HEIGHT to BOX_HALF_HEIGHT, so a surface of any
    // size fills it
    constexpr double BOX_HALF_HEIGHT = 0.8;

    // The box of the view, with this z range
    Box_3d Get_box(const dGraph::View_3d& view, double z_min, double z_max);
    // A point in plane units -> the scaled box
    Vec3 To_scaled(const Box_3d& box, const Vec3& point);

    // A point on the screen, and how near it is to the viewer (bigger is nearer)
    struct Projected {
        double x = 0.0;
        double y = 0.0;
        double depth = 0.0;
    };
    // A point of the scaled box on the screen: orthographic, the middle of the box in the middle of the area
    Projected Project(const dGraph::View_3d& view, const Screen_area& area, const Vec3& scaled);
    // Pixels per unit of the scaled box: the whole box fits into the area with zoom 1
    double Pixels_per_unit(const dGraph::View_3d& view, const Screen_area& area);
    // The direction to the viewer, in the scaled box (length 1): depth = scaled · this
    Vec3 Viewer_direction(const dGraph::View_3d& view);

    // Dragging the mouse: turns the box (right: around z, down: seen more from above). The pitch stays from
    // -90° to 90°.
    dGraph::View_3d Turn_3d(const dGraph::View_3d& view, double dx, double dy);
    // Shift + drag: the x-y plane under the mouse moves with it
    dGraph::View_3d Move_3d(const dGraph::View_3d& view, const Screen_area& area, double dx, double dy);
    // The fields "x from" / "to" and "y from" / "to": that axis shows from "from" to "to" (from < to)
    dGraph::View_3d With_x_range(const dGraph::View_3d& view, double from, double to);
    dGraph::View_3d With_y_range(const dGraph::View_3d& view, double from, double to);
    // The mouse wheel: factor > 1 shows more of the x-y area (new points are needed)
    dGraph::View_3d Zoom_area_3d(const dGraph::View_3d& view, double factor);
    // Ctrl + wheel: factor > 1 makes the picture bigger (no new points)
    dGraph::View_3d Zoom_picture_3d(const dGraph::View_3d& view, double factor);

    // The keys (W A S D, Q E, the arrows, see Key_motion) held for "seconds". The arrows move along the axes, however
    // the graph is turned: Right and Left along x, Up and Down along y. "lift" (z) is not used here (Lift_z_range).
    constexpr double KEY_TURN_PER_SECOND = 1.5; // Radians: a full turn in about 4 seconds
    constexpr double KEY_TILT_PER_SECOND = 1.0;
    dGraph::View_3d Apply_keys_3d(const dGraph::View_3d& view, const Key_motion& keys, double seconds);
    // Shift + Up / Down: the z range moved by half its height per second ("lift" 1 is up)
    std::pair<double, double> Lift_z_range(double z_min, double z_max, int lift, double seconds);

    // A surface is calculated at x = i * 2^level.x, y = j * 2^level.y for whole i and j (exact fractions, like 2D),
    // so moving keeps the points. Each level gives MIN_CELLS_3D to 2 * MIN_CELLS_3D cells along its axis, so a long
    // x range and a short y range both get enough points.
    constexpr std::int64_t MIN_CELLS_3D = 48;
    // The thread calculates every COARSEST_STEP_3D-th point first, then every half of that, ... down to every point
    constexpr int COARSEST_STEP_3D = 16;
    struct Levels {
        int x = 0;
        int y = 0;
        auto operator<=>(const Levels& other) const = default;
    };
    struct Grid_3d {
        Levels level;
        std::int64_t first_x = 0;
        std::int64_t last_x = -1; // Empty when last < first
        std::int64_t first_y = 0;
        std::int64_t last_y = -1;
        bool Is_empty() const { return this->last_x < this->first_x || this->last_y < this->first_y; }
        bool operator==(const Grid_3d& other) const = default;
    };
    Grid_3d Get_grid_3d(const dGraph::View_3d& view);
    // How coarse a point is: the biggest step (1, 2, 4, ... COARSEST_STEP_3D) of which both indices are multiples
    int Coarseness(std::int64_t i, std::int64_t j);

    // The z range for these values (NaN is left out): from the 5 % to the 95 % quantile, widened by the distance
    // between them on each side, but never beyond the smallest and the biggest value. So a smooth surface keeps all
    // of it and a pole is cut off. No values: -1 to 1. All the same value v: v - 1 to v + 1.
    std::pair<double, double> Auto_z_range(std::vector<double> values);

    // The part of a convex polygon (in plane units) inside the box. Empty when nothing is inside.
    std::vector<Vec3> Clip_to_box(const std::vector<Vec3>& polygon, const Box_3d& box);
    // The part of a line inside the box, or nothing
    std::optional<std::pair<Vec3, Vec3>> Clip_line_to_box(const Vec3& a, const Vec3& b, const Box_3d& box);
}
