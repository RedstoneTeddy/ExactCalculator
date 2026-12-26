#include "calculus.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <exception>
#include <optional>
#include <string>
#include <utility>

#include "../functions/builtins.hpp"
#include "../functions/constants.hpp"
#include "../functions/decimal_tools.hpp"
#include "../functions/real_math.hpp"
#include "../functions/trig_math.hpp"
#include "../number/cancel.hpp"
#include "../number/number_text.hpp"
#include "language_error.hpp"
#include "value.hpp"

// "Library-private" functions
namespace {
    using dLanguage::Node;
    using dLanguage::Node_kind;
    using dLanguage::Operation;
    using dLanguage::Span;
    using lang::Language_error;
    using num::BigInt;
    using num::Decimal;
    using num::Fraction;
    using num::Number;
    using Tree = std::unique_ptr<Node>;

    // ---- Building trees ----

    template <typename... Parts>
    std::vector<Tree> Trees(Parts... parts) {
        std::vector<Tree> trees;
        (trees.push_back(std::move(parts)), ...);
        return trees;
    }

    Tree Make(Node_kind kind, Operation operation, std::string text, std::vector<Tree> children, const Span& span) {
        auto node = std::make_unique<Node>();
        node->kind = kind;
        node->operation = operation;
        node->text = std::move(text);
        std::size_t depth = 0;
        for (const Tree& child : children) {
            depth = std::max(depth, child->depth);
        }
        node->depth = depth + 1;
        node->children = std::move(children);
        node->span = span;
        node->operator_span = span;
        return node;
    }

    Tree Clone(const Node& node) {
        auto copy = std::make_unique<Node>();
        copy->kind = node.kind;
        copy->operation = node.operation;
        copy->text = node.text;
        copy->span = node.span;
        copy->operator_span = node.operator_span;
        copy->depth = node.depth;
        for (const auto& child : node.children) {
            copy->children.push_back(Clone(*child));
        }
        return copy;
    }

    Tree Number_node(std::string_view text, const Span& span) {
        return Make(Node_kind::NUMBER, Operation::NONE, std::string(text), {}, span);
    }

    Tree Binary(Operation operation, Tree left, Tree right, const Span& span) {
        return Make(Node_kind::BINARY, operation, "", Trees(std::move(left), std::move(right)), span);
    }

    Tree Call(std::string_view name, std::vector<Tree> arguments, const Span& span) {
        return Make(Node_kind::CALL, Operation::NONE, std::string(name), std::move(arguments), span);
    }

    Tree Call(std::string_view name, Tree argument, const Span& span) {
        return Call(name, Trees(std::move(argument)), span);
    }

    // Null stands for 0, so most parts of a derivative fall away by themselves
    bool Is_one(const Tree& tree) {
        return tree && tree->kind == Node_kind::NUMBER && tree->text == "1";
    }

    Tree Negative(Tree value, const Span& span) {
        if (!value) {
            return nullptr;
        }
        return Make(Node_kind::UNARY, Operation::NEGATE, "", Trees(std::move(value)), span);
    }

    Tree Plus(Tree a, Tree b, const Span& span) {
        if (!a) {
            return b;
        }
        if (!b) {
            return a;
        }
        return Binary(Operation::ADD, std::move(a), std::move(b), span);
    }

    Tree Minus(Tree a, Tree b, const Span& span) {
        if (!b) {
            return a;
        }
        if (!a) {
            return Negative(std::move(b), span);
        }
        return Binary(Operation::SUBTRACT, std::move(a), std::move(b), span);
    }

    Tree Times(Tree a, Tree b, const Span& span) {
        if (!a || !b) {
            return nullptr;
        }
        if (Is_one(a)) {
            return b;
        }
        if (Is_one(b)) {
            return a;
        }
        return Binary(Operation::MULTIPLY, std::move(a), std::move(b), span);
    }

    Tree Over(Tree a, Tree b, const Span& span) {
        if (!a) {
            return nullptr;
        }
        return Binary(Operation::DIVIDE, std::move(a), std::move(b), span);
    }

    Tree Square(Tree value, const Span& span) {
        return Binary(Operation::POWER, std::move(value), Number_node("2", span), span);
    }

    // 1 / value
    Tree Inverse(Tree value, const Span& span) {
        return Binary(Operation::DIVIDE, Number_node("1", span), std::move(value), span);
    }

    // 0 with the shape of "value": 0 for a number, a list of zeros for a list
    Tree Zero_like(const Node& value) {
        if (value.kind == Node_kind::NUMBER) {
            return Number_node("0", value.span);
        }
        return Binary(Operation::MULTIPLY, Number_node("0", value.span), Clone(value), value.span);
    }

    Tree Or_zero(Tree tree, const Span& span) {
        return tree ? std::move(tree) : Number_node("0", span);
    }

    // 'At(name=value, expression)
    Tree At(const std::string& name, const Node& value, Tree expression, const Span& span) {
        if (!expression) {
            return nullptr;
        }
        Tree assign = Make(Node_kind::ASSIGN, Operation::NONE, name, Trees(Clone(value)), span);
        return Call(lang::AT_FUNCTION, Trees(std::move(assign), std::move(expression)), span);
    }

    // Functions whose value only jumps: their derivative is 0 (where it exists)
    // Solve(x=a, b, f) with an end where f has no value: so many steps from a to b are checked for a change of the sign
    constexpr std::int64_t SOLVE_SCAN_POINTS = 64;

    constexpr std::array<std::string_view, 9> STEP_FUNCTIONS = {"Round", "Floor", "Ceil", "Trunc", "Sign", "Len", "Count", "Find", "Random"};
    // Functions that are added up, item by item: the derivative goes inside
    constexpr std::array<std::string_view, 10> LINEAR_FUNCTIONS = {"Sum", "Avg", "Reverse", "Concat", "Cumsum", "Re", "Im",
                                                                   "Conj", "Transpose", "Trace"};

    // The name is somewhere in the tree (also where something else hides it: only for errors)
    bool Uses_name(const Node& node, std::string_view name) {
        if ((node.kind == Node_kind::NAME || node.kind == Node_kind::ASSIGN) && node.text == name) {
            return true;
        }
        return std::ranges::any_of(node.children, [&](const auto& child) { return Uses_name(*child, name); });
    }

    bool Is_one_of(std::string_view name, std::span<const std::string_view> names) {
        return std::ranges::find(names, name) != names.end();
    }

    class Differentiator {
    public:
        explicit Differentiator(lang::Derivative_tools& tools) : tools(tools) {}

        Tree Of(const Node& node, const std::string& x) {
            switch (node.kind) {
                case Node_kind::NUMBER:
                    return nullptr;
                case Node_kind::NAME:
                    return node.text == x ? Number_node("1", node.span) : nullptr;
                case Node_kind::UNARY:
                    if (node.operation == Operation::NEGATE) {
                        return Negative(this->Of(*node.children[0], x), node.span);
                    }
                    return node.operation == Operation::PLUS ? this->Of(*node.children[0], x) : nullptr; // NOT: 0 or 1
                case Node_kind::BINARY:
                    return this->Of_binary(node, x);
                case Node_kind::LIST: {
                    std::vector<Tree> items;
                    bool any = false;
                    for (const auto& child : node.children) {
                        Tree item = this->Of(*child, x);
                        any = any || item != nullptr;
                        items.push_back(item ? std::move(item) : Zero_like(*child));
                    }
                    return any ? Make(Node_kind::LIST, Operation::NONE, "", std::move(items), node.span) : nullptr;
                }
                case Node_kind::INDEX: {
                    Tree list = this->Of(*node.children[0], x);
                    if (!list) {
                        return nullptr;
                    }
                    return Make(Node_kind::INDEX, Operation::NONE, "", Trees(std::move(list), Clone(*node.children[1])), node.span);
                }
                case Node_kind::CALL:
                    return this->Of_call(node, x);
                default:
                    throw Language_error("A derivative can not go through an assignment", node.operator_span);
            }
        }

