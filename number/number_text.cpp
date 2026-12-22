#include "number_text.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>

// "Library-private" functions
namespace {
    using dNumber::Notation;

    // The shown digits: "12345" with top 2 means 123.45
    struct Shown_digits {
        std::string digits;     // Without sign. Ends with 0 only when digits were cut off.
        std::int64_t top = 0;   // Position of the first digit
        bool cut = false;       // Were digits that are not 0 cut off?
    };

    Shown_digits Get_shown_digits(const num::Number& number, std::int64_t count) {
        const num::Rounded_decimal rounded = number.Is_fraction()
            ? num::Fraction_to_decimal(number.Get_fraction(), count)
            : num::Make_decimal(number.Get_decimal().mantissa, number.Get_decimal().exponent, count);
        Shown_digits shown{rounded.value.mantissa.Abs().To_text(), num::Top_digit_position(rounded.value), rounded.lost};
        // The rounded decimal has no zeros at its end. When digits were cut off, zeros up to "count" are real digits
        // of the number (2^100 = 1.267650600…), so they come back. Only a number that really ends there loses them.
        if (shown.cut && static_cast<std::int64_t>(shown.digits.size()) < count) {
            shown.digits.append(static_cast<std::size_t>(count) - shown.digits.size(), '0');
        }
        return shown;
    }

    std::string Plain_text(const Shown_digits& shown) {
        const auto length = static_cast<std::int64_t>(shown.digits.size());
        if (shown.top < 0) {
            return "0." + std::string(static_cast<std::size_t>(-shown.top - 1), '0') + shown.digits;
        }
        const std::int64_t whole_digits = shown.top + 1;
        if (whole_digits >= length) {
            return shown.digits + std::string(static_cast<std::size_t>(whole_digits - length), '0');
        }
        const auto split = static_cast<std::size_t>(whole_digits);
        return shown.digits.substr(0, split) + "." + shown.digits.substr(split);
    }

    std::string Scientific_text(const Shown_digits& shown) {
        std::string text = shown.digits.substr(0, 1);
        if (shown.digits.size() > 1) {
            text += "." + shown.digits.substr(1);
        }
        if (shown.cut) {
            text += num::ELLIPSIS;
        }
        return text + "e" + (shown.top < 0 ? "-" : "+") + std::to_string(shown.top < 0 ? -shown.top : shown.top);
    }

    // Plain text never gets more zeros than this. An exact 1e1000000000000 would otherwise need a trillion zeros.
    constexpr std::int64_t MAX_PLAIN_ZEROS = 1000;

    bool Use_scientific(const Shown_digits& shown, const dNumber::Output_settings& output, std::int64_t count) {
        // Digits were cut off in front of the point: plain text would need zeros that are not really there
        // ("1234567890000…"), so these always use the scientific notation
        if (shown.cut && shown.top + 1 > count) {
            return true;
        }
        const auto length = static_cast<std::int64_t>(shown.digits.size());
        if (shown.top - length >= MAX_PLAIN_ZEROS || shown.top < -MAX_PLAIN_ZEROS) {
            return true;
        }
        switch (output.notation) {
            case Notation::PLAIN:
                return false;
            case Notation::SCIENTIFIC:
                return true;
            default:
                return shown.top >= output.scientific_from || shown.top < -static_cast<std::int64_t>(output.scientific_below);
        }
    }
}


namespace num {

    std::string To_text(const Number& number, const dNumber::Output_settings& output, const dNumber::Precision& precision) {
        if (output.output_digits < 1 || output.output_digits > dNumber::MAX_OUTPUT_DIGITS) {
            throw std::runtime_error("The shown digits must be from 1 to " + std::to_string(dNumber::MAX_OUTPUT_DIGITS));
        }
        if (number.Is_zero()) {
            return "0";
        }

        // Every digit of an exact value is right: a fraction gives as many as wanted, an exact decimal all it has.
        // A rounded value only has N trustworthy digits; the rest are guard digits.
        std::int64_t count = output.output_digits;
        if (!number.Is_exact()) {
            count = std::min<std::int64_t>(count, precision.significant_digits);
        }
        const Shown_digits shown = Get_shown_digits(number, count);

        std::string text = number.Sign() < 0 ? "-" : "";
        if (Use_scientific(shown, output, count)) {
            text += Scientific_text(shown);
        } else {
            text += Plain_text(shown) + (shown.cut ? ELLIPSIS : "");
        }

        if (output.show_fraction && shown.cut && number.Is_fraction()) {
            const Fraction& fraction = number.Get_fraction();
            const auto limit = static_cast<std::uint64_t>(output.output_digits); // Longer fractions would not help
            if (fraction.numerator.Digit_count() <= limit && fraction.denominator.Digit_count() <= limit) {
                text += " (" + To_text(fraction) + ")";
            }
        }
        return text;
    }

    std::string To_text(const Fraction& value) {
        if (Is_integer(value)) {
            return value.numerator.To_text();
        }
        return value.numerator.To_text() + "/" + value.denominator.To_text();
    }
}
