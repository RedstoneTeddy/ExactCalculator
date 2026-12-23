#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_number.hpp"
#include "../language/evaluator.hpp"

// What the 2D and the 3D plotter both need to calculate their points (docs/PLAN.md, sections 8 and 8.1)

namespace graph {

    // The values of one function at one point: one for a number, more for a list ([Sin(x), Cos(x)] draws two curves).
    // Empty where there is no value (an error, like 1/0 or Sqrt(-1)). NaN for an item without a real value.
    using Sample = std::vector<double>;

    // Every number of "value" as a double, list items in order. A complex number or an infinite value gives NaN.
    void Add_sample_values(const lang::Value& value, Sample& sample);
    // Every number of "value" as it is (for the exact place of a marker)
    void Add_exact_numbers(const lang::Value& value, std::vector<num::Number>& numbers);
    // One coordinate of a curve: a list or a complex number has no place on a curve
    std::optional<double> Single_coordinate(const lang::Value& value);

    // t = from + (to - from) * index / end, exact when the ends are
    num::Number Curve_t(const std::pair<num::Number, num::Number>& range, std::int64_t index, std::int64_t end,
                        const dNumber::Precision& precision);

    // Gives "name" back the value it has in the console, or removes it: the x of one function must not reach the
    // next one, or a curve calculated after it
    void Restore_variable(lang::Variables& variables, const lang::Variables& console, const std::string& name);

    // Every name the trees use, also inside user functions they call, with its value or definition, as text. A
    // change of this text means the points must be calculated again. "graph_variables" (x, y) are left out.
    std::string Used_values(const std::vector<std::shared_ptr<const dLanguage::Node>>& trees, const lang::Variables& variables,
                            const std::vector<std::string>& graph_variables);

    // The variables of the console that the trees use and that are one real number, so a slider can change them
    // (docs/PLAN.md, section 8.3). Also inside user functions they call, but not their parameters, not names that
    // Sum or Integral bind ("k=1"), not "graph_variables" (x, y, t), not ans. Sorted.
    std::vector<std::string> Number_variables(const std::vector<std::shared_ptr<const dLanguage::Node>>& trees,
                                              const lang::Variables& variables, const std::vector<std::string>& graph_variables);

    // The tree of an end of a range, like "2*Pi" of "t from". Throws std::runtime_error "t from: <the marked error>".
    std::shared_ptr<const dLanguage::Node> Parse_range_end(const std::string& text, const std::string& name);
    // Its value with the variables of the console. Nothing, and "error" set ("t from: ..."), when it has no single
    // real value.
    std::optional<num::Number> Evaluate_range_end(const dLanguage::Node& tree, const lang::Variables& variables,
                                                  const dNumber::Precision& precision, const std::string& name, std::string& error);
}
