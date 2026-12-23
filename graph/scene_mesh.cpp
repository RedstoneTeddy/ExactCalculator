#include "scene_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>

// "Library-private" functions
namespace {
    using dGraph::Mesh_vertex;

    constexpr double GRID_LINE_WIDTH = 1.0;
    constexpr double GRID_LINE_SHADE = 0.6; // Grid lines are darker than their surface
    constexpr int DOT_PIECES = 16;          // Triangles of a dot
    constexpr double CONTOUR_WIDTH = 1.0;
    constexpr double CONTOUR_ALPHA = 0.55;  // Dark lines that let the color of the surface through a little
    constexpr std::size_t MAX_CONTOUR_LEVELS = 1000;

    // The color stops of Height_color, from the bottom to the top
    constexpr std::array<std::array<double, 3>, 5> HEIGHT_STOPS = {{
        {0.20, 0.32, 0.90}, // Blue
        {0.15, 0.72, 0.90}, // Cyan
        {0.30, 0.80, 0.35}, // Green
        {0.95, 0.80, 0.20}, // Yellow
        {0.92, 0.26, 0.20}, // Red
    }};

    Mesh_vertex Vertex(const graph::Projected& point, const graph::Screen_area& area, std::uint32_t color) {
        return Mesh_vertex{static_cast<float>(point.x - area.left), static_cast<float>(point.y - area.top), static_cast<float>(point.depth),
                           color};
    }

    std::uint32_t Shaded(const std::array<double, 3>& color, double shade) {
        return graph::Pack_color(color[0] * shade, color[1] * shade, color[2] * shade);
    }

    // The contour lines on one piece of a surface (a convex polygon): at each level, the two places where its edges
    // cross z = level. The projection is straight, so the place on the screen is in the same part of the edge.
    // A corner exactly at a level counts as above it, so two edges cross, not three.
    void Add_contours(graph::Scene_mesh& mesh, const graph::Scene_item& item, const graph::Screen_area& area, double step) {
        const auto [low, high] = std::ranges::minmax(item.world | std::views::transform(&graph::Vec3::z));
        const std::uint32_t color = graph::Pack_color(0.0, 0.0, 0.0, CONTOUR_ALPHA);
        const std::size_t count = item.points.size();
        for (const double level : graph::Contour_levels(low, high, step)) {
            std::vector<graph::Projected> crossings;
            for (std::size_t k = 0; k < count && crossings.size() < 2; k++) {
                const graph::Vec3& a = item.world[k];
                const graph::Vec3& b = item.world[(k + 1) % count];
                if ((a.z < level) == (b.z < level)) {
                    continue;
                }
                const double part = (level - a.z) / (b.z - a.z);
                const graph::Projected& p = item.points[k];
                const graph::Projected& q = item.points[(k + 1) % count];
                crossings.push_back(graph::Projected{p.x + (q.x - p.x) * part, p.y + (q.y - p.y) * part, p.depth + (q.depth - p.depth) * part});
            }
            if (crossings.size() == 2) {
                graph::Add_line(mesh.lines, crossings[0], crossings[1], area, CONTOUR_WIDTH, color);
            }
        }
    }
}

namespace graph {

    std::array<double, 3> Height_color(double part) {
        const double scaled = std::clamp(std::isfinite(part) ? part : 0.0, 0.0, 1.0) * static_cast<double>(HEIGHT_STOPS.size() - 1);
        const std::size_t stop = std::min(static_cast<std::size_t>(scaled), HEIGHT_STOPS.size() - 2);
        const double between = scaled - static_cast<double>(stop);
        std::array<double, 3> color{};
        for (std::size_t k = 0; k < 3; k++) {
            color[k] = HEIGHT_STOPS[stop][k] + (HEIGHT_STOPS[stop + 1][k] - HEIGHT_STOPS[stop][k]) * between;
        }
        return color;
    }

    std::vector<double> Contour_levels(double low, double high, double step) {
        std::vector<double> levels;
        if (!(step > 0.0) || !(high > low) || !std::isfinite(low) || !std::isfinite(high) || (high - low) / step > MAX_CONTOUR_LEVELS) {
            return levels;
        }
        for (double k = std::floor(low / step) + 1.0; k * step < high; k += 1.0) {
            if (k * step > low) {
                levels.push_back(k * step);
            }
        }
        return levels;
    }

    std::uint32_t Pack_color(double red, double green, double blue, double alpha) {
        const auto byte = [](double part) { return static_cast<std::uint32_t>(std::lround(std::clamp(part, 0.0, 1.0) * 255.0)); };
        return byte(red) | (byte(green) << 8) | (byte(blue) << 16) | (byte(alpha) << 24);
    }

