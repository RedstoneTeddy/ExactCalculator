#include "series.hpp"

#include <cmath>
#include <utility>

#include "cancel.hpp"

// "Library-private" functions
namespace {
    using num::BigInt;

    // The terms from "first" to "last" (not included): p and q are the products of their p(i) and q(i), and t / q
    // is their sum divided by p(first) * ... / q(first) * ... of the terms before
    struct Split {
        BigInt p;
        BigInt q;
        BigInt t;
    };

    Split Split_terms(std::int64_t first, std::int64_t last, const std::function<num::Series_term(std::int64_t)>& term,
                      const std::atomic<bool>* cancel) {
        if (last - first == 1) {
            num::Series_term one = term(first);
            BigInt t = one.p * one.c;
            return {std::move(one.p), std::move(one.q), std::move(t)};
        }
        num::Check_cancel(cancel);
        const std::int64_t middle = first + (last - first) / 2;
        const Split left = Split_terms(first, middle, term, cancel);
        const Split right = Split_terms(middle, last, term, cancel);
        // left + (the product of the left ratios) * right
        return {left.p * right.p, left.q * right.q, left.t * right.q + left.p * right.t};
    }

    std::int64_t Count_digits(std::int64_t value) {
        std::int64_t digits = 1;
        for (; value >= 10; value /= 10) {
            digits++;
        }
        return digits;
    }

    // atan(1/k) * 10^scale_digits rounded toward 0, for k >= 2: 1/k - 1/(3k^3) + 1/(5k^5) - ... The ratio of term n
    // to term n - 1 is -(2n - 1) / ((2n + 1) k^2).
    BigInt Atan_of_inverse(std::int64_t k, std::int64_t scale_digits, const std::atomic<bool>* cancel) {
        // Term n is below 10^-scale_digits once k^(2n + 1) is above 10^scale_digits
        const auto count = static_cast<std::int64_t>(static_cast<double>(scale_digits) / (2.0 * std::log10(static_cast<double>(k)))) + 3;
        const num::Series_sum sum = num::Sum_by_splitting(count, [k](std::int64_t n) {
            if (n == 0) {
                return num::Series_term{BigInt(1), BigInt(1), BigInt(1)};
            }
            return num::Series_term{BigInt(1 - 2 * n), BigInt(2 * n + 1) * BigInt(k * k), BigInt(1)};
        }, cancel);
        return num::Divide(sum.numerator * BigInt::Power_of_ten(static_cast<std::uint64_t>(scale_digits)),
                           sum.denominator * BigInt(k)).quotient;
    }
}


namespace num {

    Series_sum Sum_by_splitting(std::int64_t count, const std::function<Series_term(std::int64_t)>& term,
                                const std::atomic<bool>* cancel) {
        if (count <= 0) {
            return {BigInt(0), BigInt(1)};
        }
        Split all = Split_terms(0, count, term, cancel);
        return {std::move(all.t), std::move(all.q)};
    }

    BigInt Integer_root(const BigInt& value, std::uint64_t n) {
        if (value.Is_negative()) {
            throw std::runtime_error("Integer_root needs a number >= 0 (a bug)");
        }
        if (n == 1 || value.Is_zero() || value == BigInt(1)) {
            return value;
        }
        const double log10_value = value.Log10_abs();
        if (log10_value < static_cast<double>(n) * std::log10(2.0) - 0.001) {
            return BigInt(1); // Clearly value < 2^n. Close cases go on below, where the check is exact.
        }
        const auto result_digits = static_cast<std::uint64_t>(std::floor(log10_value / static_cast<double>(n))) + 1;
        if (result_digits <= 12) {
            // A double is good enough for a guess; then correct it by single steps
            BigInt root(static_cast<std::int64_t>(std::pow(10.0, log10_value / static_cast<double>(n))));
            while (root > BigInt(0) && Power(root, n) > value) {
                root -= BigInt(1);
            }
            while (Power(root + BigInt(1), n) <= value) {
                root += BigInt(1);
            }
            return root;
        }
        // The first half of the digits from the root of the first digits of value. (top + 1) * 10^k is bigger
        // than the root, and from above Newton's method gets smaller in every step until it reaches the root.
        const std::uint64_t k = result_digits / 2;
        const BigInt top = Integer_root(value.Cut_low_digits(n * k).kept, n);
        BigInt root = (top + BigInt(1)).Multiply_pow10(k);
        const BigInt n_big(static_cast<std::int64_t>(n));
        const BigInt n_minus_one(static_cast<std::int64_t>(n - 1));
        while (true) {
            const BigInt quotient = Divide(value, Power(root, n - 1)).quotient;
            const BigInt next = Divide(n_minus_one * root + quotient, n_big).quotient;
            if (next >= root) {
                return root;
            }
            root = next;
        }
    }

    Decimal Pi_decimal(std::int64_t digits, const std::atomic<bool>* cancel) {
        // Machin: pi = 16 * atan(1/5) - 4 * atan(1/239). A few more digits, so the rounded series stays below the last
        // digit.
        const std::int64_t scale = digits + Count_digits(digits) + 5;
        const BigInt sum = BigInt(16) * Atan_of_inverse(5, scale, cancel) - BigInt(4) * Atan_of_inverse(239, scale, cancel);
        return Make_decimal(sum, -scale, digits).value;
    }
}
