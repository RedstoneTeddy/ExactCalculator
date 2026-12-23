#include "test_tools.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include "../graph/plotter_3d.hpp"
#include "../graph/scene_3d.hpp"
#include "../graph/view_3d.hpp"
#include "../language/commands.hpp"
#include "../language/console.hpp"
#include "../language/highlight.hpp"
#include "../language/language_error.hpp"
#include "../language/session.hpp"
#include "../language/session_file.hpp"

// Tests for 3D graphs (docs/PLAN.md, section 8.1): /graph3d, surfaces z = f(x, y) and curves (x(t), y(t), z(t)),
// saving them, the points in the background, the view and the scene that the tab draws

// "Library-private" functions
namespace {

    // The error of a graph function as it is shown, or "(no error)"
    std::string Graph_error(const std::string& text, bool three_d) {
        try {
            lang::Parse_graph_function(text, three_d);
        } catch (const lang::Language_error& e) {
            return lang::Mark_in_input(text, e.Get_span(), e.what());
        }
        return "(no error)";
    }

    void Test_parse() {
        const auto parts = lang::Split_point(" (Cos(t), Sin(t), t/5) ");
        Check("Three parts", parts && parts->size() == 3 && (*parts)[0].text == "Cos(t)" && (*parts)[2].text == " t/5"
                             && (*parts)[2].start == 17);
        Check("Two parts", lang::Split_point("(a, [1, 2])")->size() == 2);
        Check("No point", !lang::Split_point("x^2 - y^2") && !lang::Split_point("(a, b) + (c, d)") && !lang::Split_point("(x)"));
        Check("Still a 2D curve", lang::Split_curve("(Cos(t), Sin(t))").has_value() && !lang::Split_curve("(a, b, c)").has_value());

        const lang::Graph_trees surface = lang::Parse_graph_function("x^2 - y^2", true);
        Check("Surface", surface.z && !surface.x && !surface.y && !surface.Is_curve() && !surface.Is_space_curve());
        const lang::Graph_trees curve = lang::Parse_graph_function("(Cos(t), Sin(t), t/5)", true);
        Check("Space curve", curve.x && curve.y && curve.z && curve.Is_space_curve());
        const lang::Graph_trees flat = lang::Parse_graph_function("(Cos(t), Sin(t))");
        Check("2D curve", flat.x && flat.y && !flat.z && flat.Is_curve() && !flat.Is_space_curve());

        Check_text("Two parts in 3D", Graph_error("(Cos(t), Sin(t))", true),
                   "(Cos(t), Sin(t))\n^^^^^^^^^^^^^^^^ A curve in 3D needs three parts: (x(t), y(t), z(t))");
        Check_text("Three parts in 2D", Graph_error("(Cos(t), Sin(t), t)", false),
                   "(Cos(t), Sin(t), t)\n^^^^^^^^^^^^^^^^^^^ A curve needs two parts: (x(t), y(t)). For a curve in 3D use /graph3d");
        Check_text("Error in a part", Graph_error("(t, t +, 1)", true), "(t, t +, 1)\n       ^ The input ends too early, expected a number here");
        Check("Definition", lang::Parse_graph_function("f(x, y) := x", true).Has_definition());
        Check("Graph commands", lang::Is_graph_command("/graph") && lang::Is_graph_command("/graph3d") && lang::Is_graph_command("/GRAPH3")
                                && !lang::Is_graph_command("/graphs") && !lang::Is_graph_command("/save"));
    }

