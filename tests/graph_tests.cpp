#include "test_tools.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <map>
#include <numbers>
#include <optional>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "../graph/areas.hpp"
#include "../graph/curves.hpp"
#include "../graph/function_history.hpp"
#include "../graph/graph_view.hpp"
#include "../graph/plotter.hpp"
#include "../graph/plotter_3d.hpp"
#include "../graph/relations.hpp"
#include "../graph/markers.hpp"
#include "../graph/sliders.hpp"
#include "../graph/tangents.hpp"
#include "../language/commands.hpp"
#include "../language/console.hpp"
#include "../language/session.hpp"
#include "../language/session_file.hpp"
#include "../number/number_text.hpp"
#include "../utilities/file_handler.hpp"
#include "../utilities/png_file.hpp"

// Only the tests read PNG files: stb_image checks that our PNG writer makes pictures that others can read
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>

// Tests for graphs (docs/PLAN.md, section 8): the view, the points in the background, /graph, saving, PNG

// "Library-private" functions
namespace {
    using dGraph::View;
    using graph::Screen_area;

    constexpr std::size_t CURVE_END_POINTS = graph::CURVE_END / graph::CURVE_START_STEP + 1;
    constexpr auto TIMEOUT = std::chrono::seconds(20); // Only reached when something is broken
    const Screen_area AREA{100.0, 50.0, 800.0, 600.0};

    bool Near(double a, double b) {
        return std::fabs(a - b) <= 1e-9 * std::max({1.0, std::fabs(a), std::fabs(b)});
    }

    bool Near(double a, double b, double tolerance) {
        return std::fabs(a - b) <= tolerance;
    }

    // The arrow keys move the view, Q and E zoom (docs/PLAN.md, section 8.2)
    void Test_keys() {
        const View view; // 800 x 600 pixels show 20 x 15
        graph::Key_motion keys;
        Check("Nothing held", !keys.Any() && graph::Apply_keys(view, AREA, keys, 1.0) == view);
        keys.right = 1;
        keys.forward = 1;
        Check("Held", keys.Any());
        const View moved = graph::Apply_keys(view, AREA, keys, 0.1); // Half the area per second
        Check("Right and up", Near(moved.center_x, 1.0) && Near(moved.center_y, 0.75) && moved.scale_x == view.scale_x);
        Check("A long frame counts as 0.1 s", graph::Apply_keys(view, AREA, keys, 5.0) == moved);
        keys = graph::Key_motion{};
        keys.zoom = 1; // E: closer, at the middle
        const View zoomed = graph::Apply_keys(View{3.0, 4.0, 0.025, 0.05}, AREA, keys, 0.1);
        Check("Closer", Near(zoomed.scale_x, 0.025 * std::pow(0.5, 0.1)) && Near(zoomed.scale_y, 0.05 * std::pow(0.5, 0.1))
                        && Near(zoomed.center_x, 3.0) && Near(zoomed.center_y, 4.0));
        keys.zoom = -1; // Q: farther
        Check("Farther", graph::Apply_keys(view, AREA, keys, 0.1).scale_x > view.scale_x);
    }

    void Test_view() {
        const View view; // Center 0, 0.025 per pixel
        Check("Middle", Near(graph::To_screen_x(view, AREA, 0.0), 500.0) && Near(graph::To_screen_y(view, AREA, 0.0), 350.0));
        Check("Right edge", Near(graph::To_screen_x(view, AREA, 10.0), 900.0));
        Check("y goes up", Near(graph::To_screen_y(view, AREA, 5.0), 150.0));
        Check("Back", Near(graph::To_plane_x(view, AREA, 900.0), 10.0) && Near(graph::To_plane_y(view, AREA, 150.0), 5.0));

        const View moved = graph::Move_by_pixels(view, 40.0, 40.0);
        Check("Drag right shows the left", Near(moved.center_x, -1.0) && Near(moved.center_y, 1.0));

        // The point under the mouse stays where it is
        const View zoomed = graph::Zoom_at(view, AREA, 700.0, 200.0, 0.5, 0.5);
        Check("Zoomed in", Near(zoomed.scale_x, 0.0125) && Near(zoomed.scale_y, 0.0125));
        Check("Point stays", Near(graph::To_plane_x(zoomed, AREA, 700.0), graph::To_plane_x(view, AREA, 700.0))
                             && Near(graph::To_plane_y(zoomed, AREA, 200.0), graph::To_plane_y(view, AREA, 200.0)));
        const View only_x = graph::Zoom_at(view, AREA, 500.0, 350.0, 2.0, 1.0);
        Check("Only x", Near(only_x.scale_x, 0.05) && Near(only_x.scale_y, 0.025));
        Check("Limit", Near(graph::Zoom_at(view, AREA, 0, 0, 1e-20, 1e30).scale_x, graph::MIN_SCALE)
                       && Near(graph::Zoom_at(view, AREA, 0, 0, 1e-20, 1e30).scale_y, graph::MAX_SCALE));

        // The fields x from / to and y from / to: that axis fills the area from "from" to "to"
        const View x_set = graph::With_x_range(view, AREA, -2.0, 6.0);
        Check("x range", Near(graph::To_plane_x(x_set, AREA, 100.0), -2.0) && Near(graph::To_plane_x(x_set, AREA, 900.0), 6.0)
                         && x_set.scale_y == view.scale_y && x_set.center_y == view.center_y);
        const View y_set = graph::With_y_range(view, AREA, 1.0, 4.0);
        Check("y range", Near(graph::To_plane_y(y_set, AREA, 650.0), 1.0) && Near(graph::To_plane_y(y_set, AREA, 50.0), 4.0)
                         && y_set.scale_x == view.scale_x);
        Check("Range limit", graph::With_x_range(view, AREA, 1.0, 1.0 + 1e-300).scale_x == graph::MIN_SCALE);
        // Equal scale: one unit as long in x as in y, the bigger scale, around the same middle
        const View equal = graph::Equal_scale(y_set);
        Check("Equal scale", equal.scale_x == equal.scale_y && equal.scale_x == y_set.scale_x && equal.center_x == y_set.center_x
                             && equal.center_y == y_set.center_y);
        const View tall{0.0, 0.0, 0.01, 0.04};
        Check("The bigger one", graph::Equal_scale(tall).scale_x == 0.04 && graph::Equal_scale(tall).scale_y == 0.04);
    }

    void Test_grid() {
        Check("Step 1", Near(graph::Nice_step(10.0, 10.0), 1.0));
        Check("Step 2", Near(graph::Nice_step(15.0, 10.0), 2.0));
        Check("Step 5", Near(graph::Nice_step(40.0, 10.0), 5.0));
        Check("Step 10", Near(graph::Nice_step(70.0, 10.0), 10.0));
        Check("Small step", Near(graph::Nice_step(0.003, 10.0), 0.0005));
        Check("Broken span", Near(graph::Nice_step(0.0, 10.0), 1.0) && Near(graph::Nice_step(NAN, 10.0), 1.0));

        const std::vector<double> lines = graph::Grid_lines(-0.25, 1.0, 0.5);
        Check("Lines", lines.size() == 3 && Near(lines[0], 0.0) && Near(lines[2], 1.0));
        Check_equal("No drift", graph::Grid_lines(0.0, 1.0, 0.1).size(), std::size_t{11});
        Check("Too many", graph::Grid_lines(0.0, 1e9, 1.0).empty() && graph::Grid_lines(0.0, 1.0, 0.0).empty());

        Check_text("Whole", graph::Axis_label(3.0, 1.0), "3");
        Check_text("Negative", graph::Axis_label(-20.0, 10.0), "-20");
        Check_text("Decimals", graph::Axis_label(0.5, 0.5), "0.5");
        Check_text("Two decimals", graph::Axis_label(0.3 * 0.1 * 10, 0.01), "0.30");
        Check_text("Zero", graph::Axis_label(-1e-17, 0.1), "0");
        Check_text("Big", graph::Axis_label(15000000.0, 5000000.0), "1.5e7");
        Check_text("Big and fine", graph::Axis_label(10000002.0, 1.0), "1.0000002e7");
        Check_text("Small", graph::Axis_label(0.000002, 0.000001), "2e-6");
        Check_text("Rounded up", graph::Axis_label(99999999.99, 1e7), "1e8");
    }

    void Test_samples() {
        const graph::Sample_range range = graph::Get_sample_range(View{}, AREA);
        Check_equal("Level: 2^-6 < 0.025", range.level, -6);
        Check("One point per pixel", range.last - range.first + 1 >= 800 && range.last - range.first + 1 <= 1300);
        Check("Covers the area", graph::Sample_x(range.level, range.first) < -10.0 && graph::Sample_x(range.level, range.last) > 10.0);
        Check("Empty area", graph::Get_sample_range(View{}, Screen_area{0, 0, 0, 0}).last < 0);
        // Moving keeps the points: the same level and indices
        const graph::Sample_range moved = graph::Get_sample_range(graph::Move_by_pixels(View{}, -100.0, 0.0), AREA);
        Check("Same level", moved.level == range.level && moved.first > range.first);

        Check_text("Exact x", num::To_text(graph::Sample_x_number(-6, 3).Get_fraction()), "3/64");
        Check_text("Exact big x", num::To_text(graph::Sample_x_number(40, -1).Get_fraction()), "-1099511627776");
        Check("As double", graph::Sample_x(-6, 3) == 3.0 / 64.0);
    }

    // The y values of one function at the points of a range, after waiting for the plotter
    std::vector<graph::Sample> Calculate(graph::Plotter& plotter, std::size_t function, const graph::Sample_range& range) {
        plotter.Request(range);
        Check("Done in time", plotter.Wait(TIMEOUT));
        std::vector<graph::Sample> samples;
        for (std::int64_t i = range.first; i <= range.last; i++) {
            const graph::Sample* sample = plotter.Find(function, range.level, i);
            samples.push_back(sample != nullptr ? *sample : graph::Sample{-12345.0});
        }
        return samples;
    }