    private:
        lang::Derivative_tools& tools;
        std::size_t function_depth = 0; // User functions inside each other while their derivative is made
        Span outer_span;                // The outermost of these calls, in the input line

        Tree Of_binary(const Node& node, const std::string& x) {
            const Node& u = *node.children[0];
            const Node& v = *node.children[1];
            const Span& span = node.span;
            Tree du = this->Of(u, x);
            Tree dv = this->Of(v, x);
            switch (node.operation) {
                case Operation::ADD:      return Plus(std::move(du), std::move(dv), span);
                case Operation::SUBTRACT: return Minus(std::move(du), std::move(dv), span);
                case Operation::MULTIPLY:
                    return Plus(Times(std::move(du), Clone(v), span), Times(Clone(u), std::move(dv), span), span);
                case Operation::DIVIDE:
                    if (!dv) {
                        return Over(std::move(du), Clone(v), span);
                    }
                    // (u' v - u v') / v^2
                    return Over(Minus(Times(std::move(du), Clone(v), span), Times(Clone(u), std::move(dv), span), span),
                                Square(Clone(v), span), span);
                case Operation::MATRIX_MULTIPLY: { // (u @ v)' = u' @ v + u @ v', in this order
                    Tree left = du ? Binary(Operation::MATRIX_MULTIPLY, std::move(du), Clone(v), span) : nullptr;
                    Tree right = dv ? Binary(Operation::MATRIX_MULTIPLY, Clone(u), std::move(dv), span) : nullptr;
                    return Plus(std::move(left), std::move(right), span);
                }
                case Operation::MODULO: // u % v = u - v * Floor(u / v), and Floor only jumps
                    return Minus(std::move(du), Times(std::move(dv), Call("Floor", Binary(Operation::DIVIDE, Clone(u), Clone(v), span), span), span), span);
                case Operation::POWER: {
                    if (!dv) { // v * u^(v - 1) * u'
                        // u^0 = 1 and u^1 = u: no u^(-1) or u^0, which have no value at u = 0
                        if (v.kind == Node_kind::NUMBER && v.text == "0") {
                            return nullptr;
                        }
                        if (v.kind == Node_kind::NUMBER && v.text == "1") {
                            return du;
                        }
                        Tree power = Binary(Operation::POWER, Clone(u), Binary(Operation::SUBTRACT, Clone(v), Number_node("1", span), span), span);
                        Tree slope = Times(Clone(v), std::move(power), span);
                        if (v.kind != Node_kind::NUMBER) {
                            // v = 0 only shows when it is calculated (n = 0; x^n): then u^v = 1 has the slope 0
                            Tree is_zero = Binary(Operation::EQUAL, Clone(v), Number_node("0", span), span);
                            slope = Call("If", Trees(std::move(is_zero), Number_node("0", span), std::move(slope)), span);
                        }
                        return Times(std::move(slope), std::move(du), span);
                    }
                    if (!du) { // u^v * Ln(u) * v'
                        return Times(Times(Clone(node), Call("Ln", Clone(u), span), span), std::move(dv), span);
                    }
                    // u^v * (v' Ln(u) + v u' / u)
                    Tree inner = Plus(Times(std::move(dv), Call("Ln", Clone(u), span), span),
                                      Over(Times(Clone(v), std::move(du), span), Clone(u), span), span);
                    return Times(Clone(node), std::move(inner), span);
                }
                default:
                    return nullptr; // Comparisons, & and |: only 0 or 1
            }
        }

        [[noreturn]] static void No_derivative(const Node& node, std::string_view name, const std::string& x) {
            throw Language_error("A derivative can not go through " + std::string(name) + " when it depends on " + x, node.span);
        }

        // f'(u) for a function of one argument u, without the u'
        static Tree Outer(std::string_view name, const Node& node) {
            const Span& span = node.span;
            const auto u = [&] { return Clone(*node.children[0]); };
            const auto one_minus_square = [&] { return Binary(Operation::SUBTRACT, Number_node("1", span), Square(u(), span), span); };
            if (name == "Sqrt") {
                return Inverse(Binary(Operation::MULTIPLY, Number_node("2", span), Clone(node), span), span);
            }
            if (name == "Cbrt") {
                return Inverse(Binary(Operation::MULTIPLY, Number_node("3", span), Square(Clone(node), span), span), span);
            }
            if (name == "Exp") {
                return Clone(node);
            }
            if (name == "Ln") {
                return Inverse(u(), span);
            }
            if (name == "Sin") {
                return Call("Cos", u(), span);
            }
            if (name == "Cos") {
                return Negative(Call("Sin", u(), span), span);
            }
            if (name == "Tan") {
                return Inverse(Square(Call("Cos", u(), span), span), span);
            }
            if (name == "Sec") {
                return Times(Clone(node), Call("Tan", u(), span), span);
            }
            if (name == "Csc") {
                return Negative(Times(Clone(node), Call("Cot", u(), span), span), span);
            }
            if (name == "Cot") {
                return Negative(Inverse(Square(Call("Sin", u(), span), span), span), span);
            }
            if (name == "Asin") {
                return Inverse(Call("Sqrt", one_minus_square(), span), span);
            }
            if (name == "Acos") {
                return Negative(Inverse(Call("Sqrt", one_minus_square(), span), span), span);
            }
            if (name == "Atan") {
                return Inverse(Binary(Operation::ADD, Number_node("1", span), Square(u(), span), span), span);
            }
            if (name == "Sinh") {
                return Call("Cosh", u(), span);
            }
            if (name == "Cosh") {
                return Call("Sinh", u(), span);
            }
            if (name == "Tanh") {
                return Inverse(Square(Call("Cosh", u(), span), span), span);
            }
            if (name == "Asinh") {
                return Inverse(Call("Sqrt", Binary(Operation::ADD, Square(u(), span), Number_node("1", span), span), span), span);
            }
            if (name == "Acosh") {
                return Inverse(Call("Sqrt", Binary(Operation::SUBTRACT, Square(u(), span), Number_node("1", span), span), span), span);
            }
            if (name == "Atanh") {
                return Inverse(one_minus_square(), span);
            }
            if (name == "Abs") {
                return Call("Sign", u(), span);
            }
            if (name == "Frac") {
                return Number_node("1", span);
            }
            return nullptr;
        }

