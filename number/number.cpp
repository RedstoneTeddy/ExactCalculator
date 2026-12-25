#include "number.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

// "Library-private" functions
namespace {
    using num::BigInt;
    using num::Decimal;
    using num::Fraction;
    using num::Number;
    using num::Rounded_decimal;

    Rounded_decimal To_decimal(const Number& value, std::int64_t digits) {
        if (value.Is_fraction()) {
            return num::Fraction_to_decimal(value.Get_fraction(), digits);
        }
        return num::Make_decimal(value.Get_decimal().mantissa, value.Get_decimal().exponent, digits);
    }

    // Both fractions: calculate exactly. Otherwise both become decimals, and the result is rounded.
    template <typename FractionOperation, typename DecimalOperation>
    Number Combine(const Number& a, const Number& b, const dNumber::Precision& precision,
                   FractionOperation fraction_operation, DecimalOperation decimal_operation) {
        const bool exact = a.Is_exact() && b.Is_exact();
        if (a.Is_fraction() && b.Is_fraction()) {
            return Number::From_fraction(fraction_operation(a.Get_fraction(), b.Get_fraction()), precision, exact);
        }
        const std::int64_t digits = precision.Working_digits();
        const Rounded_decimal decimal_a = To_decimal(a, digits);
        const Rounded_decimal decimal_b = To_decimal(b, digits);
        const Rounded_decimal result = decimal_operation(decimal_a.value, decimal_b.value, digits);
        return Number::From_decimal(result.value, exact && !decimal_a.lost && !decimal_b.lost && !result.lost);
    }

    // a op b with exact forms, when one of them has a form and both are exact values (number.hpp). Nothing when that
    // is not so, or when the result does not fit into a form: then the caller rounds, like for any decimal.
    // The digits come from the digits of a and b; only when a sum cancels digits at the front (Sqrt(2) + 1 - Sqrt(2)
    // would not, but 1000001*Sqrt(2) - 1414215*Sqrt(1) nearly does), they are calculated again from the form.
    template <typename FormOperation, typename DecimalOperation>
    std::optional<Number> Combine_forms(const Number& a, const Number& b, const dNumber::Precision& precision,
                                        FormOperation form_operation, DecimalOperation decimal_operation, bool can_cancel) {
        if (!a.Has_exact_form() && !b.Has_exact_form()) {
            return std::nullopt;
        }
        const std::optional<num::Exact_form> form_a = num::Exact_form_of(a);
        const std::optional<num::Exact_form> form_b = num::Exact_form_of(b);
        if (!form_a || !form_b) {
            return std::nullopt;
        }
        const std::optional<num::Exact_form> result = form_operation(*form_a, *form_b);
        const std::int64_t digits = precision.Working_digits();
        if (!result || result->Longest_coefficient() > digits) {
            return std::nullopt;
        }
        if (const std::optional<Fraction> fraction = result->To_fraction()) {
            return Number::From_fraction(*fraction, precision);
        }
        const Decimal decimal_a = To_decimal(a, digits).value;
        const Decimal decimal_b = To_decimal(b, digits).value;
        const Decimal value = decimal_operation(decimal_a, decimal_b, digits).value;
        const auto top = [](const Decimal& d) { return d.mantissa.Is_zero() ? std::numeric_limits<std::int64_t>::min() : num::Top_digit_position(d); };
        if (can_cancel && (value.mantissa.Is_zero() || top(value) < std::max(top(decimal_a), top(decimal_b)) - 2)) {
            return Number::From_exact_form(*result, precision);
        }
        return Number::From_exact_form(*result, value);
    }

    // The exact value of a number as a fraction. Decimals far from 1 would need huge numbers, so this has a limit.
    Fraction To_exact_fraction(const Number& value, const dNumber::Precision& precision) {
        if (value.Is_fraction()) {
            return value.Get_fraction();
        }
        return num::Decimal_to_fraction(value.Get_decimal(), 4 * precision.Working_digits() + 1000);
    }

