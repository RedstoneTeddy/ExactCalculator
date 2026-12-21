#include "evaluator.hpp"

#include <algorithm>
#include <stdexcept>

#include "../functions/builtins.hpp"
#include "../number/cancel.hpp"
#include "../number/number_text.hpp"
#include "language_error.hpp"

// "Library-private" functions
namespace {
    using dLanguage::Node;
    using dLanguage::Node_kind;
    using dLanguage::Operation;
    using lang::Language_error;
    using lang::Value;
    using num::Number;

    const std::string APPROXIMATELY = "\xE2\x89\x88"; // "≈" in UTF-8

    // 1 or 0. Not exact, when it was decided with a rounded value: a rounded 0.000…1 might really be 0.
    Value Make_truth(bool truth, bool exact, const dNumber::Precision& precision) {
        return Number::From_fraction(num::Fraction{num::BigInt(truth ? 1 : 0)}, precision, exact);
    }

    bool Is_comparison(Operation operation) {
        return operation == Operation::LESS || operation == Operation::GREATER || operation == Operation::LESS_EQUAL
            || operation == Operation::GREATER_EQUAL || operation == Operation::EQUAL || operation == Operation::NOT_EQUAL;
    }

    bool Comparison_holds(Operation operation, int order) {
        switch (operation) {
            case Operation::LESS:          return order < 0;
            case Operation::GREATER:       return order > 0;
            case Operation::LESS_EQUAL:    return order <= 0;
            case Operation::GREATER_EQUAL: return order >= 0;
            case Operation::EQUAL:         return order == 0;
            default:                       return order != 0; // NOT_EQUAL
        }
    }

    // Sum(i=1, 10^12, i) would run for days. Cancel stops it too, but a clear error is better.
    constexpr std::uint64_t MAX_LOOP_STEPS = 1'000'000'000;

    class Evaluator {
    public:
        Evaluator(const lang::Variables& variables, const dNumber::Precision& precision, const std::mt19937_64& random,
                  const std::atomic<bool>* cancel)
            : variables(variables), precision(precision), random(random), cancel(cancel) {}

        lang::Evaluation Run(const Node& tree) {
            Value value = this->Evaluate(tree);
            return lang::Evaluation{std::move(value), std::move(this->assigned), std::move(this->losses), this->random};
        }

    private:
        const lang::Variables& variables;
        dNumber::Precision precision; // Loops raise it for a while (fn::Loop_precision)
        std::mt19937_64 random;       // A copy: the session stores it again when the line worked
        const std::atomic<bool>* cancel;
        std::map<std::string, Value, std::less<>> assigned;
        std::vector<dLanguage::Loss> losses;
        std::vector<std::pair<std::string, Value>> loop_variables; // The i of Sum(i=1, ...), innermost last

        // Errors of the number core ("Division by zero") get the position of the node where they happened.
        // The innermost node catches them first; outer nodes pass a Language_error on unchanged.
        Value Evaluate(const Node& node) {
            // Every node checks it, so long calculations stop soon. A single huge multiplication can not be
            // stopped in the middle, but then the session goes on without waiting for it (see worker.hpp).
            num::Check_cancel(this->cancel);
            try {
                return this->Evaluate_node(node);
            } catch (const Language_error&) {
                throw;
            } catch (const num::Cancelled_error&) {
                throw;
            } catch (const std::runtime_error& e) {
                throw Language_error(e.what(), node.span);
            }
        }

        Value Evaluate_node(const Node& node) {
            switch (node.kind) {
                case Node_kind::NUMBER: {
                    Value value = Number::From_text(node.text, this->precision);
                    this->Note_loss(node, true, value, "This number has more than " + this->Working_digits_text()
                                                       + " digits, so it was rounded");
                    return value;
                }
                case Node_kind::NAME:   return this->Evaluate_name(node);
                case Node_kind::UNARY:  return this->Evaluate_unary(node);
                case Node_kind::BINARY: return this->Evaluate_binary(node);
                case Node_kind::ASSIGN: return this->Evaluate_assign(node);
                case Node_kind::CALL:   return this->Evaluate_call(node);
                case Node_kind::LIST:
                case Node_kind::INDEX:
                    throw Language_error("Lists are not supported yet", node.span);
                case Node_kind::DEFINE:
                    throw Language_error("User functions are not supported yet", node.span);
                case Node_kind::COUNT:
                    break;
            }
            throw Language_error("Unknown kind of node (a bug)", node.span);
        }

        std::string Working_digits_text() const {
            return std::to_string(this->precision.Working_digits()) + " (N + G)";
        }

        std::string Rounded_result_reason() const {
            return "The exact result has more than " + this->Working_digits_text() + " digits, so it was rounded";
        }