        Tree Of_call(const Node& node, const std::string& x) {
            const Span& span = node.span;
            if (node.text == lang::AT_FUNCTION) {
                const Node& start = *node.children[0];
                return this->Through_point(start.text, *start.children[0], *node.children[1], x, span);
            }
            if (this->tools.variables.values.contains(node.text)) {
                throw Language_error("\"" + node.text + "\" is a variable, not a function", node.operator_span);
            }
            if (const auto user = this->tools.variables.functions.find(node.text); user != this->tools.variables.functions.end()) {
                return this->Of_user_call(node, user->second, x);
            }
            if (const auto derived = this->tools.derived.find(node.text); derived != this->tools.derived.end()) {
                return this->Of_user_call(node, derived->second, x);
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
            const std::string_view name = builtin->name;
            switch (builtin->kind) {
                case fn::Builtin_kind::SUM:
                case fn::Builtin_kind::PRODUCT:
                    return this->Of_loop(node, builtin->kind == fn::Builtin_kind::PRODUCT, x);
                case fn::Builtin_kind::DERIVATIVE: {
                    const Node& start = *node.children[0];
                    if (start.kind != Node_kind::ASSIGN) {
                        return nullptr; // The calculation of f itself shows the error
                    }
                    Tree inner = this->Of(*node.children[1], start.text);
                    return inner ? this->Through_point(start.text, *start.children[0], *inner, x, span) : nullptr;
                }
                case fn::Builtin_kind::INTEGRAL:
                    return this->Of_integral(node, x);
                case fn::Builtin_kind::SOLVE: {
                    if (!lang::Is_classic_solve(node)) { // Equations: their solution is a number unless they use x
                        if (Uses_name(node, x)) {
                            No_derivative(node, name, x);
                        }
                        return nullptr;
                    }
                    const Node& start = *node.children[0];
                    const bool inner = start.kind == Node_kind::ASSIGN && start.text != x && this->Of(*node.children[2], x);
                    if (inner || (start.kind == Node_kind::ASSIGN && this->Of(*start.children[0], x)) || this->Of(*node.children[1], x)) {
                        No_derivative(node, name, x);
                    }
                    return nullptr;
                }
                case fn::Builtin_kind::ROOTS:
                    // A list of numbers, unless x is not its own variable: Roots(t, t^2 - x)
                    if (node.children.size() == 2 && node.children[0]->kind == Node_kind::NAME && node.children[0]->text != x
                        && Uses_name(*node.children[1], x)) {
                        No_derivative(node, name, x);
                    }
                    return nullptr;
                case fn::Builtin_kind::LIMIT: {
                    // A limit is a number: fine as long as it does not depend on x
                    const Node& start = *node.children[0];
                    const bool inner = start.kind == Node_kind::ASSIGN && start.text != x && this->Of(*node.children[1], x);
                    const bool point = start.kind == Node_kind::ASSIGN && this->Of(*start.children[0], x);
                    if (inner || point || (node.children.size() > 2 && this->Of(*node.children[2], x))) {
                        No_derivative(node, name, x);
                    }
                    return nullptr;
                }
                case fn::Builtin_kind::IF: {
                    Tree a = this->Of(*node.children[1], x);
                    Tree b = this->Of(*node.children[2], x);
                    if (!a && !b) {
                        return nullptr;
                    }
                    return Call("If", Trees(Clone(*node.children[0]), Or_zero(std::move(a), span), Or_zero(std::move(b), span)), span);
                }
                default:
                    break;
            }

            std::vector<Tree> parts;
            bool any = false;
            for (const auto& child : node.children) {
                parts.push_back(this->Of(*child, x));
                any = any || parts.back() != nullptr;
            }
            if (!any || Is_one_of(name, STEP_FUNCTIONS)) {
                return nullptr;
            }
            const auto argument = [&](std::size_t i) { return Clone(*node.children[i]); };
            if (node.children.size() == 1) {
                if (Tree outer = Outer(name, node)) {
                    return Times(std::move(outer), std::move(parts[0]), span);
                }
                if (name == "Deg" || name == "Rad") {
                    return Call(name, std::move(parts[0]), span);
                }
                if (name == "Norm") { // Dot(v, v') / Norm(v)
                    return Over(Call("Dot", Trees(argument(0), std::move(parts[0])), span), Clone(node), span);
                }
            }
            if (Is_one_of(name, LINEAR_FUNCTIONS)) {
                for (std::size_t i = 0; i < parts.size(); i++) {
                    if (!parts[i]) {
                        parts[i] = Zero_like(*node.children[i]);
                    }
                }
                return Call(name, std::move(parts), span);
            }
            if (name == "Slice" && !parts[1] && (parts.size() < 3 || !parts[2])) {
                parts[1] = argument(1);
                if (parts.size() > 2) {
                    parts[2] = argument(2);
                }
                return Call(name, std::move(parts), span);
            }
            if (name == "Dot" || name == "Cross") { // (a b)' = a' b + a b'
                Tree left = parts[0] ? Call(name, Trees(std::move(parts[0]), argument(1)), span) : nullptr;
                Tree right = parts[1] ? Call(name, Trees(argument(0), std::move(parts[1])), span) : nullptr;
                return Plus(std::move(left), std::move(right), span);
            }
            if (name == "Root" && !parts[0]) { // Root(n, x)' = Root(n, x) / (n x) * x'
                return Times(Over(Clone(node), Binary(Operation::MULTIPLY, argument(0), argument(1), span), span), std::move(parts[1]), span);
            }
            if (name == "Log") { // Log(b, x) = Ln(x) / Ln(b)
                const auto ln_b = [&] { return Call("Ln", argument(0), span); };
                Tree by_x = Over(std::move(parts[1]), Binary(Operation::MULTIPLY, argument(1), ln_b(), span), span);
                Tree by_b = Over(Times(Clone(node), std::move(parts[0]), span), Binary(Operation::MULTIPLY, argument(0), ln_b(), span), span);
                return Minus(std::move(by_x), std::move(by_b), span);
            }
            if (name == "Atan2") { // (x y' - y x') / (x^2 + y^2)
                Tree top = Minus(Times(argument(1), std::move(parts[0]), span), Times(argument(0), std::move(parts[1]), span), span);
                return Over(std::move(top), Binary(Operation::ADD, Square(argument(1), span), Square(argument(0), span), span), span);
            }
            if (name == "Hypot") { // (a a' + b b' + ...) / Hypot(a, b, ...)
                Tree top;
                for (std::size_t i = 0; i < parts.size(); i++) {
                    top = Plus(std::move(top), Times(argument(i), std::move(parts[i]), span), span);
                }
                return Over(std::move(top), Clone(node), span);
            }
            if ((name == "Min" || name == "Max") && node.children.size() > 1) {
                // The derivative of the argument that is the result: If(a == Min(a, b), a', b')
                Tree result = Or_zero(std::move(parts.back()), span);
                for (std::size_t i = parts.size() - 1; i > 0; i--) {
                    Tree is_it = Binary(Operation::EQUAL, argument(i - 1), Clone(node), span);
                    result = Call("If", Trees(std::move(is_it), Or_zero(std::move(parts[i - 1]), span), std::move(result)), span);
                }
                return result;
            }
            No_derivative(node, name, x);
        }

        // Sum(k=a, b, f)' = Sum(k=a, b, f'), and Sum(list)' = Sum(list')
        Tree Of_loop(const Node& node, bool product, const std::string& x) {
            const std::string_view name = product ? "Prod" : "Sum";
            if (node.children.size() == 1) {
                Tree list = this->Of(*node.children[0], x);
                if (list && product) {
                    No_derivative(node, name, x);
                }
                return list ? Call(name, std::move(list), node.span) : nullptr;
            }
            const Node& start = *node.children[0];
            if (start.kind != Node_kind::ASSIGN || node.children.size() != 3) {
                return nullptr; // The calculation of f itself shows the error
            }
            if (this->Of(*start.children[0], x) || this->Of(*node.children[1], x)) {
                throw Language_error("A derivative can not go through the limits of " + std::string(name)
                                     + ", they are whole numbers", node.span);
            }
            if (start.text == x) {
                return nullptr; // This x is the loop variable, not the x of the derivative
            }
            Tree term = this->Of(*node.children[2], x);
            if (!term) {
                return nullptr;
            }
            if (product) {
                No_derivative(node, name, x);
            }
            Tree assign = Make(Node_kind::ASSIGN, Operation::NONE, start.text, Trees(Clone(*start.children[0])), start.span);
            return Call(name, Trees(std::move(assign), Clone(*node.children[1]), std::move(term)), node.span);
        }

        // Integral(y=a, b, g)' = g(b) b' - g(a) a' + Integral(y=a, b, g')
        Tree Of_integral(const Node& node, const std::string& x) {
            const Node& start = *node.children[0];
            if (start.kind != Node_kind::ASSIGN) {
                return nullptr;
            }
            const std::string& y = start.text;
            const Node& body = *node.children[2];
            const Span& span = node.span;
            Tree upper = Times(At(y, *node.children[1], Clone(body), span), this->Of(*node.children[1], x), span);
            Tree lower = Times(At(y, *start.children[0], Clone(body), span), this->Of(*start.children[0], x), span);
            Tree inner = y == x ? nullptr : this->Of(body, x);
            Tree integral;
            if (inner) {
                Tree assign = Make(Node_kind::ASSIGN, Operation::NONE, y, Trees(Clone(*start.children[0])), start.span);
                integral = Call("Integral", Trees(std::move(assign), Clone(*node.children[1]), std::move(inner)), span);
            }
            return Minus(Plus(std::move(integral), std::move(upper), span), std::move(lower), span);
        }

        // e with y = p, by x: (d/dy e)(p) * p' + (d/dx e)(p)
        Tree Through_point(const std::string& y, const Node& point, const Node& expression, const std::string& x, const Span& span) {
            Tree by_point;
            if (Tree point_change = this->Of(point, x)) {
                by_point = Times(At(y, point, this->Of(expression, y), span), std::move(point_change), span);
            }
            Tree directly = y == x ? nullptr : At(y, point, this->Of(expression, x), span);
            return Plus(std::move(by_point), std::move(directly), span);
        }

        // f(a, b)' = f'1(a, b) a' + f'2(a, b) b'
        Tree Of_user_call(const Node& node, const lang::User_function& function, const std::string& x) {
            if (!function.tree) {
                throw Language_error("Too many derivatives inside each other", node.span);
            }
            if (node.children.size() != function.Get_parameter_count()) {
                return nullptr; // The calculation of f itself shows the error
            }
            Tree result;
            for (std::size_t i = 0; i < node.children.size(); i++) {
                Tree inner = this->Of(*node.children[i], x);
                if (!inner) {
                    continue;
                }
                const std::string name = this->Derived_function(function, i, node);
                std::vector<Tree> arguments;
                for (const auto& child : node.children) {
                    arguments.push_back(Clone(*child));
                }
                result = Plus(std::move(result), Times(Call(name, std::move(arguments), node.span), std::move(inner), node.span), node.span);
            }
            return result;
        }

        // The derivative of a user function by one of its parameters, as a function with the same parameters
        std::string Derived_function(const lang::User_function& function, std::size_t parameter, const Node& call) {
            const std::string name = function.Get_name() + "'" + (function.Get_parameter_count() > 1 ? std::to_string(parameter + 1) : "");
            if (this->tools.derived.contains(name)) {
                return name; // Made before, or being made right now (a function that calls itself)
            }
            this->tools.derived.emplace(name, lang::User_function{function.text, nullptr});
            if (this->function_depth == 0) {
                this->outer_span = call.span;
            }
            this->function_depth++;
            try {
                Tree body = Or_zero(this->Of(function.Get_body(), function.Get_parameter(parameter)), function.Get_body().span);
                std::vector<Tree> parts;
                for (std::size_t i = 0; i < function.Get_parameter_count(); i++) {
                    parts.push_back(Clone(*function.tree->children[i]));
                }
                parts.push_back(std::move(body));
                this->tools.derived[name].tree = Make(Node_kind::DEFINE, Operation::NONE, name, std::move(parts), function.tree->span);
            } catch (const Language_error& e) {
                this->function_depth--;
                this->tools.derived.erase(name);
                if (!e.Get_detail().empty()) {
                    throw;
                }
                // The place is in the text of the function: show it, and mark the call in the line
                throw Language_error(std::string(e.what()) + ", inside " + function.Get_name() + ":", this->outer_span,
                                     lang::Mark_in_input(function.text, e.Get_span(), ""));
            }
            this->function_depth--;
            return name;
        }
    };

