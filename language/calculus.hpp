#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_number.hpp"
#include "../number/number.hpp"
#include "evaluator.hpp"

// Derivative, Integral, Solve and Limit (docs/PLAN.md, sections 5.7 and 5.8). The evaluator calls these.
//
// Derivative works with the formula: Derivative(x=a, f) builds the tree of f' and calculates it at x = a. So the
// result is as exact as any other calculation: Derivative(x=3, x^3) = 27 exactly.
// Integral is exact for a polynomial with exact values (it goes through enough exact points). Otherwise it is
// calculated numerically with the tanh-sinh method, to all N + G digits, and is not exact.
// Solve searches the zero between a and b where f changes its sign, to all N + G digits.

namespace lang {

    // 'At(x=p, e) is e with x = p. Only the derivative makes it (a user can not type the "'"), for example for the
    // derivative of an Integral whose limits depend on x.
    inline const std::string AT_FUNCTION = "'At";

    // The user functions for Differentiate. The derivative of a user function f(x) is the function "f'", of
    // g(x, y) the functions "g'1" and "g'2" (by x and by y). They are made when needed and kept in "derived".
    struct Derivative_tools {
        const Variables& variables;
        std::map<std::string, User_function, std::less<>>& derived;
    };

    // The derivative of "node" by "name", as a new tree whose nodes point at the places in the input where they
    // came from. Null when it is 0. Throws a Language_error for a function without a derivative (Fac(x)).
    std::unique_ptr<dLanguage::Node> Differentiate(const dLanguage::Node& node, const std::string& name, Derivative_tools& tools);

    // The degree when "node" is a polynomial in "name", only from how it is written: 3*x^2 - x is 2, and every
    // part without x is 0. Nothing when it is no polynomial, or its degree is above MAX_POLYNOMIAL_DEGREE.
    std::optional<int> Polynomial_degree(const dLanguage::Node& node, const std::string& name, const Variables& variables);
    constexpr int MAX_POLYNOMIAL_DEGREE = 200;
    // The same for all "names" together: x*y + x has the degree 2
    std::optional<int> Total_degree(const dLanguage::Node& node, const std::vector<std::string>& names, const Variables& variables);

    // An equation, as Solve and Roots take them: "left = right" (the parser makes it the comparison left == right) or
    // "x = right" (an assignment node, which they do not carry out)
    bool Is_equation(const dLanguage::Node& node);
    // left - right of an equation, as a new tree that points at the same places in the input
    std::unique_ptr<dLanguage::Node> Equation_difference(const dLanguage::Node& equation);
    // Solve(x=a, b, f), not Solve with equations
    bool Is_classic_solve(const dLanguage::Node& node);

    // The integral from a to b of the polynomial through the points (a + (b - a) * j / d, values[j]), j = 0 to d.
    // Exact: with d + 1 points, every polynomial up to the degree d is matched.
    num::Fraction Integrate_polynomial(const num::Fraction& a, const num::Fraction& b, const std::vector<num::Fraction>& values,
                                       const std::atomic<bool>* cancel);

    using Real_function = std::function<num::Number(const num::Number& x)>;
    // f(x), calculated with "more_digits" more guard digits: close to an end like b = 1, x = 1 - 10^-200 needs
    // them, or 1 - x would become 0
    using Real_function_with_digits = std::function<num::Number(const num::Number& x, std::int64_t more_digits)>;

    // The integral from a to b (a < b) with the tanh-sinh method, with "digits" correct digits (relative to the
    // integral of |f|). f is called with numbers between a and b, never a or b themselves, so 1/Sqrt(x) from 0
    // and 1/Sqrt(1 - x) to 1 work. Throws std::runtime_error when it does not get the digits (f jumps, or grows
    // too fast at an end).
    num::Decimal Integrate_numerically(const num::Number& a, const num::Number& b, const Real_function_with_digits& f,
                                       std::int64_t digits, const std::atomic<bool>* cancel);
    // The integral from a to Inf (direction 1) or from -Inf to a (direction -1), the same way after x = a + u / (1 - u)
    // with u from 0 to 1. Far out, a value too small for any number (Exp(-x) at x = 10^300) counts as 0.
    num::Decimal Integrate_to_infinity(const num::Number& a, int direction, const Real_function_with_digits& f,
                                       std::int64_t digits, const std::atomic<bool>* cancel);
    // Towards Inf, f in u often needs a level more: Exp(-x) Sin(x) needs 9 levels for 120 digits
    constexpr int MORE_LEVELS_TO_INFINITY = 2;
    constexpr int MAX_INTEGRAL_LEVEL = 12; // Halvings of the step: about 7 * 2^12 points at most (8 levels for 120 digits)

    // L'Hopital's rule: for the quotient g / h the tree g' / h'. Null when h' is 0.
    std::unique_ptr<dLanguage::Node> Lhopital_quotient(const dLanguage::Node& quotient, const std::string& name,
                                                       Derivative_tools& tools);

    // How f behaves close to the point of a limit, from one side
    enum class Limit_kind {
        VALUE,     // It gets close to "value"
        ZERO,      // It gets close to 0 (shrinks by many digits, like x Ln(x) at 0)
        INFINITE,  // It grows without end, with the sign "sign"
        NO_VALUE,  // f has no value there (Sqrt(x) left of 0)
        UNKNOWN    // It does not settle down: too slowly (1 / Ln(x) at 0), or it keeps swinging (Sin(1/x) at 0)
    };
    struct Limit_side {
        Limit_kind kind = Limit_kind::NO_VALUE;
        num::Decimal value;
        int sign = 0;
    };
    // f(a + s 10^-m) for a limit at a, or f(s 10^m) for a limit at Inf, calculated with "digits" digits (a too).
    // Nothing where f has no value.
    using Limit_function = std::function<std::optional<num::Decimal>(std::int64_t m, std::int64_t digits)>;
    // The limit of f from one side, to "digits" digits: f at points ever closer (m = 4, 8, 16, ..., or 1, 2, 4, ...
    // at Inf), each with enough digits that it does not change with more, until two of them agree. Throws
    // std::runtime_error when f loses too many digits close to the point.
    Limit_side Limit_from_one_side(const Limit_function& f, std::int64_t digits, bool at_infinity, const std::atomic<bool>* cancel);

    struct Zero {
        num::Number x;
        bool hit = false; // f(x) was exactly 0
    };
    // A zero of f between a and b, where f(a) and f(b) have different signs. Where f has no value at an end (Ln(x) at
    // x = -10), the first change of the sign among 64 steps from a to b, leaving out steps without a value. Calculates with "precision", and stops
    // when x is known to its Working_digits() - 10 digits. Throws std::runtime_error when f has the same sign at
    // both ends, or does not get close to 0 (a pole or a jump).
    Zero Find_zero(const num::Number& a, const num::Number& b, const Real_function& f, const dNumber::Precision& precision,
                   const std::atomic<bool>* cancel);
}