    // Compares |f| and |d| roughly by the position of their first digit. 0 when they are too close to tell.
    int Compare_magnitude_roughly(const Fraction& f, const Decimal& d) {
        // A fraction p/q, where p has P and q has Q digits, has its first digit at position P-Q-1 or P-Q
        const auto estimate = static_cast<std::int64_t>(f.numerator.Digit_count()) - static_cast<std::int64_t>(f.denominator.Digit_count());
        const std::int64_t top = num::Top_digit_position(d);
        if (top >= estimate + 1) {
            return -1;
        }
        if (top <= estimate - 2) {
            return 1;
        }
        return 0;
    }

    int Compare_fraction_with_decimal(const Fraction& f, const Decimal& d) {
        const int sign_f = f.numerator.Sign();
        const int sign_d = d.mantissa.Sign();
        if (sign_f != sign_d) {
            return sign_f < sign_d ? -1 : 1;
        }
        if (sign_f == 0) {
            return 0;
        }
        const int rough = Compare_magnitude_roughly(f, d);
        if (rough != 0) {
            return rough * sign_f;
        }
        // p/q against m * 10^e is p against m * q * 10^e (q is positive). The numbers are close, so the power of ten
        // is not much bigger than p, q or m.
        BigInt left = f.numerator;
        BigInt right = d.mantissa * f.denominator;
        if (d.exponent >= 0) {
            right = right.Multiply_pow10(static_cast<std::uint64_t>(d.exponent));
        } else {
            left = left.Multiply_pow10(static_cast<std::uint64_t>(-d.exponent));
        }
        const std::strong_ordering order = left <=> right;
        if (order < 0) {
            return -1;
        }
        return order > 0 ? 1 : 0;
    }

    bool Is_even_integer(const Number& value) {
        if (value.Is_fraction()) {
            return value.Get_fraction().numerator.Is_even();
        }
        const Decimal& decimal = value.Get_decimal();
        return decimal.exponent > 0 || decimal.mantissa.Is_even(); // A multiple of 10 is even
    }

    std::uint64_t Count_digits(std::uint64_t value) {
        std::uint64_t digits = 1;
        while (value >= 10) {
            value /= 10;
            digits++;
        }
        return digits;
    }

    // base^exponent with decimals. Every multiplication rounds, and the errors add up, so this works with a few more
    // digits: about one per digit of the exponent.
    Rounded_decimal Power_of_decimal(const Number& base, std::int64_t exponent, std::int64_t digits) {
        const std::uint64_t count = exponent < 0 ? 0 - static_cast<std::uint64_t>(exponent) : static_cast<std::uint64_t>(exponent);
        const std::int64_t working = digits + static_cast<std::int64_t>(Count_digits(count)) + 3;

        Rounded_decimal square = To_decimal(base, working);
        bool lost = square.lost;
        Decimal result{BigInt(1), 0};
        for (std::uint64_t rest = count; rest != 0; rest /= 2) {
            if (rest % 2 == 1) {
                const Rounded_decimal product = num::Multiply(result, square.value, working);
                result = product.value;
                lost = lost || product.lost;
            }
            if (rest > 1) {
                square = num::Multiply(square.value, square.value, working);
                lost = lost || square.lost;
            }
        }
        if (exponent < 0) {
            const Rounded_decimal inverse = num::Divide(Decimal{BigInt(1), 0}, result, working);
            result = inverse.value;
            lost = lost || inverse.lost;
        }
        return num::Make_decimal(result.mantissa, result.exponent, digits, lost);
    }

