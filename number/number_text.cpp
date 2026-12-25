#include "number_text.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>

// "Library-private" functions
namespace {
    using dNumber::Notation;

    bool Is_digit(char c) { return c >= '0' && c <= '9'; }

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

    // The imaginary part behind the real part: " - 4i", or alone: "-4i". "1" becomes "i".
    std::string Imaginary_text(const std::string& size, bool negative, bool after_real) {
        const std::string number = size == "1" ? "i" : size + "i";
        if (!after_real) {
            return (negative ? "-" : "") + number;
        }
        return (negative ? " - " : " + ") + number;
    }

    // "Sqrt(2)*i", "(Sqrt(5) - 1)/4*i": i times an exact form (one that is not a fraction)
    std::string Imaginary_form_text(const num::Exact_form& size) {
        const std::string text = num::To_input_text(size);
        return (size.Get_terms().size() == 1 ? text : "(" + text + ")") + "*i";
    }

    // "i", "3i", "i/2", "3i/4" for a fraction >= 0: reads as (3i)/4, where "3/4i" would read as 3/(4i)
    std::string Imaginary_fraction_text(const num::Fraction& size) {
        std::string text = size.numerator == num::BigInt(1) ? "i" : size.numerator.To_text() + "i";
        if (!num::Is_integer(size)) {
            text += "/" + size.denominator.To_text();
        }
        return text;
    }

    // "1/3 - 2i/3": exact fractions, so it can be typed in again
    std::string Fraction_complex_text(const num::Complex& value) {
        const num::Number& real = value.Get_real();
        const std::string size = Imaginary_fraction_text(num::Abs(value.Get_imaginary()).Get_fraction());
        const std::string real_text = real.Is_zero() ? "" : num::To_text(real.Get_fraction());
        const bool negative = value.Get_imaginary().Sign() < 0;
        if (real_text.empty()) {
            return (negative ? "-" : "") + size;
        }
        return real_text + (negative ? " - " : " + ") + size;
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
        } else if (output.show_fraction && number.Has_exact_form()) {
            text += " (" + To_input_text(number.Get_exact_form()) + ")"; // "1.414213562… (Sqrt(2))"
        }
        return output.group_digits ? Group_digits(text) : text;
    }

    std::string Group_digits(std::string_view text) {
        std::string grouped;
        grouped.reserve(text.size() + text.size() / 2);
        std::size_t i = 0;
        while (i < text.size()) {
            if (!Is_digit(text[i])) {
                grouped += text[i];
                i++;
                continue;
            }
            std::size_t end = i;
            while (end < text.size() && Is_digit(text[end])) {
                end++;
            }
            const std::string_view digits = text.substr(i, end - i);
            const char before = i > 0 ? text[i - 1] : ' ';
            const char before_that = i > 1 ? text[i - 2] : ' ';
            const bool exponent = before == 'e' || ((before == '+' || before == '-') && before_that == 'e');
            if (exponent) {
                grouped += digits;
            } else if (before == '.') {
                for (std::size_t k = 0; k < digits.size(); k++) { // After the point: in fives from the left
                    if (k > 0 && k % 5 == 0) {
                        grouped += GROUP_SPACE;
                    }
                    grouped += digits[k];
                }
            } else {
                for (std::size_t k = 0; k < digits.size(); k++) { // The whole part: in threes from the right
                    if (digits.size() > 4 && k > 0 && (digits.size() - k) % 3 == 0) {
                        grouped += GROUP_SPACE;
                    }
                    grouped += digits[k];
                }
            }
            i = end;
        }
        return grouped;
    }

    std::string Remove_digit_groups(std::string_view text) {
        std::string plain;
        plain.reserve(text.size());
        std::size_t i = 0;
        while (i < text.size()) {
            if (text.substr(i, GROUP_SPACE.size()) == GROUP_SPACE) {
                i += GROUP_SPACE.size();
                continue;
            }
            plain += text[i];
            i++;
        }
        return plain;
    }

    std::string To_input_text(const Number& number, const dNumber::Precision& precision) {
        if (number.Is_zero()) {
            return "0";
        }
        if (number.Is_exact() && number.Is_fraction()) {
            return To_text(number.Get_fraction());
        }
        if (number.Has_exact_form()) {
            return To_input_text(number.Get_exact_form());
        }
        // An exact decimal has every digit it shows; a rounded one N
        const std::int64_t count = number.Is_exact()
            ? std::max<std::int64_t>(1, static_cast<std::int64_t>(number.Get_decimal().mantissa.Digit_count()))
            : precision.significant_digits;
        Shown_digits shown = Get_shown_digits(number, count);
        dNumber::Output_settings plain;
        plain.notation = Notation::PLAIN; // Scientific only where plain text would need made-up or very many zeros
        const bool scientific = Use_scientific(shown, plain, count);
        shown.cut = false; // No "…": the text is a value to type in, with every digit that is known
        return (number.Sign() < 0 ? "-" : "") + (scientific ? Scientific_text(shown) : Plain_text(shown));
    }

    std::string To_text(const Fraction& value) {
        if (Is_integer(value)) {
            return value.numerator.To_text();
        }
        return value.numerator.To_text() + "/" + value.denominator.To_text();
    }

    std::string To_text(const Complex& value, const dNumber::Output_settings& output, const dNumber::Precision& precision) {
        dNumber::Output_settings parts = output;
        parts.show_fraction = false;
        const Number& real = value.Get_real();
        const Number& imaginary = value.Get_imaginary();
        std::string text = real.Is_zero() ? "" : To_text(real, parts, precision);
        text += Imaginary_text(To_text(Abs(imaginary), parts, precision), imaginary.Sign() < 0, !text.empty());
        const auto short_fraction = [&](const Number& part) {
            if (part.Is_zero()) {
                return true;
            }
            const auto limit = static_cast<std::uint64_t>(output.output_digits);
            return part.Is_fraction() && part.Get_fraction().numerator.Digit_count() <= limit
                && part.Get_fraction().denominator.Digit_count() <= limit;
        };
        if (output.show_fraction && text.find(ELLIPSIS) != std::string::npos && short_fraction(real) && short_fraction(imaginary)) {
            text += " (" + Fraction_complex_text(value) + ")";
        } else if (output.show_fraction && value.Is_exact_value() && (real.Has_exact_form() || imaginary.Has_exact_form())) {
            text += " (" + To_input_text(value, precision) + ")";
        }
        return text;
    }

    std::string To_input_text(const Complex& value, const dNumber::Precision& precision) {
        const Number& real = value.Get_real();
        const Number& imaginary = value.Get_imaginary();
        if (imaginary.Is_exact() && imaginary.Is_fraction() && (real.Is_zero() || (real.Is_exact() && real.Is_fraction()))) {
            return Fraction_complex_text(value);
        }
        const std::string real_text = real.Is_zero() ? "" : To_input_text(real, precision);
        if (imaginary.Has_exact_form() || (imaginary.Is_exact() && imaginary.Is_fraction())) {
            const std::string size = imaginary.Has_exact_form() ? Imaginary_form_text(Abs(imaginary).Get_exact_form())
                                                                : Imaginary_fraction_text(Abs(imaginary).Get_fraction());
            if (real_text.empty()) {
                return (imaginary.Sign() < 0 ? "-" : "") + size;
            }
            return real_text + (imaginary.Sign() < 0 ? " - " : " + ") + size;
        }
        return real_text + Imaginary_text(To_input_text(Abs(imaginary), precision), imaginary.Sign() < 0, !real_text.empty());
    }
}
