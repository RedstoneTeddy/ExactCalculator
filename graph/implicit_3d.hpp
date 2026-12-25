#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_number.hpp"
#include "../language/evaluator.hpp"
#include "view_3d.hpp"

// Implicit surfaces in a 3D graph (docs/PLAN.md, section 8.9): "x^2 + y^2 + z^2 = 1" is the surface where
// g(x, y, z) = left - right is 0, like a relation in 2D is a curve. g is calculated on a lattice of the box in a
// background thread: first every IMPLICIT_START_STEP-th point, then finer, but only in the cubes where g changes its
// sign (and next to them), so the time goes where the surface is. Each cube of the lattice is cut into 6 tetrahedra;
// in each the surface is 1 or 2 triangles (marching tetrahedra).

namespace graph {

    constexpr std::int64_t IMPLICIT_CELLS = 64;     // Cells of the finest lattice along each side of the box
    constexpr std::int64_t IMPLICIT_START_STEP = 4; // The first lattice: every 4th point (17 x 17 x 17)

    using Triangle_3d = std::array<Vec3, 3>;

    // The triangles where g is 0 in a cube lattice: "values" of (cells + 1)^3 points, index i + j * n + k * n * n
    // (n = cells + 1) for x index i, y index j and z index k, NaN where g has no value. Only cubes of size "step" whose
    // 8 corners are all "known" are cut. The corners are at box.x_min + i * (x_max - x_min) / cells, ...
    std::vector<Triangle_3d> March_tetrahedra(const std::vector<double>& values, const std::vector<bool>& known, std::int64_t cells,
                                              std::int64_t step, const Box_3d& box);

    class Implicit_plotter {
    public:
        Implicit_plotter() = default;
        ~Implicit_plotter(); // Cancels the thread and waits for it
        Implicit_plotter(const Implicit_plotter&) = delete;
        Implicit_plotter& operator=(const Implicit_plotter&) = delete;

        // The difference left - right of each implicit surface, "(x^2 + y^2 + z^2) - (1)", and "" for the other
        // functions. A change of a text, the precision, or a value of the console the texts use starts over.
        void Set_input(const std::vector<std::string>& differences, std::shared_ptr<const lang::Variables> variables,
                       const dNumber::Precision& precision);
        // The parse error of each function, or ""
        const std::vector<std::string>& Get_errors() const { return this->errors; }
        // The variables of the console the surfaces use that a slider can change (Number_variables, without x, y, z)
        const std::vector<std::string>& Get_slider_names() const { return this->slider_names; }
        bool Has_surface(std::size_t function) const;

        // Calculates the surfaces in this box. Another box starts over; until its first lattice is done, the old
        // triangles stay.
        void Request(const Box_3d& box);
        // Takes over what the thread finished. Call it every frame.
        void Update();
        // The triangles of the finest lattice that is done, in plane units. Null for a function without a surface.
        const std::vector<Triangle_3d>* Find_triangles(std::size_t function) const;
        // Changes whenever the triangles change
        std::uint64_t Get_version() const { return this->version; }
        bool Is_busy() const { return this->job != nullptr; }
        double Get_progress() const; // 0 to 1
        // Calls Update until the thread is done, at most "timeout". For tests; the window never waits.
        bool Wait(std::chrono::milliseconds timeout);

        struct Job; // What the thread works with. Only implicit_3d.cpp knows what is inside.

    private:
        std::vector<std::string> inputs;
        std::vector<std::shared_ptr<const dLanguage::Node>> trees; // Null for "" or an error
        std::vector<std::string> errors;
        std::vector<std::string> slider_names;
        std::shared_ptr<const lang::Variables> variables;
        std::string used_values;
        dNumber::Precision precision{};
        bool has_box = false;
        Box_3d box;
        std::vector<std::vector<Triangle_3d>> triangles;
        bool stale = false; // The triangles are of the box or the input before: replaced by the first new ones
        std::uint64_t version = 0;

        std::shared_ptr<Job> job;
        std::thread thread;

        void Start();
        void Stop_job();
        void Take_results();
    };
}
