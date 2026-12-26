#include "plotter_3d.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <random>
#include <utility>

#include "../language/commands.hpp"
#include "../language/language_error.hpp"
#include "../number/cancel.hpp"

namespace graph {

    // One run of the thread: a list of points to calculate. The results are handed over in pieces.
    struct Plotter_3d::Job {
        struct Point {
            std::size_t function = 0;
            std::int64_t i = 0; // The index of x, of t for a curve, or of u for a parametric surface
            std::int64_t j = 0; // The index of y, or of v (not for a curve)
        };
        std::vector<std::shared_ptr<const dLanguage::Node>> trees_x;
        std::vector<std::shared_ptr<const dLanguage::Node>> trees_y;
        std::vector<std::shared_ptr<const dLanguage::Node>> trees_z;
        std::vector<std::optional<std::pair<num::Number, num::Number>>> t_ranges;
        std::vector<std::optional<std::array<std::pair<num::Number, num::Number>, 2>>> uv_ranges; // Parametric surfaces
        std::shared_ptr<const lang::Variables> variables;
        dNumber::Precision precision;
        Levels level;
        std::vector<Point> points;
        std::atomic<bool> cancel = false;

        std::mutex mutex;
        std::vector<Point> finished_points; // Protected by the mutex
        std::vector<Sample> finished_samples;
        std::size_t finished_count = 0;
        bool done = false;
    };
}

// "Library-private" functions
namespace {
    using dLanguage::Node;
    using graph::Sample;
    using Point = graph::Plotter_3d::Job::Point;

    constexpr std::size_t MAX_LEVELS = 6;                   // Zoom levels kept per surface
    constexpr std::size_t MAX_SAMPLES_PER_LEVEL = 400'000;  // More (after moving far) and the level starts empty
    constexpr std::size_t HAND_OVER_EVERY = 64;             // The thread hands over points in pieces of this size

    Sample Calculate_surface_point(const Node& tree, lang::Variables& variables, const dNumber::Precision& precision, graph::Levels level,
                                   std::int64_t i, std::int64_t j, const std::atomic<bool>* cancel) {
        variables.values.insert_or_assign(graph::SURFACE_X, lang::Value(graph::Sample_x_number(level.x, i)));
        variables.values.insert_or_assign(graph::SURFACE_Y, lang::Value(graph::Sample_x_number(level.y, j)));
        // The same random numbers at the same point, so Random() does not change on every redraw
        const std::mt19937_64 random(static_cast<std::uint64_t>(i) * 2654435761u + static_cast<std::uint64_t>(j) * 40503u
                                     + static_cast<std::uint64_t>(level.x) * 97u + static_cast<std::uint64_t>(level.y));
        Sample sample;
        try {
            graph::Add_sample_values(lang::Evaluate(tree, variables, precision, random, cancel).value, sample);
        } catch (const num::Cancelled_error&) {
            throw;
        } catch (const std::exception&) {
            sample.clear(); // 1/0, Sqrt(-1), ...: a hole here
        }
        return sample;
    }

    // {x, y, z} of a curve at one t (one for each item of a list), or empty where it has no value
    Sample Calculate_curve_point(const Node& x_tree, const Node& y_tree, const Node& z_tree, lang::Variables& variables,
                                 const dNumber::Precision& precision, const std::pair<num::Number, num::Number>& range,
                                 std::int64_t index, const std::atomic<bool>* cancel) {
        variables.values.insert_or_assign(graph::CURVE_VARIABLE, lang::Value(graph::Curve_t(range, index, graph::CURVE_END, precision)));
        const std::mt19937_64 random(static_cast<std::uint64_t>(index) * 2654435761u);
        try {
            std::vector<lang::Value> parts;
            for (const Node* tree : {&x_tree, &y_tree, &z_tree}) {
                parts.push_back(lang::Evaluate(*tree, variables, precision, random, cancel).value);
            }
            return graph::Curve_sample(parts);
        } catch (const num::Cancelled_error&) {
            throw;
        } catch (const std::exception&) {
            return Sample{};
        }
    }

