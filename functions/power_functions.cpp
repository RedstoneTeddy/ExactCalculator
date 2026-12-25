#include "power_functions.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "../number/series.hpp"
#include "decimal_tools.hpp"
#include "real_math.hpp"

// "Library-private" functions
namespace {
    using namespace fn; // The tools of decimal_tools.hpp
    using dNumber::Precision;
    using num::BigInt;
    using num::Decimal;
    using num::Fraction;
    using num::Number;

    const char* const NO_REAL_RESULT = "A negative number to this power has no real result";

    // Log(b, x) = p/q is found when q is at most this
    constexpr std::int64_t MAX_LOG_DENOMINATOR = 1000;

    // How many zeros follow the point in x - 1, for a fraction x close to 1 (1.0001 has 3). Ln of such an x is
    // close to 0, and to get its digits, x needs that many more digits when it becomes a decimal.
    std::int64_t Zeros_near_one(const Number& value) {
        if (!value.Is_fraction()) {
            return 0; // A decimal is used as it is, with all its digits
        }
        const Fraction difference = num::Subtract(value.Get_fraction(), num::Make_fraction(BigInt(1)));
        if (difference.numerator.Is_zero()) {
            return 0;
        }
        const auto position = static_cast<std::int64_t>(difference.numerator.Digit_count())
                            - static_cast<std::int64_t>(difference.denominator.Digit_count());
        return std::max<std::int64_t>(0, -position) + 1;
    }

    std::optional<BigInt> Exact_integer_root(const BigInt& value, std::uint64_t n) {
        BigInt root = num::Integer_root(value, n);
        if (num::Power(root, n) == value) {
            return root;
        }
        return std::nullopt;
    }

    // value^(1/q) for value > 0, when it is a fraction. A fraction a/b is reduced, so its root is a fraction
    // exactly when a and b are both q-th powers.
    std::optional<Number> Exact_root(const Number& value, std::uint64_t q, const Precision& precision) {
        if (value.Is_fraction()) {
            const std::optional<BigInt> top = Exact_integer_root(value.Get_fraction().numerator, q);
            if (!top) {
                return std::nullopt;
            }
            const std::optional<BigInt> bottom = Exact_integer_root(value.Get_fraction().denominator, q);
            if (!bottom) {
                return std::nullopt;
            }
            return Number::From_fraction(Fraction{*top, *bottom}, precision);
        }
        // m * 10^e = (m * 10^r) * 10^(q * shift) with r from 0 to q - 1: a root exactly when m * 10^r is a q-th power
        const Decimal& decimal = value.Get_decimal();
        const auto q_signed = static_cast<std::int64_t>(q);
        std::int64_t remainder = decimal.exponent % q_signed;
        if (remainder < 0) {
            remainder += q_signed;
        }
        if (remainder > 4 * precision.Working_digits() + 1000) {
            return std::nullopt; // Far too long to check; m * 10^r would need too many digits
        }
        const std::optional<BigInt> root = Exact_integer_root(decimal.mantissa.Multiply_pow10(static_cast<std::uint64_t>(remainder)), q);
        if (!root) {
            return std::nullopt;
        }
        return Number::From_decimal(Decimal{*root, (decimal.exponent - remainder) / q_signed}, true);
    }

    // value^(p/q) as an exact form (num::Exact_form), for an exact value > 0: Sqrt(8) = 2*Sqrt(2), 2^(1/2) = Sqrt(2),
    // Sqrt(Pi^2) = Pi. Nothing when the value is rounded or the result does not fit into a form.
    std::optional<num::Exact_form> Exact_form_power(const Number& value, const Fraction& ratio, std::int64_t max_digits) {
        const std::optional<num::Exact_form> form = num::Exact_form_of(value);
        if (!form || !ratio.denominator.Fits_int64() || !ratio.numerator.Fits_int64()
            || ratio.denominator > BigInt(static_cast<std::int64_t>(num::MAX_ROOT_INDEX))) {
            return std::nullopt;
        }
        const std::optional<num::Exact_form> root = num::Root(*form, static_cast<std::uint32_t>(ratio.denominator.To_int64()));
        if (!root) {
            return std::nullopt;
        }
        return num::Power(*root, ratio.numerator.To_int64(), max_digits);
    }

    struct Power_result {
        Number value;
        bool not_a_fraction = false; // The true result is no fraction (and so it was rounded)
    };

