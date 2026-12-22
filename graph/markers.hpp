#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../data_classes/data_graph.hpp"
#include "curves.hpp"
#include "graph_view.hpp"
#include "plotter.hpp"

// What a graph shows about its curves besides the lines: the zeros, the places where two curves cross, and the
// minima and maxima (small marks, the exact value when the mouse is on one), and the y of every curve at the x of the
// mouse (the trace). Only for functions of x, not for curves (x(t), y(t)).

namespace graph {

    // More marks than this are not shown (Sin(x) zoomed far out would be covered with them)
    constexpr std::size_t MAX_MARKERS = 100;

    enum class Marker_kind { ZERO, CROSSING, MINIMUM, MAXIMUM };

    struct Marker {
        std::size_t function = 0;          // Index in the graph
        std::size_t item = 0;              // The item of a list ([Sin(x), Cos(x)]), 0 for a number
        std::optional<std::size_t> other;  // A crossing: the other function. Nothing for the others.
        std::size_t other_item = 0;
        std::int64_t index = 0;            // Between the points "index" and "index + 1" of the level, or at "index"
        bool on_point = false;             // Exactly at the point "index"
        Point point;                       // Where it is drawn, in pixels
        Marker_kind kind = Marker_kind::ZERO;
        std::int64_t top_end = 0;          // A minimum or maximum: its highest (lowest) points go from "index" to here
    };

    // The zeros of the visible functions, the crossings of two visible functions, and the minima and maxima that are
    // inside the area, ordered by x. A place where the curve jumps from - to + (a pole like 1/x at 0) is no zero, and
    // a pole like 1/x^2 is no maximum: toward a minimum or maximum the curve gets flatter, toward a pole steeper.
    std::vector<Marker> Find_markers(const Plotter& plotter, const std::vector<dGraph::Function>& functions,
                                     const Sample_range& range, const dGraph::View& view, const Screen_area& area);

    struct Marker_value {
        std::string x; // "x = 2", "x = 1/3", "x ≈ 1.41421356237"
        std::string y; // "y = 0", "y ≈ 2.56155281281"
    };
    // The place of a marker more exactly, calculated now (bisection with the number system of the console, at the
    // precision of the plotter; for a minimum or maximum on the sign of the derivative). Exact when it is exactly at
    // a point or at a simple fraction (denominator up to 1000). Nothing when there is no zero there after all, or the
    // function has no value there any more. A minimum or maximum without a derivative (Abs(x - 0.3)) is rounded to
    // 6 digits.
    std::optional<Marker_value> Get_marker_value(const Plotter& plotter, const Marker& marker, int level);

    struct Trace_point {
        std::size_t function = 0;
        std::size_t item = 0;
        double y = 0.0;
    };
    // The y of each curve of the visible functions at the calculated point nearest to x. Curves without a value
    // there, and points not calculated yet, are left out.
    std::vector<Trace_point> Get_trace(const Plotter& plotter, const std::vector<dGraph::Function>& functions,
                                       const Sample_range& range, double x);
}
