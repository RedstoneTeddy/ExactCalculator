#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../data_classes/data_graph.hpp"
#include "../language/commands.hpp"
#include "curves.hpp"
#include "graph_view.hpp"
#include "plotter_3d.hpp"
#include "view_3d.hpp"

// Relations in a 2D graph (docs/PLAN.md, section 8.5): "x^2 + y^2 = 4" is an implicit curve, "y < x^2" or
// "x^2 + y^2 <= 4" a shaded region. The difference left - right is a surface z = g(x, y) on a lattice of the visible
// area (calculated by a Plotter_3d); the curve is where g is 0 (marching squares), the region where g < 0 or g > 0.
// lang::Split_relation finds them in the text.

namespace graph {

    // The lattice of the visible area for relations: cells about RELATION_CELL_PIXELS wide in x and in y, with
    // indices like Grid_3d (x = i * 2^level.x), so moving keeps the points that are still visible
    constexpr double RELATION_CELL_PIXELS = 6.0;
    Grid_3d Get_relation_grid(const dGraph::View& view, const Screen_area& area);

    // What a relation draws, in pixels: the lines where left = right, and for <, <=, > and >= the region where it
    // holds, as convex pieces (one per cell of the lattice, cut along the line)
    struct Relation_picture {
        std::vector<std::pair<Point, Point>> lines;
        std::vector<Polyline> region;
    };
    Relation_picture Get_relation_picture(const Plotter_3d& plotter, std::size_t function, lang::Relation_kind kind, const Grid_3d& grid,
                                          const dGraph::View& view, const Screen_area& area);
}
