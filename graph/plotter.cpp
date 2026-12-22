#include "plotter.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <set>
#include <utility>

#include "../language/language_error.hpp"
#include "../language/parser.hpp"
#include "../number/cancel.hpp"
#include "../number/number_text.hpp"

namespace graph {

    // One run of the thread: a list of points to calculate. The results are handed over in pieces.
    struct Plotter::Job {
        std::vector<std::shared_ptr<const dLanguage::Node>> trees;
        std::shared_ptr<const lang::Variables> variables;
        dNumber::Precision precision;
        int level = 0;
        std::vector<std::pair<std::size_t, std::int64_t>> points; // (function, index)
        std::atomic<bool> cancel = false;

        std::mutex mutex;
        std::vector<std::pair<std::size_t, std::int64_t>> finished_points; // Protected by the mutex
        std::vector<Sample> finished_samples;
        bool done = false;
    };
}

// "Library-private" functions
namespace {
    using dLanguage::Node;
    using dLanguage::Node_kind;
    using graph::Sample;

    constexpr std::size_t MAX_LEVELS = 6;                // Zoom levels kept per function
    constexpr std::size_t MAX_SAMPLES_PER_LEVEL = 200'000; // More (after moving far) and the level starts empty
    constexpr std::size_t HAND_OVER_EVERY = 64;          // The thread hands over points in pieces of this size
    const std::string VARIABLE = "x";

    void Add_exact_numbers(const lang::Value& value, std::vector<num::Number>& numbers) {
        if (value.Is_list()) {
            for (const lang::Value& item : value.Get_items()) {
                Add_exact_numbers(item, numbers);
            }
            return;
        }
        numbers.push_back(value.Get_number());
    }

    void Add_numbers(const lang::Value& value, Sample& sample) {
        if (value.Is_list()) {
            for (const lang::Value& item : value.Get_items()) {
                Add_numbers(item, sample);
            }
            return;
        }
        const double y = value.Get_number().To_double();
        sample.push_back(std::isfinite(y) ? y : std::numeric_limits<double>::quiet_NaN());
    }

    Sample Calculate_point(const Node& tree, lang::Variables& variables, const dNumber::Precision& precision, int level,
                           std::int64_t index, const std::atomic<bool>* cancel) {
        variables.values.insert_or_assign(VARIABLE, lang::Value(graph::Sample_x_number(level, index)));
        // The same random numbers at the same x, so Random() does not change on every redraw
        const std::mt19937_64 random(static_cast<std::uint64_t>(index) * 2654435761u + static_cast<std::uint64_t>(level));
        Sample sample;
        try {
            Add_numbers(lang::Evaluate(tree, variables, precision, random, cancel).value, sample);
        } catch (const num::Cancelled_error&) {
            throw;
        } catch (const std::exception&) {
            sample.clear(); // 1/0, Sqrt(-1), ...: no point here (also when the memory runs out)
        }
        return sample;
    }

    void Run_job(const std::shared_ptr<graph::Plotter::Job>& job) {
        lang::Variables variables = *job->variables; // Own copy: x changes for every point
        std::vector<std::pair<std::size_t, std::int64_t>> points;
        std::vector<Sample> samples;
        const auto hand_over = [&] {
            const std::lock_guard lock(job->mutex);
            for (std::size_t i = 0; i < points.size(); i++) {
                job->finished_points.push_back(points[i]);
                job->finished_samples.push_back(std::move(samples[i]));
            }
            points.clear();
            samples.clear();
        };
        try {
            for (const auto& [function, index] : job->points) {
                samples.push_back(Calculate_point(*job->trees[function], variables, job->precision, job->level, index, &job->cancel));
                points.emplace_back(function, index);
                if (points.size() >= HAND_OVER_EVERY) {
                    hand_over();
                }
            }
        } catch (const num::Cancelled_error&) {
            // Keep what is done
        }
        hand_over();
        const std::lock_guard lock(job->mutex);
        job->done = true;
    }

    // ---- What the functions use from the variables ----

    void Collect_names(const Node& node, std::set<std::string>& names) {
        if (node.kind == Node_kind::NAME || node.kind == Node_kind::CALL || node.kind == Node_kind::ASSIGN) {
            names.insert(node.text);
        }
        for (const auto& child : node.children) {
            Collect_names(*child, names);
        }
    }

