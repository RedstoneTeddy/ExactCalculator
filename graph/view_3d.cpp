#include "view_3d.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

// "Library-private" functions
namespace {
    using graph::Box_3d;
    using graph::Vec3;

    constexpr double BOX_SCREEN_SIZE = 3.4;      // The scaled box is about this many units wide and high on the screen
    constexpr double TURN_PER_PIXEL = 0.008;     // Radians per pixel of dragging
    constexpr double MIN_SINE_FOR_MOVING = 0.25; // Seen almost from the side, moving along the depth is slowed down
    constexpr double QUANTILE = 0.05;

    // The coordinate "axis" (0, 1, 2) of a point
    double& Coordinate(Vec3& point, int axis) {
        return axis == 0 ? point.x : (axis == 1 ? point.y : point.z);
    }

    double Coordinate(const Vec3& point, int axis) {
        return axis == 0 ? point.x : (axis == 1 ? point.y : point.z);
    }

    Vec3 Between(const Vec3& a, const Vec3& b, double part) {
        return Vec3{a.x + (b.x - a.x) * part, a.y + (b.y - a.y) * part, a.z + (b.z - a.z) * part};
    }

    // One step of Sutherland-Hodgman: the part of the polygon where the coordinate is >= limit (or <= limit)
    std::vector<Vec3> Clip_at(const std::vector<Vec3>& polygon, int axis, double limit, bool keep_above) {
        std::vector<Vec3> result;
        const auto inside = [&](const Vec3& point) {
            return keep_above ? Coordinate(point, axis) >= limit : Coordinate(point, axis) <= limit;
        };
        for (std::size_t i = 0; i < polygon.size(); i++) {
            const Vec3& current = polygon[i];
            const Vec3& next = polygon[(i + 1) % polygon.size()];
            const bool current_inside = inside(current);
            const bool next_inside = inside(next);
            if (current_inside) {
                result.push_back(current);
            }
            if (current_inside != next_inside) {
                const double from = Coordinate(current, axis);
                const double to = Coordinate(next, axis);
                Vec3 crossing = Between(current, next, (limit - from) / (to - from));
                Coordinate(crossing, axis) = limit; // Exactly on the plane, no rounding error outside it
                result.push_back(crossing);
            }
        }
        return result;
    }
}

namespace graph {

    Box_3d Get_box(const dGraph::View_3d& view, double z_min, double z_max) {
        return Box_3d{view.center_x - view.range_x, view.center_x + view.range_x, view.center_y - view.range_y,
                      view.center_y + view.range_y, z_min, z_max};
    }

    Vec3 To_scaled(const Box_3d& box, const Vec3& point) {
        const auto scale = [](double value, double min, double max, double half) {
            return max > min ? ((value - min) / (max - min) * 2.0 - 1.0) * half : 0.0;
        };
        return Vec3{scale(point.x, box.x_min, box.x_max, 1.0), scale(point.y, box.y_min, box.y_max, 1.0),
                    scale(point.z, box.z_min, box.z_max, BOX_HALF_HEIGHT)};
    }

    double Pixels_per_unit(const dGraph::View_3d& view, const Screen_area& area) {
        return view.zoom * std::min(area.width, area.height) / BOX_SCREEN_SIZE;
    }

    Projected Project(const dGraph::View_3d& view, const Screen_area& area, const Vec3& scaled) {
        // Turned around z by yaw: "across" goes to the right on the screen, "back" away from the viewer
        const double across = scaled.x * std::cos(view.yaw) - scaled.y * std::sin(view.yaw);
        const double back = scaled.x * std::sin(view.yaw) + scaled.y * std::cos(view.yaw);
        // Seen from above by pitch: the back comes up on the screen, high points come nearer
        const double up = scaled.z * std::cos(view.pitch) + back * std::sin(view.pitch);
        const double depth = scaled.z * std::sin(view.pitch) - back * std::cos(view.pitch);
        const double scale = Pixels_per_unit(view, area);
        return Projected{area.left + area.width / 2.0 + across * scale, area.top + area.height / 2.0 - up * scale, depth};
    }

    Vec3 Viewer_direction(const dGraph::View_3d& view) {
        return Vec3{-std::sin(view.yaw) * std::cos(view.pitch), -std::cos(view.yaw) * std::cos(view.pitch), std::sin(view.pitch)};
    }

