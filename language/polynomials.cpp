#include "polynomials.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "../functions/decimal_tools.hpp"
#include "../functions/function_tools.hpp"
#include "../functions/number_theory.hpp"
#include "../number/cancel.hpp"
#include "../number/exact_form.hpp"

// "Library-private" functions
namespace {
    using num::BigInt;
    using num::Complex;
    using num::Fraction;
    using num::Number;

    // A root that is a fraction has a denominator below 10^this (at most), like the exact zeros of Solve
    constexpr std::int64_t MAX_DENOMINATOR_DIGITS = 50;
    // Rounds of Aberth's method with all digits. It converges with the third power, so a few are enough; a root that
    // counts several times (only with rounded coefficients) converges slowly and stops here.
    constexpr int MAX_ROUNDS = 200;
    constexpr int MAX_DOUBLE_ROUNDS = 500;
    constexpr std::int32_t MORE_GUARD_DIGITS = 20;

    // ---- Exact complex numbers: two fractions ----

    struct Exact {
        Fraction re;
        Fraction im;
    };

    bool Is_zero_fraction(const Fraction& value) {
        return value.numerator.Is_zero();
    }

    // + - * / of exact complex numbers, for the templates below
    struct Exact_field {
        static Exact Add(const Exact& a, const Exact& b) {
            return {num::Add(a.re, b.re), num::Add(a.im, b.im)};
        }
        static Exact Subtract(const Exact& a, const Exact& b) {
            return {num::Subtract(a.re, b.re), num::Subtract(a.im, b.im)};
        }
        static Exact Multiply(const Exact& a, const Exact& b) {
            if (Is_zero_fraction(a.im) && Is_zero_fraction(b.im)) {
                return {num::Multiply(a.re, b.re), Fraction{}};
            }
            return {num::Subtract(num::Multiply(a.re, b.re), num::Multiply(a.im, b.im)),
                    num::Add(num::Multiply(a.re, b.im), num::Multiply(a.im, b.re))};
        }
        static Exact Divide(const Exact& a, const Exact& b) {
            if (Is_zero_fraction(b.im)) {
                return {num::Divide(a.re, b.re), num::Divide(a.im, b.re)};
            }
            const Fraction norm = num::Add(num::Multiply(b.re, b.re), num::Multiply(b.im, b.im));
            return {num::Divide(num::Add(num::Multiply(a.re, b.re), num::Multiply(a.im, b.im)), norm),
                    num::Divide(num::Subtract(num::Multiply(a.im, b.re), num::Multiply(a.re, b.im)), norm)};
        }
        static Exact Whole(std::int64_t value) {
            return {num::Make_fraction(BigInt(value)), Fraction{}};
        }
        static bool Is_zero(const Exact& value) {
            return Is_zero_fraction(value.re) && Is_zero_fraction(value.im);
        }
    };

    // The same with rounded complex numbers
    struct Rounded_field {
        dNumber::Precision precision;

        Complex Add(const Complex& a, const Complex& b) const {
            return num::Add(a, b, this->precision);
        }
        Complex Subtract(const Complex& a, const Complex& b) const {
            return num::Subtract(a, b, this->precision);
        }
        Complex Multiply(const Complex& a, const Complex& b) const {
            return num::Multiply(a, b, this->precision);
        }
        Complex Divide(const Complex& a, const Complex& b) const {
            return num::Divide(a, b, this->precision);
        }
        static Complex Whole(std::int64_t value) {
            return Complex(Number::From_int(value));
        }
        static bool Is_zero(const Complex& value) {
            return value.Is_zero();
        }
    };

    dNumber::Precision With_more_guard_digits(dNumber::Precision precision, std::int64_t more) {
        precision.guard_digits = static_cast<std::int32_t>(precision.guard_digits + more);
        return precision;
    }

    // The exact fraction of a number, if it is exact (and not too long)
    std::optional<Fraction> Exact_fraction(const Number& value, std::int64_t digits) {
        if (!value.Is_exact()) {
            return std::nullopt;
        }
        if (value.Is_fraction()) {
            return value.Get_fraction();
        }
        try {
            return num::Decimal_to_fraction(value.Get_decimal(), 4 * digits + 1000);
        } catch (const std::runtime_error&) {
            return std::nullopt;
        }
    }

    std::optional<Exact> Exact_complex(const Complex& value, std::int64_t digits) {
        const std::optional<Fraction> re = Exact_fraction(value.Get_real(), digits);
        const std::optional<Fraction> im = Exact_fraction(value.Get_imaginary(), digits);
        if (!re || !im) {
            return std::nullopt;
        }
        return Exact{*re, *im};
    }