    // ---- The degree of a polynomial ----

    class Degree_finder {
    public:
        explicit Degree_finder(const lang::Variables& variables) : variables(variables) {}

        // "degrees": the names that depend on x and their degree. Other names are constants (degree 0).
        std::optional<int> Of(const Node& node, const std::map<std::string, int, std::less<>>& degrees) {
            switch (node.kind) {
                case Node_kind::NUMBER:
                    return 0;
                case Node_kind::NAME: {
                    const auto found = degrees.find(node.text);
                    return found == degrees.end() ? 0 : found->second;
                }
                case Node_kind::UNARY:
                    if (node.operation == Operation::NOT) {
                        return this->Constant(node, degrees);
                    }
                    return this->Of(*node.children[0], degrees);
                case Node_kind::BINARY:
                    return this->Of_binary(node, degrees);
                case Node_kind::INDEX:
                    return this->Constant(node, degrees);
                case Node_kind::CALL:
                    return this->Of_call(node, degrees);
                default:
                    return std::nullopt; // A list or an assignment
            }
        }

    private:
        const lang::Variables& variables;
        int calls = 0; // User functions looked into, so a recursion ends

        static std::optional<int> Checked(int degree) {
            return degree <= lang::MAX_POLYNOMIAL_DEGREE ? std::optional<int>(degree) : std::nullopt;
        }

        // 0 when all children are constants
        std::optional<int> Constant(const Node& node, const std::map<std::string, int, std::less<>>& degrees) {
            for (const auto& child : node.children) {
                if (this->Of(*child, degrees) != 0) {
                    return std::nullopt;
                }
            }
            return 0;
        }

        std::optional<int> Of_binary(const Node& node, const std::map<std::string, int, std::less<>>& degrees) {
            const std::optional<int> left = this->Of(*node.children[0], degrees);
            const std::optional<int> right = this->Of(*node.children[1], degrees);
            if (!left || !right) {
                return std::nullopt;
            }
            switch (node.operation) {
                case Operation::ADD:
                case Operation::SUBTRACT: return std::max(*left, *right);
                case Operation::MULTIPLY: return Checked(*left + *right);
                case Operation::DIVIDE:   return *right == 0 ? left : std::nullopt;
                case Operation::POWER: {
                    if (*right != 0) {
                        return std::nullopt;
                    }
                    if (*left == 0) {
                        return 0;
                    }
                    // Only a whole number as typed: x^3
                    const Node& exponent = *node.children[1];
                    if (exponent.kind != Node_kind::NUMBER || exponent.text.empty() || exponent.text.size() > 3
                        || !std::ranges::all_of(exponent.text, [](char c) { return c >= '0' && c <= '9'; })) {
                        return std::nullopt;
                    }
                    return Checked(*left * std::stoi(exponent.text));
                }
                default:
                    return *left == 0 && *right == 0 ? std::optional<int>(0) : std::nullopt;
            }
        }