    void Value_text(const lang::Value& value, std::string& text) {
        if (value.Is_list()) {
            text += "[";
            for (const lang::Value& item : value.Get_items()) {
                Value_text(item, text);
                text += ",";
            }
            text += "]";
            return;
        }
        const num::Number& number = value.Get_number();
        if (number.Is_fraction()) {
            text += num::To_text(number.Get_fraction());
        } else {
            text += number.Get_decimal().mantissa.To_text() + "e" + std::to_string(number.Get_decimal().exponent);
        }
        text += number.Is_exact() ? "" : "~";
    }

    // Every name the functions use, also inside user functions they call, with its value or definition
    std::string Used_values(const std::vector<std::shared_ptr<const Node>>& trees, const lang::Variables& variables) {
        std::set<std::string> names;
        for (const auto& tree : trees) {
            if (tree) {
                Collect_names(*tree, names);
            }
        }
        std::set<std::string> done;
        std::string text;
        while (!names.empty()) {
            const std::string name = *names.begin();
            names.erase(names.begin());
            if (!done.insert(name).second || name == VARIABLE) {
                continue;
            }
            text += name + "=";
            if (lang::Is_ans(name)) {
                if (variables.ans) {
                    Value_text(*variables.ans, text);
                }
            } else if (const auto value = variables.values.find(name); value != variables.values.end()) {
                Value_text(value->second, text);
            } else if (const auto function = variables.functions.find(name); function != variables.functions.end()) {
                text += function->second.text;
                Collect_names(function->second.Get_body(), names);
            }
            text += ";";
        }
        return text;
    }
}

namespace graph {

    dNumber::Precision Graph_precision(std::int32_t significant_digits) {
        return dNumber::Precision{significant_digits, std::max<std::int32_t>(2, significant_digits / 5)};
    }

    Plotter::~Plotter() {
        this->Stop_job();
    }

    void Plotter::Set_input(const std::vector<std::string>& functions, std::shared_ptr<const lang::Variables> new_variables,
                            const dNumber::Precision& new_precision) {
        const bool same_functions = this->has_input && functions == this->texts
                                 && new_precision.significant_digits == this->precision.significant_digits
                                 && new_precision.guard_digits == this->precision.guard_digits;
        if (same_functions && new_variables == this->variables) {
            return; // The usual case: nothing changed since the last frame
        }
        if (!same_functions) {
            this->texts = functions;
            this->precision = new_precision;
            this->trees.assign(functions.size(), nullptr);
            this->errors.assign(functions.size(), "");
            for (std::size_t i = 0; i < functions.size(); i++) {
                if (functions[i].find_first_not_of(" \t") == std::string::npos) {
                    continue;
                }
                try {
                    std::shared_ptr<const Node> tree = lang::Parse(functions[i]);
                    if (tree->kind == Node_kind::DEFINE) {
                        throw lang::Language_error("Define functions in the console, then draw them here: f(x)", tree->operator_span);
                    }
                    this->trees[i] = std::move(tree);
                } catch (const lang::Language_error& e) {
                    this->errors[i] = lang::Mark_in_input(functions[i], e.Get_span(), e.what());
                }
            }
        }
        if (new_variables != this->variables) {
            this->own_variables.reset();
        }
        this->variables = std::move(new_variables);
        const std::string used = this->variables ? Used_values(this->trees, *this->variables) : "";
        if (!same_functions || used != this->used_values) {
            this->used_values = used;
            this->Start_over();
        }
        this->has_input = true;
    }

    std::optional<std::vector<num::Number>> Plotter::Evaluate_at(std::size_t function, const num::Number& x) const {
        if (function >= this->trees.size() || !this->trees[function] || !this->variables) {
            return std::nullopt;
        }
        if (!this->own_variables) {
            this->own_variables = *this->variables;
        }
        this->own_variables->values.insert_or_assign(VARIABLE, lang::Value(x));
        const std::mt19937_64 random(0);
        try {
            std::vector<num::Number> numbers;
            Add_exact_numbers(lang::Evaluate(*this->trees[function], *this->own_variables, this->precision, random, nullptr).value, numbers);
            return numbers;
        } catch (const std::exception&) {
            return std::nullopt; // 1/0, Sqrt(-1), ...
        }
    }

    void Plotter::Start_over() {
        this->Stop_job();
        this->version++;
        this->samples.assign(this->trees.size(), {});
        this->level_order.clear();
        this->requested = 0;
        this->missing = 0;
    }