    // number_is_zero: 0e99999999999999999999 is just 0, so then the size of the exponent does not matter
    std::int64_t Parse_exponent(std::string_view text, bool number_is_zero) {
        const bool negative = !text.empty() && text[0] == '-';
        if (!text.empty() && (text[0] == '+' || text[0] == '-')) {
            text.remove_prefix(1);
        }
        // from_chars would also accept a second sign ("1e+-5"), so check that only digits follow
        if (text.empty() || !std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; })) {
            throw std::runtime_error("The exponent after \"e\" is not a whole number");
        }
        if (number_is_zero) {
            return 0;
        }
        std::int64_t value = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error == std::errc::result_out_of_range || value > num::MAX_DECIMAL_EXPONENT) {
            throw std::runtime_error(negative ? num::TOO_SMALL_MESSAGE : num::TOO_BIG_MESSAGE);
        }
        return negative ? -value : value;
    }

    // value = mantissa * 10^exponent, exactly as written
    struct Parsed_text {
        BigInt mantissa;
        std::int64_t exponent = 0;
    };

    // "-12.5e3": a sign, digits with an optional point, and an optional exponent
    Parsed_text Parse_number_text(std::string_view text) {
        const std::string original(text);
        const bool negative = !text.empty() && text[0] == '-';
        if (!text.empty() && (text[0] == '-' || text[0] == '+')) {
            text.remove_prefix(1);
        }

        std::string digits;
        std::int64_t digits_after_point = 0;
        bool has_point = false;
        std::size_t i = 0;
        for (; i < text.size(); i++) {
            const char c = text[i];
            if (c == '.' && !has_point) {
                has_point = true;
            } else if (c >= '0' && c <= '9') {
                digits += c;
                digits_after_point += has_point ? 1 : 0;
            } else {
                break;
            }
        }
        const bool has_exponent = i < text.size() && (text[i] == 'e' || text[i] == 'E');
        if (digits.empty() || (i < text.size() && !has_exponent)) {
            throw std::runtime_error("\"" + original + "\" is not a number");
        }

        Parsed_text result;
        result.mantissa = BigInt::From_text(digits);
        result.exponent = (has_exponent ? Parse_exponent(text.substr(i + 1), result.mantissa.Is_zero()) : 0) - digits_after_point;
        if (negative) {
            result.mantissa = -result.mantissa;
        }
        return result;
    }

    // A whole exponent beyond 10^17 (positive or negative)
    bool Is_huge_exponent(const Number& exponent) {
        if (!exponent.Is_fraction()) {
            return num::Top_digit_position(exponent.Get_decimal()) > 17;
        }
        const BigInt& value = exponent.Get_fraction().numerator;
        return !value.Fits_int64() || value.Abs() > BigInt(100'000'000'000'000'000);
    }

    // The exact power, when the result is not much longer than the working digits. Otherwise nothing.
    std::optional<Fraction> Exact_power(const Fraction& base, std::int64_t count, std::int64_t working_digits) {
        const std::uint64_t times = count < 0 ? 0 - static_cast<std::uint64_t>(count) : static_cast<std::uint64_t>(count);
        const double longest = std::max(base.numerator.Log10_abs(), base.denominator.Log10_abs());
        if (longest * static_cast<double>(times) > static_cast<double>(working_digits) + 2.0) {
            return std::nullopt;
        }
        BigInt top = num::Power(base.numerator, times);
        BigInt bottom = num::Power(base.denominator, times);
        if (count < 0) {
            std::swap(top, bottom);
            return num::Make_fraction(top, bottom); // Moves the sign of a negative base to the top
        }
        return Fraction{std::move(top), std::move(bottom)};
    }
}


namespace num {

    Number Number::From_int(std::int64_t value) {
        Number result;
        result.value = Make_fraction(BigInt(value));
        return result;
    }

    Number Number::From_fraction(const Fraction& value, const dNumber::Precision& precision, bool exact) {
        const std::int64_t digits = precision.Working_digits();
        const auto longest = static_cast<std::int64_t>(std::max(value.numerator.Digit_count(), value.denominator.Digit_count()));
        if (longest > digits) {
            const Rounded_decimal rounded = Fraction_to_decimal(value, digits);
            return From_decimal(rounded.value, exact && !rounded.lost);
        }
        Number result;
        result.value = value;
        result.exact = exact;
        return result;
    }

