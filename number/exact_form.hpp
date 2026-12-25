#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "decimal.hpp"
#include "fraction.hpp"

// Exact values that are not fractions (docs/PLAN.md, section 4.5): sums of terms c * Pi^k * r with a fraction c, a
// whole k and a radical r, a product of primes to powers between 0 and 1. Sqrt(8) is 2 * 2^(1/2), so it is shown as
// 2*Sqrt(2), and Sqrt(2)^2 is the fraction 2 again. Every radical is written in only one way (its primes sorted), so
// equal values always have equal forms, and like terms always come together.
//
// The math here only knows the forms; num::Number keeps a form next to its rounded digits (number.hpp). When a
// result would not fit into a form (Ln(2), 1/(1 + Pi), Sqrt(1 + Sqrt(2))), the caller rounds it like before.

namespace num {

    constexpr std::size_t MAX_EXACT_TERMS = 16;       // More terms: rounded instead
    constexpr std::uint32_t MAX_ROOT_INDEX = 1000;    // The biggest n of an n-th root in a form
    constexpr std::int32_t MAX_PI_POWER = 1000;       // Pi^1000 is kept, Pi^1001 rounded

    // prime^(numerator/denominator), with 0 < numerator < denominator and no common factor
    struct Prime_power {
        std::uint64_t prime = 2;
        std::uint32_t numerator = 1;
        std::uint32_t denominator = 2;
        friend auto operator<=>(const Prime_power& a, const Prime_power& b) = default;
    };
    using Radical = std::vector<Prime_power>; // Sorted by prime; empty is 1

    struct Exact_term {
        Fraction coefficient; // Never 0
        std::int32_t pi_power = 0;
        Radical radical;
        friend bool operator==(const Exact_term& a, const Exact_term& b) = default;
    };

    class Exact_form {
    public:
        Exact_form() = default; // 0
        static Exact_form From_fraction(const Fraction& value);
        static Exact_form Pi();
        // Sorts the terms and puts like ones together. Nothing when there are more than MAX_EXACT_TERMS.
        static std::optional<Exact_form> From_terms(std::vector<Exact_term> terms);

        const std::vector<Exact_term>& Get_terms() const { return this->terms; }
        bool Is_zero() const { return this->terms.empty(); }
        // The fraction, when the form is only a fraction (no Pi, no root)
        std::optional<Fraction> To_fraction() const;
        // Digits of the longest numerator or denominator of a coefficient
        std::int64_t Longest_coefficient() const;
        friend bool operator==(const Exact_form& a, const Exact_form& b) = default;

    private:
        std::vector<Exact_term> terms; // Sorted by (pi_power, radical); never two with the same of both
    };

    // The math. Nothing when the result would not fit (too many terms, a root above MAX_ROOT_INDEX, a power of Pi
    // above MAX_PI_POWER, or for Divide a divisor that is a sum the form can not divide by).
    Exact_form Negate(const Exact_form& value);
    std::optional<Exact_form> Add(const Exact_form& a, const Exact_form& b);
    std::optional<Exact_form> Subtract(const Exact_form& a, const Exact_form& b);
    std::optional<Exact_form> Multiply(const Exact_form& a, const Exact_form& b);
    std::optional<Exact_form> Divide(const Exact_form& a, const Exact_form& b); // b must not be 0
    // value^exponent. Nothing when a coefficient would get more than max_digits digits.
    std::optional<Exact_form> Power(const Exact_form& value, std::int64_t exponent, std::int64_t max_digits);
    // The real n-th root of a single term (n >= 1). Nothing for sums, for a negative value with an even n, when
    // Pi^k has no n-th root of this kind (k not a multiple of n), or when the numbers of the fraction are too big to
    // split into primes (2^63 or more, about 9.2 * 10^18).
    std::optional<Exact_form> Root(const Exact_form& value, std::uint32_t n);

    // The value with "digits" significant digits. The last digit can be off by one: the caller keeps guard digits.
    // Terms that cancel each other out are calculated again with more digits, so the digits are right also then.
    Decimal Evaluate(const Exact_form& value, std::int64_t digits);

    // As text that can be typed in again: "2*Sqrt(2)", "Pi/4", "(Sqrt(5) - 1)/4", "Root(5, 3)*Pi^2", "1/(2*Pi)"
    std::string To_input_text(const Exact_form& value);
}