    void Plotter::Stop_job() {
        if (this->job) {
            this->job->cancel = true;
        }
        if (this->thread.joinable()) {
            this->thread.join(); // Quick: the evaluator checks the flag at every step
        }
        this->Take_results();
        this->job.reset();
    }

    void Plotter::Use_level(int level) {
        std::erase(this->level_order, level);
        this->level_order.push_back(level);
        while (this->level_order.size() > MAX_LEVELS) {
            const int oldest = this->level_order.front();
            this->level_order.erase(this->level_order.begin());
            for (auto& levels : this->samples) {
                levels.erase(oldest);
            }
        }
    }

    void Plotter::Request(const Sample_range& range) {
        if (!this->has_input || !this->variables || range.last < range.first) {
            return;
        }
        this->Update();
        if (this->job && this->job_range.level == range.level && this->job_range.first == range.first
            && this->job_range.last == range.last) {
            return; // Already working on exactly this
        }
        this->Use_level(range.level);
        std::vector<std::pair<std::size_t, std::int64_t>> points;
        std::size_t count = 0;
        for (std::size_t function = 0; function < this->trees.size(); function++) {
            if (!this->trees[function]) {
                continue;
            }
            auto& level = this->samples[function][range.level];
            if (level.size() > MAX_SAMPLES_PER_LEVEL) {
                level.clear();
            }
            for (std::int64_t index = range.first; index <= range.last; index++) {
                count++;
                if (!level.contains(index)) {
                    points.emplace_back(function, index);
                }
            }
        }
        this->requested = count;
        this->missing = points.size();
        if (points.empty() && !this->job) {
            return;
        }
        this->Stop_job(); // The old job worked on another range; what it finished is kept
        if (points.empty()) {
            return;
        }
        // The middle of the screen first, so a slow curve grows from where one looks
        const std::int64_t middle = range.first + (range.last - range.first) / 2;
        std::ranges::stable_sort(points, [&](const auto& a, const auto& b) {
            return std::llabs(a.second - middle) < std::llabs(b.second - middle);
        });
        auto new_job = std::make_shared<Job>();
        new_job->trees = this->trees;
        new_job->variables = this->variables;
        new_job->precision = this->precision;
        new_job->level = range.level;
        new_job->points = std::move(points);
        this->job = new_job;
        this->job_range = range;
        this->thread = std::thread(Run_job, new_job);
    }

    void Plotter::Take_results() {
        if (!this->job) {
            return;
        }
        std::vector<std::pair<std::size_t, std::int64_t>> points;
        std::vector<Sample> finished;
        {
            const std::lock_guard lock(this->job->mutex);
            points.swap(this->job->finished_points);
            finished.swap(this->job->finished_samples);
        }
        for (std::size_t i = 0; i < points.size(); i++) {
            const auto [function, index] = points[i];
            if (function < this->samples.size()) {
                this->samples[function][this->job->level][index] = std::move(finished[i]);
            }
        }
    }

    void Plotter::Update() {
        if (!this->job) {
            return;
        }
        this->Take_results();
        bool done = false;
        {
            const std::lock_guard lock(this->job->mutex);
            done = this->job->done;
        }
        if (done) {
            this->thread.join();
            this->Take_results();
            this->job.reset();
        }
    }

    const Sample* Plotter::Find(std::size_t function, int level, std::int64_t index) const {
        if (function >= this->samples.size()) {
            return nullptr;
        }
        const auto found_level = this->samples[function].find(level);
        if (found_level == this->samples[function].end()) {
            return nullptr;
        }
        const auto found = found_level->second.find(index);
        return found == found_level->second.end() ? nullptr : &found->second;
    }

    bool Plotter::Is_busy() const {
        return this->job != nullptr;
    }

    double Plotter::Get_progress() const {
        if (!this->job || this->missing == 0) {
            return 1.0;
        }
        std::size_t left = 0;
        for (std::size_t function = 0; function < this->trees.size(); function++) {
            if (!this->trees[function]) {
                continue;
            }
            const auto level = this->samples[function].find(this->job_range.level);
            for (std::int64_t index = this->job_range.first; index <= this->job_range.last; index++) {
                left += level == this->samples[function].end() || !level->second.contains(index) ? 1 : 0;
            }
        }
        return 1.0 - static_cast<double>(std::min(left, this->missing)) / static_cast<double>(this->missing);
    }

    bool Plotter::Wait(std::chrono::milliseconds timeout) {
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
}
