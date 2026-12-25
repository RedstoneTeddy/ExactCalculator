#include "complex_functions.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "basic_functions.hpp"
#include "decimal_tools.hpp"
#include "hyperbolic_functions.hpp"
#include "power_functions.hpp"
#include "trig_functions.hpp"
#include "trig_math.hpp"

// "Library-private" functions
namespace {
    using dNumber::Precision;
    using fn::Arguments;
    using fn::Call_context;
    using num::Complex;
    using num::Number;

    // The parts are calculated with this many more digits, so the rounding of the steps stays below the N + G digits
    constexpr std::int64_t EXTRA_DIGITS = 10;
    // More digits for a cancellation never go beyond this (a part of 10^-100000 is far below anything useful)
    constexpr std::int64_t MAX_MORE_DIGITS = 100'000;

    using Real_function = Number (*)(const Arguments& arguments, Call_context& context);

    // A context with more guard digits for the steps
    Call_context With_digits(const Call_context& context, std::int64_t more) {
        Precision precision = context.precision;
        precision.guard_digits += static_cast<std::int32_t>(std::clamp<std::int64_t>(more, 0, MAX_MORE_DIGITS));
        return Call_context{precision, context.random, context.cancel};
    }

    Number Real(Real_function function, const Number& x, Call_context& context) {
        return function(Arguments{x}, context);
    }

    Number Times(const Number& a, const Number& b, const Call_context& context) {
        return num::Multiply_parts(a, b, context.precision);
    }

    Number Over(const Number& a, const Number& b, const Call_context& context) {
        return num::Divide_parts(a, b, context.precision);
    }

    Number Twice(const Number& value, const Call_context& context) {
        return num::Add_parts(value, value, context.precision);
    }

    Number Half(const Number& value, const Call_context& context) {
        return Over(value, Number::From_int(2), context);
    }

    Number Half_pi(const Call_context& context) {
        const std::int64_t digits = context.precision.Working_digits() + 3;
        return fn::Rounded_result(fn::Divide_d(fn::Pi(digits, context.cancel), fn::Whole(2), digits), context.precision);
    }

    Number Pi_number(const Call_context& context) {
        return fn::Rounded_result(fn::Pi(context.precision.Working_digits() + 3, context.cancel), context.precision);
    }

    Complex I_times(const Complex& z) { // i (a + bi) = -b + ai
        return Complex(num::Negate(z.Get_imaginary()), z.Get_real());
    }

    Complex Minus_i_times(const Complex& z) { // -i (a + bi) = b - ai
        return Complex(z.Get_imaginary(), num::Negate(z.Get_real()));
    }

    Complex One() {
        return Complex(Number::From_int(1));
    }

    // About log10 |z|; very small for 0
    double Log10_size(const Complex& z) {
        double result = -1e300;
        for (const Number* part : {&z.Get_real(), &z.Get_imaginary()}) {
            if (!part->Is_zero()) {
                result = std::max(result, fn::Log10_abs(fn::To_decimal(*part, 20)));
            }
        }
        return result;
    }

    // A value of about 10^log10 that is calculated from values near 1 loses that many digits when it is small
    std::int64_t Digits_for_small(double log10) {
        if (log10 >= 0) {
            return 0;
        }
        return static_cast<std::int64_t>(std::min(std::ceil(-log10), static_cast<double>(MAX_MORE_DIGITS))) + 2;
    }

    // The parts rounded to N + G digits. A rounded result gets its reason for /why: "<what> is not a fraction, ..."
    Complex Finish_as(const Complex& z, Call_context& context, std::string_view what) {
        const Number real = fn::Round_to_precision(z.Get_real(), context.precision);
        const Number imaginary = fn::Round_to_precision(z.Get_imaginary(), context.precision);
        if (!real.Is_exact_value() || !imaginary.Is_exact_value()) {
            context.loss_reason = fn::Not_a_fraction_reason(what, context.precision);
        }
        return Complex(real, imaginary);
    }

    // The same for a function: "Sqrt of this number is not a fraction, ..."
    Complex Finish(const Complex& z, Call_context& context, std::string_view name) {
        return Finish_as(z, context, std::string(name) + " of this number");
    }

    // ---- The functions with the digits of "context", not rounded at the end ----

