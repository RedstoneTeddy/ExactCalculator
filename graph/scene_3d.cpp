#include "scene_3d.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

// "Library-private" functions
namespace {
    using graph::Box_3d;
    using graph::Point;
    using graph::Scene_item;
    using graph::Vec3;

    constexpr double MIN_SHADE = 0.35;
    // Numbers along an edge closer than this on the screen (in pixels) would cover each other: an axis that points
    // almost at the viewer gets no numbers, and none of its name when the whole edge is shorter
    constexpr double MIN_LABEL_SPACING = 16.0;

    Vec3 Minus(const Vec3& a, const Vec3& b) {
        return Vec3{a.x - b.x, a.y - b.y, a.z - b.z};
    }

    Vec3 Cross(const Vec3& a, const Vec3& b) {
        return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }

    double Dot(const Vec3& a, const Vec3& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    Vec3 Normalized(const Vec3& a) {
        const double length = std::sqrt(Dot(a, a));
        return length > 0.0 ? Vec3{a.x / length, a.y / length, a.z / length} : Vec3{0.0, 0.0, 1.0};
    }

    // The first multiple of "step" from "value" on
    std::int64_t First_multiple(std::int64_t value, std::int64_t step) {
        const std::int64_t rest = ((value % step) + step) % step;
        return rest == 0 ? value : value + (step - rest);
    }

    bool Is_multiple(std::int64_t value, std::int64_t step) {
        return value % step == 0;
    }

    // graph::To_scaled and graph::Project with the sines, cosines and sizes worked out once: they run for every
    // corner of every triangle. The same steps in the same order, so the results are the same to the last bit.
    class Projector {
    public:
        Projector(const dGraph::View_3d& view, const graph::Screen_area& area, const Box_3d& box)
            : box(box), x_size(box.x_max - box.x_min), y_size(box.y_max - box.y_min), z_size(box.z_max - box.z_min),
              cos_yaw(std::cos(view.yaw)), sin_yaw(std::sin(view.yaw)), cos_pitch(std::cos(view.pitch)),
              sin_pitch(std::sin(view.pitch)), scale(graph::Pixels_per_unit(view, area)), middle_x(area.left + area.width / 2.0),
              middle_y(area.top + area.height / 2.0) {}

        Vec3 Scaled(const Vec3& point) const {
            return Vec3{Scale(point.x, this->box.x_min, this->box.x_max, this->x_size, 1.0),
                        Scale(point.y, this->box.y_min, this->box.y_max, this->y_size, 1.0),
                        Scale(point.z, this->box.z_min, this->box.z_max, this->z_size, graph::BOX_HALF_HEIGHT)};
        }

        graph::Projected Project(const Vec3& world) const {
            const Vec3 scaled = this->Scaled(world);
            const double across = scaled.x * this->cos_yaw - scaled.y * this->sin_yaw;
            const double back = scaled.x * this->sin_yaw + scaled.y * this->cos_yaw;
            const double up = scaled.z * this->cos_pitch + back * this->sin_pitch;
            const double depth = scaled.z * this->sin_pitch - back * this->cos_pitch;
            return graph::Projected{this->middle_x + across * this->scale, this->middle_y - up * this->scale, depth};
        }

    private:
        const Box_3d& box;
        double x_size;
        double y_size;
        double z_size;
        double cos_yaw;
        double sin_yaw;
        double cos_pitch;
        double sin_pitch;
        double scale;
        double middle_x;
        double middle_y;

        static double Scale(double value, double min, double max, double size, double half) {
            return max > min ? ((value - min) / size * 2.0 - 1.0) * half : 0.0;
        }
    };

    // Everything that is the same for all pieces of one picture
    struct Context {
        const Box_3d& box;
        Projector projector;
        Vec3 light; // In the scaled box, length 1
    };

    graph::Projected Project_world(const Context& context, const Vec3& world) {
        return context.projector.Project(world);
    }

    bool Inside_box(const Box_3d& box, const Vec3& point) {
        return point.x >= box.x_min && point.x <= box.x_max && point.y >= box.y_min && point.y <= box.y_max && point.z >= box.z_min
            && point.z <= box.z_max;
    }

    // A grid line along an edge of a triangle, cut at the box
    void Add_grid_line(const Context& context, Scene_item& item, const Vec3& a, const Vec3& b) {
        const auto clipped = graph::Clip_line_to_box(a, b, context.box);
        if (!clipped) {
            return;
        }
        const graph::Projected from = Project_world(context, clipped->first);
        const graph::Projected to = Project_world(context, clipped->second);
        item.grid_lines.emplace_back(from, to);
    }

    // One triangle of a surface. "grid": whether each edge (corner k to corner k + 1) is a line of the grid.
    void Add_triangle(const Context& context, std::size_t function, std::size_t item_index, const std::array<Vec3, 3>& corners,
                      const std::array<bool, 3>& grid, std::vector<Scene_item>& scene) {
        // Most triangles are inside the box: then cutting changes nothing
        const bool inside = Inside_box(context.box, corners[0]) && Inside_box(context.box, corners[1]) && Inside_box(context.box, corners[2]);
        std::vector<Vec3> clipped = inside ? std::vector<Vec3>{corners[0], corners[1], corners[2]}
                                           : graph::Clip_to_box({corners[0], corners[1], corners[2]}, context.box);
        if (clipped.empty()) {
            return;
        }
        Scene_item item;
        item.kind = graph::Scene_kind::TRIANGLE;
        item.function = function;
        item.item = item_index;
        // The light comes from the viewer and from above; both sides of a surface are lit the same
        const Vec3 a = context.projector.Scaled(corners[0]);
        const Vec3 b = context.projector.Scaled(corners[1]);
        const Vec3 c = context.projector.Scaled(corners[2]);
        const Vec3 normal = Normalized(Cross(Minus(b, a), Minus(c, a)));
        item.shade = MIN_SHADE + (1.0 - MIN_SHADE) * std::fabs(Dot(normal, context.light));
        double depth = 0.0;
        item.points.reserve(clipped.size());
        for (const Vec3& corner : clipped) {
            const graph::Projected projected = Project_world(context, corner);
            item.points.push_back(projected);
            depth += projected.depth;
        }
        item.depth = depth / static_cast<double>(clipped.size());
        item.world = std::move(clipped);
        for (std::size_t k = 0; k < 3; k++) {
            if (grid[k]) {
                if (inside) { // The line is inside too
                    const graph::Projected from = Project_world(context, corners[k]);
                    const graph::Projected to = Project_world(context, corners[(k + 1) % 3]);
                    item.grid_lines.emplace_back(from, to);
                } else {
                    Add_grid_line(context, item, corners[k], corners[(k + 1) % 3]);
                }
            }
        }
        scene.push_back(std::move(item));
    }

    void Add_surface(const graph::Plotter_3d& plotter, std::size_t function, const graph::Grid_3d& grid, const Context& context,
                     int min_step, std::vector<Scene_item>& scene) {
        const std::optional<int> done_step = plotter.Get_done_step(function, grid);
        if (!done_step) {
            return;
        }
        const std::int64_t step = std::max(*done_step, min_step); // Both powers of 2: the points of the bigger step are done
        const std::int64_t grid_step = std::max<std::int64_t>(step, graph::GRID_LINE_CELLS);
        const auto world = [&](std::int64_t i, std::int64_t j, double z) {
            return Vec3{graph::Sample_x(grid.level.x, i), graph::Sample_x(grid.level.y, j), z};
        };
        // The points of the lattice with this step, each looked up once: column a, row b is (first_i + a * step, ...)
        const std::int64_t first_i = First_multiple(grid.first_x, step);
        const std::int64_t first_j = First_multiple(grid.first_y, step);
        if (first_i > grid.last_x || first_j > grid.last_y) {
            return;
        }
        const std::size_t columns = static_cast<std::size_t>((grid.last_x - first_i) / step + 1);
        const std::size_t rows = static_cast<std::size_t>((grid.last_y - first_j) / step + 1);
        std::vector<const graph::Sample*> lattice(columns * rows);
        for (std::size_t a = 0; a < columns; a++) {
            for (std::size_t b = 0; b < rows; b++) {
                lattice[a * rows + b] = plotter.Find(function, grid.level, first_i + static_cast<std::int64_t>(a) * step,
                                                     first_j + static_cast<std::int64_t>(b) * step);
            }
        }
        scene.reserve(scene.size() + 2 * columns * rows);
        for (std::size_t a = 0; a + 1 < columns; a++) {
            const std::int64_t i = first_i + static_cast<std::int64_t>(a) * step;
            for (std::size_t b = 0; b + 1 < rows; b++) {
                const std::int64_t j = first_j + static_cast<std::int64_t>(b) * step;
                const graph::Sample* s00 = lattice[a * rows + b];
                const graph::Sample* s10 = lattice[(a + 1) * rows + b];
                const graph::Sample* s11 = lattice[(a + 1) * rows + b + 1];
                const graph::Sample* s01 = lattice[a * rows + b + 1];
                if (s00 == nullptr || s10 == nullptr || s11 == nullptr || s01 == nullptr) {
                    continue;
                }
                const std::size_t items = std::max({s00->size(), s10->size(), s11->size(), s01->size()});
                for (std::size_t k = 0; k < items; k++) {
                    // A corner without a value (1/0, Sqrt(-1), ...) leaves a hole: the triangles without it are kept
                    const auto value = [&](const graph::Sample* sample) {
                        return k < sample->size() && std::isfinite((*sample)[k]) ? std::optional<double>((*sample)[k]) : std::nullopt;
                    };
                    const std::optional<double> z00 = value(s00);
                    const std::optional<double> z10 = value(s10);
                    const std::optional<double> z11 = value(s11);
                    const std::optional<double> z01 = value(s01);
                    if (z00 && z10 && z11) {
                        Add_triangle(context, function, k, {world(i, j, *z00), world(i + step, j, *z10), world(i + step, j + step, *z11)},
                                     {Is_multiple(j, grid_step), Is_multiple(i + step, grid_step), false}, scene);
                    }
                    if (z00 && z11 && z01) {
                        Add_triangle(context, function, k, {world(i + step, j + step, *z11), world(i, j + step, *z01), world(i, j, *z00)},
                                     {Is_multiple(j + step, grid_step), Is_multiple(i, grid_step), false}, scene);
                    }
                }
            }
        }
    }

    // A parametric surface: the lattice of u and v with the step that is done. Lines of the grid every
    // PARAM_GRID_CELLS-th u and v.
    constexpr std::int64_t PARAM_GRID_CELLS = 8;

    void Add_param_surface(const graph::Plotter_3d& plotter, std::size_t function, const Context& context, int min_step,
                           std::vector<Scene_item>& scene) {
        const std::optional<int> done_step = plotter.Get_param_done_step(function);
        if (!done_step) {
            return;
        }
        const std::int64_t step = std::max(*done_step, min_step);
        const std::int64_t grid_step = std::max(step, PARAM_GRID_CELLS);
        const auto point = [&](std::int64_t i, std::int64_t j) -> std::optional<Vec3> {
            const graph::Sample* sample = plotter.Find_param(function, i, j);
            if (sample == nullptr || sample->size() != 3) {
                return std::nullopt; // No value here: a hole
            }
            return Vec3{(*sample)[0], (*sample)[1], (*sample)[2]};
        };
        for (std::int64_t i = 0; i + step <= graph::PARAM_CELLS; i += step) {
            for (std::int64_t j = 0; j + step <= graph::PARAM_CELLS; j += step) {
                const std::optional<Vec3> p00 = point(i, j);
                const std::optional<Vec3> p10 = point(i + step, j);
                const std::optional<Vec3> p11 = point(i + step, j + step);
                const std::optional<Vec3> p01 = point(i, j + step);
                if (p00 && p10 && p11) {
                    Add_triangle(context, function, 0, {*p00, *p10, *p11}, {Is_multiple(j, grid_step), Is_multiple(i + step, grid_step), false},
                                 scene);
                }
                if (p00 && p11 && p01) {
                    Add_triangle(context, function, 0, {*p11, *p01, *p00}, {Is_multiple(j + step, grid_step), Is_multiple(i, grid_step), false},
                                 scene);
                }
            }
        }
    }

    void Add_curve(const graph::Plotter_3d& plotter, std::size_t function, const Context& context, std::vector<Scene_item>& scene) {
        const std::map<std::int64_t, graph::Sample>* points = plotter.Find_curve(function);
        if (points == nullptr || points->empty()) {
            return;
        }
        std::size_t items = 0;
        for (const auto& [index, sample] : *points) {
            items = std::max(items, graph::Curve_item_count(sample, 3));
        }
        // Each item of a list is a curve of its own
        for (std::size_t item = 0; item < items; item++) {
            const auto point_of = [&](const graph::Sample& sample) {
                return Vec3{sample[3 * item], sample[3 * item + 1], sample[3 * item + 2]};
            };
            // A curve that stays at one place (every value the same, or a curve that does not read t) has no length:
            // one dot
            std::optional<Vec3> only;
            bool one_place = true;
            for (const auto& [index, sample] : *points) {
                if (!graph::Has_curve_item(sample, 3, item)) {
                    continue;
                }
                const Vec3 point = point_of(sample);
                if (!only) {
                    only = point;
                } else if (point.x != only->x || point.y != only->y || point.z != only->z) {
                    one_place = false;
                    break;
                }
            }
            if (!only) {
                continue;
            }
            if (one_place) {
                if (Inside_box(context.box, *only)) {
                    const graph::Projected place = Project_world(context, *only);
                    Scene_item dot;
                    dot.kind = graph::Scene_kind::DOT;
                    dot.function = function;
                    dot.points = {place};
                    dot.world = {*only};
                    dot.depth = place.depth;
                    scene.push_back(std::move(dot));
                }
                continue;
            }
            for (auto before = points->begin(), after = std::next(before); after != points->end(); before = after, ++after) {
                if (!graph::Has_curve_item(before->second, 3, item) || !graph::Has_curve_item(after->second, 3, item)) {
                    continue; // The curve has no value here
                }
                const auto clipped = graph::Clip_line_to_box(point_of(before->second), point_of(after->second), context.box);
                if (!clipped) {
                    continue;
                }
                const graph::Projected from = Project_world(context, clipped->first);
                const graph::Projected to = Project_world(context, clipped->second);
                Scene_item line;
                line.kind = graph::Scene_kind::LINE;
                line.function = function;
                line.points = {from, to};
                line.world = {clipped->first, clipped->second};
                line.depth = (from.depth + to.depth) / 2.0;
                scene.push_back(std::move(line));
            }
        }
    }

    template <typename A, typename B, typename C>
    double Cross_2d(const A& a, const B& b, const C& c) {
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    }

    // The point at (x, y) in triangle a, b, c: weights of the corners, or nothing when it is outside
    std::optional<std::array<double, 3>> Weights(const graph::Projected& a, const graph::Projected& b, const graph::Projected& c, double x,
                                                 double y) {
        const double area = Cross_2d(a, b, c);
        if (area == 0.0) {
            return std::nullopt;
        }
        const Point p{x, y};
        const double wa = Cross_2d(p, b, c) / area;
        const double wb = Cross_2d(a, p, c) / area;
        const double wc = 1.0 - wa - wb;
        constexpr double EDGE = -1e-9; // A point on an edge counts
        if (wa < EDGE || wb < EDGE || wc < EDGE) {
            return std::nullopt;
        }
        return std::array{wa, wb, wc};
    }

    Vec3 Weighted(const Vec3& a, const Vec3& b, const Vec3& c, const std::array<double, 3>& weights) {
        return Vec3{a.x * weights[0] + b.x * weights[1] + c.x * weights[2], a.y * weights[0] + b.y * weights[1] + c.y * weights[2],
                    a.z * weights[0] + b.z * weights[1] + c.z * weights[2]};
    }

    // The corners of the box, in the scaled box: bit 0 is x, bit 1 is y, bit 2 is z (0 for min, 1 for max)
    Vec3 Corner(int bits) {
        return Vec3{(bits & 1) ? 1.0 : -1.0, (bits & 2) ? 1.0 : -1.0, (bits & 4) ? graph::BOX_HALF_HEIGHT : -graph::BOX_HALF_HEIGHT};
    }

    double Coordinate(const Vec3& point, int axis) {
        return axis == 0 ? point.x : (axis == 1 ? point.y : point.z);
    }

    // A face of the box: the axis it is across, and its side (0 for min, 1 for max)
    bool Is_back_face(const Vec3& viewer, int axis, int side) {
        const double toward_viewer = Coordinate(viewer, axis) * (side == 1 ? 1.0 : -1.0);
        return toward_viewer < 0.0;
    }
}

namespace graph {