    // {x, y, z} of a parametric surface at u index i, v index j, or empty where it has no value
    Sample Calculate_param_point(const Node& x_tree, const Node& y_tree, const Node& z_tree, lang::Variables& variables,
                                 const dNumber::Precision& precision, const std::array<std::pair<num::Number, num::Number>, 2>& ranges,
                                 std::int64_t i, std::int64_t j, const std::atomic<bool>* cancel) {
        variables.values.insert_or_assign(lang::SURFACE_U, lang::Value(graph::Curve_t(ranges[0], i, graph::PARAM_CELLS, precision)));
        variables.values.insert_or_assign(lang::SURFACE_V, lang::Value(graph::Curve_t(ranges[1], j, graph::PARAM_CELLS, precision)));
        const std::mt19937_64 random(static_cast<std::uint64_t>(i) * 2654435761u + static_cast<std::uint64_t>(j) * 40503u);
        try {
            const auto coordinate = [&](const Node& tree) {
                return graph::Single_coordinate(lang::Evaluate(tree, variables, precision, random, cancel).value);
            };
            const std::optional<double> x = coordinate(x_tree);
            const std::optional<double> y = coordinate(y_tree);
            const std::optional<double> z = coordinate(z_tree);
            return x && y && z ? Sample{*x, *y, *z} : Sample{};
        } catch (const num::Cancelled_error&) {
            throw;
        } catch (const std::exception&) {
            return Sample{};
        }
    }

