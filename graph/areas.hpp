#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_number.hpp"
#include "../language/evaluator.hpp"
#include "curves.hpp"

// The area under a function of a 2D graph (docs/PLAN.md, section 8.4): the integral from "from" to "to", calculated
// with the Integral of the console in a background thread, so it is exact where the console is exact, and the shape
// of the area on the screen.

namespace graph {

    struct Area_input {
        std::string function; // A function of x, as typed
        std::string from;     // The ends, like "0" or "Pi/2"
        std::string to;
        bool operator==(const Area_input& other) const = default;
    };

    class Area_integral {
    public:
        Area_integral() = default;
        ~Area_integral(); // Cancels the thread and waits for it
        Area_integral(const Area_integral&) = delete;
        Area_integral& operator=(const Area_integral&) = delete;

        // Starts again when the input or the precision changed, or a value of the console that it uses
        void Set_input(const Area_input& input, std::shared_ptr<const lang::Variables> variables, const dNumber::Precision& precision);
        // Takes the result when the thread is done. Call it every frame.
        void Update();
        bool Is_busy() const { return this->job != nullptr; }
        // The ends as numbers, when they have values (also while the integral is calculated)
        std::optional<std::pair<double, double>> Get_ends() const { return this->ends; }
        // An error of an end ("from: ...") or of the integral, or ""
        const std::string& Get_error() const { return this->error; }
        // The integral, when it is done. After only a value changed (a slider), the old one until the new one is there.
        const std::optional<lang::Value>& Get_value() const { return this->value; }
        const dNumber::Precision& Get_precision() const { return this->precision; }
        // The variables of the console the ends use that a slider can change (Number_variables). Those of the
        // function come from the plotter that draws it.
        const std::vector<std::string>& Get_slider_names() const { return this->slider_names; }
        // Waits until the thread is done, at most "timeout". For tests; the window never waits.
        bool Wait(std::chrono::milliseconds timeout);

        struct Job; // What the thread works with. Only areas.cpp knows what is inside.

    private:
        Area_input input;
        dNumber::Precision precision{};
        std::string used_values;
        bool has_input = false;
        std::optional<std::pair<double, double>> ends;
        std::string error;
        std::optional<lang::Value> value;
        std::vector<std::string> slider_names;
        std::shared_ptr<Job> job;
        std::thread thread;

        void Stop_job();
    };

    // The shape of an area on the screen: between the lines of a curve and the line y = 0 (at "zero_y" pixels), from
    // "from_x" to "to_x" pixels. Pieces that are each one convex polygon (a part of a line that crosses y = 0 gives two
    // triangles), to be filled without anti-aliasing so they join without gaps.
    std::vector<Polyline> Get_area_shape(const std::vector<Polyline>& lines, double from_x, double to_x, double zero_y);
}
