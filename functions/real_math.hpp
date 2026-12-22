#pragma once

#include <atomic>
#include <cstdint>

#include "../number/decimal.hpp"
#include "../number/fraction.hpp"

// Roots, Exp and Ln of decimals with any number of digits (docs/PLAN.md, section 5.4).
//
// "digits" is the number of significant digits of the result. The result is the true value rounded to about that
// many digits: the last digit can be off by one, so callers ask for a few more digits than they need.
// "cancel" may be null; when it becomes true, the long loops stop with a num::Cancelled_error.

namespace fn {

    // Newton for the n-th root (Root_of_decimal) only up to this n. A bigger n needs more Newton steps than
    // Exp and Ln together, and the start guess of a double is not good enough any more.
    constexpr std::uint64_t MAX_ROOT_DEGREE = 10'000;

    // The whole part of value^(1/n): the biggest r with r^n <= value. Needs value >= 0 and n >= 1.
    num::BigInt Integer_root(const num::BigInt& value, std::uint64_t n);

    // value^(1/n) for value > 0 and 1 <= n <= MAX_ROOT_DEGREE, with Newton's method
    num::Decimal Root_of_decimal(const num::Decimal& value, std::uint64_t n, std::int64_t digits, const std::atomic<bool>* cancel);
    // e^value. Throws "The number is too big" (or too small) when the result goes beyond the largest exponent.
    num::Decimal Exp_of_decimal(const num::Decimal& value, std::int64_t digits, const std::atomic<bool>* cancel);
    // The natural logarithm of value > 0
    num::Decimal Ln_of_decimal(const num::Decimal& value, std::int64_t digits, const std::atomic<bool>* cancel);
    num::Decimal Ln2(std::int64_t digits, const std::atomic<bool>* cancel);
    num::Decimal Ln10(std::int64_t digits, const std::atomic<bool>* cancel);

    // Three ways to calculate value^exponent for value > 0. The calculator picks one (see Power in
    // power_functions.hpp); the tests compare them, and "make benchmark" measures them.

    // (value^(1/q))^p, with Root_of_decimal. Needs 1 <= q <= MAX_ROOT_DEGREE.
    num::Decimal Power_by_root(const num::Decimal& value, std::int64_t p, std::uint64_t q, std::int64_t digits,
                               const std::atomic<bool>* cancel);
    // e^(exponent * Ln(value)). Works for every exponent.
    num::Decimal Power_by_exp_ln(const num::Decimal& value, const num::Decimal& exponent, std::int64_t digits,
                                 const std::atomic<bool>* cancel);
    // The method of the old project: the exponent in binary, one square root per bit. value^0.75 = value^(1/2) *
    // value^(1/4). Needs exponent >= 0. Not used by the calculator, because it needs about 3.3 square roots per
    // digit; it stays as an independent check for the tests and the benchmark.
    num::Decimal Power_by_square_roots(const num::Decimal& value, const num::Fraction& exponent, std::int64_t digits,
                                       const std::atomic<bool>* cancel);
}
