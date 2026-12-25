#include "implicit_3d.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <optional>
#include <random>
#include <utility>

#include "../language/language_error.hpp"
#include "../language/parser.hpp"
#include "../number/cancel.hpp"
#include "../number/number.hpp"
#include "evaluation.hpp"

namespace graph {

    // One run of the thread: every surface, lattice after lattice. The triangles are handed over after each lattice.
    struct Implicit_plotter::Job {
        std::vector<std::shared_ptr<const dLanguage::Node>> trees;
        std::shared_ptr<const lang::Variables> variables;
        dNumber::Precision precision;
        Box_3d box;
        std::atomic<bool> cancel = false;

        std::mutex mutex;
        std::vector<std::optional<std::vector<Triangle_3d>>> finished; // Protected by the mutex: new triangles of a surface
        double progress = 0.0;
        bool done = false;
    };
}

// "Library-private" functions
namespace {
    using dLanguage::Node;
    using graph::Box_3d;
    using graph::Triangle_3d;
    using graph::Vec3;

    const std::string X_NAME = "x";
    const std::string Y_NAME = "y";
    const std::string Z_NAME = "z";

    // The 6 tetrahedra of a cube around its diagonal from corner 0 to corner 7 (corner = dx + 2 dy + 4 dz). Next
    // cubes cut their common side along the same diagonal, so the triangles fit together.
    constexpr std::array<std::array<int, 4>, 6> TETRAHEDRA = {{{0, 1, 3, 7}, {0, 3, 2, 7}, {0, 2, 6, 7}, {0, 6, 4, 7}, {0, 4, 5, 7}, {0, 5, 1, 7}}};