    void Test_command() {
        lang::Console console;
        console.Submit("/graph3d x^2 - y^2; (Cos(t), Sin(t), t/5)", {});
        Check_text("Opened", console.Get_lines().back().text, "Opened a 3D graph of x^2 - y^2, (Cos(t), Sin(t), t/5)");
        Check("A 3D graph", console.Get_graphs().size() == 1 && console.Get_graphs()[0].three_d
                            && console.Get_graphs()[0].functions.size() == 2 && console.Get_graphs()[0].functions[1].color == 1);
        console.Submit("/graph3 Sin(x)*Cos(y)", {});
        Check("Other name", console.Get_graphs().size() == 2 && console.Get_graphs()[1].three_d);
        console.Submit("/graph x^2", {});
        Check("2D stays 2D", console.Get_graphs().size() == 3 && !console.Get_graphs()[2].three_d);

        console.Submit("/graph3d (t, t)", {});
        Check_text("Two parts", console.Get_lines().back().text, "^^^^^^ A curve in 3D needs three parts: (x(t), y(t), z(t))");
        console.Submit("/graph3d", {});
        Check_text("Nothing", console.Get_lines().back().text,
                   "Write functions of x and y, like /graph3d x^2 - y^2; Sin(x)*Cos(y), or curves like (Cos(t), Sin(t), t/5)");
        console.Submit("/graph3d f(x, y) := x", {});
        Check_text("Definition", console.Get_lines().back().text, "f(x, y) := x: define functions first, then draw them: /graph3d f(x, y)");
        Check_equal("No new graph", console.Get_graphs().size(), std::size_t{3});

        // Moving around is no work, also in 3D
        lang::Console moved;
        moved.Submit("/graph3d x*y", {});
        moved.Restore_state(moved.Get_state(), {}, false); // As if just loaded: nothing unsaved
        dGraph::Graph* graph = moved.Find_graph(moved.Get_graphs().at(0).id);
        Check("Restored as 3D", graph->three_d);
        graph->view_3d.yaw += 1.0;
        graph->view_3d.range = 50.0;
        Check("View is no work", !moved.Has_unsaved_changes());
        graph->z_to = "3";
        Check("z range is work", moved.Has_unsaved_changes());
    }

    void Test_highlight() {
        const lang::Variables none;
        const std::vector<lang::Highlight> parts = lang::Get_highlights("/graph3d x^2", none, std::nullopt);
        Check("Colored like a calculation", std::ranges::any_of(parts, [](const lang::Highlight& part) {
            return part.kind == lang::Highlight_kind::NUMBER;
        }));
    }

    constexpr auto TIMEOUT = std::chrono::seconds(20); // Only reached when something is broken
    const graph::Screen_area AREA{10.0, 20.0, 800.0, 600.0};

    bool Near(double a, double b, double tolerance = 1e-9) {
        return std::fabs(a - b) <= tolerance;
    }