        std::optional<int> Of_call(const Node& node, const std::map<std::string, int, std::less<>>& degrees) {
            if (this->variables.values.contains(node.text)) {
                return std::nullopt;
            }
            if (const auto user = this->variables.functions.find(node.text); user != this->variables.functions.end()) {
                const lang::User_function& function = user->second;
                if (node.children.size() != function.Get_parameter_count() || ++this->calls > 50) {
                    return std::nullopt;
                }
                // The body only sees its parameters
                std::map<std::string, int, std::less<>> inner;
                for (std::size_t i = 0; i < node.children.size(); i++) {
                    const std::optional<int> degree = this->Of(*node.children[i], degrees);
                    if (!degree) {
                        return std::nullopt;
                    }
                    inner[function.Get_parameter(i)] = *degree;
                }
                return this->Of(function.Get_body(), inner);
            }
            const fn::Builtin* builtin = fn::Find_builtin(node.text);
            if (builtin == nullptr) {
                return std::nullopt;
            }
            const bool loop = builtin->kind == fn::Builtin_kind::SUM || builtin->kind == fn::Builtin_kind::PRODUCT
                           || builtin->kind == fn::Builtin_kind::SOLVE || builtin->kind == fn::Builtin_kind::DERIVATIVE
                           || builtin->kind == fn::Builtin_kind::INTEGRAL || builtin->kind == fn::Builtin_kind::LIMIT;
            if (!loop || node.children.size() < 2 || node.children[0]->kind != Node_kind::ASSIGN) {
                return this->Constant(node, degrees);
            }
            // The loop variable hides an outer name. The limits must not depend on x.
            const Node& start = *node.children[0];
            if (this->Of(*start.children[0], degrees) != 0) {
                return std::nullopt;
            }
            for (std::size_t i = 1; i + 1 < node.children.size(); i++) {
                if (this->Of(*node.children[i], degrees) != 0) {
                    return std::nullopt;
                }
            }
            std::map<std::string, int, std::less<>> inner = degrees;
            inner[start.text] = 0;
            const std::optional<int> body = this->Of(*node.children.back(), inner);
            if (builtin->kind == fn::Builtin_kind::SUM) {
                return body; // A sum of polynomials
            }
            return body == 0 ? std::optional<int>(0) : std::nullopt;
        }
    };

    // ---- Numbers ----

    std::int64_t Top(const Decimal& value) {
        return num::Top_digit_position(value);
    }

    Decimal Absolute(const Decimal& value) {
        return value.mantissa.Is_negative() ? num::Negate(value) : value;
    }

    dNumber::Precision Digits_precision(std::int64_t digits) {
        return dNumber::Precision{static_cast<std::int32_t>(digits), 0};
    }

    // The nodes of the tanh-sinh rule at t >= 0: x = a + (b - a) q and b - (b - a) q, with the weight w
    struct Quadrature_node {
        Decimal q;
        Decimal weight;
    };

    // With s = Pi/2 Sinh(t): q = 1 / (1 + e^2s), the distance from the end as part of b - a, and
    // w = Pi Cosh(t) q (1 - q), which is dx/dt divided by b - a. "ln10" has a few more digits than "digits".
    Quadrature_node Node_at(const Decimal& e_t, const Decimal& pi, const Decimal& ln10, std::int64_t digits,
                            const std::atomic<bool>* cancel) {
        const Decimal inverse = fn::Divide_d(fn::Whole(1), e_t, digits);
        const Decimal cosh = fn::Divide_d(fn::Add_d(e_t, inverse, digits), fn::Whole(2), digits);
        const Decimal sinh = fn::Divide_d(fn::Subtract_d(e_t, inverse, digits), fn::Whole(2), digits);
        // e^2s = 10^m e^r with r = 2s - m Ln(10) from about -1.15 to 1.15. Exp would do the same, but it would
        // calculate Ln(10) again for every point.
        const Decimal two_s = fn::Multiply_d(pi, sinh, digits + 10);
        const auto m = static_cast<std::int64_t>(std::llround(fn::To_double(two_s) / 2.302585092994046));
        const Decimal rest = fn::Subtract_d(two_s, fn::Multiply_d(ln10, fn::Whole(m), digits + 10), digits + 5);
        Decimal e_2s = fn::Exp_of_decimal(rest, digits, cancel);
        e_2s.exponent += m;
        const Decimal q = fn::Divide_d(fn::Whole(1), fn::Add_d(fn::Whole(1), e_2s, digits), digits);
        const Decimal one_minus_q = fn::Multiply_d(e_2s, q, digits);
        return {q, fn::Multiply_d(fn::Multiply_d(pi, cosh, digits), fn::Multiply_d(q, one_minus_q, digits), digits)};
    }

    // x with "more_digits" more digits
    using Point_with_digits = std::function<Number(std::int64_t more_digits)>;

    // f at a point at "distance" from an end, with "more" digits. Very close to an end, a formula like Exp(x) - 1
    // can cancel to 0 (then x^3 / (Exp(x) - 1) divides by 0): then once more, with as many more digits as the
    // distance has zeros after the point.
    Number Value_near_end(const lang::Real_function_with_digits& f, const Point_with_digits& point, std::int64_t more,
                          const Decimal& distance) {
        try {
            return f(point(more), more);
        } catch (const num::Cancelled_error&) {
            throw;
        } catch (const std::runtime_error&) {
            const std::int64_t zeros = -Top(distance);
            if (zeros < 10) {
                throw;
            }
            const std::int64_t retry = more + zeros + 10;
            return f(point(retry), retry);
        }
    }

    // f at the distance length * q from the start (from_end false) or the end of the interval. Nothing when f is
    // too big or too small for a number there (only far out towards Inf).
    using Value_at = std::function<std::optional<Decimal>(const Decimal& q, bool from_end)>;

