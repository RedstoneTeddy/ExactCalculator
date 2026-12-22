#pragma once

#include <string>
#include <vector>

// Plain data of a graph (docs/PLAN.md, section 8). A console owns its graphs, so they are saved with the session.

namespace dGraph {

    constexpr int COLOR_COUNT = 8; // The UI has this many colors for curves (ui/colors.hpp)

    struct Function {
        std::string text;  // A function of x, as typed: "x^2", "Sin(x)", "f(x) + a". Or a curve: "(Cos(t), Sin(t))"
        int color = 0;     // 0 to COLOR_COUNT - 1
        bool visible = true;
        std::string t_from = "0";    // Only for a curve: t goes from here
        std::string t_to = "2*Pi";   // to here
        bool operator==(const Function& other) const = default;
    };

    // What part of the plane is shown: the point in the middle, and how much one pixel is
    struct View {
        double center_x = 0.0;
        double center_y = 0.0;
        double scale_x = 0.025; // Units per pixel: 800 pixels show -10 to 10
        double scale_y = 0.025;
        bool operator==(const View& other) const = default;
    };

    struct Graph {
        int id = 0; // Given by the console, unique in it. Not saved.
        std::vector<Function> functions;
        View view;
        bool legend = true; // The functions and their colors in a corner of the graph (also in the PNG)
    };
}
