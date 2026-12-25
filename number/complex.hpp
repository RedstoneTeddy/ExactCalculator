#pragma once

#include <cstdint>
#include <utility>

#include "../data_classes/data_number.hpp"
#include "number.hpp"

// Complex numbers a + bi (docs/PLAN.md, section 5.9): two Numbers, each a fraction or a decimal with its own exact
// flag. Exact when both parts are. The math of + - * / and whole powers is here; Sqrt, Exp, Ln, Sin, ... are in
// functions/complex_functions.
//
// An exact 0 stays an exact 0 in a product: (2 + 0i) * (1 + Pi i) has the exact real part 2, although Pi is
// rounded. (For real numbers 0 * Pi is a rounded 0, because there both come from the same calculation.)

namespace num {

    class Complex {
    public:
        Complex() = default; // Exact 0
        Complex(Number real, Number imaginary = Number()) : real(std::move(real)), imaginary(std::move(imaginary)) {}

        const Number& Get_real() const { return this->real; }
        const Number& Get_imaginary() const { return this->imaginary; }
        bool Is_exact() const { return this->real.Is_exact() && this->imaginary.Is_exact(); }
        bool Is_exact_value() const { return this->real.Is_exact_value() && this->imaginary.Is_exact_value(); } // Also with exact forms
        bool Is_real() const { return this->imaginary.Is_zero(); } // Also a rounded 0
        bool Is_zero() const { return this->real.Is_zero() && this->imaginary.Is_zero(); }

    private:
        Number real;
        Number imaginary;
    };

    // a * b and a / b of two parts, where an exact 0 stays exact (see above)
    Number Multiply_parts(const Number& a, const Number& b, const dNumber::Precision& precision);
    Number Divide_parts(const Number& a, const Number& b, const dNumber::Precision& precision);
    // a + b, where an exact 0 changes nothing
    Number Add_parts(const Number& a, const Number& b, const dNumber::Precision& precision);
    Number Subtract_parts(const Number& a, const Number& b, const dNumber::Precision& precision);

    Complex Negate(const Complex& value);
    Complex Conjugate(const Complex& value); // a - bi
    Complex Add(const Complex& a, const Complex& b, const dNumber::Precision& precision);
    Complex Subtract(const Complex& a, const Complex& b, const dNumber::Precision& precision);
    Complex Multiply(const Complex& a, const Complex& b, const dNumber::Precision& precision);
    // Throws "Division by zero" for b = 0
    Complex Divide(const Complex& a, const Complex& b, const dNumber::Precision& precision);
    // a^2 + b^2, the square of the size
    Number Norm(const Complex& value, const dNumber::Precision& precision);
    // value^exponent for a whole exponent, by squaring: exact for exact values. 0^0 = 1, 0 to a negative power is
    // "Division by zero". Each multiplication rounds, so the caller gives about one more digit per factor of 10 in
    // the exponent (fn::Loop_precision).
    Complex Power(const Complex& value, std::int64_t exponent, const dNumber::Precision& precision);
    // Both parts equal (exactly, like num::Compare)
    bool Equal(const Complex& a, const Complex& b);
}
