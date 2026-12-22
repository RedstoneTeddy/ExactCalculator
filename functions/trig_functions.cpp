#include "trig_functions.hpp"

#include <algorithm>
#include <array>
#include <optional>

#include "decimal_tools.hpp"
#include "trig_math.hpp"

// "Library-private" functions
namespace {
    using namespace fn; // The tools of decimal_tools.hpp
    using dNumber::Precision;
    using num::BigInt;
    using num::Decimal;
    using num::Fraction;
    using num::Number;

    enum class Trig { SIN, COS, TAN, SEC, CSC, COT };


    // Where the first digit of |x| is: 2 for 123.4, -3 for 0.00123. Only for x != 0.
    std::int64_t Top_of(const Number& x) {
        return num::Top_digit_position(To_decimal(x, 3));
    }

    std::int64_t Top_or_far_down(const Decimal& value) {
        return value.mantissa.Is_zero() ? -(std::int64_t{1} << 60) : num::Top_digit_position(value);
    }

    // The function value from both parts. The part below the line is not 0.
    Decimal Pick(Trig trig, const Sin_cos& both, std::int64_t digits) {
        switch (trig) {
            case Trig::SIN: return both.sin;
            case Trig::COS: return both.cos;
            case Trig::TAN: return Divide_d(both.sin, both.cos, digits);
            case Trig::SEC: return Divide_d(Whole(1), both.cos, digits);
            case Trig::CSC: return Divide_d(Whole(1), both.sin, digits);
            default:        return Divide_d(both.cos, both.sin, digits); // COT
        }
    }

    std::string_view Name_of(Trig trig) {
        constexpr std::array<std::string_view, 6> NAMES = {"Sin", "Cos", "Tan", "Sec", "Csc", "Cot"};
        return NAMES[static_cast<std::size_t>(trig)];
    }

    // Where the smallest part that is used is: a small result has lost digits of x
    std::int64_t Top_of_parts(Trig trig, const Sin_cos& both) {
        switch (trig) {
            case Trig::SIN:
            case Trig::CSC: return Top_or_far_down(both.sin);
            case Trig::COS:
            case Trig::SEC: return Top_or_far_down(both.cos);
            default:        return std::min(Top_or_far_down(both.sin), Top_or_far_down(both.cos));
        }
    }

    Number Trig_function(Trig trig, const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        const Precision& precision = context.precision;
        if (x.Is_zero()) {
            // Sin(0) = Tan(0) = 0, Cos(0) = Sec(0) = 1. Csc(0) and Cot(0) have no value.
            if (trig == Trig::CSC || trig == Trig::COT) {
                throw Argument_error(0, std::string(Name_of(trig)) + " is not defined at 0: Sin(0) is 0");
            }
            return With_exact(Number::From_int(trig == Trig::COS || trig == Trig::SEC ? 1 : 0), x.Is_exact(), precision);
        }
        const std::int64_t top = Top_of(x);
        if (top >= MAX_TRIG_DIGITS_BEFORE_POINT) {
            throw Argument_error(0, "This number is too big for " + std::string(Name_of(trig)));
        }
        const std::int64_t working = precision.Working_digits();
        const std::int64_t digits = working + 5;
        const std::string_view name = Name_of(trig);

        // A fraction needs enough digits as a decimal. Close to a multiple of Pi/2, the first digits of x cancel
        // out (Sin(355/113) is about -3e-7), so then it is done again with that many more digits.
        std::int64_t x_digits = digits + std::max<std::int64_t>(0, top + 1) + 5;
        Sin_cos both = Sin_cos_of_decimal(To_decimal(x, x_digits), digits, context.cancel);
        if (x.Is_fraction()) {
            for (int attempt = 0; attempt < 3; attempt++) {
                const std::int64_t needed = digits + 5 + std::max<std::int64_t>(0, top - Top_of_parts(trig, both));
                if (needed <= x_digits) {
                    break;
                }
                x_digits = std::min(needed, x_digits + 10 * working);
                both = Sin_cos_of_decimal(To_decimal(x, x_digits), digits, context.cancel);
            }
        }

        if (!x.Is_exact()) {
            // The noise rule: smaller than |x| * 10^-N is only the rounding of x
            const std::int64_t noise = top - precision.significant_digits;
            if (Top_or_far_down(both.sin) < noise) {
                both.sin = Decimal{};
            }
            if (Top_or_far_down(both.cos) < noise) {
                both.cos = Decimal{};
            }
        }
        if ((trig == Trig::TAN || trig == Trig::SEC) && both.cos.mantissa.Is_zero()) {
            throw Argument_error(0, std::string(name) + " is not defined here: Cos of this number is 0");
        }
        if ((trig == Trig::CSC || trig == Trig::COT) && both.sin.mantissa.Is_zero()) {
            throw Argument_error(0, std::string(name) + " is not defined here: Sin of this number is 0");
        }
        context.loss_reason = Not_a_fraction_reason(std::string(name) + " of a number other than 0", precision);
        return Rounded_result(Pick(trig, both, digits), precision);
    }

    // For x close to -1 or 1, how many digits x needs after the point to keep 1 - |x|: 1 - 10^-50 needs 50
    std::int64_t Zeros_near_one(const Number& x) {
        if (!x.Is_fraction()) {
            return 0; // A decimal is used with all its digits
        }
        const Fraction& value = x.Get_fraction();
        const Fraction size = value.numerator.Is_negative() ? num::Negate(value) : value;
        const Fraction gap = num::Subtract(num::Make_fraction(BigInt(1)), size);
        if (gap.numerator.Is_zero() || gap.numerator.Is_negative()) {
            return 0;
        }
        const auto position = static_cast<std::int64_t>(gap.numerator.Digit_count())
                             - static_cast<std::int64_t>(gap.denominator.Digit_count());
        return std::max<std::int64_t>(0, -position) + 1;
    }