    Number Size(const Complex& z, Call_context& context) { // |z|, exact where it can be: |3 + 4i| = 5
        return Real(fn::Sqrt, num::Norm(z, context.precision), context);
    }

    // The root with a real part >= 0 (and for a negative real z: +i)
    Complex Sqrt_of(const Complex& z, Call_context& context) {
        if (z.Is_zero()) {
            return Complex();
        }
        const Number& a = z.Get_real();
        const Number& b = z.Get_imaginary();
        const Number w = Real(fn::Sqrt, Half(num::Add_parts(Size(z, context), num::Abs(a), context.precision), context), context);
        const Number two_w = Twice(w, context);
        if (a.Sign() >= 0) {
            return Complex(w, Over(b, two_w, context));
        }
        return Complex(Over(num::Abs(b), two_w, context), b.Sign() < 0 ? num::Negate(w) : w);
    }

    Complex Exp_of(const Complex& z, Call_context& context) {
        const Number size = Real(fn::Exp, z.Get_real(), context);
        return Complex(Times(size, Real(fn::Cos, z.Get_imaginary(), context), context),
                       Times(size, Real(fn::Sin, z.Get_imaginary(), context), context));
    }

    // Ln |z| + i Arg(z), Arg in (-Pi, Pi]
    Complex Ln_of(const Complex& z, Call_context& context) {
        if (z.Is_zero()) {
            throw fn::Argument_error(0, "Ln is not defined at 0");
        }
        // Close to 1 the logarithm is small, and the digits of a rounded a^2 + b^2 near 1 are lost in it
        std::int64_t more = 0;
        if (const Number norm = num::Norm(z, context.precision); !norm.Is_exact()) {
            const Number away = num::Subtract(norm, Number::From_int(1), context.precision);
            more = away.Is_zero() ? 0 : Digits_for_small(fn::Log10_abs(fn::To_decimal(away, 20)));
        }
        Call_context inner = With_digits(context, more);
        const Number norm = num::Norm(z, inner.precision);
        const Number real = Half(Real(fn::Ln, norm, inner), inner);
        return Complex(real, fn::Atan2(Arguments{z.Get_imaginary(), z.Get_real()}, context));
    }

    // Exp(exponent Ln(base)) for base != 0
    Complex Power_by_exp_ln(const Complex& base, const Complex& exponent, Call_context& context) {
        // |exponent Ln(base)| digits before the point are lost in Exp
        const double ln_size = std::fabs(Log10_size(base)) * 2.31 + 3.2;
        const double size = Log10_size(exponent) + std::log10(ln_size);
        Call_context inner = With_digits(context, size > 0 ? static_cast<std::int64_t>(std::ceil(size)) + 2 : 0);
        return Exp_of(num::Multiply(exponent, Ln_of(base, inner), inner.precision), inner);
    }

    Complex Sin_of(const Complex& z, Call_context& context) {
        const Number& a = z.Get_real();
        const Number& b = z.Get_imaginary();
        return Complex(Times(Real(fn::Sin, a, context), Real(fn::Cosh, b, context), context),
                       Times(Real(fn::Cos, a, context), Real(fn::Sinh, b, context), context));
    }

    Complex Cos_of(const Complex& z, Call_context& context) {
        const Number& a = z.Get_real();
        const Number& b = z.Get_imaginary();
        return Complex(Times(Real(fn::Cos, a, context), Real(fn::Cosh, b, context), context),
                       num::Negate(Times(Real(fn::Sin, a, context), Real(fn::Sinh, b, context), context)));
    }

    Complex Sinh_of(const Complex& z, Call_context& context) {
        const Number& a = z.Get_real();
        const Number& b = z.Get_imaginary();
        return Complex(Times(Real(fn::Sinh, a, context), Real(fn::Cos, b, context), context),
                       Times(Real(fn::Cosh, a, context), Real(fn::Sin, b, context), context));
    }

    Complex Cosh_of(const Complex& z, Call_context& context) {
        const Number& a = z.Get_real();
        const Number& b = z.Get_imaginary();
        return Complex(Times(Real(fn::Cosh, a, context), Real(fn::Cos, b, context), context),
                       Times(Real(fn::Sinh, a, context), Real(fn::Sin, b, context), context));
    }

