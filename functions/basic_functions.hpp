#pragma once

#include "function_tools.hpp"

// Abs, rounding, Min and Max. Every function gets its arguments already calculated.

namespace fn {

    num::Number Abs(const Arguments& arguments, Call_context& context);
    // Round(x): half away from zero, like everywhere in this calculator: Round(2.5) = 3, Round(-2.5) = -3.
    // Round(x, d): to d digits after the point, Round(3.14159, 2) = 3.14. A negative d rounds before the point.
    num::Number Round(const Arguments& arguments, Call_context& context);
    num::Number Floor(const Arguments& arguments, Call_context& context);
    num::Number Ceil(const Arguments& arguments, Call_context& context);
    num::Number Trunc(const Arguments& arguments, Call_context& context); // Toward 0: Trunc(-2.7) = -2
    num::Number Frac(const Arguments& arguments, Call_context& context);  // x - Trunc(x): Frac(-2.75) = -0.75
    num::Number Sign(const Arguments& arguments, Call_context& context);  // -1, 0 or 1
    // Any number of arguments, at least two
    num::Number Min(const Arguments& arguments, Call_context& context);
    num::Number Max(const Arguments& arguments, Call_context& context);

    constexpr std::int64_t MAX_ROUND_DIGITS = 1'000'000; // The d of Round(x, d)
}