    Number Number::From_exact_form(const Exact_form& form, const dNumber::Precision& precision) {
        if (const std::optional<Fraction> fraction = form.To_fraction()) {
            return From_fraction(*fraction, precision);
        }
        const std::int64_t digits = precision.Working_digits();
        const Decimal value = Evaluate(form, digits);
        if (form.Longest_coefficient() > digits) {
            return From_decimal(value, false);
        }
        return From_exact_form(form, value);
    }

    Number Number::From_exact_form(const Exact_form& form, const Decimal& digits) {
        if (const std::optional<Fraction> fraction = form.To_fraction()) {
            Number result;
            result.value = *fraction;
            return result;
        }
        Number result = From_decimal(digits, false);
        result.form = std::make_shared<const Exact_form>(form);
        return result;
    }

    Number Number::From_decimal(const Decimal& value, bool exact) {
        // Normalize (without rounding), in case the decimal was not made by Make_decimal: Decimal{10, -1} is 1e0
        const auto digits = std::max<std::int64_t>(1, static_cast<std::int64_t>(value.mantissa.Digit_count()));
        Number result;
        result.value = Make_decimal(value.mantissa, value.exponent, digits).value;
        result.exact = exact;
        return result;
    }

    Number Number::From_text(std::string_view text, const dNumber::Precision& precision) {
        auto [mantissa, exponent] = Parse_number_text(text);
        if (mantissa.Is_zero()) {
            return Number();
        }
        // "0.5000000000" is 5e-1: zeros at the end must not make it look longer than it is
        const std::uint64_t zeros = mantissa.Trailing_zero_digits();
        mantissa = mantissa.Cut_low_digits(zeros).kept;
        exponent += static_cast<std::int64_t>(zeros);

        // A fraction if that is not too long, otherwise a decimal (rounded, if it has too many digits)
        const std::int64_t working = precision.Working_digits();
        const auto mantissa_digits = static_cast<std::int64_t>(mantissa.Digit_count());
        if (exponent >= 0 && mantissa_digits + exponent <= working) {
            return From_fraction(Make_fraction(mantissa.Multiply_pow10(static_cast<std::uint64_t>(exponent))), precision);
        }
        if (exponent < 0 && mantissa_digits <= working && -exponent < working) {
            return From_fraction(Make_fraction(mantissa, BigInt::Power_of_ten(static_cast<std::uint64_t>(-exponent))), precision);
        }
        const Rounded_decimal rounded = Make_decimal(mantissa, exponent, working);
        return From_decimal(rounded.value, !rounded.lost);
    }

    bool Number::Is_zero() const {
        return this->Sign() == 0;
    }

    int Number::Sign() const {
        if (this->Is_fraction()) {
            return this->Get_fraction().numerator.Sign();
        }
        return this->Get_decimal().mantissa.Sign();
    }

    bool Number::Is_integer() const {
        if (this->form) {
            return false; // A form is never a whole number: whole numbers are fractions
        }
        if (this->Is_fraction()) {
            return num::Is_integer(this->Get_fraction());
        }
        return num::Is_integer(this->Get_decimal());
    }

    double Number::To_double() const {
        // 20 digits are more than a double has. strtod rounds the text to the nearest double.
        const Rounded_decimal rounded = To_decimal(*this, 20);
        const std::string text = rounded.value.mantissa.To_text() + "e" + std::to_string(rounded.value.exponent);
        return std::strtod(text.c_str(), nullptr);
    }

    Number Number::Negated() const {
        Number result = *this;
        if (this->Is_fraction()) {
            result.value = num::Negate(this->Get_fraction());
        } else {
            result.value = num::Negate(this->Get_decimal());
        }
        if (this->form) {
            result.form = std::make_shared<const Exact_form>(num::Negate(*this->form));
        }
        return result;
    }

    Number Number::Not_exact() const {
        Number result = *this;
        result.exact = false;
        result.form = nullptr;
        return result;
    }