    // Asinh(z) = Ln(z + Sqrt(z^2 + 1)). For Re(z) < 0 the two terms would cancel, so there -Asinh(-z).
    Complex Asinh_of(const Complex& z, Call_context& context) {
        const Number& a = z.Get_real();
        const Number& b = z.Get_imaginary();
        if (a.Is_zero()) {
            // i y: i Asin(y) for |y| <= 1, else on the branch cut
            if (num::Compare(num::Abs(b), Number::From_int(1)) <= 0) {
                return Complex(a, Real(fn::Asin, b, context));
            }
            const Number acosh = Real(fn::Acosh, num::Abs(b), context);
            return b.Sign() > 0 ? Complex(acosh, Half_pi(context)) : Complex(num::Negate(acosh), num::Negate(Half_pi(context)));
        }
        if (a.Sign() < 0) {
            return num::Negate(Asinh_of(num::Negate(z), context));
        }
        Call_context inner = With_digits(context, Digits_for_small(Log10_size(z)));
        const Complex root = Sqrt_of(num::Add(num::Multiply(z, z, inner.precision), One(), inner.precision), inner);
        return Ln_of(num::Add(z, root, inner.precision), inner);
    }

    Complex Asin_of(const Complex& z, Call_context& context) { // -i Asinh(i z)
        return Minus_i_times(Asinh_of(I_times(z), context));
    }

    Complex Acos_of(const Complex& z, Call_context& context) { // Pi/2 - Asin(z), with more digits near z = 1
        Call_context inner = With_digits(context, Digits_for_small(Log10_size(num::Subtract(One(), z, context.precision))));
        return num::Subtract(Complex(Half_pi(inner)), Asin_of(z, inner), inner.precision);
    }

    Complex Acosh_of(const Complex& z, Call_context& context) {
        const Number& a = z.Get_real();
        if (z.Get_imaginary().Is_zero()) { // A real a < 1 (a >= 1 is real anyway)
            if (num::Compare(a, Number::From_int(-1)) >= 0) {
                return Complex(Number(), Real(fn::Acos, a, context));
            }
            return Complex(Real(fn::Acosh, num::Negate(a), context), Pi_number(context));
        }
        // Ln(z + Sqrt(z + 1) Sqrt(z - 1)): these two roots do not cancel z (DLMF 4.37.21)
        Call_context inner = With_digits(context, Digits_for_small(Log10_size(num::Subtract(z, One(), context.precision))));
        const Complex product = num::Multiply(Sqrt_of(num::Add(z, One(), inner.precision), inner),
                                              Sqrt_of(num::Subtract(z, One(), inner.precision), inner), inner.precision);
        return Ln_of(num::Add(z, product, inner.precision), inner);
    }

    Complex Atanh_of(const Complex& z, Call_context& context) {
        const Number& a = z.Get_real();
        if (z.Get_imaginary().Is_zero()) { // A real |a| > 1: Atanh(1/a) + Pi/2 i
            if (num::Compare(num::Abs(a), Number::From_int(1)) <= 0) {
                return Complex(Real(fn::Atanh, a, context)); // Only from Atan(i y); +-1 is an error there
            }
            const Number inverse = Over(Number::From_int(1), a, context);
            return Complex(Real(fn::Atanh, inverse, context), Half_pi(context));
        }
        // Ln((1 + z) / (1 - z)) / 2
        Call_context inner = With_digits(context, Digits_for_small(Log10_size(z)));
        const Complex ratio = num::Divide(num::Add(One(), z, inner.precision), num::Subtract(One(), z, inner.precision), inner.precision);
        const Complex ln = Ln_of(ratio, inner);
        return Complex(Half(ln.Get_real(), inner), Half(ln.Get_imaginary(), inner));
    }

    // -i Atanh(i z), so on the cuts it follows Atanh: Atan(2i) = Pi/2 + 0.5493...i, Atan(-2i) = Pi/2 - 0.5493...i
    Complex Atan_of(const Complex& z, Call_context& context) {
        const Complex i(Number(), Number::From_int(1));
        if (num::Subtract(i, z, context.precision).Is_zero() || num::Add(i, z, context.precision).Is_zero()) {
            throw fn::Argument_error(0, "Atan is not defined at i and -i");
        }
        return Minus_i_times(Atanh_of(I_times(z), context));
    }