    Box_3d Get_scene_box(const Plotter_3d& plotter, std::size_t function_count, const Grid_3d& grid, const dGraph::View_3d& view,
                         bool z_like_x) {
        const std::optional<double> field_from = plotter.Get_z_from();
        const std::optional<double> field_to = plotter.Get_z_to();
        if (field_from && field_to) {
            return Get_box(view, *field_from, *field_to); // No need to look at the values
        }
        const Box_3d area = Get_box(view, 0.0, 0.0);
        const auto in_area = [&](double x, double y) {
            return x >= area.x_min && x <= area.x_max && y >= area.y_min && y <= area.y_max;
        };
        std::vector<double> values;
        for (std::size_t function = 0; function < function_count; function++) {
            if (plotter.Is_surface(function)) {
                const std::optional<int> step = plotter.Get_done_step(function, grid);
                if (!step) {
                    continue;
                }
                for (std::int64_t i = First_multiple(grid.first_x, *step); i <= grid.last_x; i += *step) {
                    for (std::int64_t j = First_multiple(grid.first_y, *step); j <= grid.last_y; j += *step) {
                        const Sample* sample = plotter.Find(function, grid.level, i, j);
                        if (sample != nullptr && in_area(Sample_x(grid.level.x, i), Sample_x(grid.level.y, j))) {
                            values.insert(values.end(), sample->begin(), sample->end());
                        }
                    }
                }
            } else if (plotter.Is_parametric(function)) {
                for (std::int64_t i = 0; i <= PARAM_CELLS; i++) {
                    for (std::int64_t j = 0; j <= PARAM_CELLS; j++) {
                        const Sample* sample = plotter.Find_param(function, i, j);
                        if (sample != nullptr && sample->size() == 3 && in_area((*sample)[0], (*sample)[1])) {
                            values.push_back((*sample)[2]);
                        }
                    }
                }
            } else if (const std::map<std::int64_t, Sample>* points = plotter.Find_curve(function)) {
                for (const auto& [index, sample] : *points) {
                    for (std::size_t item = 0; item < graph::Curve_item_count(sample, 3); item++) {
                        if (graph::Has_curve_item(sample, 3, item) && in_area(sample[3 * item], sample[3 * item + 1])) {
                            values.push_back(sample[3 * item + 2]);
                        }
                    }
                }
            }
        }
        const bool like_x = z_like_x && values.empty();
        const auto [auto_from, auto_to] = like_x ? std::pair(area.x_min, area.x_max) : Auto_z_range(std::move(values));
        const double spread = auto_to - auto_from;
        double from = field_from.value_or(auto_from);
        double to = field_to.value_or(auto_to);
        if (!(from < to)) {
            // One end from a field is beyond the values: the other end keeps the size of the automatic range
            if (field_from) {
                to = from + spread;
            } else {
                from = to - spread;
            }
        }
        return Get_box(view, from, to);
    }

