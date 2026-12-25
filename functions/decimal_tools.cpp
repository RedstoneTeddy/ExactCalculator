#include "decimal_tools.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace fn {

    std::int64_t Count_digits(std::uint64_t value) {
        std::int64_t digits = 1;
        while (value >= 10) {
            value /= 10;
            digits++;
        }
        return digits;
    }

    std::uint64_t Magnitude(std::int64_t value) {
        return value < 0 ? 0 - static_cast<std::uint64_t>(value) : static_cast<std::uint64_t>(value);
    }

    std::int64_t Digits_before_point(double value) {
        value = std::fabs(value);
        if (!std::isfinite(value) || value >= 1e19) {
            return 20;
        }
        return value < 1.0 ? 0 : Count_digits(static_cast<std::uint64_t>(value));
    }

    num::Decimal Whole(std::int64_t value) {
        return num::Make_decimal(num::BigInt(value), 0, 20).value;
    }

    num::Decimal Add_d(const num::Decimal& a, const num::Decimal& b, std::int64_t digits) {
        return num::Add(a, b, digits).value;
    }

    num::Decimal Subtract_d(const num::Decimal& a, const num::Decimal& b, std::int64_t digits) {
        return num::Subtract(a, b, digits).value;
    }

    num::Decimal Multiply_d(const num::Decimal& a, const num::Decimal& b, std::int64_t digits) {
        return num::Multiply(a, b, digits).value;
    }

    num::Decimal Divide_d(const num::Decimal& a, const num::Decimal& b, std::int64_t digits) {
        return num::Divide(a, b, digits).value;
    }

    num::Decimal Round_d(const num::Decimal& value, std::int64_t digits) {
        return num::Make_decimal(value.mantissa, value.exponent, digits).value;
    }

    num::Decimal To_decimal(const num::Number& value, std::int64_t digits) {
        if (value.Is_fraction()) {
            return num::Fraction_to_decimal(value.Get_fraction(), digits).value;
        }
        // An exact form gives as many digits as wanted, not only the ones the number keeps
        if (value.Has_exact_form() && digits > static_cast<std::int64_t>(value.Get_decimal().mantissa.Digit_count())) {
            return num::Evaluate(value.Get_exact_form(), digits);
        }
        return Round_d(value.Get_decimal(), digits);
    }

    double Log10_abs(const num::Decimal& value) {
        return value.mantissa.Log10_abs() + static_cast<double>(value.exponent);
    }

    double To_double(const num::Decimal& value) {
        if (value.mantissa.Is_zero()) {
            return 0.0;
        }
        const double log10_value = Log10_abs(value);
        const double sign = value.mantissa.Is_negative() ? -1.0 : 1.0;
        if (log10_value > 308.0) {
            return sign * std::numeric_limits<double>::infinity();
        }
        if (log10_value < -300.0) {
            return 0.0;
        }
        return sign * std::pow(10.0, log10_value);
    }

    num::Decimal From_log10(double log10_value) {
        const double whole = std::floor(log10_value);
        const auto mantissa = static_cast<std::int64_t>(std::llround(std::pow(10.0, log10_value - whole) * 1e15));
        return num::Make_decimal(num::BigInt(mantissa), static_cast<std::int64_t>(whole) - 15, 16).value;
    }

    num::Decimal From_double(double value) {
        if (!std::isfinite(value) || std::fabs(value) < 1e-280) {
            return num::Decimal{};
        }
        const num::Decimal magnitude = From_log10(std::log10(std::fabs(value)));
        return value < 0 ? num::Negate(magnitude) : magnitude;
    }

    std::vector<std::int64_t> Newton_steps(std::int64_t target, std::int64_t start, std::int64_t lost) {
        std::vector<std::int64_t> steps;
        for (std::int64_t digits = target; digits > start; digits = (digits + lost + 1) / 2 + 1) {
            steps.push_back(digits);
        }
        std::ranges::reverse(steps);
        steps.push_back(target);
        return steps;
    }

    std::int64_t Series_digits(std::int64_t digits) {
        return digits + Count_digits(static_cast<std::uint64_t>(digits)) + 5;
    }
}
