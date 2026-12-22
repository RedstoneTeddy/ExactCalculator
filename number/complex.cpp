#include "complex.hpp"

#include <stdexcept>

// "Library-private" functions
namespace {
    using num::Complex;
    using num::Number;

    bool Is_exact_zero(const Number& value) {
        return value.Is_zero() && value.Is_exact();
    }
}

namespace num {

    Number Multiply_parts(const Number& a, const Number& b, const dNumber::Precision& precision) {
        if (Is_exact_zero(a) || Is_exact_zero(b)) {
            return Number();
        }
        return Multiply(a, b, precision);
    }

    Number Divide_parts(const Number& a, const Number& b, const dNumber::Precision& precision) {
        if (b.Is_zero()) {
            throw std::runtime_error("Division by zero");
        }
        return Is_exact_zero(a) ? Number() : Divide(a, b, precision);
    }

    Number Add_parts(const Number& a, const Number& b, const dNumber::Precision& precision) {
        if (Is_exact_zero(a)) {
            return b;
        }
        return Is_exact_zero(b) ? a : Add(a, b, precision);
    }

    Number Subtract_parts(const Number& a, const Number& b, const dNumber::Precision& precision) {
        if (Is_exact_zero(b)) {
            return a;
        }
        return Is_exact_zero(a) ? Negate(b) : Subtract(a, b, precision);
    }

    Complex Negate(const Complex& value) {
        return Complex(Negate(value.Get_real()), Negate(value.Get_imaginary()));
    }

    Complex Conjugate(const Complex& value) {
        return Complex(value.Get_real(), Negate(value.Get_imaginary()));
    }

    Complex Add(const Complex& a, const Complex& b, const dNumber::Precision& precision) {
        return Complex(Add_parts(a.Get_real(), b.Get_real(), precision), Add_parts(a.Get_imaginary(), b.Get_imaginary(), precision));
    }

    Complex Subtract(const Complex& a, const Complex& b, const dNumber::Precision& precision) {
        return Complex(Subtract_parts(a.Get_real(), b.Get_real(), precision),
                       Subtract_parts(a.Get_imaginary(), b.Get_imaginary(), precision));
    }

    Complex Multiply(const Complex& a, const Complex& b, const dNumber::Precision& precision) {
        // (a + bi)(c + di) = (ac - bd) + (ad + bc)i
        const Number ac = Multiply_parts(a.Get_real(), b.Get_real(), precision);
        const Number bd = Multiply_parts(a.Get_imaginary(), b.Get_imaginary(), precision);
        const Number ad = Multiply_parts(a.Get_real(), b.Get_imaginary(), precision);
        const Number bc = Multiply_parts(a.Get_imaginary(), b.Get_real(), precision);
        return Complex(Subtract_parts(ac, bd, precision), Add_parts(ad, bc, precision));
    }

    Complex Divide(const Complex& a, const Complex& b, const dNumber::Precision& precision) {
        if (b.Is_zero()) {
            throw std::runtime_error("Division by zero");
        }
        if (Is_exact_zero(b.Get_imaginary())) {
            return Complex(Divide_parts(a.Get_real(), b.Get_real(), precision), Divide_parts(a.Get_imaginary(), b.Get_real(), precision));
        }
        // (a + bi) / (c + di) = ((ac + bd) + (bc - ad)i) / (c^2 + d^2)
        const Number size = Norm(b, precision);
        const Number ac = Multiply_parts(a.Get_real(), b.Get_real(), precision);
        const Number bd = Multiply_parts(a.Get_imaginary(), b.Get_imaginary(), precision);
        const Number bc = Multiply_parts(a.Get_imaginary(), b.Get_real(), precision);
        const Number ad = Multiply_parts(a.Get_real(), b.Get_imaginary(), precision);
        return Complex(Divide_parts(Add_parts(ac, bd, precision), size, precision),
                       Divide_parts(Subtract_parts(bc, ad, precision), size, precision));
    }

    Number Norm(const Complex& value, const dNumber::Precision& precision) {
        return Add_parts(Multiply_parts(value.Get_real(), value.Get_real(), precision),
                         Multiply_parts(value.Get_imaginary(), value.Get_imaginary(), precision), precision);
    }

    Complex Power(const Complex& value, std::int64_t exponent, const dNumber::Precision& precision) {
        if (exponent == 0) {
            return Complex(Number::From_int(1));
        }
        // The size of the exponent, also for the smallest int64
        std::uint64_t rest = exponent < 0 ? 0 - static_cast<std::uint64_t>(exponent) : static_cast<std::uint64_t>(exponent);
        Complex result(Number::From_int(1));
        Complex square = value;
        while (true) {
            if (rest % 2 == 1) {
                result = Multiply(result, square, precision);
            }
            rest /= 2;
            if (rest == 0) {
                break;
            }
            square = Multiply(square, square, precision);
        }
        return exponent < 0 ? Divide(Complex(Number::From_int(1)), result, precision) : result;
    }

    bool Equal(const Complex& a, const Complex& b) {
        return Compare(a.Get_real(), b.Get_real()) == 0 && Compare(a.Get_imaginary(), b.Get_imaginary()) == 0;
    }
}