    // The tanh-sinh rule for an interval of this length, with "digits" correct digits (relative to the integral of
    // |f|). All steps calculate with "inner" digits.
    // "to_infinity": [0, 1] stands for [a, Inf) (more levels, another message when it does not work).
    Decimal Tanh_sinh(const Decimal& length, const Value_at& value_at, std::int64_t digits, std::int64_t inner,
                      bool to_infinity, const std::atomic<bool>* cancel) {
        const std::int64_t cut = 3 * digits + 30; // The ends are used down to q = 10^-cut
        const Decimal pi = fn::Pi(inner + 5, cancel);
        const Decimal ln10 = fn::Ln10(inner + 20, cancel);
        Decimal sum;      // The sum of w f(x)
        Decimal size_sum; // The sum of w |f(x)|, for the size of the integral
        Decimal last_term; // At the outermost point of the first level
        // Beyond t = cut_at a side counts as 0: f had no number there any more, after its terms were already tiny
        std::array<std::optional<double>, 2> cut_at;
        std::array<std::optional<Decimal>, 2> side_term; // The term of the point before on the first level
        std::array<double, 2> side_t{};                    // And its t
        const auto value_of = [&](const Quadrature_node& node, bool from_end, double t, bool first_level) {
            const std::size_t side = from_end ? 1 : 0;
            if (cut_at[side] && t > *cut_at[side]) {
                return Decimal{};
            }
            const std::optional<Decimal> value = value_at(node.q, from_end);
            if (!value) {
                const std::optional<Decimal>& before = side_term[side];
                const bool tiny = first_level && before
                               && (before->mantissa.Is_zero() || Top(*before) < Top(size_sum) - digits - 10);
                if (!tiny) {
                    throw std::runtime_error("This integral can not be calculated: far out, f is too big or too small for any "
                                             "number before it got small (maybe the integral is infinite)");
                }
                cut_at[side] = side_t[side]; // The points between are even further out
                return Decimal{};
            }
            if (first_level) {
                side_term[side] = Absolute(fn::Multiply_d(node.weight, *value, inner));
                side_t[side] = t;
            }
            return *value;
        };
        const auto add = [&](const Quadrature_node& node, double t, bool first_level) {
            const Decimal left = value_of(node, false, t, first_level);
            const Decimal right = value_of(node, true, t, first_level);
            sum = fn::Add_d(sum, fn::Multiply_d(node.weight, fn::Add_d(left, right, inner), inner), inner);
            last_term = fn::Multiply_d(node.weight, fn::Add_d(Absolute(left), Absolute(right), inner), inner);
            size_sum = fn::Add_d(size_sum, last_term, inner);
        };

        // Level 0: t = 0, 1, 2, ... with step 1, until the points are closer than 10^-cut to the ends
        const Decimal middle_weight = fn::Divide_d(pi, fn::Whole(4), inner);
        {
            const std::optional<Decimal> middle = value_at(Decimal{BigInt(5), -1}, false);
            if (!middle) {
                throw std::runtime_error("This integral can not be calculated: f is too big or too small for any number");
            }
            const Decimal& value = *middle;
            sum = fn::Multiply_d(middle_weight, value, inner);
            size_sum = fn::Multiply_d(middle_weight, Absolute(value), inner);
        }
        const Decimal e = fn::Exp_of_decimal(fn::Whole(1), inner + 5, cancel);
        Decimal e_t = e;
        std::int64_t t_end = 1; // The first whole t that is not used any more
        Decimal outer_term;
        for (;; t_end++) {
            const Quadrature_node node = Node_at(e_t, pi, ln10, inner, cancel);
            if (Top(node.q) < -cut) {
                break;
            }
            add(node, static_cast<double>(t_end), true);
            outer_term = last_term;
            e_t = fn::Multiply_d(e_t, e, inner + 5);
        }
        Decimal before = fn::Multiply_d(length, sum, inner);
        std::int64_t correct_before = 0; // About the correct digits of the level before, from its change

        // The error shrinks like e^(-c / h): each level doubles the correct digits, so more digits need only a few
        // more levels. A smooth f is done after about 6 levels with 120 digits.
        const int last_level = std::min(lang::MAX_INTEGRAL_LEVEL, 5 + static_cast<int>(std::bit_width(static_cast<std::uint64_t>(digits) / 16)))
                             + (to_infinity ? lang::MORE_LEVELS_TO_INFINITY : 0);
        for (int level = 1; level <= last_level; level++) {
            // The new points t = h, 3h, 5h, ... with h = 2^-level: e^t from e^h and e^2h
            const Decimal h{num::Power(BigInt(5), static_cast<std::uint64_t>(level)), -level};
            const Decimal e_h = fn::Exp_of_decimal(h, inner + 10, cancel);
            const Decimal e_2h = fn::Multiply_d(e_h, e_h, inner + 10);
            e_t = e_h;
            const std::int64_t count = t_end << (level - 1); // Odd multiples of h below t_end
            const double step = std::ldexp(1.0, -level);
            for (std::int64_t i = 0; i < count; i++) {
                add(Node_at(e_t, pi, ln10, inner, cancel), static_cast<double>(2 * i + 1) * step, false);
                e_t = fn::Multiply_d(e_t, e_2h, inner + 10);
            }
            const Decimal now = fn::Multiply_d(fn::Multiply_d(length, sum, inner), h, inner);
            const Decimal change = Absolute(fn::Subtract_d(now, before, inner));
            const Decimal size = Absolute(fn::Multiply_d(fn::Multiply_d(length, size_sum, inner), h, inner));
            before = now;
            if (size.mantissa.Is_zero()) {
                return Decimal{}; // f is 0 at all points
            }
            // The points closest to the ends must not matter, otherwise f grows too fast there
            const Decimal end_part = Absolute(fn::Multiply_d(length, outer_term, inner));
            const bool ends_too_big = !end_part.mantissa.Is_zero() && Top(end_part) >= Top(size) - digits - 2;
            // The change shows the error of the level before. Each level about doubles the correct digits, so when
            // that was seen already, this level has twice as many.
            const std::int64_t correct = change.mantissa.Is_zero() ? 2 * digits : Top(size) - Top(change);
            const bool doubling = 2 * correct >= digits + 6 && 10 * correct >= 16 * correct_before && correct_before > 0;
            const bool converged = correct > digits + 2 || doubling;
            correct_before = correct;
            if (ends_too_big && level >= 2) {
                // The part beyond the outermost points is about as big: more points can not help
                throw std::runtime_error("This integral can not be calculated to all digits: f grows too fast at an end "
                                         "(maybe the integral is infinite)");
            }
            if (level >= 3 && converged) {
                return now;
            }
            if (level >= 6 && correct < 4) {
                break; // A smooth f has more than 10 digits by now: this does not converge (Sin(x)/x towards Inf)
            }
        }
        if (to_infinity) {
            throw std::runtime_error("This integral did not reach all digits. Towards Inf, f must get small fast and smoothly "
                                     "(like Exp(-x) or 1/x^2), not keep swinging (like Sin(x)/x). A jump or a kink also slows "
                                     "it down: split the integral there");
        }
        throw std::runtime_error("This integral did not reach all digits. Is f smooth from a to b? A jump or a kink slows "
                                 "it down: split the integral there, like Integral(x=a, c, f) + Integral(x=c, b, f)");
    }

}

namespace lang {

    std::unique_ptr<dLanguage::Node> Differentiate(const dLanguage::Node& node, const std::string& name, Derivative_tools& tools) {
        return Differentiator(tools).Of(node, name);
    }

    std::optional<int> Polynomial_degree(const dLanguage::Node& node, const std::string& name, const Variables& variables) {
        return Degree_finder(variables).Of(node, std::map<std::string, int, std::less<>>{{name, 1}});
    }

    std::optional<int> Total_degree(const dLanguage::Node& node, const std::vector<std::string>& names, const Variables& variables) {
        std::map<std::string, int, std::less<>> degrees;
        for (const std::string& name : names) {
            degrees[name] = 1;
        }
        return Degree_finder(variables).Of(node, degrees);
    }

    bool Is_equation(const dLanguage::Node& node) {
        return (node.kind == Node_kind::BINARY && node.operation == Operation::EQUAL)
            || (node.kind == Node_kind::ASSIGN && node.children.size() == 1);
    }

    bool Is_classic_solve(const dLanguage::Node& node) {
        return node.children.size() == 3 && node.children[0]->kind == Node_kind::ASSIGN && !Is_equation(*node.children[1])
            && !Is_equation(*node.children[2]);
    }

    std::unique_ptr<dLanguage::Node> Equation_difference(const dLanguage::Node& equation) {
        if (equation.kind == Node_kind::ASSIGN) {
            Tree name = Make(Node_kind::NAME, Operation::NONE, equation.text, {}, Span{equation.span.position, equation.text.size()});
            return Binary(Operation::SUBTRACT, std::move(name), Clone(*equation.children[0]), equation.span);
        }
        return Binary(Operation::SUBTRACT, Clone(*equation.children[0]), Clone(*equation.children[1]), equation.span);
    }