    // Asin and Acos need -1 <= x <= 1
    void Check_from_minus_one_to_one(const Number& x, std::string_view name) {
        if (num::Compare(num::Abs(x), Number::From_int(1)) > 0) {
            throw Argument_error(0, std::string(name) + " needs a number from -1 to 1");
        }
    }

    Decimal Input_for_inverse(const Number& x, std::int64_t digits) {
        return To_decimal(x, digits + Zeros_near_one(x) + 5);
    }

    // x * 180 / Pi or x * Pi / 180
    Number Convert_angle(const Number& x, bool to_degrees, Call_context& context) {
        if (x.Is_zero()) {
            return x;
        }
        const std::int64_t digits = context.precision.Working_digits() + 5;
        const Decimal pi = Pi(digits, context.cancel);
        const Decimal value = To_decimal(x, digits);
        const Decimal result = to_degrees ? Divide_d(Multiply_d(value, Whole(180), digits), pi, digits)
                                          : Divide_d(Multiply_d(value, pi, digits), Whole(180), digits);
        context.loss_reason = Not_a_fraction_reason("Pi", context.precision);
        return Rounded_result(result, context.precision);
    }
}

namespace fn {

    num::Number Sin(const Arguments& arguments, Call_context& context) {
        return Trig_function(Trig::SIN, arguments, context);
    }

    num::Number Cos(const Arguments& arguments, Call_context& context) {
        return Trig_function(Trig::COS, arguments, context);
    }

    num::Number Tan(const Arguments& arguments, Call_context& context) {
        return Trig_function(Trig::TAN, arguments, context);
    }

    num::Number Sec(const Arguments& arguments, Call_context& context) {
        return Trig_function(Trig::SEC, arguments, context);
    }

    num::Number Csc(const Arguments& arguments, Call_context& context) {
        return Trig_function(Trig::CSC, arguments, context);
    }

    num::Number Cot(const Arguments& arguments, Call_context& context) {
        return Trig_function(Trig::COT, arguments, context);
    }

    num::Number Asin(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        Check_from_minus_one_to_one(x, "Asin");
        if (x.Is_zero()) {
            return With_exact(Number(), x.Is_exact(), context.precision);
        }
        const std::int64_t digits = context.precision.Working_digits() + 5;
        context.loss_reason = Not_a_fraction_reason("Asin of a number other than 0", context.precision);
        return Rounded_result(Asin_of_decimal(Input_for_inverse(x, digits), digits, context.cancel), context.precision);
    }

    num::Number Acos(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        Check_from_minus_one_to_one(x, "Acos");
        if (num::Compare(x, Number::From_int(1)) == 0) {
            return With_exact(Number(), x.Is_exact(), context.precision);
        }
        const std::int64_t digits = context.precision.Working_digits() + 5;
        context.loss_reason = Not_a_fraction_reason("Acos of a number other than 1", context.precision);
        return Rounded_result(Acos_of_decimal(Input_for_inverse(x, digits), digits, context.cancel), context.precision);
    }

    num::Number Atan(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        if (x.Is_zero()) {
            return With_exact(Number(), x.Is_exact(), context.precision);
        }
        // Atan(x) is close to x for a small x and close to Pi/2 for a big one: the digits of x are enough
        const std::int64_t digits = context.precision.Working_digits() + 5;
        context.loss_reason = Not_a_fraction_reason("Atan of a number other than 0", context.precision);
        return Rounded_result(Atan_of_decimal(To_decimal(x, digits + 5), digits, context.cancel), context.precision);
    }

    num::Number Atan2(const Arguments& arguments, Call_context& context) {
        const Number& y = arguments[0];
        const Number& x = arguments[1];
        const bool exact = All_exact(arguments);
        const std::int64_t digits = context.precision.Working_digits() + 5;
        if (y.Is_zero() && x.Sign() >= 0) {
            return With_exact(Number(), exact, context.precision); // Atan2(0, 0) = 0, like in C
        }
        context.loss_reason = Not_a_fraction_reason("This angle", context.precision);
        const Decimal half_pi = Divide_d(Pi(digits, context.cancel), Whole(2), digits);
        if (x.Is_zero()) {
            return Rounded_result(y.Sign() > 0 ? half_pi : num::Negate(half_pi), context.precision);
        }
        // Atan(y / x), and for x < 0 half a turn more or less. The quotient needs only the digits of the result.
        const Decimal ratio = Divide_d(To_decimal(y, digits + 5), To_decimal(x, digits + 5), digits + 5);
        Decimal angle = ratio.mantissa.Is_zero() ? Decimal{} : Atan_of_decimal(ratio, digits, context.cancel);
        if (x.Sign() < 0) {
            const Decimal pi = Pi(digits, context.cancel);
            angle = y.Sign() >= 0 ? Add_d(angle, pi, digits) : Subtract_d(angle, pi, digits);
        }
        return Rounded_result(angle, context.precision);
    }

    num::Number Deg(const Arguments& arguments, Call_context& context) {
        return Convert_angle(arguments[0], true, context);
    }

    num::Number Rad(const Arguments& arguments, Call_context& context) {
        return Convert_angle(arguments[0], false, context);
    }
}