    void Test_view() {
        using dGraph::View_3d;
        using graph::Vec3;
        const View_3d view{};
        const graph::Box_3d box = graph::Get_box(view, -2.0, 6.0);
        Check("Box", box.x_min == -5.0 && box.x_max == 5.0 && box.y_min == -5.0 && box.z_max == 6.0);
        const Vec3 scaled = graph::To_scaled(box, Vec3{5.0, -5.0, 2.0});
        Check("Scaled", scaled.x == 1.0 && scaled.y == -1.0 && Near(scaled.z, 0.0));
        Check("Top of the box", Near(graph::To_scaled(box, Vec3{0.0, 0.0, 6.0}).z, graph::BOX_HALF_HEIGHT));

        // The middle in the middle; seen from the front without turning, x goes right and z up
        const View_3d front{0.0, 0.0, 5.0, 0.0, 0.0, 1.0};
        const graph::Projected middle = graph::Project(front, AREA, Vec3{});
        Check("Middle", middle.x == 410.0 && middle.y == 320.0);
        const double scale = graph::Pixels_per_unit(front, AREA);
        Check("Box fits", Near(scale, 600.0 / 3.4));
        const graph::Projected right = graph::Project(front, AREA, Vec3{1.0, 0.0, 0.0});
        const graph::Projected up = graph::Project(front, AREA, Vec3{0.0, 0.0, 0.5});
        const graph::Projected back = graph::Project(front, AREA, Vec3{0.0, 1.0, 0.0});
        Check("x right", Near(right.x, 410.0 + scale) && Near(right.y, 320.0));
        Check("z up", Near(up.y, 320.0 - 0.5 * scale) && Near(up.x, 410.0));
        Check("y away", Near(back.x, 410.0) && Near(back.y, 320.0) && back.depth < middle.depth);
        // From above, the back is higher on the screen, and high points are nearer
        const View_3d above{0.0, 0.0, 5.0, 0.0, 0.5, 1.0};
        Check("Seen from above", graph::Project(above, AREA, Vec3{0.0, 1.0, 0.0}).y < 320.0
                                 && graph::Project(above, AREA, Vec3{0.0, 0.0, 0.5}).depth > 0.0);
        // The viewer direction gives the depth
        const Vec3 direction = graph::Viewer_direction(view);
        const Vec3 point{0.3, -0.7, 0.2};
        Check("Depth along the viewer", Near(graph::Project(view, AREA, point).depth, point.x * direction.x + point.y * direction.y + point.z * direction.z));

        // Turning: the pitch stays within 90°, the yaw within ±180°
        const View_3d turned = graph::Turn_3d(view, 100.0, -50.0);
        Check("Turned", Near(turned.yaw, view.yaw - 0.8) && Near(turned.pitch, view.pitch - 0.4) && turned.range == view.range);
        Check("Pitch stops", graph::Turn_3d(view, 0.0, 10000.0).pitch == dGraph::MAX_PITCH_3D
                             && graph::Turn_3d(view, 0.0, -10000.0).pitch == -dGraph::MAX_PITCH_3D);
        Check("Yaw wraps", std::fabs(graph::Turn_3d(view, 100000.0, 0.0).yaw) <= std::numbers::pi);

        // Moving: the point of the x-y plane under the mouse moves with it
        const graph::Box_3d flat = graph::Get_box(view, -1.0, 1.0);
        const Vec3 world{1.0, 2.0, 0.0};
        const graph::Projected before = graph::Project(view, AREA, graph::To_scaled(flat, world));
        const View_3d moved = graph::Move_3d(view, AREA, 30.0, -20.0);
        const graph::Projected after = graph::Project(moved, AREA, graph::To_scaled(graph::Get_box(moved, -1.0, 1.0), world));
        Check("Moves with the mouse", Near(after.x - before.x, 30.0, 1e-6) && Near(after.y - before.y, -20.0, 1e-6));
        Check("Moving keeps the rest", moved.yaw == view.yaw && moved.range == view.range && moved.zoom == view.zoom);
        const View_3d side = graph::Move_3d(front, AREA, 0.0, 10.0);
        Check("From the side still finite", std::isfinite(side.center_x) && std::isfinite(side.center_y));

        // Zooming
        Check("More area", graph::Zoom_area_3d(view, 2.0).range == 10.0 && graph::Zoom_area_3d(view, 2.0).zoom == 1.0);
        Check("Area limit", graph::Zoom_area_3d(view, 1e30).range == dGraph::MAX_RANGE_3D);
        Check("Bigger picture", graph::Zoom_picture_3d(view, 2.0).zoom == 2.0 && graph::Zoom_picture_3d(view, 2.0).range == 5.0);
        Check("Picture limit", graph::Zoom_picture_3d(view, 1e9).zoom == dGraph::MAX_ZOOM_3D);
    }

    void Test_grid() {
        using dGraph::View_3d;
        for (const double range : {5.0, 1.0, 0.001, 123.0, 1e8}) {
            const graph::Grid_3d grid = graph::Get_grid_3d(View_3d{3.0, -2.0, range});
            const double step = std::ldexp(1.0, grid.level);
            const double cells = 2.0 * range / step;
            Check("48 to 96 cells", cells >= 48.0 && cells < 96.0);
            Check("Covers the area", static_cast<double>(grid.first_x) * step <= 3.0 - range && static_cast<double>(grid.last_x) * step >= 3.0 + range
                                     && static_cast<double>(grid.first_y) * step <= -2.0 - range
                                     && static_cast<double>(grid.last_y) * step >= -2.0 + range);
        }
        // Moving keeps the points
        const graph::Grid_3d grid = graph::Get_grid_3d(View_3d{});
        const graph::Grid_3d moved = graph::Get_grid_3d(View_3d{1.0, 0.0});
        Check("Same level", moved.level == grid.level && moved.first_x > grid.first_x && moved.first_y == grid.first_y);
        Check("Empty", graph::Get_grid_3d(View_3d{1e300, 0.0}).Is_empty() && graph::Get_grid_3d(View_3d{0.0, 0.0, 0.0}).Is_empty());

        Check("Coarseness", graph::Coarseness(0, 0) == 16 && graph::Coarseness(32, -16) == 16 && graph::Coarseness(8, 16) == 8
                            && graph::Coarseness(2, 6) == 2 && graph::Coarseness(3, 16) == 1 && graph::Coarseness(-4, 4) == 4);
    }

