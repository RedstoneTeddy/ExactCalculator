#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../data_classes/data_graph.hpp"
#include "curves.hpp"
#include "implicit_3d.hpp"
#include "plotter_3d.hpp"
#include "view_3d.hpp"

// What a 3D graph tab draws, as plain numbers (docs/PLAN.md, section 8.1): the box with its walls and labels, and
// the surfaces and curves as small pieces with a depth at every corner. The graphics card draws them with a depth
// buffer (scene_mesh.hpp, engine/scene_canvas.hpp), so what is nearer covers what is behind, pixel by pixel.

namespace graph {

    // The box of a 3D graph: x and y from the view, z from the fields, or automatic where a field is empty
    // (Auto_z_range of the values that are done in the area). "z_like_x": without any values (only implicit
    // surfaces, which need the box first), z goes from x_min to x_max, so x^2 + y^2 + z^2 = 25 fits in.
    Box_3d Get_scene_box(const Plotter_3d& plotter, std::size_t function_count, const Grid_3d& grid, const dGraph::View_3d& view,
                         bool z_like_x = false);

    // DOT: a curve that stays at one place, like (1, 2, 3), so it can be seen (one point)
    enum class Scene_kind { TRIANGLE, LINE, DOT };

    struct Scene_item {
        Scene_kind kind = Scene_kind::TRIANGLE;
        std::size_t function = 0;
        std::size_t item = 0;       // The item of a list: [x, -x] gives two surfaces
        double depth = 0.0;         // Bigger is nearer
        double shade = 1.0;         // A triangle: 0.35 (seen from the side of the light) to 1 (facing it)
        // On the screen, with their depth: a triangle cut at the box (3 or more corners), or the 2 ends of a line, a dot
        std::vector<Projected> points;
        std::vector<Vec3> world;    // The same points in plane units
        std::vector<std::pair<Projected, Projected>> grid_lines; // Lines of the grid on the surface, drawn over the triangle
    };

    // The surfaces (with the step that is done) and curves, cut at the box, in no order.
    // Every GRID_LINE_CELLS-th line of the lattice is drawn on a surface. "min_step": surfaces use at least every
    // min_step-th line of the lattice (1, 2, 4, ...), for a quick picture while the view moves.
    constexpr std::int64_t GRID_LINE_CELLS = 4;
    // "implicit": the triangles of the implicit surfaces (x^2 + y^2 + z^2 = 1), when there are any.
    std::vector<Scene_item> Build_scene(const Plotter_3d& plotter, std::size_t function_count, const Grid_3d& grid,
                                        const dGraph::View_3d& view, const Screen_area& area, const Box_3d& box, int min_step = 1,
                                        const Implicit_plotter* implicit = nullptr);

    // While the view is turned, moved or zoomed, the scene is made again in every frame. A scene with more triangles
    // than this (at every line) is then made with every 2nd or 4th line, so turning stays smooth.
    constexpr std::size_t MAX_MOVING_TRIANGLES = 30'000;
    // The step for Build_scene while the view moves, for a scene with this many pieces at step 1
    int Step_while_moving(std::size_t full_pieces);

    // The point under the mouse: the front-most triangle there, or a curve that is at most "max_distance" pixels
    // away (and in front of the triangles there)
    struct Scene_hit {
        std::size_t function = 0;
        std::size_t item = 0;
        Vec3 point;
        Point screen;
    };
    std::optional<Scene_hit> Find_hit(const std::vector<Scene_item>& scene, double x, double y, double max_distance);

    // The box: its back walls with grid lines (drawn first), its front edges (drawn last) and the numbers along
    // three of its edges
    struct Box_line {
        Point from;
        Point to;
        bool edge = false; // An edge of the box, else a grid line on a wall
    };
    struct Box_label {
        Point at;          // On the edge
        Point away;        // Direction (length 1) away from the box on the screen, to put the text next to the edge
        std::string text;
        bool name = false; // "x", "y" or "z" at the end of an edge
    };
    struct Box_picture {
        std::vector<Box_line> back;
        std::vector<Box_line> front;
        std::vector<Box_label> labels;
    };
    // "line_count": about how many grid lines along each axis. An axis that points almost at the viewer gets no numbers
    // (they would cover each other).
    Box_picture Get_box_picture(const dGraph::View_3d& view, const Screen_area& area, const Box_3d& box, double line_count);
}
