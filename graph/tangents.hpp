#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "../data_classes/data_graph.hpp"
#include "../data_classes/data_number.hpp"
#include "graph_view.hpp"
#include "markers.hpp"
#include "plotter.hpp"

// Right-click in a 2D graph (docs/PLAN.md, section 8.8): the tangent of a curve at a place, and the exact value of a
// mark (a zero, a crossing, a minimum or a maximum) as a line for the console, where it gets all N digits.
// Only for functions of x, like the marks.

namespace graph {

    // The curve nearest to the mouse, at most "max_pixels" above or below it: a visible function of x and an item
    // of its list. Nothing when no curve is that near.
    struct Curve_choice {
        std::size_t function = 0;
        std::size_t item = 0;
    };
    std::optional<Curve_choice> Nearest_curve(const Plotter& plotter, const std::vector<dGraph::Function>& functions,
                                              const Sample_range& range, const dGraph::View& view, const Screen_area& area,
                                              double mouse_x, double mouse_y, double max_pixels);

    // The place of a tangent at the mouse: x rounded to a short decimal number, finer than a pixel ("pixel_width":
    // the width of one pixel on the plane), so 1.5 is 1.5 and not 1.49999237. Exact.
    num::Number Tangent_place(double x, double pixel_width);

    struct Tangent {
        num::Number x;
        num::Number y;
        num::Number slope;
        std::string line;     // The tangent as a function of x, to draw it: "3*x - 2.25"
        std::string x_text;   // "x = 1.5"
        std::string y_text;   // "y = 2.25", "y ≈ 0.997494986604"
        std::string slope_text; // "slope = 3", "slope ≈ 0.0707372016677"
        bool exact = false;   // y and the slope are exact, so "line" is too
    };
    // The tangent of item "item" of function "function" at x: y from the function, the slope from its derivative,
    // with the number system of the console at the precision of the plotter. Nothing where the function has no value
    // or no derivative.
    std::optional<Tangent> Get_tangent(const Plotter& plotter, std::size_t function, std::size_t item, const num::Number& x);

    // A number as text the parser reads: a fraction with a short decimal form as that decimal ("1.5", not "3/2"),
    // others like To_input_text ("1/3", "1.4142135623730950")
    std::string Number_input_text(const num::Number& value, const dNumber::Precision& precision);

    // "m*x + c" as text that the parser reads: "3*x - 2.25", "-x", "1/3*x + 2", "5". A short decimal stays a
    // decimal (1.5, not 3/2), other numbers like To_input_text.
    std::string Line_text(const num::Number& slope, const num::Number& constant, const dNumber::Precision& precision);

    // The calculation of a mark for the console, between the two points of the plotter around it:
    // "Solve(x=1, 1.5, x^2 - 2)" for a zero, "Solve(x=0, 0.5, (Cos(x)) - (x))" for a crossing,
    // "Solve(x=0.5, 1, Derivative(x=x, x^3 - x))" for a minimum or maximum. An item of a list is "(f)[1]".
    // "level": of the range the marks were found in.
    std::string Marker_command(const Plotter& plotter, const Marker& marker, int level);
}
