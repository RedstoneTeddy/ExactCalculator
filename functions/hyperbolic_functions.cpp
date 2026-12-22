#include "hyperbolic_functions.hpp"

#include <algorithm>

#include "decimal_tools.hpp"
#include "real_math.hpp"

// "Library-private" functions
namespace {
    using namespace fn; // The tools of decimal_tools.hpp
    using dNumber::Precision;
    using num::Decimal;
    using num::Number;

    enum class Hyperbolic { SINH, COSH, TANH };

    // The digits that are lost close to 0: 3 for 0.00123, 0 from 0.1 on
    std::int64_t Lost_near_zero(const Number& x) {
        if (x.Is_zero()) {
            return 0;
        }
        return std::max<std::int64_t>(0, -num::Top_digit_position(To_decimal(x, 3)));
    }

    Precision With_more_guard(const Precision& precision, std::int64_t more) {
        Precision result = precision;
        result.guard_digits += static_cast<std::int32_t>(more);
        return result;
    }

    Number Hyperbolic_function(Hyperbolic which, const Number& x, Call_context& context) {
        const std::string_view name = which == Hyperbolic::SINH ? "Sinh" : which == Hyperbolic::COSH ? "Cosh" : "Tanh";
        if (x.Is_zero()) {
            return With_exact(Number::From_int(which == Hyperbolic::COSH ? 1 : 0), x.Is_exact(), context.precision);
        }
        context.loss_reason = Not_a_fraction_reason(std::string(name) + " of a number other than 0", context.precision);
        const std::int64_t digits = context.precision.Working_digits() + 5;
        // e^x - e^-x and e^2x - 1 lose the first digits for a small x
        const std::int64_t more = digits + Lost_near_zero(x) + 5;
        const double size = x.To_double();
        if (which == Hyperbolic::TANH && std::abs(size) > static_cast<double>(digits) * 1.16 + 2) {
            // 1 - Tanh(x) is about 2 e^-2x: far below the last digit
            return Rounded_result(Whole(x.Sign()), context.precision);
        }
        const Decimal value = To_decimal(x, more + Digits_before_point(size) + 5);
        if (which == Hyperbolic::TANH) {
            // (e^2x - 1) / (e^2x + 1)
            const Decimal e2 = Exp_of_decimal(Add_d(value, value, more + Digits_before_point(size) + 5), more, context.cancel);
            return Rounded_result(Divide_d(Subtract_d(e2, Whole(1), more), Add_d(e2, Whole(1), more), more), context.precision);
        }
        const Decimal e = Exp_of_decimal(value, more, context.cancel);
        const Decimal inverse = Divide_d(Whole(1), e, more);
        const Decimal both = which == Hyperbolic::SINH ? Subtract_d(e, inverse, more) : Add_d(e, inverse, more);
        return Rounded_result(Divide_d(both, Whole(2), more), context.precision);
    }
}

namespace fn {

    num::Number Sinh(const Arguments& arguments, Call_context& context) {
        return Hyperbolic_function(Hyperbolic::SINH, arguments[0], context);
    }

    num::Number Cosh(const Arguments& arguments, Call_context& context) {
        return Hyperbolic_function(Hyperbolic::COSH, arguments[0], context);
    }

    num::Number Tanh(const Arguments& arguments, Call_context& context) {
        return Hyperbolic_function(Hyperbolic::TANH, arguments[0], context);
    }

    num::Number Asinh(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        if (x.Is_zero()) {
            return With_exact(Number(), x.Is_exact(), context.precision);
        }
        context.loss_reason = Not_a_fraction_reason("Asinh of a number other than 0", context.precision);
        // Asinh(-x) = -Asinh(x), so only |x|. Close to 0, x + Sqrt(x^2 + 1) is close to 1 and needs more digits.
        const std::int64_t digits = context.precision.Working_digits() + 5;
        const std::int64_t more = digits + Lost_near_zero(x) + 5;
        const Decimal size = To_decimal(num::Abs(x), more);
        const Decimal root = Root_of_decimal(Add_d(Multiply_d(size, size, more), Whole(1), more), 2, more, context.cancel);
        const Decimal result = Ln_of_decimal(Add_d(size, root, more), digits, context.cancel);
        return Rounded_result(x.Sign() < 0 ? num::Negate(result) : result, context.precision);
    }

    num::Number Acosh(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        const Number one = Number::From_int(1);
        const int order = num::Compare(x, one);
        if (order < 0) {
            throw Argument_error(0, "Acosh needs a number >= 1");
        }
        if (order == 0) {
            return With_exact(Number(), x.Is_exact(), context.precision);
        }
        context.loss_reason = Not_a_fraction_reason("Acosh of a number other than 1", context.precision);
        // With t = x - 1: Ln(1 + t + Sqrt(t * (t + 2))). Close to 1, t keeps the digits that x - 1 would lose.
        const std::int64_t digits = context.precision.Working_digits() + 5;
        const Number t = num::Subtract(x, one, With_more_guard(context.precision, 10));
        const std::int64_t more = digits + Lost_near_zero(t) + 5;
        const Decimal small = To_decimal(t, more);
        const Decimal root = Root_of_decimal(Multiply_d(small, Add_d(small, Whole(2), more), more), 2, more, context.cancel);
        const Decimal inside = Add_d(Add_d(Whole(1), small, more), root, more);
        return Rounded_result(Ln_of_decimal(inside, digits, context.cancel), context.precision);
    }

    num::Number Atanh(const Arguments& arguments, Call_context& context) {
        const Number& x = arguments[0];
        if (num::Compare(num::Abs(x), Number::From_int(1)) >= 0) {
            throw Argument_error(0, "Atanh needs a number between -1 and 1 (without -1 and 1)");
        }
        if (x.Is_zero()) {
            return With_exact(Number(), x.Is_exact(), context.precision);
        }
        context.loss_reason = Not_a_fraction_reason("Atanh of a number other than 0", context.precision);
        // (1 + x) / (1 - x) exactly for a fraction; close to 0 it is close to 1 and needs more digits
        const std::int64_t digits = context.precision.Working_digits() + 5;
        const std::int64_t lost = Lost_near_zero(x);
        const Precision more = With_more_guard(context.precision, lost + 10);
        const Number one = Number::From_int(1);
        const Number ratio = num::Divide(num::Add(one, x, more), num::Subtract(one, x, more), more);
        const Decimal ln = Ln_of_decimal(To_decimal(ratio, digits + lost + 5), digits, context.cancel);
        return Rounded_result(Divide_d(ln, Whole(2), digits), context.precision);
    }
}