    // An exact number keeps every digit: the fraction is never rounded to a decimal here
    Complex To_complex(const Exact& value) {
        const dNumber::Precision all_digits{std::numeric_limits<std::int32_t>::max() / 4, 0};
        return Complex(Number::From_fraction(value.re, all_digits), Number::From_fraction(value.im, all_digits));
    }

    // ---- Polynomials: the coefficients, the lowest power first ----

    // The polynomial through (j, values[j]), j = 0 to d: Newton's divided differences, then the powers of x
    template <typename Field, typename T>
    std::vector<T> Interpolate(const Field& field, std::vector<T> c, const std::atomic<bool>* cancel) {
        const std::size_t degree = c.size() - 1;
        for (std::size_t k = 1; k <= degree; k++) {
            num::Check_cancel(cancel);
            for (std::size_t j = degree; j >= k; j--) {
                c[j] = field.Divide(field.Subtract(c[j], c[j - 1]), field.Whole(static_cast<std::int64_t>(k)));
            }
        }
        // c0 + c1 x + c2 x (x - 1) + ...: from the inside out, p = p (x - k) + c_k
        std::vector<T> p{c[degree]};
        for (std::size_t k = degree; k-- > 0;) {
            num::Check_cancel(cancel);
            std::vector<T> next(p.size() + 1, field.Whole(0));
            for (std::size_t i = 0; i < p.size(); i++) {
                next[i + 1] = field.Add(next[i + 1], p[i]);
                next[i] = field.Subtract(next[i], field.Multiply(field.Whole(static_cast<std::int64_t>(k)), p[i]));
            }
            next[0] = field.Add(next[0], c[k]);
            p = std::move(next);
        }
        return p;
    }

    template <typename Field, typename T>
    T Value_at(const Field& field, const std::vector<T>& p, const T& x) {
        T value = p.back();
        for (std::size_t i = p.size() - 1; i-- > 0;) {
            value = field.Add(field.Multiply(value, x), p[i]);
        }
        return value;
    }

    using Exact_polynomial = std::vector<Exact>;

    void Trim(Exact_polynomial& p) {
        while (p.size() > 1 && Exact_field::Is_zero(p.back())) {
            p.pop_back();
        }
    }

    std::size_t Degree(const Exact_polynomial& p) {
        return p.size() - 1;
    }

    bool Is_zero_polynomial(const Exact_polynomial& p) {
        return p.size() == 1 && Exact_field::Is_zero(p[0]);
    }

    Exact_polynomial Derivative(const Exact_polynomial& p) {
        if (p.size() == 1) {
            return {Exact{}};
        }
        Exact_polynomial result;
        for (std::size_t i = 1; i < p.size(); i++) {
            result.push_back(Exact_field::Multiply(Exact_field::Whole(static_cast<std::int64_t>(i)), p[i]));
        }
        Trim(result);
        return result;
    }

    Exact_polynomial Subtract(Exact_polynomial a, const Exact_polynomial& b) {
        a.resize(std::max(a.size(), b.size()), Exact{});
        for (std::size_t i = 0; i < b.size(); i++) {
            a[i] = Exact_field::Subtract(a[i], b[i]);
        }
        Trim(a);
        return a;
    }

    // a = quotient * b + remainder, with b not 0
    struct Division {
        Exact_polynomial quotient;
        Exact_polynomial remainder;
    };

    Division Divide(Exact_polynomial a, const Exact_polynomial& b, const std::atomic<bool>* cancel) {
        const std::size_t b_degree = Degree(b);
        if (a.size() < b.size()) {
            return {{Exact{}}, a};
        }
        Exact_polynomial quotient(a.size() - b_degree, Exact{});
        for (std::size_t k = quotient.size(); k-- > 0;) {
            num::Check_cancel(cancel);
            const Exact factor = Exact_field::Divide(a[k + b_degree], b[b_degree]);
            quotient[k] = factor;
            for (std::size_t j = 0; j <= b_degree; j++) {
                a[k + j] = Exact_field::Subtract(a[k + j], Exact_field::Multiply(factor, b[j]));
            }
        }
        a.resize(std::max<std::size_t>(b_degree, 1));
        Trim(a);
        Trim(quotient);
        return {quotient, a};
    }

