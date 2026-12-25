#pragma once

#include <cstdint>
#include <vector>

#include "../number/decimal.hpp"
#include "../number/number.hpp"

// Small tools for the decimal algorithms of real_math and trig_math: rounded operations that give the value
// directly, start guesses from doubles, and the digits of the steps of Newton's method.

namespace fn {

    std::int64_t Count_digits(std::uint64_t value); // 0 has 1 digit
    std::uint64_t Magnitude(std::int64_t value);    // |value|, also for the smallest int64
    // Digits before the point of |value|, for values up to 10^19 (more gives 20); 0 below 1
    std::int64_t Digits_before_point(double value);

    num::Decimal Whole(std::int64_t value);
    // The rounded result only (the "lost" flag does not matter for values that are rounded anyway)
    num::Decimal Add_d(const num::Decimal& a, const num::Decimal& b, std::int64_t digits);
    num::Decimal Subtract_d(const num::Decimal& a, const num::Decimal& b, std::int64_t digits);
    num::Decimal Multiply_d(const num::Decimal& a, const num::Decimal& b, std::int64_t digits);
    num::Decimal Divide_d(const num::Decimal& a, const num::Decimal& b, std::int64_t digits);
    num::Decimal Round_d(const num::Decimal& value, std::int64_t digits);
    // A Number as a decimal with that many digits (an exact form like Sqrt(2) is calculated to that many)
    num::Decimal To_decimal(const num::Number& value, std::int64_t digits);

    // About log10(|value|), for value != 0. Exact enough for start guesses, also for huge exponents.
    double Log10_abs(const num::Decimal& value);
    double To_double(const num::Decimal& value);        // Infinity when too big, 0 when too small
    num::Decimal From_log10(double log10_value);        // 10^log10_value with about 15 correct digits
    num::Decimal From_double(double value);             // 16 digits; values very close to 0 become 0

    // The digits of each step of Newton's method, from a start guess with "start" correct digits to "target".
    // Every step about doubles the correct digits, but "lost" digits less: for the n-th root the error of a
    // step is about (n - 1) / 2 times the square of the error before. The last step is done twice at the full
    // digits, so a slightly worse start guess does not matter.
    std::vector<std::int64_t> Newton_steps(std::int64_t target, std::int64_t start, std::int64_t lost);

    // The digits for a sum of many terms that each round once: a few more, so the errors stay below the last digit
    std::int64_t Series_digits(std::int64_t digits);

}
