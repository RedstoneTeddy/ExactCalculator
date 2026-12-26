#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_number.hpp"
#include "../language/evaluator.hpp"
#include "evaluation.hpp"
#include "plotter.hpp"
#include "view_3d.hpp"

// Calculates the points of a 3D graph in a background thread (docs/PLAN.md, section 8.1): surfaces z = f(x, y) on
// the lattice of Grid_3d, coarse points first, curves (x(t), y(t), z(t)) along t like the curves of 2D, and
// parametric surfaces (x(u, v), y(u, v), z(u, v)) on a fixed lattice of u and v, coarse points first.
// The same number system as the console, with the digits of the graph.

namespace graph {

    // The variables of a surface, like x of a 2D graph. A curve uses CURVE_VARIABLE (t).
    inline const std::string SURFACE_X = "x";
    inline const std::string SURFACE_Y = "y";
    // A curve gets a point in the middle of two neighbors that are farther apart than this (in the scaled box,
    // which is 2 wide)
    constexpr double CURVE_SEGMENT_3D = 0.02;
    // A parametric surface: u and v each go from their start to their end in this many steps
    constexpr std::int64_t PARAM_CELLS = 64;

    class Plotter_3d {
    public:
        Plotter_3d() = default;
        ~Plotter_3d(); // Cancels the thread and waits for it
        Plotter_3d(const Plotter_3d&) = delete;
        Plotter_3d& operator=(const Plotter_3d&) = delete;

        // The functions as typed (hidden ones as ""), the z range fields ("" is automatic), the variables and
        // functions of the console, and the precision. Like 2D: other functions or precision start over, a new
        // snapshot of the variables only when a value that the functions use changed. The z range never starts over.
        void Set_input(const std::vector<Function_input>& functions, const std::string& z_from, const std::string& z_to,
                       std::shared_ptr<const lang::Variables> variables, const dNumber::Precision& precision);
        // The error of each function (also of its t, u or v range), or ""
        const std::vector<std::string>& Get_errors() const { return this->errors; }
        // A note of each function without an error, about the u and v of the console (Function_note), or empty
        const std::vector<Function_note>& Get_notes() const { return this->notes; }
        // The variables of the console the functions use that a slider can change (Number_variables)
        const std::vector<std::string>& Get_slider_names() const { return this->slider_names; }
        // The error of the z range fields, or ""
        const std::string& Get_z_error() const { return this->z_error; }
        // The ends of the z range from the fields: nothing for an empty field (or one with an error)
        std::optional<double> Get_z_from() const { return this->z_from_value; }
        std::optional<double> Get_z_to() const { return this->z_to_value; }

        // The points of the grid that are still missing are calculated in the background, coarse ones first. With a
        // box, curves get more points where their pieces are long in it.
        void Request(const Grid_3d& grid, const Box_3d* box = nullptr);
        // Takes over the points the thread finished. Call it every frame.
        void Update();

        bool Is_surface(std::size_t function) const;
        bool Is_curve(std::size_t function) const;
        bool Is_parametric(std::size_t function) const;
        // The z values of a surface at x = i * 2^level.x, y = j * 2^level.y. Null while it is not calculated.
        const Sample* Find(std::size_t function, Levels level, std::int64_t i, std::int64_t j) const;
        // The finest step (1, 2, 4, ... COARSEST_STEP_3D) at which every point of the grid that is a multiple of it is
        // done, or nothing. The tab draws the surface with this step.
        std::optional<int> Get_done_step(std::size_t function, const Grid_3d& grid) const;
        // The points of a curve that are calculated, ordered by t: {x, y, z}, one after the other for each item of a
        // list (Curve_sample), or empty where it has no value. A curve that does not read t has only index 0.
        const std::map<std::int64_t, Sample>* Find_curve(std::size_t function) const;
        // {x, y, z} of a parametric surface at u index i, v index j (0 to PARAM_CELLS), empty where it has no value.
        // Null while it is not calculated.
        const Sample* Find_param(std::size_t function, std::int64_t i, std::int64_t j) const;
        // The finest step (1, 2, 4, ... COARSEST_STEP_3D) at which every point of the u-v lattice is done, or nothing
        std::optional<int> Get_param_done_step(std::size_t function) const;

