#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "../data_classes/data_graph.hpp"
#include "graph_view.hpp"
#include "plotter.hpp"

// What the graph tab draws, as plain numbers: the lines of the curves in pixels, the title of the tab and where a
// picture is saved. The drawing itself is in ui/graph_tab.cpp.

namespace graph {

    struct Point {
        double x = 0.0;
        double y = 0.0;
    };

    // One unbroken line of a curve, in pixels of the screen
    using Polyline = std::vector<Point>;

    // The lines of one function in the range: one curve per item of a list, broken where there is no value
    // (Sqrt(x) left of 0) and where it jumps across the whole area against the way it went (Tan(x), 1/x at 0).
    // y is clamped far outside the area, so huge values still draw a steep line.
    // For a curve (x(t), y(t)) its points along t, whatever the range is. A curve that stays at one place, like
    // (1, 2), gives a line of one point: it is drawn as a dot. Lists give one curve (or dot) per item:
    // ([1, 2, 3], [2, 4, 5]) is three dots.
    std::vector<Polyline> Get_curves(const Plotter& plotter, std::size_t function, const Sample_range& range,
                                     const dGraph::View& view, const Screen_area& area);

    // The title of a graph tab: the visible functions, "x^2, Sin(x)", cut after about 40 letters with "...".
    // "Graph" if there is none.
    std::string Graph_title(const std::vector<dGraph::Function>& functions);

    // Where "Export PNG" writes: a name goes into the folder, a full path is used as it is. ".png" is added when
    // there is no extension.
    std::filesystem::path Get_png_path(const std::filesystem::path& folder, std::string_view name);
    // "graphs" next to the program
    std::filesystem::path Get_default_graphs_folder();
}
