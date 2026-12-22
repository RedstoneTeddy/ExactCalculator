#pragma once

#include "big_int.hpp"

namespace num {

    // Exact fraction. Always reduced (the gcd of numerator and denominator is 1) and the denominator is positive,
    // so two equal fractions always have the same numerator and denominator. Use Make_fraction to build one.
    struct Fraction {
        BigInt numerator;
        BigInt denominator = BigInt(1);

        friend bool operator==(const Fraction& a, const Fraction& b) = default;
    };

    Fraction Make_fraction(const BigInt& numerator, const BigInt& denominator); // Reduces; throws on a zero denominator
    Fraction Make_fraction(const BigInt& whole_number);

    Fraction Negate(const Fraction& value);
    Fraction Add(const Fraction& a, const Fraction& b);
    Fraction Subtract(const Fraction& a, const Fraction& b);
    Fraction Multiply(const Fraction& a, const Fraction& b);
    Fraction Divide(const Fraction& a, const Fraction& b); // Throws on division by zero
    int Compare(const Fraction& a, const Fraction& b);     // -1, 0 or 1
    bool Is_integer(const Fraction& value);
    BigInt Floor(const Fraction& value);                    // Rounds down: Floor(-7/2) = -4
}