    num::Fraction Integrate_polynomial(const num::Fraction& a, const num::Fraction& b, const std::vector<num::Fraction>& values,
                                       const std::atomic<bool>* cancel) {
        const Fraction length = num::Subtract(b, a);
        const std::size_t degree = values.size() - 1;
        if (degree == 0) {
            return num::Multiply(values[0], length);
        }
        // In t = x - a the points are t_j = j h. Newton's divided differences give the polynomial
        // c0 + c1 (t - t0) + c2 (t - t0)(t - t1) + ...
        const Fraction step = num::Divide(length, num::Make_fraction(BigInt(static_cast<std::int64_t>(degree))));
        const auto t = [&](std::size_t j) { return num::Multiply(step, num::Make_fraction(BigInt(static_cast<std::int64_t>(j)))); };
        std::vector<Fraction> c = values;
        for (std::size_t k = 1; k <= degree; k++) {
            num::Check_cancel(cancel);
            const Fraction distance = num::Multiply(step, num::Make_fraction(BigInt(static_cast<std::int64_t>(k))));
            for (std::size_t j = degree; j >= k; j--) {
                c[j] = num::Divide(num::Subtract(c[j], c[j - 1]), distance);
            }
        }
        // The same polynomial as p0 + p1 t + p2 t^2 + ... (from the inside out)
        std::vector<Fraction> p{c[degree]};
        for (std::size_t k = degree; k > 0; k--) {
            num::Check_cancel(cancel);
            const Fraction t_k = t(k - 1);
            std::vector<Fraction> next(p.size() + 1);
            next[0] = num::Add(num::Negate(num::Multiply(t_k, p[0])), c[k - 1]);
            for (std::size_t m = 1; m < p.size(); m++) {
                next[m] = num::Subtract(p[m - 1], num::Multiply(t_k, p[m]));
            }
            next[p.size()] = p.back();
            p = std::move(next);
        }
        // The integral from 0 to b - a: the sum of p_m (b - a)^(m+1) / (m + 1)
        Fraction result;
        Fraction power = length;
        for (std::size_t m = 0; m < p.size(); m++) {
            result = num::Add(result, num::Divide(num::Multiply(p[m], power), num::Make_fraction(BigInt(static_cast<std::int64_t>(m) + 1))));
            power = num::Multiply(power, length);
        }
        return result;
    }

    num::Decimal Integrate_numerically(const num::Number& a, const num::Number& b, const Real_function_with_digits& f,
                                       std::int64_t digits, const std::atomic<bool>* cancel) {
        const std::int64_t inner = digits + 15; // The digits of all steps
        const Number length_number = num::Subtract(b, a, Digits_precision(inner));
        const Decimal length = fn::To_decimal(length_number, inner);

        // f at the distance (b - a) q from an end. x and f get as many more digits as x needs to keep that distance.
        const auto value_at = [&](const Decimal& q, bool from_b) {
            const Decimal distance = fn::Multiply_d(length, q, inner);
            const Number& end = from_b ? b : a;
            const std::int64_t more = end.Is_zero() ? 0 : std::max<std::int64_t>(0, Top(fn::To_decimal(end, 3)) - Top(distance));
            const Number step = Number::From_decimal(distance, false);
            const auto point = [&](std::int64_t digits_more) {
                const dNumber::Precision precision = Digits_precision(inner + digits_more + 2);
                return from_b ? num::Subtract(b, step, precision) : num::Add(a, step, precision);
            };
            return std::optional<Decimal>(fn::To_decimal(Value_near_end(f, point, more, distance), inner));
        };
        return Tanh_sinh(length, value_at, digits, inner, false, cancel);
    }

    num::Decimal Integrate_to_infinity(const num::Number& a, int direction, const Real_function_with_digits& f,
                                       std::int64_t digits, const std::atomic<bool>* cancel) {
        const std::int64_t inner = digits + 15;
        // x = a + u / (1 - u) for u from 0 to 1 (or a - u / (1 - u) towards -Inf), so dx = du / (1 - u)^2.
        // u = q is close to a, u = 1 - q is far out.
        const auto value_at = [&](const Decimal& q, bool far_out) {
            const Decimal one_minus_q = fn::Subtract_d(fn::Whole(1), q, inner);
            const Decimal& u = far_out ? one_minus_q : q;
            const Decimal& rest = far_out ? q : one_minus_q; // 1 - u
            const Decimal step = fn::Divide_d(u, rest, inner);
            const std::int64_t more = far_out || a.Is_zero() ? 0 : std::max<std::int64_t>(0, Top(fn::To_decimal(a, 3)) - Top(step));
            const Number distance = Number::From_decimal(direction > 0 ? step : num::Negate(step), false);
            const auto point = [&](std::int64_t digits_more) {
                return num::Add(a, distance, Digits_precision(inner + digits_more + 2));
            };
            Decimal value;
            try {
                value = fn::To_decimal(Value_near_end(f, point, more, step), inner);
            } catch (const std::runtime_error& e) {
                // Like Exp(-x) at x = 10^300: closer to 0 than any number can be. Or Exp(x) / Exp(2x) there, where a
                // part is too big. Tanh_sinh decides whether f was small enough before.
                const std::string_view message = e.what();
                if (!far_out || (message != num::TOO_SMALL_MESSAGE && message != num::TOO_BIG_MESSAGE)) {
                    throw;
                }
                return std::optional<Decimal>();
            }
            return std::optional<Decimal>(fn::Divide_d(value, fn::Multiply_d(rest, rest, inner), inner));
        };
        return Tanh_sinh(fn::Whole(1), value_at, digits, inner, true, cancel);
    }

    std::unique_ptr<dLanguage::Node> Lhopital_quotient(const dLanguage::Node& quotient, const std::string& name,
                                                       Derivative_tools& tools) {
        Differentiator differentiator(tools);
        Tree top = differentiator.Of(*quotient.children[0], name);
        Tree bottom = differentiator.Of(*quotient.children[1], name);
        if (!bottom) {
            return nullptr;
        }
        return Binary(Operation::DIVIDE, Or_zero(std::move(top), quotient.span), std::move(bottom), quotient.span);
    }

    Limit_side Limit_from_one_side(const Limit_function& f, std::int64_t digits, bool at_infinity, const std::atomic<bool>* cancel) {
        // The same to "wanted" digits
        const auto agree = [&](const Decimal& a, const Decimal& b, std::int64_t wanted) {
            if (a.mantissa.Is_zero() || b.mantissa.Is_zero()) {
                return a.mantissa.Is_zero() && b.mantissa.Is_zero();
            }
            const Decimal difference = fn::Subtract_d(a, b, wanted + 10);
            return difference.mantissa.Is_zero() || Top(difference) < std::max(Top(a), Top(b)) - wanted;
        };
        // f at one point, with so many digits that more do not change it: close to the point a 0/0 loses digits
        const auto value_at = [&](std::int64_t m) -> std::optional<Decimal> {
            std::int64_t working = digits + 2 * m + 30;
            std::optional<Decimal> value = f(m, working);
            for (int attempt = 0; value && attempt < 4; attempt++) {
                num::Check_cancel(cancel);
                working += m + 20;
                const std::optional<Decimal> better = f(m, working);
                if (!better) {
                    return std::nullopt;
                }
                if (agree(*value, *better, digits + 5)) {
                    return better;
                }
                value = better;
            }
            if (!value) {
                return std::nullopt;
            }
            throw std::runtime_error("This limit can not be calculated to all digits: f loses too many digits close to the point");
        };

        // Each step halves the digits of the distance, so the change of a smooth f shrinks to its square
        const std::int64_t last_m = 2 * (digits + 10);
        std::vector<std::pair<std::int64_t, Decimal>> values;
        for (std::int64_t m = at_infinity ? 1 : 4;; m *= 2) {
            num::Check_cancel(cancel);
            const std::optional<Decimal> value = value_at(m);
            if (value) {
                if (!values.empty() && agree(values.back().second, *value, digits + 2)) {
                    return value->mantissa.Is_zero() ? Limit_side{Limit_kind::ZERO, {}, 0} : Limit_side{Limit_kind::VALUE, *value, 0};
                }
                values.emplace_back(m, *value);
            } else if (!values.empty()) {
                break; // Like Exp(x) far out: too big for any number. Then the values so far decide.
            }
            if (m >= last_m) {
                break;
            }
        }
        if (values.empty()) {
            return {Limit_kind::NO_VALUE, {}, 0};
        }
        if (values.size() < 2) {
            return {Limit_kind::UNKNOWN, {}, 0};
        }
        // The last two did not agree: f shrinks or grows by many digits, or it does not settle down
        const auto& [m_before, before] = values[values.size() - 2];
        const Decimal& last = values.back().second;
        if (last.mantissa.Is_zero()) {
            return {Limit_kind::ZERO, {}, 0};
        }
        if (before.mantissa.Is_zero()) {
            return {Limit_kind::UNKNOWN, {}, 0};
        }
        const std::int64_t change = Top(last) - Top(before);
        const std::int64_t needed = std::max<std::int64_t>(1, m_before / 8);
        if (change <= -needed) {
            return {Limit_kind::ZERO, {}, 0};
        }
        const bool same_sign = last.mantissa.Is_negative() == before.mantissa.Is_negative();
        if (change >= needed && same_sign) {
            return {Limit_kind::INFINITE, {}, last.mantissa.Is_negative() ? -1 : 1};
        }
        return {Limit_kind::UNKNOWN, {}, 0};
    }