    void Test_z_range() {
        // A smooth surface keeps all of it
        std::vector<double> paraboloid;
        for (int i = -20; i <= 20; i++) {
            for (int j = -20; j <= 20; j++) {
                paraboloid.push_back(i * i + j * j);
            }
        }
        const auto [low, high] = graph::Auto_z_range(paraboloid);
        Check("Paraboloid", low == 0.0 && high == 800.0);
        // A pole is cut off
        std::vector<double> pole(1000, 0.0);
        for (std::size_t i = 0; i < pole.size(); i++) {
            pole[i] = static_cast<double>(i) / 1000.0;
        }
        pole.push_back(1e12);
        pole.push_back(std::nan(""));
        const auto [pole_low, pole_high] = graph::Auto_z_range(pole);
        Check("Pole cut off", pole_low == 0.0 && pole_high < 3.0);
        Check("Nothing", graph::Auto_z_range({}) == std::pair(-1.0, 1.0));
        Check("Constant", graph::Auto_z_range({4.0, 4.0, 4.0}) == std::pair(3.0, 5.0));
    }

    void Test_clipping() {
        using graph::Vec3;
        const graph::Box_3d box{-1.0, 1.0, -1.0, 1.0, -1.0, 1.0};
        const std::vector<Vec3> inside = {{0, 0, 0}, {0.5, 0, 0}, {0.5, 0.5, 0}};
        Check("Inside stays", graph::Clip_to_box(inside, box).size() == 3);
        Check("Outside goes", graph::Clip_to_box({{2, 2, 0}, {3, 2, 0}, {3, 3, 0}}, box).empty());
        // A square from z = 0 to z = 4 along x: half of it is in the box
        const std::vector<Vec3> clipped = graph::Clip_to_box({{-0.5, 0, 0}, {0.5, 0, 4}, {0.5, 0.5, 4}, {-0.5, 0.5, 0}}, box);
        Check("Cut at the top", clipped.size() == 4 && std::ranges::all_of(clipped, [](const Vec3& p) { return p.z <= 1.0 && p.x <= -0.25 + 1e-12; })
                                && std::ranges::count_if(clipped, [](const Vec3& p) { return p.z == 1.0; }) == 2);

        const auto line = graph::Clip_line_to_box(Vec3{-3, 0, 0}, Vec3{3, 0, 0}, box);
        Check("Line through", line && line->first.x == -1.0 && line->second.x == 1.0);
        Check("Line outside", !graph::Clip_line_to_box(Vec3{-3, 2, 0}, Vec3{3, 2, 0}, box));
        const auto half = graph::Clip_line_to_box(Vec3{0, 0, 0}, Vec3{0, 0, 2}, box);
        Check("Line half", half && half->first.z == 0.0 && half->second.z == 1.0);
    }

    // The z value of a surface at (i, j), or -12345 while it is not calculated, NaN for a hole
    double Z_at(const graph::Plotter_3d& plotter, std::size_t function, const graph::Grid_3d& grid, std::int64_t i, std::int64_t j) {
        const graph::Sample* sample = plotter.Find(function, grid.level, i, j);
        if (sample == nullptr) {
            return -12345.0;
        }
        return sample->empty() ? std::nan("") : (*sample)[0];
    }