    Exact_polynomial Monic(Exact_polynomial p) {
        const Exact top = p.back();
        for (Exact& coefficient : p) {
            coefficient = Exact_field::Divide(coefficient, top);
        }
        return p;
    }

    // The greatest common divisor, with the highest coefficient 1 (Euclid's algorithm)
    Exact_polynomial Gcd(Exact_polynomial a, Exact_polynomial b, const std::atomic<bool>* cancel) {
        while (!Is_zero_polynomial(b)) {
            Exact_polynomial rest = Divide(std::move(a), b, cancel).remainder;
            a = std::move(b);
            b = Is_zero_polynomial(rest) ? std::move(rest) : Monic(std::move(rest));
        }
        return Monic(a);
    }

    // f = a1 * a2^2 * a3^3 * ... with a_i without double roots (Yun's algorithm). The parts of degree 0 are left out.
    std::vector<std::pair<Exact_polynomial, int>> Squarefree_parts(const Exact_polynomial& f, const std::atomic<bool>* cancel) {
        std::vector<std::pair<Exact_polynomial, int>> parts;
        const Exact_polynomial slope = Derivative(f);
        const Exact_polynomial common = Gcd(f, slope, cancel);
        Exact_polynomial b = Divide(f, common, cancel).quotient;
        Exact_polynomial c = Divide(slope, common, cancel).quotient;
        Exact_polynomial d = Subtract(c, Derivative(b));
        for (int count = 1; Degree(b) > 0; count++) {
            num::Check_cancel(cancel);
            const Exact_polynomial a = Gcd(b, d, cancel);
            const Exact_polynomial next_b = Divide(b, a, cancel).quotient;
            c = Divide(d, a, cancel).quotient;
            d = Subtract(c, Derivative(next_b));
            if (Degree(a) > 0) {
                parts.emplace_back(a, count);
            }
            b = next_b;
        }
        return parts;
    }

    // ---- Finding the roots ----

    constexpr std::int64_t ZERO_MAGNITUDE = std::numeric_limits<std::int64_t>::min() / 4;

    // About the power of 10 of the number (its first digit)
    std::int64_t Magnitude(const Number& value) {
        return value.Is_zero() ? ZERO_MAGNITUDE : num::Top_digit_position(fn::To_decimal(value, 20));
    }

    std::int64_t Magnitude(const Complex& value) {
        return std::max(Magnitude(value.Get_real()), Magnitude(value.Get_imaginary()));
    }

    using Double_complex = std::complex<double>;

    bool Is_finite(const Double_complex& value) {
        return std::isfinite(value.real()) && std::isfinite(value.imag());
    }

    // Aberth's method moves every root guess z_k by w = p / (p' - p * sum of 1 / (z_k - z_j)), so the guesses push
    // each other apart and all roots are found at once. First with doubles, for the start guesses.
    std::vector<Double_complex> Start_guesses(const std::vector<Double_complex>& c, const std::atomic<bool>* cancel) {
        const std::size_t degree = c.size() - 1;
        // Every root is at most this far from 0 (Fujiwara's bound, without the factor 2 for the last coefficient)
        double bound = 0.0;
        for (std::size_t i = 1; i <= degree; i++) {
            bound = std::max(bound, std::pow(std::abs(c[degree - i] / c[degree]), 1.0 / static_cast<double>(i)));
        }
        bound *= 2.0;
        if (!std::isfinite(bound) || bound <= 0.0) {
            bound = 1.0;
        }
        std::vector<Double_complex> z(degree);
        for (std::size_t k = 0; k < degree; k++) {
            // A little off the axes, so the guesses of a real polynomial do not stay real
            z[k] = std::polar(bound, 2.0 * std::numbers::pi * static_cast<double>(k) / static_cast<double>(degree) + 0.4);
        }
        for (int round = 0; round < MAX_DOUBLE_ROUNDS; round++) {
            num::Check_cancel(cancel);
            bool moved = false;
            for (std::size_t k = 0; k < degree; k++) {
                Double_complex p = c[degree];
                Double_complex slope = 0.0;
                for (std::size_t i = degree; i-- > 0;) {
                    slope = slope * z[k] + p;
                    p = p * z[k] + c[i];
                }
                Double_complex sum = 0.0;
                for (std::size_t j = 0; j < degree; j++) {
                    if (j != k) {
                        sum += 1.0 / (z[k] - z[j]);
                    }
                }
                const Double_complex w = p / (slope - p * sum);
                if (!Is_finite(w) || !Is_finite(z[k] - w)) {
                    continue;
                }
                z[k] -= w;
                if (std::abs(w) > 1e-14 * std::abs(z[k])) {
                    moved = true;
                }
            }
            if (!moved) {
                break;
            }
        }
        return z;
    }

