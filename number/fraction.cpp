#include "fraction.hpp"

#include <stdexcept>

namespace num {

    Fraction Make_fraction(const BigInt& numerator, const BigInt& denominator) {
        if (denominator.Is_zero()) {
            throw std::runtime_error("Division by zero");
        }
        if (numerator.Is_zero()) {
            return Fraction{};
        }
        const BigInt divisor = Gcd(numerator, denominator);
        BigInt new_numerator = Divide(numerator, divisor).quotient;
        BigInt new_denominator = Divide(denominator, divisor).quotient;
        if (new_denominator.Is_negative()) {
            new_numerator = -new_numerator;
            new_denominator = -new_denominator;
        }
        return Fraction{std::move(new_numerator), std::move(new_denominator)};
    }

    Fraction Make_fraction(const BigInt& whole_number) {
        return Fraction{whole_number, BigInt(1)};
    }

    Fraction Negate(const Fraction& value) {
        return Fraction{-value.numerator, value.denominator};
    }

    Fraction Add(const Fraction& a, const Fraction& b) {
        if (a.denominator == b.denominator) { // Common for whole numbers, and much cheaper
            return Make_fraction(a.numerator + b.numerator, a.denominator);
        }
        return Make_fraction(a.numerator * b.denominator + b.numerator * a.denominator, a.denominator * b.denominator);
    }

    Fraction Subtract(const Fraction& a, const Fraction& b) {
        return Add(a, Negate(b));
    }

    Fraction Multiply(const Fraction& a, const Fraction& b) {
        if (a.numerator.Is_zero() || b.numerator.Is_zero()) { // Zero must be 0/1, not 0/7
            return Fraction{};
        }
        // Reducing crosswise first keeps the numbers small: (a/b) * (c/d) with gcd(a, d) and gcd(c, b)
        const BigInt gcd_1 = Gcd(a.numerator, b.denominator);
        const BigInt gcd_2 = Gcd(b.numerator, a.denominator);
        BigInt numerator = Divide(a.numerator, gcd_1).quotient * Divide(b.numerator, gcd_2).quotient;
        BigInt denominator = Divide(a.denominator, gcd_2).quotient * Divide(b.denominator, gcd_1).quotient;
        return Fraction{std::move(numerator), std::move(denominator)}; // Already reduced, denominator positive
    }

    Fraction Divide(const Fraction& a, const Fraction& b) {
        if (b.numerator.Is_zero()) {
            throw std::runtime_error("Division by zero");
        }
        return Multiply(a, Make_fraction(b.denominator, b.numerator));
    }

    int Compare(const Fraction& a, const Fraction& b) {
        const std::strong_ordering order = a.numerator * b.denominator <=> b.numerator * a.denominator;
        if (order < 0) {
            return -1;
        }
        return order > 0 ? 1 : 0;
    }

    bool Is_integer(const Fraction& value) {
        return value.denominator == BigInt(1);
    }

    BigInt Floor(const Fraction& value) {
        return Divide_floor(value.numerator, value.denominator).quotient;
    }
}
