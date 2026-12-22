#pragma once

#include <cstdint>
#include <string_view>
#include <variant>

#include "../data_classes/data_number.hpp"
#include "decimal.hpp"
#include "fraction.hpp"

namespace num {

    // What the calculator works with: an exact fraction as long as possible, a decimal with
    // Working_digits() digits when a result can not be a fraction (or would get too long).
    //
    // The exact flag says whether anything was rounded on the way. A fraction can be not exact too, when it was
    // made from a rounded value.
    class Number {
    public:
        Number() = default; // Exact 0

        static Number From_int(std::int64_t value);
        // Keeps the fraction when numerator and denominator have at most Working_digits() digits, otherwise
        // rounds it to a decimal.
        static Number From_fraction(const Fraction& value, const dNumber::Precision& precision, bool exact = true);
        static Number From_decimal(const Decimal& value, bool exact); // Normalizes, but does not round
        // "12", "-3.25", "1.5e10", "2E-3", ".5", "5.". Throws if the text is not a number.
        static Number From_text(std::string_view text, const dNumber::Precision& precision);

        bool Is_exact() const { return this->exact; }
        bool Is_fraction() const { return std::holds_alternative<Fraction>(this->value); }
        const Fraction& Get_fraction() const { return std::get<Fraction>(this->value); }
        const Decimal& Get_decimal() const { return std::get<Decimal>(this->value); }

        bool Is_zero() const;
        int Sign() const;
        bool Is_integer() const;
        double To_double() const; // About the nearest double (from 20 rounded digits), for tests and graphs
        Number Negated() const;   // Same length, so no precision is needed
        Number Not_exact() const; // The same value, marked as rounded

    private:
        std::variant<Fraction, Decimal> value;
        bool exact = true;
    };

    Number Negate(const Number& value);
    Number Abs(const Number& value);
    Number Add(const Number& a, const Number& b, const dNumber::Precision& precision);
    Number Subtract(const Number& a, const Number& b, const dNumber::Precision& precision);
    Number Multiply(const Number& a, const Number& b, const dNumber::Precision& precision);
    Number Divide(const Number& a, const Number& b, const dNumber::Precision& precision);
    // Like Python: the result has the sign of b. -7 % 3 = 2, 7 % -3 = -2.
    Number Modulo(const Number& a, const Number& b, const dNumber::Precision& precision);
    // Only whole exponents for now. 0^0 = 1.
    Number Power(const Number& base, const Number& exponent, const dNumber::Precision& precision);

    int Compare(const Number& a, const Number& b); // -1, 0 or 1. Exact, also between a fraction and a decimal.
}