    // Then with all digits. Returns the roots of a polynomial with different roots (or rounded coefficients).
    std::vector<Complex> Aberth(const std::vector<Complex>& c, const dNumber::Precision& precision, const std::atomic<bool>* cancel) {
        const std::size_t degree = c.size() - 1;
        std::vector<Double_complex> c_double;
        for (const Complex& coefficient : c) {
            c_double.emplace_back(coefficient.Get_real().To_double(), coefficient.Get_imaginary().To_double());
            if (!Is_finite(c_double.back())) {
                throw std::runtime_error("The numbers of this polynomial are too big for Roots");
            }
        }
        if (c_double.back() == 0.0) {
            throw std::runtime_error("The numbers of this polynomial are too small for Roots");
        }
        const Rounded_field field{precision};
        std::vector<Complex> z;
        for (const Double_complex& guess : Start_guesses(c_double, cancel)) {
            const Double_complex start = Is_finite(guess) ? guess : Double_complex(1.0, 0.5);
            z.emplace_back(Number::From_decimal(fn::From_double(start.real()), false), Number::From_decimal(fn::From_double(start.imag()), false));
        }
        const std::int64_t digits = precision.Working_digits();
        std::vector<bool> done(degree, false);
        for (int round = 0; round < MAX_ROUNDS; round++) {
            bool all_done = true;
            for (std::size_t k = 0; k < degree; k++) {
                num::Check_cancel(cancel);
                if (done[k]) {
                    continue;
                }
                Complex p = c[degree];
                Complex slope;
                for (std::size_t i = degree; i-- > 0;) {
                    slope = field.Add(field.Multiply(slope, z[k]), p);
                    p = field.Add(field.Multiply(p, z[k]), c[i]);
                }
                if (p.Is_zero()) {
                    done[k] = true;
                    continue;
                }
                Complex sum;
                bool same_place = false;
                for (std::size_t j = 0; j < degree; j++) {
                    if (j == k) {
                        continue;
                    }
                    const Complex difference = field.Subtract(z[k], z[j]);
                    if (difference.Is_zero()) {
                        same_place = true;
                        break;
                    }
                    sum = field.Add(sum, field.Divide(Complex(Number::From_int(1)), difference));
                }
                const Complex denominator = field.Subtract(slope, field.Multiply(p, sum));
                all_done = false;
                if (same_place || denominator.Is_zero()) {
                    // Push it a little, then try again
                    const Complex nudge(Number::From_fraction(num::Make_fraction(BigInt(1), BigInt(1000)), precision, false),
                                        Number::From_fraction(num::Make_fraction(BigInt(1), BigInt(700)), precision, false));
                    z[k] = field.Add(z[k], field.Multiply(nudge, z[k].Is_zero() ? Complex(Number::From_int(1)) : z[k]));
                    continue;
                }
                const Complex w = field.Divide(p, denominator);
                z[k] = field.Subtract(z[k], w);
                const std::int64_t size = std::max<std::int64_t>(Magnitude(z[k]), Magnitude(w) - digits);
                if (Magnitude(w) < size - digits - 2) {
                    done[k] = true;
                }
            }
            if (all_done) {
                break;
            }
        }
        return z;
    }

    // A simple fraction (or two, for a + bi) close to the root that makes p exactly 0
    std::optional<Exact> Exact_root(const Exact_polynomial& p, const Complex& root, const dNumber::Precision& precision) {
        const std::int64_t digits = std::clamp<std::int64_t>(precision.Working_digits() / 2 - 5, 1, MAX_DENOMINATOR_DIGITS);
        const BigInt limit = BigInt::Power_of_ten(static_cast<std::uint64_t>(digits));
        try {
            const auto guess = [&](const Number& part) {
                if (part.Is_zero()) {
                    return Fraction{};
                }
                const Fraction close = num::Decimal_to_fraction(fn::To_decimal(part, precision.Working_digits()),
                                                                4 * precision.Working_digits() + 1000);
                return fn::Best_fraction(close, limit);
            };
            const Exact candidate{guess(root.Get_real()), guess(root.Get_imaginary())};
            if (Exact_field::Is_zero(Value_at(Exact_field{}, p, candidate))) {
                return candidate;
            }
        } catch (const std::runtime_error&) {
            // Too far from any fraction
        }
        return std::nullopt;
    }

