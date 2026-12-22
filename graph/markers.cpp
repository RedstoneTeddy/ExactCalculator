#include "markers.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "../number/number_text.hpp"

// "Library-private" functions
namespace {
    using graph::Sample;

    // Enough for the bisection: below this the halves are smaller than a double can show
    constexpr int MAX_BISECTION_STEPS = 64;
    constexpr std::int64_t MAX_SIMPLE_DENOMINATOR = 1000;
    constexpr int SHOWN_DIGITS = 12;
    constexpr int ROUGH_DIGITS = 6; // A minimum or maximum only from the points
    const dNumber::Precision EXACT_STEPS{60, 10}; // The middle of two points: fractions with a power of 2 below

    // The value a marker looks at: y of one curve, or the distance between two curves. Nothing without a value.
    std::optional<double> Difference(const Sample* sample, const Sample* other_sample, std::size_t item, std::size_t other_item,
                                     bool crossing) {
        if (sample == nullptr || item >= sample->size() || std::isnan((*sample)[item])) {
            return std::nullopt;
        }
        if (!crossing) {
            return (*sample)[item];
        }
        if (other_sample == nullptr || other_item >= other_sample->size() || std::isnan((*other_sample)[other_item])) {
            return std::nullopt;
        }
        return (*sample)[item] - (*other_sample)[other_item];
    }

    // Toward a zero the values get smaller, toward a pole bigger. A missing neighbor does not count against it.
    bool Gets_smaller_toward(std::optional<double> outer, double inner) {
        return !outer || std::abs(inner) <= std::abs(*outer);
    }

    // The same for the exact numbers of the bisection
    std::optional<num::Number> Exact_difference(const graph::Plotter& plotter, const graph::Marker& marker, const num::Number& x) {
        const std::optional<std::vector<num::Number>> values = plotter.Evaluate_at(marker.function, x);
        if (!values || marker.item >= values->size()) {
            return std::nullopt;
        }
        if (!marker.other) {
            return (*values)[marker.item];
        }
        const std::optional<std::vector<num::Number>> others = plotter.Evaluate_at(*marker.other, x);
        if (!others || marker.other_item >= others->size()) {
            return std::nullopt;
        }
        return num::Subtract((*values)[marker.item], (*others)[marker.other_item], plotter.Get_precision());
    }

    // The fraction with the smallest denominator (up to MAX_SIMPLE_DENOMINATOR) from "low" to "high", if there is one
    std::optional<num::Number> Simple_fraction_between(double low, double high) {
        const double x = (low + high) / 2.0;
        // Continued fraction of x: the best fractions p/q, each with a bigger q
        std::int64_t p0 = 0, q0 = 1, p1 = 1, q1 = 0;
        double rest = x;
        for (int step = 0; step < 40; step++) {
            const double whole = std::floor(rest);
            if (std::abs(whole) > 1e15) {
                return std::nullopt;
            }
            const auto a = static_cast<std::int64_t>(whole);
            const std::int64_t p2 = a * p1 + p0;
            const std::int64_t q2 = a * q1 + q0;
            if (q2 > MAX_SIMPLE_DENOMINATOR) {
                return std::nullopt;
            }
            const double value = static_cast<double>(p2) / static_cast<double>(q2);
            if (value >= low && value <= high) {
                return num::Divide(num::Number::From_int(p2), num::Number::From_int(q2), EXACT_STEPS);
            }
            p0 = p1; q0 = q1; p1 = p2; q1 = q2;
            if (rest == whole) {
                return std::nullopt;
            }
            rest = 1.0 / (rest - whole);
        }
        return std::nullopt;
    }

    std::string Rounded_text(double value, int digits) {
        std::string text = std::format("{:.{}g}", value, digits);
        return text == "-0" ? "0" : text;
    }
}

namespace graph {

