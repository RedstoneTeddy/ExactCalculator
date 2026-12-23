#include "graph_view.hpp"

#include <algorithm>
#include <cmath>
#include <format>

// "Library-private" functions
namespace {
    constexpr std::size_t MAX_GRID_LINES = 1000;
    // Enough digits for 2^±400 and an index of 19 digits, so a sample point is never rounded
    const dNumber::Precision EXACT_SAMPLE{200, 0};

    double Clamp_scale(double scale) {
        return std::clamp(scale, graph::MIN_SCALE, graph::MAX_SCALE);
    }
}

namespace graph {

    double To_screen_x(const dGraph::View& view, const Screen_area& area, double x) {
        return area.left + area.width / 2.0 + (x - view.center_x) / view.scale_x;
    }

    double To_screen_y(const dGraph::View& view, const Screen_area& area, double y) {
        return area.top + area.height / 2.0 - (y - view.center_y) / view.scale_y;
    }

    double To_plane_x(const dGraph::View& view, const Screen_area& area, double screen_x) {
        return view.center_x + (screen_x - area.left - area.width / 2.0) * view.scale_x;
    }

    double To_plane_y(const dGraph::View& view, const Screen_area& area, double screen_y) {
        return view.center_y - (screen_y - area.top - area.height / 2.0) * view.scale_y;
    }

    dGraph::View Move_by_pixels(const dGraph::View& view, double dx, double dy) {
        dGraph::View moved = view;
        moved.center_x -= dx * view.scale_x;
        moved.center_y += dy * view.scale_y;
        return moved;
    }

    dGraph::View Apply_keys(const dGraph::View& view, const Screen_area& area, const Key_motion& keys, double seconds) {
        const double time = std::clamp(seconds, 0.0, MAX_KEY_SECONDS);
        dGraph::View moved = view;
        if (keys.right != 0 || keys.forward != 0) {
            const double part = KEY_MOVE_PER_SECOND * time;
            moved.center_x += keys.right * part * area.width * view.scale_x;
            moved.center_y += keys.forward * part * area.height * view.scale_y;
        }
        if (keys.zoom != 0) { // Around the middle
            const double factor = std::pow(KEY_ZOOM_PER_SECOND, keys.zoom * time);
            moved = Zoom_at(moved, area, area.left + area.width / 2.0, area.top + area.height / 2.0, factor, factor);
        }
        return moved;
    }

    dGraph::View Zoom_at(const dGraph::View& view, const Screen_area& area, double screen_x, double screen_y,
                         double factor_x, double factor_y) {
        // The point under the mouse before and after must be the same
        const double x = To_plane_x(view, area, screen_x);
        const double y = To_plane_y(view, area, screen_y);
        dGraph::View zoomed = view;
        zoomed.scale_x = Clamp_scale(view.scale_x * factor_x);
        zoomed.scale_y = Clamp_scale(view.scale_y * factor_y);
        zoomed.center_x = x - (screen_x - area.left - area.width / 2.0) * zoomed.scale_x;
        zoomed.center_y = y + (screen_y - area.top - area.height / 2.0) * zoomed.scale_y;
        return zoomed;
    }

    dGraph::View With_x_range(const dGraph::View& view, const Screen_area& area, double from, double to) {
        dGraph::View changed = view;
        changed.center_x = from / 2.0 + to / 2.0; // Halves first: no overflow near the biggest doubles
        changed.scale_x = Clamp_scale((to / 2.0 - from / 2.0) * 2.0 / std::max(area.width, 1.0));
        return changed;
    }

    dGraph::View With_y_range(const dGraph::View& view, const Screen_area& area, double from, double to) {
        dGraph::View changed = view;
        changed.center_y = from / 2.0 + to / 2.0;
        changed.scale_y = Clamp_scale((to / 2.0 - from / 2.0) * 2.0 / std::max(area.height, 1.0));
        return changed;
    }

    dGraph::View Equal_scale(const dGraph::View& view) {
        dGraph::View equal = view;
        equal.scale_x = std::max(view.scale_x, view.scale_y);
        equal.scale_y = equal.scale_x;
        return equal;
    }