    Number Negate(const Number& value) {
        return value.Negated();
    }

    Number Abs(const Number& value) {
        return value.Sign() < 0 ? Negate(value) : value;
    }

    std::optional<Exact_form> Exact_form_of(const Number& value) {
        if (value.Has_exact_form()) {
            return value.Get_exact_form();
        }
        if (value.Is_exact() && value.Is_fraction()) {
            return Exact_form::From_fraction(value.Get_fraction());
        }
        return std::nullopt;
    }

    Number Add(const Number& a, const Number& b, const dNumber::Precision& precision) {
        if (std::optional<Number> result = Combine_forms(a, b, precision,
                [](const Exact_form& x, const Exact_form& y) { return Add(x, y); },
                [](const Decimal& x, const Decimal& y, std::int64_t digits) { return Add(x, y, digits); }, true)) {
            return *result;
        }
        return Combine(a, b, precision,
            [](const Fraction& x, const Fraction& y) { return Add(x, y); },
            [](const Decimal& x, const Decimal& y, std::int64_t digits) { return Add(x, y, digits); });
    }

    Number Subtract(const Number& a, const Number& b, const dNumber::Precision& precision) {
        if (std::optional<Number> result = Combine_forms(a, b, precision,
                [](const Exact_form& x, const Exact_form& y) { return Subtract(x, y); },
                [](const Decimal& x, const Decimal& y, std::int64_t digits) { return Subtract(x, y, digits); }, true)) {
            return *result;
        }
        return Combine(a, b, precision,
            [](const Fraction& x, const Fraction& y) { return Subtract(x, y); },
            [](const Decimal& x, const Decimal& y, std::int64_t digits) { return Subtract(x, y, digits); });
    }

    Number Multiply(const Number& a, const Number& b, const dNumber::Precision& precision) {
        if (std::optional<Number> result = Combine_forms(a, b, precision,
                [](const Exact_form& x, const Exact_form& y) { return Multiply(x, y); },
                [](const Decimal& x, const Decimal& y, std::int64_t digits) { return Multiply(x, y, digits); }, false)) {
            return *result;
        }
        return Combine(a, b, precision,
            [](const Fraction& x, const Fraction& y) { return Multiply(x, y); },
            [](const Decimal& x, const Decimal& y, std::int64_t digits) { return Multiply(x, y, digits); });
    }

    Number Divide(const Number& a, const Number& b, const dNumber::Precision& precision) {
        if (b.Is_zero()) {
            throw std::runtime_error("Division by zero");
        }
        if (std::optional<Number> result = Combine_forms(a, b, precision,
                [](const Exact_form& x, const Exact_form& y) { return Divide(x, y); },
                [](const Decimal& x, const Decimal& y, std::int64_t digits) { return Divide(x, y, digits); }, false)) {
            return *result;
        }
        return Combine(a, b, precision,
            [](const Fraction& x, const Fraction& y) { return Divide(x, y); },
            [](const Decimal& x, const Decimal& y, std::int64_t digits) { return Divide(x, y, digits); });
    }

    Number Modulo(const Number& a, const Number& b, const dNumber::Precision& precision) {
        if (b.Is_zero()) {
            throw std::runtime_error("Division by zero (in %)");
        }
        // a - b * floor(a / b), calculated exactly. Decimals are exact values too (m * 10^e), so this works for them
        // as well; only the result is rounded then.
        Fraction x;
        Fraction y;
        try {
            x = To_exact_fraction(a, precision);
            y = To_exact_fraction(b, precision);
        } catch (const std::runtime_error&) {
            throw std::runtime_error("% with numbers this big or this small would need too many digits");
        }
        const Fraction result = Subtract(x, Multiply(Make_fraction(Floor(Divide(x, y))), y));
        const bool exact = a.Is_exact() && b.Is_exact();
        if (a.Is_fraction() && b.Is_fraction()) {
            return Number::From_fraction(result, precision, exact);
        }
        const Rounded_decimal rounded = Fraction_to_decimal(result, precision.Working_digits()); // Never back to a fraction
        return Number::From_decimal(rounded.value, exact && !rounded.lost);
    }

