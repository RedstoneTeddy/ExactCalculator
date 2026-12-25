#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "data_number.hpp"

// Settings of the program and of one session (docs/PLAN.md, section 6.1)

namespace dSettings {

    // a and b of the AUTO notation: more would not change anything, because plain text has at most 1000 zeros
    constexpr std::int32_t MAX_SCIENTIFIC_LIMIT = 1000;

    constexpr std::int32_t MIN_FONT_SIZE = 8;
    constexpr std::int32_t MAX_FONT_SIZE = 72;
    constexpr std::int32_t MIN_UI_SCALE = 50; // Percent
    constexpr std::int32_t MAX_UI_SCALE = 300;

    // How every calculation is done and shown, unless a session sets its own value
    struct Calculation_settings {
        std::int32_t significant_digits = 100; // N
        std::int32_t guard_percent = 20;       // G, in percent of N
        dNumber::Output_settings output;
        bool show_time = false;                // The time of the calculation behind every result
        bool complex_results = false;          // Sqrt(-4) = 2i instead of an error (dNumber::Precision)
        bool operator==(const Calculation_settings& other) const = default;
    };

    // The own values of one session. Empty means "use the default".
    struct Session_settings {
        std::optional<std::int32_t> significant_digits;
        std::optional<std::int32_t> guard_percent;
        std::optional<std::int32_t> output_digits;
        std::optional<dNumber::Notation> notation;
        std::optional<std::int32_t> scientific_from;
        std::optional<std::int32_t> scientific_below;
        std::optional<bool> show_fraction;
        std::optional<bool> group_digits;
        std::optional<bool> show_time;
        std::optional<bool> complex_results;
        bool operator==(const Session_settings& other) const = default;
    };

    // What a calculation really uses: the session value if set, otherwise the default
    struct Effective_settings {
        std::int32_t significant_digits = 100;
        std::int32_t guard_percent = 20;
        dNumber::Precision precision;
        dNumber::Output_settings output;
        bool show_time = false;
    };

    // Everything in settings.json
    struct App_settings {
        Calculation_settings defaults;
        std::int32_t font_size = 18;
        std::int32_t ui_scale = 100; // Percent, on top of the scale of the operating system
        bool light_theme = false;
        bool textbook_math = true; // Older inputs and results with stacked fractions, raised powers and root signs
        bool restore_tabs = true;                 // Open the tabs of the last time again at the start
        std::vector<std::string> recent_sessions; // Paths of the last saved or loaded files, newest first
        bool operator==(const App_settings& other) const = default;
    };
}
