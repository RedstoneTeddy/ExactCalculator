#include "basic_functions.hpp"

#include <algorithm>
#include <optional>

// "Library-private" functions
namespace {
    using num::BigInt;
    using num::Fraction;
    using num::Number;

    enum class Rounding { FLOOR, CEIL, ROUND, TRUNC };

    BigInt Round_fraction(const Fraction& value, Rounding mode) {
        switch (mode) {
            case Rounding::FLOOR:
                return num::Floor(value);
            case Rounding::CEIL:
                return -num::Floor(num::Negate(value));
            case Rounding::TRUNC: // Toward 0
                return value.numerator.Is_negative() ? -num::Floor(num::Negate(value)) : num::Floor(value);
            default: {
                // Half away from zero: Floor(|x| + 1/2) with the sign of x
                const Fraction half = num::Make_fraction(BigInt(1), BigInt(2));
                if (value.numerator.Is_negative()) {
                    return -num::Floor(num::Add(num::Negate(value), half));
                }
                return num::Floor(num::Add(value, half));
            }
        }
    }

    // An exact form (Sqrt(2), Pi) is never a whole number, but it can be close to one. It gives as many digits as
    // needed, so more digits are calculated until the value is clearly between two whole numbers.
    std::optional<BigInt> Round_exact_form(const num::Exact_form& form, Rounding mode) {
        std::int64_t digits = std::max<std::int64_t>(30, num::Top_digit_position(num::Evaluate(form, 5)) + 30);
        for (int attempt = 0; attempt < 6; attempt++, digits *= 2) {
            const num::Decimal value = num::Evaluate(form, digits);
            // The true value is less than two units of the last digit away
            const num::Decimal error{BigInt(2), value.exponent};
            const auto low = num::Decimal_to_fraction(num::Subtract(value, error, digits + 2).value, 4 * digits + 100);
            const auto high = num::Decimal_to_fraction(num::Add(value, error, digits + 2).value, 4 * digits + 100);
            const BigInt result = Round_fraction(low, mode);
            if (result == Round_fraction(high, mode)) {
                return result;
            }
        }
        return std::nullopt;
    }

    // Exactly, without rounding on the way. A rounded input gives a result that is not exact either:
    // Floor(0.999…) could really be 1.
    Number Round_number(const Number& value, Rounding mode, const dNumber::Precision& precision) {
        if (value.Is_integer()) {
            return value;
        }
        if (value.Has_exact_form()) {
            if (const std::optional<BigInt> result = Round_exact_form(value.Get_exact_form(), mode)) {
                return fn::From_integer(*result, precision, true); // Floor(Sqrt(2)) = 1
            }
        }
        if (value.Is_fraction()) {
            return fn::From_integer(Round_fraction(value.Get_fraction(), mode), precision, value.Is_exact());
        }
        const num::Decimal& decimal = value.Get_decimal();
        if (num::Top_digit_position(decimal) < -1) {
            // |x| < 0.1: no need to write out a maybe huge denominator like 10^1000000000
            const bool negative = value.Sign() < 0;
            int result = 0;
            if (mode == Rounding::FLOOR && negative) {
                result = -1;
            } else if (mode == Rounding::CEIL && !negative) {
                result = 1;
            }
            return fn::With_exact(Number::From_int(result), value.Is_exact(), precision);
        }
        // Not whole and at least 0.1: the denominator 10^-exponent has at most one digit more than the mantissa.
        // (Not N + G: the value may come from a variable that was calculated with more digits.)
        const auto digits = static_cast<std::int64_t>(decimal.mantissa.Digit_count());
        const Fraction exact = num::Decimal_to_fraction(decimal, digits + 2);
        return fn::From_integer(Round_fraction(exact, mode), precision, value.Is_exact());
    }

    Number Pick(const fn::Arguments& arguments, int wanted_order, const dNumber::Precision& precision) {
        std::size_t best = 0;
        for (std::size_t i = 1; i < arguments.size(); i++) {
            if (num::Compare(arguments[i], arguments[best]) == wanted_order) {
                best = i;
            }
        }
        // With a rounded argument the choice itself could be wrong. Exact forms are compared exactly.
        return fn::With_exact(arguments[best], fn::All_exact_values(arguments), precision);
    }
}

namespace fn {

    num::Number Abs(const Arguments& arguments, Call_context&) {
        return num::Abs(arguments.at(0));
    }

    num::Number Round(const Arguments& arguments, Call_context& context) {
        if (arguments.size() == 1) {
            return Round_number(arguments[0], Rounding::ROUND, context.precision);
        }
        const std::int64_t digits = To_small_integer(arguments, 1, "Round", -MAX_ROUND_DIGITS, MAX_ROUND_DIGITS, context.precision);
        // x * 10^d, rounded to a whole number, and back. 10^d and the division by it are exact.
        const Number scale = num::Power(Number::From_int(10), Number::From_int(digits), context.precision);
        const Number scaled = num::Multiply(arguments[0], scale, context.precision);
        const Number rounded = Round_number(scaled, Rounding::ROUND, context.precision);
        const Number result = num::Divide(rounded, scale, context.precision);
        return With_exact(result, result.Is_exact() && arguments[1].Is_exact(), context.precision);
    }

    num::Number Floor(const Arguments& arguments, Call_context& context) {
        return Round_number(arguments.at(0), Rounding::FLOOR, context.precision);
    }

    num::Number Ceil(const Arguments& arguments, Call_context& context) {
        return Round_number(arguments.at(0), Rounding::CEIL, context.precision);
    }

    num::Number Trunc(const Arguments& arguments, Call_context& context) {
        return Round_number(arguments.at(0), Rounding::TRUNC, context.precision);
    }

    num::Number Frac(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments.at(0);
        // x - Trunc(x) is exact: both have the same digits before the point
        return num::Subtract(x, Round_number(x, Rounding::TRUNC, context.precision), context.precision);
    }

    num::Number Sign(const Arguments& arguments, Call_context& context) {
        // A rounded x close to 0 could really have the other sign, so then it is not exact
        return With_exact(Number::From_int(arguments.at(0).Sign()), arguments[0].Is_exact_value(), context.precision);
    }

    num::Number Min(const Arguments& arguments, Call_context& context) {
        return Pick(arguments, -1, context.precision);
    }

    num::Number Max(const Arguments& arguments, Call_context& context) {
        return Pick(arguments, 1, context.precision);
    }
}
