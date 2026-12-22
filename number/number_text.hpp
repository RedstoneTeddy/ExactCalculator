#pragma once

#include <string>
#include <string_view>

#include "../data_classes/data_number.hpp"
#include "complex.hpp"
#include "number.hpp"

namespace num {

    // "…" (UTF-8) at the end of a number whose shown digits were cut off
    inline const std::string ELLIPSIS = "\xE2\x80\xA6";

    // The number as the user sees it (see docs/PLAN.md, section 4.4), without "=" or "≈" in front:
    //   - at most output_digits significant digits; decimals never more than N (the rest are guard digits)
    //   - no zeros at the end that are not really there: 1/4 is "0.25"
    //   - "…" when digits were cut off: "0.3333333333…"
    //   - a short fraction behind it, when the decimal can not show it completely: "0.3333333333… (1/3)"
    std::string To_text(const Number& number, const dNumber::Output_settings& output, const dNumber::Precision& precision);

    std::string To_text(const Fraction& value); // "-7/2", or "5" for a whole number

    // "3 - 4i", "2i", "-i", "0.3333333333… + 0.5i (1/3 + i/2)": both parts like a number. The fraction behind it
    // only when both parts are short fractions and one is cut off.
    std::string To_text(const Complex& value, const dNumber::Output_settings& output, const dNumber::Precision& precision);

    // The space between groups of digits: a no-break space (U+00A0), so copying can tell it from other spaces and take
    // it out again. (A thin space would be nicer, but the font of the console does not have it.)
    inline const std::string GROUP_SPACE = "\xC2\xA0";
    // Digits in groups, so long numbers are easier to read: the whole part in threes from the right (only from
    // 5 digits on: "12 345", but "1234"), the part after the point in fives ("3.14159 26535 89793"). Exponents stay
    // as they are. Works on any text with numbers in it: "0.33333 33333… (1/3)", "[123 456, 0.5]".
    std::string Group_digits(std::string_view text);
    std::string Remove_digit_groups(std::string_view text);

    // The value as text that can be typed in again without losing anything: an exact value as its fraction ("1/3",
    // every digit of a whole number), a rounded one with its N digits and no "…" ("1.4142135623730950488",
    // "1.79e+30" when plain text would need zeros that are not really there).
    std::string To_input_text(const Number& number, const dNumber::Precision& precision);
    // "1/3 - 2i/3", "1.4142135623730950488i": the imaginary part as a number with "i" (a fraction p/q as "pi/q", so
    // it reads as (pi)/q)
    std::string To_input_text(const Complex& value, const dNumber::Precision& precision);
}
