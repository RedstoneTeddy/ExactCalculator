#include "evaluator.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#include "../functions/builtins.hpp"
#include "../functions/complex_functions.hpp"
#include "../functions/constants.hpp"
#include "../functions/decimal_tools.hpp"
#include "../functions/list_functions.hpp"
#include "../functions/number_theory.hpp"
#include "../functions/power_functions.hpp"
#include "../number/cancel.hpp"
#include "../number/number_text.hpp"
#include "../utilities/stack_info.hpp"
#include "calculus.hpp"
#include "language_error.hpp"
#include "list_builtins.hpp"
#include "matrix.hpp"
#include "polynomials.hpp"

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
    Number Make_truth(bool truth, bool exact, const dNumber::Precision& precision) {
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

    // Sum(k=1, 10^12, k) would run for days. Cancel stops it too, but a clear error is better.
    constexpr std::uint64_t MAX_LOOP_STEPS = 1'000'000'000;

    // A user function can call itself, and every call needs stack memory (about 4 KB per level of recursion).
    // The evaluator stops this far before the end of the stack of its thread, so there is room for one more step,
    // like a built-in function. Measured, not counted, so a debug build with bigger stack frames is safe too.
    constexpr std::uintptr_t STACK_RESERVE_BYTES = 256 * 1024;
    // When the end of the stack is not known: use at most this much
    constexpr std::uintptr_t STACK_FALLBACK_BYTES = 1024 * 1024;
    // Calls inside each other. Like the recursion limit of Python (1000 there). An endless recursion stops after
    // about 0.1 s this way. With 8 MB of stack (Linux), the stack check above can stop it earlier, after about 2000.
    constexpr std::size_t MAX_CALL_DEPTH = 5000;
    const std::string TOO_DEEP = "Too many function calls inside each other. Does the recursion have an end?";

    std::string Arguments_text(std::size_t count) {
        return std::to_string(count) + (count == 1 ? " argument" : " arguments");
    }

    Value List_of(std::vector<Number> numbers) {
        std::vector<Value> items;
        items.reserve(numbers.size());
        for (Number& number : numbers) {
            items.emplace_back(std::move(number));
        }
        return Value::Make_list(std::move(items));
    }

    // The same complex number with another exact flag (only "false" makes sense)
    num::Complex Complex_with_exact(const num::Complex& value, bool exact, const dNumber::Precision& precision) {
        return num::Complex(fn::With_exact(value.Get_real(), exact, precision), fn::With_exact(value.Get_imaginary(), exact, precision));
    }

    num::Complex Round_to_precision(const num::Complex& value, const dNumber::Precision& precision) {
        return num::Complex(fn::Round_to_precision(value.Get_real(), precision), fn::Round_to_precision(value.Get_imaginary(), precision));
    }

    // "<" for the messages about complex numbers
    std::string_view Operator_text(Operation operation) {
        switch (operation) {
            case Operation::LESS:          return "<";
            case Operation::GREATER:       return ">";
            case Operation::LESS_EQUAL:    return "<=";
            case Operation::GREATER_EQUAL: return ">=";
            case Operation::MODULO:        return "%";
            default:                       return "this operator";
        }
    }

    // A number with an exact form (Sqrt(2), Pi/4) somewhere in the value
    bool Has_exact_form(const Value& value) {
        if (value.Is_list()) {
            return std::ranges::any_of(value.Get_items(), [](const Value& item) { return Has_exact_form(item); });
        }
        if (value.Is_complex()) {
            const num::Complex z = value.Get_complex();
            return z.Get_real().Has_exact_form() || z.Get_imaginary().Has_exact_form();
        }
        return value.Get_number().Has_exact_form();
    }

    bool All_exact(const std::vector<Value>& values) {
        return std::ranges::all_of(values, [](const Value& value) { return value.Is_exact(); });
    }

    // Sum(k=1, ...), Prod, Solve, Derivative and Integral: their "k=1" is not an assignment
    bool Has_loop_variable(fn::Builtin_kind kind) {
        return kind == fn::Builtin_kind::SUM || kind == fn::Builtin_kind::PRODUCT || kind == fn::Builtin_kind::SOLVE
            || kind == fn::Builtin_kind::DERIVATIVE || kind == fn::Builtin_kind::INTEGRAL || kind == fn::Builtin_kind::LIMIT;
    }

    bool Is_loop_call(const Node& node) {
        if (node.kind != Node_kind::CALL) {
            return false;
        }
        const fn::Builtin* builtin = fn::Find_builtin(node.text);
        return builtin != nullptr && Has_loop_variable(builtin->kind);
    }

    // Solve, Integral and Derivative calculate with this many more guard digits
    constexpr std::int32_t CALCULUS_GUARD_DIGITS = 15;

    // A simple fraction that Solve tries as an exact zero has a denominator below 10^this (at most)
    constexpr std::int64_t MAX_ZERO_DENOMINATOR_DIGITS = 50;

    // Limit uses L'Hopital's rule at most this often in a row: (1 - Cos(x)) / x^2 needs it twice
    constexpr int MAX_LHOPITAL_STEPS = 8;

    // Solve and Roots: their "x = 3" is an equation, not an assignment
    bool Takes_equations(const Node& node) {
        if (node.kind != Node_kind::CALL) {
            return false;
        }
        const fn::Builtin* builtin = fn::Find_builtin(node.text);
        return builtin != nullptr && (builtin->kind == fn::Builtin_kind::SOLVE || builtin->kind == fn::Builtin_kind::ROOTS);
    }

    // Newton's method for equations that are not linear: these start values (times 1 + 0.13 j for the j-th unknown,
    // so the unknowns start apart), at most this many steps from each
    constexpr std::array<double, 8> NEWTON_STARTS = {1.0, -1.0, 0.5, 2.0, -2.0, 0.1, 5.0, -0.5};
    constexpr int MAX_NEWTON_STEPS = 100;

    // A function only calculates a value. "f(x) := y = x" would change y somewhere in the middle of a line.
    void Check_no_assignment(const Node& node) {
        if (node.kind == Node_kind::ASSIGN) {
            throw Language_error("A function can not change variables, it only calculates a value", node.operator_span);
        }
        const bool loop = Is_loop_call(node);
        const bool equations = Takes_equations(node);
        for (std::size_t i = 0; i < node.children.size(); i++) {
            const Node& child = *node.children[i];
            if (child.kind == Node_kind::ASSIGN && ((loop && i == 0) || (equations && lang::Is_equation(child)))) {
                Check_no_assignment(*child.children[0]); // Only the start value of i
            } else {
                Check_no_assignment(child);
            }
        }
    }


    class Evaluator {
    public:
        Evaluator(const lang::Variables& variables, const dNumber::Precision& precision, const std::mt19937_64& random,
                  const std::atomic<bool>* cancel)
            : variables(variables), precision(precision), random(random), cancel(cancel) {}

        lang::Evaluation Run(const Node& tree) {
            // The stack grows down: below stack_floor the next calls could reach its end
            const std::uintptr_t limit = util::Get_stack_limit();
            const std::uintptr_t start = util::Get_stack_position();
            this->stack_floor = limit != 0 && limit + STACK_RESERVE_BYTES < start ? limit + STACK_RESERVE_BYTES
                                                                                  : start - std::min(start, STACK_FALLBACK_BYTES);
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
        std::vector<std::pair<std::string, Value>> loop_variables; // The k of Sum(k=1, ...), innermost last
        // Pi and E are calculated once per line and number of digits (loops raise the digits for a while)
        std::map<std::pair<std::string, std::int64_t>, Value> constant_values;
        std::uintptr_t stack_floor = 0;
        // The derivatives of user functions ("f'"), and of the f of Derivative(x=a, f), made once per line
        std::map<std::string, lang::User_function, std::less<>> derived_functions;
        std::map<const Node*, std::shared_ptr<const Node>> derivative_trees;
        std::vector<std::shared_ptr<const Node>> limit_trees; // g'/h' of L'Hopital's rule, kept for the line

        // A running call of a user function, innermost last
        struct Call_frame {
            const lang::User_function* function;
            std::vector<Value> arguments;   // In the order of the parameters
            std::size_t loop_base;          // The loop variables from here on belong to this call
            dLanguage::Span outer_span;     // The call in the input line (of the outermost call), for /why
        };
        std::vector<Call_frame> frames;

        void Check_stack(const Node& node) const {
            if (util::Get_stack_position() < this->stack_floor) {
                throw Language_error(TOO_DEEP, node.span);
            }
        }

        // Errors of the number core ("Division by zero") get the position of the node where they happened.
        // The innermost node catches them first; outer nodes pass a Language_error on unchanged.
        Value Evaluate(const Node& node) {
            // Every node checks it, so long calculations stop soon. A single huge multiplication can not be
            // stopped in the middle, but then the session goes on without waiting for it (see worker.hpp).
            num::Check_cancel(this->cancel);
            this->Check_stack(node);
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
                case Node_kind::NUMBER: return this->Evaluate_number(node);
                case Node_kind::NAME:   return this->Evaluate_name(node);
                case Node_kind::UNARY:  return this->Evaluate_unary(node);
                case Node_kind::BINARY: return this->Evaluate_binary(node);
                case Node_kind::ASSIGN: return this->Evaluate_assign(node);
                case Node_kind::CALL:   return this->Evaluate_call(node);
                case Node_kind::LIST:   return this->Evaluate_list(node);
                case Node_kind::INDEX:  return this->Evaluate_index(node);
                case Node_kind::DEFINE: // Only at the start of a line, and Calculate_line handles that
                    throw Language_error("A function can only be defined at the start of the line", node.operator_span);
                case Node_kind::COUNT:
                    break;
            }
            throw Language_error("Unknown kind of node (a bug)", node.span);
        }

        // Not on the way of a recursion, so its stack frame is kept out of Evaluate_node (see Combine)
        [[gnu::noinline]] Value Evaluate_number(const Node& node) {
            // "4i" is an imaginary number
            const bool imaginary = node.text.ends_with('i');
            const std::string_view digits = std::string_view(node.text).substr(0, node.text.size() - (imaginary ? 1 : 0));
            const Number number = Number::From_text(digits, this->precision);
            Value value = imaginary ? Value(num::Complex(Number(), number)) : Value(number);
            this->Note_loss(node, true, value, "This number has more than " + this->Working_digits_text()
                                               + " digits, so it was rounded");
            return value;
        }

        std::string Working_digits_text() const {
            return std::to_string(this->precision.Working_digits()) + " (N + G)";
        }

        std::string Rounded_result_reason() const {
            return "The exact result has more than " + this->Working_digits_text() + " digits, so it was rounded";
        }

        // For a rounded result of exact forms: 1/(1 + Pi) has no form (docs/PLAN.md, section 4.5)
        std::string Exact_form_reason() const {
            return "The exact result can not be written with fractions, roots and Pi (or it would be too long), so it was "
                   "rounded to " + this->Working_digits_text() + " digits";
        }

        // Marks the place where exactness got lost: the inputs were exact, the result is not.
        // Every place only once, also when it is calculated many times.
        void Note_loss(const Node& node, bool inputs_exact, const Value& result, const std::string& reason) {
            if (!inputs_exact || result.Is_exact()) {
                return;
            }
            dLanguage::Loss new_loss{node.span, reason};
            if (!this->frames.empty()) {
                // Inside a user function: mark the call in the input, and the place in the function
                const Call_frame& frame = this->frames.back();
                new_loss = dLanguage::Loss{frame.outer_span, reason, frame.function->Get_name(), frame.function->text, node.span};
            }
            const auto same = [](const dLanguage::Span& a, const dLanguage::Span& b) {
                return a.position == b.position && a.length == b.length;
            };
            const bool known = std::ranges::any_of(this->losses, [&](const dLanguage::Loss& loss) {
                return same(loss.span, new_loss.span) && loss.function_text == new_loss.function_text
                    && same(loss.function_span, new_loss.function_span);
            });
            if (!known) {
                this->losses.push_back(std::move(new_loss));
            }
        }

        // The loop variables, then the parameters of the running user function. A function does not see the loop
        // variables or parameters of its caller.
        const Value* Find_local(std::string_view name) const {
            const std::size_t loop_base = this->frames.empty() ? 0 : this->frames.back().loop_base;
            for (std::size_t i = this->loop_variables.size(); i > loop_base; i--) {
                if (this->loop_variables[i - 1].first == name) {
                    return &this->loop_variables[i - 1].second;
                }
            }
            if (!this->frames.empty()) {
                const Call_frame& frame = this->frames.back();
                for (std::size_t i = 0; i < frame.arguments.size(); i++) {
                    if (frame.function->Get_parameter(i) == name) {
                        return &frame.arguments[i];
                    }
                }
            }
            return nullptr;
        }

        // First the local names, then the values assigned in this line, then the stored ones
        const Value* Find_variable(std::string_view name) const {
            if (const Value* local = this->Find_local(name)) {
                return local;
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
            if (node.text == fn::I_NAME) { // Never a variable (lang::Is_reserved_name)
                return Value(num::Complex(Number(), Number::From_int(1)));
            }
            if (const Value* local = this->Find_local(node.text)) {
                return *local; // A rounded argument was marked where it was calculated, a loop variable is exact
            }
            const Value* value = this->Find_variable(node.text);
            if (value == nullptr) {
                if (const auto function = this->variables.functions.find(node.text); function != this->variables.functions.end()) {
                    throw Language_error(node.text + " is a function, write " + function->second.Get_head(), node.span);
                }
                if (const fn::Constant* constant = fn::Find_constant(node.text)) {
                    return this->Evaluate_constant(node, *constant);
                }
                if (const fn::Builtin* builtin = fn::Find_builtin(node.text)) {
                    throw Language_error(std::string(builtin->name) + " is a function, write " + std::string(builtin->usage), node.span);
                }
                throw Language_error("\"" + node.text + "\" is not defined", node.span);
            }
            this->Note_loss(node, true, *value, node.text + " was already rounded when it got its value");
            return *value;
        }

        // A variable with the same name hides a constant (Find_variable comes first)
        Value Evaluate_constant(const Node& node, const fn::Constant& constant) {
            const std::string name(constant.name);
            const std::pair<std::string, std::int64_t> key{name, this->precision.Working_digits()};
            auto found = this->constant_values.find(key);
            if (found == this->constant_values.end()) {
                // Sum(k=1, 1000, Pi) does not calculate Pi 1000 times
                found = this->constant_values.emplace(key, constant.value(this->precision, this->cancel)).first;
            }
            const std::string reason = constant.measured ? name + " is a measured constant (not exact)"
                                                         : fn::Not_a_fraction_reason(name, this->precision);
            this->Note_loss(node, true, found->second, reason);
            return found->second;
        }

        Value Evaluate_unary(const Node& node) {
            return this->Apply_unary(node, this->Evaluate(*node.children[0]));
        }

        [[gnu::noinline]] Value Apply_unary(const Node& node, const Value& value) {
            switch (node.operation) {
                case Operation::NEGATE:
                    return lang::Element_wise(value, [](const Number& number) { return num::Negate(number); },
                                              [](const num::Complex& number) { return num::Negate(number); });
                case Operation::NOT:
                    return lang::Element_wise(value, [&](const Number& number) {
                        return Make_truth(number.Is_zero(), number.Is_exact_value(), this->precision);
                    }, [&](const num::Complex& number) { // Never 0
                        return num::Complex(Make_truth(false, number.Is_exact_value(), this->precision));
                    });
                default:                return value; // PLUS
            }
        }

        Value Evaluate_binary(const Node& node) {
            const Value left = this->Evaluate(*node.children[0]);
            const bool logic = node.operation == Operation::AND || node.operation == Operation::OR;
            // "&" and "|" only calculate the right side when needed, like in C: "0 & (1/0)" is 0.
            // A list on the left needs the right side for its other items. A complex number is never 0.
            if (logic && !left.Is_list()) {
                const bool left_zero = !left.Is_complex() && left.Get_number().Is_zero();
                if (node.operation == Operation::AND && left_zero) {
                    return Make_truth(false, left.Is_exact(), this->precision);
                }
                if (node.operation == Operation::OR && !left_zero) {
                    return Make_truth(true, left.Is_exact(), this->precision);
                }
            }
            return this->Combine(node, left, this->Evaluate(*node.children[1]));
        }

        // The math of a binary operation. Recursive user functions go through Evaluate_binary for every level
        // ("1 + down(n - 1)"), so all the locals of the math stay in this frame, not in the frames of the recursion
        // (the stack of Linux has room for about 1000 levels).
        [[gnu::noinline]] Value Combine(const Node& node, const Value& left, const Value& right) {
            const bool logic = node.operation == Operation::AND || node.operation == Operation::OR;
            const bool inputs_exact = left.Is_exact() && right.Is_exact();
            if (node.operation == Operation::MATRIX_MULTIPLY) {
                Value result;
                try {
                    result = lang::Matrix_multiply(left, right, this->precision, this->cancel);
                } catch (const fn::Argument_error& e) {
                    throw Language_error(e.what(), node.children.at(e.Get_index())->span);
                }
                this->Note_loss(node, inputs_exact, result, this->Rounded_result_reason());
                return result;
            }
            // Lists go item by item: [1, 2] + [3, 4] = [4, 6], [1, 2] * 3 = [3, 6]
            const std::array<Value, 2> values{left, right};
            const auto element_wise = [&](const lang::Scalar_functions& functions) {
                return lang::Element_wise(values, functions, this->cancel);
            };
            if (logic) {
                const bool is_and = node.operation == Operation::AND;
                const auto truth = [&](bool left_true, bool right_true, bool left_exact, bool right_exact) {
                    if (left_true != is_and) { // Decided by the left side alone, like above
                        return Make_truth(left_true, left_exact, this->precision);
                    }
                    return Make_truth(right_true, left_exact && right_exact, this->precision);
                };
                return element_wise({[&](const std::vector<Number>& numbers) {
                    return truth(!numbers[0].Is_zero(), !numbers[1].Is_zero(), numbers[0].Is_exact_value(), numbers[1].Is_exact_value());
                }, [&](const std::vector<num::Complex>& numbers) {
                    return num::Complex(truth(!numbers[0].Is_zero(), !numbers[1].Is_zero(), numbers[0].Is_exact_value(), numbers[1].Is_exact_value()));
                }});
            }
            if (Is_comparison(node.operation)) {
                // Exact, also for rounded values and exact forms; the result is only as exact as the values were
                lang::Scalar_functions comparison{[&](const std::vector<Number>& numbers) {
                    return Make_truth(Comparison_holds(node.operation, num::Compare(numbers[0], numbers[1])),
                                      numbers[0].Is_exact_value() && numbers[1].Is_exact_value(), this->precision);
                }};
                if (node.operation == Operation::EQUAL || node.operation == Operation::NOT_EQUAL) {
                    comparison.complex = [&](const std::vector<num::Complex>& numbers) {
                        const bool equal = num::Equal(numbers[0], numbers[1]);
                        return num::Complex(Make_truth(equal == (node.operation == Operation::EQUAL),
                                                       numbers[0].Is_exact_value() && numbers[1].Is_exact_value(), this->precision));
                    };
                } else {
                    comparison.complex_error = "Complex numbers can not be compared with " + std::string(Operator_text(node.operation))
                                             + " (only with == and !=)";
                }
                return element_wise(comparison);
            }
            if (node.operation == Operation::POWER) {
                // Roots and logarithms are in functions/, like the built-in functions
                fn::Call_context context{this->precision, this->random, this->cancel};
                lang::Scalar_functions power{
                    [&](const std::vector<Number>& numbers) { return fn::Power(numbers[0], numbers[1], context); },
                    [&](const std::vector<num::Complex>& numbers) { return fn::Complex_power(numbers[0], numbers[1], context); }};
                power.needs_complex = [](const std::vector<Number>& numbers) { return fn::Power_needs_complex(numbers[0], numbers[1]); };
                power.complex_results = this->precision.complex_results;
                Value result = element_wise(power);
                this->Note_loss(node, inputs_exact, result, this->Reason_of(context, Has_exact_form(left) || Has_exact_form(right)));
                return result;
            }
            lang::Scalar_functions arithmetic{[&](const std::vector<Number>& numbers) {
                return this->Calculate(node.operation, numbers[0], numbers[1]);
            }};
            if (node.operation == Operation::MODULO) {
                arithmetic.complex_error = "% needs real numbers, not complex numbers";
            } else {
                arithmetic.complex = [&](const std::vector<num::Complex>& numbers) {
                    return this->Calculate_complex(node.operation, numbers[0], numbers[1]);
                };
            }
            Value result = element_wise(arithmetic);
            this->Note_loss(node, inputs_exact, result, Has_exact_form(left) || Has_exact_form(right) ? this->Exact_form_reason()
                                                                                                      : this->Rounded_result_reason());
            return result;
        }

        num::Complex Calculate_complex(Operation operation, const num::Complex& left, const num::Complex& right) const {
            switch (operation) {
                case Operation::ADD:      return num::Add(left, right, this->precision);
                case Operation::SUBTRACT: return num::Subtract(left, right, this->precision);
                case Operation::MULTIPLY: return num::Multiply(left, right, this->precision);
                case Operation::DIVIDE:   return num::Divide(left, right, this->precision);
                default: throw std::runtime_error("Unknown operation (a bug)");
            }
        }

        Number Calculate(Operation operation, const Number& left, const Number& right) const {
            switch (operation) {
                case Operation::ADD:      return num::Add(left, right, this->precision);
                case Operation::SUBTRACT: return num::Subtract(left, right, this->precision);
                case Operation::MULTIPLY: return num::Multiply(left, right, this->precision);
                case Operation::DIVIDE:   return num::Divide(left, right, this->precision);
                case Operation::MODULO:   return num::Modulo(left, right, this->precision);
                default: throw std::runtime_error("Unknown operation (a bug)");
            }
        }

        // The reason a function gave for a rounded result, or the usual one ("forms": an input had an exact form)
        std::string Reason_of(const fn::Call_context& context, bool forms) const {
            if (!context.loss_reason.empty()) {
                return context.loss_reason;
            }
            return forms ? this->Exact_form_reason() : this->Rounded_result_reason();
        }

        // ---- Calls of built-in functions ----

        Value Evaluate_call(const Node& node) {
            if (node.text == lang::AT_FUNCTION) {
                return this->Evaluate_at(node);
            }
            if (const auto derived = this->derived_functions.find(node.text); derived != this->derived_functions.end()) {
                return this->Evaluate_user_call(node, derived->second);
            }
            if (this->Find_variable(node.text) != nullptr) {
                // A user name hides a built-in one (docs/PLAN.md, section 5.2)
                throw Language_error("\"" + node.text + "\" is a variable, not a function", node.operator_span);
            }
            if (const auto function = this->variables.functions.find(node.text); function != this->variables.functions.end()) {
                return this->Evaluate_user_call(node, function->second); // A user function hides a built-in one
            }
            const fn::Builtin* builtin = fn::Find_builtin(node.text);
            if (builtin == nullptr) {
                if (const fn::Constant* constant = fn::Find_constant(node.text)) {
                    throw Language_error(std::string(constant->name) + " is a constant, not a function", node.operator_span);
                }
                throw Language_error("There is no function \"" + node.text + "\"", node.operator_span);
            }
            if (!fn::Accepts_argument_count(*builtin, node.children.size())) {
                throw Language_error(fn::Describe_argument_count(*builtin), node.span);
            }
            const bool loop = builtin->kind == fn::Builtin_kind::SUM || builtin->kind == fn::Builtin_kind::PRODUCT;
            if (builtin->kind == fn::Builtin_kind::IF) {
                return this->Evaluate_if(node);
            }
            if (loop && node.children.size() == 3) {
                return this->Evaluate_loop(node, *builtin, builtin->kind == fn::Builtin_kind::PRODUCT);
            }
            switch (builtin->kind) {
                case fn::Builtin_kind::DERIVATIVE: return this->Evaluate_derivative(node);
                case fn::Builtin_kind::INTEGRAL:   return this->Evaluate_integral(node);
                case fn::Builtin_kind::SOLVE:      return this->Evaluate_solve(node);
                case fn::Builtin_kind::ROOTS:      return this->Evaluate_roots(node);
                case fn::Builtin_kind::LIMIT:      return this->Evaluate_limit(node);
                default:                           break;
            }
            std::vector<Value> arguments;
            arguments.reserve(node.children.size());
            for (const auto& child : node.children) {
                arguments.push_back(this->Evaluate(*child));
            }
            fn::Call_context context{this->precision, this->random, this->cancel};
            bool from_list = false; // The function got the numbers of one list: its errors mark that list
            Value result;
            try {
                result = this->Call_builtin(node, *builtin, arguments, context, from_list);
            } catch (const fn::Argument_error& e) {
                throw Language_error(e.what(), node.children.at(from_list ? 0 : e.Get_index())->span);
            }
            this->Note_loss(node, All_exact(arguments), result,
                            this->Reason_of(context, std::ranges::any_of(arguments, [](const Value& value) { return Has_exact_form(value); })));
            return result;
        }

        Value Call_builtin(const Node& node, const fn::Builtin& builtin, const std::vector<Value>& arguments,
                           fn::Call_context& context, bool& from_list) {
            switch (builtin.kind) {
                case fn::Builtin_kind::NORMAL: {
                    lang::Scalar_functions functions{[&](const std::vector<Number>& numbers) { return builtin.function(numbers, context); }};
                    functions.complex_error = std::string(builtin.name) + " needs real numbers, not complex numbers";
                    if (const fn::Complex_version* complex = fn::Find_complex_version(builtin.name)) {
                        functions.complex = [&context, complex](const std::vector<num::Complex>& numbers) {
                            return complex->function(numbers, context);
                        };
                        if (complex->needs_complex != nullptr) {
                            functions.needs_complex = [complex](const std::vector<Number>& numbers) { return complex->needs_complex(numbers); };
                        }
                        functions.complex_results = this->precision.complex_results;
                    }
                    return lang::Element_wise(arguments, functions, this->cancel);
                }
                case fn::Builtin_kind::REDUCE: {
                    const fn::Arguments numbers = this->Numbers_of(node, builtin, arguments, from_list);
                    if (numbers.empty()) {
                        throw Language_error(std::string(builtin.name) + " needs at least one number, the list is empty",
                                             node.children[0]->span);
                    }
                    return builtin.function(numbers, context);
                }
                case fn::Builtin_kind::LIST_RESULT:
                    return List_of(builtin.list_function(this->Numbers_of(node, builtin, arguments, from_list), context));
                case fn::Builtin_kind::NUMBER_TO_LIST:
                    return this->Number_to_list(arguments[0], builtin, context, node.children[0]->span);
                case fn::Builtin_kind::VALUES: {
                    const lang::List_function function = lang::Find_list_function(builtin.name);
                    if (function == nullptr) {
                        throw Language_error("This function is missing (a bug)", node.span);
                    }
                    return function(arguments, context);
                }
                case fn::Builtin_kind::SUM:
                case fn::Builtin_kind::PRODUCT: {
                    if (!arguments[0].Is_list()) {
                        throw Language_error(fn::Describe_argument_count(builtin), node.children[0]->span);
                    }
                    const std::vector<Value>& items = arguments[0].Get_items();
                    if (std::ranges::any_of(items, [](const Value& item) { return item.Is_complex(); })) {
                        return this->Complex_sum(node, builtin, items);
                    }
                    const fn::Arguments numbers = this->Numbers_of(node, builtin, arguments, from_list);
                    return builtin.kind == fn::Builtin_kind::SUM ? fn::Sum_of(numbers, context) : fn::Product_of(numbers, context);
                }
                case fn::Builtin_kind::RANGE: {
                    fn::Arguments numbers;
                    for (std::size_t i = 0; i < arguments.size(); i++) {
                        if (arguments[i].Is_list()) {
                            throw Language_error(std::string(builtin.name) + " needs numbers here, not a list", node.children[i]->span);
                        }
                        numbers.push_back(Real_at(arguments[i], node.children[i]->span));
                    }
                    return List_of(fn::Range(numbers, context, lang::MAX_LIST_LENGTH));
                }
                case fn::Builtin_kind::LEN:
                    if (!arguments[0].Is_list()) {
                        throw Language_error("Len needs a list, this is a number", node.children[0]->span);
                    }
                    return Number::From_int(static_cast<std::int64_t>(arguments[0].Get_items().size()));
                default:
                    throw Language_error("Unknown kind of function (a bug)", node.span);
            }
        }

        // Sum(list) and Prod(list) of a list with complex numbers
        Value Complex_sum(const Node& node, const fn::Builtin& builtin, const std::vector<Value>& items) const {
            const bool product = builtin.kind == fn::Builtin_kind::PRODUCT;
            const dNumber::Precision steps = fn::Loop_precision(this->precision, items.size());
            num::Complex result(Number::From_int(product ? 1 : 0));
            for (const Value& item : items) {
                if (item.Is_list()) {
                    throw Language_error(std::string(builtin.name) + " needs a list of numbers, not lists in a list", node.children[0]->span);
                }
                num::Check_cancel(this->cancel);
                result = product ? num::Multiply(result, item.Get_complex(), steps) : num::Add(result, item.Get_complex(), steps);
            }
            return Value(Round_to_precision(result, this->precision));
        }

        // Factor(12) = [2, 2, 3], and Factor([12, 15]) = [[2, 2, 3], [3, 5]]
        Value Number_to_list(const Value& value, const fn::Builtin& builtin, fn::Call_context& context, const dLanguage::Span& span) {
            if (!value.Is_list()) {
                if (value.Is_complex()) {
                    throw Language_error(std::string(builtin.name) + " needs real numbers, not complex numbers", span);
                }
                return List_of(builtin.list_function(fn::Arguments{value.Get_number()}, context));
            }
            std::vector<Value> items;
            for (const Value& item : value.Get_items()) {
                items.push_back(this->Number_to_list(item, builtin, context, span));
            }
            return Value::Make_list(std::move(items));
        }

        // The numbers for Max(4, 7) or Max([4, 7]): the arguments, or the items of a single list
        fn::Arguments Numbers_of(const Node& node, const fn::Builtin& builtin, const std::vector<Value>& arguments,
                                 bool& from_list) const {
            const std::string name(builtin.name);
            fn::Arguments numbers;
            if (arguments.size() == 1 && arguments[0].Is_list()) {
                from_list = true;
                for (const Value& item : arguments[0].Get_items()) {
                    if (item.Is_list()) {
                        throw Language_error(name + " needs a list of numbers, not lists in a list", node.children[0]->span);
                    }
                    if (item.Is_complex()) {
                        throw Language_error(name + " needs real numbers, not complex numbers", node.children[0]->span);
                    }
                    numbers.push_back(item.Get_number());
                }
                return numbers;
            }
            for (std::size_t i = 0; i < arguments.size(); i++) {
                if (arguments[i].Is_list()) {
                    throw Language_error(name + " takes numbers, or one list: " + name + "([1, 2, 3])", node.children[i]->span);
                }
                if (arguments[i].Is_complex()) {
                    throw Language_error(name + " needs real numbers, not complex numbers", node.children[i]->span);
                }
                numbers.push_back(arguments[i].Get_number());
            }
            if (numbers.size() < static_cast<std::size_t>(builtin.minimum_arguments)) {
                throw Language_error(fn::Describe_argument_count(builtin), node.span);
            }
            return numbers;
        }

        // f(2, 3): the arguments are calculated here, then the body with them as parameters
        Value Evaluate_user_call(const Node& node, const lang::User_function& function) {
            const std::string& name = function.Get_name();
            if (node.children.size() != function.Get_parameter_count()) {
                throw Language_error(name + " needs " + Arguments_text(function.Get_parameter_count()) + ": "
                                     + function.Get_head(), node.span);
            }
            std::vector<Value> arguments;
            arguments.reserve(node.children.size());
            for (const auto& child : node.children) {
                arguments.push_back(this->Evaluate(*child));
            }
            if (this->frames.size() >= MAX_CALL_DEPTH) {
                throw Language_error(TOO_DEEP, node.span);
            }
            const dLanguage::Span outer_span = this->frames.empty() ? node.span : this->frames.front().outer_span;
            this->frames.push_back(Call_frame{&function, std::move(arguments), this->loop_variables.size(), outer_span});
            Value result;
            try {
                result = this->Evaluate(function.Get_body());
            } catch (const Language_error& e) {
                this->frames.pop_back();
                if (!e.Get_detail().empty()) {
                    throw; // A deeper call made it already, with the place in the line (fast for deep recursion)
                }
                // The place in the body is in the text of the function, not in this line: show the function, and
                // mark the outermost call in the line
                const dLanguage::Span line_span = this->frames.empty() ? node.span : this->frames.front().outer_span;
                throw Language_error(std::string(e.what()) + ", inside " + name + ":", line_span,
                                     lang::Mark_in_input(function.text, e.Get_span(), ""));
            }
            this->frames.pop_back();
            return result;
        }

        // Only the needed branch is calculated, so If(x == 0, 0, 1/x) works
        // A list as condition picks item by item, like numpy's "where": If([1, 0], 5, 7) = [5, 7]. Then both branches
        // are calculated.
        Value Evaluate_if(const Node& node) {
            const Value condition = this->Evaluate(*node.children[0]);
            if (!condition.Is_list()) {
                const bool is_zero = !condition.Is_complex() && condition.Get_number().Is_zero(); // Complex: never 0
                Value result = this->Evaluate(*node.children[is_zero ? 2 : 1]);
                if (!condition.Is_exact()) { // With a rounded condition the branch itself could be the wrong one
                    result = this->With_exact(result, false);
                }
                return result;
            }
            const std::array<Value, 3> values{condition, this->Evaluate(*node.children[1]), this->Evaluate(*node.children[2])};
            try {
                lang::Scalar_functions choose{[&](const std::vector<Number>& numbers) {
                    const Number& chosen = numbers[0].Is_zero() ? numbers[2] : numbers[1];
                    return fn::With_exact(chosen, chosen.Is_exact_value() && numbers[0].Is_exact_value(), this->precision);
                }, [&](const std::vector<num::Complex>& numbers) {
                    const num::Complex& chosen = numbers[0].Is_zero() ? numbers[2] : numbers[1];
                    return Complex_with_exact(chosen, chosen.Is_exact_value() && numbers[0].Is_exact_value(), this->precision);
                }};
                return lang::Element_wise(values, choose, this->cancel);
            } catch (const fn::Argument_error& e) {
                throw Language_error(e.what(), node.children.at(e.Get_index())->span);
            }
        }

        // Every number of the value with this exact flag (only "false" makes sense: a known value can not become exact)
        Value With_exact(const Value& value, bool exact) const {
            return lang::Element_wise(value, [&](const Number& number) { return fn::With_exact(number, exact, this->precision); },
                                      [&](const num::Complex& number) { return Complex_with_exact(number, exact, this->precision); });
        }

        // Sum(k=a, b, f) and Prod(k=a, b, f)
        Value Evaluate_loop(const Node& node, const fn::Builtin& builtin, bool product) {
            const Node& start = *node.children[0];
            const std::string name(builtin.name);
            if (start.kind != Node_kind::ASSIGN || start.children.size() != 1) {
                throw Language_error("Write the first argument like k=1: " + name + "(k=a, b, f)", start.span);
            }
            if (lang::Is_ans(start.text)) {
                throw Language_error("ans can not be the loop variable", start.span);
            }
            if (lang::Is_reserved_name(start.text)) {
                throw Language_error(lang::RESERVED_NAME_MESSAGE, dLanguage::Span{start.span.position, start.text.size()});
            }
            const Value from = this->Evaluate(*start.children[0]);
            const Value to = this->Evaluate(*node.children[1]);
            const num::BigInt first = this->Loop_limit(from, *start.children[0], name);
            const num::BigInt last = this->Loop_limit(to, *node.children[1], name);
            bool all_exact = from.Is_exact() && to.Is_exact();
            Value result(fn::With_exact(Number::From_int(product ? 1 : 0), all_exact, this->precision));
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
                // A list as f gives a list: Sum(k=1, 3, [k, k^2]) = [6, 14]
                const std::array<Value, 2> values{result, term};
                result = lang::Element_wise(values, lang::Scalar_functions{[&](const std::vector<Number>& numbers) {
                    return product ? num::Multiply(numbers[0], numbers[1], this->precision)
                                   : num::Add(numbers[0], numbers[1], this->precision);
                }, [&](const std::vector<num::Complex>& numbers) {
                    return product ? num::Multiply(numbers[0], numbers[1], this->precision)
                                   : num::Add(numbers[0], numbers[1], this->precision);
                }}, this->cancel);
                i += num::BigInt(1);
            }
            this->loop_variables.pop_back();
            this->precision = outer_precision;
            result = lang::Element_wise(result, [&](const Number& number) { return fn::Round_to_precision(number, this->precision); },
                                        [&](const num::Complex& number) { return Round_to_precision(number, this->precision); });
            this->Note_loss(node, all_exact, result, this->Rounded_result_reason());
            return result;
        }

        // ---- Derivative, Integral and Solve (language/calculus.hpp) ----

        // The "x=a" of Derivative(x=a, f), Integral and Solve
        const Node& Variable_start(const Node& node, const std::string& usage) {
            const Node& start = *node.children[0];
            if (start.kind != Node_kind::ASSIGN || start.children.size() != 1) {
                throw Language_error("Write the first argument like x=1: " + usage, start.span);
            }
            if (lang::Is_ans(start.text)) {
                throw Language_error("ans can not be the variable here", start.span);
            }
            if (lang::Is_reserved_name(start.text)) {
                throw Language_error(lang::RESERVED_NAME_MESSAGE, dLanguage::Span{start.span.position, start.text.size()});
            }
            return start;
        }

        Number Number_value(const Node& node, const std::string& function) {
            const Value value = this->Evaluate(node);
            if (value.Is_list()) {
                throw Language_error(function + " needs a number here, not a list", node.span);
            }
            if (value.Is_complex()) {
                throw Language_error(function + " needs a real number here, not a complex number", node.span);
            }
            return value.Get_number();
        }

        // The real number of a value that is no list; a complex number is an error at "span"
        static const Number& Real_at(const Value& value, const dLanguage::Span& span) {
            if (value.Is_complex()) {
                throw Language_error("Expected a real number here, not a complex number", span);
            }
            return value.Get_number();
        }

        // The number of f in Integral, Solve and Limit: real, and not a list
        static const Number& Real_of(const Value& value, const std::string& function, const Node& body) {
            if (value.Is_list()) {
                throw Language_error(function + " needs f to be a number, not a list", body.span);
            }
            if (value.Is_complex()) {
                throw Language_error(function + " needs f to be a real number, not a complex number", body.span);
            }
            return value.Get_number();
        }

        // "body" with the variable "name" = x
        Value Evaluate_with(const std::string& name, const Value& x, const Node& body) {
            this->loop_variables.emplace_back(name, x);
            Value value = this->Evaluate(body);
            this->loop_variables.pop_back();
            return value;
        }

        // 'At(x=p, e): e with x = p (only the derivative makes it)
        Value Evaluate_at(const Node& node) {
            const Node& start = *node.children[0];
            return this->Evaluate_with(start.text, this->Evaluate(*start.children[0]), *node.children[1]);
        }

        // f with the variable "name" = x, as a function for Integrate_numerically and Find_zero. Calculates with the
        // precision that the evaluator has at that time.
        lang::Real_function Function_of(const std::string& name, const Node& body, const std::string& function) {
            return [this, &name, &body, function](const Number& x) {
                const Value value = this->Evaluate_with(name, x, body);
                return Real_of(value, function, body);
            };
        }

        // The tree of the derivative of "body" by "name", made once per line. Null when it is 0.
        const Node* Derivative_tree(const Node& body, const std::string& name) {
            auto found = this->derivative_trees.find(&body);
            if (found == this->derivative_trees.end()) {
                lang::Derivative_tools tools{this->variables, this->derived_functions};
                found = this->derivative_trees.emplace(&body, lang::Differentiate(body, name, tools)).first;
            }
            return found->second.get();
        }

        // Derivative(x=a, f): f' from the formula, calculated at x = a
        Value Evaluate_derivative(const Node& node) {
            const Node& start = this->Variable_start(node, "Derivative(x=a, f)");
            const std::string& name = start.text;
            const Value point = this->Evaluate(*start.children[0]);
            const Node& body = *node.children[1];
            // f itself first: where f has no value, it has no derivative either, and its error is clearer
            const Value value = this->Evaluate_with(name, point, body);
            const Node* tree = this->Derivative_tree(body, name);
            if (tree == nullptr) {
                return lang::Element_wise(value, [&](const Number& number) {
                    return fn::With_exact(Number(), number.Is_exact_value() && point.Is_exact(), this->precision);
                }, [&](const num::Complex& number) {
                    return num::Complex(fn::With_exact(Number(), number.Is_exact_value() && point.Is_exact(), this->precision));
                });
            }
            try {
                return this->Evaluate_with(name, point, *tree);
            } catch (const Language_error& e) {
                if (!e.Get_detail().empty()) {
                    throw;
                }
                throw Language_error("The derivative has no value here: " + std::string(e.what()), e.Get_span());
            }
        }

        // The exact fraction of a number, if it has one that is not too long
        std::optional<num::Fraction> Exact_fraction(const Number& value) const {
            if (!value.Is_exact()) {
                return std::nullopt;
            }
            if (value.Is_fraction()) {
                return value.Get_fraction();
            }
            try {
                return num::Decimal_to_fraction(value.Get_decimal(), 4 * this->precision.Working_digits() + 1000);
            } catch (const std::runtime_error&) {
                return std::nullopt;
            }
        }

        // The integral of a polynomial of this degree from its exact values at degree + 1 points. Nothing when a
        // value is not exact.
        std::optional<num::Fraction> Integral_of_polynomial(const std::string& name, const Node& body, const num::Fraction& a,
                                                            const num::Fraction& b, int degree) {
            std::vector<num::Fraction> values;
            for (int j = 0; j <= degree; j++) {
                num::Fraction x = a;
                if (j > 0) {
                    const num::Fraction part = num::Make_fraction(num::BigInt(j), num::BigInt(degree));
                    x = num::Add(a, num::Multiply(num::Subtract(b, a), part));
                }
                const Value value = this->Evaluate_with(name, Number::From_fraction(x, this->precision), body);
                const std::optional<num::Fraction> exact = this->Exact_fraction(Real_of(value, "Integral", body));
                if (!exact) {
                    return std::nullopt;
                }
                values.push_back(*exact);
            }
            return lang::Integrate_polynomial(a, b, values, this->cancel);
        }

        // Integral(x=a, b, f)
        Value Evaluate_integral(const Node& node) {
            const Node& start = this->Variable_start(node, "Integral(x=a, b, f)");
            const std::string& name = start.text;
            const int infinite_a = this->Infinity_sign(*start.children[0]);
            const int infinite_b = this->Infinity_sign(*node.children[1]);
            if (infinite_a != 0 || infinite_b != 0) {
                return this->Evaluate_infinite_integral(node, infinite_a, infinite_b);
            }
            Number a = this->Number_value(*start.children[0], "Integral");
            Number b = this->Number_value(*node.children[1], "Integral");
            const Node& body = *node.children[2];
            const bool inputs_exact = a.Is_exact_value() && b.Is_exact_value();
            const int order = num::Compare(a, b);
            if (order == 0) {
                return fn::With_exact(Number(), inputs_exact, this->precision);
            }
            if (order > 0) {
                std::swap(a, b); // From b to a is minus the integral from a to b
            }
            const auto with_sign = [&](const Number& value) { return order > 0 ? num::Negate(value) : value; };

            // A polynomial with exact values: exact through enough points
            const std::optional<num::Fraction> fraction_a = this->Exact_fraction(a);
            const std::optional<num::Fraction> fraction_b = this->Exact_fraction(b);
            if (fraction_a && fraction_b) {
                if (const std::optional<int> degree = lang::Polynomial_degree(body, name, this->variables)) {
                    if (const auto exact = this->Integral_of_polynomial(name, body, *fraction_a, *fraction_b, *degree)) {
                        const Value result(with_sign(Number::From_fraction(*exact, this->precision)));
                        this->Note_loss(node, true, result, this->Rounded_result_reason());
                        return result;
                    }
                }
            }

            // Otherwise numerically, with more digits for every value of f
            const dNumber::Precision outer = this->precision;
            this->precision.guard_digits += CALCULUS_GUARD_DIGITS;
            const lang::Real_function f = this->Function_of(name, body, "Integral");
            const dNumber::Precision normal = this->precision;
            const auto f_with_digits = [&](const Number& x, std::int64_t more_digits) {
                this->precision.guard_digits = normal.guard_digits + static_cast<std::int32_t>(more_digits);
                Number value = f(x);
                this->precision = normal;
                return value;
            };
            const num::Decimal integral = lang::Integrate_numerically(a, b, f_with_digits, outer.Working_digits(), this->cancel);
            this->precision = outer;
            const Value result(with_sign(fn::Rounded_result(integral, this->precision)));
            this->Note_loss(node, inputs_exact, result, "This integral was calculated numerically, to "
                                                        + this->Working_digits_text() + " digits");
            return result;
        }

        // +1 for Inf, -1 for -Inf, 0 for anything else. A variable called Inf hides it, like any constant.
        int Infinity_sign(const Node& node) const {
            if (node.kind == Node_kind::UNARY && node.operation == Operation::NEGATE) {
                return -this->Infinity_sign(*node.children[0]);
            }
            if (node.kind == Node_kind::UNARY && node.operation == Operation::PLUS) {
                return this->Infinity_sign(*node.children[0]);
            }
            if (node.kind != Node_kind::NAME || this->Find_variable(node.text) != nullptr) {
                return 0;
            }
            const fn::Constant* constant = fn::Find_constant(node.text);
            return constant != nullptr && constant->name == fn::INF_NAME ? 1 : 0;
        }

        // f with numbers far out: the "Inf" of these functions has no value of its own
        lang::Real_function_with_digits Function_with_digits(const std::string& name, const Node& body, const std::string& function) {
            return [this, &name, &body, function](const Number& x, std::int64_t more_digits) {
                const dNumber::Precision normal = this->precision;
                this->precision.guard_digits = normal.guard_digits + static_cast<std::int32_t>(more_digits);
                const Value value = this->Evaluate_with(name, x, body);
                this->precision = normal;
                return Real_of(value, function, body);
            };
        }

        // Integral(x=a, Inf, f), Integral(x=-Inf, b, f) and Integral(x=-Inf, Inf, f): numerically, never exact
        Value Evaluate_infinite_integral(const Node& node, int infinite_a, int infinite_b) {
            const Node& start = *node.children[0];
            const std::string& name = start.text;
            const Node& body = *node.children[2];
            if (infinite_a != 0 && infinite_a == infinite_b) {
                return Value(Number()); // From Inf to Inf
            }
            // From Inf down, or down to -Inf: minus the integral the other way
            const bool turned = infinite_a > 0 || infinite_b < 0;
            const Node* finite = infinite_a == 0 ? start.children[0].get() : infinite_b == 0 ? node.children[1].get() : nullptr;
            std::optional<Number> end;
            if (finite != nullptr) {
                end = this->Number_value(*finite, "Integral");
            }
            const bool inputs_exact = !end || end->Is_exact_value();

            const dNumber::Precision outer = this->precision;
            this->precision.guard_digits += CALCULUS_GUARD_DIGITS;
            const lang::Real_function_with_digits f = this->Function_with_digits(name, body, "Integral");
            const std::int64_t digits = outer.Working_digits();
            num::Decimal integral;
            if (end) {
                // a to Inf (the end is a), or -Inf to b (the end is b)
                const int direction = infinite_b > 0 || infinite_a > 0 ? 1 : -1;
                integral = lang::Integrate_to_infinity(*end, direction, f, digits, this->cancel);
            } else {
                // -Inf to Inf: -Inf to 0 and 0 to Inf
                const num::Decimal right = lang::Integrate_to_infinity(Number(), 1, f, digits, this->cancel);
                const num::Decimal left = lang::Integrate_to_infinity(Number(), -1, f, digits, this->cancel);
                integral = fn::Add_d(left, right, digits + 10);
            }
            this->precision = outer;
            Number result = fn::With_exact(fn::Rounded_result(integral, this->precision), false, this->precision);
            if (turned) {
                result = num::Negate(result);
            }
            const Value value(std::move(result));
            this->Note_loss(node, inputs_exact, value, "This integral was calculated numerically, to " + this->Working_digits_text() + " digits");
            return value;
        }

        // f(x) is exactly 0 for this x. Errors of f count as "no".
        bool Is_exact_zero(const std::string& name, const Node& body, const Number& x) {
            const dNumber::Precision saved_precision = this->precision;
            const std::size_t saved_variables = this->loop_variables.size();
            try {
                const Value value = this->Evaluate_with(name, x, body);
                return !value.Is_list() && !value.Is_complex() && value.Get_number().Is_zero() && value.Is_exact();
            } catch (const Language_error&) {
                this->precision = saved_precision;
                this->loop_variables.resize(saved_variables, {std::string(), Value()});
                return false;
            }
        }

        // Solve(x=a, b, f), or Solve(equations)
        Value Evaluate_solve(const Node& node) {
            if (!lang::Is_classic_solve(node)) {
                return this->Evaluate_equations(node);
            }
            const Node& start = this->Variable_start(node, "Solve(x=a, b, f)");
            const std::string& name = start.text;
            const Number a = this->Number_value(*start.children[0], "Solve");
            const Number b = this->Number_value(*node.children[1], "Solve");
            const Node& body = *node.children[2];
            const bool inputs_exact = a.Is_exact_value() && b.Is_exact_value();

            const dNumber::Precision outer = this->precision;
            this->precision.guard_digits += CALCULUS_GUARD_DIGITS;
            const lang::Zero zero = lang::Find_zero(a, b, this->Function_of(name, body, "Solve"), this->precision, this->cancel);
            this->precision = outer;

            // An exact zero: the found x itself, or a simple fraction close to it
            const Number found = fn::Round_to_precision(zero.x, this->precision);
            if (inputs_exact && zero.hit && found.Is_exact() && this->Is_exact_zero(name, body, found)) {
                return found;
            }
            if (inputs_exact) {
                try {
                    const num::Fraction close = num::Decimal_to_fraction(fn::To_decimal(zero.x, this->precision.Working_digits()),
                                                                         4 * this->precision.Working_digits() + 1000);
                    const std::int64_t digits = std::min<std::int64_t>(MAX_ZERO_DENOMINATOR_DIGITS, this->precision.Working_digits() / 2 - 5);
                    const num::Fraction guess = fn::Best_fraction(close, num::BigInt::Power_of_ten(static_cast<std::uint64_t>(std::max<std::int64_t>(1, digits))));
                    const Number candidate = Number::From_fraction(guess, this->precision);
                    const bool inside = num::Compare(candidate, num::Compare(a, b) <= 0 ? a : b) >= 0
                                     && num::Compare(candidate, num::Compare(a, b) <= 0 ? b : a) <= 0;
                    if (candidate.Is_exact() && inside && this->Is_exact_zero(name, body, candidate)) {
                        return candidate;
                    }
                } catch (const std::runtime_error&) {
                    // No fraction: then the rounded zero
                }
            }
            const Value result(fn::With_exact(found, false, this->precision));
            this->Note_loss(node, inputs_exact, result, "This zero was found numerically, to " + this->Working_digits_text() + " digits");
            return result;
        }

        // ---- Equations: Solve(x + y = 3, x - y = 1) and Roots(x^2 = 2) ----

        // "calculate" with these values for "names", like loop variables
        template <typename Calculate>
        auto With_values(const std::vector<std::string>& names, const std::vector<Value>& values, Calculate calculate) {
            const std::size_t base = this->loop_variables.size();
            for (std::size_t i = 0; i < names.size(); i++) {
                this->loop_variables.emplace_back(names[i], values[i]);
            }
            try {
                auto result = calculate();
                this->loop_variables.resize(base);
                return result;
            } catch (...) {
                this->loop_variables.resize(base);
                throw;
            }
        }

        // A name without a value here: an unknown of the equations
        void Add_unknown(const std::string& name, const std::vector<std::string>& bound, std::vector<std::string>& names) const {
            const bool known = std::ranges::find(bound, name) != bound.end() || lang::Is_ans(name) || lang::Is_reserved_name(name)
                            || this->Find_variable(name) != nullptr || fn::Find_constant(name) != nullptr
                            || this->variables.functions.contains(name) || fn::Find_builtin(name) != nullptr;
            if (!known && std::ranges::find(names, name) == names.end()) {
                names.push_back(name);
            }
        }

        // The names without a value in the tree, not those that Sum or Integral bind inside ("k=1")
        void Collect_unknowns(const Node& node, std::vector<std::string>& bound, std::vector<std::string>& names) const {
            if (node.kind == Node_kind::NAME) {
                this->Add_unknown(node.text, bound, names);
                return;
            }
            if (node.kind == Node_kind::ASSIGN) { // An equation x = ...
                this->Add_unknown(node.text, bound, names);
            }
            const bool binds = Is_loop_call(node) && !node.children.empty() && node.children[0]->kind == Node_kind::ASSIGN
                            && (!Takes_equations(node) || lang::Is_classic_solve(node));
            if (binds) {
                const Node& start = *node.children[0];
                this->Collect_unknowns(*start.children[0], bound, names);
                bound.push_back(start.text);
                for (std::size_t i = 1; i < node.children.size(); i++) {
                    this->Collect_unknowns(*node.children[i], bound, names);
                }
                bound.pop_back();
                return;
            }
            for (const auto& child : node.children) {
                this->Collect_unknowns(*child, bound, names);
            }
        }

        static std::string Names_text(const std::vector<std::string>& names) {
            std::string text;
            for (std::size_t i = 0; i < names.size(); i++) {
                text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
            }
            return text;
        }

        Value Difference(const Value& a, const Value& b) const {
            if (!a.Is_complex() && !b.Is_complex()) {
                return Value(num::Subtract(a.Get_number(), b.Get_number(), this->precision));
            }
            return Value(num::Subtract(a.Get_complex(), b.Get_complex(), this->precision));
        }

        static bool Is_zero_value(const Value& value) {
            return value.Is_complex() ? value.Get_complex().Is_zero() : value.Get_number().Is_zero();
        }

        // About log10 of the size; -infinity for 0
        static double Log10_size(const Value& value) {
            const num::Complex z = value.Get_complex();
            double size = -std::numeric_limits<double>::infinity();
            for (const Number* part : {&z.Get_real(), &z.Get_imaginary()}) {
                if (!part->Is_zero()) {
                    size = std::max(size, fn::Log10_abs(fn::To_decimal(*part, 20)));
                }
            }
            return size;
        }

        // left - right of each equation, with these values of the unknowns
        std::vector<Value> Residuals(const std::vector<std::unique_ptr<Node>>& differences, const std::vector<std::string>& names,
                                     const std::vector<Value>& point) {
            return this->With_values(names, point, [&] {
                std::vector<Value> values;
                for (const auto& difference : differences) {
                    Value value = this->Evaluate(*difference);
                    if (value.Is_list()) {
                        throw Language_error("Solve needs equations of numbers, not of lists", difference->span);
                    }
                    values.push_back(std::move(value));
                }
                return values;
            });
        }

        Value Matrix_function(std::string_view name, std::span<const Value> arguments) {
            fn::Call_context context{this->precision, this->random, this->cancel};
            return lang::Find_matrix_function(name)(arguments, context);
        }

        // Solve(x + y = 3, x - y = 1): the unknowns are the names without a value, in the order of the alphabet. One
        // unknown gives a number, more give a list.
        Value Evaluate_equations(const Node& node) {
            for (const auto& child : node.children) {
                if (!lang::Is_equation(*child)) {
                    throw Language_error(fn::Describe_argument_count(*fn::Find_builtin("Solve")), child->span);
                }
            }
            std::vector<std::unique_ptr<Node>> differences;
            std::vector<std::string> names;
            std::vector<std::string> bound;
            for (const auto& child : node.children) {
                this->Collect_unknowns(*child, bound, names);
                differences.push_back(lang::Equation_difference(*child));
            }
            if (names.empty()) {
                throw Language_error("Every name in these equations has a value, so there is nothing to find. Solve finds the "
                                     "names without a value", node.span);
            }
            std::ranges::sort(names);
            const bool linear = std::ranges::all_of(differences, [&](const std::unique_ptr<Node>& difference) {
                const std::optional<int> degree = lang::Total_degree(*difference, names, this->variables);
                return degree && *degree <= 1;
            });
            const std::vector<Value> solution = linear ? this->Solve_linear(node, differences, names)
                                                       : this->Solve_newton(node, differences, names);
            return solution.size() == 1 ? solution[0] : Value::Make_list(solution);
        }

        // Linear equations: the coefficients from the values at 0 and at each unit point, then Gauss-Jordan (exact
        // with exact numbers)
        std::vector<Value> Solve_linear(const Node& node, const std::vector<std::unique_ptr<Node>>& differences,
                                        const std::vector<std::string>& names) {
            const std::size_t count = names.size();
            const std::vector<Value> origin(count, Value(Number()));
            const std::vector<Value> at_origin = this->Residuals(differences, names, origin);
            std::vector<std::vector<Value>> rows(differences.size());
            for (std::size_t j = 0; j < count; j++) {
                std::vector<Value> point = origin;
                point[j] = Value(Number::From_int(1));
                const std::vector<Value> at_point = this->Residuals(differences, names, point);
                for (std::size_t i = 0; i < rows.size(); i++) {
                    rows[i].push_back(this->Difference(at_point[i], at_origin[i]));
                }
            }
            std::vector<Value> matrix_rows;
            for (std::size_t i = 0; i < rows.size(); i++) {
                rows[i].push_back(this->Difference(Value(Number()), at_origin[i]));
                matrix_rows.push_back(Value::Make_list(rows[i]));
            }
            const Value matrix = Value::Make_list(std::move(matrix_rows));
            const bool inputs_exact = matrix.Is_exact();
            const std::array<Value, 1> arguments{matrix};
            const Value reduced = this->Matrix_function("Rref", arguments);
            std::vector<std::optional<Value>> solution(count);
            for (const Value& row : reduced.Get_items()) {
                const std::vector<Value>& cells = row.Get_items();
                std::size_t first = 0;
                while (first < cells.size() && Is_zero_value(cells[first])) {
                    first++;
                }
                if (first == count) {
                    throw Language_error("These equations have no solution: they contradict each other", node.span);
                }
                if (first < count) {
                    solution[first] = cells[count];
                }
            }
            std::vector<std::string> open;
            std::vector<Value> values;
            for (std::size_t j = 0; j < count; j++) {
                if (solution[j]) {
                    values.push_back(*solution[j]);
                } else {
                    open.push_back(names[j]);
                }
            }
            if (!open.empty()) {
                throw Language_error("These equations have many solutions: they do not fix " + Names_text(open)
                                     + ". Solve needs as many independent equations as unknowns", node.span);
            }
            for (const Value& value : values) {
                this->Note_loss(node, inputs_exact, value, this->Rounded_result_reason());
            }
            return values;
        }

        // Equations that are not linear: Newton's method with the derivatives (the Jacobian matrix), from a few start
        // values. Finds one solution; an exact one when a simple fraction close to it fits exactly.
        std::vector<Value> Solve_newton(const Node& node, const std::vector<std::unique_ptr<Node>>& differences,
                                        const std::vector<std::string>& names) {
            const std::size_t count = names.size();
            if (differences.size() != count) {
                throw Language_error(std::format("These equations are not linear, so Solve needs as many equations as unknowns: {} for {}",
                                                 differences.size(), Names_text(names)), node.span);
            }
            lang::Derivative_tools tools{this->variables, this->derived_functions};
            std::vector<std::vector<std::unique_ptr<Node>>> slopes(count);
            for (std::size_t i = 0; i < count; i++) {
                for (const std::string& name : names) {
                    slopes[i].push_back(lang::Differentiate(*differences[i], name, tools));
                }
            }
            const dNumber::Precision outer = this->precision;
            this->precision.guard_digits += CALCULUS_GUARD_DIGITS;
            const double digits = static_cast<double>(this->precision.Working_digits());
            const auto real = [&](const std::vector<Value>& values) {
                for (const Value& value : values) {
                    if (value.Is_complex()) {
                        throw Language_error("Solve needs real numbers for equations that are not linear", node.span);
                    }
                }
                return values;
            };
            const auto size_of = [](const std::vector<Value>& values) {
                double size = -std::numeric_limits<double>::infinity();
                for (const Value& value : values) {
                    size = std::max(size, Log10_size(value));
                }
                return size;
            };
            std::string last_error;
            std::optional<std::vector<Value>> found;
            for (const double start : NEWTON_STARTS) {
                std::vector<Value> x;
                for (std::size_t j = 0; j < count; j++) {
                    x.emplace_back(Number::From_decimal(fn::From_double(start * (1.0 + 0.13 * static_cast<double>(j))), false));
                }
                try {
                    std::vector<Value> f = real(this->Residuals(differences, names, x));
                    for (int step = 0; step < MAX_NEWTON_STEPS && !found; step++) {
                        if (size_of(f) == -std::numeric_limits<double>::infinity()) {
                            found = x; // Exactly 0
                            break;
                        }
                        // J delta = -f
                        const std::vector<Value> jacobian = this->With_values(names, x, [&] {
                            std::vector<Value> rows;
                            for (std::size_t i = 0; i < count; i++) {
                                std::vector<Value> row;
                                for (std::size_t j = 0; j < count; j++) {
                                    row.push_back(slopes[i][j] ? this->Evaluate(*slopes[i][j]) : Value(Number()));
                                }
                                rows.push_back(Value::Make_list(std::move(row)));
                            }
                            return rows;
                        });
                        std::vector<Value> minus_f;
                        for (const Value& value : f) {
                            minus_f.push_back(this->Difference(Value(Number()), value));
                        }
                        // Inv(J) @ -f, not Linsolve: that would count the tiny f close to the solution as rounding noise
                        const std::array<Value, 1> arguments{Value::Make_list(jacobian)};
                        const Value inverse = this->Matrix_function("Inv", arguments);
                        const std::vector<Value> delta = real(lang::Matrix_multiply(inverse, Value::Make_list(minus_f), this->precision,
                                                                                    this->cancel).Get_items());
                        // Half steps while f gets bigger (or has no value there)
                        Number factor = Number::From_int(1);
                        std::vector<Value> next;
                        std::vector<Value> next_f;
                        for (int halving = 0; halving < 30; halving++) {
                            next.clear();
                            for (std::size_t j = 0; j < count; j++) {
                                next.emplace_back(num::Add(x[j].Get_number(), num::Multiply(factor, delta[j].Get_number(), this->precision), this->precision));
                            }
                            try {
                                next_f = real(this->Residuals(differences, names, next));
                                if (size_of(next_f) <= size_of(f) + 0.5 || halving == 29) {
                                    break;
                                }
                            } catch (const num::Cancelled_error&) {
                                throw;
                            } catch (const std::runtime_error&) {
                                if (halving == 29) {
                                    throw;
                                }
                            }
                            factor = num::Divide(factor, Number::From_int(2), this->precision);
                        }
                        // Only a whole step counts: a halved one is small without being close
                        bool settled = num::Compare(factor, Number::From_int(1)) == 0;
                        for (std::size_t j = 0; j < count; j++) {
                            const double change = Log10_size(Value(num::Subtract(next[j].Get_number(), x[j].Get_number(), this->precision)));
                            settled = settled && change < std::max(Log10_size(next[j]), 0.0) - digits + 3;
                        }
                        x = std::move(next);
                        f = std::move(next_f);
                        if (settled) {
                            found = x;
                        }
                    }
                } catch (const num::Cancelled_error&) {
                    throw;
                } catch (const std::runtime_error& e) {
                    last_error = e.what();
                }
                if (found) {
                    break;
                }
            }
            this->precision = outer;
            if (!found) {
                throw Language_error("Solve found no solution: Newton's method did not settle from any of its start values"
                                     + (last_error.empty() ? std::string() : " (" + last_error + ")")
                                     + ". For one unknown, Solve(x=a, b, f) searches between a and b", node.span);
            }
            // A solution of simple fractions that fits exactly
            try {
                const std::int64_t denominator_digits = std::clamp<std::int64_t>(this->precision.Working_digits() / 2 - 5, 1, MAX_ZERO_DENOMINATOR_DIGITS);
                std::vector<Value> candidate;
                for (const Value& value : *found) {
                    const num::Fraction close = num::Decimal_to_fraction(fn::To_decimal(value.Get_number(), this->precision.Working_digits()),
                                                                         4 * this->precision.Working_digits() + 1000);
                    const num::Fraction guess = fn::Best_fraction(close, num::BigInt::Power_of_ten(static_cast<std::uint64_t>(denominator_digits)));
                    candidate.emplace_back(Number::From_fraction(guess, this->precision));
                }
                const std::vector<Value> check = this->Residuals(differences, names, candidate);
                if (std::ranges::all_of(check, [](const Value& value) { return value.Is_exact() && Is_zero_value(value); })) {
                    return candidate;
                }
            } catch (const num::Cancelled_error&) {
                throw;
            } catch (const std::runtime_error&) {
                // No fractions: the rounded solution
            }
            std::vector<Value> values;
            for (const Value& value : *found) {
                values.emplace_back(fn::With_exact(fn::Round_to_precision(value.Get_number(), this->precision), false, this->precision));
                this->Note_loss(node, true, values.back(), "This solution was found numerically (Newton's method), to "
                                                         + this->Working_digits_text() + " digits. There can be other solutions");
            }
            return values;
        }

        // Roots(f), Roots(x, f): f is a polynomial in x, or an equation of two
        Value Evaluate_roots(const Node& node) {
            const Node& body_node = *node.children.back();
            std::string name;
            if (node.children.size() == 2) {
                const Node& variable = *node.children[0];
                if (variable.kind != Node_kind::NAME) {
                    throw Language_error("Write the variable first, like Roots(x, x^2 - 2)", variable.span);
                }
                if (lang::Is_ans(variable.text)) {
                    throw Language_error("ans can not be the variable here", variable.span);
                }
                if (lang::Is_reserved_name(variable.text)) {
                    throw Language_error(lang::RESERVED_NAME_MESSAGE, variable.span);
                }
                name = variable.text;
            } else {
                std::vector<std::string> names;
                std::vector<std::string> bound;
                this->Collect_unknowns(body_node, bound, names);
                if (names.size() > 1) {
                    std::ranges::sort(names);
                    throw Language_error("Which one is the variable? " + Names_text(names) + " have no value. Write it first, like Roots("
                                         + names[0] + ", f)", node.span);
                }
                if (names.empty()) {
                    names.emplace_back("x"); // x has a value (or f has no name): still x
                }
                name = names[0];
            }
            std::unique_ptr<Node> difference;
            const Node* body = &body_node;
            if (lang::Is_equation(body_node)) {
                difference = lang::Equation_difference(body_node);
                body = difference.get();
            }
            const std::optional<int> degree = lang::Polynomial_degree(*body, name, this->variables);
            if (!degree) {
                throw Language_error("Roots needs a polynomial in " + name + ", like " + name + "^3 - 2*" + name + " + 1", body_node.span);
            }
            std::vector<num::Complex> values;
            for (int j = 0; j <= *degree; j++) {
                const Value value = this->Evaluate_with(name, Number::From_int(j), *body);
                if (value.Is_list()) {
                    throw Language_error("Roots needs f to be a number, not a list", body_node.span);
                }
                values.push_back(value.Get_complex());
            }
            const bool inputs_exact = std::ranges::all_of(values, [](const num::Complex& value) { return value.Is_exact_value(); });
            const std::vector<num::Complex> coefficients = lang::Polynomial_from_values(values, this->precision, this->cancel);
            std::vector<Value> roots;
            for (const num::Complex& root : lang::Polynomial_roots(coefficients, this->precision, this->cancel)) {
                roots.emplace_back(root);
            }
            const Value result = Value::Make_list(std::move(roots));
            this->Note_loss(node, inputs_exact, result, "Roots that are no fractions were found numerically (Aberth's method), to "
                                                        + this->Working_digits_text() + " digits");
            return result;
        }

        // ---- Limit ----

        // f(x) with the precision of now, or nothing where f has no value
        std::optional<Number> Try_value(const std::string& name, const Node& body, const Number& x) {
            const dNumber::Precision saved_precision = this->precision;
            const std::size_t saved_variables = this->loop_variables.size();
            Value value;
            try {
                value = this->Evaluate_with(name, x, body);
            } catch (const Language_error&) {
                this->precision = saved_precision;
                this->loop_variables.resize(saved_variables, {std::string(), Value()});
                return std::nullopt;
            }
            return Real_of(value, "Limit", body);
        }

        // The values close to the point only help to find the limit: what they lost is no reason for /why
        void Forget_losses_from(std::size_t count) {
            this->losses.erase(this->losses.begin() + static_cast<std::ptrdiff_t>(std::min(count, this->losses.size())),
                               this->losses.end());
        }

        static Number Power_of_ten(std::int64_t exponent) {
            return Number::From_decimal(num::Decimal{num::BigInt(1), exponent}, true);
        }

        // Does f stay close to its value at the point? It is compared at the distances h = 10^-(W + 10) and
        // 10^-(W + 30), with 2 W + 60 digits: for a continuous f the change at the second h is far smaller (a jump,
        // like Floor at 0, stays the same). "side" 0 checks both sides. A side where f has no value is left out.
        bool Is_continuous(const std::string& name, const Node& point, const Node& body, int side) {
            const dNumber::Precision saved = this->precision;
            const std::size_t saved_losses = this->losses.size();
            const std::int64_t working = saved.Working_digits();
            // More significant digits, not guard digits: Sin(x) of a rounded x counts what is below |x| 10^-N as noise
            this->precision.significant_digits = saved.significant_digits + static_cast<std::int32_t>(working + 60);
            const std::int64_t digits = this->precision.Working_digits();
            const Number a = this->Number_value(point, "Limit");
            const std::optional<Number> center = this->Try_value(name, body, a);
            bool any = false;
            bool continuous = center.has_value();
            for (const int direction : {-1, 1}) {
                if (!continuous || (side != 0 && direction != side)) {
                    continue;
                }
                const auto change_at = [&](std::int64_t m) -> std::optional<Number> {
                    const Number h = Power_of_ten(-m);
                    const Number x = num::Add(a, direction > 0 ? h : num::Negate(h), this->precision);
                    const std::optional<Number> value = this->Try_value(name, body, x);
                    if (!value) {
                        return std::nullopt;
                    }
                    return num::Abs(num::Subtract(*value, *center, this->precision));
                };
                const std::optional<Number> near = change_at(working + 10);
                const std::optional<Number> nearer = change_at(working + 30);
                if (!near || !nearer) {
                    continue;
                }
                any = true;
                const Number noise = num::Multiply(num::Abs(*center), Power_of_ten(10 - digits), this->precision);
                const bool shrinks = num::Compare(*nearer, num::Multiply(*near, Power_of_ten(-5), this->precision)) <= 0;
                continuous = nearer->Is_zero() || shrinks || num::Compare(*nearer, noise) <= 0;
            }
            this->precision = saved;
            this->Forget_losses_from(saved_losses);
            return any && continuous;
        }

        // The limit without numbers close to the point: f(a) where f is continuous, and L'Hopital's rule for 0/0
        // (g / h with g(a) = h(a) = 0 becomes g' / h'). So it is exact where f(a) is: Limit(x=0, Sin(x)/x) = 1.
        std::optional<Value> Limit_by_value(const std::string& name, const Node& point, const Node& body, const Number& a, int side) {
            const Node* current = &body;
            for (int step = 0; step <= MAX_LHOPITAL_STEPS; step++) {
                if (const std::optional<Number> value = this->Try_value(name, *current, a)) {
                    if (this->Is_continuous(name, point, *current, side)) {
                        return Value(*value);
                    }
                    return std::nullopt; // A jump: then from both sides with numbers
                }
                const bool quotient = current->kind == Node_kind::BINARY && current->operation == Operation::DIVIDE;
                if (!quotient || !a.Is_exact_value()) {
                    return std::nullopt;
                }
                const Node& top = *current->children[0];
                const Node& bottom = *current->children[1];
                if (!this->Is_exact_zero(name, top, a) || !this->Is_exact_zero(name, bottom, a)
                    || !this->Is_continuous(name, point, top, side) || !this->Is_continuous(name, point, bottom, side)) {
                    return std::nullopt;
                }
                std::unique_ptr<Node> next;
                try {
                    lang::Derivative_tools tools{this->variables, this->derived_functions};
                    next = lang::Lhopital_quotient(*current, name, tools);
                } catch (const Language_error&) {
                    return std::nullopt; // No derivative (Fac(x)): then with numbers
                }
                if (!next) {
                    return std::nullopt;
                }
                this->limit_trees.push_back(std::move(next));
                current = this->limit_trees.back().get();
            }
            return std::nullopt;
        }

        // "Inf", "-Inf", or the limit to 10 digits, for messages
        static std::string Limit_text(const lang::Limit_side& limit) {
            switch (limit.kind) {
                case lang::Limit_kind::INFINITE: return limit.sign > 0 ? "Inf" : "-Inf";
                case lang::Limit_kind::ZERO:     return "0";
                default:                         return std::format("{:.10g}", fn::To_double(limit.value));
            }
        }

        // Limit(x=a, f) and Limit(x=a, f, s)
        Value Evaluate_limit(const Node& node) {
            const Node& start = this->Variable_start(node, "Limit(x=a, f)");
            const std::string& name = start.text;
            const Node& point = *start.children[0];
            const Node& body = *node.children[1];
            const int infinity = this->Infinity_sign(point);
            int side = 0; // Both sides
            if (node.children.size() == 3) {
                const Node& side_node = *node.children[2];
                if (infinity != 0) {
                    throw Language_error("A limit at Inf has only one side: leave s away", side_node.span);
                }
                const Number s = this->Number_value(side_node, "Limit");
                if (!s.Is_exact() || num::Compare(num::Abs(s), Number::From_int(1)) != 0) {
                    throw Language_error("s must be 1 (only x > a) or -1 (only x < a)", side_node.span);
                }
                side = s.Sign();
            }
            bool inputs_exact = true;
            if (infinity == 0) {
                const Number a = this->Number_value(point, "Limit");
                inputs_exact = a.Is_exact_value();
                if (std::optional<Value> value = this->Limit_by_value(name, point, body, a, side)) {
                    return *value;
                }
            }

            // With numbers ever closer to the point
            const dNumber::Precision outer = this->precision;
            const std::size_t saved_losses = this->losses.size();
            const auto limit_from = [&](int direction) {
                const lang::Limit_function f = [&](std::int64_t m, std::int64_t digits) -> std::optional<num::Decimal> {
                    this->precision.significant_digits = static_cast<std::int32_t>(digits - outer.guard_digits);
                    Number x;
                    if (infinity != 0) {
                        x = Power_of_ten(m);
                    } else {
                        const Number h = Power_of_ten(-m);
                        x = num::Add(this->Number_value(point, "Limit"), direction > 0 ? h : num::Negate(h), this->precision);
                    }
                    if (direction < 0 && infinity != 0) {
                        x = num::Negate(x);
                    }
                    const std::optional<Number> value = this->Try_value(name, body, x);
                    this->precision = outer;
                    return value ? std::optional<num::Decimal>(fn::To_decimal(*value, digits)) : std::nullopt;
                };
                const lang::Limit_side limit = lang::Limit_from_one_side(f, outer.Working_digits(), infinity != 0, this->cancel);
                this->precision = outer;
                return limit;
            };
            lang::Limit_side limit;
            if (infinity != 0) {
                limit = limit_from(infinity);
            } else if (side != 0) {
                limit = limit_from(side);
            } else {
                const lang::Limit_side below = limit_from(-1);
                const lang::Limit_side above = limit_from(1);
                limit = below.kind == lang::Limit_kind::NO_VALUE ? above : below;
                const bool both = below.kind != lang::Limit_kind::NO_VALUE && above.kind != lang::Limit_kind::NO_VALUE;
                const bool known = below.kind != lang::Limit_kind::UNKNOWN && above.kind != lang::Limit_kind::UNKNOWN;
                if (both && known) {
                    bool same = below.kind == above.kind && below.sign == above.sign;
                    if (same && below.kind == lang::Limit_kind::VALUE) {
                        const num::Decimal difference = fn::Subtract_d(below.value, above.value, 20);
                        same = difference.mantissa.Is_zero()
                            || num::Top_digit_position(difference) < num::Top_digit_position(above.value) - outer.Working_digits();
                    }
                    if (!same) {
                        throw Language_error("The limits from both sides are different: " + Limit_text(below) + " from below (x < a), "
                                             + Limit_text(above) + " from above (x > a)", node.span);
                    }
                }
                if (both && !known) {
                    limit.kind = lang::Limit_kind::UNKNOWN;
                }
            }
            this->Forget_losses_from(saved_losses);
            switch (limit.kind) {
                case lang::Limit_kind::NO_VALUE:
                    throw Language_error("f has no value close to this point", node.span);
                case lang::Limit_kind::UNKNOWN:
                    throw Language_error("This limit could not be found: close to the point f does not settle down (it changes "
                                         "too slowly, or keeps swinging)", node.span);
                case lang::Limit_kind::INFINITE:
                    throw Language_error("f grows without end, the limit is " + Limit_text(limit) + " (that is no number)", node.span);
                default:
                    break;
            }
            const Number number = limit.kind == lang::Limit_kind::ZERO ? Number() : fn::Rounded_result(limit.value, this->precision);
            const Value result(fn::With_exact(number, false, this->precision));
            this->Note_loss(node, inputs_exact, result, "This limit was calculated numerically, to " + this->Working_digits_text() + " digits");
            return result;
        }

        num::BigInt Loop_limit(const Value& limit, const Node& node, const std::string& function) const {
            if (limit.Is_list()) {
                throw Language_error(function + " needs whole numbers as limits, not a list", node.span);
            }
            const Number& value = Real_at(limit, node.span);
            if (!value.Is_integer()) {
                throw Language_error(function + " needs whole numbers as limits", node.span);
            }
            if (!value.Is_fraction()) {
                // A whole decimal is at least 10^(N+G): far more steps than allowed anyway
                throw Language_error(function + " can do at most " + std::to_string(MAX_LOOP_STEPS) + " steps", node.span);
            }
            return value.Get_fraction().numerator;
        }

        Value Evaluate_list(const Node& node) {
            std::vector<Value> items;
            items.reserve(node.children.size());
            for (const auto& child : node.children) {
                items.push_back(this->Evaluate(*child));
            }
            return Value::Make_list(std::move(items));
        }

        // x[0], x[-1] (from the end), x[[0, 2]] (a list of those items)
        Value Evaluate_index(const Node& node) {
            const Value list = this->Evaluate(*node.children[0]);
            const Value index = this->Evaluate(*node.children[1]);
            if (!list.Is_list()) {
                throw Language_error("Only a list has items, this is a number", node.children[0]->span);
            }
            return this->Select(list.Get_items(), index, *node.children[1]);
        }

        Value Select(const std::vector<Value>& items, const Value& index, const Node& index_node) {
            if (index.Is_list()) {
                std::vector<Value> selected;
                selected.reserve(index.Get_items().size());
                for (const Value& one : index.Get_items()) {
                    selected.push_back(this->Select(items, one, index_node));
                }
                return Value::Make_list(std::move(selected));
            }
            const Number& position = Real_at(index, index_node.span);
            const Value& item = items[this->Item_position(items, position, index_node)];
            // With a rounded index it could be another item
            return position.Is_exact() ? item : this->With_exact(item, false);
        }

        // Where x[position] is in the items. Throws for a broken or too big index.
        std::size_t Item_position(const std::vector<Value>& items, const Number& position, const Node& index_node) const {
            if (!position.Is_integer()) {
                throw Language_error("An index must be a whole number", index_node.span);
            }
            const auto size = static_cast<std::int64_t>(items.size());
            // A whole decimal has more than N + G digits, so it is far outside
            std::int64_t at = size;
            if (position.Is_fraction() && position.Get_fraction().numerator.Fits_int64()) {
                at = position.Get_fraction().numerator.To_int64();
                at = at < 0 && at >= -size ? at + size : at;
            }
            if (at < 0 || at >= size) {
                if (size == 0) {
                    throw Language_error("The list is empty, it has no items", index_node.span);
                }
                throw Language_error("This index is outside the list: it has " + std::to_string(size) + (size == 1 ? " item" : " items")
                                     + ", from 0 to " + std::to_string(size - 1) + " (or -" + std::to_string(size) + " to -1 from the end)",
                                     index_node.span);
            }
            return static_cast<std::size_t>(at);
        }

        Value Evaluate_assign(const Node& node) {
            if (lang::Is_ans(node.text)) {
                throw Language_error("ans is the last result and can not be changed", node.operator_span);
            }
            if (lang::Is_reserved_name(node.text)) {
                throw Language_error(lang::RESERVED_NAME_MESSAGE, dLanguage::Span{node.span.position, node.text.size()});
            }
            Value value = this->Evaluate(*node.children[0]);
            if (node.children.size() > 1) {
                value = this->Change_item(node, value); // x[0] = 1: the whole list with the new item
            }
            this->assigned.insert_or_assign(node.text, value);
            return value;
        }

        // x[1][0] = item. The value is calculated first, then the indices (like Python).
        Value Change_item(const Node& node, const Value& item) {
            const dLanguage::Span name_span{node.span.position, node.text.size()};
            if (this->Find_local(node.text) != nullptr) {
                throw Language_error("Only a variable can be changed, " + node.text + " is a loop variable or parameter", name_span);
            }
            // The value from this line, or the stored one
            const Value* list = nullptr;
            if (const auto found = this->assigned.find(node.text); found != this->assigned.end()) {
                list = &found->second;
            } else if (const auto stored = this->variables.values.find(node.text); stored != this->variables.values.end()) {
                list = &stored->second;
            }
            if (list == nullptr) {
                if (const auto function = this->variables.functions.find(node.text); function != this->variables.functions.end()) {
                    throw Language_error(node.text + " is a function, write " + function->second.Get_head(), name_span);
                }
                throw Language_error("\"" + node.text + "\" is not defined", name_span);
            }
            if (!list->Is_list()) {
                throw Language_error("Only a list has items, " + node.text + " is a number", name_span);
            }
            return this->Replace_item(*list, node, 1, item);
        }

        // A copy of "list" with the item at the index node.children[child] replaced (deeper for x[1][0])
        Value Replace_item(const Value& list, const Node& node, std::size_t child, const Value& item) {
            const Node& index_node = *node.children[child];
            const Value index = this->Evaluate(index_node);
            if (index.Is_list()) {
                throw Language_error("Change one item at a time, like x[0] = 1", index_node.span);
            }
            const Number& position = Real_at(index, index_node.span);
            std::vector<Value> items = list.Get_items();
            const std::size_t at = this->Item_position(items, position, index_node);
            if (child + 1 < node.children.size()) {
                if (!items[at].Is_list()) {
                    throw Language_error("Only a list has items, this item is a number", index_node.span);
                }
                items[at] = this->Replace_item(items[at], node, child + 1, item);
            } else {
                items[at] = item;
            }
            Value result = Value::Make_list(std::move(items));
            // With a rounded index another item could be the changed one
            return position.Is_exact() ? result : this->With_exact(result, false);
        }
    };
}