    std::vector<Marker> Find_markers(const Plotter& plotter, const std::vector<dGraph::Function>& functions,
                                     const Sample_range& range, const dGraph::View& view, const Screen_area& area) {
        std::vector<Marker> markers;
        const auto find = [&](std::size_t function, std::int64_t index) { return plotter.Find(function, range.level, index); };
        // The most items any sample of a function has, so every curve of a list is looked at
        const auto item_count = [&](std::size_t function) {
            std::size_t count = 0;
            for (std::int64_t i = range.first; i <= range.last; i++) {
                if (const Sample* sample = find(function, i)) {
                    count = std::max(count, sample->size());
                }
            }
            return count;
        };
        const auto look_at = [&](std::size_t function, std::size_t item, std::optional<std::size_t> other, std::size_t other_item) {
            const auto difference = [&](std::int64_t index) {
                return Difference(find(function, index), other ? find(*other, index) : nullptr, item, other_item, other.has_value());
            };
            const auto y_at = [&](std::int64_t index) { return (*find(function, index))[item]; };
            for (std::int64_t i = range.first; i <= range.last; i++) {
                const std::optional<double> a = difference(i);
                if (!a) {
                    continue;
                }
                Marker marker{function, item, other, other_item, i, false, {}, other ? graph::Marker_kind::CROSSING : graph::Marker_kind::ZERO};
                double x = Sample_x(range.level, i);
                double y = other ? y_at(i) : 0.0;
                if (*a == 0.0) {
                    marker.on_point = true;
                } else {
                    const std::optional<double> b = i < range.last ? difference(i + 1) : std::nullopt;
                    if (!b || *b == 0.0 || (*a < 0.0) == (*b < 0.0)) {
                        continue;
                    }
                    if (!Gets_smaller_toward(difference(i - 1), *a) || !Gets_smaller_toward(i + 1 < range.last ? difference(i + 2) : std::nullopt, *b)) {
                        continue; // A pole
                    }
                    const double t = *a / (*a - *b);
                    x += t * (Sample_x(range.level, i + 1) - x);
                    if (other) {
                        y += t * (y_at(i + 1) - y);
                    }
                }
                marker.point = Point{To_screen_x(view, area, x), To_screen_y(view, area, y)};
                if (marker.point.y >= area.top && marker.point.y <= area.top + area.height) {
                    markers.push_back(marker);
                }
            }
        };

        // A minimum or maximum: a point higher (lower) than both neighbors, or two equal ones (a top between them)
        const auto look_for_tops = [&](std::size_t function, std::size_t item) {
            const auto y_of = [&](std::int64_t index) -> std::optional<double> {
                const Sample* sample = find(function, index);
                if (sample == nullptr || item >= sample->size() || std::isnan((*sample)[item])) {
                    return std::nullopt;
                }
                return (*sample)[item];
            };
            // Toward the top the steps get smaller, toward a pole (1/x^2) bigger. A missing neighbor does not count.
            const auto flatter = [](std::optional<double> outer, double inner, double top) {
                return !outer || std::abs(top - inner) <= std::abs(inner - *outer);
            };
            for (std::int64_t i = range.first + 1; i < range.last; i++) {
                const std::optional<double> left = y_of(i - 1);
                const std::optional<double> top = y_of(i);
                std::optional<double> right = y_of(i + 1);
                if (!left || !top || !right) {
                    continue;
                }
                std::int64_t end = i;
                if (*right == *top) {
                    end = i + 1;
                    right = y_of(i + 2);
                    if (!right) {
                        continue;
                    }
                }
                const bool maximum = *top > *left && *top > *right;
                const bool minimum = *top < *left && *top < *right;
                if ((!maximum && !minimum) || !flatter(y_of(i - 2), *left, *top) || !flatter(y_of(end + 2), *right, *top)) {
                    continue;
                }
                // The top of the parabola through the three points; between two equal points their middle
                double x = Sample_x(range.level, i);
                double y = *top;
                const double step = Sample_x(range.level, 1);
                if (end > i) {
                    x += step / 2.0;
                } else {
                    const double bend = *left - 2.0 * *top + *right;
                    const double offset = std::clamp(0.5 * (*left - *right) / bend, -1.0, 1.0);
                    x += offset * step;
                    y -= 0.25 * (*left - *right) * offset;
                }
                Marker marker{function, item, std::nullopt, 0, i, false, {}, maximum ? Marker_kind::MAXIMUM : Marker_kind::MINIMUM, end};
                marker.point = Point{To_screen_x(view, area, x), To_screen_y(view, area, y)};
                if (marker.point.y >= area.top && marker.point.y <= area.top + area.height) {
                    markers.push_back(marker);
                }
            }
        };

        for (std::size_t f = 0; f < functions.size(); f++) {
            if (!functions[f].visible) {
                continue;
            }
            const std::size_t items = item_count(f);
            for (std::size_t item = 0; item < items; item++) {
                look_at(f, item, std::nullopt, 0);
                look_for_tops(f, item);
                for (std::size_t g = f + 1; g < functions.size(); g++) {
                    if (!functions[g].visible) {
                        continue;
                    }
                    const std::size_t other_items = item_count(g);
                    for (std::size_t other_item = 0; other_item < other_items; other_item++) {
                        look_at(f, item, g, other_item);
                    }
                }
            }
        }
        std::ranges::stable_sort(markers, {}, [](const Marker& marker) { return marker.point.x; });
        if (markers.size() > MAX_MARKERS) {
            markers.clear(); // Too many to be useful: none, instead of some at random
        }
        return markers;
    }

