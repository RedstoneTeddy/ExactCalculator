#pragma once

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
#include "graph_view.hpp"

// Calculates the points of the curves of one graph in a background thread (docs/PLAN.md, section 8).
// It uses the same number system as the console, with fewer digits. The points are kept, so moving the view only
// calculates the new part; zooming in or out uses another level of points (graph_view.hpp, Sample_range).
// A curve with a parameter, (x(t), y(t)), has its own points: along t, more where the curve needs them.

namespace graph {

    // Fewer digits than the console: a curve needs only a few, and more digits only make it slower
    dNumber::Precision Graph_precision(std::int32_t significant_digits);

    // A curve (x(t), y(t)) is calculated at t = from + (to - from) * i / CURVE_END for whole i: first at every
    // CURVE_START_STEP-th i, then in the middle of two neighbors that are far apart on the screen
    constexpr int CURVE_LEVELS = 20;
    constexpr std::int64_t CURVE_END = std::int64_t{1} << CURVE_LEVELS;
    constexpr std::int64_t CURVE_START_STEP = std::int64_t{1} << 10; // 1025 points at first
    constexpr double CURVE_SEGMENT_PIXELS = 3.0;                     // A longer line gets a point in its middle
    constexpr std::size_t MAX_CURVE_POINTS = 100'000;
    // The parameter of a curve, like x of a function
    inline const std::string CURVE_VARIABLE = "t";

    // What the plotter needs of one function of the graph
    struct Function_input {
        std::string text;          // "" for a hidden function: it costs no time
        std::string t_from = "0";  // Only for a curve
        std::string t_to = "2*Pi";
        std::string u_from = "0";  // Only for a parametric surface in 3D
        std::string u_to = "2*Pi";
        std::string v_from = "0";
        std::string v_to = "Pi";
        bool operator==(const Function_input& other) const = default;
    };

    class Plotter {
    public:
        Plotter() = default;
        ~Plotter(); // Cancels the thread and waits for it
        Plotter(const Plotter&) = delete;
        Plotter& operator=(const Plotter&) = delete;

        // The functions as typed, the variables and functions of the console, and the precision. A change of the
        // functions or the precision starts over. A new snapshot of the variables only starts over when a value that
        // the functions use changed (also inside user functions), so a new line in the console keeps the curve.
        void Set_input(const std::vector<Function_input>& functions, std::shared_ptr<const lang::Variables> variables,
                       const dNumber::Precision& precision);
        // The same with only the texts (curves go from t = 0 to 2 Pi)
        void Set_input(const std::vector<std::string>& functions, std::shared_ptr<const lang::Variables> variables,
                       const dNumber::Precision& precision);
        // The parse error of each function, or "" (also for an empty text). Such a function has no curve.
        const std::vector<std::string>& Get_errors() const { return this->errors; }
        // The variables of the console the functions use that a slider can change (Number_variables)
        const std::vector<std::string>& Get_slider_names() const { return this->slider_names; }

        // The points of this range that are still missing are calculated in the background. With the view and the
        // area (both or none), curves get more points where their lines are long on the screen.
        void Request(const Sample_range& range, const dGraph::View* view = nullptr, const Screen_area* area = nullptr);
        // Takes over the points the thread finished. Call it every frame.
        void Update();
        // Null while the point is not calculated yet, and for a curve
        const Sample* Find(std::size_t function, int level, std::int64_t index) const;
        // A curve (x(t), y(t)), with no error
        bool Is_curve(std::size_t function) const;
        // The points of a curve that are calculated, ordered by t: {x, y}, one pair for each item of a list
        // (Curve_sample), or empty where it has no value. A curve that does not read t has only the point at index 0.
        // Null for a function of x.
        const std::map<std::int64_t, Sample>* Find_curve(std::size_t function) const;

        // The numbers of function "function" at an exact x, calculated now in this thread (for the exact place of a
        // zero). One number per item of a list. Nothing where it has no value, or for a function with an error.
        std::optional<std::vector<num::Number>> Evaluate_at(std::size_t function, const num::Number& x) const;
        // The same for its derivative (for the exact place of a minimum or maximum)
        std::optional<std::vector<num::Number>> Evaluate_derivative_at(std::size_t function, const num::Number& x) const;
        const dNumber::Precision& Get_precision() const { return this->precision; }
        // The text the function was given as ("" when there is no such function)
        const std::string& Get_text(std::size_t function) const;
        // Changes whenever the points start over (other functions, values or precision)
        std::uint64_t Get_version() const { return this->version; }

        bool Is_busy() const;
        double Get_progress() const; // 0 to 1, of the last request
        // Calls Update until the thread is done, at most "timeout". For tests; the window never waits.
        bool Wait(std::chrono::milliseconds timeout);

        struct Job; // What the thread works with. Only plotter.cpp knows what is inside.

    private:
        std::vector<Function_input> inputs;
        std::vector<std::shared_ptr<const dLanguage::Node>> trees;   // f(x), or y(t) of a curve. Null for "" or an error.
        std::vector<std::shared_ptr<const dLanguage::Node>> curve_x; // x(t) of a curve, null for a function of x
        std::vector<bool> curve_fixed; // A curve that does not read t: calculated only at t index 0
        std::vector<std::shared_ptr<const dLanguage::Node>> t_from;  // The ends of t of a curve
        std::vector<std::shared_ptr<const dLanguage::Node>> t_to;
        std::vector<std::optional<std::pair<num::Number, num::Number>>> t_ranges; // Their values, when they have one
        mutable std::vector<std::shared_ptr<const dLanguage::Node>> derivatives; // Derivative(x=x, f), when first needed
        std::vector<std::string> parse_errors;
        std::vector<std::string> errors; // parse_errors, and the errors of the ends of t
        std::shared_ptr<const lang::Variables> variables;
        mutable std::optional<lang::Variables> own_variables; // A copy for Evaluate_at, where x changes
        std::string used_values; // What the functions use from the variables, as text: a change starts over
        std::vector<std::string> slider_names;
        dNumber::Precision precision{};
        bool has_input = false;
        std::uint64_t version = 0;

        // function -> level -> index -> sample
        std::vector<std::map<int, std::unordered_map<std::int64_t, Sample>>> samples;
        // curve -> index of t -> {x, y}
        std::vector<std::map<std::int64_t, Sample>> curve_samples;
        // After a variable changed (a slider): the points of before, shown where the new ones are not there yet, so
        // the picture does not flicker. Dropped when the new points are done.
        std::vector<std::map<int, std::unordered_map<std::int64_t, Sample>>> previous_samples;
        std::vector<std::map<std::int64_t, Sample>> previous_curve_samples;
        std::vector<std::pair<std::size_t, std::int64_t>> job_curve_points; // For the progress
        std::vector<int> level_order; // The levels from old to new use, so the oldest can be dropped

        std::shared_ptr<Job> job;
        std::thread thread;
        Sample_range job_range;
        std::size_t requested = 0; // Points of the last request, and how many of them were missing then
        std::size_t missing = 0;

        void Start_over(bool keep_old);
        void Drop_previous();
        // The points of t that a curve still needs: first the start points, then where its lines are long
        std::vector<std::int64_t> Curve_points_needed(std::size_t function, const dGraph::View* view, const Screen_area* area) const;
        void Stop_job();
        void Take_results();
        void Use_level(int level);
    };
}