    // The digits of x before the point (0 for |x| < 1), also beyond the range of a double
    std::int64_t Whole_digits(const Number& x) {
        return x.Is_zero() ? 0 : std::max<std::int64_t>(0, num::Top_digit_position(To_decimal(x, 3)) + 1);
    }

    // num::Power only takes whole exponents up to about 10^17: beyond, a base far from 1 is too big for any number
    bool Is_huge_whole_exponent(const Number& exponent) {
        return exponent.Is_integer() && num::Top_digit_position(To_decimal(exponent, 3)) >= 17;
    }

    // x^n for a whole n beyond 10^17: only a base close to 1 gives a normal number, (1 + 10^-20)^(10^20) is
    // about E. So like any other exponent, through Exp and Ln, which know when it is too big or too small.
    Power_result Huge_whole_power(const Number& base, const Number& exponent, const Precision& precision, const std::atomic<bool>* cancel) {
        const std::int64_t working = precision.Working_digits();
        const bool negative = base.Sign() < 0 && !num::Modulo(exponent, Number::From_int(2), precision).Is_zero();
        // An error of x becomes n times bigger, so x needs the digits of n more
        const Decimal value = To_decimal(num::Abs(base), working + Whole_digits(exponent) + 5);
        const Decimal power = fn::Power_by_exp_ln(value, To_decimal(exponent, working + 30), working + 3, cancel);
        const Number result = Rounded_result(power, precision);
        return {negative ? num::Negate(result) : result, true};
    }

    Power_result Real_power(const Number& base, const Number& exponent, const Precision& precision, const std::atomic<bool>* cancel) {
        if (exponent.Is_integer()) {
            const bool simple_base = base.Is_zero() || num::Compare(num::Abs(base), Number::From_int(1)) == 0;
            if (!simple_base && Is_huge_whole_exponent(exponent)) {
                return Huge_whole_power(base, exponent, precision, cancel);
            }
            return {num::Power(base, exponent, precision)};
        }
        const bool exact = base.Is_exact() && exponent.Is_exact();
        if (base.Is_zero()) {
            if (exponent.Sign() < 0) {
                throw std::runtime_error("Division by zero (0 to a negative power)");
            }
            return {fn::With_exact(Number(), exact, precision)};
        }
        const Number one = Number::From_int(1);
        if (num::Compare(base, one) == 0) {
            return {fn::With_exact(one, exact, precision)};
        }

        // The exponent as a fraction p/q, when it can be written out (a decimal is m / 10^k)
        std::optional<Fraction> ratio;
        if (exponent.Is_fraction()) {
            ratio = exponent.Get_fraction();
        } else {
            try {
                ratio = num::Decimal_to_fraction(exponent.Get_decimal(), 4 * precision.Working_digits() + 1000);
            } catch (const std::runtime_error&) {
                // Too long: then only Exp and Ln below
            }
        }
        // A negative base: the q-th root needs an odd q, and an odd p makes the result negative
        bool negative = false;
        if (base.Sign() < 0) {
            if (!ratio || ratio->denominator.Is_even()) {
                throw std::runtime_error(NO_REAL_RESULT);
            }
            negative = !ratio->numerator.Is_even();
        }
        const auto with_sign = [negative](const Number& value) { return negative ? num::Negate(value) : value; };
        const Number magnitude = num::Abs(base);
        const std::int64_t working = precision.Working_digits();

        if (ratio && ratio->denominator.Fits_int64()) {
            const auto q = static_cast<std::uint64_t>(ratio->denominator.To_int64());
            const std::optional<Number> root = magnitude.Has_exact_form() ? std::nullopt : Exact_root(magnitude, q, precision);
            if (root) {
                const Number power = num::Power(*root, Number::From_fraction(Fraction{ratio->numerator}, precision), precision);
                return {with_sign(fn::With_exact(power, power.Is_exact() && exact, precision))};
            }
            if (exponent.Is_exact()) {
                if (const std::optional<num::Exact_form> form = Exact_form_power(magnitude, *ratio, working)) {
                    return {with_sign(Number::From_exact_form(*form, precision))};
                }
            }
            if (q <= fn::MAX_ROOT_DEGREE && ratio->numerator.Fits_int64()
                && Magnitude(ratio->numerator.To_int64()) <= static_cast<std::uint64_t>(fn::MAX_ROOT_POWER)) {
                const std::int64_t p = ratio->numerator.To_int64();
                const Decimal value = To_decimal(magnitude, working + Count_digits(Magnitude(p)) + 5);
                return {with_sign(Rounded_result(fn::Power_by_root(value, p, q, working + 3, cancel), precision)), true};
            }
        }
        // x^y = e^(y * ln(x)). An error in x becomes |y| times bigger, so a big y needs more digits of x.
        const Decimal value = To_decimal(magnitude, working + Whole_digits(exponent) + 5);
        const Decimal power = fn::Power_by_exp_ln(value, To_decimal(exponent, working + 30), working + 3, cancel);
        return {with_sign(Rounded_result(power, precision)), true};
    }

