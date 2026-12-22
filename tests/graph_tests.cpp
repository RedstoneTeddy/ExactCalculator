#include "test_tools.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "../graph/curves.hpp"
#include "../graph/graph_view.hpp"
#include "../graph/plotter.hpp"
#include "../graph/markers.hpp"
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
        // A changed value that they use starts over: live from the console
        session.Calculate("a = 3", dNumber::Precision{});
        plotter.Set_input({"a * x^2", "1/x", "Sqrt(x)", "[x, -x]", "f(x)", "", "x +", "g(x) := x"}, session.Get_variables_snapshot(),
                          graph::Graph_precision(10));
        Check("Started over", plotter.Find(0, range.level, 0) == nullptr);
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
        Check("Started over", plotter.Find_curve(2)->empty());

        lang::Console console;
        console.Submit("/graph x^2; (Cos(t), Sin(t))", {});
        Check_text("Opened with a curve", console.Get_lines().back().text, "Opened a graph of x^2, (Cos(t), Sin(t))");
        console.Submit("/graph (t, t +)", {});
        Check_text("Error in a curve", console.Get_lines().back().text, "       ^ The input ends too early, expected a number here");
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
        Check_text("Nothing", console.Get_lines().back().text, "Write the functions of x, like /graph x^2; Sin(x), or curves like (Cos(t), Sin(t))");
        Check_equal("Still one", console.Get_graphs().size(), std::size_t{1});
        Check("Not empty", !console.Is_empty());

        const int second = console.Add_graph({dGraph::Function{"x"}});
        Check("Ids", second == 2 && console.Find_graph(second) != nullptr && console.Find_graph(7) == nullptr);
        console.Remove_graph(1);
        Check("Removed", console.Get_graphs().size() == 1 && console.Get_graphs()[0].id == 2);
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
}

std::vector<Test> Get_graph_tests() {
    return {
        Make_test("Graphs: view, move and zoom", Test_view),
        Make_test("Graphs: grid and labels", Test_grid),
        Make_test("Graphs: where points are calculated", Test_samples),
        Make_test("Graphs: points in the background", Test_plotter),
        Make_test("Graphs: curves, title, picture name", Test_curves),
        Make_test("Graphs: zeros, crossings, minima, maxima and the trace", Test_markers),
        Make_test("Graphs: curves (x(t), y(t))", Test_parameter_curves),
        Make_test("Graphs: /graph", Test_graph_command),
        Make_test("Graphs: saved with the session", Test_graphs_in_files),
        Make_test("Graphs: PNG files", Test_png),
    };
}
