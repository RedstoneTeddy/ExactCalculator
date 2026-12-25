#include "tangents.hpp"

#include <cmath>
#include <cstdint>
#include <format>

#include "../number/number_text.hpp"

// "Library-private" functions
namespace {
    constexpr int SHOWN_DIGITS = 12;
    constexpr std::uint64_t MAX_DECIMAL_PLACES = 30;

    std::string Rounded_text(double value) {
        std::string text = std::format("{:.{}g}", value, SHOWN_DIGITS);
        return text == "-0" ? "0" : text;
    }

    // "name = 3", or "name ≈ 0.997" for a rounded value
    std::string Value_text(const std::string& name, const num::Number& value, const dNumber::Precision& precision) {
        return value.Is_exact() ? name + " = " + graph::Number_input_text(value, precision) : name + " \xE2\x89\x88 " + Rounded_text(value.To_double());
    }

    // The text of a function for a calculation in the console: in "()" when it is part of more, with "[item]" for
    // an item of a list
    std::string Function_part(const graph::Plotter& plotter, std::size_t function, std::size_t item, int level, std::int64_t index,
                              bool alone) {
        std::string text = plotter.Get_text(function);
        const std::size_t first = text.find_first_not_of(" \t");
        const std::size_t last = text.find_last_not_of(" \t");
        text = first == std::string::npos ? "" : text.substr(first, last - first + 1);
        const graph::Sample* sample = plotter.Find(function, level, index);
        const bool list = item > 0 || (sample != nullptr && sample->size() > 1);
        if (list) {
            return "(" + text + ")[" + std::to_string(item) + "]";
        }
        return alone ? text : "(" + text + ")";
    }
}

namespace graph {


    std::string Number_input_text(const num::Number& value, const dNumber::Precision& precision) {
        if (!value.Is_exact() || !value.Is_fraction()) {
            return num::To_input_text(value, precision);
        }
        const num::Fraction& fraction = value.Get_fraction();
        for (std::uint64_t places = 0; places <= MAX_DECIMAL_PLACES; places++) {
            const num::Fraction scaled = num::Multiply(fraction, num::Make_fraction(num::BigInt::Power_of_ten(places)));
            if (!num::Is_integer(scaled)) {
                continue;
            }
            std::string digits = scaled.numerator.Abs().To_text();
            if (places > 0) {
                if (digits.size() <= places) {
                    digits.insert(0, places + 1 - digits.size(), '0');
                }
                digits.insert(digits.size() - places, ".");
            }
            return (fraction.numerator.Is_negative() ? "-" : "") + digits;
        }
        return num::To_input_text(value, precision);
    }


    std::optional<Curve_choice> Nearest_curve(const Plotter& plotter, const std::vector<dGraph::Function>& functions,
                                              const Sample_range& range, const dGraph::View& view, const Screen_area& area,
                                              double mouse_x, double mouse_y, double max_pixels) {
        std::optional<Curve_choice> nearest;
        double best = max_pixels;
        for (const Trace_point& point : Get_trace(plotter, functions, range, To_plane_x(view, area, mouse_x))) {
            const double distance = std::abs(To_screen_y(view, area, point.y) - mouse_y);
            if (distance <= best) {
                best = distance;
                nearest = Curve_choice{point.function, point.item};
            }
        }
        return nearest;
    }

    num::Number Tangent_place(double x, double pixel_width) {
        if (!std::isfinite(x)) {
            return num::Number::From_int(0);
        }
        // A step of 1, 0.1, 0.01, ... that is at most a pixel
        const int exponent = static_cast<int>(std::floor(std::log10(std::max(pixel_width, 1e-300))));
        const double step = std::pow(10.0, exponent);
        const double whole = std::round(x / step);
        if (!(std::abs(whole) < 1e15)) {
            return num::Number::From_fraction(num::Make_fraction(num::BigInt(static_cast<std::int64_t>(std::round(x)))), dNumber::Precision{});
        }
        const num::BigInt count(static_cast<std::int64_t>(whole));
        const num::BigInt power = num::BigInt::Power_of_ten(static_cast<std::uint64_t>(std::abs(exponent)));
        const num::Fraction place = exponent < 0 ? num::Make_fraction(count, power) : num::Make_fraction(count * power);
        return num::Number::From_fraction(place, dNumber::Precision{});
    }

    std::optional<Tangent> Get_tangent(const Plotter& plotter, std::size_t function, std::size_t item, const num::Number& x) {
        const std::optional<std::vector<num::Number>> values = plotter.Evaluate_at(function, x);
        const std::optional<std::vector<num::Number>> slopes = plotter.Evaluate_derivative_at(function, x);
        if (!values || !slopes || item >= values->size() || item >= slopes->size()) {
            return std::nullopt;
        }
        const dNumber::Precision& precision = plotter.Get_precision();
        Tangent tangent{x, (*values)[item], (*slopes)[item], "", "", "", "", false};
        if (!std::isfinite(tangent.y.To_double()) || !std::isfinite(tangent.slope.To_double())) {
            return std::nullopt;
        }
        tangent.exact = tangent.y.Is_exact() && tangent.slope.Is_exact();
        // y = slope * (x - x0) + y0 = slope * x + (y0 - slope * x0)
        const num::Number constant = num::Subtract(tangent.y, num::Multiply(tangent.slope, x, precision), precision);
        tangent.line = Line_text(tangent.slope, constant, precision);
        tangent.x_text = Value_text("x", x, precision);
        tangent.y_text = Value_text("y", tangent.y, precision);
        tangent.slope_text = Value_text("slope", tangent.slope, precision);
        return tangent;
    }

    std::string Line_text(const num::Number& slope, const num::Number& constant, const dNumber::Precision& precision) {
        std::string text;
        if (!slope.Is_zero()) {
            const bool one = slope.Is_exact() && num::Compare(num::Abs(slope), num::Number::From_int(1)) == 0;
            text = slope.Sign() < 0 ? "-" : "";
            text += one ? "x" : graph::Number_input_text(num::Abs(slope), precision) + "*x";
        }
        if (constant.Is_zero()) {
            return text.empty() ? "0" : text;
        }
        if (text.empty()) {
            return graph::Number_input_text(constant, precision);
        }
        return text + (constant.Sign() < 0 ? " - " : " + ") + graph::Number_input_text(num::Abs(constant), precision);
    }

    std::string Marker_command(const Plotter& plotter, const Marker& marker, int level) {
        const dNumber::Precision& precision = plotter.Get_precision();
        const bool extremum = marker.kind == Marker_kind::MINIMUM || marker.kind == Marker_kind::MAXIMUM;
        // The same ends as Get_marker_value: the zero (of the derivative) is between them
        std::int64_t low = marker.index;
        std::int64_t high = marker.on_point ? marker.index : marker.index + 1;
        if (extremum && !marker.on_point) {
            low = marker.index - 1;
            high = marker.top_end + 1;
        }
        const std::string ends = "x=" + graph::Number_input_text(Sample_x_number(level, low), precision) + ", "
                               + graph::Number_input_text(Sample_x_number(level, high), precision) + ", ";
        const std::string own = Function_part(plotter, marker.function, marker.item, level, marker.index, !marker.other);
        if (marker.other) {
            const std::string other = Function_part(plotter, *marker.other, marker.other_item, level, marker.index, false);
            return "Solve(" + ends + own + " - " + other + ")";
        }
        if (extremum) {
            return "Solve(" + ends + "Derivative(x=x, " + own + "))";
        }
        return "Solve(" + ends + own + ")";
    }
}