    // value^exponent exactly, for value > 0. Nothing when it would get more than max_digits digits.
    std::optional<Fraction> Exact_fraction_power(const Fraction& value, std::int64_t exponent, std::int64_t max_digits) {
        const std::uint64_t times = Magnitude(exponent);
        const double longest = std::max(value.numerator.Log10_abs(), value.denominator.Log10_abs());
        if (longest * static_cast<double>(times) > static_cast<double>(max_digits)) {
            return std::nullopt;
        }
        BigInt top = num::Power(value.numerator, times);
        BigInt bottom = num::Power(value.denominator, times);
        if (exponent < 0) {
            std::swap(top, bottom);
        }
        return Fraction{std::move(top), std::move(bottom)}; // Powers of a reduced fraction stay reduced
    }

    // Log(b, x) = p/q exactly when b^p = x^q. A double gives a guess for p/q (from its continued fraction),
    // and the check is exact, so a wrong guess can never give a wrong result; at worst an exact result is missed.
    std::optional<Fraction> Exact_log(const Fraction& base, const Fraction& value, std::int64_t max_digits) {
        if (value == num::Make_fraction(BigInt(1))) {
            return Fraction{};
        }
        const double log_base = base.numerator.Log10_abs() - base.denominator.Log10_abs();
        const double log_value = value.numerator.Log10_abs() - value.denominator.Log10_abs();
        const double ratio = log_value / log_base;
        if (log_base == 0.0 || !std::isfinite(ratio) || std::fabs(ratio) > 1e12) {
            return std::nullopt;
        }
        double rest = ratio;
        std::int64_t p_before = 1;
        auto p = static_cast<std::int64_t>(std::floor(rest));
        std::int64_t q_before = 0;
        std::int64_t q = 1;
        for (int step = 0; step < 40; step++) {
            if (std::fabs(ratio - static_cast<double>(p) / static_cast<double>(q)) <= 1e-9 * std::max(1.0, std::fabs(ratio))) {
                const std::optional<Fraction> left = Exact_fraction_power(base, p, max_digits);
                const std::optional<Fraction> right = Exact_fraction_power(value, q, max_digits);
                if (left && right && *left == *right) {
                    return num::Make_fraction(BigInt(p), BigInt(q));
                }
            }
            const double part = rest - std::floor(rest);
            if (part < 1e-12) {
                break;
            }
            rest = 1.0 / part;
            if (rest > 1e6) {
                break;
            }
            const auto next_term = static_cast<std::int64_t>(std::floor(rest));
            const std::int64_t q_next = next_term * q + q_before;
            if (q_next > MAX_LOG_DENOMINATOR) {
                break;
            }
            const std::int64_t p_next = next_term * p + p_before;
            p_before = std::exchange(p, p_next);
            q_before = std::exchange(q, q_next);
        }
        return std::nullopt;
    }
}

namespace fn {

    num::Number Power(const num::Number& base, const num::Number& exponent, Call_context& context) {
        const Power_result result = Real_power(base, exponent, context.precision, context.cancel);
        if (result.not_a_fraction) {
            context.loss_reason = Not_a_fraction_reason("This power", context.precision);
        }
        return result.value;
    }

    num::Number Sqrt(const Arguments& arguments, Call_context& context) {
        if (arguments[0].Sign() < 0) {
            throw Argument_error(0, "Sqrt of a negative number has no real result");
        }
        const Number half = Number::From_fraction(num::Make_fraction(BigInt(1), BigInt(2)), context.precision);
        const Power_result result = Real_power(arguments[0], half, context.precision, context.cancel);
        if (result.not_a_fraction) {
            context.loss_reason = Not_a_fraction_reason("This square root", context.precision);
        }
        return result.value;
    }

