#include "test_tools.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <random>
#include <ranges>
#include <string>
#include <thread>
#include <vector>

#include "../graph/implicit_3d.hpp"
#include "../graph/plotter_3d.hpp"
#include "../graph/scene_3d.hpp"
#include "../graph/scene_mesh.hpp"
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
        console.Submit("/graph3d f(x, y) := x", {});
        Check_text("Definition", console.Get_lines().back().text, "f(x, y) := x: define functions first, then draw them: /graph3d f(x, y)");
        Check_equal("No new graph", console.Get_graphs().size(), std::size_t{3});
        console.Submit("/graph3", {});
        Check_text("Nothing: an empty graph", console.Get_lines().back().text, "Opened an empty 3D graph");
        Check("Empty", console.Get_graphs().size() == 4 && console.Get_graphs()[3].functions.empty() && console.Get_graphs()[3].three_d);
        console.Remove_graph(console.Get_graphs()[3].id);

        // Moving around is no work, also in 3D
        lang::Console moved;
        moved.Submit("/graph3d x*y", {});
        moved.Restore_state(moved.Get_state(), {}, false); // As if just loaded: nothing unsaved
        dGraph::Graph* graph = moved.Find_graph(moved.Get_graphs().at(0).id);
        Check("Restored as 3D", graph->three_d);
        graph->view_3d.yaw += 1.0;
        graph->view_3d.range_x = 50.0;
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

    // W A S D turn, Q E zoom, the arrows move, Shift + Up / Down moves z (docs/PLAN.md, section 8.2)
    void Test_keys() {
        using dGraph::View_3d;
        const View_3d view{1.0, 2.0, 4.0, 2.0, 0.7, 0.5, 1.0};
        graph::Key_motion keys;
        Check("Nothing held", graph::Apply_keys_3d(view, keys, 0.1) == view);

        keys.turn = 1; // D: like dragging to the right
        const View_3d turned = graph::Apply_keys_3d(view, keys, 0.1);
        Check("D", turned.yaw < view.yaw && turned.yaw > view.yaw - 1.0 && turned.pitch == view.pitch);
        Check("Like dragging right", (graph::Turn_3d(view, 10.0, 0.0).yaw < view.yaw) == (turned.yaw < view.yaw));
        keys = graph::Key_motion{};
        keys.tilt = 1; // W: more from above, never beyond straight above
        Check("W", graph::Apply_keys_3d(view, keys, 0.1).pitch > view.pitch);
        View_3d top = view;
        for (int frame = 0; frame < 100; frame++) {
            top = graph::Apply_keys_3d(top, keys, 0.1);
        }
        Check("Straight above at most", top.pitch == dGraph::MAX_PITCH_3D);

        keys = graph::Key_motion{};
        keys.zoom = 1; // E: less of the x-y area
        const View_3d closer = graph::Apply_keys_3d(view, keys, 0.1);
        Check("E", Near(closer.range_x, 4.0 * std::pow(0.5, 0.1)) && Near(closer.range_y, 2.0 * std::pow(0.5, 0.1)));
        keys = graph::Key_motion{};
        keys.picture = 1; // Shift + E: a bigger picture
        const View_3d bigger = graph::Apply_keys_3d(view, keys, 0.1);
        Check("Shift + E", bigger.zoom > 1.0 && bigger.range_x == view.range_x && bigger.range_y == view.range_y);

        // The arrows move along the axes, however the graph is turned: Right and Left along x, Up and Down along y,
        // by half the area per second
        keys = graph::Key_motion{};
        keys.right = 1;
        const View_3d right = graph::Apply_keys_3d(view, keys, 0.1);
        Check("Right: along x", Near(right.center_x, 1.0 + 0.1 * 4.0) && right.center_y == 2.0 && right.yaw == view.yaw);
        keys.right = -1;
        Check("Left", Near(graph::Apply_keys_3d(view, keys, 0.1).center_x, 1.0 - 0.1 * 4.0));
        keys = graph::Key_motion{};
        keys.forward = 1;
        const View_3d up = graph::Apply_keys_3d(view, keys, 0.1);
        Check("Up: along y", up.center_x == 1.0 && Near(up.center_y, 2.0 + 0.1 * 2.0));
        keys.forward = -1;
        Check("Down", Near(graph::Apply_keys_3d(view, keys, 0.1).center_y, 2.0 - 0.1 * 2.0));
        keys = graph::Key_motion{};
        keys.right = 1;
        Check("A long frame counts as 0.1 s", graph::Apply_keys_3d(view, keys, 3.0) == right);

        // Shift + Up / Down: the z range moves by half its height per second, written into the fields
        const auto [low, high] = graph::Lift_z_range(-1.0, 1.0, 1, 0.1);
        Check("Lifted", Near(low, -0.9) && Near(high, 1.1));
        const auto [long_low, long_high] = graph::Lift_z_range(-1.0, 1.0, -1, 3.0);
        Check("Long frame", Near(long_low, -1.1) && Near(long_high, 0.9));
        Check_text("Field text", graph::Range_end_text(3.14159265, 20.0), "3.142");
        Check_text("Field zero", graph::Range_end_text(-0.0001, 20.0), "0");
        Check_text("Field big", graph::Range_end_text(-123456789.0, 1e9), "-1.235e8");
        Check_text("Field small", graph::Range_end_text(0.5, 1e-6), "0.5");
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
        const View_3d front{0.0, 0.0, 5.0, 5.0, 0.0, 0.0, 1.0};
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
        const View_3d above{0.0, 0.0, 5.0, 5.0, 0.0, 0.5, 1.0};
        Check("Seen from above", graph::Project(above, AREA, Vec3{0.0, 1.0, 0.0}).y < 320.0
                                 && graph::Project(above, AREA, Vec3{0.0, 0.0, 0.5}).depth > 0.0);
        // The viewer direction gives the depth
        const Vec3 direction = graph::Viewer_direction(view);
        const Vec3 point{0.3, -0.7, 0.2};
        Check("Depth along the viewer", Near(graph::Project(view, AREA, point).depth, point.x * direction.x + point.y * direction.y + point.z * direction.z));

        // Turning: the pitch stays within 90°, the yaw within ±180°
        const View_3d turned = graph::Turn_3d(view, 100.0, -50.0);
        Check("Turned", Near(turned.yaw, view.yaw - 0.8) && Near(turned.pitch, view.pitch - 0.4) && turned.range_x == view.range_x);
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
        Check("Moving keeps the rest", moved.yaw == view.yaw && moved.range_x == view.range_x && moved.zoom == view.zoom);
        // Also when x and y show different lengths
        const View_3d long_x{0.0, 0.0, 40.0, 2.0, 0.3, 0.8, 1.0};
        const graph::Projected long_before = graph::Project(long_x, AREA, graph::To_scaled(graph::Get_box(long_x, -1.0, 1.0), world));
        const View_3d long_moved = graph::Move_3d(long_x, AREA, 30.0, -20.0);
        const graph::Projected long_after = graph::Project(long_moved, AREA, graph::To_scaled(graph::Get_box(long_moved, -1.0, 1.0), world));
        Check("Moves with the mouse, long x", Near(long_after.x - long_before.x, 30.0, 1e-6) && Near(long_after.y - long_before.y, -20.0, 1e-6));
        const View_3d side = graph::Move_3d(front, AREA, 0.0, 10.0);
        Check("From the side still finite", std::isfinite(side.center_x) && std::isfinite(side.center_y));

        // Zooming
        Check("More area", graph::Zoom_area_3d(long_x, 2.0).range_x == 80.0 && graph::Zoom_area_3d(long_x, 2.0).range_y == 4.0
                           && graph::Zoom_area_3d(view, 2.0).zoom == 1.0);
        Check("Area limit", graph::Zoom_area_3d(view, 1e30).range_x == dGraph::MAX_RANGE_3D);
        Check("Bigger picture", graph::Zoom_picture_3d(view, 2.0).zoom == 2.0 && graph::Zoom_picture_3d(view, 2.0).range_x == 5.0);

        // The fields x from / to and y from / to
        const View_3d x_set = graph::With_x_range(view, -2.0, 10.0);
        Check("x range", x_set.center_x == 4.0 && x_set.range_x == 6.0 && x_set.center_y == view.center_y && x_set.range_y == view.range_y);
        const View_3d y_set = graph::With_y_range(view, 1.0, 2.0);
        Check("y range", y_set.center_y == 1.5 && y_set.range_y == 0.5 && y_set.center_x == view.center_x && y_set.range_x == view.range_x);
        const graph::Box_3d set_box = graph::Get_box(graph::With_y_range(x_set, 1.0, 2.0), 0.0, 1.0);
        Check("Box of the fields", set_box.x_min == -2.0 && set_box.x_max == 10.0 && set_box.y_min == 1.0 && set_box.y_max == 2.0);
        Check("Tiny range", graph::With_x_range(view, 1.0, 1.0 + 1e-15).range_x == dGraph::MIN_RANGE_3D);
        Check("Picture limit", graph::Zoom_picture_3d(view, 1e9).zoom == dGraph::MAX_ZOOM_3D);
    }

    void Test_grid() {
        using dGraph::View_3d;
        for (const double range : {5.0, 1.0, 0.001, 123.0, 1e8}) {
            const graph::Grid_3d grid = graph::Get_grid_3d(View_3d{3.0, -2.0, range, range});
            const double step = std::ldexp(1.0, grid.level.x);
            const double cells = 2.0 * range / step;
            Check("48 to 96 cells", cells >= 48.0 && cells < 96.0);
            Check("Covers the area", static_cast<double>(grid.first_x) * step <= 3.0 - range && static_cast<double>(grid.last_x) * step >= 3.0 + range
                                     && static_cast<double>(grid.first_y) * step <= -2.0 - range
                                     && static_cast<double>(grid.last_y) * step >= -2.0 + range);
        }
        // x and y can be of different lengths: each gets its own step
        const graph::Grid_3d uneven = graph::Get_grid_3d(View_3d{0.0, 0.0, 100.0, 0.5});
        const double cells_x = static_cast<double>(uneven.last_x - uneven.first_x);
        const double cells_y = static_cast<double>(uneven.last_y - uneven.first_y);
        Check("Steps of each axis", uneven.level.x > uneven.level.y && cells_x >= 48.0 && cells_x <= 98.0 && cells_y >= 48.0 && cells_y <= 98.0);
        // Moving keeps the points
        const graph::Grid_3d grid = graph::Get_grid_3d(View_3d{});
        const graph::Grid_3d moved = graph::Get_grid_3d(View_3d{1.0, 0.0});
        Check("Same level", moved.level == grid.level && moved.first_x > grid.first_x && moved.first_y == grid.first_y);
        Check("Empty", graph::Get_grid_3d(View_3d{1e300, 0.0}).Is_empty() && graph::Get_grid_3d(View_3d{0.0, 0.0, 0.0}).Is_empty()
                         && graph::Get_grid_3d(View_3d{0.0, 0.0, 1.0, 0.0}).Is_empty());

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

        const graph::Grid_3d grid{{-2, -2}, -4, 4, -4, 4}; // x and y = -1, -0.75, ..., 1
        plotter.Request(grid);
        Check("Done in time", plotter.Wait(TIMEOUT));
        Check("a * x * y", Z_at(plotter, 0, grid, 4, 4) == 2.0 && Z_at(plotter, 0, grid, -4, 2) == -1.0);
        Check("A hole at 1/0", std::isnan(Z_at(plotter, 1, grid, 0, 3)) && Z_at(plotter, 1, grid, 4, 0) == 1.0);
        Check("No root below 0", std::isnan(Z_at(plotter, 2, grid, -4, -4)) && Z_at(plotter, 2, grid, 2, 2) == 1.0);
        Check("User function", Z_at(plotter, 8, grid, 4, -4) == 2.0);
        Check("The x of the graph, not of the console", Z_at(plotter, 9, grid, 4, 0) == 1.0);
        Check("Nothing for errors", plotter.Find(4, grid.level, 0, 0) == nullptr && plotter.Find(3, grid.level, 0, 0) == nullptr);
        Check("All done", plotter.Get_done_step(0, grid) == 1 && !plotter.Get_done_step(6, grid));
        Check("Coarse only", plotter.Get_done_step(0, graph::Grid_3d{{-2, -2}, -4, 4, -4, 15}) == 16);
        // Other steps for x and y: x = 0, 1, 2 and y = -1, -0.75, ..., 1
        const graph::Grid_3d uneven{{0, -2}, 0, 2, -4, 4};
        plotter.Request(uneven);
        Check("Done in time", plotter.Wait(TIMEOUT));
        Check("Steps of each axis", Z_at(plotter, 0, uneven, 2, 4) == 4.0 && Z_at(plotter, 0, uneven, 1, -2) == -1.0
                                    && Z_at(plotter, 0, grid, 4, 4) == 2.0);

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
        Check("Started over: the old points until the new ones are there", plotter.Get_version() != version && Z_at(plotter, 0, grid, 4, 4) == 2.0);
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

        // Fewer functions while the thread still works on the old ones: what it finished of them is dropped, and the
        // new list is calculated from the start (the old points must not be filed under the new functions)
        graph::Plotter_3d shrinking;
        shrinking.Set_input({{"Sum(k=1, 300, k) * 0 + x"}, {"(t, t, t)", "0", "1"}, {"Sum(k=1, 300, k) * 0 + y"}}, "", "",
                            session.Get_variables_snapshot(), graph::Graph_precision(10));
        shrinking.Request(grid);
        std::this_thread::sleep_for(std::chrono::milliseconds(100)); // Some points are done, not taken yet
        Check("Still working", shrinking.Is_busy());
        shrinking.Set_input({{"y"}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        shrinking.Request(grid);
        Check("Done in time", shrinking.Wait(TIMEOUT));
        Check("Only the new function", Z_at(shrinking, 0, grid, 2, 4) == 1.0 && !shrinking.Is_curve(0) && shrinking.Find_curve(1) == nullptr);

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
        Check("Lattice", grid.level == graph::Levels{-3, -3} && grid.first_x == -40 && grid.last_x == 40 && grid.first_y == -40 && grid.last_y == 40);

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

        // The scene: two triangles per cell, with grid lines
        const std::vector<graph::Scene_item> scene = graph::Build_scene(plane, 1, grid, view, AREA, graph::Get_scene_box(plane, 1, grid, view));
        Check_equal("Triangles", scene.size(), std::size_t{2 * 80 * 80});
        Check("Shaded", std::ranges::all_of(scene, [](const graph::Scene_item& item) { return item.shade >= 0.35 && item.shade <= 1.0; }));
        const std::size_t with_lines = static_cast<std::size_t>(std::ranges::count_if(scene, [](const graph::Scene_item& item) {
            return !item.grid_lines.empty();
        }));
        Check("Grid on every 4th line", with_lines > 0 && with_lines < scene.size() / 2);

        // While the view moves, a big scene uses every 2nd or 4th line of the lattice: a quarter of the triangles or less,
        // with the same grid lines
        const std::vector<graph::Scene_item> moving = graph::Build_scene(plane, 1, grid, view, AREA, graph::Get_scene_box(plane, 1, grid, view), 2);
        Check_equal("Coarse while moving", moving.size(), std::size_t{2 * 40 * 40});
        Check("Same grid", std::ranges::count_if(moving, [](const graph::Scene_item& item) { return !item.grid_lines.empty(); }) > 0);
        Check_equal("Small scene: every line", graph::Step_while_moving(12'800), 1);
        Check_equal("6 surfaces: every 2nd line", graph::Step_while_moving(76'800), 2);
        Check_equal("Very big: every 4th line", graph::Step_while_moving(400'000), 4);
        Check_equal("Never coarser than the coarse points", graph::Step_while_moving(100'000'000), graph::COARSEST_STEP_3D);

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

        // Surfaces may cross, so the mouse finds the nearest piece at its place, whatever the order of the scene
        graph::Scene_item near_piece;
        near_piece.function = 0;
        near_piece.points = {{0.0, 0.0, 1.0}, {10.0, 0.0, 1.0}, {0.0, 10.0, -1.0}};
        near_piece.world = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
        graph::Scene_item far_piece = near_piece;
        far_piece.function = 1;
        far_piece.points = {{0.0, 0.0, -1.0}, {10.0, 0.0, -1.0}, {0.0, 10.0, 1.0}};
        const std::vector<graph::Scene_item> crossing = {near_piece, far_piece};
        Check("Nearest at the top", graph::Find_hit(crossing, 2.0, 1.0, 5.0)->function == 0);
        Check("Nearest at the bottom", graph::Find_hit(crossing, 1.0, 8.0, 5.0)->function == 1);

        // A curve that stays at one place: one dot, so it can be seen
        graph::Plotter_3d dot;
        Calculate_all(dot, {{"(1, 2, 0.5)", "0", "1"}}, view, "-1", "1");
        const graph::Box_3d dot_box = graph::Get_scene_box(dot, 1, grid, view);
        const std::vector<graph::Scene_item> dots = graph::Build_scene(dot, 1, grid, view, AREA, dot_box);
        const graph::Projected dot_place = graph::Project(view, AREA, graph::To_scaled(dot_box, graph::Vec3{1.0, 2.0, 0.5}));
        Check("One dot", dots.size() == 1 && dots[0].kind == graph::Scene_kind::DOT && dots[0].points.size() == 1
                         && Near(dots[0].points[0].x, dot_place.x) && Near(dots[0].points[0].y, dot_place.y));
        const std::optional<graph::Scene_hit> on_dot = graph::Find_hit(dots, dot_place.x + 3.0, dot_place.y, 5.0);
        Check("Mouse on the dot", on_dot && on_dot->point.x == 1.0 && on_dot->point.y == 2.0 && on_dot->point.z == 0.5);
        Check("Away from the dot", !graph::Find_hit(dots, dot_place.x + 30.0, dot_place.y, 5.0));
        Calculate_all(dot, {{"(1, 2, 5)", "0", "1"}}, view, "-1", "1");
        Check("Outside the box: no dot", graph::Build_scene(dot, 1, grid, view, AREA, graph::Get_scene_box(dot, 1, grid, view)).empty());
        // Points from lists: one dot per item, calculated once
        Calculate_all(dot, {{"[1, -1], [2, 0], 0.5"}}, view, "-1", "1");
        Check("Calculated once", dot.Find_curve(0)->size() == 1);
        const std::vector<graph::Scene_item> list_dots = graph::Build_scene(dot, 1, grid, view, AREA, graph::Get_scene_box(dot, 1, grid, view));
        Check("Two dots", list_dots.size() == 2 && list_dots[0].kind == graph::Scene_kind::DOT && list_dots[1].world[0].x == -1.0
                              && list_dots[1].world[0].z == 0.5);
    }

    // Implicit surfaces (docs/PLAN.md, section 8.9): x^2 + y^2 + z^2 = 1 is where g = left - right is 0
    void Test_implicit() {
        // Marching tetrahedra on a lattice of doubles
        const graph::Box_3d cube{-2.0, 2.0, -2.0, 2.0, -2.0, 2.0};
        const std::int64_t cells = 16;
        const std::int64_t n = cells + 1;
        std::vector<double> ball(static_cast<std::size_t>(n * n * n));
        for (std::int64_t k = 0; k < n; k++) {
            for (std::int64_t j = 0; j < n; j++) {
                for (std::int64_t i = 0; i < n; i++) {
                    const double x = -2.0 + 4.0 * static_cast<double>(i) / 16.0;
                    const double y = -2.0 + 4.0 * static_cast<double>(j) / 16.0;
                    const double z = -2.0 + 4.0 * static_cast<double>(k) / 16.0;
                    ball[static_cast<std::size_t>(i + j * n + k * n * n)] = x * x + y * y + z * z - 1.0;
                }
            }
        }
        const std::vector<bool> all(ball.size(), true);
        const auto on_ball = [](const std::vector<graph::Triangle_3d>& triangles, double tolerance) {
            bool near = !triangles.empty();
            for (const graph::Triangle_3d& triangle : triangles) {
                for (const graph::Vec3& corner : triangle) {
                    near = near && std::fabs(std::hypot(corner.x, corner.y, corner.z) - 1.0) <= tolerance;
                }
            }
            return near;
        };
        const std::vector<graph::Triangle_3d> fine = graph::March_tetrahedra(ball, all, cells, 1, cube);
        const std::vector<graph::Triangle_3d> coarse = graph::March_tetrahedra(ball, all, cells, 2, cube);
        Check("A ball", on_ball(fine, 0.07) && fine.size() > 200);
        Check("Coarser: fewer triangles", on_ball(coarse, 0.25) && coarse.size() < fine.size() / 2);
        double area = 0.0;
        for (const graph::Triangle_3d& t : fine) {
            const graph::Vec3 u{t[1].x - t[0].x, t[1].y - t[0].y, t[1].z - t[0].z};
            const graph::Vec3 v{t[2].x - t[0].x, t[2].y - t[0].y, t[2].z - t[0].z};
            area += std::hypot(u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x) / 2.0;
        }
        // Flat triangles lie inside the ball: their area is a little smaller (12.23 here)
        Check("Closed: its area is about 4 Pi: " + std::to_string(area), area < 4.0 * std::numbers::pi && area > 0.95 * 4.0 * std::numbers::pi);
        std::vector<bool> half = all;
        half[static_cast<std::size_t>(8 + 8 * n + 12 * n * n)] = false;
        Check("A corner not known: its cubes are left out", graph::March_tetrahedra(ball, half, cells, 1, cube).size() < fine.size());
        std::vector<double> nothing(ball.size(), 1.0);
        Check("No change of the sign: nothing", graph::March_tetrahedra(nothing, all, cells, 1, cube).empty());

        // The plotter: with the number system of the console, finer where the surface is
        lang::Session session(1);
        session.Calculate("r = 1.5", dNumber::Precision{});
        graph::Implicit_plotter plotter;
        plotter.Set_input({"(x^2 + y^2 + z^2) - (1)", "", "(x) - (5)", "(x +) - (1)", "(x^2 + y^2) - (r^2)"}, session.Get_variables_snapshot(),
                          graph::Graph_precision(16));
        Check("Kinds", plotter.Has_surface(0) && !plotter.Has_surface(1) && plotter.Has_surface(2) && !plotter.Has_surface(3));
        Check("Error", plotter.Get_errors()[3].starts_with("(x +) - (1)\n") && plotter.Get_errors()[0].empty());
        Check("Slider", plotter.Get_slider_names() == std::vector<std::string>{"r"});
        Check("Nothing without a box", !plotter.Is_busy() && plotter.Find_triangles(0)->empty());
        const auto start = std::chrono::steady_clock::now();
        plotter.Request(cube);
        Check("Done in time", plotter.Wait(TIMEOUT));
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        Check("Fast enough: " + std::to_string(seconds) + " s", seconds < 10.0);
        const std::vector<graph::Triangle_3d>& sphere = *plotter.Find_triangles(0);
        Check("A fine ball", on_ball(sphere, 0.01) && sphere.size() > 2000);
        Check("Outside the box: no triangles", plotter.Find_triangles(2)->empty() && plotter.Find_triangles(1) == nullptr);
        bool cylinder = !plotter.Find_triangles(4)->empty();
        for (const graph::Triangle_3d& triangle : *plotter.Find_triangles(4)) {
            for (const graph::Vec3& corner : triangle) {
                cylinder = cylinder && std::fabs(std::hypot(corner.x, corner.y) - 1.5) < 0.01;
            }
        }
        Check("A cylinder with r of the console", cylinder);
        const std::uint64_t version = plotter.Get_version();
        plotter.Request(cube);
        Check("Same box: nothing new", !plotter.Is_busy() && plotter.Get_version() == version);
        plotter.Request(graph::Box_3d{-1.0, 1.0, -1.0, 1.0, -1.0, 1.0});
        Check("Another box: the old triangles until the new ones come", plotter.Is_busy() && !plotter.Find_triangles(0)->empty());
        Check("Done again", plotter.Wait(TIMEOUT) && on_ball(*plotter.Find_triangles(0), 0.01));

        // In the scene, like the triangles of a surface
        graph::Plotter_3d empty;
        const dGraph::View_3d view;
        const graph::Grid_3d grid = graph::Get_grid_3d(view);
        empty.Set_input({{""}, {""}, {""}, {""}, {""}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(16));
        const graph::Box_3d box = graph::Get_scene_box(empty, 5, grid, view, true);
        Check("Only equations: z like x", Near(box.z_min, -5.0) && Near(box.z_max, 5.0));
        Check("Without: the usual range", Near(graph::Get_scene_box(empty, 5, grid, view).z_max, 1.0));
        plotter.Request(box);
        Check("Done in the box of the view", plotter.Wait(TIMEOUT));
        const std::vector<graph::Scene_item> scene = graph::Build_scene(empty, 5, grid, view, AREA, box, 1, &plotter);
        // x = 5 is at the side of this box (x from -5 to 5): function 2 has triangles there too
        Check("Triangles in the scene", !scene.empty() && std::ranges::all_of(scene, [](const graph::Scene_item& item) {
            return item.kind == graph::Scene_kind::TRIANGLE && item.function != 1 && item.function != 3;
        }) && std::ranges::any_of(scene, [](const graph::Scene_item& item) { return item.function == 0; }));
        Check("Without the plotter: none", graph::Build_scene(empty, 5, grid, view, AREA, box).empty());
        const std::optional<graph::Scene_hit> hit = graph::Find_hit(scene, AREA.left + AREA.width / 2.0, AREA.top + AREA.height / 2.0, 5.0);
        Check("The mouse finds it", hit.has_value());

        // As text
        Check("z = f(x, y) is a surface", lang::Split_relation("z = x*y")->Is_function_of_xy() && !lang::Split_relation("z = z*x")->Is_function_of_xy()
                                              && !lang::Split_relation("x^2 + y^2 + z^2 = 1")->Is_function_of_xy()
                                              && !lang::Split_relation("z < x")->Is_function_of_xy());
        lang::Console console;
        console.Submit("/graph3d x^2 + y^2 + z^2 = 1; z = x*y", {});
        Check_text("Opened", console.Get_lines().back().text, "Opened a 3D graph of x^2 + y^2 + z^2 = 1, z = x*y");
        console.Submit("/graph3d x^2 + y^2 < z", {});
        Check_text("Only equations", console.Get_lines().back().text,
                   "A 3D graph draws only equations, like x^2 + y^2 + z^2 = 1 (a surface), not <, <=, > or >=");
        console.Submit("/graph3d x^2 + y^2 = z +", {});
        Check_text("Error in a side", console.Get_lines().back().text, "               ^ The input ends too early, expected a number here");
    }

    // Parametric surfaces (x(u, v), y(u, v), z(u, v)): found by their u and v, calculated on a lattice of u and v
    void Test_parametric() {
        const lang::Graph_trees sphere = lang::Parse_graph_function("(Cos(u)*Sin(v), Sin(u)*Sin(v), Cos(v))", true);
        Check("Sphere", sphere.Is_parametric_surface() && !sphere.Is_space_curve());
        Check("Only u", lang::Is_parametric_surface_text("(u, 0, 1)") && lang::Is_parametric_surface_text("(1, 2, v^2)"));
        Check("A curve", !lang::Is_parametric_surface_text("(t, t, t)") && lang::Parse_graph_function("(t, t, t)", true).Is_space_curve());
        Check("u of a Sum", !lang::Is_parametric_surface_text("(t, Sum(u=1, 3, u), t)"));
        Check("t makes a curve", !lang::Is_parametric_surface_text("(Cos(t), Sin(t), u*t)")
                                 && lang::Parse_graph_function("(Cos(t), Sin(t), u*t)", true).Is_space_curve()
                                 && lang::Is_parametric_surface_text("(u, v, Sum(t=1, 3, t))"));
        Check("Not a surface", !lang::Is_parametric_surface_text("u + v") && !lang::Is_parametric_surface_text("(u, v +, 1)")
                                   && !lang::Parse_graph_function("(u, v)").Is_parametric_surface());

        lang::Session session(1);
        session.Calculate("a = 2", dNumber::Precision{});
        session.Calculate("u = 100", dNumber::Precision{}); // Not the u of the surface
        const std::vector<graph::Function_input> inputs = {{"(u, v, u + v + a)", "0", "1", "0", "1", "-1", "1"},
                                                           {"(u, v, Sqrt(u))", "0", "1", "-1", "1", "0", "1"},
                                                           {"(u, v, 1)", "0", "1", "0", "1 +", "0", "1"},
                                                           {"(u, v, 1)", "0", "1", "0", "[1, 2]", "0", "1"},
                                                           {"x*y"}};
        graph::Plotter_3d plotter;
        plotter.Set_input(inputs, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Kinds", plotter.Is_parametric(0) && !plotter.Is_curve(0) && !plotter.Is_surface(0) && plotter.Is_surface(4)
                       && !plotter.Is_parametric(4) && plotter.Find_curve(0) == nullptr);
        Check_text("No error", plotter.Get_errors()[0], "");
        Check_text("Range error", plotter.Get_errors()[2], "u to: 1 +\n   ^ The input ends too early, expected a number here");
        Check("List as an end", plotter.Get_errors()[3].starts_with("u to"));
        Check("Sliders: not u and v", plotter.Get_slider_names() == std::vector<std::string>{"a"});
        const graph::Grid_3d grid{{-2, -2}, -4, 4, -4, 4};
        plotter.Request(grid);
        Check("Done in time", plotter.Wait(TIMEOUT));
        Check("All done", plotter.Get_param_done_step(0) == 1 && !plotter.Get_param_done_step(2) && !plotter.Get_param_done_step(4));
        Check("Corners", *plotter.Find_param(0, 0, 0) == (graph::Sample{0.0, -1.0, 1.0})
                         && *plotter.Find_param(0, graph::PARAM_CELLS, graph::PARAM_CELLS) == (graph::Sample{1.0, 1.0, 4.0}));
        Check("Middle", *plotter.Find_param(0, graph::PARAM_CELLS / 2, graph::PARAM_CELLS / 4) == (graph::Sample{0.5, -0.5, 2.0}));
        Check("Hole", plotter.Find_param(1, 0, 3)->empty() && plotter.Find_param(1, graph::PARAM_CELLS, 0)->size() == 3);
        Check("Nothing outside", plotter.Find_param(0, -1, 0) == nullptr && plotter.Find_param(0, 0, graph::PARAM_CELLS + 1) == nullptr);
        // A slider: the old points until the new ones are there
        session.Calculate("a = 3", dNumber::Precision{});
        plotter.Set_input(inputs, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Old points", *plotter.Find_param(0, 0, 0) == (graph::Sample{0.0, -1.0, 1.0}));
        plotter.Request(grid);
        Check("Done in time", plotter.Wait(TIMEOUT));
        Check("New points", *plotter.Find_param(0, 0, 0) == (graph::Sample{0.0, -1.0, 2.0}));

        // A name that nothing defines: marked, with the hint to u and v. Constants, functions, ans and names that
        // Sum binds are defined.
        graph::Plotter_3d undefined;
        const std::vector<graph::Function_input> named = {{"(r*Sin(v)*Cos(w), r*Sin(v)*Sin(w), r*Cos(v))"},
                                                          {"(a*Sin(v)*Cos(u), Pi*Sin(u), Sum(k=1, 3, k*v) + ans + Sqrt(u))"}};
        session.Calculate("1", dNumber::Precision{});
        undefined.Set_input(named, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check_text("Undefined name", undefined.Get_errors()[0],
                   "(r*Sin(v)*Cos(w), r*Sin(v)*Sin(w), r*Cos(v))\n"
                   " ^ \"r\" is not defined. A parametric surface uses u and v, define other names in the console first");
        Check_text("All defined", undefined.Get_errors()[1], "");
        session.Calculate("r = 2", dNumber::Precision{});
        undefined.Set_input(named, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Then the w", undefined.Get_errors()[0].ends_with("^ \"w\" is not defined. A parametric surface uses u and v, "
                                                                "define other names in the console first"));
        // Surfaces and space curves: the same error, without the hint
        graph::Plotter_3d others;
        others.Set_input({{"x*y + q"}, {"(t, t, c*t)"}, {"(r*t, a*Sin(t), Pi)"}}, "", "", session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check_text("Surface", others.Get_errors()[0], "x*y + q\n      ^ \"q\" is not defined");
        Check_text("Space curve", others.Get_errors()[1], "(t, t, c*t)\n       ^ \"c\" is not defined");
        Check_text("Defined", others.Get_errors()[2], "");

        // t and u: a curve. Its u comes from the console, or is an error with the hint to u and v.
        graph::Plotter_3d mixed;
        lang::Session plain(1);
        mixed.Set_input({{"(Cos(t)*Sin(u), Sin(t)*Sin(u), Cos(u))"}}, "", "", plain.Get_variables_snapshot(), graph::Graph_precision(10));
        Check_text("Curve with u", mixed.Get_errors()[0], "(Cos(t)*Sin(u), Sin(t)*Sin(u), Cos(u))\n            ^ \"u\" is not defined. "
                                                          "A curve uses t; for a surface use u and v instead of t");
        Check("No note with an error", mixed.Get_notes()[0].text.empty());
        // u = 100 and v = 7 in the console: the surface hides them, the curve uses them, both say so
        session.Calculate("v = 7", dNumber::Precision{});
        graph::Plotter_3d noted;
        noted.Set_input({{"(Cos(t), Sin(t), u*t)"}, {"(u, v, 1)"}, {"(u, a, 1)"}, {"(t, t, t)"}, {"u*x"}}, "", "",
                        session.Get_variables_snapshot(), graph::Graph_precision(10));
        Check("Helix is a curve", noted.Is_curve(0) && noted.Get_errors()[0].empty() && noted.Get_slider_names() == std::vector<std::string>{"a", "u"});
        Check_text("Curve note", noted.Get_notes()[0].text, "A curve in t; u is the variable of the console");
        Check_text("Surface note", noted.Get_notes()[1].text, "u and v are parameters here, not the variables of the console");
        Check_text("Surface note, u only", noted.Get_notes()[2].text, "u is a parameter here, not the variable of the console");
        Check("No note otherwise", noted.Get_notes()[3].text.empty() && noted.Get_notes()[4].text.empty());

        // The scene: two triangles per cell of the lattice, fewer while the view moves
        const dGraph::View_3d view{};
        const graph::Grid_3d view_grid = graph::Get_grid_3d(view);
        graph::Plotter_3d square;
        Calculate_all(square, {{"(u, v, u)", "0", "1", "-1", "1", "-1", "1"}}, view);
        const graph::Box_3d box = graph::Get_scene_box(square, 1, view_grid, view);
        Check("z of the surface", Near(box.z_min, -1.0) && Near(box.z_max, 1.0));
        const std::vector<graph::Scene_item> scene = graph::Build_scene(square, 1, view_grid, view, AREA, box);
        Check_equal("Triangles", scene.size(), static_cast<std::size_t>(2 * graph::PARAM_CELLS * graph::PARAM_CELLS));
        Check("Grid lines", std::ranges::count_if(scene, [](const graph::Scene_item& item) { return !item.grid_lines.empty(); }) > 0);
        Check_equal("While moving", graph::Build_scene(square, 1, view_grid, view, AREA, box, 2).size(),
                    static_cast<std::size_t>(2 * (graph::PARAM_CELLS / 2) * (graph::PARAM_CELLS / 2)));
        const graph::Projected mouse = graph::Project(view, AREA, graph::To_scaled(box, graph::Vec3{0.5, 0.25, 0.5}));
        const std::optional<graph::Scene_hit> hit = graph::Find_hit(scene, mouse.x, mouse.y, 5.0);
        Check("Hit", hit && Near(hit->point.x, 0.5, 1e-6) && Near(hit->point.y, 0.25, 1e-6) && Near(hit->point.z, 0.5, 1e-6));
        // A sphere, cut at a smaller box
        graph::Plotter_3d ball;
        Calculate_all(ball, {{"(2*Cos(u)*Sin(v), 2*Sin(u)*Sin(v), 2*Cos(v))"}}, view, "-1", "1");
        const std::vector<graph::Scene_item> ball_scene = graph::Build_scene(ball, 1, view_grid, view, AREA, graph::Get_scene_box(ball, 1, view_grid, view));
        Check("Sphere drawn", !ball_scene.empty() && std::ranges::all_of(ball_scene, [](const graph::Scene_item& item) {
            return std::ranges::all_of(item.world, [](const graph::Vec3& point) { return std::fabs(point.z) <= 1.0 + 1e-12; });
        }));
    }

    // The triangles for the graphics card (graph/scene_mesh.hpp)
    void Test_mesh() {
        Check("Colors", graph::Pack_color(1.0, 0.0, 0.0) == 0xFF0000FFu && graph::Pack_color(0.0, 0.0, 1.0, 0.5) == 0x80FF0000u
                        && graph::Pack_color(2.0, -1.0, 0.0) == 0xFF0000FFu);
        // A line is a rectangle as wide as the line, with square ends: half its width longer at both ends
        const graph::Screen_area area{10.0, 0.0, 100.0, 100.0};
        std::vector<dGraph::Mesh_vertex> line;
        graph::Add_line(line, graph::Projected{10.0, 20.0, 1.0}, graph::Projected{30.0, 20.0, 0.5}, area, 2.0, 7u);
        Check_equal("Two triangles", line.size(), std::size_t{6});
        const auto [low_x, high_x] = std::ranges::minmax(line | std::views::transform(&dGraph::Mesh_vertex::x));
        const auto [low_y, high_y] = std::ranges::minmax(line | std::views::transform(&dGraph::Mesh_vertex::y));
        Check("Rectangle in the area", low_x == -1.0f && high_x == 21.0f && low_y == 19.0f && high_y == 21.0f);
        Check("Depth and color of the ends", std::ranges::all_of(line, [](const dGraph::Mesh_vertex& vertex) {
            return vertex.color == 7u && (vertex.x < 10.0f ? vertex.depth == 1.0f : vertex.depth == 0.5f);
        }));
        graph::Add_line(line, graph::Projected{5.0, 5.0, 0.0}, graph::Projected{5.0, 5.0, 0.0}, area, 2.0, 7u);
        Check_equal("No line without length", line.size(), std::size_t{6});

        // A triangle with its grid line, shaded in the color of its function; a dot of a curve
        graph::Scene_item triangle;
        triangle.function = 1;
        triangle.shade = 0.5;
        triangle.points = {{10.0, 0.0, 0.3}, {20.0, 0.0, 0.2}, {10.0, 10.0, 0.1}};
        triangle.grid_lines = {{{10.0, 0.0, 0.3}, {20.0, 0.0, 0.2}}};
        graph::Scene_item dot;
        dot.kind = graph::Scene_kind::DOT;
        dot.points = {{50.0, 50.0, 0.7}};
        graph::Mesh_style style;
        style.colors = {{1.0, 1.0, 1.0}, {1.0, 0.0, 0.0}};
        graph::Scene_mesh mesh;
        graph::Add_scene(mesh, {triangle, dot}, area, style);
        Check("Fill", mesh.fill.size() == 3 && mesh.fill[0].color == graph::Pack_color(0.5, 0.0, 0.0) && mesh.fill[0].x == 0.0f
                      && mesh.fill[2].depth == 0.1f);
        Check("Grid line and dot", mesh.lines.size() == 6 + 3 * 16 && mesh.lines[0].color == graph::Pack_color(0.3, 0.0, 0.0)
                                   && mesh.lines.back().color == graph::Pack_color(1.0, 1.0, 1.0) && mesh.lines.back().depth == 0.7f);
        // Colors by height: blue at the bottom of the box, green in the middle, red at the top, lit like the rest
        Check("Height colors", graph::Height_color(0.0) == graph::Height_color(-3.0) && graph::Height_color(1.0) == graph::Height_color(7.0)
                               && graph::Height_color(0.0)[2] > 0.7 && graph::Height_color(1.0)[0] > 0.8
                               && graph::Height_color(0.5)[1] > 0.7 && graph::Height_color(0.5)[0] < 0.5);
        graph::Scene_item ramp; // z from 0 to 2
        ramp.points = {{0.0, 0.0, 0.0}, {20.0, 0.0, 0.0}, {0.0, 20.0, 0.0}};
        ramp.world = {{0, 0, 0}, {1, 0, 1}, {0, 1, 2}};
        graph::Mesh_style heights;
        heights.colors = {{1.0, 1.0, 1.0}};
        heights.height_colors = true;
        heights.z_min = 0.0;
        heights.z_max = 2.0;
        graph::Scene_mesh ramp_mesh;
        graph::Add_scene(ramp_mesh, {ramp}, graph::Screen_area{0.0, 0.0, 100.0, 100.0}, heights);
        Check("Each corner its height", ramp_mesh.fill.size() == 3 && ramp_mesh.fill[0].color == graph::Pack_color(graph::Height_color(0.0)[0], graph::Height_color(0.0)[1], graph::Height_color(0.0)[2])
                                        && ramp_mesh.fill[2].color == graph::Pack_color(graph::Height_color(1.0)[0], graph::Height_color(1.0)[1], graph::Height_color(1.0)[2]));
        // Contour lines: where the surface crosses z = 0.5, 1 and 1.5
        heights.contour_step = 0.5;
        graph::Scene_mesh contour_mesh;
        graph::Add_scene(contour_mesh, {ramp}, graph::Screen_area{0.0, 0.0, 100.0, 100.0}, heights);
        Check_equal("Three contour lines", contour_mesh.lines.size(), std::size_t{3 * 6});
        // The line at z = 1 goes from the corner (20, 0) to the middle of the opposite edge (0, 10)
        const auto touches = [&](float x, float y) {
            return std::ranges::any_of(contour_mesh.lines, [&](const dGraph::Mesh_vertex& vertex) {
                return std::hypot(vertex.x - x, vertex.y - y) < 1.0f;
            });
        };
        Check("At z = 1", touches(20.0f, 0.0f) && touches(0.0f, 10.0f));
        Check("Levels", graph::Contour_levels(0.0, 2.0, 0.5) == std::vector<double>{0.5, 1.0, 1.5}
                        && graph::Contour_levels(-1.0, 1.0, 0.0).empty() && graph::Contour_levels(0.1, 0.4, 0.5).empty());

        // The walls of the box are behind everything
        graph::Scene_mesh walls;
        graph::Add_back_lines(walls, {graph::Box_line{{10.0, 10.0}, {50.0, 10.0}, true}}, area, 1u, 2u);
        Check("Back walls", walls.lines.size() == 6 && std::ranges::all_of(walls.lines, [](const dGraph::Mesh_vertex& vertex) {
            return vertex.depth == static_cast<float>(graph::BACK_DEPTH) && vertex.color == 1u;
        }));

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
        // An axis that points at the viewer is a dot on the screen: its numbers and name would lie on top of each other
        const auto has_label = [](const graph::Box_picture& box_picture, const std::string& text) {
            return std::ranges::any_of(box_picture.labels, [&](const graph::Box_label& label) { return label.text == text; });
        };
        const graph::Box_3d tall{-5.0, 5.0, -50.0, 50.0, 0.0, 100.0};
        dGraph::View_3d above{};
        above.pitch = dGraph::MAX_PITCH_3D;
        const graph::Box_picture from_above = graph::Get_box_picture(above, AREA, tall, 5.0);
        Check("From above: no z", !has_label(from_above, "z") && !has_label(from_above, "100") && has_label(from_above, "x")
                                  && has_label(from_above, "-40") && has_label(from_above, "4"));
        dGraph::View_3d side{};
        side.pitch = 0.0;
        side.yaw = 0.0;
        const graph::Box_picture from_side = graph::Get_box_picture(side, AREA, tall, 5.0);
        Check("From the side: no y", !has_label(from_side, "y") && !has_label(from_side, "-40") && has_label(from_side, "z")
                                     && has_label(from_side, "100") && has_label(from_side, "4"));
    }

    void Test_files() {
        dGraph::Graph graph;
        graph.three_d = true;
        graph.functions = {dGraph::Function{"x*y", 2, true}, dGraph::Function{"(t, t^2, 1)", 4, false, "-1", "Pi"},
                           dGraph::Function{"(u, v, u*v)", 1, true, "0", "2*Pi", "-1", "a", "-Pi/2", "Pi/2"}};
        graph.view_3d = dGraph::View_3d{1.5, -2.0, 0.25, 30.0, 2.0, -0.5, 1.75};
        graph.z_from = "-a";
        graph.z_to = "3";
        graph.legend = false;
        graph.height_colors = true;
        graph.contours = true;
        lang::Session_state state;
        state.graphs = {graph, dGraph::Graph{}};
        std::vector<std::string> problems;
        const std::string text = lang::Session_to_json(state);
        Check("Kind", text.contains("\"kind\": \"3d\""));
        Check("u and v of the parametric surface", text.contains("\"u_to\": \"a\"") && text.contains("\"v_from\": \"-Pi/2\""));
        const lang::Session_state loaded = lang::Session_from_json(text, problems);
        Check_equal("No problems", problems.size(), std::size_t{0});
        Check("Two graphs", loaded.graphs.size() == 2);
        const dGraph::Graph& back = loaded.graphs[0];
        Check("Back", back.three_d && back.functions == graph.functions && back.view_3d == graph.view_3d && back.z_from == "-a"
                      && back.z_to == "3" && !back.legend && back.height_colors && back.contours);
        Check("2D", !loaded.graphs[1].three_d);
        // Ranges that were changed are kept also while the text has an error (saved in the middle of typing)
        dGraph::Graph typing;
        typing.three_d = true;
        typing.functions = {dGraph::Function{"(u, v, u*v +)", 0, true, "-1", "1", "-a", "a", "0", "1"}};
        lang::Session_state typing_state;
        typing_state.graphs = {typing};
        const lang::Session_state typing_back = lang::Session_from_json(lang::Session_to_json(typing_state), problems);
        Check("Ranges kept while typing", typing_back.graphs.size() == 1 && typing_back.graphs[0].functions == typing.functions);

        const std::string broken = R"({"program": "ExactCalculator", "kind": "session", "version": 1, "graphs": [
            {"kind": "3d", "functions": [{"text": "x"}], "view": {"center_x": 0, "center_y": 0, "range": -1, "yaw": 0, "pitch": 0, "zoom": 1}},
            {"kind": "4d", "functions": []},
            {"functions": [{"text": "x"}]}]})";
        problems.clear();
        const lang::Session_state partly = lang::Session_from_json(broken, problems);
        Check_equal("Problems: the 3D view, the 4D graph, no 2D view", problems.size(), std::size_t{3});
        // An older file: one range for x and y
        const std::string older = R"({"program": "ExactCalculator", "kind": "session", "version": 1, "graphs": [
            {"kind": "3d", "functions": [{"text": "x"}], "view": {"center_x": 0, "center_y": 0, "range": 7, "yaw": 0, "pitch": 0, "zoom": 1}}]})";
        problems.clear();
        const lang::Session_state old_state = lang::Session_from_json(older, problems);
        Check("Older file", problems.empty() && old_state.graphs.size() == 1 && old_state.graphs[0].view_3d.range_x == 7.0
                            && old_state.graphs[0].view_3d.range_y == 7.0);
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
        Make_test("3D graphs: keys", Test_keys),
        Make_test("3D graphs: grid", Test_grid),
        Make_test("3D graphs: z range", Test_z_range),
        Make_test("3D graphs: clipping", Test_clipping),
        Make_test("3D graphs: points", Test_plotter),
        Make_test("3D graphs: scene", Test_scene),
        Make_test("3D graphs: parametric surfaces", Test_parametric),
        Make_test("3D graphs: implicit surfaces", Test_implicit),
        Make_test("3D graphs: triangles for the graphics card", Test_mesh),
        Make_test("3D graphs: box", Test_box),
    };
}