    // A real polynomial: an imaginary part that is this much smaller than the root is 0
    void Make_real(std::vector<Complex>& roots, const dNumber::Precision& precision) {
        for (Complex& root : roots) {
            if (Magnitude(root.Get_imaginary()) < Magnitude(root) - precision.Working_digits() / 2) {
                root = Complex(root.Get_real());
            }
        }
    }

    // The roots of a x^2 + b x + c with real fractions, exact with a square root: (-b ± Sqrt(b^2 - 4ac)) / (2a).
    // Nothing for complex coefficients, or when the root is too big for an exact form (docs/PLAN.md, section 4.5).
    std::optional<std::vector<Complex>> Quadratic_roots(const Exact_polynomial& p, const dNumber::Precision& precision) {
        if (Degree(p) != 2 || !std::ranges::all_of(p, [](const Exact& c) { return Is_zero_fraction(c.im); })) {
            return std::nullopt;
        }
        const Fraction& a = p[2].re;
        const Fraction& b = p[1].re;
        const Fraction& c = p[0].re;
        const Fraction discriminant = num::Subtract(num::Multiply(b, b), num::Multiply(num::Make_fraction(BigInt(4)), num::Multiply(a, c)));
        const Fraction two_a = num::Multiply(num::Make_fraction(BigInt(2)), a);
        const bool negative = discriminant.numerator.Sign() < 0;
        const std::optional<num::Exact_form> root = num::Root(num::Exact_form::From_fraction(negative ? num::Negate(discriminant) : discriminant), 2);
        if (!root) {
            return std::nullopt;
        }
        // ± Sqrt(|D|) / |2a|: the sign of 2a only swaps the two roots
        const Fraction size = two_a.numerator.Sign() < 0 ? num::Negate(two_a) : two_a;
        const std::optional<num::Exact_form> half = num::Multiply(*root, num::Exact_form::From_fraction(num::Divide(num::Make_fraction(BigInt(1)), size)));
        if (!half) {
            return std::nullopt;
        }
        const Number middle = Number::From_fraction(num::Divide(num::Negate(b), two_a), precision);
        const Number distance = Number::From_exact_form(*half, precision);
        if (negative) {
            return std::vector<Complex>{Complex(middle, num::Negate(distance)), Complex(middle, distance)};
        }
        return std::vector<Complex>{Complex(num::Subtract(middle, distance, precision)), Complex(num::Add(middle, distance, precision))};
    }

    // The roots of an exact polynomial without double roots
    std::vector<Complex> Roots_of_part(const Exact_polynomial& part, bool real, const dNumber::Precision& precision,
                                       const std::atomic<bool>* cancel) {
        if (Degree(part) == 1) {
            const Exact root = Exact_field::Divide(Exact_field::Subtract(Exact{}, part[0]), part[1]);
            return {Complex(Number::From_fraction(root.re, precision), Number::From_fraction(root.im, precision))};
        }
        if (std::optional<std::vector<Complex>> roots = Quadratic_roots(part, precision)) {
            return *roots;
        }
        const dNumber::Precision work = With_more_guard_digits(precision, MORE_GUARD_DIGITS);
        std::vector<Complex> c;
        for (const Exact& coefficient : part) {
            c.emplace_back(Number::From_fraction(coefficient.re, work), Number::From_fraction(coefficient.im, work));
        }
        std::vector<Complex> roots = Aberth(c, work, cancel);
        if (real) {
            Make_real(roots, work);
        }
        // The fraction roots, and what is left after dividing them out
        std::vector<Complex> exact_roots;
        std::vector<std::size_t> others;
        Exact_polynomial rest = part;
        for (std::size_t k = 0; k < roots.size(); k++) {
            if (const std::optional<Exact> exact = Exact_root(part, roots[k], precision)) {
                exact_roots.emplace_back(Number::From_fraction(exact->re, precision), Number::From_fraction(exact->im, precision));
                rest = Divide(rest, {Exact_field::Subtract(Exact{}, *exact), Exact_field::Whole(1)}, cancel).quotient;
            } else {
                others.push_back(k);
            }
        }
        // Two roots left: they may have an exact square root, x^3 - 2x = x (x^2 - 2)
        if (others.size() == 2) {
            if (std::optional<std::vector<Complex>> pair = Quadratic_roots(rest, precision)) {
                exact_roots.insert(exact_roots.end(), pair->begin(), pair->end());
                return exact_roots;
            }
        }
        for (const std::size_t k : others) {
            exact_roots.emplace_back(fn::Round_to_precision(roots[k].Get_real().Not_exact(), precision),
                                     fn::Round_to_precision(roots[k].Get_imaginary().Not_exact(), precision));
        }
        return exact_roots;
    }