    Number Power(const Number& base, const Number& exponent, const dNumber::Precision& precision) {
        if (!exponent.Is_integer()) {
            throw std::runtime_error("^ with an exponent that is not a whole number is not supported yet");
        }
        const bool exact = base.Is_exact() && exponent.Is_exact();
        // A result of the same kind as the base: a rounded decimal never turns back into a fraction
        const auto same_kind = [&base, &precision](std::int64_t value, bool is_exact) {
            if (base.Is_fraction()) {
                return Number::From_fraction(Make_fraction(BigInt(value)), precision, is_exact);
            }
            return Number::From_decimal(Make_decimal(BigInt(value), 0, 1).value, is_exact);
        };
        if (exponent.Is_zero()) {
            return same_kind(1, exponent.Is_exact()); // x^0 is exactly 1 for every x, also 0^0
        }
        if (base.Is_zero()) {
            if (exponent.Sign() < 0) {
                throw std::runtime_error("Division by zero (0 to a negative power)");
            }
            return same_kind(0, exact);
        }
        if (Compare(Abs(base), Number::From_int(1)) == 0) { // 1 and -1 stay small for every exponent
            const bool negative = base.Sign() < 0 && !Is_even_integer(exponent);
            return same_kind(negative ? -1 : 1, exact);
        }

        if (Is_huge_exponent(exponent)) { // Any other base would go far beyond the largest exponent of a decimal
            const bool grows = (Compare(Abs(base), Number::From_int(1)) > 0) == (exponent.Sign() > 0);
            throw std::runtime_error(grows ? num::TOO_BIG_MESSAGE : num::TOO_SMALL_MESSAGE);
        }
        const std::int64_t count = To_exact_fraction(exponent, precision).numerator.To_int64();

        if (base.Has_exact_form() && exponent.Is_exact()) {
            const std::int64_t working = precision.Working_digits();
            if (const std::optional<Exact_form> form = Power(base.Get_exact_form(), count, working)) {
                if (const std::optional<Fraction> fraction = form->To_fraction()) {
                    return Number::From_fraction(*fraction, precision);
                }
                return Number::From_exact_form(*form, precision); // Digits from the form: no error from the rounded base
            }
        }
        if (base.Is_fraction()) {
            const std::optional<Fraction> result = Exact_power(base.Get_fraction(), count, precision.Working_digits());
            if (result) {
                return Number::From_fraction(*result, precision, exact);
            }
        }
        const Rounded_decimal result = Power_of_decimal(base, count, precision.Working_digits());
        return Number::From_decimal(result.value, exact && !result.lost);
    }

    int Compare(const Number& a, const Number& b) {
        if (a.Has_exact_form() || b.Has_exact_form()) {
            // Exactly: the sign of the difference. Its digits are right also when a and b are very close.
            const std::optional<Exact_form> form_a = Exact_form_of(a);
            const std::optional<Exact_form> form_b = Exact_form_of(b);
            const std::optional<Exact_form> difference = form_a && form_b ? Subtract(*form_a, *form_b) : std::nullopt;
            if (difference) {
                return difference->Is_zero() ? 0 : Evaluate(*difference, 5).mantissa.Sign();
            }
        }
        if (a.Is_fraction() && b.Is_fraction()) {
            return Compare(a.Get_fraction(), b.Get_fraction());
        }
        if (!a.Is_fraction() && !b.Is_fraction()) {
            return Compare(a.Get_decimal(), b.Get_decimal());
        }
        if (a.Is_fraction()) {
            return Compare_fraction_with_decimal(a.Get_fraction(), b.Get_decimal());
        }
        return -Compare_fraction_with_decimal(b.Get_fraction(), a.Get_decimal());
    }
}
