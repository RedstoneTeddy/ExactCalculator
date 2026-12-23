#include "areas.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <random>

#include "../language/language_error.hpp"
#include "../language/parser.hpp"
#include "../number/cancel.hpp"
#include "evaluation.hpp"

namespace graph {

    // One calculation of the integral
    struct Area_integral::Job {
        std::shared_ptr<const dLanguage::Node> tree; // Integral(x=from, to, function)
        std::shared_ptr<const lang::Variables> variables;
        dNumber::Precision precision;
        std::atomic<bool> cancel = false;

        std::mutex mutex;
        bool done = false; // Protected by the mutex, like the results
        std::optional<lang::Value> value;
        std::string error;
    };
}

// "Library-private" functions
namespace {
    const std::string AREA_VARIABLE = "x";

    void Run_job(const std::shared_ptr<graph::Area_integral::Job>& job) {
        std::optional<lang::Value> value;
        std::string error;
        try {
            value = lang::Evaluate(*job->tree, *job->variables, job->precision, std::mt19937_64(0), &job->cancel).value;
        } catch (const num::Cancelled_error&) {
            // Nobody waits for it any more
        } catch (const std::exception& e) {
            error = std::string("Integral: ") + e.what();
        }
        const std::lock_guard lock(job->mutex);
        job->value = std::move(value);
        job->error = std::move(error);
        job->done = true;
    }

    // The point of the line from a to b at x
    graph::Point At_x(const graph::Point& a, const graph::Point& b, double x) {
        if (b.x == a.x) {
            return graph::Point{x, a.y};
        }
        return graph::Point{x, a.y + (b.y - a.y) * (x - a.x) / (b.x - a.x)};
    }
}

namespace graph {

    Area_integral::~Area_integral() {
        this->Stop_job();
    }

    void Area_integral::Stop_job() {
        if (this->job) {
            this->job->cancel = true;
        }
        if (this->thread.joinable()) {
            this->thread.join(); // Quick: the evaluator checks the flag at every step
        }
        this->job.reset();
    }

    void Area_integral::Set_input(const Area_input& new_input, std::shared_ptr<const lang::Variables> variables,
                                  const dNumber::Precision& new_precision) {
        if (!variables) {
            return;
        }
        // The trees each time: they are small, and what they use decides whether to start again
        std::shared_ptr<const dLanguage::Node> function_tree;
        std::shared_ptr<const dLanguage::Node> from_tree;
        std::shared_ptr<const dLanguage::Node> to_tree;
        std::string parse_error;
        try {
            from_tree = Parse_range_end(new_input.from, "from");
            to_tree = Parse_range_end(new_input.to, "to");
            function_tree = lang::Parse(new_input.function);
            if (function_tree->kind == dLanguage::Node_kind::DEFINE) {
                parse_error = "-"; // f(x) := ...: the list of functions shows the error
            }
        } catch (const lang::Language_error&) {
            parse_error = "-"; // The function has an error: the list of functions shows it
        } catch (const std::runtime_error& e) {
            parse_error = e.what();
        }
        std::string used = parse_error;
        if (parse_error.empty()) {
            used = Used_values({function_tree}, *variables, {AREA_VARIABLE}) + "|" + Used_values({from_tree, to_tree}, *variables, {});
        }
        const bool same = this->has_input && new_input == this->input && used == this->used_values
                       && new_precision.significant_digits == this->precision.significant_digits
                       && new_precision.guard_digits == this->precision.guard_digits;
        if (same) {
            return;
        }
        this->Stop_job();
        // Only a value changed (a slider): the old integral is shown until the new one is there
        const bool keep_value = this->has_input && new_input == this->input && parse_error.empty()
                             && new_precision.significant_digits == this->precision.significant_digits
                             && new_precision.guard_digits == this->precision.guard_digits;
        this->has_input = true;
        this->input = new_input;
        this->precision = new_precision;
        this->used_values = used;
        this->ends.reset();
        if (!keep_value) {
            this->value.reset();
        }
        this->error = parse_error == "-" ? "" : parse_error;
        this->slider_names.clear();
        if (!parse_error.empty()) {
            return;
        }
        this->slider_names = Number_variables({from_tree, to_tree}, *variables, {});
        const std::optional<num::Number> from = Evaluate_range_end(*from_tree, *variables, new_precision, "from", this->error);
        const std::optional<num::Number> to = from ? Evaluate_range_end(*to_tree, *variables, new_precision, "to", this->error) : std::nullopt;
        if (!from || !to) {
            this->value.reset();
            return;
        }
        const double from_value = from->To_double();
        const double to_value = to->To_double();
        if (!std::isfinite(from_value) || !std::isfinite(to_value)) {
            this->error = "The ends of the area must be numbers, not too big";
            this->value.reset();
            return;
        }
        this->ends = std::pair(from_value, to_value);
        // Integral(x=from, to, function). Each part parsed on its own already, so this has no error.
        std::shared_ptr<const dLanguage::Node> tree;
        try {
            tree = lang::Parse("Integral(" + AREA_VARIABLE + "=(" + new_input.from + "), (" + new_input.to + "), (" + new_input.function + "))");
        } catch (const lang::Language_error& e) {
            this->error = e.what();
            this->value.reset();
            return;
        }
        auto new_job = std::make_shared<Job>();
        new_job->tree = std::move(tree);
        new_job->variables = std::move(variables);
        new_job->precision = new_precision;
        this->job = new_job;
        this->thread = std::thread(Run_job, new_job);
    }

    void Area_integral::Update() {
        if (!this->job) {
            return;
        }
        {
            const std::lock_guard lock(this->job->mutex);
            if (!this->job->done) {
                return;
            }
            this->value = std::move(this->job->value);
            this->error = std::move(this->job->error);
        }
        this->thread.join();
        this->job.reset();
    }

    bool Area_integral::Wait(std::chrono::milliseconds timeout) {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (this->job) {
            if (std::chrono::steady_clock::now() > deadline) {
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            this->Update();
        }
        return true;
    }

    std::vector<Polyline> Get_area_shape(const std::vector<Polyline>& lines, double from_x, double to_x, double zero_y) {
        const double low = std::min(from_x, to_x);
        const double high = std::max(from_x, to_x);
        std::vector<Polyline> pieces;
        for (const Polyline& line : lines) {
            for (std::size_t k = 0; k + 1 < line.size(); k++) {
                const Point left = line[k].x <= line[k + 1].x ? line[k] : line[k + 1];
                const Point right = line[k].x <= line[k + 1].x ? line[k + 1] : line[k];
                if (right.x <= low || left.x >= high) {
                    continue;
                }
                const Point a = left.x < low ? At_x(left, right, low) : left;
                const Point b = right.x > high ? At_x(left, right, high) : right;
                if (!(b.x > a.x)) {
                    continue;
                }
                const double above_a = a.y - zero_y;
                const double above_b = b.y - zero_y;
                if ((above_a < 0.0 && above_b > 0.0) || (above_a > 0.0 && above_b < 0.0)) {
                    // Crosses y = 0: a triangle on each side
                    const Point cross{a.x + (b.x - a.x) * above_a / (above_a - above_b), zero_y};
                    pieces.push_back({a, cross, Point{a.x, zero_y}});
                    pieces.push_back({cross, b, Point{b.x, zero_y}});
                } else {
                    pieces.push_back({a, b, Point{b.x, zero_y}, Point{a.x, zero_y}});
                }
            }
        }
        return pieces;
    }
}
