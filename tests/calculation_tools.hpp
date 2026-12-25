#pragma once

#include <cstdint>
#include <format>
#include <random>
#include <string>
#include <string_view>
#include <utility>

#include "../language/language_error.hpp"
#include "../language/session.hpp"
#include "../number/number_text.hpp"
#include "test_tools.hpp"

// Tools for tests that calculate input lines: power_tests.cpp and trig_tests.cpp

namespace calculation_tests {
    using dNumber::Precision;
    using lang::Session;
    using num::Decimal;
    using num::Number;

    inline const Precision DEFAULT{};    // N = 100, G = 20
    inline const Precision SMALL{20, 5};
    inline const Precision NEAR_ONE{60, 5}; // 65 working digits, so 1 + 10^-50 is not rounded to 1 already
    inline constexpr std::uint64_t SEED = 12345;
    inline const std::string APPROX = "\xE2\x89\x88 ";
    // Behind an error that "Complex results" would turn into a result: Sqrt(-4)
    inline const std::string COMPLEX_HINT(lang::COMPLEX_RESULTS_HINT);

    inline Number Value(std::string_view input, const Precision& precision = DEFAULT) {
        Session session(SEED);
        return session.Calculate(input, precision).value.Get_number();
    }

    // The result text: "= 3/2", "≈ 1.414…", "= [1, 2]"
    inline std::string Result(std::string_view input, const Precision& precision = DEFAULT) {
        Session session(SEED);
        return lang::Result_to_text(session.Calculate(input, precision).value, dNumber::Output_settings{}, precision);
    }

    // Every digit: "3/2", "~2", "2e-150 (decimal)" or "2*Sqrt(2) (form)". "~" means not exact.
    inline std::string Exact(std::string_view input, const Precision& precision = DEFAULT) {
        const Number value = Value(input, precision);
        if (value.Has_exact_form()) {
            return num::To_input_text(value.Get_exact_form()) + " (form)";
        }
        const std::string start = value.Is_exact() ? "" : "~";
        if (value.Is_fraction()) {
            return start + num::To_text(value.Get_fraction());
        }
        return start + value.Get_decimal().mantissa.To_text() + "e" + std::to_string(value.Get_decimal().exponent) + " (decimal)";
    }

    inline std::string Marked_error(std::string_view input, const Precision& precision = DEFAULT) {
        Session session(SEED);
        try {
            session.Calculate(input, precision);
        } catch (const lang::Language_error& e) {
            return lang::Mark_in_input(input, e.Get_span(), e.what());
        }
        return "(no error)";
    }

    // "position+length: reason | ..."
    inline std::string Losses(std::string_view input, const Precision& precision = DEFAULT) {
        Session session(SEED);
        std::string text;
        for (const dLanguage::Loss& loss : session.Calculate(input, precision).losses) {
            text += std::format("{}{}+{}: {}", text.empty() ? "" : " | ", loss.span.position, loss.span.length, loss.reason);
        }
        return text;
    }

    // The shown digits with D digits, without "…"
    inline std::string Digits(std::string_view input, const Precision& precision, int digits) {
        dNumber::Output_settings output;
        output.output_digits = digits;
        const Number value = Value(input, precision);
        output.show_fraction = !value.Has_exact_form(); // Only the digits, not "(Sqrt(2))"
        std::string text = num::To_text(value, output, precision);
        if (const auto at = text.find(num::ELLIPSIS); at != std::string::npos) {
            text.erase(at, num::ELLIPSIS.size());
        }
        return text;
    }

    inline Decimal To_decimal(const Number& value, std::int64_t digits) {
        if (value.Is_fraction()) {
            return num::Fraction_to_decimal(value.Get_fraction(), digits).value;
        }
        return num::Make_decimal(value.Get_decimal().mantissa, value.Get_decimal().exponent, digits).value;
    }

    // How many first digits a and b have in common: about -log10(|a - b| / |a|)
    inline std::int64_t Same_digits(const Decimal& a, const Decimal& b) {
        const Decimal difference = num::Subtract(a, b, 10).value;
        if (difference.mantissa.Is_zero()) {
            return 1'000'000;
        }
        return num::Top_digit_position(a) - num::Top_digit_position(difference);
    }

    // A random number text like "123456789012e-5" (a whole number with that many digits, times a power of ten),
    // and the same as a double
    inline std::pair<std::string, double> Random_number(std::mt19937_64& random, int mantissa_digits, int min_exponent, int max_exponent) {
        std::string digits = std::to_string(Random_int(random, 1, 9));
        for (int i = 1; i < mantissa_digits; i++) {
            digits += static_cast<char>('0' + Random_int(random, 0, 9));
        }
        const std::string text = digits + "e" + std::to_string(Random_int(random, min_exponent, max_exponent));
        return {text, std::stod(text)};
    }
}
