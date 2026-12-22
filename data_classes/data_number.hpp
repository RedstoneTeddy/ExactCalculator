#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

// Settings of the number core: how many digits are calculated and how results are shown

namespace dNumber {

    // Precision of one calculation. Passed to every operation, never global.
    struct Precision {
        std::int32_t significant_digits = 100; // N: digits the user can trust
        std::int32_t guard_digits = 20;        // G: extra hidden digits, so rounding errors do not reach the N digits
        // Real numbers may give complex results: Sqrt(-4) = 2i, Ln(-1) = Pi i. Otherwise those are errors. With i,
        // complex numbers always work. (Not a precision, but it travels with it into every calculation.)
        bool complex_results = false;

        // Every decimal is calculated with this many digits
        std::int64_t Working_digits() const {
            return static_cast<std::int64_t>(this->significant_digits) + this->guard_digits;
        }
    };

    // G is set as a percentage of N, but never fewer than this, so a small N still has some guard digits
    constexpr std::int32_t MINIMUM_GUARD_DIGITS = 5;

    // Limits, so a typo like 10000000000 digits can not make the program hang or run out of memory.
    // A million digits already take minutes for a single division.
    constexpr std::int32_t MAX_SIGNIFICANT_DIGITS = 1'000'000;
    constexpr std::int32_t MAX_GUARD_PERCENT = 1000;
    constexpr std::int32_t MAX_OUTPUT_DIGITS = 1'000'000;

    inline Precision Make_precision(std::int32_t significant_digits, std::int32_t guard_percent) {
        if (significant_digits < 1 || significant_digits > MAX_SIGNIFICANT_DIGITS) {
            throw std::runtime_error("The number of digits must be from 1 to " + std::to_string(MAX_SIGNIFICANT_DIGITS));
        }
        if (guard_percent < 0 || guard_percent > MAX_GUARD_PERCENT) {
            throw std::runtime_error("The guard digits must be from 0 to " + std::to_string(MAX_GUARD_PERCENT) + " %");
        }
        const std::int64_t guard = static_cast<std::int64_t>(significant_digits) * guard_percent / 100;
        return Precision{significant_digits, static_cast<std::int32_t>(std::max<std::int64_t>(guard, MINIMUM_GUARD_DIGITS))};
    }

    enum class Notation { AUTO, PLAIN, SCIENTIFIC, COUNT };
    constexpr std::array<std::string_view, static_cast<std::size_t>(Notation::COUNT)> NOTATION_NAMES = {
        "Auto", "Plain", "Scientific"
    };

    // How a result is shown. Independent of the precision it was calculated with.
    struct Output_settings {
        std::int32_t output_digits = 10;      // D: shown significant digits (rounded values never show more than N)
        Notation notation = Notation::AUTO;
        std::int32_t scientific_from = 9;     // a: in AUTO, scientific from 10^a
        std::int32_t scientific_below = 9;    // b: in AUTO, scientific below 10^-b
        bool show_fraction = true;            // "0.3333333333… (1/3)"
        bool group_digits = false;            // "3.14159 26535 89793" (num::Group_digits)
        bool operator==(const Output_settings& other) const = default;
    };
}