        // Marks the place where exactness got lost: the inputs were exact, the result is not.
        // Every place only once, also when it is calculated many times.
        void Note_loss(const Node& node, bool inputs_exact, const Value& result, const std::string& reason) {
            if (!inputs_exact || result.Is_exact()) {
                return;
            }
            const bool known = std::ranges::any_of(this->losses, [&](const dLanguage::Loss& loss) {
                return loss.span.position == node.span.position && loss.span.length == node.span.length;
            });
            if (!known) {
                this->losses.push_back(dLanguage::Loss{node.span, reason});
            }
        }

        // First the loop variables, then the values assigned in this line, then the stored ones
        const Value* Find_variable(std::string_view name) const {
            for (auto loop = this->loop_variables.rbegin(); loop != this->loop_variables.rend(); ++loop) {
                if (loop->first == name) {
                    return &loop->second;
                }
            }
            if (const auto found = this->assigned.find(name); found != this->assigned.end()) {
                return &found->second;
            }
            if (const auto found = this->variables.values.find(name); found != this->variables.values.end()) {
                return &found->second;
            }
            return nullptr;
        }

        Value Evaluate_name(const Node& node) {
            if (lang::Is_ans(node.text)) {
                if (!this->variables.ans) {
                    throw Language_error("There is no result yet, so ans has no value", node.span);
                }
                // A rounded ans is a source of rounding for this line, like a measured constant
                this->Note_loss(node, true, *this->variables.ans, "ans was already rounded");
                return *this->variables.ans;
            }
            const Value* value = this->Find_variable(node.text);
            if (value == nullptr) {
                if (const fn::Builtin* builtin = fn::Find_builtin(node.text)) {
                    throw Language_error(std::string(builtin->name) + " is a function, write " + std::string(builtin->usage), node.span);
                }
                throw Language_error("\"" + node.text + "\" is not defined", node.span);
            }
            this->Note_loss(node, true, *value, node.text + " was already rounded when it got its value");
            return *value;
        }

        Value Evaluate_unary(const Node& node) {
            const Value value = this->Evaluate(*node.children[0]);
            switch (node.operation) {
                case Operation::NEGATE: return num::Negate(value);
                case Operation::NOT:    return Make_truth(value.Is_zero(), value.Is_exact(), this->precision);
                default:                return value; // PLUS
            }
        }

        Value Evaluate_binary(const Node& node) {
            const Value left = this->Evaluate(*node.children[0]);
            // "&" and "|" only calculate the right side when needed, like in C: "0 & (1/0)" is 0
            if (node.operation == Operation::AND && left.Is_zero()) {
                return Make_truth(false, left.Is_exact(), this->precision);
            }
            if (node.operation == Operation::OR && !left.Is_zero()) {
                return Make_truth(true, left.Is_exact(), this->precision);
            }
            const Value right = this->Evaluate(*node.children[1]);
            const bool inputs_exact = left.Is_exact() && right.Is_exact();
            if (node.operation == Operation::AND || node.operation == Operation::OR) {
                return Make_truth(!right.Is_zero(), inputs_exact, this->precision);
            }
            if (Is_comparison(node.operation)) {
                // Exact, also for rounded values; the result is only as exact as the values were
                return Make_truth(Comparison_holds(node.operation, num::Compare(left, right)), inputs_exact, this->precision);
            }
            Value result = this->Calculate(node.operation, left, right);
            this->Note_loss(node, inputs_exact, result, this->Rounded_result_reason());
            return result;
        }

        Value Calculate(Operation operation, const Value& left, const Value& right) const {
            switch (operation) {
                case Operation::ADD:      return num::Add(left, right, this->precision);
                case Operation::SUBTRACT: return num::Subtract(left, right, this->precision);
                case Operation::MULTIPLY: return num::Multiply(left, right, this->precision);
                case Operation::DIVIDE:   return num::Divide(left, right, this->precision);
                case Operation::MODULO:   return num::Modulo(left, right, this->precision);
                case Operation::POWER:    return num::Power(left, right, this->precision);
                default: throw std::runtime_error("Unknown operation (a bug)");
            }
        }

        // ---- Calls of built-in functions ----

        Value Evaluate_call(const Node& node) {
            if (this->Find_variable(node.text) != nullptr) {
                // A user name hides a built-in one (docs/PLAN.md, section 5.2)
                throw Language_error("\"" + node.text + "\" is a variable, not a function", node.operator_span);
            }
            const fn::Builtin* builtin = fn::Find_builtin(node.text);
            if (builtin == nullptr) {
                throw Language_error("There is no function \"" + node.text + "\"", node.operator_span);
            }
            if (!fn::Accepts_argument_count(*builtin, node.children.size())) {
                throw Language_error(fn::Describe_argument_count(*builtin), node.span);
            }
            switch (builtin->kind) {
                case fn::Builtin_kind::IF:      return this->Evaluate_if(node);
                case fn::Builtin_kind::SUM:     return this->Evaluate_loop(node, *builtin, false);
                case fn::Builtin_kind::PRODUCT: return this->Evaluate_loop(node, *builtin, true);
                default:                        break;
            }
            fn::Arguments arguments;
            arguments.reserve(node.children.size());
            for (const auto& child : node.children) {
                arguments.push_back(this->Evaluate(*child));
            }
            fn::Call_context context{this->precision, this->random, this->cancel};
            Value result;
            try {
                result = builtin->function(arguments, context);
            } catch (const fn::Argument_error& e) {
                throw Language_error(e.what(), node.children.at(e.Get_index())->span);
            }
            this->Note_loss(node, fn::All_exact(arguments), result, this->Rounded_result_reason());
            return result;
        }