    std::vector<Scene_item> Build_scene(const Plotter_3d& plotter, std::size_t function_count, const Grid_3d& grid,
                                        const dGraph::View_3d& view, const Screen_area& area, const Box_3d& box, int min_step,
                                        const Implicit_plotter* implicit) {
        const Vec3 viewer = Viewer_direction(view);
        const Context context{box, Projector(view, area, box), Normalized(Vec3{viewer.x, viewer.y, viewer.z + 1.0})};
        std::vector<Scene_item> scene;
        if (grid.Is_empty()) {
            return scene;
        }
        for (std::size_t function = 0; function < function_count; function++) {
            if (plotter.Is_surface(function)) {
                Add_surface(plotter, function, grid, context, std::clamp(min_step, 1, COARSEST_STEP_3D), scene);
            } else if (plotter.Is_parametric(function)) {
                Add_param_surface(plotter, function, context, std::clamp(min_step, 1, COARSEST_STEP_3D), scene);
            } else if (plotter.Is_curve(function)) {
                Add_curve(plotter, function, context, scene);
            } else if (implicit != nullptr) {
                if (const std::vector<graph::Triangle_3d>* triangles = implicit->Find_triangles(function)) {
                    for (const graph::Triangle_3d& triangle : *triangles) {
                        Add_triangle(context, function, 0, triangle, {false, false, false}, scene);
                    }
                }
            }
        }
        return scene; // In no order: the graphics card keeps what is nearest for each pixel (scene_mesh.hpp)
    }

