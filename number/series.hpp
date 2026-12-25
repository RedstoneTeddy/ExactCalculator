#pragma once

#include <atomic>
#include <cstdint>
#include <functional>

#include "big_int.hpp"
#include "decimal.hpp"

// Number tools that both the exact forms (exact_form.hpp) and the functions need: exact sums of series by binary
// splitting, whole roots and Pi.

namespace num {

    // Term n of a series c(n) * p(1)/q(1) * ... * p(n)/q(n); term 0 gives p = q = 1
    struct Series_term {
        BigInt p;
        BigInt q;
        BigInt c;
    };
    // The first "count" terms summed exactly, as numerator / denominator. Binary splitting: neighbouring terms are
    // put together in a tree, so the work is a few big products (fast multiplication) instead of many divisions.
    struct Series_sum {
        BigInt numerator;
        BigInt denominator;
    };
    Series_sum Sum_by_splitting(std::int64_t count, const std::function<Series_term(std::int64_t)>& term,
                                const std::atomic<bool>* cancel);

    // The whole part of value^(1/n): the biggest r with r^n <= value. Needs value >= 0 and n >= 1.
    BigInt Integer_root(const BigInt& value, std::uint64_t n);

    // Pi rounded to "digits" significant digits (Machin's formula, summed by binary splitting)
    Decimal Pi_decimal(std::int64_t digits, const std::atomic<bool>* cancel);
}