        const dNumber::Precision& Get_precision() const { return this->precision; }
        std::uint64_t Get_version() const { return this->version; } // Changes whenever the points start over
        bool Is_busy() const { return this->job != nullptr; }
        double Get_progress() const; // 0 to 1, of the last request
        // Calls Update until the thread is done, at most "timeout". For tests; the window never waits.
        bool Wait(std::chrono::milliseconds timeout);

        struct Job; // What the thread works with. Only plotter_3d.cpp knows what is inside.

    private:
        struct Key_hash {
            std::size_t operator()(const std::pair<std::int64_t, std::int64_t>& key) const {
                return std::hash<std::int64_t>()(key.first * 1'000'003 + key.second);
            }
        };
        using Level_samples = std::unordered_map<std::pair<std::int64_t, std::int64_t>, Sample, Key_hash>;

        std::vector<Function_input> inputs;
        std::vector<std::shared_ptr<const dLanguage::Node>> trees_x; // Only for a curve
        std::vector<std::shared_ptr<const dLanguage::Node>> trees_y; // Only for a curve
        std::vector<std::shared_ptr<const dLanguage::Node>> trees_z; // z of a surface or a curve. Null for "" or an error.
        std::vector<std::shared_ptr<const dLanguage::Node>> t_from;
        std::vector<std::shared_ptr<const dLanguage::Node>> t_to;
        std::vector<std::optional<std::pair<num::Number, num::Number>>> t_ranges;
        std::vector<bool> curve_fixed; // A curve that does not read t: calculated only at t index 0
        std::vector<bool> parametric;
        std::vector<std::array<std::shared_ptr<const dLanguage::Node>, 4>> uv_ends; // u from, u to, v from, v to
        std::vector<std::optional<std::array<std::pair<num::Number, num::Number>, 2>>> uv_ranges;
        std::vector<std::string> parse_errors;
        std::vector<std::string> errors;
        std::vector<Function_note> notes;
        std::string z_texts; // z_from + "\n" + z_to, to see a change
        std::shared_ptr<const dLanguage::Node> z_from_tree;
        std::shared_ptr<const dLanguage::Node> z_to_tree;
        std::string z_parse_error;
        std::string z_error;
        std::optional<double> z_from_value;
        std::optional<double> z_to_value;
        std::shared_ptr<const lang::Variables> variables;
        std::string used_values;
        std::vector<std::string> slider_names;
        dNumber::Precision precision{};
        bool has_input = false;
        std::uint64_t version = 0;

        std::vector<std::map<Levels, Level_samples>> samples;        // function -> levels -> (i, j) -> z values
        std::vector<std::map<std::int64_t, Sample>> curve_samples;   // curve -> index of t -> {x, y, z} per item
        std::vector<Level_samples> param_samples;                    // parametric surface -> (i, j) -> {x, y, z}
        std::vector<Levels> level_order;                               // Old to new use, so the oldest can be dropped
        // After a variable changed (a slider): the points of before, shown where the new ones are not there yet.
        // Dropped when the new points are done.
        std::vector<std::map<Levels, Level_samples>> previous_samples;
        std::vector<std::map<std::int64_t, Sample>> previous_curve_samples;
        std::vector<Level_samples> previous_param_samples;

        std::shared_ptr<Job> job;
        std::thread thread;
        Grid_3d job_grid;
        std::size_t missing = 0; // Points of the last request that were missing then

        void Parse_inputs(const std::vector<Function_input>& functions);
        void Evaluate_z_range();
        void Start_over(bool keep_old);
        void Drop_previous();
        std::vector<std::int64_t> Curve_points_needed(std::size_t function, const Box_3d* box) const;
        void Stop_job();
        // A name that nothing defines in a function without another error: its error (lang::Undefined_name_error)
        void Check_names(std::size_t function);
        void Take_results();
        void Use_level(Levels level);
    };
}
