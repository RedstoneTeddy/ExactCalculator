#pragma once

#include <cstdint>

#include "big_int.hpp"
#include "fraction.hpp"

namespace num {

    // value = mantissa * 10^exponent. Normalized: the mantissa has no zeros at its end, and zero has exponent 0.
    // So equal values always look the same. Use Make_decimal to build one.
    struct Decimal {
        BigInt mantissa;
        std::int64_t exponent = 0;

        friend bool operator==(const Decimal& a, const Decimal& b) = default;
    };

    // The exponent of the first digit may not go beyond this. Far bigger than anyone needs, and far below the
    // limit of int64, so adding two exponents can never overflow.
    constexpr std::int64_t MAX_DECIMAL_EXPONENT = 1'000'000'000'000'000;

    // The errors of a number beyond that limit (or beyond what Exp can do). Far out, an integral to Inf counts such
    // a value as 0 when f was already tiny before (language/calculus.cpp).
    constexpr const char* TOO_BIG_MESSAGE = "The number is too big";
    constexpr const char* TOO_SMALL_MESSAGE = "The number is too small (too close to zero)";

    struct Rounded_decimal {
        Decimal value;
        bool lost = false; // Was a digit that is not 0 removed? Then the value is not exact anymore.
    };

    // Rounds to "digits" significant digits, half away from zero (0.5 -> 1, -0.5 -> -1), and normalizes.
    // lost_before: set "lost" in any case (for example when a division had a remainder).
    // Throws when the exponent goes beyond MAX_DECIMAL_EXPONENT.
    Rounded_decimal Make_decimal(const BigInt& mantissa, std::int64_t exponent, std::int64_t digits, bool lost_before = false);

    // Position of the first digit: 123 -> 2, 0.05 -> -2. Zero gives 0.
    std::int64_t Top_digit_position(const Decimal& value);

    // All of these round the exact result to "digits" significant digits
    Rounded_decimal Add(const Decimal& a, const Decimal& b, std::int64_t digits);
    Rounded_decimal Subtract(const Decimal& a, const Decimal& b, std::int64_t digits);
    Rounded_decimal Multiply(const Decimal& a, const Decimal& b, std::int64_t digits);
    Rounded_decimal Divide(const Decimal& a, const Decimal& b, std::int64_t digits); // Throws on division by zero
    Rounded_decimal Fraction_to_decimal(const Fraction& value, std::int64_t digits);

    Decimal Negate(const Decimal& value);
    int Compare(const Decimal& a, const Decimal& b); // -1, 0 or 1
    bool Is_integer(const Decimal& value);

    // The exact value as a fraction. 1e-1000 needs a denominator with 1001 digits, so this throws when the
    // numerator or denominator would get more than max_digits digits.
    Fraction Decimal_to_fraction(const Decimal& value, std::int64_t max_digits);
}