    void Run_job(const std::shared_ptr<graph::Plotter_3d::Job>& job) {
        lang::Variables variables = *job->variables; // Own copy: x, y and t change for every point
        std::vector<Point> points;
        std::vector<Sample> samples;
        const auto hand_over = [&] {
            const std::lock_guard lock(job->mutex);
            for (std::size_t k = 0; k < points.size(); k++) {
                job->finished_points.push_back(points[k]);
                job->finished_samples.push_back(std::move(samples[k]));
            }
            job->finished_count += points.size();
            points.clear();
            samples.clear();
        };
        try {
            for (const Point& point : job->points) {
                if (job->uv_ranges[point.function]) {
                    samples.push_back(Calculate_param_point(*job->trees_x[point.function], *job->trees_y[point.function],
                                                            *job->trees_z[point.function], variables, job->precision,
                                                            *job->uv_ranges[point.function], point.i, point.j, &job->cancel));
                    graph::Restore_variable(variables, *job->variables, lang::SURFACE_U);
                    graph::Restore_variable(variables, *job->variables, lang::SURFACE_V);
                } else if (job->trees_x[point.function]) {
                    samples.push_back(Calculate_curve_point(*job->trees_x[point.function], *job->trees_y[point.function],
                                                            *job->trees_z[point.function], variables, job->precision,
                                                            *job->t_ranges[point.function], point.i, &job->cancel));
                    graph::Restore_variable(variables, *job->variables, graph::CURVE_VARIABLE);
                } else {
                    samples.push_back(Calculate_surface_point(*job->trees_z[point.function], variables, job->precision, job->level,
                                                              point.i, point.j, &job->cancel));
                    graph::Restore_variable(variables, *job->variables, graph::SURFACE_X);
                    graph::Restore_variable(variables, *job->variables, graph::SURFACE_Y);
                }
                points.push_back(point);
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

    // The first multiple of "step" from "value" on
    std::int64_t First_multiple(std::int64_t value, std::int64_t step) {
        const std::int64_t rest = ((value % step) + step) % step;
        return rest == 0 ? value : value + (step - rest);
    }
}

namespace graph {

    Plotter_3d::~Plotter_3d() {
        this->Stop_job();
    }

    void Plotter_3d::Parse_inputs(const std::vector<Function_input>& functions) {
        const std::size_t count = functions.size();
        this->trees_x.assign(count, nullptr);
        this->trees_y.assign(count, nullptr);
        this->trees_z.assign(count, nullptr);
        this->t_from.assign(count, nullptr);
        this->t_to.assign(count, nullptr);
        this->parametric.assign(count, false);
        this->uv_ends.assign(count, {});
        this->parse_errors.assign(count, "");
        for (std::size_t k = 0; k < count; k++) {
            const std::string& text = functions[k].text;
            if (text.find_first_not_of(" \t") == std::string::npos) {
                continue;
            }
            try {
                const lang::Graph_trees parsed = lang::Parse_graph_function(text, true);
                if (parsed.Has_definition()) {
                    const Node* definition = parsed.z.get();
                    for (const auto& tree : {parsed.x, parsed.y}) {
                        if (tree && tree->kind == dLanguage::Node_kind::DEFINE) {
                            definition = tree.get();
                        }
                    }
                    throw lang::Language_error("Define functions in the console, then draw them here: f(x, y)", definition->operator_span);
                }
                if (parsed.Is_parametric_surface()) {
                    this->uv_ends[k] = {Parse_range_end(functions[k].u_from, "u from"), Parse_range_end(functions[k].u_to, "u to"),
                                        Parse_range_end(functions[k].v_from, "v from"), Parse_range_end(functions[k].v_to, "v to")};
                    this->parametric[k] = true;
                    this->trees_x[k] = parsed.x;
                    this->trees_y[k] = parsed.y;
                } else if (parsed.Is_space_curve()) {
                    this->t_from[k] = Parse_range_end(functions[k].t_from, "t from");
                    this->t_to[k] = Parse_range_end(functions[k].t_to, "t to");
                    this->trees_x[k] = parsed.x;
                    this->trees_y[k] = parsed.y;
                }
                this->trees_z[k] = parsed.z;
            } catch (const lang::Language_error& e) {
                this->parse_errors[k] = lang::Mark_in_input(text, e.Get_span(), e.what());
            } catch (const std::runtime_error& e) {
                this->parse_errors[k] = e.what(); // An end of t, u or v
            }
            if (!this->parse_errors[k].empty()) {
                this->parametric[k] = false;
                this->trees_x[k] = nullptr;
                this->trees_y[k] = nullptr;
                this->trees_z[k] = nullptr;
            }
        }
        this->errors = this->parse_errors;
    }

    void Plotter_3d::Set_input(const std::vector<Function_input>& functions, const std::string& z_from, const std::string& z_to,
                               std::shared_ptr<const lang::Variables> new_variables, const dNumber::Precision& new_precision) {
        const bool same_functions = this->has_input && functions == this->inputs
                                 && new_precision.significant_digits == this->precision.significant_digits
                                 && new_precision.guard_digits == this->precision.guard_digits;
        const std::string new_z_texts = z_from + "\n" + z_to;
        const bool same_z = this->has_input && new_z_texts == this->z_texts;
        if (same_functions && same_z && new_variables == this->variables) {
            return; // The usual case: nothing changed since the last frame
        }
        if (!same_functions) {
            // First the thread: what it finished is filed with the old functions, before they are replaced
            this->Stop_job();
            this->inputs = functions;
            this->precision = new_precision;
            this->Parse_inputs(functions);
        }
        if (!same_z) {
            this->z_texts = new_z_texts;
            this->z_parse_error.clear();
            const auto parse = [&](const std::string& text, const char* name) -> std::shared_ptr<const Node> {
                if (text.find_first_not_of(" \t") == std::string::npos) {
                    return nullptr; // Automatic
                }
                try {
                    return Parse_range_end(text, name);
                } catch (const std::runtime_error& e) {
                    this->z_parse_error = e.what();
                    return nullptr;
                }
            };
            this->z_from_tree = parse(z_from, "z from");
            this->z_to_tree = parse(z_to, "z to");
        }
        const bool same_variables = new_variables == this->variables;
        this->variables = std::move(new_variables);
        if (!same_z || !same_variables || !same_functions) {
            this->Evaluate_z_range();
        }
        // What the functions use: a surface does not see the x and y of the console, a curve not its t, a
        // parametric surface not its u and v
        std::vector<std::shared_ptr<const Node>> surface_trees;
        std::vector<std::shared_ptr<const Node>> curve_trees;
        std::vector<std::shared_ptr<const Node>> param_trees;
        std::vector<std::shared_ptr<const Node>> end_trees; // Ends of t, u and v see everything
        for (std::size_t k = 0; k < this->trees_z.size(); k++) {
            if (this->parametric[k]) {
                param_trees.insert(param_trees.end(), {this->trees_x[k], this->trees_y[k], this->trees_z[k]});
                end_trees.insert(end_trees.end(), this->uv_ends[k].begin(), this->uv_ends[k].end());
            } else if (this->trees_x[k]) {
                curve_trees.insert(curve_trees.end(), {this->trees_x[k], this->trees_y[k], this->trees_z[k]});
            } else {
                surface_trees.push_back(this->trees_z[k]);
            }
            end_trees.insert(end_trees.end(), {this->t_from[k], this->t_to[k]});
        }
        const std::vector<std::string> surface_names{SURFACE_X, SURFACE_Y};
        const std::vector<std::string> curve_names{CURVE_VARIABLE};
        const std::vector<std::string> param_names{lang::SURFACE_U, lang::SURFACE_V};
        const std::vector<std::string> no_names;
        const std::array groups{std::pair(&surface_trees, &surface_names), std::pair(&curve_trees, &curve_names),
                                std::pair(&param_trees, &param_names), std::pair(&end_trees, &no_names)};
        std::string used;
        if (this->variables) {
            for (const auto& [trees, names] : groups) {
                used += Used_values(*trees, *this->variables, *names) + "|";
            }
        }
        if (!same_functions || used != this->used_values) {
            this->used_values = used;
            // A curve that does not read t, like (1, 2, 3) or lists of points: the same at every t
            this->curve_fixed.assign(this->trees_z.size(), false);
            for (std::size_t i = 0; i < this->trees_z.size() && this->variables; i++) {
                this->curve_fixed[i] = this->Is_curve(i)
                                    && !Reads_name({this->trees_x[i], this->trees_y[i], this->trees_z[i]}, *this->variables, CURVE_VARIABLE);
            }
            this->Start_over(same_functions);
            this->slider_names.clear();
            if (this->variables) {
                for (const auto& [trees, names] : groups) {
                    const std::vector<std::string> found = Number_variables(*trees, *this->variables, *names);
                    this->slider_names.insert(this->slider_names.end(), found.begin(), found.end());
                }
                std::ranges::sort(this->slider_names);
                const auto [first, last] = std::ranges::unique(this->slider_names);
                this->slider_names.erase(first, last);
            }
        }
        this->has_input = true;
    }

    void Plotter_3d::Evaluate_z_range() {
        this->z_error = this->z_parse_error;
        this->z_from_value.reset();
        this->z_to_value.reset();
        if (!this->z_error.empty() || !this->variables) {
            return;
        }
        const auto value = [&](const std::shared_ptr<const Node>& tree, const char* name) -> std::optional<double> {
            if (!tree || !this->z_error.empty()) {
                return std::nullopt;
            }
            const std::optional<num::Number> number = Evaluate_range_end(*tree, *this->variables, this->precision, name, this->z_error);
            if (!number) {
                return std::nullopt;
            }
            const double result = number->To_double();
            if (!std::isfinite(result)) {
                this->z_error = std::string(name) + " is too big";
                return std::nullopt;
            }
            return result;
        };
        const std::optional<double> from = value(this->z_from_tree, "z from");
        const std::optional<double> to = value(this->z_to_tree, "z to");
        if (!this->z_error.empty()) {
            return;
        }
        if (from && to && !(*from < *to)) {
            this->z_error = "z from must be smaller than z to";
            return;
        }
        this->z_from_value = from;
        this->z_to_value = to;
    }

    bool Plotter_3d::Is_surface(std::size_t function) const {
        return function < this->trees_z.size() && this->trees_z[function] && !this->trees_x[function];
    }

    bool Plotter_3d::Is_curve(std::size_t function) const {
        return function < this->trees_x.size() && this->trees_x[function] != nullptr && !this->parametric[function];
    }

    bool Plotter_3d::Is_parametric(std::size_t function) const {
        return function < this->parametric.size() && this->parametric[function];
    }

    void Plotter_3d::Drop_previous() {
        this->previous_samples.clear();
        this->previous_curve_samples.clear();
        this->previous_param_samples.clear();
    }

    void Plotter_3d::Start_over(bool keep_old) {
        this->Update(); // A job that is done: its points are a whole picture
        this->Stop_job();
        if (keep_old && this->previous_samples.size() == this->samples.size()) {
            // A picture is still coming: its new points over the old ones
            for (std::size_t function = 0; function < this->samples.size(); function++) {
                for (auto& [level, points] : this->samples[function]) {
                    for (auto& [index, sample] : points) {
                        this->previous_samples[function][level].insert_or_assign(index, std::move(sample));
                    }
                }
                for (auto& [index, sample] : this->curve_samples[function]) {
                    this->previous_curve_samples[function].insert_or_assign(index, std::move(sample));
                }
                for (auto& [index, sample] : this->param_samples[function]) {
                    this->previous_param_samples[function].insert_or_assign(index, std::move(sample));
                }
            }
        } else if (keep_old) {
            this->previous_samples = std::move(this->samples);
            this->previous_curve_samples = std::move(this->curve_samples);
            this->previous_param_samples = std::move(this->param_samples);
        } else {
            this->Drop_previous();
        }
        this->version++;
        this->samples.assign(this->trees_z.size(), {});
        this->curve_samples.assign(this->trees_z.size(), {});
        this->param_samples.assign(this->trees_z.size(), {});
        this->errors = this->parse_errors;
        this->notes.assign(this->trees_z.size(), Function_note{});
        this->t_ranges.assign(this->trees_z.size(), std::nullopt);
        this->uv_ranges.assign(this->trees_z.size(), std::nullopt);
        for (std::size_t k = 0; k < this->trees_z.size(); k++) {
            if (!this->trees_x[k] || !this->variables) {
                continue;
            }
            if (this->parametric[k]) {
                const std::array<const char*, 4> names{"u from", "u to", "v from", "v to"};
                std::vector<num::Number> ends;
                for (std::size_t e = 0; e < 4 && ends.size() == e; e++) {
                    if (const auto end = Evaluate_range_end(*this->uv_ends[k][e], *this->variables, this->precision, names[e], this->errors[k])) {
                        ends.push_back(*end);
                    }
                }
                if (ends.size() == 4) {
                    this->uv_ranges[k] = std::array{std::pair(ends[0], ends[1]), std::pair(ends[2], ends[3])};
                }
                continue;
            }
            const std::optional<num::Number> from = Evaluate_range_end(*this->t_from[k], *this->variables, this->precision, "t from", this->errors[k]);
            const std::optional<num::Number> to = from ? Evaluate_range_end(*this->t_to[k], *this->variables, this->precision, "t to", this->errors[k])
                                                       : std::nullopt;
            if (from && to) {
                this->t_ranges[k] = std::pair(*from, *to);
            }
        }
        for (std::size_t k = 0; k < this->trees_z.size() && this->variables; k++) {
            if (this->trees_z[k]) {
                this->Check_names(k); // After the ends: an error of them comes first
            }
        }
        this->level_order.clear();
        this->missing = 0;
    }

    void Plotter_3d::Check_names(std::size_t function) {
        if (!this->errors[function].empty()) {
            return;
        }
        const std::string& text = this->inputs[function].text;
        std::vector<lang::Graph_part> parts;
        if (!this->trees_x[function]) {
            parts.push_back(lang::Graph_part{this->trees_z[function].get(), 0});
        } else if (const auto points = lang::Split_point(text); points && points->size() == 3) {
            // The spans of a tree start at its part
            const std::array trees{this->trees_x[function].get(), this->trees_y[function].get(), this->trees_z[function].get()};
            for (std::size_t p = 0; p < trees.size(); p++) {
                parts.push_back(lang::Graph_part{trees[p], (*points)[p].start});
            }
        }
        // u and v that the function reads and the console has: hidden in a surface, used by a curve. Said in a note.
        std::vector<std::string> uv = lang::Read_names(parts, {lang::SURFACE_U, lang::SURFACE_V});
        const bool reads_uv = !uv.empty();
        std::erase_if(uv, [&](const std::string& name) { return !this->variables->values.contains(name); });
        const std::string names = uv.size() == 2 ? uv[0] + " and " + uv[1] : uv.empty() ? "" : uv[0];
        if (this->parametric[function]) {
            this->errors[function] = lang::Undefined_name_error(text, parts, *this->variables, {lang::SURFACE_U, lang::SURFACE_V},
                                                                lang::PARAMETRIC_HINT);
            if (!uv.empty()) {
                this->notes[function] = Function_note{
                    names + (uv.size() == 2 ? " are parameters here, not the variables of the console" : " is a parameter here, not the variable of the console"),
                    "In a parametric surface, u and v run over their ranges below, so the " + names + " of the console is not used here. "
                    "To use that value, give it another name in the console."};
            }
        } else if (this->trees_x[function]) {
            this->errors[function] = lang::Undefined_name_error(text, parts, *this->variables, {CURVE_VARIABLE},
                                                                reads_uv ? lang::CURVE_UV_HINT : "");
            if (!uv.empty() && this->errors[function].empty()) {
                this->notes[function] = Function_note{
                    "A curve in t; " + names + (uv.size() == 2 ? " are variables of the console" : " is the variable of the console"),
                    "This point reads t, so it is a curve, and " + names + " comes from the console (a slider can change it). "
                    "For a surface, use u and v as its parameters instead of t."};
            }
        } else {
            this->errors[function] = lang::Undefined_name_error(text, parts, *this->variables, {SURFACE_X, SURFACE_Y});
        }
    }

    void Plotter_3d::Stop_job() {
        if (this->job) {
            this->job->cancel = true;
        }
        if (this->thread.joinable()) {
            this->thread.join(); // Quick: the evaluator checks the flag at every step
        }
        this->Take_results();
        this->job.reset();
    }

    void Plotter_3d::Use_level(Levels level) {
        std::erase(this->level_order, level);
        this->level_order.push_back(level);
        while (this->level_order.size() > MAX_LEVELS) {
            const Levels oldest = this->level_order.front();
            this->level_order.erase(this->level_order.begin());
            for (auto& levels : this->samples) {
                levels.erase(oldest);
            }
        }
    }

    std::vector<std::int64_t> Plotter_3d::Curve_points_needed(std::size_t function, const Box_3d* box) const {
        std::vector<std::int64_t> needed;
        const std::map<std::int64_t, Sample>& points = this->curve_samples[function];
        if (function < this->curve_fixed.size() && this->curve_fixed[function]) {
            if (!points.contains(0)) {
                needed.push_back(0); // The only point it needs
            }
            return needed;
        }
        for (std::int64_t k = 0; k <= CURVE_END; k += CURVE_START_STEP) {
            if (!points.contains(k)) {
                needed.push_back(k);
            }
        }
        if (!needed.empty() || box == nullptr || points.size() >= MAX_CURVE_POINTS) {
            return needed;
        }
        // The middle of two neighbors that are far apart in the box (and may be seen), or where the curve stops
        auto before = points.begin();
        for (auto after = std::next(before); after != points.end() && points.size() + needed.size() < MAX_CURVE_POINTS; before = after, ++after) {
            const std::int64_t gap = after->first - before->first;
            if (gap < 2) {
                continue;
            }
            // Each item of a list is a curve of its own
            bool split = false;
            const std::size_t items = std::max(Curve_item_count(before->second, 3), Curve_item_count(after->second, 3));
            for (std::size_t item = 0; item < items && !split; item++) {
                const bool has_before = Has_curve_item(before->second, 3, item);
                const bool has_after = Has_curve_item(after->second, 3, item);
                if (has_before != has_after) {
                    split = true; // One has a value, the other not: find where the curve ends
                } else if (has_before) {
                    const Vec3 a{before->second[3 * item], before->second[3 * item + 1], before->second[3 * item + 2]};
                    const Vec3 b{after->second[3 * item], after->second[3 * item + 1], after->second[3 * item + 2]};
                    const Vec3 scaled_a = To_scaled(*box, a);
                    const Vec3 scaled_b = To_scaled(*box, b);
                    const double length = std::hypot(scaled_b.x - scaled_a.x, scaled_b.y - scaled_a.y, scaled_b.z - scaled_a.z);
                    split = length > CURVE_SEGMENT_3D && Clip_line_to_box(a, b, *box).has_value();
                }
            }
            if (split) {
                needed.push_back(before->first + gap / 2);
            }
        }
        return needed;
    }

    void Plotter_3d::Request(const Grid_3d& grid, const Box_3d* box) {
        if (!this->has_input || !this->variables) {
            return;
        }
        this->Update();
        if (this->job && this->job_grid == grid) {
            return; // Already working on this
        }
        std::vector<Point> surface_points;
        if (!grid.Is_empty()) {
            this->Use_level(grid.level);
            for (std::size_t function = 0; function < this->trees_z.size(); function++) {
                if (!this->Is_surface(function)) {
                    continue;
                }
                Level_samples& level = this->samples[function][grid.level];
                if (level.size() > MAX_SAMPLES_PER_LEVEL) {
                    level.clear();
                }
                for (std::int64_t i = grid.first_x; i <= grid.last_x; i++) {
                    for (std::int64_t j = grid.first_y; j <= grid.last_y; j++) {
                        if (!level.contains({i, j})) {
                            surface_points.push_back(Point{function, i, j});
                        }
                    }
                }
            }
        }
        // Coarse points first, and of the same coarseness the middle first, so a rough surface appears at once
        const std::int64_t middle_x = grid.first_x + (grid.last_x - grid.first_x) / 2;
        const std::int64_t middle_y = grid.first_y + (grid.last_y - grid.first_y) / 2;
        std::ranges::stable_sort(surface_points, [&](const Point& a, const Point& b) {
            const int coarse_a = Coarseness(a.i, a.j);
            const int coarse_b = Coarseness(b.i, b.j);
            if (coarse_a != coarse_b) {
                return coarse_a > coarse_b;
            }
            return std::max(std::llabs(a.i - middle_x), std::llabs(a.j - middle_y))
                 < std::max(std::llabs(b.i - middle_x), std::llabs(b.j - middle_y));
        });
        // Parametric surfaces: their whole lattice, coarse points first (they do not depend on the view)
        std::vector<Point> param_points;
        for (std::size_t function = 0; function < this->trees_z.size(); function++) {
            if (!this->Is_parametric(function) || !this->uv_ranges[function]) {
                continue;
            }
            const Level_samples& done = this->param_samples[function];
            for (std::int64_t i = 0; i <= PARAM_CELLS; i++) {
                for (std::int64_t j = 0; j <= PARAM_CELLS; j++) {
                    if (!done.contains({i, j})) {
                        param_points.push_back(Point{function, i, j});
                    }
                }
            }
        }
        std::ranges::stable_sort(param_points, [](const Point& a, const Point& b) {
            return Coarseness(a.i, a.j) > Coarseness(b.i, b.j);
        });
        // Curves: their first points before the surfaces (they are few), more points after them
        std::vector<Point> curve_start;
        std::vector<Point> curve_more;
        for (std::size_t function = 0; function < this->trees_z.size(); function++) {
            if (!this->Is_curve(function) || !this->t_ranges[function]) {
                continue;
            }
            const bool started = this->curve_samples[function].size() >= static_cast<std::size_t>(CURVE_END / CURVE_START_STEP + 1);
            for (const std::int64_t index : this->Curve_points_needed(function, box)) {
                (started ? curve_more : curve_start).push_back(Point{function, index, 0});
            }
        }
        std::vector<Point> points = std::move(curve_start);
        points.insert(points.end(), param_points.begin(), param_points.end());
        points.insert(points.end(), surface_points.begin(), surface_points.end());
        points.insert(points.end(), curve_more.begin(), curve_more.end());
        if (points.empty() && !this->job) {
            this->missing = 0;
            this->Drop_previous(); // All the new points are there
            return;
        }
        this->Stop_job(); // The old job worked on another grid; what it finished is kept
        this->missing = points.size();
        if (points.empty()) {
            return;
        }
        auto new_job = std::make_shared<Job>();
        new_job->trees_x = this->trees_x;
        new_job->trees_y = this->trees_y;
        new_job->trees_z = this->trees_z;
        new_job->t_ranges = this->t_ranges;
        new_job->uv_ranges = this->uv_ranges;
        new_job->variables = this->variables;
        new_job->precision = this->precision;
        new_job->level = grid.level;
        new_job->points = std::move(points);
        this->job = new_job;
        this->job_grid = grid;
        this->thread = std::thread(Run_job, new_job);
    }

    void Plotter_3d::Take_results() {
        if (!this->job) {
            return;
        }
        std::vector<Point> points;
        std::vector<Sample> finished;
        {
            const std::lock_guard lock(this->job->mutex);
            points.swap(this->job->finished_points);
            finished.swap(this->job->finished_samples);
        }
        for (std::size_t k = 0; k < points.size(); k++) {
            const Point& point = points[k];
            if (point.function >= this->samples.size()) {
                continue;
            }
            if (this->parametric[point.function]) {
                this->param_samples[point.function][{point.i, point.j}] = std::move(finished[k]);
            } else if (this->trees_x[point.function]) {
                this->curve_samples[point.function][point.i] = std::move(finished[k]);
            } else {
                this->samples[point.function][this->job->level][{point.i, point.j}] = std::move(finished[k]);
            }
        }
    }

    void Plotter_3d::Update() {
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
            this->Drop_previous();
        }
    }

    const Sample* Plotter_3d::Find(std::size_t function, Levels level, std::int64_t i, std::int64_t j) const {
        const auto find_in = [&](const std::vector<std::map<Levels, Level_samples>>& all) -> const Sample* {
            if (function >= all.size()) {
                return nullptr;
            }
            const auto found_level = all[function].find(level);
            if (found_level == all[function].end()) {
                return nullptr;
            }
            const auto found = found_level->second.find({i, j});
            return found == found_level->second.end() ? nullptr : &found->second;
        };
        const Sample* found = find_in(this->samples);
        return found != nullptr ? found : find_in(this->previous_samples);
    }

    std::optional<int> Plotter_3d::Get_done_step(std::size_t function, const Grid_3d& grid) const {
        if (!this->Is_surface(function) || grid.Is_empty()) {
            return std::nullopt;
        }
        for (int step = 1; step <= COARSEST_STEP_3D; step *= 2) {
            const std::int64_t first_x = First_multiple(grid.first_x, step);
            const std::int64_t first_y = First_multiple(grid.first_y, step);
            if (first_x > grid.last_x || first_y > grid.last_y) {
                continue; // No point of this step in the grid
            }
            bool complete = true;
            for (std::int64_t i = first_x; i <= grid.last_x && complete; i += step) {
                for (std::int64_t j = first_y; j <= grid.last_y && complete; j += step) {
                    complete = this->Find(function, grid.level, i, j) != nullptr;
                }
            }
            if (complete) {
                return step;
            }
        }
        return std::nullopt;
    }

    const std::map<std::int64_t, Sample>* Plotter_3d::Find_curve(std::size_t function) const {
        if (!this->Is_curve(function) || function >= this->curve_samples.size()) {
            return nullptr;
        }
        // While the new points come: the whole old curve, not half of each
        if (function < this->previous_curve_samples.size() && !this->previous_curve_samples[function].empty()) {
            return &this->previous_curve_samples[function];
        }
        return &this->curve_samples[function];
    }

    const Sample* Plotter_3d::Find_param(std::size_t function, std::int64_t i, std::int64_t j) const {
        if (!this->Is_parametric(function)) {
            return nullptr;
        }
        for (const auto* all : {&this->param_samples, &this->previous_param_samples}) {
            if (function < all->size()) {
                const auto found = (*all)[function].find({i, j});
                if (found != (*all)[function].end()) {
                    return &found->second;
                }
            }
        }
        return nullptr;
    }

    std::optional<int> Plotter_3d::Get_param_done_step(std::size_t function) const {
        if (!this->Is_parametric(function)) {
            return std::nullopt;
        }
        for (int step = 1; step <= COARSEST_STEP_3D; step *= 2) {
            bool complete = true;
            for (std::int64_t i = 0; i <= PARAM_CELLS && complete; i += step) {
                for (std::int64_t j = 0; j <= PARAM_CELLS && complete; j += step) {
                    complete = this->Find_param(function, i, j) != nullptr;
                }
            }
            if (complete) {
                return step;
            }
        }
        return std::nullopt;
    }

    double Plotter_3d::Get_progress() const {
        if (!this->job || this->missing == 0) {
            return 1.0;
        }
        const std::lock_guard lock(this->job->mutex);
        return static_cast<double>(std::min(this->job->finished_count, this->missing)) / static_cast<double>(this->missing);
    }

    bool Plotter_3d::Wait(std::chrono::milliseconds timeout) {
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