    dGraph::View_3d Turn_3d(const dGraph::View_3d& view, double dx, double dy) {
        dGraph::View_3d turned = view;
        turned.yaw = std::remainder(view.yaw - dx * TURN_PER_PIXEL, 2.0 * std::numbers::pi);
        turned.pitch = std::clamp(view.pitch + dy * TURN_PER_PIXEL, -dGraph::MAX_PITCH_3D, dGraph::MAX_PITCH_3D);
        return turned;
    }

    dGraph::View_3d Move_3d(const dGraph::View_3d& view, const Screen_area& area, double dx, double dy) {
        // The drag in units of the scaled box: "across" the screen, and "back" in the x-y plane
        const double scale = Pixels_per_unit(view, area);
        const double sine = std::sin(view.pitch);
        const double depth_sine = std::copysign(std::max(std::fabs(sine), MIN_SINE_FOR_MOVING), sine == 0.0 ? 1.0 : sine);
        const double across = dx / scale;
        const double back = -dy / scale / depth_sine;
        // Back to x and y (the inverse of the turn in Project), in plane units
        const double scaled_x = across * std::cos(view.yaw) + back * std::sin(view.yaw);
        const double scaled_y = -across * std::sin(view.yaw) + back * std::cos(view.yaw);
        dGraph::View_3d moved = view;
        moved.center_x -= scaled_x * view.range_x;
        moved.center_y -= scaled_y * view.range_y;
        return moved;
    }

    dGraph::View_3d With_x_range(const dGraph::View_3d& view, double from, double to) {
        dGraph::View_3d changed = view;
        changed.center_x = from / 2.0 + to / 2.0; // Halves first: no overflow near the biggest doubles
        changed.range_x = std::clamp(to / 2.0 - from / 2.0, dGraph::MIN_RANGE_3D, dGraph::MAX_RANGE_3D);
        return changed;
    }

    dGraph::View_3d With_y_range(const dGraph::View_3d& view, double from, double to) {
        dGraph::View_3d changed = view;
        changed.center_y = from / 2.0 + to / 2.0;
        changed.range_y = std::clamp(to / 2.0 - from / 2.0, dGraph::MIN_RANGE_3D, dGraph::MAX_RANGE_3D);
        return changed;
    }

    dGraph::View_3d Zoom_area_3d(const dGraph::View_3d& view, double factor) {
        dGraph::View_3d zoomed = view;
        zoomed.range_x = std::clamp(view.range_x * factor, dGraph::MIN_RANGE_3D, dGraph::MAX_RANGE_3D);
        zoomed.range_y = std::clamp(view.range_y * factor, dGraph::MIN_RANGE_3D, dGraph::MAX_RANGE_3D);
        return zoomed;
    }

    dGraph::View_3d Zoom_picture_3d(const dGraph::View_3d& view, double factor) {
        dGraph::View_3d zoomed = view;
        zoomed.zoom = std::clamp(view.zoom * factor, dGraph::MIN_ZOOM_3D, dGraph::MAX_ZOOM_3D);
        return zoomed;
    }

    dGraph::View_3d Apply_keys_3d(const dGraph::View_3d& view, const Key_motion& keys, double seconds) {
        const double time = std::clamp(seconds, 0.0, MAX_KEY_SECONDS);
        dGraph::View_3d moved = view;
        if (keys.turn != 0 || keys.tilt != 0) {
            moved.yaw = std::remainder(view.yaw - keys.turn * KEY_TURN_PER_SECOND * time, 2.0 * std::numbers::pi);
            moved.pitch = std::clamp(view.pitch + keys.tilt * KEY_TILT_PER_SECOND * time, -dGraph::MAX_PITCH_3D, dGraph::MAX_PITCH_3D);
        }
        // Along the axes, by half the area (2 * range wide) per second
        moved.center_x += keys.right * KEY_MOVE_PER_SECOND * time * 2.0 * view.range_x;
        moved.center_y += keys.forward * KEY_MOVE_PER_SECOND * time * 2.0 * view.range_y;
        if (keys.zoom != 0) {
            moved = Zoom_area_3d(moved, std::pow(KEY_ZOOM_PER_SECOND, keys.zoom * time));
        }
        if (keys.picture != 0) {
            moved = Zoom_picture_3d(moved, std::pow(1.0 / KEY_ZOOM_PER_SECOND, keys.picture * time));
        }
        return moved;
    }

    std::pair<double, double> Lift_z_range(double z_min, double z_max, int lift, double seconds) {
        const double shift = lift * KEY_MOVE_PER_SECOND * std::clamp(seconds, 0.0, MAX_KEY_SECONDS) * (z_max - z_min);
        return {z_min + shift, z_max + shift};
    }