namespace lang {

    std::string User_function::Get_head() const {
        std::string head = this->Get_name() + "(";
        for (std::size_t i = 0; i < this->Get_parameter_count(); i++) {
            head += (i == 0 ? "" : ", ") + this->Get_parameter(i);
        }
        return head + ")";
    }

    User_function Make_user_function(std::string_view text, std::shared_ptr<const dLanguage::Node> tree) {
        const Node& define = *tree;
        if (Is_ans(define.text)) {
            throw Language_error("ans is the last result, it can not be a function",
                                 dLanguage::Span{define.span.position, define.text.size()});
        }
        if (Is_reserved_name(define.text)) {
            throw Language_error(RESERVED_NAME_MESSAGE, dLanguage::Span{define.span.position, define.text.size()});
        }
        for (std::size_t i = 0; i + 1 < define.children.size(); i++) {
            if (Is_ans(define.children[i]->text)) {
                throw Language_error("ans can not be a parameter", define.children[i]->span);
            }
            if (Is_reserved_name(define.children[i]->text)) {
                throw Language_error(RESERVED_NAME_MESSAGE, define.children[i]->span);
            }
        }
        Check_no_assignment(*define.children.back());
        return User_function{std::string(text), std::move(tree)};
    }

    Evaluation Evaluate(const dLanguage::Node& tree, const Variables& variables, const dNumber::Precision& precision,
                        const std::mt19937_64& random, const std::atomic<bool>* cancel) {
        return Evaluator(variables, precision, random, cancel).Run(tree);
    }

    std::string Result_to_text(const Value& value, const dNumber::Output_settings& output, const dNumber::Precision& precision) {
        return (value.Is_exact() ? "= " : APPROXIMATELY + " ") + lang::Value_to_text(value, output, precision);
    }

    bool Is_reserved_name(std::string_view name) {
        return name == "i";
    }

    bool Is_ans(std::string_view name) {
        return name.size() == 3 && std::ranges::equal(name, std::string_view("ans"), [](char a, char b) {
            return (a | 0x20) == b; // ASCII lower case; only letters can be in a name
        });
    }
}
