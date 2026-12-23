#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Plain data of a graph (docs/PLAN.md, section 8). A console owns its graphs, so they are saved with the session.

namespace dGraph {

    constexpr int COLOR_COUNT = 8; // The UI has this many colors for curves (ui/colors.hpp)

    struct Function {
        // A function of x, as typed: "x^2", "Sin(x)", "f(x) + a". Or a curve: "(Cos(t), Sin(t))". In a 3D graph a
        // surface z = f(x, y), "x^2 - y^2", a curve "(Cos(t), Sin(t), t/5)", or a parametric surface
        // "(Cos(u)*Sin(v), Sin(u)*Sin(v), Cos(v))".
        std::string text;
        int color = 0;     // 0 to COLOR_COUNT - 1
        bool visible = true;
        std::string t_from = "0";    // Only for a curve: t goes from here
        std::string t_to = "2*Pi";   // to here
        std::string u_from = "0";    // Only for a parametric surface: the ranges of u and v
        std::string u_to = "2*Pi";
        std::string v_from = "0";
        std::string v_to = "Pi";
        bool area = false;           // 2D, a function of x: the area under it from area_from to area_to, with its integral
        std::string area_from = "0";
        std::string area_to = "1";
        bool operator==(const Function& other) const = default;
    };

    // What part of the plane is shown: the point in the middle, and how much one pixel is
    struct View {
        double center_x = 0.0;
        double center_y = 0.0;
        double scale_x = 0.025; // Units per pixel: 800 pixels show -10 to 10
        double scale_y = 0.025;
        bool operator==(const View& other) const = default;
    };

    // What a 3D graph shows (docs/PLAN.md, section 8.1): the x-y area, and from where it is seen
    struct View_3d {
        double center_x = 0.0;
        double center_y = 0.0;
        double range_x = 5.0; // x goes from center_x - range_x to center_x + range_x
        double range_y = 5.0; // y the same way, so x and y can show different lengths
        double yaw = -0.6;   // Turned around the z axis, in radians
        double pitch = 0.5;  // Seen from above the x-y plane, in radians: 0 from the side, Pi/2 from above
        double zoom = 1.0;   // Size of the picture; 1 fills the area
        bool operator==(const View_3d& other) const = default;
    };

    // Limits of View_3d, so a typo in a file or a lot of zooming can not break the drawing
    constexpr double MIN_RANGE_3D = 1e-9;
    constexpr double MAX_RANGE_3D = 1e12;
    constexpr double MAX_PITCH_3D = 1.5707963267948966; // Pi/2: from straight above (or below)
    constexpr double MIN_ZOOM_3D = 0.1;
    constexpr double MAX_ZOOM_3D = 20.0;

    // The slider of a variable of the console in a graph (docs/PLAN.md, section 8.3): the range it covers
    struct Slider {
        std::string name;
        double from = -10.0;
        double to = 10.0;
        bool operator==(const Slider& other) const = default;
    };

    // A corner of a triangle of a 3D picture (graph/scene_mesh.hpp), as the graphics card gets it: in pixels from the
    // top left of the graph, its depth (bigger is nearer), and its color as 0xAABBGGRR (red in the lowest byte)
    struct Mesh_vertex {
        float x = 0.0f;
        float y = 0.0f;
        float depth = 0.0f;
        std::uint32_t color = 0;
    };

    struct Graph {
        int id = 0; // Given by the console, unique in it. Not saved.
        std::vector<Function> functions;
        View view;
        bool legend = true; // The functions and their colors in a corner of the graph (also in the PNG)
        // A 3D graph (/graph3d): surfaces z = f(x, y) and curves (x(t), y(t), z(t)). It uses view_3d, not view.
        bool three_d = false;
        View_3d view_3d;
        std::string z_from; // The z range as typed, like "-1" or "2*a". Empty: it follows the values.
        std::string z_to;
        bool height_colors = false; // 3D: surfaces colored from blue (low) to red (high)
        bool contours = false;      // 3D: contour lines on the surfaces
        std::vector<Slider> sliders; // Of variables that had a slider; one that is not used any more is kept for later
    };
}
