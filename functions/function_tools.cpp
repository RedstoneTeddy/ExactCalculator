#include "function_tools.hpp"

#include <algorithm>

namespace fn {

    num::BigInt To_integer(const Arguments& arguments, std::size_t index, std::string_view function,
                           const dNumber::Precision& precision) {
        const num::Number& value = arguments.at(index);
        if (!value.Is_integer()) {
            throw Argument_error(index, std::string(function) + " needs a whole number here");
        }
        if (value.Is_fraction()) {
            return value.Get_fraction().numerator;
        }
        try {
            // A whole decimal is mantissa * 10^exponent. A limit, so 1e1000000000000 does not fill the memory.
            return num::Decimal_to_fraction(value.Get_decimal(), 4 * precision.Working_digits() + 1000).numerator;
        } catch (const std::runtime_error&) {
            throw Argument_error(index, "This number is too big for " + std::string(function));
        }
    }

    std::int64_t To_small_integer(const Arguments& arguments, std::size_t index, std::string_view function,
                                  std::int64_t minimum, std::int64_t maximum, const dNumber::Precision& precision) {
        const std::string range = std::string(function) + " needs a whole number from " + std::to_string(minimum)
                                + " to " + std::to_string(maximum) + " here";
        const num::Number& value = arguments.at(index);
        if (!value.Is_integer()) {
            throw Argument_error(index, range);
        }
        // Rough check first, so a huge decimal is never written out
        if (!value.Is_fraction() && num::Top_digit_position(value.Get_decimal()) > 18) {
            throw Argument_error(index, range);
        }
        const num::BigInt integer = To_integer(arguments, index, function, precision);
        if (!integer.Fits_int64() || integer.To_int64() < minimum || integer.To_int64() > maximum) {
            throw Argument_error(index, range);
        }
        return integer.To_int64();
    }

    num::Number From_integer(const num::BigInt& value, const dNumber::Precision& precision, bool exact) {
        return num::Number::From_fraction(num::Fraction{value}, precision, exact);
    }

    num::Number With_exact(const num::Number& value, bool exact, const dNumber::Precision& precision) {
        if (value.Has_exact_form()) {
            return exact ? value : value.Not_exact(); // Its digits stay rounded either way
        }
        if (value.Is_exact() == exact) {
            return value;
        }
        if (value.Is_fraction()) {
            return num::Number::From_fraction(value.Get_fraction(), precision, exact);
        }
        return num::Number::From_decimal(value.Get_decimal(), exact);
    }

    num::Number Round_to_precision(const num::Number& value, const dNumber::Precision& precision) {
        if (value.Is_fraction()) {
            return num::Number::From_fraction(value.Get_fraction(), precision, value.Is_exact());
        }
        const num::Decimal& decimal = value.Get_decimal();
        const num::Rounded_decimal rounded = num::Make_decimal(decimal.mantissa, decimal.exponent, precision.Working_digits());
        if (value.Has_exact_form()) { // The form stays: it is the exact value behind the rounded digits
            return num::Number::From_exact_form(value.Get_exact_form(), rounded.value);
        }
        return num::Number::From_decimal(rounded.value, value.Is_exact() && !rounded.lost);
    }

    num::Number Rounded_result(const num::Decimal& value, const dNumber::Precision& precision) {
        return num::Number::From_decimal(num::Make_decimal(value.mantissa, value.exponent, precision.Working_digits()).value, false);
    }

    std::string No_exact_form_reason(std::string_view what, const dNumber::Precision& precision) {
        return std::string(what) + " can not be written with fractions, roots and Pi, so it was rounded to "
             + std::to_string(precision.Working_digits()) + " (N + G) digits";
    }

    std::string Not_a_fraction_reason(std::string_view what, const dNumber::Precision& precision) {
        return std::string(what) + " is not a fraction, so it was rounded to " + std::to_string(precision.Working_digits())
             + " (N + G) digits";
    }

    bool All_exact(const Arguments& arguments) {
        return std::ranges::all_of(arguments, [](const num::Number& value) { return value.Is_exact(); });
    }

    bool All_exact_values(const Arguments& arguments) {
        return std::ranges::all_of(arguments, [](const num::Number& value) { return value.Is_exact_value(); });
    }

    dNumber::Precision Loop_precision(const dNumber::Precision& precision, std::uint64_t steps) {
        dNumber::Precision more = precision;
        more.guard_digits += static_cast<std::int32_t>(std::to_string(steps).size()) + 2;
        return more;
    }
}
