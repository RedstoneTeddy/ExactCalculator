#include "curves.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "../utilities/file_handler.hpp"
#include "evaluation.hpp"

// "Library-private" functions
namespace {
    constexpr std::size_t MAX_TITLE_LENGTH = 40; // Bytes
    constexpr double FAR_OUTSIDE = 10.0;         // Area heights above and below, where y is clamped

    std::size_t Cut_position(const std::string& text, std::size_t length) {
        std::size_t end = std::min(length, text.size());
        while (end > 0 && end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
            end--; // Not inside a character that has several bytes
        }
        return end;
    }

    // The lines of a curve (x(t), y(t)): broken where it has no value, and where two points next to each other in t
    // (no point can come between them any more) are far apart on the screen: a jump, like (t, 1/t) at t = 0.
    // Each item of a list is a line of its own. A line that stays at one place, like (1, 2), is a dot.
    std::vector<graph::Polyline> Curve_lines(const std::map<std::int64_t, graph::Sample>& points, const dGraph::View& view,
                                             const graph::Screen_area& area) {
        std::vector<graph::Polyline> lines;
        std::size_t items = 0;
        for (const auto& [index, sample] : points) {
            items = std::max(items, graph::Curve_item_count(sample, 2));
        }
        const bool only_one_t = points.size() == 1; // A curve that does not read t
        const double size = std::max(area.width, area.height);
        const double far = FAR_OUTSIDE * size;
        for (std::size_t item = 0; item < items; item++) {
            graph::Polyline line;
            const auto finish = [&] {
                const auto same = [&](const graph::Point& point) { return point.x == line[0].x && point.y == line[0].y; };
                if ((line.size() == 1 && only_one_t) || (line.size() >= 2 && std::ranges::all_of(line, same))) {
                    lines.push_back({line[0]}); // It stays at one place: a dot
                } else if (line.size() >= 2) {
                    lines.push_back(std::move(line));
                }
                line.clear();
            };
            std::int64_t last_index = 0;
            for (const auto& [index, sample] : points) {
                if (!graph::Has_curve_item(sample, 2, item)) {
                    finish();
                    continue;
                }
                const graph::Point point{
                    std::clamp(graph::To_screen_x(view, area, sample[2 * item]), area.left - far, area.left + area.width + far),
                    std::clamp(graph::To_screen_y(view, area, sample[2 * item + 1]), area.top - far, area.top + area.height + far)};
                if (!line.empty() && index - last_index == 1
                    && std::hypot(point.x - line.back().x, point.y - line.back().y) > size / 2.0) {
                    finish();
                }
                line.push_back(point);
                last_index = index;
            }
            finish();
        }
        return lines;
    }
}

namespace graph {

    std::vector<Polyline> Get_curves(const Plotter& plotter, std::size_t function, const Sample_range& range,
                                     const dGraph::View& view, const Screen_area& area) {
        if (const std::map<std::int64_t, Sample>* points = plotter.Find_curve(function)) {
            return Curve_lines(*points, view, area);
        }
        std::vector<Polyline> finished;
        std::vector<Polyline> open; // The line each item draws at the moment; empty when it is broken
        std::vector<double> last_y;  // The last y of each item in pixels, before clamping
        std::vector<double> trend;   // How y changed at the last step (0 at the start of a line)
        const double low = area.top - FAR_OUTSIDE * area.height;
        const double high = area.top + area.height + FAR_OUTSIDE * area.height;
        const double bottom = area.top + area.height;

        const auto end_line = [&](std::size_t item) {
            if (open[item].size() >= 2) {
                finished.push_back(std::move(open[item]));
            }
            open[item].clear();
            trend[item] = 0.0;
        };

        for (std::int64_t index = range.first; index <= range.last; index++) {
            const Sample* sample = plotter.Find(function, range.level, index);
            const std::size_t count = sample == nullptr ? 0 : sample->size();
            if (open.size() < count) {
                open.resize(count);
                last_y.resize(count, 0.0);
                trend.resize(count, 0.0);
            }
            const double screen_x = To_screen_x(view, area, Sample_x(range.level, index));
            for (std::size_t item = 0; item < open.size(); item++) {
                if (item >= count || !std::isfinite((*sample)[item])) {
                    end_line(item);
                    continue;
                }
                const double screen_y = To_screen_y(view, area, (*sample)[item]);
                if (!open[item].empty()) {
                    // From above the area to below it (or the other way), against the way the line went before:
                    // a pole like Tan at pi/2 or 1/x at 0, not a line. A steep line like 1000000x goes on.
                    const double last = last_y[item];
                    const double step = screen_y - last;
                    const bool crosses = (last < area.top && screen_y > bottom) || (last > bottom && screen_y < area.top);
                    if (crosses && trend[item] * step <= 0.0) {
                        end_line(item);
                    } else {
                        trend[item] = step;
                    }
                }
                last_y[item] = screen_y;
                open[item].push_back(Point{screen_x, std::clamp(screen_y, low, high)});
            }
        }
        for (std::size_t item = 0; item < open.size(); item++) {
            end_line(item);
        }
        return finished;
    }

    std::string Graph_title(const std::vector<dGraph::Function>& functions) {
        std::string title;
        for (const dGraph::Function& function : functions) {
            const std::size_t start = function.text.find_first_not_of(" \t");
            if (!function.visible || start == std::string::npos) {
                continue;
            }
            const std::size_t end = function.text.find_last_not_of(" \t");
            if (!title.empty()) {
                title += ", ";
            }
            title += function.text.substr(start, end - start + 1);
        }
        if (title.empty()) {
            return "Graph";
        }
        if (title.size() > MAX_TITLE_LENGTH) {
            title = title.substr(0, Cut_position(title, MAX_TITLE_LENGTH - 3)) + "...";
        }
        return title;
    }

    std::filesystem::path Get_png_path(const std::filesystem::path& folder, std::string_view name) {
        std::filesystem::path path = util::Text_to_path(std::string(name));
        if (!path.has_root_path()) {
            path = folder / path;
        }
        if (!path.has_extension()) {
            path += ".png";
        }
        return path;
    }

    std::filesystem::path Get_default_graphs_folder() {
        return util::Get_program_folder() / "graphs";
    }
}