    void Test_plotter() {
        lang::Session session(1);
        session.Calculate("a = 2", dNumber::Precision{});
        session.Calculate("x = 100", dNumber::Precision{});
        session.Calculate("f(u, v) := u - v", dNumber::Precision{});
        const std::vector<graph::Function_input> inputs = {
            {"a * x * y"}, {"1/x"}, {"Sqrt(x + y)"}, {""}, {"x +"}, {"f(x, y) := x"}, {"(t, 2*t, t^2)", "0", "1"}, {"(t, t)"}, {"f(x, y)"}, {"x"}};
        graph::Plotter_3d plotter;
        plotter.Set_input(inputs, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        const std::vector<std::string>& errors = plotter.Get_errors();
        for (const std::size_t k : {0, 3, 6, 8}) {
            Check_text("No error", errors[k], "");
        }
        Check_text("Parse error", errors[4], "x +\n   ^ The input ends too early, expected a number here");
        Check_text("No definitions", errors[5], "f(x, y) := x\n        ^^ Define functions in the console, then draw them here: f(x, y)");
        Check_text("Two parts", errors[7], "(t, t)\n^^^^^^ A curve in 3D needs three parts: (x(t), y(t), z(t))");
        Check("Kinds", plotter.Is_surface(0) && !plotter.Is_curve(0) && plotter.Is_curve(6) && !plotter.Is_surface(6) && !plotter.Is_surface(3));
        Check("Automatic z", !plotter.Get_z_from() && !plotter.Get_z_to() && plotter.Get_z_error().empty());

        const graph::Grid_3d grid{-2, -4, 4, -4, 4}; // x and y = -1, -0.75, ..., 1
        plotter.Request(grid);
        Check("Done in time", plotter.Wait(TIMEOUT));
        Check("a * x * y", Z_at(plotter, 0, grid, 4, 4) == 2.0 && Z_at(plotter, 0, grid, -4, 2) == -1.0);
        Check("A hole at 1/0", std::isnan(Z_at(plotter, 1, grid, 0, 3)) && Z_at(plotter, 1, grid, 4, 0) == 1.0);
        Check("No root below 0", std::isnan(Z_at(plotter, 2, grid, -4, -4)) && Z_at(plotter, 2, grid, 2, 2) == 1.0);
        Check("User function", Z_at(plotter, 8, grid, 4, -4) == 2.0);
        Check("The x of the graph, not of the console", Z_at(plotter, 9, grid, 4, 0) == 1.0);
        Check("Nothing for errors", plotter.Find(4, grid.level, 0, 0) == nullptr && plotter.Find(3, grid.level, 0, 0) == nullptr);
        Check("All done", plotter.Get_done_step(0, grid) == 1 && !plotter.Get_done_step(6, grid));
        Check("Coarse only", plotter.Get_done_step(0, graph::Grid_3d{-2, -4, 4, -4, 15}) == 16);

        const std::map<std::int64_t, graph::Sample>* curve = plotter.Find_curve(6);
        Check("Curve", curve != nullptr && curve->size() == static_cast<std::size_t>(graph::CURVE_END / graph::CURVE_START_STEP + 1));
        Check("Curve ends", curve->at(0) == (graph::Sample{0.0, 0.0, 0.0}) && curve->at(graph::CURVE_END) == (graph::Sample{1.0, 2.0, 1.0}));
        Check("No curve for a surface", plotter.Find_curve(0) == nullptr);
        // With a box, pieces that are long in it get more points: none in a big box, some in a small one
        const graph::Box_3d big_box{-1.0, 1.0, -1.0, 2.0, 0.0, 1.0};
        plotter.Request(grid, &big_box);
        Check("Done in time", plotter.Wait(TIMEOUT));
        Check("Smooth enough", plotter.Find_curve(6)->size() == static_cast<std::size_t>(graph::CURVE_END / graph::CURVE_START_STEP + 1));
        const graph::Box_3d small_box{0.0, 0.01, 0.0, 0.02, 0.0, 0.001};
        plotter.Request(grid, &small_box);
        Check("Done in time", plotter.Wait(TIMEOUT));
        Check("Refined", plotter.Find_curve(6)->size() > static_cast<std::size_t>(graph::CURVE_END / graph::CURVE_START_STEP + 1));

        // A new value that nothing uses keeps the points, a used one starts over
        const std::uint64_t version = plotter.Get_version();
        session.Calculate("b = 5", dNumber::Precision{});
        plotter.Set_input(inputs, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Kept", plotter.Get_version() == version && Z_at(plotter, 0, grid, 4, 4) == 2.0);
        session.Calculate("x = 7", dNumber::Precision{});
        plotter.Set_input(inputs, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("x of the console is not used", plotter.Get_version() == version);
        session.Calculate("a = 3", dNumber::Precision{});
        plotter.Set_input(inputs, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Started over", plotter.Get_version() != version && plotter.Find(0, grid.level, 4, 4) == nullptr);
        plotter.Request(grid);
        Check("Done in time", plotter.Wait(TIMEOUT));
        Check("New value", Z_at(plotter, 0, grid, 4, 4) == 3.0);

        // The z range: with values of the console, never starting over
        const std::uint64_t z_version = plotter.Get_version();
        plotter.Set_input(inputs, "-a", "b + 1", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("z range", plotter.Get_z_from() == -3.0 && plotter.Get_z_to() == 6.0 && plotter.Get_z_error().empty());
        session.Calculate("b = 9", dNumber::Precision{});
        plotter.Set_input(inputs, "-a", "b + 1", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("z range follows", plotter.Get_z_to() == 10.0 && plotter.Get_version() == z_version);
        plotter.Set_input(inputs, "", "2", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("One end", !plotter.Get_z_from() && plotter.Get_z_to() == 2.0);
        plotter.Set_input(inputs, "5", "1", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check_text("Wrong way", plotter.Get_z_error(), "z from must be smaller than z to");
        Check("No range then", !plotter.Get_z_from() && !plotter.Get_z_to());
        plotter.Set_input(inputs, "1 +", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check_text("z parse error", plotter.Get_z_error(), "z from: 1 +\n   ^ The input ends too early, expected a number here");
        plotter.Set_input(inputs, "", "[1, 2]", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check_text("z list", plotter.Get_z_error(), "z to must be a number, not a list");
        Check("Never started over", plotter.Get_version() == z_version);

        // Random() is the same at the same point
        graph::Plotter_3d random_plotter;
        random_plotter.Set_input({{"Random()"}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        random_plotter.Request(grid);
        Check("Done in time", random_plotter.Wait(TIMEOUT));
        const double first = Z_at(random_plotter, 0, grid, 1, 2);
        random_plotter.Set_input({{"Random() "}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        random_plotter.Request(grid);
        Check("Done in time", random_plotter.Wait(TIMEOUT));
        Check("Same random point", Z_at(random_plotter, 0, grid, 1, 2) == first && Z_at(random_plotter, 0, grid, 2, 1) != first);

        // A slow surface can be stopped
        graph::Plotter_3d slow;
        slow.Set_input({{"Sum(k=1, 10^6, k)"}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        slow.Request(graph::Get_grid_3d(dGraph::View_3d{}));
        const auto start = std::chrono::steady_clock::now();
        slow.Set_input({{"x"}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Cancelled quickly", std::chrono::steady_clock::now() - start < std::chrono::seconds(2) && !slow.Is_busy());
    }

    // A plotter that has calculated these functions on the grid of the view
    void Calculate_all(graph::Plotter_3d& plotter, const std::vector<graph::Function_input>& inputs, const dGraph::View_3d& view,
                       const std::string& z_from = "", const std::string& z_to = "") {
        lang::Session session(1);
        plotter.Set_input(inputs, z_from, z_to, session.Get_variables_snapshot(), graph::Graph_precision(16));
        plotter.Request(graph::Get_grid_3d(view));
        Check("Done in time", plotter.Wait(TIMEOUT));
    }

    void Test_scene() {
        const dGraph::View_3d view{}; // x and y from -5 to 5: the lattice fits exactly, 80 x 80 cells
        const graph::Grid_3d grid = graph::Get_grid_3d(view);
        Check("Lattice", grid.level == -3 && grid.first_x == -40 && grid.last_x == 40 && grid.first_y == -40 && grid.last_y == 40);

        // The z range: automatic, or from the fields
        graph::Plotter_3d plane;
        Calculate_all(plane, {{"x + y"}}, view);
        graph::Box_3d box = graph::Get_scene_box(plane, 1, grid, view);
        Check("Automatic z", box.z_min == -10.0 && box.z_max == 10.0 && box.x_min == -5.0 && box.y_max == 5.0);
        Calculate_all(plane, {{"x + y"}}, view, "0", "");
        Check("z from a field", graph::Get_scene_box(plane, 1, grid, view).z_min == 0.0 && graph::Get_scene_box(plane, 1, grid, view).z_max == 10.0);
        Calculate_all(plane, {{"x + y"}}, view, "", "-20");
        box = graph::Get_scene_box(plane, 1, grid, view);
        Check("Below all values", box.z_min == -40.0 && box.z_max == -20.0);
        Calculate_all(plane, {{"x + y"}}, view, "", "");

        // The scene: two triangles per cell, from back to front, with grid lines
        const std::vector<graph::Scene_item> scene = graph::Build_scene(plane, 1, grid, view, AREA, graph::Get_scene_box(plane, 1, grid, view));
        Check_equal("Triangles", scene.size(), std::size_t{2 * 80 * 80});
        Check("Back to front", std::ranges::is_sorted(scene, {}, &graph::Scene_item::depth));
        Check("Shaded", std::ranges::all_of(scene, [](const graph::Scene_item& item) { return item.shade >= 0.35 && item.shade <= 1.0; }));
        const std::size_t with_lines = static_cast<std::size_t>(std::ranges::count_if(scene, [](const graph::Scene_item& item) {
            return !item.grid_lines.empty();
        }));
        Check("Grid on every 4th line", with_lines > 0 && with_lines < scene.size() / 2);

        // The mouse on the surface gives the point there
        const graph::Box_3d plane_box = graph::Get_scene_box(plane, 1, grid, view);
        const graph::Projected mouse = graph::Project(view, AREA, graph::To_scaled(plane_box, graph::Vec3{1.0, 2.0, 3.0}));
        const std::optional<graph::Scene_hit> hit = graph::Find_hit(scene, mouse.x, mouse.y, 5.0);
        Check("Hit", hit && hit->function == 0 && Near(hit->point.x, 1.0, 1e-6) && Near(hit->point.y, 2.0, 1e-6) && Near(hit->point.z, 3.0, 1e-6));
        Check("Nothing outside", !graph::Find_hit(scene, AREA.left + 1.0, AREA.top + 1.0, 5.0));

        // A surface higher up is in front, seen from above. Parts outside the box are cut off.
        graph::Plotter_3d two;
        Calculate_all(two, {{"0"}, {"1"}, {""}, {"y^2 + 1.5"}}, view, "-2", "2"); // The last one is off the line of sight
        const graph::Box_3d two_box = graph::Get_scene_box(two, 4, grid, view);
        const std::vector<graph::Scene_item> two_scene = graph::Build_scene(two, 4, grid, view, AREA, two_box);
        const graph::Projected middle = graph::Project(view, AREA, graph::To_scaled(two_box, graph::Vec3{0.0, 0.0, 1.0}));
        const std::optional<graph::Scene_hit> top = graph::Find_hit(two_scene, middle.x, middle.y, 5.0);
        Check("Front-most", top && top->function == 1 && Near(top->point.z, 1.0, 1e-9));
        Check("Cut at the box", std::ranges::all_of(two_scene, [](const graph::Scene_item& item) {
            return std::ranges::all_of(item.world, [](const graph::Vec3& point) { return point.z <= 2.0 + 1e-12; });
        }));

        // Holes where there is no value
        graph::Plotter_3d holes;
        Calculate_all(holes, {{"Sqrt(x)"}}, view);
        const std::vector<graph::Scene_item> half = graph::Build_scene(holes, 1, grid, view, AREA, graph::Get_scene_box(holes, 1, grid, view));
        Check_equal("Only where x >= 0", half.size(), std::size_t{2 * 40 * 80});

        // A curve: its pieces, and the mouse near it
        graph::Plotter_3d curve;
        Calculate_all(curve, {{"(t, 0, t)", "-1", "1"}}, view);
        const graph::Box_3d curve_box = graph::Get_scene_box(curve, 1, grid, view);
        Check("z of the curve", Near(curve_box.z_min, -1.0) && Near(curve_box.z_max, 1.0));
        const std::vector<graph::Scene_item> lines = graph::Build_scene(curve, 1, grid, view, AREA, curve_box);
        Check("Pieces", lines.size() == static_cast<std::size_t>(graph::CURVE_END / graph::CURVE_START_STEP)
                        && lines[0].kind == graph::Scene_kind::LINE);
        const graph::Projected on_curve = graph::Project(view, AREA, graph::To_scaled(curve_box, graph::Vec3{0.5, 0.0, 0.5}));
        const std::optional<graph::Scene_hit> near = graph::Find_hit(lines, on_curve.x + 2.0, on_curve.y, 5.0);
        Check("Near the curve", near && Near(near->point.x, near->point.z, 1e-9) && std::fabs(near->point.x - 0.5) < 0.1); // 2 pixels are about 0.06 in x
        Check("Too far", !graph::Find_hit(lines, on_curve.x + 30.0, on_curve.y, 5.0));
    }

    void Test_box() {
        const graph::Box_3d box{-5.0, 5.0, -5.0, 5.0, 0.0, 100.0};
        const graph::Box_picture picture = graph::Get_box_picture(dGraph::View_3d{}, AREA, box, 5.0);
        const auto edges = [](const std::vector<graph::Box_line>& lines) {
            return std::ranges::count_if(lines, [](const graph::Box_line& line) { return line.edge; });
        };
        Check("12 edges, 3 in front", edges(picture.back) + edges(picture.front) == 12 && edges(picture.front) == 3);
        Check("Grid on the back walls", picture.back.size() > 9 && picture.front.size() == 3);
        for (const char* name : {"x", "y", "z"}) {
            Check("Axis name", std::ranges::count_if(picture.labels, [&](const graph::Box_label& label) { return label.name && label.text == name; }) == 1);
        }
        Check("Numbers", std::ranges::any_of(picture.labels, [](const graph::Box_label& label) { return label.text == "100"; })
                         && std::ranges::any_of(picture.labels, [](const graph::Box_label& label) { return label.text == "-4"; }));
        // The z numbers are on the left, x and y below the middle
        for (const graph::Box_label& label : picture.labels) {
            Check("Away from the box", std::fabs(std::hypot(label.away.x, label.away.y) - 1.0) < 1e-9);
        }
    }

    void Test_files() {
        dGraph::Graph graph;
        graph.three_d = true;
        graph.functions = {dGraph::Function{"x*y", 2, true}, dGraph::Function{"(t, t^2, 1)", 4, false, "-1", "Pi"}};
        graph.view_3d = dGraph::View_3d{1.5, -2.0, 0.25, 2.0, -0.5, 1.75};
        graph.z_from = "-a";
        graph.z_to = "3";
        graph.legend = false;
        lang::Session_state state;
        state.graphs = {graph, dGraph::Graph{}};
        std::vector<std::string> problems;
        const std::string text = lang::Session_to_json(state);
        Check("Kind", text.contains("\"kind\": \"3d\""));
        const lang::Session_state loaded = lang::Session_from_json(text, problems);
        Check_equal("No problems", problems.size(), std::size_t{0});
        Check("Two graphs", loaded.graphs.size() == 2);
        const dGraph::Graph& back = loaded.graphs[0];
        Check("Back", back.three_d && back.functions == graph.functions && back.view_3d == graph.view_3d && back.z_from == "-a"
                      && back.z_to == "3" && !back.legend);
        Check("2D", !loaded.graphs[1].three_d);

        const std::string broken = R"({"program": "ExactCalculator", "kind": "session", "version": 1, "graphs": [
            {"kind": "3d", "functions": [{"text": "x"}], "view": {"center_x": 0, "center_y": 0, "range": -1, "yaw": 0, "pitch": 0, "zoom": 1}},
            {"kind": "4d", "functions": []},
            {"functions": [{"text": "x"}]}]})";
        problems.clear();
        const lang::Session_state partly = lang::Session_from_json(broken, problems);
        Check_equal("Problems: the 3D view, the 4D graph, no 2D view", problems.size(), std::size_t{3});
        Check("Usual view", partly.graphs.size() == 2 && partly.graphs[0].three_d && partly.graphs[0].view_3d == dGraph::View_3d{}
                            && !partly.graphs[1].three_d);

        // /save and /load
        const std::filesystem::path folder = std::filesystem::temp_directory_path()
                                           / ("exact_calculator_graph_3d_test_" + std::to_string(std::random_device{}()));
        lang::Console first;
        first.Set_sessions_folder(folder);
        first.Submit("/graph3d x - y", {});
        first.Find_graph(1)->view_3d.pitch = 1.0;
        first.Find_graph(1)->z_from = "-2";
        first.Submit("/save graphs", {});
        lang::Console second;
        second.Set_sessions_folder(folder);
        second.Submit("/load graphs", {});
        Check("Loaded", second.Get_graphs().size() == 1 && second.Get_graphs()[0].three_d && second.Get_graphs()[0].view_3d.pitch == 1.0
                        && second.Get_graphs()[0].z_from == "-2");
        std::error_code ignored;
        std::filesystem::remove_all(folder, ignored);
    }
}

std::vector<Test> Get_graph_3d_tests() {
    return {
        Make_test("3D graphs: functions and curves", Test_parse),
        Make_test("3D graphs: /graph3d", Test_command),
        Make_test("3D graphs: highlighting", Test_highlight),
        Make_test("3D graphs: saved with the session", Test_files),
        Make_test("3D graphs: view", Test_view),
        Make_test("3D graphs: grid", Test_grid),
        Make_test("3D graphs: z range", Test_z_range),
        Make_test("3D graphs: clipping", Test_clipping),
        Make_test("3D graphs: points", Test_plotter),
        Make_test("3D graphs: scene", Test_scene),
        Make_test("3D graphs: box", Test_box),
    };
}