    int Step_while_moving(std::size_t full_pieces) {
        int step = 1;
        // Twice the step: a quarter of the triangles
        while (step < COARSEST_STEP_3D && full_pieces / static_cast<std::size_t>(step * step) > MAX_MOVING_TRIANGLES) {
            step *= 2;
        }
        return step;
    }

    std::optional<Scene_hit> Find_hit(const std::vector<Scene_item>& scene, double x, double y, double max_distance) {
        // Of all pieces under the mouse the nearest one: surfaces may cross, so the order of the scene is not enough
        std::optional<Scene_hit> best;
        double best_depth = -std::numeric_limits<double>::infinity();
        const auto offer = [&](const Scene_item& item, const Vec3& point, Point screen, double depth) {
            if (depth > best_depth) {
                best_depth = depth;
                best = Scene_hit{item.function, item.item, point, screen};
            }
        };
        for (const Scene_item& item : scene) {
            if (item.kind == Scene_kind::DOT) {
                if (std::hypot(x - item.points[0].x, y - item.points[0].y) <= max_distance) {
                    offer(item, item.world[0], Point{item.points[0].x, item.points[0].y}, item.points[0].depth);
                }
                continue;
            }
            if (item.kind == Scene_kind::LINE) {
                const Projected& a = item.points[0];
                const Projected& b = item.points[1];
                const double length_squared = (b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y);
                const double part = length_squared > 0.0
                                        ? std::clamp(((x - a.x) * (b.x - a.x) + (y - a.y) * (b.y - a.y)) / length_squared, 0.0, 1.0)
                                        : 0.0;
                const Point nearest{a.x + (b.x - a.x) * part, a.y + (b.y - a.y) * part};
                if (std::hypot(x - nearest.x, y - nearest.y) <= max_distance) {
                    const Vec3& from = item.world[0];
                    const Vec3& to = item.world[1];
                    offer(item, Vec3{from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part, from.z + (to.z - from.z) * part},
                          nearest, a.depth + (b.depth - a.depth) * part);
                }
                continue;
            }
            // A triangle cut at the box is convex: a fan of triangles from its first corner
            for (std::size_t k = 1; k + 1 < item.points.size(); k++) {
                const auto weights = Weights(item.points[0], item.points[k], item.points[k + 1], x, y);
                if (weights) {
                    // The projection is straight (orthographic), so the same weights give the point in the plane
                    const double depth = item.points[0].depth * (*weights)[0] + item.points[k].depth * (*weights)[1]
                                       + item.points[k + 1].depth * (*weights)[2];
                    offer(item, Weighted(item.world[0], item.world[k], item.world[k + 1], *weights), Point{x, y}, depth);
                    break;
                }
            }
        }
        return best;
    }