    std::string Range_end_text(double value, double size) {
        const double step = Nice_step(size, 10000.0);
        if (!std::isfinite(value) || !(step > 0.0) || !std::isfinite(step)) {
            return std::format("{}", value);
        }
        const double rounded = std::round(value / step) * step;
        if (std::fabs(rounded) < step / 2.0) {
            return "0";
        }
        const auto without_zeros = [](std::string text) { // "3.1400" -> "3.14", "2.000" -> "2"
            if (text.contains('.')) {
                text.erase(text.find_last_not_of('0') + 1);
                if (text.ends_with('.')) {
                    text.pop_back();
                }
            }
            return text;
        };
        const int value_digit = static_cast<int>(std::floor(std::log10(std::fabs(rounded))));
        const int step_digit = static_cast<int>(std::floor(std::log10(step) + 1e-9));
        if (value_digit >= -4 && value_digit < 7) {
            return without_zeros(std::format("{:.{}f}", rounded, std::max(0, -step_digit)));
        }
        // 1.235e8: as many digits as the step needs
        const int digits = std::max(0, value_digit - step_digit);
        int exponent = value_digit;
        std::string mantissa = std::format("{:.{}f}", rounded / std::pow(10.0, exponent), digits);
        if (mantissa.starts_with("10") || mantissa.starts_with("-10")) { // 9.99 rounded up
            exponent++;
            mantissa = std::format("{:.{}f}", rounded / std::pow(10.0, exponent), digits);
        }
        return without_zeros(mantissa) + "e" + std::to_string(exponent);
    }

    double Nice_step(double span, double count) {
        if (!(span > 0.0) || !(count > 0.0) || !std::isfinite(span)) {
            return 1.0;
        }
        const double raw = span / count;
        const double power = std::pow(10.0, std::floor(std::log10(raw)));
        const double normalized = raw / power;
        const double nice = normalized <= 1.0 ? 1.0 : normalized <= 2.0 ? 2.0 : normalized <= 5.0 ? 5.0 : 10.0;
        return nice * power;
    }

    std::vector<double> Grid_lines(double min, double max, double step) {
        std::vector<double> lines;
        if (!(step > 0.0) || !std::isfinite(min) || !std::isfinite(max) || (max - min) / step > MAX_GRID_LINES) {
            return lines;
        }
        // k * step instead of adding up, so 0.1 * 3 does not drift away from the grid
        for (double k = std::ceil(min / step); k * step <= max; k += 1.0) {
            lines.push_back(k * step);
        }
        return lines;
    }

    std::string Axis_label(double value, double step) {
        if (!(step > 0.0)) {
            step = 1.0;
        }
        // Digits that change from one line to the next: the position of the step
        const int step_digit = static_cast<int>(std::floor(std::log10(step) + 1e-9));
        if (std::fabs(value) < step * 1e-6) {
            return "0"; // Also -0 and 1e-17 from k * step
        }
        const int value_digit = static_cast<int>(std::floor(std::log10(std::fabs(value))));
        const bool scientific = value_digit >= 7 || step_digit <= -5;
        if (!scientific) {
            const int decimals = std::max(0, -step_digit);
            return std::format("{:.{}f}", value, decimals);
        }
        // 1.5e6: as many digits as needed to tell the lines apart
        const int digits = std::max(0, value_digit - step_digit);
        std::string mantissa = std::format("{:.{}f}", value / std::pow(10.0, value_digit), digits);
        int exponent = value_digit;
        if (mantissa.starts_with("10") || mantissa.starts_with("-10")) { // 9.99 rounded up
            mantissa = std::format("{:.{}f}", value / std::pow(10.0, value_digit + 1), digits);
            exponent++;
        }
        return mantissa + "e" + std::to_string(exponent);
    }

    Sample_range Get_sample_range(const dGraph::View& view, const Screen_area& area) {
        Sample_range range;
        if (!(area.width > 0.0) || !(view.scale_x > 0.0)) {
            return range;
        }
        range.level = static_cast<int>(std::floor(std::log2(view.scale_x)));
        const double step = std::ldexp(1.0, range.level);
        const double left = To_plane_x(view, area, area.left);
        const double right = To_plane_x(view, area, area.left + area.width);
        // One more on each side, so the curve reaches the border
        range.first = static_cast<std::int64_t>(std::floor(left / step)) - 1;
        range.last = static_cast<std::int64_t>(std::ceil(right / step)) + 1;
        return range;
    }

    double Sample_x(int level, std::int64_t index) {
        return std::ldexp(static_cast<double>(index), level);
    }

    num::Number Sample_x_number(int level, std::int64_t index) {
        const num::Number power = num::Power(num::Number::From_int(2), num::Number::From_int(level), EXACT_SAMPLE);
        return num::Multiply(num::Number::From_int(index), power, EXACT_SAMPLE);
    }
}
