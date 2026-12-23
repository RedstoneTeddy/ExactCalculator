#include "evaluation.hpp"

#include <cmath>
#include <limits>
#include <random>
#include <set>

#include "../language/language_error.hpp"
#include "../language/parser.hpp"
#include "../number/number_text.hpp"

// "Library-private" functions
namespace {
    using dLanguage::Node;
    using dLanguage::Node_kind;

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
}

namespace graph {

    void Add_sample_values(const lang::Value& value, Sample& sample) {
        if (value.Is_list()) {
            for (const lang::Value& item : value.Get_items()) {
                Add_sample_values(item, sample);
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

    void Add_exact_numbers(const lang::Value& value, std::vector<num::Number>& numbers) {
        if (value.Is_list()) {
            for (const lang::Value& item : value.Get_items()) {
                Add_exact_numbers(item, numbers);
            }
            return;
        }
        numbers.push_back(value.Get_number());
    }

    std::optional<double> Single_coordinate(const lang::Value& value) {
        if (value.Is_list() || value.Is_complex()) {
            return std::nullopt;
        }
        const double number = value.Get_number().To_double();
        return std::isfinite(number) ? std::optional<double>(number) : std::nullopt;
    }

    num::Number Curve_t(const std::pair<num::Number, num::Number>& range, std::int64_t index, std::int64_t end,
                        const dNumber::Precision& precision) {
        const num::Number part = num::Number::From_fraction(num::Make_fraction(num::BigInt(index), num::BigInt(end)), precision);
        return num::Add(range.first, num::Multiply(num::Subtract(range.second, range.first, precision), part, precision), precision);
    }

    void Restore_variable(lang::Variables& variables, const lang::Variables& console, const std::string& name) {
        const auto original = console.values.find(name);
        if (original != console.values.end()) {
            variables.values.insert_or_assign(name, original->second);
        } else {
            variables.values.erase(name);
        }
    }

    std::string Used_values(const std::vector<std::shared_ptr<const Node>>& trees, const lang::Variables& variables,
                            const std::vector<std::string>& graph_variables) {
        std::set<std::string> names;
        for (const auto& tree : trees) {
            if (tree) {
                Collect_names(*tree, names);
            }
        }
        std::set<std::string> done(graph_variables.begin(), graph_variables.end());
        std::string text;
        while (!names.empty()) {
            const std::string name = *names.begin();
            names.erase(names.begin());
            if (!done.insert(name).second) {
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

    std::shared_ptr<const Node> Parse_range_end(const std::string& text, const std::string& name) {
        try {
            return lang::Parse(text);
        } catch (const lang::Language_error& e) {
            throw std::runtime_error(name + ": " + lang::Mark_in_input(text, e.Get_span(), e.what()));
        }
    }

    std::optional<num::Number> Evaluate_range_end(const Node& tree, const lang::Variables& variables, const dNumber::Precision& precision,
                                                  const std::string& name, std::string& error) {
        const std::mt19937_64 random(0);
        try {
            const lang::Value value = lang::Evaluate(tree, variables, precision, random, nullptr).value;
            if (value.Is_list()) {
                error = name + " must be a number, not a list";
            } else if (value.Is_complex()) {
                error = name + " must be a real number, not a complex number";
            } else {
                return value.Get_number();
            }
        } catch (const std::exception& e) {
            error = name + ": " + e.what();
        }
        return std::nullopt;
    }
}
