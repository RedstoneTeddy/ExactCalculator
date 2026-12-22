#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../data_classes/data_settings.hpp"

namespace lang {

    // The limits of every number setting, so the commands, the settings window and settings.json all agree
    struct Setting_range {
        std::int32_t minimum;
        std::int32_t maximum;
    };
    constexpr Setting_range SIGNIFICANT_DIGITS_RANGE{1, dNumber::MAX_SIGNIFICANT_DIGITS};
    constexpr Setting_range GUARD_PERCENT_RANGE{0, dNumber::MAX_GUARD_PERCENT};
    constexpr Setting_range OUTPUT_DIGITS_RANGE{1, dNumber::MAX_OUTPUT_DIGITS};
    constexpr Setting_range SCIENTIFIC_LIMIT_RANGE{0, dSettings::MAX_SCIENTIFIC_LIMIT};
    constexpr Setting_range FONT_SIZE_RANGE{dSettings::MIN_FONT_SIZE, dSettings::MAX_FONT_SIZE};
    constexpr Setting_range UI_SCALE_RANGE{dSettings::MIN_UI_SCALE, dSettings::MAX_UI_SCALE};

    // Ctrl + mouse wheel: one step of the wheel is one pixel of font size, within FONT_SIZE_RANGE. A touchpad gives
    // small steps; they are added up in "rest" until they make a whole step. Turning the other way starts from 0.
    std::int32_t Font_size_after_wheel(std::int32_t font_size, float wheel, float& rest);

    // Ready-made values of N for those who do not want to think about digits (the settings window)
    struct Precision_preset {
        const char* name;
        std::int32_t significant_digits;
        const char* description;
    };
    constexpr std::array<Precision_preset, 3> PRECISION_PRESETS = {{
        {"Fast", 16, "16 digits, like a normal calculator. Fast also for big lists and graphs."},
        {"Normal", 100, "100 digits: more than any measurement needs, and still fast"},
        {"Precise", 1000, "1000 digits: for digits of Pi and other experiments. Slower."},
    }};

    // The session value where it is set, the default everywhere else
    dSettings::Effective_settings Get_effective_settings(const dSettings::Calculation_settings& defaults,
                                                         const dSettings::Session_settings& session);

    // "Auto", "Plain", "Scientific" (any case) -> the notation. Nothing for other texts.
    std::optional<dNumber::Notation> Notation_from_text(std::string_view text);
    std::string_view Notation_to_text(dNumber::Notation notation);

    // The File menu shows this many recent sessions
    constexpr std::size_t MAX_RECENT_SESSIONS = 8;
    // Puts "path" first: an older entry with the same text is removed, and the list is cut after MAX_RECENT_SESSIONS.
    // Nothing for "".
    void Add_recent(std::vector<std::string>& recent, const std::string& path);

    // settings.json. Reading never fails: a missing or broken value gets its default, and "problems" says which.
    std::string App_settings_to_json(const dSettings::App_settings& settings);
    dSettings::App_settings App_settings_from_json(std::string_view text, std::vector<std::string>& problems);

    // A missing file gives the default settings without a problem
    dSettings::App_settings Load_app_settings(const std::filesystem::path& path, std::vector<std::string>& problems);
    void Save_app_settings(const dSettings::App_settings& settings, const std::filesystem::path& path); // Throws if it fails
}