    // Real roots first, from small to big, then the others by real part and imaginary part
    bool Comes_before(const Complex& a, const Complex& b) {
        const bool a_real = a.Get_imaginary().Is_zero();
        const bool b_real = b.Get_imaginary().Is_zero();
        if (a_real != b_real) {
            return a_real;
        }
        if (const int order = num::Compare(a.Get_real(), b.Get_real()); order != 0) {
            return order < 0;
        }
        return num::Compare(a.Get_imaginary(), b.Get_imaginary()) < 0;
    }
}

namespace lang {

    std::vector<num::Complex> Polynomial_from_values(const std::vector<num::Complex>& values, const dNumber::Precision& precision,
                                                     const std::atomic<bool>* cancel) {
        if (values.empty()) {
            return {};
        }
        std::vector<Exact> exact;
        for (const Complex& value : values) {
            const std::optional<Exact> part = Exact_complex(value, precision.Working_digits());
            if (!part) {
                break;
            }
            exact.push_back(*part);
        }
        std::vector<Complex> coefficients;
        if (exact.size() == values.size()) {
            for (const Exact& coefficient : Interpolate(Exact_field{}, exact, cancel)) {
                coefficients.push_back(To_complex(coefficient));
            }
            return coefficients;
        }
        // Rounded values: the differences lose digits, so they get more (about 2 per degree)
        const auto degree = static_cast<std::int64_t>(values.size());
        const Rounded_field field{With_more_guard_digits(precision, 2 * degree + 10)};
        for (const Complex& coefficient : Interpolate(field, values, cancel)) {
            coefficients.emplace_back(fn::Round_to_precision(coefficient.Get_real(), precision),
                                      fn::Round_to_precision(coefficient.Get_imaginary(), precision));
        }
        return coefficients;
    }

    std::vector<num::Complex> Polynomial_roots(const std::vector<num::Complex>& coefficients, const dNumber::Precision& precision,
                                               const std::atomic<bool>* cancel) {
        std::vector<Complex> c = coefficients;
        while (c.size() > 1 && c.back().Is_zero()) {
            c.pop_back();
        }
        if (c.empty() || (c.size() == 1 && c[0].Is_zero())) {
            throw std::runtime_error("Every number is a root of 0");
        }
        if (c.size() - 1 > static_cast<std::size_t>(MAX_ROOTS_DEGREE)) {
            throw std::runtime_error("Roots works up to the degree " + std::to_string(MAX_ROOTS_DEGREE));
        }
        const bool real = std::ranges::all_of(c, [](const Complex& coefficient) { return coefficient.Get_imaginary().Is_zero(); });
        std::vector<Complex> roots;
        std::vector<Exact> exact;
        for (const Complex& coefficient : c) {
            const std::optional<Exact> part = Exact_complex(coefficient, precision.Working_digits());
            if (!part) {
                break;
            }
            exact.push_back(*part);
        }
        if (exact.size() == c.size()) {
            // Exact: each root once, then as often as it counts
            if (exact.size() > 1) {
                for (const auto& [part, count] : Squarefree_parts(exact, cancel)) {
                    for (const Complex& root : Roots_of_part(part, real, precision, cancel)) {
                        roots.insert(roots.end(), static_cast<std::size_t>(count), root);
                    }
                }
            }
        } else {
            // Rounded: 0 where the lowest coefficients are 0, the others all at once
            while (c.size() > 1 && c[0].Is_zero()) {
                roots.emplace_back(Number().Not_exact());
                c.erase(c.begin());
            }
            if (c.size() > 1) {
                const dNumber::Precision work = With_more_guard_digits(precision, MORE_GUARD_DIGITS);
                std::vector<Complex> found = Aberth(c, work, cancel);
                if (real) {
                    Make_real(found, work);
                }
                for (const Complex& root : found) {
                    roots.emplace_back(fn::Round_to_precision(root.Get_real().Not_exact(), precision),
                                       fn::Round_to_precision(root.Get_imaginary().Not_exact(), precision));
                }
            }
        }
        std::ranges::stable_sort(roots, Comes_before);
        return roots;
    }
}