    void Add_line(std::vector<Mesh_vertex>& vertices, const Projected& a, const Projected& b, const Screen_area& area, double width,
                  std::uint32_t color) {
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double length = std::hypot(dx, dy);
        if (!(length > 1e-9)) {
            return;
        }
        const double half = width / 2.0;
        const double along_x = dx / length * half;
        const double along_y = dy / length * half;
        const double side_x = -along_y;
        const double side_y = along_x;
        const Projected a1{a.x - along_x + side_x, a.y - along_y + side_y, a.depth};
        const Projected a2{a.x - along_x - side_x, a.y - along_y - side_y, a.depth};
        const Projected b1{b.x + along_x + side_x, b.y + along_y + side_y, b.depth};
        const Projected b2{b.x + along_x - side_x, b.y + along_y - side_y, b.depth};
        vertices.insert(vertices.end(), {Vertex(a1, area, color), Vertex(b1, area, color), Vertex(b2, area, color), Vertex(a1, area, color),
                                         Vertex(b2, area, color), Vertex(a2, area, color)});
    }

    void Add_scene(Scene_mesh& mesh, const std::vector<Scene_item>& scene, const Screen_area& area, const Mesh_style& style) {
        const auto color_of = [&](std::size_t function) {
            return function < style.colors.size() ? style.colors[function] : std::array{1.0, 1.0, 1.0};
        };
        for (const Scene_item& item : scene) {
            const std::array<double, 3> color = color_of(item.function);
            if (item.kind == Scene_kind::LINE) {
                Add_line(mesh.lines, item.points[0], item.points[1], area, style.line_width, Shaded(color, 1.0));
                continue;
            }
            if (item.kind == Scene_kind::DOT) {
                const Projected& middle = item.points[0];
                const std::uint32_t packed = Shaded(color, 1.0);
                for (int k = 0; k < DOT_PIECES; k++) {
                    const double from = 2.0 * std::numbers::pi * k / DOT_PIECES;
                    const double to = 2.0 * std::numbers::pi * (k + 1) / DOT_PIECES;
                    const Projected p{middle.x + std::cos(from) * style.dot_radius, middle.y + std::sin(from) * style.dot_radius, middle.depth};
                    const Projected q{middle.x + std::cos(to) * style.dot_radius, middle.y + std::sin(to) * style.dot_radius, middle.depth};
                    mesh.lines.insert(mesh.lines.end(), {Vertex(middle, area, packed), Vertex(p, area, packed), Vertex(q, area, packed)});
                }
                continue;
            }
            // A triangle cut at the box is convex: a fan from its first corner. By height: each corner its own color.
            const bool by_height = style.height_colors && item.world.size() == item.points.size() && style.z_max > style.z_min;
            const auto corner_color = [&](std::size_t k, double shade) {
                if (!by_height) {
                    return Shaded(color, shade);
                }
                return Shaded(Height_color((item.world[k].z - style.z_min) / (style.z_max - style.z_min)), shade);
            };
            for (std::size_t k = 1; k + 1 < item.points.size(); k++) {
                mesh.fill.insert(mesh.fill.end(), {Vertex(item.points[0], area, corner_color(0, item.shade)),
                                                   Vertex(item.points[k], area, corner_color(k, item.shade)),
                                                   Vertex(item.points[k + 1], area, corner_color(k + 1, item.shade))});
            }
            if (style.contour_step > 0.0 && item.world.size() == item.points.size()) {
                Add_contours(mesh, item, area, style.contour_step);
            }
            const std::uint32_t line_color = by_height ? Pack_color(0.0, 0.0, 0.0, CONTOUR_ALPHA * 0.6) : Shaded(color, item.shade * GRID_LINE_SHADE);
            for (const auto& [from, to] : item.grid_lines) {
                Add_line(mesh.lines, from, to, area, GRID_LINE_WIDTH, line_color);
            }
        }
    }

    void Add_back_lines(Scene_mesh& mesh, const std::vector<Box_line>& lines, const Screen_area& area, std::uint32_t edge_color,
                        std::uint32_t grid_color) {
        for (const Box_line& line : lines) {
            Add_line(mesh.lines, Projected{line.from.x, line.from.y, BACK_DEPTH}, Projected{line.to.x, line.to.y, BACK_DEPTH}, area, 1.0,
                     line.edge ? edge_color : grid_color);
        }
    }
}