    std::optional<Marker_value> Get_marker_value(const Plotter& plotter, const Marker& marker, int level) {
        const dNumber::Precision& precision = plotter.Get_precision();
        const bool extremum = marker.kind == Marker_kind::MINIMUM || marker.kind == Marker_kind::MAXIMUM;
        // What is 0 at the place: y, the difference of two curves, or the derivative
        const auto value_at = [&](const num::Number& x) -> std::optional<num::Number> {
            if (!extremum) {
                return Exact_difference(plotter, marker, x);
            }
            const std::optional<std::vector<num::Number>> slopes = plotter.Evaluate_derivative_at(marker.function, x);
            if (!slopes || marker.item >= slopes->size()) {
                return std::nullopt;
            }
            return (*slopes)[marker.item];
        };
        const auto y_text = [&](const num::Number& x, bool exact_place, int digits) -> std::optional<std::string> {
            if (marker.kind == Marker_kind::ZERO) {
                return "y = 0";
            }
            const std::optional<std::vector<num::Number>> values = plotter.Evaluate_at(marker.function, x);
            if (!values || marker.item >= values->size()) {
                return std::nullopt;
            }
            const num::Number& y = (*values)[marker.item];
            return exact_place && y.Is_exact() ? "y = " + num::To_input_text(y, precision) : "y \xE2\x89\x88 " + Rounded_text(y.To_double(), digits);
        };
        const auto rounded_value = [&](const num::Number& x, int digits) -> std::optional<Marker_value> {
            const std::optional<std::string> y = y_text(x, false, digits);
            return y ? std::optional<Marker_value>(Marker_value{"x \xE2\x89\x88 " + Rounded_text(x.To_double(), digits), *y}) : std::nullopt;
        };
        const auto exact_value = [&](const num::Number& x) -> std::optional<Marker_value> {
            const std::optional<num::Number> value = value_at(x);
            if (!value || !value->Is_zero() || !value->Is_exact()) {
                return std::nullopt;
            }
            const std::optional<std::string> y = y_text(x, true, SHOWN_DIGITS);
            return y ? std::optional<Marker_value>(Marker_value{"x = " + num::To_input_text(x, precision), *y}) : std::nullopt;
        };
        // A minimum or maximum that the derivative can not find (Abs(x - 0.3) has none there): its top point
        const auto top_point = [&]() -> std::optional<Marker_value> {
            if (!extremum) {
                return std::nullopt;
            }
            const num::Number x = num::Divide(num::Add(Sample_x_number(level, marker.index), Sample_x_number(level, marker.top_end), EXACT_STEPS),
                                              num::Number::From_int(2), EXACT_STEPS);
            return rounded_value(x, ROUGH_DIGITS);
        };

        num::Number low = Sample_x_number(level, extremum ? marker.index - 1 : marker.index);
        if (marker.on_point) {
            if (std::optional<Marker_value> exact = exact_value(low)) {
                return exact;
            }
            return rounded_value(low, SHOWN_DIGITS);
        }
        num::Number high = Sample_x_number(level, extremum ? marker.top_end + 1 : marker.index + 1);
        std::optional<num::Number> low_value = value_at(low);
        const std::optional<num::Number> high_value = value_at(high);
        if (!low_value || !high_value || low_value->Sign() == 0 || low_value->Sign() == high_value->Sign()) {
            return top_point();
        }
        const double start_size = std::abs(low_value->To_double()) + std::abs(high_value->To_double());
        double end_size = start_size;
        const num::Number two = num::Number::From_int(2);
        for (int step = 0; step < MAX_BISECTION_STEPS; step++) {
            const num::Number middle = num::Divide(num::Add(low, high, EXACT_STEPS), two, EXACT_STEPS);
            if (middle.To_double() == low.To_double() || middle.To_double() == high.To_double()) {
                break; // As exact as a double shows it
            }
            const std::optional<num::Number> value = value_at(middle);
            if (!value) {
                return top_point(); // No value inside: no zero
            }
            if (value->Is_zero()) {
                if (std::optional<Marker_value> exact = exact_value(middle)) {
                    return exact;
                }
                low = middle;
                high = middle;
                end_size = 0.0;
                break;
            }
            end_size = std::abs(value->To_double());
            if (value->Sign() == low_value->Sign()) {
                low = middle;
                low_value = value;
            } else {
                high = middle;
            }
        }
        if (end_size > start_size) {
            return top_point(); // The values grew toward the place: a pole (of the derivative: a cusp, like Sqrt(Abs(x)))
        }
        if (const std::optional<num::Number> simple = Simple_fraction_between(low.To_double(), high.To_double())) {
            if (std::optional<Marker_value> exact = exact_value(*simple)) {
                return exact;
            }
        }
        return rounded_value(num::Divide(num::Add(low, high, EXACT_STEPS), two, EXACT_STEPS), SHOWN_DIGITS);
    }

    std::vector<Trace_point> Get_trace(const Plotter& plotter, const std::vector<dGraph::Function>& functions,
                                       const Sample_range& range, double x) {
        std::vector<Trace_point> points;
        const double step = Sample_x(range.level, 1);
        const double nearest = std::round(x / step);
        if (!(nearest >= static_cast<double>(range.first) && nearest <= static_cast<double>(range.last))) {
            return points;
        }
        const auto index = static_cast<std::int64_t>(nearest);
        for (std::size_t f = 0; f < functions.size(); f++) {
            const Sample* sample = functions[f].visible ? plotter.Find(f, range.level, index) : nullptr;
            if (sample == nullptr) {
                continue;
            }
            for (std::size_t item = 0; item < sample->size(); item++) {
                if (!std::isnan((*sample)[item])) {
                    points.push_back(Trace_point{f, item, (*sample)[item]});
                }
            }
        }
        return points;
    }
}