    void Test_plotter() {
        lang::Session session(1);
        session.Calculate("a = 2", dNumber::Precision{});
        session.Calculate("f(t) := t^3", dNumber::Precision{});
        graph::Plotter plotter;
        plotter.Set_input({"a * x^2", "1/x", "Sqrt(x)", "[x, -x]", "f(x)", "", "x +", "g(x) := x"}, session.Get_variables_snapshot(),
                          graph::Graph_precision(10));
        const std::vector<std::string>& errors = plotter.Get_errors();
        Check("No errors", errors[0].empty() && errors[4].empty() && errors[5].empty());
        Check_text("Parse error", errors[6], "x +\n   ^ The input ends too early, expected a number here");
        Check_text("No definitions", errors[7], "g(x) := x\n     ^^ Define functions in the console, then draw them here: f(x)");

        const graph::Sample_range range{-2, -4, 4}; // x = -1, -0.75, ..., 1
        const std::vector<graph::Sample> square = Calculate(plotter, 0, range);
        Check("a * x^2", square.size() == 9 && square[0] == graph::Sample{2.0} && square[6] == graph::Sample{0.5});
        const std::vector<graph::Sample> inverse = Calculate(plotter, 1, range);
        Check("A gap at 1/0", inverse[4].empty() && inverse[8] == graph::Sample{1.0});
        const std::vector<graph::Sample> root = Calculate(plotter, 2, range);
        Check("No root below 0", root[0].empty() && root[8] == graph::Sample{1.0} && std::fabs(root[5][0] - 0.5) < 1e-9);
        const std::vector<graph::Sample> two = Calculate(plotter, 3, range);
        Check("A list draws two curves", two[0] == (graph::Sample{-1.0, 1.0}));
        Check("User function", Calculate(plotter, 4, range)[0] == graph::Sample{-1.0});
        Check("No curve for errors", plotter.Find(6, range.level, 0) == nullptr && plotter.Find(5, range.level, 0) == nullptr);

        // A new line in the console that the curves do not use keeps the points
        session.Calculate("b = 5", dNumber::Precision{});
        plotter.Set_input({"a * x^2", "1/x", "Sqrt(x)", "[x, -x]", "f(x)", "", "x +", "g(x) := x"}, session.Get_variables_snapshot(),
                          graph::Graph_precision(10));
        Check("Kept", plotter.Find(0, range.level, 0) != nullptr && !plotter.Is_busy());
        // A changed value that they use starts over: live from the console. The old points are shown until the new
        // ones are there.
        const std::uint64_t version = plotter.Get_version();
        session.Calculate("a = 3", dNumber::Precision{});
        plotter.Set_input({"a * x^2", "1/x", "Sqrt(x)", "[x, -x]", "f(x)", "", "x +", "g(x) := x"}, session.Get_variables_snapshot(),
                          graph::Graph_precision(10));
        Check("Started over", plotter.Get_version() != version && *plotter.Find(0, range.level, -4) == graph::Sample{2.0});
        Check("New value", Calculate(plotter, 0, range)[0] == graph::Sample{3.0});
        // Also a change inside a user function
        session.Calculate("f(t) := t^2", dNumber::Precision{});
        plotter.Set_input({"a * x^2", "1/x", "Sqrt(x)", "[x, -x]", "f(x)", "", "x +", "g(x) := x"}, session.Get_variables_snapshot(),
                          graph::Graph_precision(10));
        Check("Changed function", Calculate(plotter, 4, range)[0] == graph::Sample{1.0});

        // Random() gives the same point at the same x, so the curve does not jump on every redraw
        graph::Plotter random_plotter;
        random_plotter.Set_input({"Random()"}, session.Get_variables_snapshot(), graph::Graph_precision(10));
        const std::vector<graph::Sample> first = Calculate(random_plotter, 0, range);
        random_plotter.Set_input({"Random() "}, session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Same random points", Calculate(random_plotter, 0, range) == first);

        // A slow curve can be stopped: the plotter ends without waiting for all points
        graph::Plotter slow;
        slow.Set_input({"Sum(k=1, 10^6, k)"}, session.Get_variables_snapshot(), graph::Graph_precision(10));
        slow.Request(graph::Sample_range{0, 0, 1000});
        const auto start = std::chrono::steady_clock::now();
        slow.Set_input({"x"}, session.Get_variables_snapshot(), graph::Graph_precision(10)); // Starts over: cancels
        Check("Cancelled quickly", std::chrono::steady_clock::now() - start < std::chrono::seconds(2) && !slow.Is_busy());

        // Fewer functions while the thread still works on the old ones: the old points are not filed under the new list
        graph::Plotter shrinking;
        shrinking.Set_input({"Sum(k=1, 300, k) * 0 + x", "(t, t)", "Sum(k=1, 300, k) * 0 - x"}, session.Get_variables_snapshot(),
                            graph::Graph_precision(10));
        shrinking.Request(graph::Sample_range{0, 0, 1000});
        std::this_thread::sleep_for(std::chrono::milliseconds(100)); // Some points are done, not taken yet
        Check("Still working", shrinking.Is_busy());
        shrinking.Set_input({"2 * x"}, session.Get_variables_snapshot(), graph::Graph_precision(10));
        shrinking.Request(graph::Sample_range{0, 0, 1000});
        Check("Done in time", shrinking.Wait(TIMEOUT));
        const graph::Sample* point = shrinking.Find(0, 0, 3);
        Check("Only the new function", point != nullptr && point->size() == 1 && (*point)[0] == 6.0);
    }

    void Test_curves() {
        lang::Session session(1);
        graph::Plotter plotter;
        plotter.Set_input({"Tan(x)", "1/(x - 0.03)", "Sqrt(x)", "[x, 2*x]", "10^6 * x"}, session.Get_variables_snapshot(),
                          graph::Graph_precision(10));
        const View view{0.0, 0.0, 0.1, 0.1}; // -10 to 10 on 200 pixels
        const Screen_area area{0.0, 0.0, 200.0, 150.0};
        const graph::Sample_range range = graph::Get_sample_range(view, area);
        plotter.Request(range);
        Check("Done in time", plotter.Wait(TIMEOUT));
        const auto curves = [&](std::size_t function) { return graph::Get_curves(plotter, function, range, view, area); };

        Check_equal("Tan: broken at its 6 poles", curves(0).size(), std::size_t{7});
        Check_equal("1/x: broken at the pole between two points", curves(1).size(), std::size_t{2});
        const std::vector<graph::Polyline> root = curves(2);
        Check("Sqrt: starts at 0", root.size() == 1 && Near(root[0].front().x, 100.0));
        Check_equal("A list: two curves", curves(3).size(), std::size_t{2});
        const std::vector<graph::Polyline> steep = curves(4);
        Check_equal("A steep line is not broken", steep.size(), std::size_t{1});
        bool clamped = true;
        for (const graph::Point& point : steep[0]) {
            clamped = clamped && point.y >= -1500.0 && point.y <= 1650.0;
        }
        Check("Clamped far outside the area", clamped);
        Check("Nothing calculated: no curves", graph::Get_curves(plotter, 0, graph::Sample_range{-30, 0, 100}, view, area).empty());

        using dGraph::Function;
        Check_text("Title", graph::Graph_title({Function{"x^2"}, Function{" Sin(x) "}, Function{"x", 0, false}, Function{"  "}}),
                   "x^2, Sin(x)");
        Check_text("No title", graph::Graph_title({}), "Graph");
        const std::string long_title = graph::Graph_title({Function{std::string(30, 'a')}, Function{std::string(30, 'b')}});
        Check("Long title is cut", long_title.size() == 40 && long_title.ends_with("..."));

        const std::filesystem::path folder = util::Text_to_path("pictures");
        Check("Name in the folder", graph::Get_png_path(folder, "sine") == folder / "sine.png");
        Check("Own extension", graph::Get_png_path(folder, "sine.PNG") == folder / "sine.PNG");
        const std::filesystem::path full = std::filesystem::absolute("elsewhere/sine.png");
        Check("Full path", graph::Get_png_path(folder, util::Path_to_text(full)) == full);
    }

    // The points of a curve after asking until nothing more is needed (at most "rounds" times)
    const std::map<std::int64_t, graph::Sample>& Refine(graph::Plotter& plotter, std::size_t function, const View& view,
                                                        const Screen_area& area, int rounds) {
        const graph::Sample_range range = graph::Get_sample_range(view, area);
        for (int round = 0; round < rounds; round++) {
            const std::size_t before = plotter.Find_curve(function)->size();
            plotter.Request(range, &view, &area);
            Check("Done in time", plotter.Wait(TIMEOUT));
            if (plotter.Find_curve(function)->size() == before) {
                break;
            }
        }
        return *plotter.Find_curve(function);
    }

    void Test_parameter_curves() {
        // Written like a point
        const std::optional<lang::Curve_parts> parts = lang::Split_curve("(Cos(t), Sin(2*t))");
        Check("Two parts", parts && parts->x == "Cos(t)" && parts->x_start == 1 && parts->y.find("Sin(2*t)") != std::string_view::npos
                           && parts->y_start == 8);
        Check("Spaces around", lang::Split_curve("  (t, t^2) ").has_value());
        Check("No curves", !lang::Split_curve("x^2") && !lang::Split_curve("Max(t, 1)") && !lang::Split_curve("[t, 1]")
                           && !lang::Split_curve("(1, 2) + (3, 4)") && !lang::Split_curve("(t, t, t)") && !lang::Split_curve("(t)"));
        Check("A comma inside a call", lang::Split_curve("(Max(t, 1), [t, 2])").has_value());

        lang::Session session(1);
        session.Calculate("r = 2", dNumber::Precision{});
        graph::Plotter plotter;
        std::vector<graph::Function_input> inputs = {
            {"(Cos(t), Sin(t))"},
            {"(t, 1/t)", "-1", "1"},
            {"(r*Cos(t), r*Sin(t))", "0", "Pi"},
            {"(Cos(t), Sin(t) +)"},
            {"(t, t)", "1/0"},
            {"(t, t)", "0", "[1, 2]"},
            {"(t, t)", "1 +"},
            {"(t, x)"},
            {"x^2"},
        };
        plotter.Set_input(inputs, session.Get_variables_snapshot(), graph::Graph_precision(10));
        const std::vector<std::string>& errors = plotter.Get_errors();
        Check("Curves", plotter.Is_curve(0) && plotter.Is_curve(1) && plotter.Is_curve(2) && !plotter.Is_curve(8) && !plotter.Is_curve(3));
        Check("No curve points for a function of x", plotter.Find_curve(8) == nullptr && plotter.Find_curve(0) != nullptr);
        Check_text("Error in the y part: marked in the whole text", errors[3],
                   "(Cos(t), Sin(t) +)\n                 ^ The input ends too early, expected a number here");
        Check("t from: its value", errors[4].starts_with("t from: ") && errors[4].find("zero") != std::string::npos);
        Check_text("t to: a list", errors[5], "t to must be a number, not a list");
        Check("t from: parse error", errors[6].starts_with("t from: 1 +\n"));

        // At first 1025 points, then more where the lines on the screen are long
        const View view{0.0, 0.0, 0.01, 0.01}; // -1.5 to 1.5 on 300 pixels
        const Screen_area area{0.0, 0.0, 300.0, 300.0};
        plotter.Request(graph::Get_sample_range(view, area));
        Check("Done in time", plotter.Wait(TIMEOUT));
        Check_equal("Points at first", plotter.Find_curve(0)->size(), std::size_t{CURVE_END_POINTS});
        bool no_values = plotter.Find_curve(7)->size() == CURVE_END_POINTS;
        for (const auto& [index, sample] : *plotter.Find_curve(7)) {
            no_values = no_values && sample.empty();
        }
        Check("x has no value in a curve (like any unknown name)", no_values);
        Check_equal("Short lines already: no more points", Refine(plotter, 0, view, area, 20).size(), std::size_t{CURVE_END_POINTS});
        // Zoomed in to (1, 0): a radius of 1000 pixels, lines of 6 pixels
        const View near{1.0, 0.0, 0.001, 0.001};
        const std::map<std::int64_t, graph::Sample>& circle = Refine(plotter, 0, near, area, 20);
        Check("More points", circle.size() > CURVE_END_POINTS && circle.size() < 2 * CURVE_END_POINTS);
        bool short_lines = true;
        std::size_t seen = 0;
        for (auto it = circle.begin(); std::next(it) != circle.end(); ++it) {
            const graph::Sample& a = it->second;
            const graph::Sample& b = std::next(it)->second;
            if (std::fabs(a[0] - 1.0) < 0.15 && std::fabs(a[1]) < 0.15) {
                seen++;
                short_lines = short_lines && std::hypot(b[0] - a[0], b[1] - a[1]) / 0.001 <= graph::CURVE_SEGMENT_PIXELS + 1e-9;
            }
        }
        Check("All lines that are seen are short", short_lines && seen > 100);
        const auto& first = circle.begin()->second;
        const auto& last = circle.rbegin()->second;
        Check("From t = 0 to 2 Pi", Near(first[0], 1.0) && Near(first[1], 0.0) && std::fabs(last[0] - 1.0) < 1e-9 && std::fabs(last[1]) < 1e-9);

        const graph::Sample_range range = graph::Get_sample_range(view, area);
        const std::vector<graph::Polyline> lines = graph::Get_curves(plotter, 0, range, view, area);
        bool round = lines.size() == 1;
        for (const graph::Point& point : lines.empty() ? graph::Polyline{} : lines[0]) {
            round = round && std::fabs(std::hypot(point.x - 150.0, point.y - 150.0) - 100.0) < 0.01;
        }
        Check("A circle: one line, 100 pixels around the middle", round);

        Refine(plotter, 1, view, area, 20);
        Check("(t, 1/t): broken at t = 0", graph::Get_curves(plotter, 1, range, view, area).size() == 2);
        const std::map<std::int64_t, graph::Sample>& half = Refine(plotter, 2, view, area, 20);
        Check("Its own t range, with a value of the console", Near(half.rbegin()->second[0], -2.0) && Near(half.begin()->second[0], 2.0));

        // The ends of t start over when changed
        inputs[2].t_to = "Pi/2";
        plotter.Set_input(inputs, session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Started over (a changed text keeps nothing)", plotter.Find_curve(2)->empty());

        // A curve that stays at one place: a dot (a line of one point), so it can be seen
        graph::Plotter dot;
        dot.Set_input({{"(1, 0.5)", "0", "1"}, {"(t, 0)", "0", "1"}}, session.Get_variables_snapshot(), graph::Graph_precision(10));
        Refine(dot, 0, view, area, 5);
        const std::vector<graph::Polyline> dots = graph::Get_curves(dot, 0, range, view, area);
        Check("A dot", dots.size() == 1 && dots[0].size() == 1 && Near(dots[0][0].x, 250.0) && Near(dots[0][0].y, 100.0));
        const std::vector<graph::Polyline> line = graph::Get_curves(dot, 1, range, view, area);
        Check("A line stays a line", line.size() == 1 && line[0].size() > 1);

        lang::Console console;
        console.Submit("/graph x^2; (Cos(t), Sin(t))", {});
        Check_text("Opened with a curve", console.Get_lines().back().text, "Opened a graph of x^2, (Cos(t), Sin(t))");
        console.Submit("/graph (t, t +)", {});
        Check_text("Error in a curve", console.Get_lines().back().text, "       ^ The input ends too early, expected a number here");
    }

    // Points from lists: ([1, 2, 3], [2, 4, 5]), also without "()". A curve that does not read t is calculated once.
    void Test_point_lists() {
        const auto parts = lang::Split_point(" [1, 2, 3], [2, 4, 5] ");
        Check("Without ()", parts && parts->size() == 2 && (*parts)[0].text == "[1, 2, 3]" && (*parts)[1].start == 11
                                && (*parts)[1].text == " [2, 4, 5]");
        Check("Still with ()", lang::Split_point("([1, 2], [3, 4])")->size() == 2 && lang::Split_point("(1, 2)")->at(0).start == 1);
        Check("(a), (b)", lang::Split_point("(a), (b)")->size() == 2);
        Check("No points", !lang::Split_point("[1, 2]") && !lang::Split_point("Max(1, 2)") && !lang::Split_point("(1, 2) + (3, 4)")
                               && !lang::Split_point("1, 2)") && !lang::Split_point(""));

        const auto sample = [](std::vector<lang::Value> parts) { return graph::Curve_sample(parts); };
        const auto number = [](int value) { return lang::Value(num::Number::From_int(value)); };
        const auto list = [&](std::vector<int> numbers) {
            std::vector<lang::Value> items;
            for (const int value : numbers) {
                items.push_back(number(value));
            }
            return lang::Value::Make_list(std::move(items));
        };
        Check("Two numbers", sample({number(1), number(2)}) == graph::Sample{1.0, 2.0});
        Check("Two lists", sample({list({1, 2, 3}), list({2, 4, 5})}) == graph::Sample{1.0, 2.0, 2.0, 4.0, 3.0, 5.0});
        Check("A number goes with each item", sample({list({1, 2}), number(0)}) == graph::Sample{1.0, 0.0, 2.0, 0.0});
        Check("Different lengths: nothing", sample({list({1, 2}), list({1, 2, 3})}).empty() && sample({list({}), list({})}).empty());
        const lang::Value with_i = lang::Value::Make_list({number(1), lang::Value(num::Complex(num::Number::From_int(0), num::Number::From_int(1)))});
        const graph::Sample complex = sample({list({1, 2}), with_i});
        Check("An item without a real value", complex.size() == 4 && graph::Has_curve_item(complex, 2, 0) && !graph::Has_curve_item(complex, 2, 1)
                                                  && !graph::Has_curve_item(complex, 2, 2) && graph::Curve_item_count(complex, 2) == 2);

        lang::Session session(1);
        session.Calculate("f(u) := u + t", dNumber::Precision{});
        session.Calculate("data = [0.5, 1]", dNumber::Precision{});
        graph::Plotter plotter;
        plotter.Set_input({{"(data, [-1, 0.5])"}, {"[t, 2*t], [0, t]", "0", "1"}, {"(1, f(0))", "0", "1"}, {"([1, 2], [1, 2, 3])"}},
                          session.Get_variables_snapshot(), graph::Graph_precision(10));
        const View view{0.0, 0.0, 0.01, 0.01}; // -1.5 to 1.5 on 300 pixels
        const Screen_area area{0.0, 0.0, 300.0, 300.0};
        const graph::Sample_range range = graph::Get_sample_range(view, area);
        for (int round = 0; round < 20; round++) {
            plotter.Request(range, &view, &area);
            Check("Done in time", plotter.Wait(TIMEOUT));
        }
        Check("Calculated once", plotter.Find_curve(0)->size() == 1 && plotter.Find_curve(0)->begin()->first == 0);
        Check("t inside a user function: a curve", plotter.Find_curve(2)->size() >= CURVE_END_POINTS);
        Check("Different lengths: no points", plotter.Find_curve(3)->size() == 1 && plotter.Find_curve(3)->begin()->second.empty());
        const std::vector<graph::Polyline> dots = graph::Get_curves(plotter, 0, range, view, area);
        Check("Two dots", dots.size() == 2 && dots[0].size() == 1 && dots[1].size() == 1 && Near(dots[0][0].x, 200.0)
                              && Near(dots[0][0].y, 250.0) && Near(dots[1][0].x, 250.0) && Near(dots[1][0].y, 100.0));
        const std::vector<graph::Polyline> lines = graph::Get_curves(plotter, 1, range, view, area);
        Check("Lists with t: a curve per item", lines.size() == 2 && lines[0].size() > 1 && lines[1].size() > 1);
        Check("Last point of the second curve: (2, 1)", Near(lines[1].back().x, 350.0) && Near(lines[1].back().y, 50.0));
        Check("(1, f(0)) moves with t", graph::Get_curves(plotter, 2, range, view, area)[0].size() > 1);

        lang::Console console;
        console.Submit("/graph [1, 2, 3], [2, 4, 5]", {});
        Check_text("Opened with points", console.Get_lines().back().text, "Opened a graph of [1, 2, 3], [2, 4, 5]");
        console.Submit("/graph x^2, x^3", {});
        Check_text("Meant as two functions", console.Get_lines().back().text, "For several functions use \";\": /graph x^2; x^3");
        console.Submit("/graph (x^2, x^3)", {});
        Check_text("With (): a curve", console.Get_lines().back().text, "Opened a graph of (x^2, x^3)");
        console.Submit("/graph3d x, y, 1", {});
        Check_text("3D too", console.Get_lines().back().text, "For several functions use \";\": /graph3d x^2 + y^2; x*y");
    }

    void Test_graph_command() {
        lang::Console console;
        console.Submit("/graph x^2;  Sin(x) ; ", {});
        Check_text("Opened", console.Get_lines().back().text, "Opened a graph of x^2, Sin(x)");
        Check_equal("One graph", console.Get_graphs().size(), std::size_t{1});
        const dGraph::Graph& graph = console.Get_graphs()[0];
        Check("Functions", graph.functions.size() == 2 && graph.functions[1].text == "Sin(x)" && graph.functions[1].color == 1);
        console.Submit("/graph x +", {});
        Check_text("Error", console.Get_lines().back().text, "   ^ The input ends too early, expected a number here");
        console.Submit("/graph", {});
        Check_text("Nothing: an empty graph", console.Get_lines().back().text, "Opened an empty graph");
        Check("Empty", console.Get_graphs().size() == 2 && console.Get_graphs()[1].functions.empty() && !console.Get_graphs()[1].three_d);
        console.Submit("/graph ;  ; ", {});
        Check("Only semicolons: empty too", console.Get_graphs().size() == 3 && console.Get_graphs()[2].functions.empty());
        Check("Not empty", !console.Is_empty());
        console.Remove_graph(2);
        console.Remove_graph(3);

        const int second = console.Add_graph({dGraph::Function{"x"}});
        Check("Ids", second == 4 && console.Find_graph(second) != nullptr && console.Find_graph(7) == nullptr);
        console.Remove_graph(1);
        Check("Removed", console.Get_graphs().size() == 1 && console.Get_graphs()[0].id == 4);
        // Relations (section 8.5): each side is checked, the error marked in the whole text
        console.Submit("/graph x^2 + y^2 = 4; y < x", {});
        Check_text("Relations", console.Get_lines().back().text, "Opened a graph of x^2 + y^2 = 4, y < x");
        console.Submit("/graph x^2 + y^2 = 4 +", {});
        Check_text("Relation error", console.Get_lines().back().text, "               ^ The input ends too early, expected a number here");
        Check_equal("Two graphs", console.Get_graphs().size(), std::size_t{2});
        console.Remove_graph(console.Get_graphs()[1].id);
        Check("Split", lang::Split_functions(" a; ;b ;") == std::vector<std::string>{"a", "b"});
    }

    void Test_graphs_in_files() {
        lang::Session_state state;
        dGraph::Graph graph;
        graph.functions = {dGraph::Function{"x^2", 3, false}, dGraph::Function{"Sin(x)", 1, true}};
        graph.view = View{1.5, -2.0, 0.125, 1e-6};
        graph.legend = false;
        state.graphs = {graph};
        std::vector<std::string> problems;
        const lang::Session_state loaded = lang::Session_from_json(lang::Session_to_json(state), problems);
        Check_equal("No problems", problems.size(), std::size_t{0});
        Check("Graph", loaded.graphs.size() == 1 && loaded.graphs[0].functions == graph.functions && loaded.graphs[0].view == graph.view
                       && !loaded.graphs[0].legend);
        Check("No graphs, no entry", !lang::Session_to_json(lang::Session_state{}).contains("graphs"));
        Check("Only curves save t", !lang::Session_to_json(state).contains("t_from"));
        lang::Session_state with_curve;
        dGraph::Graph curve_graph;
        curve_graph.functions = {dGraph::Function{"(Cos(t), t)", 2, true, "-Pi", "3"}};
        with_curve.graphs = {curve_graph};
        const lang::Session_state curve_loaded = lang::Session_from_json(lang::Session_to_json(with_curve), problems);
        Check("The t range of a curve", curve_loaded.graphs.size() == 1 && curve_loaded.graphs[0].functions == curve_graph.functions);
        // The area under a function: saved only when it is on
        dGraph::Graph area_graph;
        area_graph.functions = {dGraph::Function{"x^2", 0, true}, dGraph::Function{"x", 1, true}};
        area_graph.functions[0].area = true;
        area_graph.functions[0].area_from = "-a";
        area_graph.functions[0].area_to = "Pi";
        area_graph.functions[1].area_to = "5"; // Off: not saved
        lang::Session_state with_area;
        with_area.graphs = {area_graph};
        const std::string area_text = lang::Session_to_json(with_area);
        Check("Area saved", area_text.contains("\"area_from\": \"-a\"") && !area_text.contains("\"area_to\": \"5\""));
        const lang::Session_state area_loaded = lang::Session_from_json(area_text, problems);
        Check("Area back", area_loaded.graphs.size() == 1 && area_loaded.graphs[0].functions[0] == area_graph.functions[0]
                           && !area_loaded.graphs[0].functions[1].area);

        const std::string broken = R"({"program": "ExactCalculator", "kind": "session", "version": 1, "graphs": [
            {"functions": [{"text": "x", "color": 99}], "view": {"center_x": 0, "center_y": 0, "scale_x": -1, "scale_y": 1}},
            {"functions": 5}, 7]})";
        problems.clear();
        const lang::Session_state partly = lang::Session_from_json(broken, problems);
        Check_equal("Problems", problems.size(), std::size_t{3});
        Check("Usual view", partly.graphs.size() == 1 && partly.graphs[0].view == View{} && partly.graphs[0].functions[0].color == 7
                            && partly.graphs[0].functions[0].visible && partly.graphs[0].legend);