        // Only the needed branch is calculated, so If(x == 0, 0, 1/x) works
        Value Evaluate_if(const Node& node) {
            const Value condition = this->Evaluate(*node.children[0]);
            const Value result = this->Evaluate(*node.children[condition.Is_zero() ? 2 : 1]);
            // With a rounded condition the branch itself could be the wrong one
            return fn::With_exact(result, result.Is_exact() && condition.Is_exact(), this->precision);
        }

        // Sum(i=a, b, f) and Prod(i=a, b, f)
        Value Evaluate_loop(const Node& node, const fn::Builtin& builtin, bool product) {
            const Node& start = *node.children[0];
            const std::string name(builtin.name);
            if (start.kind != Node_kind::ASSIGN) {
                throw Language_error("Write the first argument like i=1: " + std::string(builtin.usage), start.span);
            }
            if (lang::Is_ans(start.text)) {
                throw Language_error("ans can not be the loop variable", start.span);
            }
            const Value from = this->Evaluate(*start.children[0]);
            const Value to = this->Evaluate(*node.children[1]);
            const num::BigInt first = this->Loop_limit(from, *start.children[0], name);
            const num::BigInt last = this->Loop_limit(to, *node.children[1], name);
            bool all_exact = from.Is_exact() && to.Is_exact();
            Value result = fn::With_exact(Number::From_int(product ? 1 : 0), all_exact, this->precision);
            if (last < first) {
                return result; // Nothing to add: 0, nothing to multiply: 1
            }
            const num::BigInt count = last - first + num::BigInt(1);
            if (!count.Fits_int64() || static_cast<std::uint64_t>(count.To_int64()) > MAX_LOOP_STEPS) {
                throw Language_error(name + " can do at most " + std::to_string(MAX_LOOP_STEPS) + " steps", node.span);
            }
            const auto steps = static_cast<std::uint64_t>(count.To_int64());

            // More digits during the loop, so the rounding of many steps does not reach the N digits.
            // (After an error nothing is put back: the whole line stops, and this Evaluator is not used again.)
            const dNumber::Precision outer_precision = this->precision;
            this->precision = fn::Loop_precision(outer_precision, steps);
            this->loop_variables.emplace_back(start.text, Value());
            num::BigInt i = first;
            for (std::uint64_t step = 0; step < steps; step++) {
                this->loop_variables.back().second = Number::From_fraction(num::Fraction{i}, this->precision);
                const Value term = this->Evaluate(*node.children[2]);
                all_exact = all_exact && term.Is_exact();
                result = product ? num::Multiply(result, term, this->precision) : num::Add(result, term, this->precision);
                i += num::BigInt(1);
            }
            this->loop_variables.pop_back();
            this->precision = outer_precision;
            result = fn::Round_to_precision(result, this->precision);
            this->Note_loss(node, all_exact, result, this->Rounded_result_reason());
            return result;
        }

        num::BigInt Loop_limit(const Value& value, const Node& node, const std::string& function) const {
            if (!value.Is_integer()) {
                throw Language_error(function + " needs whole numbers as limits", node.span);
            }
            if (!value.Is_fraction()) {
                // A whole decimal is at least 10^(N+G): far more steps than allowed anyway
                throw Language_error(function + " can do at most " + std::to_string(MAX_LOOP_STEPS) + " steps", node.span);
            }
            return value.Get_fraction().numerator;
        }

        Value Evaluate_assign(const Node& node) {
            if (lang::Is_ans(node.text)) {
                throw Language_error("ans is the last result and can not be changed", node.operator_span);
            }
            Value value = this->Evaluate(*node.children[0]);
            this->assigned.insert_or_assign(node.text, value);
            return value;
        }
    };
}

namespace lang {

    Evaluation Evaluate(const dLanguage::Node& tree, const Variables& variables, const dNumber::Precision& precision,
                        const std::mt19937_64& random, const std::atomic<bool>* cancel) {
        return Evaluator(variables, precision, random, cancel).Run(tree);
    }

    std::string Result_to_text(const Value& value, const dNumber::Output_settings& output, const dNumber::Precision& precision) {
        return (value.Is_exact() ? "= " : APPROXIMATELY + " ") + num::To_text(value, output, precision);
    }

    bool Is_ans(std::string_view name) {
        return name.size() == 3 && std::ranges::equal(name, std::string_view("ans"), [](char a, char b) {
            return (a | 0x20) == b; // ASCII lower case; only letters can be in a name
        });
    }
}
