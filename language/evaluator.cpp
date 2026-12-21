#include "evaluator.hpp"

#include <algorithm>
#include <stdexcept>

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

    class Evaluator {
    public:
        Evaluator(const lang::Variables& variables, const dNumber::Precision& precision)
            : variables(variables), precision(precision) {}

        lang::Evaluation Run(const Node& tree) {
            Value value = this->Evaluate(tree);
            return lang::Evaluation{std::move(value), std::move(this->assigned), std::move(this->losses)};
        }

    private:
        const lang::Variables& variables;
        const dNumber::Precision& precision;
        std::map<std::string, Value, std::less<>> assigned;
        std::vector<dLanguage::Loss> losses;

        // Errors of the number core ("Division by zero") get the position of the node where they happened.
        // The innermost node catches them first; outer nodes pass a Language_error on unchanged.
        Value Evaluate(const Node& node) {
            try {
                return this->Evaluate_node(node);
            } catch (const Language_error&) {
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
                case Node_kind::CALL:
                    if (this->Find_variable(node.text) != nullptr) {
                        throw Language_error("\"" + node.text + "\" is a variable, not a function", node.operator_span);
                    }
                    throw Language_error("There is no function \"" + node.text + "\"", node.operator_span);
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

        // First the values assigned in this line, then the stored ones
        const Value* Find_variable(std::string_view name) const {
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
            this->Note_loss(node, inputs_exact, result, "The exact result has more than " + this->Working_digits_text()
                                                        + " digits, so it was rounded");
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

    Evaluation Evaluate(const dLanguage::Node& tree, const Variables& variables, const dNumber::Precision& precision) {
        return Evaluator(variables, precision).Run(tree);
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