        // /save and /load bring them back, with new ids
        const std::filesystem::path folder = std::filesystem::temp_directory_path()
                                           / ("exact_calculator_graph_test_" + std::to_string(std::random_device{}()));
        lang::Console first;
        first.Set_sessions_folder(folder);
        first.Submit("/graph x^3", {});
        first.Find_graph(1)->view.center_x = 4.0;
        first.Find_graph(1)->legend = false;
        first.Submit("/save graphs", {});
        lang::Console second;
        second.Set_sessions_folder(folder);
        second.Add_graph({});
        second.Add_graph({});
        second.Submit("/load graphs", {});
        Check("Loaded", second.Get_graphs().size() == 1 && second.Get_graphs()[0].functions[0].text == "x^3"
                        && second.Get_graphs()[0].view.center_x == 4.0 && second.Get_graphs()[0].id == 3
                        && !second.Get_graphs()[0].legend);
        std::error_code ignored;
        std::filesystem::remove_all(folder, ignored);
    }

    // Sliders for the variables of the console (docs/PLAN.md, section 8.3)
    void Test_sliders() {
        // The number variables a graph uses: also inside user functions, but not their parameters, not the variables
        // of the graph, not names bound by Sum, not lists
        lang::Session session(1);
        for (const char* line : {"a = 2", "b = [1, 2]", "u = 7", "k = 3", "d = 4", "x = 100", "e = 1", "f(u) := d * u"}) {
            session.Calculate(line, dNumber::Precision{});
        }
        graph::Plotter plotter;
        plotter.Set_input(std::vector<std::string>{"a * x + b + f(x) + Sum(k=1, 3, k)", "x^2"}, session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Slider names", plotter.Get_slider_names() == std::vector<std::string>{"a", "d"});
        graph::Plotter_3d plotter_3d;
        plotter_3d.Set_input({{"a * x * y"}, {"(t, e, x)", "0", "1"}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Slider names in 3D", plotter_3d.Get_slider_names() == std::vector<std::string>{"a", "e", "x"});

        // Changing a variable keeps the old points until the new ones are there, so a dragged slider does not flicker
        graph::Plotter line;
        line.Set_input(std::vector<std::string>{"a * x"}, session.Get_variables_snapshot(), graph::Graph_precision(10));
        const graph::Sample_range range{-2, -4, 4}; // x = -1, -0.75, ..., 1
        line.Request(range);
        Check("Done in time", line.Wait(TIMEOUT));
        session.Calculate("a = 3", dNumber::Precision{});
        line.Set_input(std::vector<std::string>{"a * x"}, session.Get_variables_snapshot(), graph::Graph_precision(10));
        const graph::Sample* old = line.Find(0, -2, 4);
        Check("Old point until the new one is there", old != nullptr && (*old)[0] == 2.0);
        line.Request(graph::Sample_range{-2, 0, 4}); // Only the right half
        Check("Done in time", line.Wait(TIMEOUT));
        Check("New point", line.Find(0, -2, 4) != nullptr && (*line.Find(0, -2, 4))[0] == 3.0);
        Check("Old points gone when the new ones are done", line.Find(0, -2, -4) == nullptr);

        // The range of a new slider, and playing: from one end to the other in SLIDER_SECONDS, and back
        Check("Range", graph::Default_slider_range(2.0) == std::pair(-10.0, 10.0) && graph::Default_slider_range(-0.5) == std::pair(-10.0, 10.0)
                       && graph::Default_slider_range(100.0) == std::pair(-1000.0, 1000.0)
                       && graph::Default_slider_range(-37.0) == std::pair(-100.0, 100.0));
        const double second = 20.0 / graph::SLIDER_SECONDS; // Of the range -10 to 10
        const graph::Slider_motion up = graph::Animate_slider(0.0, 1, -10.0, 10.0, 1.0);
        Check("Up", Near(up.value, second) && up.direction == 1);
        const graph::Slider_motion top = graph::Animate_slider(9.0, 1, -10.0, 10.0, 1.0);
        Check("Back at the top", Near(top.value, 10.0 - (9.0 + second - 10.0)) && top.direction == -1);
        const graph::Slider_motion bottom = graph::Animate_slider(-9.0, -1, -10.0, 10.0, 1.0);
        Check("Back at the bottom", Near(bottom.value, -10.0 + (second - 1.0)) && bottom.direction == 1);
        Check("Outside: from the end", graph::Animate_slider(50.0, 1, -10.0, 10.0, 0.0).value == 10.0);
        Check("No range", graph::Animate_slider(3.0, 1, 5.0, 5.0, 1.0).value == 3.0);

        // The value of a slider in the console: like typing "a = 2.5"
        lang::Console console;
        console.Submit("a = 2", {});
        Check("Done in time", console.Wait(TIMEOUT));
        console.Submit("g(x) := x", {});
        Check("Done in time", console.Wait(TIMEOUT));
        console.Restore_state(console.Get_state(), {}, false); // Saved just now
        const lang::Value half = session.Calculate("5/2", dNumber::Precision{}).value;
        Check("Set", console.Set_variable("a", half) && console.Get_session().Get_variables().values.at("a").Get_number().To_double() == 2.5);
        Check("That is work", console.Has_unsaved_changes());
        Check("Not a function", !console.Set_variable("g", half) && console.Get_session().Get_variables().functions.contains("g"));
        Check("Only variables that are there", !console.Set_variable("nothing", half));

        // The ranges of the sliders are saved with the graph; changing them is no work (like the view)
        console.Submit("/graph a * x", {});
        dGraph::Graph* graph = console.Find_graph(console.Get_graphs().at(0).id);
        graph->sliders = {dGraph::Slider{"a", -1.0, 3.0}};
        lang::Session_state state;
        state.graphs = {*graph};
        std::vector<std::string> problems;
        const lang::Session_state loaded = lang::Session_from_json(lang::Session_to_json(state), problems);
        Check("Saved", problems.empty() && loaded.graphs.size() == 1 && loaded.graphs[0].sliders == graph->sliders);
        console.Restore_state(console.Get_state(), {}, false);
        console.Find_graph(console.Get_graphs().at(0).id)->sliders[0].to = 7.0;
        Check("A slider range is no work", !console.Has_unsaved_changes());
    }

    // Reads a PNG with stb_image: the pixels, or nothing
    std::vector<std::uint8_t> Read_png(const std::string& file, int& width, int& height) {
        int channels = 0;
        stbi_uc* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(file.data()), static_cast<int>(file.size()),
                                                &width, &height, &channels, 3);
        if (pixels == nullptr) {
            return {};
        }
        std::vector<std::uint8_t> result(pixels, pixels + static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3);
        stbi_image_free(pixels);
        return result;
    }

    void Test_png() {
        std::mt19937 random(7);
        const auto check_picture = [&](const std::string& name, int width, int height, const std::vector<std::uint8_t>& rgb) {
            const std::string file = util::Encode_png(width, height, rgb);
            int read_width = 0;
            int read_height = 0;
            const std::vector<std::uint8_t> read = Read_png(file, read_width, read_height);
            Check(name + ": read again", read_width == width && read_height == height && read == rgb);
            return file.size();
        };
        // One color: almost nothing
        const std::vector<std::uint8_t> flat(300 * 200 * 3, 40);
        const std::size_t flat_size = check_picture("One color", 300, 200, flat);
        Check("One color is small " + std::to_string(flat_size), flat_size < 2000);
        // Noise can not be compressed, but must stay right
        std::vector<std::uint8_t> noise(123 * 45 * 3);
        for (std::uint8_t& byte : noise) {
            byte = static_cast<std::uint8_t>(random());
        }
        check_picture("Noise", 123, 45, noise);
        // Like a graph: background, grid lines and a curve
        std::vector<std::uint8_t> drawing(640 * 480 * 3, 30);
        for (int y = 0; y < 480; y++) {
            for (int x = 0; x < 640; x++) {
                std::uint8_t* pixel = &drawing[(static_cast<std::size_t>(y) * 640 + static_cast<std::size_t>(x)) * 3];
                if (x % 64 == 0 || y % 48 == 0) {
                    pixel[0] = pixel[1] = pixel[2] = 70;
                }
                if (std::abs(y - static_cast<int>(240 + 200 * std::sin(x / 50.0))) < 2) {
                    pixel[0] = 230; pixel[1] = 120; pixel[2] = 40;
                }
            }
        }
        const std::size_t drawing_size = check_picture("Drawing", 640, 480, drawing);
        Check("Drawing is small " + std::to_string(drawing_size), drawing_size < drawing.size() / 20);
        check_picture("One pixel", 1, 1, {1, 2, 3});
        // Long runs: matches of the longest length and the farthest distance
        std::vector<std::uint8_t> stripes(2000 * 30 * 3);
        for (std::size_t i = 0; i < stripes.size(); i++) {
            stripes[i] = static_cast<std::uint8_t>((i / 7000) * 37 + (i % 3));
        }
        check_picture("Stripes", 2000, 30, stripes);

        Check_error("No pixels", "size from 1", [] { util::Encode_png(0, 5, {}); });
        Check_error("Wrong size", "do not fit", [] { util::Encode_png(2, 2, std::vector<std::uint8_t>(5)); });
    }

    // Only the functions in "shown" are visible
    std::vector<dGraph::Function> Shown(std::size_t count, std::vector<std::size_t> shown) {
        std::vector<dGraph::Function> functions(count);
        for (std::size_t i = 0; i < count; i++) {
            functions[i].visible = std::ranges::find(shown, i) != shown.end();
        }
        return functions;
    }

    void Test_markers() {
        lang::Session session(1);
        graph::Plotter plotter;
        plotter.Set_input({"x^2 - 4", "3*x - 1", "1/x", "Tan(x)", "[x - 1, x + 1]", "x", "Sqrt(x)", "x^2 - x", "Sin(x)", "1/x^2",
                           "Abs(x - 0.3)", "(Cos(t), Sin(t))"},
                          session.Get_variables_snapshot(), graph::Graph_precision(16));
        const View view{0.0, 0.0, 0.1, 0.1}; // -10 to 10 on 200 pixels
        const Screen_area area{0.0, 0.0, 200.0, 150.0};
        const graph::Sample_range range = graph::Get_sample_range(view, area);
        plotter.Request(range);
        Check("Done in time", plotter.Wait(TIMEOUT));
        const std::size_t count = 12;
        // Zeros and crossings, or only minima and maxima
        const auto find = [&](std::vector<std::size_t> shown, bool tops) {
            std::vector<graph::Marker> found;
            for (const graph::Marker& marker : graph::Find_markers(plotter, Shown(count, std::move(shown)), range, view, area)) {
                const bool top = marker.kind == graph::Marker_kind::MINIMUM || marker.kind == graph::Marker_kind::MAXIMUM;
                if (top == tops) {
                    found.push_back(marker);
                }
            }
            return found;
        };
        const auto markers = [&](std::vector<std::size_t> shown) { return find(std::move(shown), false); };
        const auto tops = [&](std::vector<std::size_t> shown) { return find(std::move(shown), true); };
        const auto value = [&](const graph::Marker& marker) {
            const std::optional<graph::Marker_value> found = graph::Get_marker_value(plotter, marker, range.level);
            Check("A value", found.has_value());
            return found->x + " | " + found->y;
        };

        const std::vector<graph::Marker> square = markers({0});
        Check_equal("x^2 - 4: two zeros", square.size(), std::size_t{2});
        Check("Zeros, no crossing", !square[0].other && !square[1].other);
        Check("At the right place", Near(square[0].point.x, 80.0) && Near(square[0].point.y, 75.0) && Near(square[1].point.x, 120.0));
        Check_text("Exact", value(square[0]), "x = -2 | y = 0");
        Check_text("Exact too", value(square[1]), "x = 2 | y = 0");

        const std::vector<graph::Marker> line = markers({1});
        Check_equal("3x - 1: one zero", line.size(), std::size_t{1});
        Check_text("A simple fraction is found exactly", value(line[0]), "x = 1/3 | y = 0");

        Check("1/x: a pole is no zero", markers({2}).empty());
        Check_equal("Tan: only its zeros, not its poles", markers({3}).size(), std::size_t{7});
        const std::vector<graph::Marker> list = markers({4});
        Check("A list: a zero of each item", list.size() == 2 && list[0].item == 1 && list[1].item == 0);
        Check("Sqrt(x) starts at 0: that is a zero", markers({6}).size() == 1);

        // Crossings: x^2 - 4 = x at (1 - Sqrt(17)) / 2 and (1 + Sqrt(17)) / 2
        std::vector<graph::Marker> crossings;
        for (const graph::Marker& marker : markers({0, 5})) {
            if (marker.other) {
                crossings.push_back(marker);
            }
        }
        Check_equal("Two crossings", crossings.size(), std::size_t{2});
        Check("Of these two", crossings[0].function == 0 && *crossings[0].other == 5);
        Check_text("Rounded", value(crossings[1]), "x \xE2\x89\x88 2.56155281281 | y \xE2\x89\x88 2.56155281281");
        Check_equal("Three zeros and two crossings", markers({0, 5}).size(), std::size_t{5});
        Check("Crossings have their kind", crossings[0].kind == graph::Marker_kind::CROSSING && square[0].kind == graph::Marker_kind::ZERO);

        // Minima and maxima
        const std::vector<graph::Marker> bottom = tops({0});
        Check("x^2 - 4: one minimum", bottom.size() == 1 && bottom[0].kind == graph::Marker_kind::MINIMUM);
        Check("Drawn at its place", Near(bottom[0].point.x, 100.0) && Near(bottom[0].point.y, 115.0));
        Check_text("Exact minimum", value(bottom[0]), "x = 0 | y = -4");
        const std::vector<graph::Marker> half = tops({7});
        Check_equal("x^2 - x: one minimum", half.size(), std::size_t{1});
        Check_text("Between two points: found on the derivative", value(half[0]), "x = 1/2 | y = -1/4");
        const std::vector<graph::Marker> sine = tops({8});
        std::size_t maxima = 0;
        for (const graph::Marker& marker : sine) {
            maxima += marker.kind == graph::Marker_kind::MAXIMUM ? 1 : 0;
        }
        Check("Sin: three minima and three maxima", sine.size() == 6 && maxima == 3);
        Check_text("A maximum of Sin", value(sine[3]), "x \xE2\x89\x88 1.57079632679 | y \xE2\x89\x88 1");
        Check("1/x^2: a pole is no maximum", tops({9}).empty());
        const std::vector<graph::Marker> kink = tops({10});
        Check_equal("Abs: a kink is a minimum", kink.size(), std::size_t{1});
        Check_text("No derivative there: rounded, then a simple fraction", value(kink[0]), "x = 3/10 | y = 0");
        Check("A curve (x(t), y(t)) has no markers", graph::Find_markers(plotter, Shown(count, {11}), range, view, area).empty());

        // The trace: y of every visible curve at the x of the mouse
        const std::vector<graph::Trace_point> trace = graph::Get_trace(plotter, Shown(count, {0, 2, 4}), range, 1.0);
        Check_equal("One point per curve", trace.size(), std::size_t{4});
        Check("x^2 - 4 at 1", trace[0].function == 0 && Near(trace[0].y, -3.0));
        Check("1/x at 1", trace[1].function == 2 && Near(trace[1].y, 1.0));
        Check("The list", trace[2].function == 4 && trace[2].item == 0 && Near(trace[2].y, 0.0) && trace[3].item == 1 && Near(trace[3].y, 2.0));
        Check("No value: no point", graph::Get_trace(plotter, Shown(count, {6}), range, -1.0).empty());
        Check("Not calculated: no point", graph::Get_trace(plotter, Shown(count, {0}), range, 1000.0).empty());
    }

    // Relations (docs/PLAN.md, section 8.5): implicit curves like x^2 + y^2 = 4, regions like y < x
    // Right-click in a graph (section 8.8): tangents, and marks calculated exactly in the console
    void Test_tangents() {
        const auto number = [](std::int64_t numerator, std::int64_t denominator) {
            return num::Number::From_fraction(num::Make_fraction(num::BigInt(numerator), num::BigInt(denominator)), {});
        };
        Check("Place: a short decimal", num::Compare(graph::Tangent_place(1.49999, 0.01), number(3, 2)) == 0);
        Check("Place: finer than a pixel", num::Compare(graph::Tangent_place(-0.123456, 0.003), number(-123, 1000)) == 0);
        Check("Place: big pixels", num::Compare(graph::Tangent_place(1234.5, 20.0), number(1230, 1)) == 0);

        const dNumber::Precision precision = graph::Graph_precision(16);
        Check_text("Line", graph::Line_text(number(3, 1), number(-9, 4), precision), "3*x - 2.25");
        Check_text("Line -x", graph::Line_text(number(-1, 1), number(1, 3), precision), "-x + 1/3");
        Check_text("Line without x", graph::Line_text(number(0, 1), number(-5, 2), precision), "-2.5");
        Check_text("Line 0", graph::Line_text(number(0, 1), number(0, 1), precision), "0");
        Check_text("Line without constant", graph::Line_text(number(1, 3), number(0, 1), precision), "1/3*x");

        lang::Session session(1);
        graph::Plotter plotter;
        plotter.Set_input({"x^2", "Sin(x)", "[x, 2*x]", "x^2 - 2", "Cos(x)", "x", "x^3 - x"}, session.Get_variables_snapshot(), precision);
        const View view{0.0, 0.0, 0.1, 0.1}; // -10 to 10 on 200 pixels
        const Screen_area area{0.0, 0.0, 200.0, 150.0};
        const graph::Sample_range range = graph::Get_sample_range(view, area);
        plotter.Request(range);
        Check("Done in time", plotter.Wait(TIMEOUT));

        const std::optional<graph::Tangent> square = graph::Get_tangent(plotter, 0, 0, number(3, 2));
        Check("Tangent of x^2", square.has_value() && square->exact);
        Check_text("Its line", square->line, "3*x - 2.25");
        Check_text("Its texts", square->x_text + " | " + square->y_text + " | " + square->slope_text, "x = 1.5 | y = 2.25 | slope = 3");
        Check_text("At the bottom", graph::Get_tangent(plotter, 0, 0, number(0, 1))->line, "0");
        Check_text("Sin at 0", graph::Get_tangent(plotter, 1, 0, number(0, 1))->line, "x");
        const std::optional<graph::Tangent> sine = graph::Get_tangent(plotter, 1, 0, number(1, 1));
        Check("Sin at 1: rounded", sine && !sine->exact && sine->y_text == "y \xE2\x89\x88 0.841470984808" && sine->line.starts_with("0.54030230586"));
        Check_text("An item of a list", graph::Get_tangent(plotter, 2, 1, number(1, 1))->line, "2*x");
        Check("No such item", !graph::Get_tangent(plotter, 2, 2, number(1, 1)) && !graph::Get_tangent(plotter, 9, 0, number(1, 1)));

        // The curve nearest to the mouse
        const std::vector<dGraph::Function> shown = Shown(7, {0, 5});
        const double at_two = graph::To_screen_x(view, area, 2.0);
        const auto nearest = [&](double y, double pixels) {
            return graph::Nearest_curve(plotter, shown, range, view, area, at_two, graph::To_screen_y(view, area, y), pixels);
        };
        Check("Near x^2", nearest(3.8, 5.0) && nearest(3.8, 5.0)->function == 0);
        Check("Near x", nearest(2.3, 5.0) && nearest(2.3, 5.0)->function == 5);
        Check("Too far", !nearest(3.0, 5.0));
        Check("An item", graph::Nearest_curve(plotter, Shown(7, {2}), range, view, area, at_two, graph::To_screen_y(view, area, 4.1), 5.0)->item == 1);

        // A mark as a calculation in the console, with all digits
        const auto marks = [&](std::vector<std::size_t> functions) { return graph::Find_markers(plotter, Shown(7, std::move(functions)), range, view, area); };
        const auto run = [&](const std::string& command) {
            lang::Console console;
            console.Submit(command, {});
            Check("Calculated in time", console.Wait(TIMEOUT));
            return console.Get_lines().back().text;
        };
        std::optional<std::string> zero;
        for (const graph::Marker& mark : marks({3})) {
            if (mark.kind == graph::Marker_kind::ZERO && mark.point.x > 100.0) {
                zero = graph::Marker_command(plotter, mark, range.level);
            }
        }
        Check("A zero of x^2 - 2", zero && zero->starts_with("Solve(x=1.") && zero->ends_with(", x^2 - 2)"));
        Check_text("Square root of 2", run(*zero), "\xE2\x89\x88 1.414213562\xE2\x80\xA6");
        std::optional<std::string> crossing;
        for (const graph::Marker& mark : marks({4, 5})) {
            if (mark.kind == graph::Marker_kind::CROSSING) {
                crossing = graph::Marker_command(plotter, mark, range.level);
            }
        }
        Check("A crossing", crossing && crossing->ends_with(", (Cos(x)) - (x))"));
        Check_text("Cos(x) = x", run(*crossing), "\xE2\x89\x88 0.7390851332\xE2\x80\xA6");
        std::optional<std::string> top;
        for (const graph::Marker& mark : marks({6})) {
            if (mark.kind == graph::Marker_kind::MINIMUM) {
                top = graph::Marker_command(plotter, mark, range.level);
            }
        }
        Check("A minimum", top && top->ends_with(", Derivative(x=x, x^3 - x))"));
        Check_text("At 1/Sqrt(3)", run(*top), "\xE2\x89\x88 0.5773502692\xE2\x80\xA6");
        std::vector<std::string> items;
        for (const graph::Marker& mark : marks({2})) {
            items.push_back(graph::Marker_command(plotter, mark, range.level));
        }
        Check("Items of a list", items.size() == 2 && items[0].ends_with(", ([x, 2*x])[0])") && items[1].ends_with(", ([x, 2*x])[1])"));
        Check_text("Their zero", run(items[1]), "= 0");
    }

    void Test_relations() {
        const std::optional<lang::Relation> circle = lang::Split_relation("x^2 + y^2 = 4");
        Check("Circle", circle && circle->kind == lang::Relation_kind::EQUAL && circle->left == "x^2 + y^2 " && circle->right == " 4"
                        && circle->right_start == 11 && !circle->Is_function_of_x());
        Check_text("Difference", circle->Difference(), "(x^2 + y^2 ) - ( 4)");
        const auto kind = [](std::string_view text) { return lang::Split_relation(text)->kind; };
        Check("Kinds", kind("y < x^2") == lang::Relation_kind::LESS && kind("y<=x") == lang::Relation_kind::LESS_EQUAL
                       && kind("y > x") == lang::Relation_kind::GREATER && kind("a >= b") == lang::Relation_kind::GREATER_EQUAL
                       && kind("x == 1") == lang::Relation_kind::EQUAL);
        Check("No relations", !lang::Split_relation("x^2") && !lang::Split_relation("Sum(k=1, 3, k) + x") && !lang::Split_relation("f(x) := x")
                              && !lang::Split_relation("0 < x < 1") && !lang::Split_relation("= 4") && !lang::Split_relation("x <")
                              && !lang::Split_relation("2x = 1") && !lang::Split_relation("(x, y = 1)"));
        Check("y = f(x) is a function", lang::Split_relation("y = x^2")->Is_function_of_x() && lang::Split_relation(" y  =  1")->Is_function_of_x());
        Check("Others are not", !lang::Split_relation("y = y^2 + x")->Is_function_of_x() && !lang::Split_relation("y < x")->Is_function_of_x()
                                && !lang::Split_relation("2*y = x")->Is_function_of_x());
        Check_text("Error on the left", lang::Relation_error("x^2 + = 4", *lang::Split_relation("x^2 + = 4")),
                   "x^2 + = 4\n      ^ The input ends too early, expected a number here");
        Check_text("Error on the right", lang::Relation_error("x = 4 +", *lang::Split_relation("x = 4 +")),
                   "x = 4 +\n       ^ The input ends too early, expected a number here");
        Check_text("No error", lang::Relation_error("x = y", *lang::Split_relation("x = y")), "");

        // A name that nothing defines: marked in the whole text, without the hint of parametric surfaces
        lang::Session names(1);
        names.Calculate("a = 2", dNumber::Precision{});
        const std::shared_ptr<const lang::Variables> known = names.Get_variables_snapshot();
        const auto relation_error = [&](const std::string& text, bool three_d) {
            return lang::Relation_error(text, *lang::Split_relation(text), three_d, known.get());
        };
        Check_text("Undefined on the right", relation_error("x^2 + y^2 = r^2", false), "x^2 + y^2 = r^2\n            ^ \"r\" is not defined");
        Check_text("Undefined on the left", relation_error("w*x < a + y", false), "w*x < a + y\n^ \"w\" is not defined");
        Check_text("z only in 3D", relation_error("x + z = 1", false), "x + z = 1\n    ^ \"z\" is not defined");
        Check_text("All defined", relation_error("x^2 + y^2 + z^2 = a*Pi + Sum(k=1, 3, k)", true), "");
        Check_text("Without variables: not checked", lang::Relation_error("q = x", *lang::Split_relation("q = x")), "");

        // In the plotter: functions of x and curves (x(t), y(t))
        graph::Plotter undefined;
        undefined.Set_input({"a*x + w", "(t, b*t)", "(a*t, Sin(t))", "Sum(k=1, 3, k*x)"}, known, graph::Graph_precision(10));
        Check_text("Function of x", undefined.Get_errors()[0], "a*x + w\n      ^ \"w\" is not defined");
        Check_text("Curve", undefined.Get_errors()[1], "(t, b*t)\n    ^ \"b\" is not defined");
        Check("Defined", undefined.Get_errors()[2].empty() && undefined.Get_errors()[3].empty());
        names.Calculate("w = 1", dNumber::Precision{});
        undefined.Set_input({"a*x + w", "(t, b*t)", "(a*t, Sin(t))", "Sum(k=1, 3, k*x)"}, names.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Defined later", undefined.Get_errors()[0].empty() && !undefined.Get_errors()[1].empty());

        // The lattice: cells of 6 to 12 pixels, here 0.25 wide (10 pixels)
        const View view{};
        const Screen_area area{0.0, 0.0, 800.0, 600.0};
        const graph::Grid_3d grid = graph::Get_relation_grid(view, area);
        Check("Lattice", grid.level == graph::Levels{-2, -2} && grid.first_x == -40 && grid.last_x == 40 && grid.first_y == -30 && grid.last_y == 30);
        Check("Nothing to see", graph::Get_relation_grid(view, Screen_area{0.0, 0.0, 0.0, 600.0}).Is_empty());

        lang::Session session(1);
        session.Calculate("y = 100", dNumber::Precision{}); // Not the y of the graph
        graph::Plotter_3d plotter;
        plotter.Set_input({{"(x^2 + y^2) - (4)"}, {"(y) - (x)"}, {"(1/x) - (0)"}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(16));
        plotter.Request(grid);
        Check("Done in time", plotter.Wait(TIMEOUT));
        const auto plane = [&](const graph::Point& point) {
            return graph::Point{graph::To_plane_x(view, area, point.x), graph::To_plane_y(view, area, point.y)};
        };
        const auto region_area = [&](const graph::Relation_picture& picture) {
            double sum = 0.0;
            for (const graph::Polyline& piece : picture.region) {
                for (std::size_t k = 0; k < piece.size(); k++) {
                    const graph::Point a = plane(piece[k]);
                    const graph::Point b = plane(piece[(k + 1) % piece.size()]);
                    sum += a.x * b.y - b.x * a.y;
                }
            }
            return std::fabs(sum) / 2.0;
        };
        const graph::Relation_picture on_circle = graph::Get_relation_picture(plotter, 0, lang::Relation_kind::EQUAL, grid, view, area);
        Check("Lines, no region", !on_circle.lines.empty() && on_circle.region.empty());
        Check("On the circle", std::ranges::all_of(on_circle.lines, [&](const auto& line) {
            return std::fabs(std::hypot(plane(line.first).x, plane(line.first).y) - 2.0) < 0.02
                && std::fabs(std::hypot(plane(line.second).x, plane(line.second).y) - 2.0) < 0.02;
        }));
        double length = 0.0;
        for (const auto& [from, to] : on_circle.lines) {
            length += std::hypot(plane(to).x - plane(from).x, plane(to).y - plane(from).y);
        }
        Check("All around", Near(length, 4.0 * std::numbers::pi, 0.05));
        const graph::Relation_picture disk = graph::Get_relation_picture(plotter, 0, lang::Relation_kind::LESS_EQUAL, grid, view, area);
        Check("Disk", Near(region_area(disk), 4.0 * std::numbers::pi, 0.1) && disk.lines.size() == on_circle.lines.size());
        const graph::Relation_picture outside = graph::Get_relation_picture(plotter, 0, lang::Relation_kind::GREATER, grid, view, area);
        Check("Outside the disk", Near(region_area(outside), 20.0 * 15.0 - 4.0 * std::numbers::pi, 0.1));
        const graph::Relation_picture below = graph::Get_relation_picture(plotter, 1, lang::Relation_kind::LESS, grid, view, area);
        Check("y < x: half of the area", Near(region_area(below), 20.0 * 15.0 / 2.0, 1e-6));
        // A pole where left - right changes its sign is no part of the curve: 1/(x - 0.1) = y has no line along
        // x = 0.1 (between points of the lattice), only the two branches of the hyperbola
        graph::Plotter_3d pole;
        pole.Set_input({{"(1/(x - 0.1)) - (y)"}, {"(Tan(x)) - (y)"}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(16));
        pole.Request(grid);
        Check("Done in time", pole.Wait(TIMEOUT));
        const graph::Relation_picture hyperbola = graph::Get_relation_picture(pole, 0, lang::Relation_kind::EQUAL, grid, view, area);
        Check("Hyperbola", !hyperbola.lines.empty());
        Check("No line along the pole", std::ranges::all_of(hyperbola.lines, [&](const auto& line) {
            const double x = (plane(line.first).x + plane(line.second).x) / 2.0;
            const double y = (plane(line.first).y + plane(line.second).y) / 2.0;
            return std::fabs((x - 0.1) * y - 1.0) < 0.5;
        }));
        const graph::Relation_picture tangent = graph::Get_relation_picture(pole, 1, lang::Relation_kind::EQUAL, grid, view, area);
        Check("No lines along the poles of Tan", !tangent.lines.empty() && std::ranges::all_of(tangent.lines, [&](const auto& line) {
            const double x = (plane(line.first).x + plane(line.second).x) / 2.0;
            const double y = (plane(line.first).y + plane(line.second).y) / 2.0;
            // Where |y| < 3 the curve is at least Pi/2 - Atan(3) = 0.32 away from a pole; a line along one is not
            const double to_pole = std::fabs(std::remainder(x - std::numbers::pi / 2.0, std::numbers::pi));
            return std::fabs(y) >= 3.0 || to_pole > 0.25;
        }));
        // The region still ends at the pole: 1/(x - 0.1) < y holds left of it (and above the branch on the right)
        const graph::Relation_picture left_of_pole = graph::Get_relation_picture(pole, 0, lang::Relation_kind::GREATER, grid, view, area);
        Check("Region with the pole", !left_of_pole.region.empty());

        // The same points give the same picture
        graph::Plotter_3d coarse;
        coarse.Set_input({{"(x^2 + y^2) - (4)"}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(16));
        coarse.Request(grid);
        Check("Done in time", coarse.Wait(TIMEOUT));
        Check("Same again", graph::Get_relation_picture(coarse, 0, lang::Relation_kind::EQUAL, grid, view, area).lines.size()
                                    == on_circle.lines.size());
    }

    // The area under a function (docs/PLAN.md, section 8.4): its integral in the background, and its shape
    void Test_areas() {
        lang::Session session(1);
        session.Calculate("a = 2", dNumber::Precision{});
        session.Calculate("b = 3", dNumber::Precision{});
        session.Calculate("x = 100", dNumber::Precision{}); // Not the x of the graph
        const dNumber::Precision precision{};
        const auto text = [&](const graph::Area_integral& integral) {
            return integral.Get_value() ? lang::Result_to_text(*integral.Get_value(), dNumber::Output_settings{}, precision) : "-";
        };
        graph::Area_integral parabola;
        parabola.Set_input({"x^2", "0", "1"}, session.Get_variables_snapshot(), precision);
        Check("Ends at once", parabola.Get_ends() == std::pair(0.0, 1.0));
        Check("Done in time", parabola.Wait(TIMEOUT));
        Check_text("Exact", text(parabola), "= 0.3333333333… (1/3)");
        Check_text("No error", parabola.Get_error(), "");

        graph::Area_integral line;
        line.Set_input({"a*x", "0", "b"}, session.Get_variables_snapshot(), precision);
        Check("Done in time", line.Wait(TIMEOUT));
        Check_text("With variables", text(line), "= 9");
        Check("Sliders of the ends, not of the function", line.Get_slider_names() == std::vector<std::string>{"b"});
        session.Calculate("c = 5", dNumber::Precision{});
        line.Set_input({"a*x", "0", "b"}, session.Get_variables_snapshot(), precision);
        Check("Another variable: kept", !line.Is_busy() && text(line) == "= 9");
        session.Calculate("a = 4", dNumber::Precision{});
        line.Set_input({"a*x", "0", "b"}, session.Get_variables_snapshot(), precision);
        Check("A used variable: again, the old value until the new one is there", text(line) == "= 9" && line.Get_error().empty());
        Check("Done in time", line.Wait(TIMEOUT));
        Check_text("New value", text(line), "= 18");
        line.Set_input({"a*x", "b", "0"}, session.Get_variables_snapshot(), precision);
        Check("Done in time", line.Wait(TIMEOUT));
        Check_text("Backwards", text(line), "= -18");
        Check("Ends backwards", line.Get_ends() == std::pair(3.0, 0.0));

        graph::Area_integral sine;
        sine.Set_input({"Sin(x)", "0", "Pi"}, session.Get_variables_snapshot(), precision);
        Check("Done in time", sine.Wait(TIMEOUT));
        Check_text("Numerical, rounded like the console", text(sine), "≈ 2");

        graph::Area_integral broken;
        broken.Set_input({"x", "1 +", "2"}, session.Get_variables_snapshot(), precision);
        Check_text("Parse error of an end", broken.Get_error(), "from: 1 +\n   ^ The input ends too early, expected a number here");
        Check("No ends then", !broken.Get_ends() && !broken.Is_busy());
        broken.Set_input({"x", "0", "[1, 2]"}, session.Get_variables_snapshot(), precision);
        Check_text("A list as an end", broken.Get_error(), "to must be a number, not a list");
        broken.Set_input({"x +", "0", "1"}, session.Get_variables_snapshot(), precision);
        Check("An error of the function is shown in the list, not here", broken.Get_error().empty() && !broken.Is_busy() && !broken.Get_value());
        broken.Set_input({"f(x) := x", "0", "1"}, session.Get_variables_snapshot(), precision);
        Check("A definition neither", broken.Get_error().empty() && !broken.Is_busy() && !broken.Get_value());
        line.Set_input({"a*x", "0", "c"}, session.Get_variables_snapshot(), precision);
        Check("Other ends: not the old value", !line.Get_value());
        Check("Done in time", line.Wait(TIMEOUT));
        broken.Set_input({"1/x", "-1", "1"}, session.Get_variables_snapshot(), precision);
        Check("Done in time", broken.Wait(TIMEOUT));
        Check("An integral that fails", broken.Get_error().starts_with("Integral: ") && !broken.Get_value());

        // A slow integral is stopped when the input changes, and when it is destroyed
        {
            graph::Area_integral slow;
            slow.Set_input({"Sum(k=1, 10^6, k) * x", "0", "1"}, session.Get_variables_snapshot(), precision);
            const auto start = std::chrono::steady_clock::now();
            slow.Set_input({"x", "0", "1"}, session.Get_variables_snapshot(), precision);
            Check("Done in time", slow.Wait(TIMEOUT));
            Check_text("The new one", text(slow), "= 0.5");
            slow.Set_input({"Sum(k=1, 10^6, k) * x", "0", "1"}, session.Get_variables_snapshot(), precision);
            Check("Cancelled quickly", std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
        }

        // The shape: between the line and y = 0 (at 50 pixels), cut at the ends; two triangles where it crosses
        using graph::Point;
        const std::vector<graph::Polyline> lines = {{Point{0, 40}, Point{10, 60}, Point{20, 30}}};
        const std::vector<graph::Polyline> pieces = graph::Get_area_shape(lines, 20.0, 2.0, 50.0); // The ends either way
        Check_equal("Pieces", pieces.size(), std::size_t{4});
        const auto same = [](const graph::Polyline& a, const graph::Polyline& b) {
            return a.size() == b.size() && std::ranges::equal(a, b, [](const Point& p, const Point& q) { return Near(p.x, q.x) && Near(p.y, q.y); });
        };
        Check("Cut at the start, crossing", same(pieces[0], {{2, 44}, {5, 50}, {2, 50}}) && same(pieces[1], {{5, 50}, {10, 60}, {10, 50}}));
        Check("Crossing on the way down", same(pieces[2], {{10, 60}, {40.0 / 3.0, 50}, {10, 50}}) && same(pieces[3], {{40.0 / 3.0, 50}, {20, 30}, {20, 50}}));
        Check("Nothing outside", graph::Get_area_shape(lines, 30.0, 40.0, 50.0).empty());
        const std::vector<graph::Polyline> above = graph::Get_area_shape({{Point{0, 10}, Point{10, 20}}}, 0.0, 10.0, 50.0);
        Check("One quad", above.size() == 1 && same(above[0], {{0, 10}, {10, 20}, {10, 50}, {0, 50}}));
    }

    // Undo and redo of the list of functions (graph::Function_history)
    void Test_function_history() {
        using Functions = std::vector<dGraph::Function>;
        graph::Function_history history;
        Functions functions{dGraph::Function{"x^2"}};
        history.Observe(functions, false);
        Check("Nothing to undo at first", !history.Can_undo() && !history.Can_redo() && !history.Undo(functions));
        // Typing: one step when the field is left
        functions[0].text = "x^";
        history.Observe(functions, true);
        functions[0].text = "x^3";
        history.Observe(functions, true);
        Check("Not while typing", !history.Can_undo());
        history.Observe(functions, false);
        Check("One step after typing", history.Can_undo());
        functions.push_back(dGraph::Function{"Sin(x)", 1});
        history.Observe(functions, false);
        functions[1].color = 4;
        history.Observe(functions, false);
        history.Observe(functions, false); // No change: no step
        functions = *history.Undo(functions);
        Check("Undo the color", functions.size() == 2 && functions[1].color == 1);
        history.Observe(functions, false);
        functions = *history.Undo(functions);
        Check("Undo the new function", functions.size() == 1 && functions[0].text == "x^3");
        functions = *history.Undo(functions);
        Check("Undo the typing", functions.size() == 1 && functions[0].text == "x^2" && !history.Can_undo());
        functions = *history.Redo(functions);
        functions = *history.Redo(functions);
        Check("Redo twice", functions.size() == 2 && functions[1].color == 1 && history.Can_redo());
        functions.erase(functions.begin());
        history.Observe(functions, false);
        Check("A new change ends redo", !history.Can_redo() && history.Can_undo());
        functions = *history.Undo(functions);
        Check("Undo the removal", functions.size() == 2 && functions[0].text == "x^3");
        // At most MAX_UNDO_STEPS
        graph::Function_history many;
        Functions list{dGraph::Function{"0"}};
        many.Observe(list, false);
        for (std::size_t i = 1; i <= graph::MAX_UNDO_STEPS + 20; i++) {
            list[0].text = std::to_string(i);
            many.Observe(list, false);
        }
        std::size_t steps = 0;
        while (const std::optional<Functions> before = many.Undo(list)) {
            list = *before;
            steps++;
        }
        Check_equal("Undo steps kept", steps, graph::MAX_UNDO_STEPS);
        Check_text("Oldest kept", list[0].text, "20");

        // A closed graph comes back with everything, with a new id
        lang::Console console;
        const int id = console.Add_graph({dGraph::Function{"x"}});
        dGraph::Graph closed = *console.Find_graph(id);
        closed.view.center_x = 7.0;
        closed.sliders.push_back(dGraph::Slider{"a", -1.0, 1.0});
        console.Remove_graph(id);
        const int back = console.Restore_graph(closed);
        const dGraph::Graph* restored = console.Find_graph(back);
        Check("Restored graph", back != id && restored != nullptr && restored->view.center_x == 7.0 && restored->sliders.size() == 1
                                    && restored->functions[0].text == "x");
    }
}

std::vector<Test> Get_graph_tests() {
    return {
        Make_test("Graphs: view, move and zoom", Test_view),
        Make_test("Graphs: keys", Test_keys),
        Make_test("Graphs: grid and labels", Test_grid),
        Make_test("Graphs: where points are calculated", Test_samples),
        Make_test("Graphs: points in the background", Test_plotter),
        Make_test("Graphs: curves, title, picture name", Test_curves),
        Make_test("Graphs: zeros, crossings, minima, maxima and the trace", Test_markers),
        Make_test("Graphs: curves (x(t), y(t))", Test_parameter_curves),
        Make_test("Graphs: /graph", Test_graph_command),
        Make_test("Graphs: saved with the session", Test_graphs_in_files),
        Make_test("Graphs: PNG files", Test_png),
        Make_test("Graphs: sliders", Test_sliders),
        Make_test("Graphs: areas and their integrals", Test_areas),
        Make_test("Graphs: relations, implicit curves and regions", Test_relations),
        Make_test("Graphs: undo of the functions, closed graphs back", Test_function_history),
        Make_test("Graphs: points from lists", Test_point_lists),
        Make_test("Graphs: tangents, marks in the console", Test_tangents),
    };
}
