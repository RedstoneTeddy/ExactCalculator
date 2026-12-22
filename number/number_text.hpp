#pragma once

#include <string>

#include "../data_classes/data_number.hpp"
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
}
