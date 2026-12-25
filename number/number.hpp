#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <variant>

#include "../data_classes/data_number.hpp"
#include "decimal.hpp"
#include "exact_form.hpp"
#include "fraction.hpp"

namespace num {

    // What the calculator works with: an exact fraction as long as possible, a decimal with
    // Working_digits() digits when a result can not be a fraction (or would get too long).
    //
    // The exact flag says whether anything was rounded on the way. A fraction can be not exact too, when it was
    // made from a rounded value.
    //
    // A value like Sqrt(2) or Pi/4 is a decimal with the exact flag off (its digits are rounded), but it also keeps
    // its exact form (exact_form.hpp). Is_exact() stays about the digits, so all code that works with digits stays
    // right; Is_exact_value() says that the value itself is known exactly. + - * / and whole powers keep the forms;
    // Sqrt(2)^2 gives the fraction 2 again.
    class Number {
    public:
        Number() = default; // Exact 0

        static Number From_int(std::int64_t value);
        // Keeps the fraction when numerator and denominator have at most Working_digits() digits, otherwise
        // rounds it to a decimal.
        static Number From_fraction(const Fraction& value, const dNumber::Precision& precision, bool exact = true);
        static Number From_decimal(const Decimal& value, bool exact); // Normalizes, but does not round
        // The exact form with its digits (Working_digits() of them). A form that is a fraction gives the fraction; a
        // form with too long numbers (more than Working_digits() digits) gives only rounded digits, without the form.
        static Number From_exact_form(const Exact_form& form, const dNumber::Precision& precision);
        // The same with digits the caller has already (rounded to Working_digits(), the last one may be off by one)
        static Number From_exact_form(const Exact_form& form, const Decimal& digits);
        // "12", "-3.25", "1.5e10", "2E-3", ".5", "5.". Throws if the text is not a number.
        static Number From_text(std::string_view text, const dNumber::Precision& precision);

        bool Is_exact() const { return this->exact; } // The digits (a fraction or a decimal) are exact
        bool Is_exact_value() const { return this->exact || this->form != nullptr; }
        bool Has_exact_form() const { return this->form != nullptr; }
        const Exact_form& Get_exact_form() const { return *this->form; } // Only when Has_exact_form()
        bool Is_fraction() const { return std::holds_alternative<Fraction>(this->value); }
        const Fraction& Get_fraction() const { return std::get<Fraction>(this->value); }
        const Decimal& Get_decimal() const { return std::get<Decimal>(this->value); }

        bool Is_zero() const;
        int Sign() const;
        bool Is_integer() const;
        double To_double() const; // About the nearest double (from 20 rounded digits), for tests and graphs
        Number Negated() const;   // Same length, so no precision is needed
        Number Not_exact() const; // The same value, marked as rounded (also without its exact form)

    private:
        std::variant<Fraction, Decimal> value;
        bool exact = true;
        std::shared_ptr<const Exact_form> form; // Only for exact values that are not fractions (then "value" is a rounded decimal)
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

    // -1, 0 or 1. Exact, also between a fraction and a decimal, and between exact forms (Sqrt(2) < 99/70).
    int Compare(const Number& a, const Number& b);
    // The exact form of an exact value: its form, or a form made from its fraction. Nothing for a rounded value or
    // an exact decimal.
    std::optional<Exact_form> Exact_form_of(const Number& value);
}
