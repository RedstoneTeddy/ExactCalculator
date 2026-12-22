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
#include "graph_view.hpp"

// Calculates the points of the curves of one graph in a background thread (docs/PLAN.md, section 8).
// It uses the same number system as the console, with fewer digits. The points are kept, so moving the view only
// calculates the new part; zooming in or out uses another level of points (graph_view.hpp, Sample_range).

namespace graph {

    // The y values of one function at one x: one for a number, more for a list ([Sin(x), Cos(x)] draws two curves).
    // Empty where there is no value (an error, like 1/0 or Sqrt(-1)).
    using Sample = std::vector<double>;

    // Fewer digits than the console: a curve needs only a few, and more digits only make it slower
    dNumber::Precision Graph_precision(std::int32_t significant_digits);

    class Plotter {
    public:
        Plotter() = default;
        ~Plotter(); // Cancels the thread and waits for it
        Plotter(const Plotter&) = delete;
        Plotter& operator=(const Plotter&) = delete;

        // The functions as typed, the variables and functions of the console, and the precision. A change of the
        // functions or the precision starts over. A new snapshot of the variables only starts over when a value that
        // the functions use changed (also inside user functions), so a new line in the console keeps the curve.
        void Set_input(const std::vector<std::string>& functions, std::shared_ptr<const lang::Variables> variables,
                       const dNumber::Precision& precision);
        // The parse error of each function, or "" (also for an empty text). Such a function has no curve.
        const std::vector<std::string>& Get_errors() const { return this->errors; }

        // The points of this range that are still missing are calculated in the background
        void Request(const Sample_range& range);
        // Takes over the points the thread finished. Call it every frame.
        void Update();
        // Null while the point is not calculated yet
        const Sample* Find(std::size_t function, int level, std::int64_t index) const;

        // The numbers of function "function" at an exact x, calculated now in this thread (for the exact place of a
        // zero). One number per item of a list. Nothing where it has no value, or for a function with an error.
        std::optional<std::vector<num::Number>> Evaluate_at(std::size_t function, const num::Number& x) const;
        const dNumber::Precision& Get_precision() const { return this->precision; }
        // Changes whenever the points start over (other functions, values or precision)
        std::uint64_t Get_version() const { return this->version; }

        bool Is_busy() const;
        double Get_progress() const; // 0 to 1, of the last request
        // Calls Update until the thread is done, at most "timeout". For tests; the window never waits.
        bool Wait(std::chrono::milliseconds timeout);

        struct Job; // What the thread works with. Only plotter.cpp knows what is inside.

    private:
        std::vector<std::string> texts;
        std::vector<std::shared_ptr<const dLanguage::Node>> trees; // Null for an empty text or an error
        std::vector<std::string> errors;
        std::shared_ptr<const lang::Variables> variables;
        mutable std::optional<lang::Variables> own_variables; // A copy for Evaluate_at, where x changes
        std::string used_values; // What the functions use from the variables, as text: a change starts over
        dNumber::Precision precision{};
        bool has_input = false;
        std::uint64_t version = 0;

        // function -> level -> index -> sample
        std::vector<std::map<int, std::unordered_map<std::int64_t, Sample>>> samples;
        std::vector<int> level_order; // The levels from old to new use, so the oldest can be dropped

        std::shared_ptr<Job> job;
        std::thread thread;
        Sample_range job_range;
        std::size_t requested = 0; // Points of the last request, and how many of them were missing then
        std::size_t missing = 0;

        void Start_over();
        void Stop_job();
        void Take_results();
        void Use_level(int level);
    };
}