    Vec3 Between(const Vec3& a, double value_a, const Vec3& b, double value_b) {
        const double t = value_a / (value_a - value_b);
        return Vec3{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
    }

    // The triangles of one tetrahedron: where the sign of its values changes
    void March_tetrahedron(const std::array<Vec3, 4>& points, const std::array<double, 4>& values, std::vector<Triangle_3d>& triangles) {
        std::array<int, 4> inside{};
        std::array<int, 4> outside{};
        int inside_count = 0;
        int outside_count = 0;
        for (int k = 0; k < 4; k++) {
            if (values[static_cast<std::size_t>(k)] < 0.0) {
                inside[static_cast<std::size_t>(inside_count++)] = k;
            } else {
                outside[static_cast<std::size_t>(outside_count++)] = k;
            }
        }
        const auto edge = [&](int a, int b) {
            return Between(points[static_cast<std::size_t>(a)], values[static_cast<std::size_t>(a)], points[static_cast<std::size_t>(b)],
                           values[static_cast<std::size_t>(b)]);
        };
        if (inside_count == 1 || inside_count == 3) {
            // One corner alone on its side: one triangle around it
            const int alone = inside_count == 1 ? inside[0] : outside[0];
            const std::array<int, 3> others = inside_count == 1 ? std::array<int, 3>{outside[0], outside[1], outside[2]}
                                                                : std::array<int, 3>{inside[0], inside[1], inside[2]};
            triangles.push_back({edge(alone, others[0]), edge(alone, others[1]), edge(alone, others[2])});
        } else if (inside_count == 2) {
            // Two on each side: a quadrilateral, as two triangles
            const Vec3 ac = edge(inside[0], outside[0]);
            const Vec3 ad = edge(inside[0], outside[1]);
            const Vec3 bd = edge(inside[1], outside[1]);
            const Vec3 bc = edge(inside[1], outside[0]);
            triangles.push_back({ac, ad, bd});
            triangles.push_back({ac, bd, bc});
        }
    }

    const dNumber::Precision EXACT_POWER{200, 0}; // Like graph_view.cpp: whole numbers times powers of 2 stay exact

    // The value of a lattice point as a number of the console: exactly the double
    num::Number Lattice_number(double from, double to, std::int64_t index) {
        const double value = from + (to - from) * static_cast<double>(index) / static_cast<double>(graph::IMPLICIT_CELLS);
        if (value == 0.0 || !std::isfinite(value)) {
            return num::Number::From_int(0);
        }
        int exponent = 0;
        const double mantissa = std::frexp(value, &exponent); // value = mantissa * 2^exponent, 0.5 <= |mantissa| < 1
        const auto whole = static_cast<std::int64_t>(std::ldexp(mantissa, 53));
        const num::Number power = num::Power(num::Number::From_int(2), num::Number::From_int(exponent - 53), EXACT_POWER);
        return num::Multiply(num::Number::From_int(whole), power, EXACT_POWER);
    }

    // One surface: the lattices one after the other. "hand_over" gets the triangles of each finished lattice.
    template <typename Hand_over, typename Progress>
    void Calculate_surface(const Node& tree, const graph::Implicit_plotter::Job& job, Hand_over hand_over, Progress progress) {
        constexpr std::int64_t cells = graph::IMPLICIT_CELLS;
        constexpr std::int64_t n = cells + 1;
        const Box_3d& box = job.box;
        std::array<std::vector<num::Number>, 3> axes;
        for (std::int64_t i = 0; i < n; i++) {
            axes[0].push_back(Lattice_number(box.x_min, box.x_max, i));
            axes[1].push_back(Lattice_number(box.y_min, box.y_max, i));
            axes[2].push_back(Lattice_number(box.z_min, box.z_max, i));
        }
        std::vector<double> values(static_cast<std::size_t>(n * n * n), std::numeric_limits<double>::quiet_NaN());
        std::vector<bool> known(values.size(), false);
        lang::Variables variables = *job.variables; // Own copy: x, y and z change for every point
        const auto at = [&](std::int64_t i, std::int64_t j, std::int64_t k) { return static_cast<std::size_t>(i + j * n + k * n * n); };
        const auto calculate = [&](std::int64_t i, std::int64_t j, std::int64_t k) {
            const std::size_t index = at(i, j, k);
            if (known[index]) {
                return;
            }
            variables.values.insert_or_assign(X_NAME, lang::Value(axes[0][static_cast<std::size_t>(i)]));
            variables.values.insert_or_assign(Y_NAME, lang::Value(axes[1][static_cast<std::size_t>(j)]));
            variables.values.insert_or_assign(Z_NAME, lang::Value(axes[2][static_cast<std::size_t>(k)]));
            const std::mt19937_64 random(index * 2654435761u);
            try {
                const std::optional<double> value
                    = graph::Single_coordinate(lang::Evaluate(tree, variables, job.precision, random, &job.cancel).value);
                values[index] = value.value_or(std::numeric_limits<double>::quiet_NaN());
            } catch (const num::Cancelled_error&) {
                throw;
            } catch (const std::exception&) {
                // No value here (1/0, Sqrt(-1)): NaN
            }
            known[index] = true;
        };

        // The first lattice: all of it
        std::int64_t step = graph::IMPLICIT_START_STEP;
        for (std::int64_t k = 0; k < n; k += step) {
            for (std::int64_t j = 0; j < n; j += step) {
                for (std::int64_t i = 0; i < n; i += step) {
                    calculate(i, j, k);
                }
            }
        }
        hand_over(graph::March_tetrahedra(values, known, cells, step, box));
        int level = 1;
        // Then finer, in the cubes of the lattice before where g changes its sign, or ends (no value at some corners),
        // and in the cubes next to them
        for (; step > 1; level++) {
            const std::int64_t coarse = step;
            step /= 2;
            const std::int64_t cubes = cells / coarse;
            std::vector<bool> marked(static_cast<std::size_t>(cubes * cubes * cubes), false);
            for (std::int64_t ck = 0; ck < cubes; ck++) {
                for (std::int64_t cj = 0; cj < cubes; cj++) {
                    for (std::int64_t ci = 0; ci < cubes; ci++) {
                        bool negative = false;
                        bool positive = false;
                        bool missing = false;
                        for (int corner = 0; corner < 8; corner++) {
                            const double value = values[at((ci + (corner & 1)) * coarse, (cj + ((corner >> 1) & 1)) * coarse,
                                                           (ck + ((corner >> 2) & 1)) * coarse)];
                            negative = negative || value < 0.0;
                            positive = positive || value >= 0.0;
                            missing = missing || std::isnan(value);
                        }
                        if (!((negative && positive) || (missing && (negative || positive)))) {
                            continue;
                        }
                        for (std::int64_t dk = -1; dk <= 1; dk++) {
                            for (std::int64_t dj = -1; dj <= 1; dj++) {
                                for (std::int64_t di = -1; di <= 1; di++) {
                                    const std::int64_t mi = ci + di;
                                    const std::int64_t mj = cj + dj;
                                    const std::int64_t mk = ck + dk;
                                    if (mi >= 0 && mj >= 0 && mk >= 0 && mi < cubes && mj < cubes && mk < cubes) {
                                        marked[static_cast<std::size_t>(mi + mj * cubes + mk * cubes * cubes)] = true;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            const auto marked_count = static_cast<double>(std::ranges::count(marked, true));
            double done = 0.0;
            for (std::int64_t ck = 0; ck < cubes; ck++) {
                for (std::int64_t cj = 0; cj < cubes; cj++) {
                    for (std::int64_t ci = 0; ci < cubes; ci++) {
                        if (!marked[static_cast<std::size_t>(ci + cj * cubes + ck * cubes * cubes)]) {
                            continue;
                        }
                        for (std::int64_t k = ck * coarse; k <= (ck + 1) * coarse; k += step) {
                            for (std::int64_t j = cj * coarse; j <= (cj + 1) * coarse; j += step) {
                                for (std::int64_t i = ci * coarse; i <= (ci + 1) * coarse; i += step) {
                                    calculate(i, j, k);
                                }
                            }
                        }
                        done += 1.0;
                        progress(level, done / marked_count);
                    }
                }
            }
            hand_over(graph::March_tetrahedra(values, known, cells, step, box));
        }
    }

    void Run_job(const std::shared_ptr<graph::Implicit_plotter::Job>& job) {
        std::size_t surfaces = 0;
        for (const auto& tree : job->trees) {
            surfaces += tree ? 1 : 0;
        }
        int levels = 1;
        for (std::int64_t step = graph::IMPLICIT_START_STEP; step > 1; step /= 2) {
            levels++;
        }
        try {
            std::size_t surface = 0;
            for (std::size_t function = 0; function < job->trees.size(); function++) {
                if (!job->trees[function]) {
                    continue;
                }
                const auto hand_over = [&](std::vector<Triangle_3d> triangles) {
                    const std::lock_guard lock(job->mutex);
                    job->finished[function] = std::move(triangles);
                };
                const auto progress = [&](int level, double part) {
                    const std::lock_guard lock(job->mutex);
                    job->progress = (static_cast<double>(surface) + (static_cast<double>(level) + part) / static_cast<double>(levels))
                                  / static_cast<double>(surfaces);
                };
                Calculate_surface(*job->trees[function], *job, hand_over, progress);
                surface++;
            }
        } catch (const num::Cancelled_error&) {
            // Keep what is done
        }
        const std::lock_guard lock(job->mutex);
        job->done = true;
    }
}

namespace graph {

    std::vector<Triangle_3d> March_tetrahedra(const std::vector<double>& values, const std::vector<bool>& known, std::int64_t cells,
                                              std::int64_t step, const Box_3d& box) {
        std::vector<Triangle_3d> triangles;
        const std::int64_t n = cells + 1;
        const auto at = [&](std::int64_t i, std::int64_t j, std::int64_t k) { return static_cast<std::size_t>(i + j * n + k * n * n); };
        const auto place = [&](std::int64_t i, std::int64_t j, std::int64_t k) {
            const auto part = [&](double from, double to, std::int64_t index) {
                return from + (to - from) * static_cast<double>(index) / static_cast<double>(cells);
            };
            return Vec3{part(box.x_min, box.x_max, i), part(box.y_min, box.y_max, j), part(box.z_min, box.z_max, k)};
        };
        std::array<Vec3, 8> corners;
        std::array<double, 8> corner_values{};
        for (std::int64_t k = 0; k + step <= cells; k += step) {
            for (std::int64_t j = 0; j + step <= cells; j += step) {
                for (std::int64_t i = 0; i + step <= cells; i += step) {
                    bool complete = true;
                    bool negative = false;
                    bool positive = false;
                    for (int corner = 0; corner < 8 && complete; corner++) {
                        const std::size_t index = at(i + (corner & 1) * step, j + ((corner >> 1) & 1) * step, k + ((corner >> 2) & 1) * step);
                        const double value = values[index];
                        complete = known[index] && !std::isnan(value);
                        negative = negative || value < 0.0;
                        positive = positive || value >= 0.0;
                        corner_values[static_cast<std::size_t>(corner)] = value;
                    }
                    if (!complete || !negative || !positive) {
                        continue; // No value at a corner, or no change of the sign: no surface here
                    }
                    for (int corner = 0; corner < 8; corner++) {
                        corners[static_cast<std::size_t>(corner)]
                            = place(i + (corner & 1) * step, j + ((corner >> 1) & 1) * step, k + ((corner >> 2) & 1) * step);
                    }
                    for (const std::array<int, 4>& tetrahedron : TETRAHEDRA) {
                        std::array<Vec3, 4> points;
                        std::array<double, 4> tetrahedron_values{};
                        for (std::size_t m = 0; m < 4; m++) {
                            points[m] = corners[static_cast<std::size_t>(tetrahedron[m])];
                            tetrahedron_values[m] = corner_values[static_cast<std::size_t>(tetrahedron[m])];
                        }
                        March_tetrahedron(points, tetrahedron_values, triangles);
                    }
                }
            }
        }
        return triangles;
    }

    Implicit_plotter::~Implicit_plotter() {
        this->Stop_job();
    }

    void Implicit_plotter::Set_input(const std::vector<std::string>& differences, std::shared_ptr<const lang::Variables> new_variables,
                                     const dNumber::Precision& new_precision) {
        const bool same_texts = differences == this->inputs && new_precision.significant_digits == this->precision.significant_digits
                             && new_precision.guard_digits == this->precision.guard_digits;
        if (same_texts && new_variables == this->variables) {
            return; // The usual case: nothing changed since the last frame
        }
        if (!same_texts) {
            this->Stop_job();
            this->inputs = differences;
            this->precision = new_precision;
            this->trees.assign(differences.size(), nullptr);
            this->errors.assign(differences.size(), "");
            for (std::size_t i = 0; i < differences.size(); i++) {
                if (differences[i].find_first_not_of(" \t") == std::string::npos) {
                    continue;
                }
                try {
                    this->trees[i] = lang::Parse(differences[i]);
                } catch (const lang::Language_error& e) {
                    this->errors[i] = lang::Mark_in_input(differences[i], e.Get_span(), e.what());
                }
            }
        }
        this->variables = std::move(new_variables);
        const std::vector<std::string> names{X_NAME, Y_NAME, Z_NAME};
        const std::string used = this->variables ? Used_values(this->trees, *this->variables, names) : "";
        if (!same_texts || used != this->used_values) {
            this->used_values = used;
            this->slider_names = this->variables ? Number_variables(this->trees, *this->variables, names) : std::vector<std::string>{};
            this->Start();
        }
    }

    bool Implicit_plotter::Has_surface(std::size_t function) const {
        return function < this->trees.size() && this->trees[function] != nullptr;
    }

    void Implicit_plotter::Request(const Box_3d& new_box) {
        const bool same = this->has_box && new_box.x_min == this->box.x_min && new_box.x_max == this->box.x_max
                       && new_box.y_min == this->box.y_min && new_box.y_max == this->box.y_max && new_box.z_min == this->box.z_min
                       && new_box.z_max == this->box.z_max;
        if (same) {
            return;
        }
        this->box = new_box;
        this->has_box = true;
        this->Start();
    }

    void Implicit_plotter::Start() {
        this->Stop_job();
        this->triangles.resize(this->trees.size());
        for (std::size_t i = 0; i < this->trees.size(); i++) {
            if (!this->trees[i]) {
                this->triangles[i].clear(); // No surface: nothing to keep
            }
        }
        this->stale = true;
        this->version++;
        if (!this->has_box || !this->variables || std::ranges::none_of(this->trees, [](const auto& tree) { return tree != nullptr; })) {
            return;
        }
        auto new_job = std::make_shared<Job>();
        new_job->trees = this->trees;
        new_job->variables = this->variables;
        new_job->precision = this->precision;
        new_job->box = this->box;
        new_job->finished.resize(this->trees.size());
        this->job = new_job;
        this->thread = std::thread(Run_job, new_job);
    }

    void Implicit_plotter::Stop_job() {
        if (this->job) {
            this->job->cancel = true;
        }
        if (this->thread.joinable()) {
            this->thread.join(); // Quick: the evaluator checks the flag at every step
        }
        this->Take_results();
        this->job.reset();
    }

    void Implicit_plotter::Take_results() {
        if (!this->job) {
            return;
        }
        const std::lock_guard lock(this->job->mutex);
        for (std::size_t i = 0; i < this->job->finished.size() && i < this->triangles.size(); i++) {
            if (this->job->finished[i]) {
                if (this->stale) {
                    // The first new triangles: the old ones of every surface go, so nothing old stays mixed in
                    for (std::vector<Triangle_3d>& old : this->triangles) {
                        old.clear();
                    }
                    this->stale = false;
                }
                this->triangles[i] = std::move(*this->job->finished[i]);
                this->job->finished[i].reset();
                this->version++;
            }
        }
    }

    void Implicit_plotter::Update() {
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

    const std::vector<Triangle_3d>* Implicit_plotter::Find_triangles(std::size_t function) const {
        if (!this->Has_surface(function) || function >= this->triangles.size()) {
            return nullptr;
        }
        return &this->triangles[function];
    }

    double Implicit_plotter::Get_progress() const {
        if (!this->job) {
            return 1.0;
        }
        const std::lock_guard lock(this->job->mutex);
        return std::clamp(this->job->progress, 0.0, 1.0);
    }

    bool Implicit_plotter::Wait(std::chrono::milliseconds timeout) {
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
