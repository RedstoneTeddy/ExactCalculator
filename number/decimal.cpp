#include "decimal.hpp"

#include <algorithm>
#include <stdexcept>

// "Library-private" functions
namespace {
    using num::BigInt;
    using num::Decimal;

    void Check_exponent(std::int64_t top_digit_position) {
        if (top_digit_position > num::MAX_DECIMAL_EXPONENT) {
            throw std::runtime_error("The number is too big");
        }
        if (top_digit_position < -num::MAX_DECIMAL_EXPONENT) {
            throw std::runtime_error("The number is too small (too close to zero)");
        }
    }

    std::int64_t Digits(const BigInt& value) {
        return static_cast<std::int64_t>(value.Digit_count());
    }

    // Both mantissas with the same exponent (the smaller one), so they can be added or compared digit by digit
    struct Aligned {
        BigInt a;
        BigInt b;
        std::int64_t exponent;
    };

    Aligned Align(const Decimal& a, const Decimal& b) {
        const std::int64_t exponent = std::min(a.exponent, b.exponent);
        return Aligned{
            a.mantissa.Multiply_pow10(static_cast<std::uint64_t>(a.exponent - exponent)),
            b.mantissa.Multiply_pow10(static_cast<std::uint64_t>(b.exponent - exponent)),
            exponent
        };
    }

    int To_int(std::strong_ordering order) {
        if (order < 0) {
            return -1;
        }
        return order > 0 ? 1 : 0;
    }
}


namespace num {

    Rounded_decimal Make_decimal(const BigInt& mantissa, std::int64_t exponent, std::int64_t digits, bool lost_before) {
        if (digits < 1) {
            throw std::runtime_error("A decimal needs at least 1 digit");
        }
        if (mantissa.Is_zero()) {
            return Rounded_decimal{Decimal{}, lost_before};
        }

        Rounded_decimal result{Decimal{mantissa, exponent}, lost_before};
        const std::int64_t extra = Digits(mantissa) - digits;
        if (extra > 0) {
            Cut_result cut = mantissa.Cut_low_digits(static_cast<std::uint64_t>(extra));
            if (cut.first_cut_digit >= 5) { // Away from zero
                cut.kept += BigInt(mantissa.Is_negative() ? -1 : 1);
            }
            result.value.mantissa = std::move(cut.kept);
            result.value.exponent += extra;
            result.lost = result.lost || cut.cut_nonzero;
        }

        // Normalize: no zeros at the end (rounding 9.99 up gives 10.0, which also gets one)
        const std::uint64_t zeros = result.value.mantissa.Trailing_zero_digits();
        if (zeros > 0) {
            result.value.mantissa = result.value.mantissa.Cut_low_digits(zeros).kept;
            result.value.exponent += static_cast<std::int64_t>(zeros);
        }
        Check_exponent(Top_digit_position(result.value));
        return result;
    }

    std::int64_t Top_digit_position(const Decimal& value) {
        if (value.mantissa.Is_zero()) {
            return 0;
        }
        return value.exponent + Digits(value.mantissa) - 1;
    }

    Rounded_decimal Add(const Decimal& a, const Decimal& b, std::int64_t digits) {
        if (a.mantissa.Is_zero()) {
            return Make_decimal(b.mantissa, b.exponent, digits);
        }
        if (b.mantissa.Is_zero()) {
            return Make_decimal(a.mantissa, a.exponent, digits);
        }

        // When one number is far smaller than the other, aligning them would need a huge number of digits (think of
        // 1e1000 + 1e-1000). But then only its sign matters for the rounding: replace it by a single 1 far below
        // every digit of the bigger one and below the rounding position. No rounding limit lies between the two
        // values, so the result rounds the same way.
        const bool a_is_bigger = Top_digit_position(a) >= Top_digit_position(b);
        const Decimal& bigger = a_is_bigger ? a : b;
        Decimal smaller = a_is_bigger ? b : a;
        const std::int64_t limit = std::min(bigger.exponent, Top_digit_position(bigger) - digits - 2);
        if (Top_digit_position(smaller) < limit - 1) {
            smaller = Decimal{BigInt(smaller.mantissa.Is_negative() ? -1 : 1), limit - 2};
        }

        const Aligned aligned = Align(bigger, smaller);
        return Make_decimal(aligned.a + aligned.b, aligned.exponent, digits);
    }

    Rounded_decimal Subtract(const Decimal& a, const Decimal& b, std::int64_t digits) {
        return Add(a, Negate(b), digits);
    }

    Rounded_decimal Multiply(const Decimal& a, const Decimal& b, std::int64_t digits) {
        return Make_decimal(a.mantissa * b.mantissa, a.exponent + b.exponent, digits);
    }

    Rounded_decimal Divide(const Decimal& a, const Decimal& b, std::int64_t digits) {
        if (b.mantissa.Is_zero()) {
            throw std::runtime_error("Division by zero");
        }
        if (a.mantissa.Is_zero()) {
            return Rounded_decimal{};
        }
        // Make the quotient at least digits + 1 long, so the first removed digit is really calculated. Rounding half
        // away from zero only needs that digit; the remainder only tells whether something was lost.
        const std::int64_t shift = std::max<std::int64_t>(0, digits + 2 + Digits(b.mantissa) - Digits(a.mantissa));
        const Division_result division = num::Divide(a.mantissa.Multiply_pow10(static_cast<std::uint64_t>(shift)), b.mantissa);
        return Make_decimal(division.quotient, a.exponent - b.exponent - shift, digits, !division.remainder.Is_zero());
    }

    Rounded_decimal Fraction_to_decimal(const Fraction& value, std::int64_t digits) {
        return Divide(Decimal{value.numerator, 0}, Decimal{value.denominator, 0}, digits);
    }

    Decimal Negate(const Decimal& value) {
        return Decimal{-value.mantissa, value.exponent};
    }

    int Compare(const Decimal& a, const Decimal& b) {
        const int sign_a = a.mantissa.Sign();
        const int sign_b = b.mantissa.Sign();
        if (sign_a != sign_b) {
            return sign_a < sign_b ? -1 : 1;
        }
        if (sign_a == 0) {
            return 0;
        }
        const std::int64_t top_a = Top_digit_position(a);
        const std::int64_t top_b = Top_digit_position(b);
        if (top_a != top_b) { // The one with more digits in front is bigger, unless both are negative
            return (top_a > top_b ? 1 : -1) * sign_a;
        }
        const Aligned aligned = Align(a, b); // Small: both have their first digit at the same position
        return To_int(aligned.a <=> aligned.b);
    }

    bool Is_integer(const Decimal& value) {
        return value.exponent >= 0; // Normalized, so a negative exponent means there are digits after the point
    }

    Fraction Decimal_to_fraction(const Decimal& value, std::int64_t max_digits) {
        if (value.mantissa.Is_zero()) {
            return Fraction{};
        }
        const std::int64_t needed = value.exponent >= 0 ? Top_digit_position(value) + 1 : -value.exponent + 1;
        if (needed > max_digits) {
            throw std::runtime_error("The number is too big or too small to be calculated exactly here");
        }
        if (value.exponent >= 0) {
            return Make_fraction(value.mantissa.Multiply_pow10(static_cast<std::uint64_t>(value.exponent)));
        }
        return Make_fraction(value.mantissa, BigInt::Power_of_ten(static_cast<std::uint64_t>(-value.exponent)));
    }
}