    // ---- The table: each with its own extra digits, rounded at the end ----

    // A function of one complex number, calculated with EXTRA_DIGITS more and rounded at the end
    Complex Run(Complex (*function)(const Complex&, Call_context&), const Complex& z, Call_context& context, std::string_view name) {
        Call_context inner = With_digits(context, EXTRA_DIGITS);
        return Finish(function(z, inner), context, name);
    }

    Complex Sqrt_complex(const fn::Complex_arguments& arguments, Call_context& context) {
        return Run(Sqrt_of, arguments[0], context, "Sqrt");
    }

    // Tan(a + bi) = (Sin 2a + i Sinh 2b) / (Cos 2a + Cosh 2b), and Tanh the same way: no cancellation for b != 0
    Complex Tan_of(const Complex& z, Call_context& context, bool hyperbolic) {
        const Number two_a = Twice(z.Get_real(), context);
        const Number two_b = Twice(z.Get_imaginary(), context);
        if (!hyperbolic) {
            const Number below = num::Add_parts(Real(fn::Cos, two_a, context), Real(fn::Cosh, two_b, context), context.precision);
            return Complex(Over(Real(fn::Sin, two_a, context), below, context), Over(Real(fn::Sinh, two_b, context), below, context));
        }
        const Number below = num::Add_parts(Real(fn::Cosh, two_a, context), Real(fn::Cos, two_b, context), context.precision);
        return Complex(Over(Real(fn::Sinh, two_a, context), below, context), Over(Real(fn::Sin, two_b, context), below, context));
    }

    Complex Tan_complex(const fn::Complex_arguments& arguments, Call_context& context) {
        Call_context inner = With_digits(context, EXTRA_DIGITS);
        return Finish(Tan_of(arguments[0], inner, false), context, "Tan");
    }

    Complex Tanh_complex(const fn::Complex_arguments& arguments, Call_context& context) {
        Call_context inner = With_digits(context, EXTRA_DIGITS);
        return Finish(Tan_of(arguments[0], inner, true), context, "Tanh");
    }

    // Cot(a + bi) = (Sin 2a - i Sinh 2b) / (Cosh 2b - Cos 2a). Near 0 both are small: more digits there.
    Complex Cot_complex(const fn::Complex_arguments& arguments, Call_context& context) {
        const Complex& z = arguments[0];
        Call_context inner = With_digits(context, EXTRA_DIGITS + 2 * Digits_for_small(Log10_size(z)));
        const Number two_a = Twice(z.Get_real(), inner);
        const Number two_b = Twice(z.Get_imaginary(), inner);
        const Number below = num::Subtract_parts(Real(fn::Cosh, two_b, inner), Real(fn::Cos, two_a, inner), inner.precision);
        return Finish(Complex(Over(Real(fn::Sin, two_a, inner), below, inner), num::Negate(Over(Real(fn::Sinh, two_b, inner), below, inner))),
                      context, "Cot");
    }

    // 1 / f(z)
    Complex Inverse_of(Complex (*function)(const Complex&, Call_context&), const Complex& z, Call_context& context, std::string_view name) {
        Call_context inner = With_digits(context, EXTRA_DIGITS);
        return Finish(num::Divide(One(), function(z, inner), inner.precision), context, name);
    }

    // Log(b, z) = Ln(z) / Ln(b)
    Complex Log_complex(const fn::Complex_arguments& arguments, Call_context& context) {
        const Complex& base = arguments[0];
        if (base.Is_zero() || num::Equal(base, One())) {
            throw fn::Argument_error(0, "Log needs a base that is not 0 or 1");
        }
        if (arguments[1].Is_zero()) {
            throw fn::Argument_error(1, "Log is not defined at 0");
        }
        Call_context inner = With_digits(context, EXTRA_DIGITS);
        return Finish(num::Divide(Ln_of(arguments[1], inner), Ln_of(base, inner), inner.precision), context, "Log");
    }

    Complex Abs_complex(const fn::Complex_arguments& arguments, Call_context& context) {
        Call_context inner = With_digits(context, EXTRA_DIGITS);
        return Finish(Complex(Size(arguments[0], inner)), context, "Abs");
    }

