#include "relations.hpp"

#include <algorithm>
#include <array>
#include <cmath>


// "Library-private" functions
namespace {
    using graph::Point;

    std::int64_t First_multiple(std::int64_t value, std::int64_t step) {
        const std::int64_t rest = ((value % step) + step) % step;
        return rest == 0 ? value : value + (step - rest);
    }

    // Where the line from a (value va) to b (value vb) reaches 0
    Point Zero_between(const Point& a, const Point& b, double va, double vb) {
        const double t = va == vb ? 0.5 : std::clamp(va / (va - vb), 0.0, 1.0);
        return Point{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
    }

    // Whether the sign change between a and b is a pole, not a zero, from the next points outside the edge ("before"
    // a, "after" b): across a pole the values jump the other way than on the edges next to it (1/x falls on both
    // sides and jumps up), and further than they change there. Through a zero the values keep their direction. A side
    // without a point there does not count against it.
    bool Is_pole(double a, double b, std::optional<double> before, std::optional<double> after) {
        if (!before && !after) {
            return false;
        }
        const double jump = b - a;
        const auto against = [&](double change) {
            return (change > 0.0) != (jump > 0.0) && std::fabs(jump) > std::fabs(change);
        };
        return (!before || against(a - *before)) && (!after || against(*after - b));
    }

    // Marching squares in one cell: corners in order around it, the lines where the value is 0. "pole": the edges
    // (from corner e to corner e + 1) where the sign changes at a pole, which gives no line.
    void Add_cell_lines(const std::array<Point, 4>& corner, const std::array<double, 4>& value, double center,
                        const std::array<bool, 4>& pole, std::vector<std::pair<Point, Point>>& lines) {
        std::array<bool, 4> positive{};
        for (std::size_t k = 0; k < 4; k++) {
            positive[k] = value[k] > 0.0;
        }
        // The crossing on edge e (from corner e to corner e + 1), if the sign changes there
        std::array<std::optional<Point>, 4> crossing;
        int count = 0;
        for (std::size_t e = 0; e < 4; e++) {
            const std::size_t next = (e + 1) % 4;
            if (positive[e] != positive[next]) {
                crossing[e] = Zero_between(corner[e], corner[next], value[e], value[next]);
                count++;
            }
        }
        std::vector<Point> ends; // Of the crossings that are zeros
        for (std::size_t e = 0; e < 4; e++) {
            if (crossing[e] && !pole[e]) {
                ends.push_back(*crossing[e]);
            }
        }
        if (count == 4 && ends.size() == 4) {
            // A saddle: the middle of the cell decides which corners belong together
            if ((center > 0.0) == positive[0]) {
                lines.emplace_back(*crossing[0], *crossing[1]); // Around corner 1
                lines.emplace_back(*crossing[2], *crossing[3]); // Around corner 3
            } else {
                lines.emplace_back(*crossing[3], *crossing[0]); // Around corner 0
                lines.emplace_back(*crossing[1], *crossing[2]); // Around corner 2
            }
        } else if (ends.size() == 2) {
            lines.emplace_back(ends[0], ends[1]); // Also when a pole goes through the cell too
        }
    }

    // The part of one cell where the relation holds: the corners inside and the crossings, in order around the
    // cell. Its corners are all on the edge of the square, so it is convex.
    void Add_cell_region(const std::array<Point, 4>& corner, const std::array<double, 4>& value, lang::Relation_kind kind,
                         std::vector<graph::Polyline>& region) {
        const auto inside = [&](double v) {
            switch (kind) {
                case lang::Relation_kind::LESS: return v < 0.0;
                case lang::Relation_kind::LESS_EQUAL: return v <= 0.0;
                case lang::Relation_kind::GREATER: return v > 0.0;
                case lang::Relation_kind::GREATER_EQUAL: return v >= 0.0;
                case lang::Relation_kind::EQUAL: return false;
            }
            return false;
        };
        graph::Polyline piece;
        for (std::size_t e = 0; e < 4; e++) {
            const std::size_t next = (e + 1) % 4;
            const bool in = inside(value[e]);
            if (in) {
                piece.push_back(corner[e]);
            }
            if (in != inside(value[next])) {
                piece.push_back(Zero_between(corner[e], corner[next], value[e], value[next]));
            }
        }
        if (piece.size() >= 3) {
            region.push_back(std::move(piece));
        }
    }
}

namespace graph {

    Grid_3d Get_relation_grid(const dGraph::View& view, const Screen_area& area) {
        if (!(area.width > 0.0) || !(area.height > 0.0) || !(view.scale_x > 0.0) || !(view.scale_y > 0.0)) {
            return Grid_3d{};
        }
        const auto level = [](double scale) { return static_cast<int>(std::ceil(std::log2(scale * RELATION_CELL_PIXELS))); };
        const Levels levels{level(view.scale_x), level(view.scale_y)};
        const double step_x = std::ldexp(1.0, levels.x);
        const double step_y = std::ldexp(1.0, levels.y);
        const double first_x = std::floor(To_plane_x(view, area, area.left) / step_x);
        const double last_x = std::ceil(To_plane_x(view, area, area.left + area.width) / step_x);
        const double first_y = std::floor(To_plane_y(view, area, area.top + area.height) / step_y);
        const double last_y = std::ceil(To_plane_y(view, area, area.top) / step_y);
        constexpr double MAX_INDEX = 1e15; // Far beyond, the indices would not fit
        for (const double value : {first_x, last_x, first_y, last_y}) {
            if (!(std::fabs(value) < MAX_INDEX)) {
                return Grid_3d{};
            }
        }
        return Grid_3d{levels, static_cast<std::int64_t>(first_x), static_cast<std::int64_t>(last_x), static_cast<std::int64_t>(first_y),
                       static_cast<std::int64_t>(last_y)};
    }