    num::Number Root(const Arguments& arguments, Call_context& context) {
        const Number& n = arguments[0];
        const Number& x = arguments[1];
        if (n.Is_zero()) {
            throw Argument_error(0, "Root needs an n that is not 0");
        }
        const Number exponent = num::Divide(Number::From_int(1), n, context.precision);
        if (x.Sign() < 0 && (!exponent.Is_fraction() || exponent.Get_fraction().denominator.Is_even())) {
            throw Argument_error(1, "Root(n, x) of a negative x needs an odd n");
        }
        const Power_result result = Real_power(x, exponent, context.precision, context.cancel);
        if (result.not_a_fraction) {
            context.loss_reason = Not_a_fraction_reason("This root", context.precision);
        }
        return result.value;
    }

    num::Number Cbrt(const Arguments& arguments, Call_context& context) {
        // Like x^(1/3): a negative x has the negative cube root, Cbrt(-8) = -2
        const Number third = Number::From_fraction(num::Make_fraction(BigInt(1), BigInt(3)), context.precision);
        const Power_result result = Real_power(arguments[0], third, context.precision, context.cancel);
        if (result.not_a_fraction) {
            context.loss_reason = Not_a_fraction_reason("This cube root", context.precision);
        }
        return result.value;
    }

    num::Number Hypot(const Arguments& arguments, Call_context& context) {
        // The squares and their sum with more digits, so only the square root rounds
        Precision more = context.precision;
        more.guard_digits += 10;
        Number sum;
        for (const Number& value : arguments) {
            sum = num::Add(sum, num::Multiply(value, value, more), more);
        }
        const Number half = Number::From_fraction(num::Make_fraction(BigInt(1), BigInt(2)), context.precision);
        const Power_result result = Real_power(sum, half, context.precision, context.cancel);
        if (result.not_a_fraction) {
            context.loss_reason = Not_a_fraction_reason("This square root", context.precision);
        }
        return result.value;
    }

    num::Number Exp(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        if (x.Is_zero()) {
            return With_exact(Number::From_int(1), x.Is_exact(), context.precision);
        }
        // e^x has the relative error that x has as absolute error, so the digits before the point need more
        const std::int64_t working = context.precision.Working_digits();
        const Decimal value = To_decimal(x, working + Digits_before_point(x.To_double()) + 5);
        context.loss_reason = Not_a_fraction_reason("Exp of a number other than 0", context.precision);
        return Rounded_result(Exp_of_decimal(value, working + 3, context.cancel), context.precision);
    }

    num::Number Ln(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        if (x.Sign() <= 0) {
            throw Argument_error(0, "Ln needs a number > 0");
        }
        if (num::Compare(x, Number::From_int(1)) == 0) {
            return With_exact(Number(), x.Is_exact(), context.precision);
        }
        const std::int64_t working = context.precision.Working_digits();
        const Decimal value = To_decimal(x, working + Zeros_near_one(x) + 5);
        context.loss_reason = Not_a_fraction_reason("Ln of a number other than 1", context.precision);
        return Rounded_result(Ln_of_decimal(value, working + 3, context.cancel), context.precision);
    }

    num::Number Log(const Arguments& arguments, Call_context& context) {
        const Number& base = arguments[0];
        const Number& x = arguments[1];
        const Number one = Number::From_int(1);
        if (base.Sign() <= 0 || num::Compare(base, one) == 0) {
            throw Argument_error(0, "Log needs a base > 0 that is not 1");
        }
        if (x.Sign() <= 0) {
            throw Argument_error(1, "Log needs a number > 0");
        }
        const bool exact = All_exact(arguments);
        if (num::Compare(x, one) == 0) {
            return With_exact(Number(), exact, context.precision);
        }
        const std::int64_t working = context.precision.Working_digits();
        if (base.Is_fraction() && x.Is_fraction()) {
            if (const std::optional<Fraction> ratio = Exact_log(base.Get_fraction(), x.Get_fraction(), 4 * working + 1000)) {
                return Number::From_fraction(*ratio, context.precision, exact);
            }
        }
        const std::int64_t digits = working + 5;
        const Decimal ln_x = Ln_of_decimal(To_decimal(x, digits + Zeros_near_one(x)), digits, context.cancel);
        const Decimal ln_base = Ln_of_decimal(To_decimal(base, digits + Zeros_near_one(base)), digits, context.cancel);
        context.loss_reason = Not_a_fraction_reason("This logarithm", context.precision);
        return Rounded_result(num::Divide(ln_x, ln_base, digits).value, context.precision);
    }
}
