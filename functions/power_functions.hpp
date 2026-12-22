#pragma once

#include "function_tools.hpp"

// Powers, roots and logarithms (docs/PLAN.md, section 5.4). A result is exact when it is a fraction:
// Sqrt(9/4) = 3/2, 8^(2/3) = 4, Log(4, 8) = 3/2. Otherwise it is rounded, and /why says so.

namespace fn {

    // The operator ^ for every exponent. A whole exponent works like num::Power. A fraction p/q takes the q-th
    // root, then the power p; a negative base needs an odd q: (-8)^(1/3) = -2.
    num::Number Power(const num::Number& base, const num::Number& exponent, Call_context& context);

    num::Number Sqrt(const Arguments& arguments, Call_context& context);
    num::Number Root(const Arguments& arguments, Call_context& context); // Root(n, x) = x^(1/n)
    num::Number Cbrt(const Arguments& arguments, Call_context& context); // Cube root, also of a negative x
    num::Number Hypot(const Arguments& arguments, Call_context& context); // Sqrt(a^2 + b^2 + ...)
    num::Number Exp(const Arguments& arguments, Call_context& context);
    num::Number Ln(const Arguments& arguments, Call_context& context);
    num::Number Log(const Arguments& arguments, Call_context& context);  // Log(b, x): the logarithm of x to the base b

    // A power with an exponent p/q goes through the q-th root up to these sizes, otherwise through Exp and Ln
    // (MAX_ROOT_DEGREE is in real_math.hpp). "make benchmark" compares both ways.
    constexpr std::int64_t MAX_ROOT_POWER = 1'000'000; // |p|
}