    Complex Sign_complex(const fn::Complex_arguments& arguments, Call_context& context) { // z / |z|
        if (arguments[0].Is_zero()) {
            return Complex();
        }
        Call_context inner = With_digits(context, EXTRA_DIGITS);
        return Finish(num::Divide(arguments[0], Complex(Size(arguments[0], inner)), inner.precision), context, "Sign");
    }

    Complex Arg_complex(const fn::Complex_arguments& arguments, Call_context& context) {
        return Complex(fn::Atan2(Arguments{arguments[0].Get_imaginary(), arguments[0].Get_real()}, context));
    }

    Complex Re_complex(const fn::Complex_arguments& arguments, Call_context&) {
        return Complex(arguments[0].Get_real());
    }

    Complex Im_complex(const fn::Complex_arguments& arguments, Call_context&) {
        return Complex(arguments[0].Get_imaginary());
    }

    Complex Conj_complex(const fn::Complex_arguments& arguments, Call_context&) {
        return num::Conjugate(arguments[0]);
    }

    // Root(n, z) = z^(1/n), n a whole number
    Complex Root_complex(const fn::Complex_arguments& arguments, Call_context& context) {
        if (!arguments[0].Is_real() || !arguments[0].Get_real().Is_integer() || arguments[0].Get_real().Is_zero()) {
            throw fn::Argument_error(0, "Root needs a whole number n other than 0 here");
        }
        const Number& n = arguments[0].Get_real();
        if (num::Compare(n, Number::From_int(2)) == 0) {
            return Sqrt_complex({arguments[1]}, context);
        }
        return fn::Complex_power(arguments[1], Complex(num::Divide(Number::From_int(1), n, context.precision)), context);
    }

    Complex Cbrt_complex(const fn::Complex_arguments& arguments, Call_context& context) {
        const Number third = Number::From_fraction(num::Make_fraction(num::BigInt(1), num::BigInt(3)), context.precision);
        return fn::Complex_power(arguments[0], Complex(third), context);
    }

    // ---- When real numbers need the complex version (with complex results on) ----

    bool Is_negative(const Arguments& arguments) {
        return arguments[0].Sign() < 0;
    }

    bool Is_beyond_one(const Arguments& arguments) {
        return num::Compare(num::Abs(arguments[0]), Number::From_int(1)) > 0;
    }

    bool Is_below_one(const Arguments& arguments) {
        return num::Compare(arguments[0], Number::From_int(1)) < 0;
    }

    bool Log_needs_complex(const Arguments& arguments) {
        return arguments[0].Sign() < 0 || arguments[1].Sign() < 0;
    }

    bool Root_needs_complex(const Arguments& arguments) {
        const Number& n = arguments[0];
        if (arguments[1].Sign() >= 0 || !n.Is_integer()) {
            return false;
        }
        const num::Number half = num::Divide(n, Number::From_int(2), dNumber::Precision{});
        return half.Is_integer(); // An even n: no real root of a negative number
    }

    using fn::Complex_arguments;