    Zero Find_zero(const num::Number& a, const num::Number& b, const Real_function& f, const dNumber::Precision& precision,
                   const std::atomic<bool>* cancel) {
        Number low = num::Compare(a, b) <= 0 ? a : b;
        Number high = num::Compare(a, b) <= 0 ? b : a;
        // f, or nothing where it has no real value (Ln(x) at x = -10). The first such error is kept.
        std::optional<Number> error_x;
        std::exception_ptr error;
        const auto value_at = [&](const Number& x) -> std::optional<Number> {
            try {
                return f(x);
            } catch (const num::Cancelled_error&) {
                throw;
            } catch (const std::runtime_error&) {
                if (!error) {
                    error_x = x;
                    error = std::current_exception();
                }
                return std::nullopt;
            }
        };
        std::optional<Number> start_low = value_at(low);
        std::optional<Number> start_high = value_at(high);
        if (start_low && start_low->Is_zero()) {
            return {low, true};
        }
        if (start_high && start_high->Is_zero()) {
            return {high, true};
        }
        if (start_low && start_high && start_low->Sign() == start_high->Sign()) {
            throw std::runtime_error("f has the same sign at both ends, so there may be no zero between them. Solve needs "
                                     "a and b with f(a) < 0 < f(b), or the other way around");
        }
        if (!start_low || !start_high) {
            // An end without a value: the first two neighbors of SOLVE_SCAN_POINTS steps from a to b where f has a
            // value and changes its sign. The steps without a value are left out.
            const Number width = num::Subtract(high, low, precision);
            const Number steps = Number::From_int(SOLVE_SCAN_POINTS);
            std::optional<std::pair<Number, Number>> before; // x and f(x) of the last step with a value
            bool found = false;
            for (std::int64_t k = 0; k <= SOLVE_SCAN_POINTS && !found; k++) {
                num::Check_cancel(cancel);
                const Number x = k == 0 ? low : k == SOLVE_SCAN_POINTS ? high
                               : num::Add(low, num::Divide(num::Multiply(width, Number::From_int(k), precision), steps, precision), precision);
                const std::optional<Number> value = k == 0 ? start_low : k == SOLVE_SCAN_POINTS ? start_high : value_at(x);
                if (!value) {
                    continue;
                }
                if (value->Is_zero()) {
                    return {x, true};
                }
                if (before && before->second.Sign() != value->Sign()) {
                    low = before->first;
                    start_low = before->second;
                    high = x;
                    start_high = *value;
                    found = true;
                }
                before = std::pair(x, *value);
            }
            if (!found) {
                // The error of the first place without a value, without the hint to "Complex results": complex
                // values do not help Solve
                std::string reason;
                std::optional<Language_error> marked;
                try {
                    std::rethrow_exception(error);
                } catch (const Language_error& e) {
                    reason = e.what();
                    marked.emplace(e);
                } catch (const std::runtime_error& e) {
                    reason = e.what();
                }
                if (const std::size_t hint = reason.find(COMPLEX_RESULTS_HINT); hint != std::string::npos) {
                    reason.erase(hint);
                }
                // No value anywhere (like "w" is not defined): its own error is clearest
                const std::string message = !before ? reason
                                          : "f has no value at x = " + num::To_input_text(*error_x, precision) + " (" + reason
                                                + "), and Solve found no place between a and b where f changes its sign";
                if (marked) {
                    throw Language_error(message, marked->Get_span(), marked->Get_detail());
                }
                throw std::runtime_error(message);
            }
        }
        Number f_low = *start_low;
        Number f_high = *start_high;
        const Number size = num::Compare(num::Abs(f_low), num::Abs(f_high)) > 0 ? num::Abs(f_low) : num::Abs(f_high);
        const std::int64_t digits = precision.Working_digits() - 10;
        const auto tenth_power = [&](std::int64_t exponent) {
            return Number::From_decimal(Decimal{BigInt(1), -exponent}, true);
        };
        // Stop when the interval is this small: relative to x, or (for a zero at 0) relative to b - a
        const Number relative = tenth_power(digits + 3);
        const Number absolute = num::Multiply(num::Subtract(high, low, precision), tenth_power(2 * digits + 10), precision);
        const Number two = Number::From_int(2);

        // The Illinois method: the secant through the two ends, where an end that stays twice gets half its value.
        // If the interval does not shrink fast enough, a bisection step.
        int stays = 0;           // -1: low stayed the last time, 1: high stayed
        Number width_before = num::Subtract(high, low, precision);
        for (int step = 0;; step++) {
            num::Check_cancel(cancel);
            const Number width = num::Subtract(high, low, precision);
            const Number largest = num::Compare(num::Abs(low), num::Abs(high)) > 0 ? num::Abs(low) : num::Abs(high);
            if (num::Compare(width, num::Multiply(largest, relative, precision)) <= 0 || num::Compare(width, absolute) <= 0) {
                break;
            }
            if (step >= 20'000) {
                throw std::runtime_error("Solve did not find the zero (a bug?)");
            }
            bool bisect = false;
            if (step % 3 == 2) {
                bisect = num::Compare(num::Multiply(width, two, precision), width_before) > 0;
                width_before = width;
            }
            Number x = num::Divide(num::Add(low, high, precision), two, precision);
            if (!bisect) {
                const Number secant = num::Subtract(low, num::Divide(num::Multiply(f_low, width, precision),
                                                                    num::Subtract(f_high, f_low, precision), precision), precision);
                if (num::Compare(secant, low) > 0 && num::Compare(secant, high) < 0) {
                    x = secant;
                }
            }
            if (num::Compare(x, low) <= 0 || num::Compare(x, high) >= 0) {
                break; // No number between them any more
            }
            const Number f_x = f(x);
            if (f_x.Is_zero()) {
                return {x, true};
            }
            if (f_x.Sign() == f_low.Sign()) {
                low = x;
                f_low = f_x;
                if (stays == 1) {
                    f_high = num::Divide(f_high, two, precision);
                }
                stays = 1;
            } else {
                high = x;
                f_high = f_x;
                if (stays == -1) {
                    f_low = num::Divide(f_low, two, precision);
                }
                stays = -1;
            }
        }
        const Number x = num::Divide(num::Add(low, high, precision), two, precision);
        // At a pole or a jump the sign changes too, but f does not get small
        const Number f_x = f(x);
        const Number allowed = num::Multiply(size, tenth_power(precision.significant_digits / 2), precision);
        if (num::Compare(num::Abs(f_x), allowed) > 0) {
            throw std::runtime_error("f changes its sign between a and b, but it does not get close to 0 there "
                                     "(it has a pole or a jump)");
        }
        return {x, f_x.Is_zero()};
    }
}
