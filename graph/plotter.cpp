#include "plotter.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <set>
#include <utility>

#include "../language/commands.hpp"
#include "../language/language_error.hpp"
#include "../language/parser.hpp"
#include "../number/cancel.hpp"
#include "../number/number_text.hpp"

namespace graph {

    // One run of the thread: a list of points to calculate. The results are handed over in pieces.
    struct Plotter::Job {
        std::vector<std::shared_ptr<const dLanguage::Node>> trees;
        std::vector<std::shared_ptr<const dLanguage::Node>> curve_x; // Null for a function of x
        std::vector<std::optional<std::pair<num::Number, num::Number>>> t_ranges;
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
        if (value.Is_complex()) { // Not on the real plane: a gap
            sample.push_back(std::numeric_limits<double>::quiet_NaN());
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

    // The number of a curve: a list or a complex number has no place on a curve
    std::optional<double> Curve_coordinate(const lang::Value& value) {
        if (value.Is_list() || value.Is_complex()) {
            return std::nullopt;
        }
        const double number = value.Get_number().To_double();
        return std::isfinite(number) ? std::optional<double>(number) : std::nullopt;
    }

    // t = from + (to - from) * index / CURVE_END
    num::Number Curve_t(const std::pair<num::Number, num::Number>& range, std::int64_t index, const dNumber::Precision& precision) {
        const num::Number part = num::Number::From_fraction(num::Make_fraction(num::BigInt(index), num::BigInt(graph::CURVE_END)), precision);
        return num::Add(range.first, num::Multiply(num::Subtract(range.second, range.first, precision), part, precision), precision);
    }

    // {x, y} of a curve at one t, or empty where it has no value
    Sample Calculate_curve_point(const Node& x_tree, const Node& y_tree, lang::Variables& variables, const dNumber::Precision& precision,
                                 const std::pair<num::Number, num::Number>& range, std::int64_t index, const std::atomic<bool>* cancel) {
        variables.values.insert_or_assign(graph::CURVE_VARIABLE, lang::Value(Curve_t(range, index, precision)));
        const std::mt19937_64 random(static_cast<std::uint64_t>(index) * 2654435761u);
        try {
            const std::optional<double> x = Curve_coordinate(lang::Evaluate(x_tree, variables, precision, random, cancel).value);
            const std::optional<double> y = Curve_coordinate(lang::Evaluate(y_tree, variables, precision, random, cancel).value);
            return x && y ? Sample{*x, *y} : Sample{};
        } catch (const num::Cancelled_error&) {
            throw;
        } catch (const std::exception&) {
            return Sample{}; // No point here, like 1/0 in a function of x
        }
    }

    // Gives "name" back the value it has in the console, or removes it: x of a function of x must not reach a curve
    // (x(t), y(t)) calculated after it, and t of a curve not a function of x
    void Restore(lang::Variables& variables, const lang::Variables& console, const std::string& name) {
        const auto original = console.values.find(name);
        if (original != console.values.end()) {
            variables.values.insert_or_assign(name, original->second);
        } else {
            variables.values.erase(name);
        }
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
                if (job->curve_x[function]) {
                    samples.push_back(Calculate_curve_point(*job->curve_x[function], *job->trees[function], variables, job->precision,
                                                            *job->t_ranges[function], index, &job->cancel));
                    Restore(variables, *job->variables, graph::CURVE_VARIABLE);
                } else {
                    samples.push_back(Calculate_point(*job->trees[function], variables, job->precision, job->level, index, &job->cancel));
                    Restore(variables, *job->variables, VARIABLE);
                }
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
        const auto number_text = [&](const num::Number& number) {
            if (number.Is_fraction()) {
                text += num::To_text(number.Get_fraction());
            } else {
                text += number.Get_decimal().mantissa.To_text() + "e" + std::to_string(number.Get_decimal().exponent);
            }
            text += number.Is_exact() ? "" : "~";
        };
        if (value.Is_complex()) {
            number_text(value.Get_complex().Get_real());
            text += "+i";
            number_text(value.Get_complex().Get_imaginary());
            return;
        }
        number_text(value.Get_number());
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
        std::vector<Function_input> inputs;
        for (const std::string& text : functions) {
            inputs.push_back(Function_input{text});
        }
        this->Set_input(inputs, std::move(new_variables), new_precision);
    }

    void Plotter::Set_input(const std::vector<Function_input>& functions, std::shared_ptr<const lang::Variables> new_variables,
                            const dNumber::Precision& new_precision) {
        const bool same_functions = this->has_input && functions == this->inputs
                                 && new_precision.significant_digits == this->precision.significant_digits
                                 && new_precision.guard_digits == this->precision.guard_digits;
        if (same_functions && new_variables == this->variables) {
            return; // The usual case: nothing changed since the last frame
        }
        if (!same_functions) {
            this->inputs = functions;
            this->precision = new_precision;
            const std::size_t count = functions.size();
            this->trees.assign(count, nullptr);
            this->curve_x.assign(count, nullptr);
            this->t_from.assign(count, nullptr);
            this->t_to.assign(count, nullptr);
            this->derivatives.assign(count, nullptr);
            this->parse_errors.assign(count, "");
            for (std::size_t i = 0; i < count; i++) {
                const std::string& text = functions[i].text;
                if (text.find_first_not_of(" \t") == std::string::npos) {
                    continue;
                }
                try {
                    const lang::Graph_trees parsed = lang::Parse_graph_function(text);
                    if (parsed.Has_definition()) {
                        const Node& definition = parsed.y->kind == Node_kind::DEFINE ? *parsed.y : *parsed.x;
                        throw lang::Language_error("Define functions in the console, then draw them here: f(x)", definition.operator_span);
                    }
                    if (parsed.Is_curve()) {
                        // The ends of t, each with its own errors
                        const auto parse_end = [](const std::string& end_text, const char* name) -> std::shared_ptr<const Node> {
                            try {
                                return lang::Parse(end_text);
                            } catch (const lang::Language_error& e) {
                                throw std::runtime_error(std::string(name) + ": " + lang::Mark_in_input(end_text, e.Get_span(), e.what()));
                            }
                        };
                        this->t_from[i] = parse_end(functions[i].t_from, "t from");
                        this->t_to[i] = parse_end(functions[i].t_to, "t to");
                        this->curve_x[i] = parsed.x;
                    }
                    this->trees[i] = parsed.y;
                } catch (const lang::Language_error& e) {
                    this->parse_errors[i] = lang::Mark_in_input(text, e.Get_span(), e.what());
                } catch (const std::runtime_error& e) {
                    this->parse_errors[i] = e.what(); // An end of t
                }
                if (!this->parse_errors[i].empty()) {
                    this->trees[i] = nullptr;
                    this->curve_x[i] = nullptr;
                }
            }
            this->errors = this->parse_errors;
        }
        if (new_variables != this->variables) {
            this->own_variables.reset();
        }
        this->variables = std::move(new_variables);
        std::vector<std::shared_ptr<const Node>> all_trees = this->trees;
        all_trees.insert(all_trees.end(), this->curve_x.begin(), this->curve_x.end());
        all_trees.insert(all_trees.end(), this->t_from.begin(), this->t_from.end());
        all_trees.insert(all_trees.end(), this->t_to.begin(), this->t_to.end());
        const std::string used = this->variables ? Used_values(all_trees, *this->variables) : "";
        if (!same_functions || used != this->used_values) {
            this->used_values = used;
            this->Start_over();
        }
        this->has_input = true;
    }

    bool Plotter::Is_curve(std::size_t function) const {
        return function < this->curve_x.size() && this->curve_x[function] != nullptr;
    }

    const std::map<std::int64_t, Sample>* Plotter::Find_curve(std::size_t function) const {
        return this->Is_curve(function) && function < this->curve_samples.size() ? &this->curve_samples[function] : nullptr;
    }

    std::optional<std::vector<num::Number>> Plotter::Evaluate_derivative_at(std::size_t function, const num::Number& x) const {
        if (function >= this->trees.size() || !this->trees[function] || this->Is_curve(function) || !this->variables) {
            return std::nullopt;
        }
        if (!this->derivatives[function]) {
            // The derivative of the same text: Derivative(x=x, f) with the x of the graph
            try {
                this->derivatives[function] = lang::Parse("Derivative(" + VARIABLE + "=" + VARIABLE + ", " + this->inputs[function].text + ")");
            } catch (const lang::Language_error&) {
                return std::nullopt;
            }
        }
        if (!this->own_variables) {
            this->own_variables = *this->variables;
        }
        this->own_variables->values.insert_or_assign(VARIABLE, lang::Value(x));
        const std::mt19937_64 random(0);
        try {
            std::vector<num::Number> numbers;
            Add_exact_numbers(lang::Evaluate(*this->derivatives[function], *this->own_variables, this->precision, random, nullptr).value, numbers);
            return numbers;
        } catch (const std::exception&) {
            return std::nullopt; // No derivative here (or none at all, like Floor)
        }
    }

    std::optional<std::vector<num::Number>> Plotter::Evaluate_at(std::size_t function, const num::Number& x) const {
        if (function >= this->trees.size() || !this->trees[function] || this->Is_curve(function) || !this->variables) {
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
        this->curve_samples.assign(this->trees.size(), {});
        // The ends of t, with the values of now
        this->errors = this->parse_errors;
        this->t_ranges.assign(this->trees.size(), std::nullopt);
        for (std::size_t i = 0; i < this->trees.size(); i++) {
            if (!this->curve_x[i] || !this->variables) {
                continue;
            }
            const std::mt19937_64 random(0);
            const auto end_value = [&](const Node& tree, const char* name) -> std::optional<num::Number> {
                try {
                    const lang::Value value = lang::Evaluate(tree, *this->variables, this->precision, random, nullptr).value;
                    if (!value.Is_list()) {
                        return value.Get_number();
                    }
                    this->errors[i] = std::string(name) + " must be a number, not a list";
                } catch (const std::exception& e) {
                    this->errors[i] = std::string(name) + ": " + e.what();
                }
                return std::nullopt;
            };
            const std::optional<num::Number> from = end_value(*this->t_from[i], "t from");
            const std::optional<num::Number> to = from ? end_value(*this->t_to[i], "t to") : std::nullopt;
            if (from && to) {
                this->t_ranges[i] = std::pair(*from, *to);
            }
        }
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

    std::vector<std::int64_t> Plotter::Curve_points_needed(std::size_t function, const dGraph::View* view, const Screen_area* area) const {
        std::vector<std::int64_t> needed;
        const std::map<std::int64_t, Sample>& points = this->curve_samples[function];
        for (std::int64_t i = 0; i <= CURVE_END; i += CURVE_START_STEP) {
            if (!points.contains(i)) {
                needed.push_back(i);
            }
        }
        if (!needed.empty() || view == nullptr || area == nullptr || points.size() >= MAX_CURVE_POINTS) {
            return needed;
        }
        // The middle of two neighbors whose line is long on the screen (and may be seen), or where the curve stops
        const double margin_x = area->width;
        const double margin_y = area->height;
        auto before = points.begin();
        for (auto after = std::next(before); after != points.end() && points.size() + needed.size() < MAX_CURVE_POINTS; before = after, ++after) {
            const std::int64_t gap = after->first - before->first;
            const bool has_before = before->second.size() == 2;
            const bool has_after = after->second.size() == 2;
            if (gap < 2 || (!has_before && !has_after)) {
                continue;
            }
            bool split = true; // One has a value, the other not: find where the curve ends
            const auto screen = [&](const Sample& sample) {
                return std::pair(To_screen_x(*view, *area, sample[0]), To_screen_y(*view, *area, sample[1]));
            };
            if (has_before && has_after) {
                const auto [x1, y1] = screen(before->second);
                const auto [x2, y2] = screen(after->second);
                const bool may_be_seen = std::max(x1, x2) >= area->left - margin_x && std::min(x1, x2) <= area->left + area->width + margin_x
                                      && std::max(y1, y2) >= area->top - margin_y && std::min(y1, y2) <= area->top + area->height + margin_y;
                split = may_be_seen && std::hypot(x2 - x1, y2 - y1) > CURVE_SEGMENT_PIXELS;
            }
            if (split) {
                needed.push_back(before->first + gap / 2);
            }
        }
        return needed;
    }

    void Plotter::Request(const Sample_range& range, const dGraph::View* view, const Screen_area* area) {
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
            if (!this->trees[function] || this->curve_x[function]) {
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
        // Curves after the functions of x: they do not depend on the range
        std::vector<std::pair<std::size_t, std::int64_t>> curve_points;
        for (std::size_t function = 0; function < this->trees.size(); function++) {
            if (this->curve_x[function] && this->t_ranges[function]) {
                for (const std::int64_t index : this->Curve_points_needed(function, view, area)) {
                    curve_points.emplace_back(function, index);
                }
                count += this->curve_samples[function].size();
            }
        }
        count += curve_points.size();
        this->requested = count;
        this->missing = points.size() + curve_points.size();
        if (points.empty() && curve_points.empty() && !this->job) {
            return;
        }
        this->Stop_job(); // The old job worked on another range; what it finished is kept
        if (points.empty() && curve_points.empty()) {
            return;
        }
        // The middle of the screen first, so a slow curve grows from where one looks
        const std::int64_t middle = range.first + (range.last - range.first) / 2;
        std::ranges::stable_sort(points, [&](const auto& a, const auto& b) {
            return std::llabs(a.second - middle) < std::llabs(b.second - middle);
        });
        points.insert(points.end(), curve_points.begin(), curve_points.end());
        this->job_curve_points = std::move(curve_points);
        auto new_job = std::make_shared<Job>();
        new_job->trees = this->trees;
        new_job->curve_x = this->curve_x;
        new_job->t_ranges = this->t_ranges;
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
            if (function >= this->samples.size()) {
                continue;
            }
            if (this->curve_x[function]) {
                this->curve_samples[function][index] = std::move(finished[i]);
            } else {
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
        for (const auto& [function, index] : this->job_curve_points) {
            left += this->curve_samples[function].contains(index) ? 0 : 1;
        }
        for (std::size_t function = 0; function < this->trees.size(); function++) {
            if (!this->trees[function] || this->curve_x[function]) {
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