    const std::array<fn::Complex_version, 27> COMPLEX_VERSIONS = {{
        {"Sqrt", Sqrt_complex, Is_negative},
        {"Root", Root_complex, Root_needs_complex},
        {"Cbrt", Cbrt_complex, nullptr},
        {"Exp", [](const Complex_arguments& z, Call_context& c) { return Run(Exp_of, z[0], c, "Exp"); }, nullptr},
        {"Ln", [](const Complex_arguments& z, Call_context& c) { return Run(Ln_of, z[0], c, "Ln"); }, Is_negative},
        {"Log", Log_complex, Log_needs_complex},
        {"Sin", [](const Complex_arguments& z, Call_context& c) { return Run(Sin_of, z[0], c, "Sin"); }, nullptr},
        {"Cos", [](const Complex_arguments& z, Call_context& c) { return Run(Cos_of, z[0], c, "Cos"); }, nullptr},
        {"Tan", Tan_complex, nullptr},
        {"Sec", [](const Complex_arguments& z, Call_context& c) { return Inverse_of(Cos_of, z[0], c, "Sec"); }, nullptr},
        {"Csc", [](const Complex_arguments& z, Call_context& c) { return Inverse_of(Sin_of, z[0], c, "Csc"); }, nullptr},
        {"Cot", Cot_complex, nullptr},
        {"Asin", [](const Complex_arguments& z, Call_context& c) { return Run(Asin_of, z[0], c, "Asin"); }, Is_beyond_one},
        {"Acos", [](const Complex_arguments& z, Call_context& c) { return Run(Acos_of, z[0], c, "Acos"); }, Is_beyond_one},
        {"Atan", [](const Complex_arguments& z, Call_context& c) { return Run(Atan_of, z[0], c, "Atan"); }, nullptr},
        {"Sinh", [](const Complex_arguments& z, Call_context& c) { return Run(Sinh_of, z[0], c, "Sinh"); }, nullptr},
        {"Cosh", [](const Complex_arguments& z, Call_context& c) { return Run(Cosh_of, z[0], c, "Cosh"); }, nullptr},
        {"Tanh", Tanh_complex, nullptr},
        {"Asinh", [](const Complex_arguments& z, Call_context& c) { return Run(Asinh_of, z[0], c, "Asinh"); }, nullptr},
        {"Acosh", [](const Complex_arguments& z, Call_context& c) { return Run(Acosh_of, z[0], c, "Acosh"); }, Is_below_one},
        {"Atanh", [](const Complex_arguments& z, Call_context& c) { return Run(Atanh_of, z[0], c, "Atanh"); }, Is_beyond_one},
        {"Abs", Abs_complex, nullptr},
        {"Sign", Sign_complex, nullptr},
        {"Arg", Arg_complex, nullptr},
        {"Re", Re_complex, nullptr},
        {"Im", Im_complex, nullptr},
        {"Conj", Conj_complex, nullptr},
    }};
}

namespace fn {

    const Complex_version* Find_complex_version(std::string_view builtin_name) {
        const auto found = std::ranges::find(COMPLEX_VERSIONS, builtin_name, &Complex_version::name);
        return found == COMPLEX_VERSIONS.end() ? nullptr : &*found;
    }

    num::Complex Complex_power(const num::Complex& base, const num::Complex& exponent, Call_context& context) {
        const bool exact = base.Is_exact() && exponent.Is_exact();
        // A whole exponent: multiply (exact for exact bases)
        constexpr double MAX_MULTIPLIED = 1e6;
        if (exponent.Is_real() && exponent.Get_real().Is_integer() && std::fabs(exponent.Get_real().To_double()) <= MAX_MULTIPLIED) {
            const std::int64_t n = To_small_integer(Arguments{exponent.Get_real()}, 0, "^", -1'000'000, 1'000'000, context.precision);
            const Precision steps = Loop_precision(context.precision, static_cast<std::uint64_t>(n < 0 ? -n : n));
            Complex result = Finish_as(num::Power(base, n, steps), context, "This power");
            if (!exact) {
                result = Complex(With_exact(result.Get_real(), false, context.precision), With_exact(result.Get_imaginary(), false, context.precision));
            }
            return result;
        }
        if (base.Is_zero()) {
            if (exponent.Get_real().Sign() > 0) {
                return Complex(With_exact(Number(), exact, context.precision));
            }
            throw std::runtime_error("0 to this power has no value: the exponent needs a real part > 0");
        }
        const Number half = Number::From_fraction(num::Make_fraction(num::BigInt(1), num::BigInt(2)), context.precision);
        if (exponent.Is_real() && exponent.Get_real().Is_exact() && num::Compare(exponent.Get_real(), half) == 0) {
            return Sqrt_complex({base}, context);
        }
        Call_context inner = With_digits(context, EXTRA_DIGITS);
        return Finish_as(Power_by_exp_ln(base, exponent, inner), context, "This power");
    }

    bool Power_needs_complex(const num::Number& base, const num::Number& exponent) {
        return base.Sign() < 0 && !exponent.Is_integer();
    }

    num::Number Re(const Arguments& arguments, Call_context&) {
        return arguments[0];
    }

    num::Number Im(const Arguments& arguments, Call_context& context) {
        return With_exact(Number(), arguments[0].Is_exact(), context.precision);
    }

    num::Number Conj(const Arguments& arguments, Call_context&) {
        return arguments[0];
    }

    num::Number Arg(const Arguments& arguments, Call_context& context) {
        return Atan2(Arguments{Number(), arguments[0]}, context);
    }
}