    Box_picture Get_box_picture(const dGraph::View_3d& view, const Screen_area& area, const Box_3d& box, double line_count) {
        Box_picture picture;
        const Vec3 viewer = Viewer_direction(view);
        const auto screen = [&](const Vec3& scaled) {
            const Projected projected = Project(view, area, scaled);
            return Point{projected.x, projected.y};
        };
        const std::array<std::pair<double, double>, 3> limits = {{{box.x_min, box.x_max}, {box.y_min, box.y_max}, {box.z_min, box.z_max}}};
        std::array<double, 3> steps{};
        std::array<std::vector<double>, 3> lines;
        for (std::size_t axis = 0; axis < 3; axis++) {
            steps[axis] = Nice_step(limits[axis].second - limits[axis].first, line_count);
            lines[axis] = Grid_lines(limits[axis].first, limits[axis].second, steps[axis]);
        }
        // A value of an axis in the scaled box
        const auto scaled = [&](int axis, double value) {
            Vec3 point;
            point.x = point.y = point.z = value;
            const Vec3 result = To_scaled(box, point);
            return Coordinate(result, axis);
        };

        // The back walls: their grid lines
        for (int axis = 0; axis < 3; axis++) {
            for (int side = 0; side < 2; side++) {
                if (!Is_back_face(viewer, axis, side)) {
                    continue;
                }
                const double wall = Coordinate(Corner(side == 1 ? 7 : 0), axis);
                for (int other = 0; other < 3; other++) {
                    if (other == axis) {
                        continue;
                    }
                    const int along = 3 - axis - other; // The line goes along this axis
                    for (const double value : lines[static_cast<std::size_t>(other)]) {
                        Vec3 from = Corner(0);
                        Vec3 to = Corner(7);
                        const auto set = [](Vec3& point, int index, double coordinate) {
                            (index == 0 ? point.x : (index == 1 ? point.y : point.z)) = coordinate;
                        };
                        set(from, axis, wall);
                        set(to, axis, wall);
                        set(from, other, scaled(other, value));
                        set(to, other, scaled(other, value));
                        set(from, along, Coordinate(Corner(0), along));
                        set(to, along, Coordinate(Corner(7), along));
                        picture.back.push_back(Box_line{screen(from), screen(to), false});
                    }
                }
            }
        }
        // The edges: at the back when a wall next to it is at the back, else in front
        for (int bits = 0; bits < 8; bits++) {
            for (int axis = 0; axis < 3; axis++) {
                if (bits & (1 << axis)) {
                    continue; // Each edge once: from the corner with the smaller coordinate
                }
                const int other_bits = bits | (1 << axis);
                bool back = false;
                for (int face_axis = 0; face_axis < 3; face_axis++) {
                    if (face_axis != axis) {
                        back = back || Is_back_face(viewer, face_axis, (bits >> face_axis) & 1);
                    }
                }
                (back ? picture.back : picture.front).push_back(Box_line{screen(Corner(bits)), screen(Corner(other_bits)), true});
            }
        }
        // The numbers: x and y along the lowest edge on the screen, z along the edge most to the left
        const Point center = screen(Vec3{});
        for (int axis = 0; axis < 3; axis++) {
            int best_bits = 0;
            double best = 0.0;
            bool first = true;
            for (int bits = 0; bits < 8; bits++) {
                if (bits & (1 << axis)) {
                    continue;
                }
                const Point a = screen(Corner(bits));
                const Point b = screen(Corner(bits | (1 << axis)));
                const double score = axis == 2 ? -(a.x + b.x) : a.y + b.y; // Lowest, or most to the left
                if (first || score > best + 1e-9) {
                    best = score;
                    best_bits = bits;
                    first = false;
                }
            }
            const auto on_edge = [&](double value) {
                Vec3 point = Corner(best_bits);
                (axis == 0 ? point.x : (axis == 1 ? point.y : point.z)) = value;
                return point;
            };
            const Point start = screen(Corner(best_bits));
            const Point end_of_edge = screen(Corner(best_bits | (1 << axis)));
            const double edge_pixels = std::hypot(end_of_edge.x - start.x, end_of_edge.y - start.y);
            if (edge_pixels < MIN_LABEL_SPACING) {
                continue;
            }
            const auto [axis_min, axis_max] = limits[static_cast<std::size_t>(axis)];
            const bool numbers = edge_pixels * steps[static_cast<std::size_t>(axis)] / (axis_max - axis_min) >= MIN_LABEL_SPACING;
            // Away from the middle of the box, through the middle of the edge
            const Point middle = screen(on_edge(0.0));
            const double away_x = middle.x - center.x;
            const double away_y = middle.y - center.y;
            const double length = std::hypot(away_x, away_y);
            const Point away = length > 1e-9 ? Point{away_x / length, away_y / length} : Point{0.0, 1.0};
            for (const double value : numbers ? lines[static_cast<std::size_t>(axis)] : std::vector<double>{}) {
                picture.labels.push_back(Box_label{screen(on_edge(scaled(axis, value))), away, Axis_label(value, steps[static_cast<std::size_t>(axis)])});
            }
            const double end = axis == 2 ? BOX_HALF_HEIGHT : 1.0;
            const Point end_point = screen(on_edge(end * 1.12));
            picture.labels.push_back(Box_label{end_point, away, axis == 0 ? "x" : (axis == 1 ? "y" : "z"), true});
        }
        return picture;
    }
}