    Relation_picture Get_relation_picture(const Plotter_3d& plotter, std::size_t function, lang::Relation_kind kind, const Grid_3d& grid,
                                          const dGraph::View& view, const Screen_area& area) {
        Relation_picture picture;
        const std::optional<int> done_step = plotter.Get_done_step(function, grid);
        if (!done_step) {
            return picture;
        }
        const std::int64_t step = *done_step;
        const std::int64_t first_i = First_multiple(grid.first_x, step);
        const std::int64_t first_j = First_multiple(grid.first_y, step);
        if (first_i > grid.last_x || first_j > grid.last_y) {
            return picture;
        }
        const std::size_t columns = static_cast<std::size_t>((grid.last_x - first_i) / step + 1);
        const std::size_t rows = static_cast<std::size_t>((grid.last_y - first_j) / step + 1);
        std::vector<const Sample*> lattice(columns * rows);
        std::vector<double> screen_x(columns);
        std::vector<double> screen_y(rows);
        for (std::size_t a = 0; a < columns; a++) {
            const std::int64_t i = first_i + static_cast<std::int64_t>(a) * step;
            screen_x[a] = To_screen_x(view, area, Sample_x(grid.level.x, i));
            for (std::size_t b = 0; b < rows; b++) {
                lattice[a * rows + b] = plotter.Find(function, grid.level, i, first_j + static_cast<std::int64_t>(b) * step);
            }
        }
        for (std::size_t b = 0; b < rows; b++) {
            screen_y[b] = To_screen_y(view, area, Sample_x(grid.level.y, first_j + static_cast<std::int64_t>(b) * step));
        }
        // Item k of the point in column a, row b (also outside the lattice: nothing)
        const auto value_at = [&](std::int64_t a, std::int64_t b, std::size_t k) -> std::optional<double> {
            if (a < 0 || b < 0 || a >= static_cast<std::int64_t>(columns) || b >= static_cast<std::int64_t>(rows)) {
                return std::nullopt;
            }
            const Sample* sample = lattice[static_cast<std::size_t>(a) * rows + static_cast<std::size_t>(b)];
            if (sample == nullptr || k >= sample->size() || !std::isfinite((*sample)[k])) {
                return std::nullopt;
            }
            return (*sample)[k];
        };
        for (std::size_t a = 0; a + 1 < columns; a++) {
            for (std::size_t b = 0; b + 1 < rows; b++) {
                // Corners around the cell: (i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)
                const std::array<const Sample*, 4> samples{lattice[a * rows + b], lattice[(a + 1) * rows + b],
                                                           lattice[(a + 1) * rows + b + 1], lattice[a * rows + b + 1]};
                if (std::ranges::any_of(samples, [](const Sample* sample) { return sample == nullptr; })) {
                    continue;
                }
                const std::array<Point, 4> corner{Point{screen_x[a], screen_y[b]}, Point{screen_x[a + 1], screen_y[b]},
                                                  Point{screen_x[a + 1], screen_y[b + 1]}, Point{screen_x[a], screen_y[b + 1]}};
                std::size_t items = 0;
                for (const Sample* sample : samples) {
                    items = std::max(items, sample->size());
                }
                for (std::size_t k = 0; k < items; k++) {
                    std::array<double, 4> value{};
                    bool complete = true;
                    for (std::size_t c = 0; c < 4; c++) {
                        complete = complete && k < samples[c]->size() && std::isfinite((*samples[c])[k]);
                        value[c] = complete ? (*samples[c])[k] : 0.0;
                    }
                    if (!complete) {
                        continue; // No value at a corner: left out
                    }
                    const double center = (value[0] + value[1] + value[2] + value[3]) / 4.0;
                    // The points beyond each edge, in the direction of the edge: before its start, after its end
                    const std::int64_t x = static_cast<std::int64_t>(a);
                    const std::int64_t y = static_cast<std::int64_t>(b);
                    const std::array<bool, 4> pole{
                        Is_pole(value[0], value[1], value_at(x - 1, y, k), value_at(x + 2, y, k)),
                        Is_pole(value[1], value[2], value_at(x + 1, y - 1, k), value_at(x + 1, y + 2, k)),
                        Is_pole(value[2], value[3], value_at(x + 2, y + 1, k), value_at(x - 1, y + 1, k)),
                        Is_pole(value[3], value[0], value_at(x, y + 2, k), value_at(x, y - 1, k))};
                    Add_cell_lines(corner, value, center, pole, picture.lines);
                    if (kind != lang::Relation_kind::EQUAL) {
                        Add_cell_region(corner, value, kind, picture.region);
                    }
                }
            }
        }
        return picture;
    }
}