    Grid_3d Get_grid_3d(const dGraph::View_3d& view) {
        for (const double range : {view.range_x, view.range_y}) {
            if (!(range > 0.0) || !std::isfinite(range)) {
                return Grid_3d{};
            }
        }
        const auto level = [](double range) {
            return static_cast<int>(std::floor(std::log2(2.0 * range / static_cast<double>(MIN_CELLS_3D))));
        };
        const Levels levels{level(view.range_x), level(view.range_y)};
        const double step_x = std::ldexp(1.0, levels.x);
        const double step_y = std::ldexp(1.0, levels.y);
        const double first_x = std::floor((view.center_x - view.range_x) / step_x);
        const double last_x = std::ceil((view.center_x + view.range_x) / step_x);
        const double first_y = std::floor((view.center_y - view.range_y) / step_y);
        const double last_y = std::ceil((view.center_y + view.range_y) / step_y);
        constexpr double MAX_INDEX = 1e15; // Far beyond, the indices would not fit (and doubles could not tell the points apart)
        for (const double value : {first_x, last_x, first_y, last_y}) {
            if (!(std::fabs(value) < MAX_INDEX)) {
                return Grid_3d{};
            }
        }
        return Grid_3d{levels, static_cast<std::int64_t>(first_x), static_cast<std::int64_t>(last_x), static_cast<std::int64_t>(first_y),
                       static_cast<std::int64_t>(last_y)};
    }

    int Coarseness(std::int64_t i, std::int64_t j) {
        int step = COARSEST_STEP_3D;
        while (step > 1 && (i % step != 0 || j % step != 0)) {
            step /= 2;
        }
        return step;
    }

    std::pair<double, double> Auto_z_range(std::vector<double> values) {
        std::erase_if(values, [](double value) { return !std::isfinite(value); });
        if (values.empty()) {
            return {-1.0, 1.0};
        }
        std::ranges::sort(values);
        const std::size_t last = values.size() - 1;
        const double low = values[static_cast<std::size_t>(std::floor(QUANTILE * static_cast<double>(last)))];
        const double high = values[static_cast<std::size_t>(std::ceil((1.0 - QUANTILE) * static_cast<double>(last)))];
        const double spread = high - low;
        const double from = std::max(values.front(), low - spread);
        const double to = std::min(values.back(), high + spread);
        if (!(to - from > 1e-12 * std::max({1.0, std::fabs(from), std::fabs(to)}))) {
            const double middle = (from + to) / 2.0;
            return {middle - 1.0, middle + 1.0};
        }
        return {from, to};
    }

    std::vector<Vec3> Clip_to_box(const std::vector<Vec3>& polygon, const Box_3d& box) {
        std::vector<Vec3> result = polygon;
        const std::array<std::pair<double, double>, 3> limits = {{{box.x_min, box.x_max}, {box.y_min, box.y_max}, {box.z_min, box.z_max}}};
        for (int axis = 0; axis < 3 && !result.empty(); axis++) {
            result = Clip_at(result, axis, limits[static_cast<std::size_t>(axis)].first, true);
            if (!result.empty()) {
                result = Clip_at(result, axis, limits[static_cast<std::size_t>(axis)].second, false);
            }
        }
        return result.size() >= 3 ? result : std::vector<Vec3>{};
    }

    std::optional<std::pair<Vec3, Vec3>> Clip_line_to_box(const Vec3& a, const Vec3& b, const Box_3d& box) {
        // Liang-Barsky: the part from "enter" to "leave" of a + (b - a) * part
        double enter = 0.0;
        double leave = 1.0;
        const std::array<std::pair<double, double>, 3> limits = {{{box.x_min, box.x_max}, {box.y_min, box.y_max}, {box.z_min, box.z_max}}};
        for (int axis = 0; axis < 3; axis++) {
            const double from = Coordinate(a, axis);
            const double change = Coordinate(b, axis) - from;
            const auto [min, max] = limits[static_cast<std::size_t>(axis)];
            if (change == 0.0) {
                if (from < min || from > max) {
                    return std::nullopt;
                }
                continue;
            }
            double at_min = (min - from) / change;
            double at_max = (max - from) / change;
            if (at_min > at_max) {
                std::swap(at_min, at_max);
            }
            enter = std::max(enter, at_min);
            leave = std::min(leave, at_max);
            if (enter > leave) {
                return std::nullopt;
            }
        }
        return std::pair(Between(a, b, enter), Between(a, b, leave));
    }
}
