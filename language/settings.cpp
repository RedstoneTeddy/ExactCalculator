#include "settings.hpp"

#include <algorithm>

#include "json.hpp"

#include "../utilities/file_handler.hpp"

// "Library-private" functions
namespace {
    using nlohmann::json;

    constexpr int SETTINGS_VERSION = 1;

    bool Equal_ignoring_case(std::string_view a, std::string_view b) {
        return std::ranges::equal(a, b, [](char x, char y) {
            const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
            return lower(x) == lower(y);
        });
    }

    // Reads one whole number from "object[key]" into "value", if it is there, a number and in its range
    void Read_integer(const json& object, std::string_view key, lang::Setting_range range, std::int32_t& value,
                      std::vector<std::string>& problems) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return;
        }
        if (!found->is_number_integer() || *found < range.minimum || *found > range.maximum) {
            problems.push_back(std::string(key) + " must be a whole number from " + std::to_string(range.minimum)
                               + " to " + std::to_string(range.maximum) + ", the default is used");
            return;
        }
        value = found->get<std::int32_t>();
    }

    void Read_bool(const json& object, std::string_view key, bool& value, std::vector<std::string>& problems) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return;
        }
        if (!found->is_boolean()) {
            problems.push_back(std::string(key) + " must be true or false, the default is used");
            return;
        }
        value = found->get<bool>();
    }

    void Read_notation(const json& object, std::string_view key, dNumber::Notation& value, std::vector<std::string>& problems) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return;
        }
        const std::optional<dNumber::Notation> notation = found->is_string()
            ? lang::Notation_from_text(found->get<std::string>()) : std::nullopt;
        if (!notation) {
            problems.push_back(std::string(key) + " must be \"Auto\", \"Plain\" or \"Scientific\", the default is used");
            return;
        }
        value = *notation;
    }

    void Read_calculation_settings(const json& object, dSettings::Calculation_settings& settings, std::vector<std::string>& problems) {
        Read_integer(object, "significant_digits", lang::SIGNIFICANT_DIGITS_RANGE, settings.significant_digits, problems);
        Read_integer(object, "guard_percent", lang::GUARD_PERCENT_RANGE, settings.guard_percent, problems);
        Read_integer(object, "output_digits", lang::OUTPUT_DIGITS_RANGE, settings.output.output_digits, problems);
        Read_notation(object, "notation", settings.output.notation, problems);
        Read_integer(object, "scientific_from", lang::SCIENTIFIC_LIMIT_RANGE, settings.output.scientific_from, problems);
        Read_integer(object, "scientific_below", lang::SCIENTIFIC_LIMIT_RANGE, settings.output.scientific_below, problems);
        Read_bool(object, "show_fraction", settings.output.show_fraction, problems);
        Read_bool(object, "group_digits", settings.output.group_digits, problems);
        Read_bool(object, "show_time", settings.show_time, problems);
        Read_bool(object, "complex_results", settings.complex_results, problems);
    }
}

namespace lang {

    dSettings::Effective_settings Get_effective_settings(const dSettings::Calculation_settings& defaults,
                                                         const dSettings::Session_settings& session) {
        dSettings::Effective_settings effective;
        effective.significant_digits = session.significant_digits.value_or(defaults.significant_digits);
        effective.guard_percent = session.guard_percent.value_or(defaults.guard_percent);
        effective.precision = dNumber::Make_precision(effective.significant_digits, effective.guard_percent);
        effective.precision.complex_results = session.complex_results.value_or(defaults.complex_results);
        effective.output = defaults.output;
        effective.output.output_digits = session.output_digits.value_or(defaults.output.output_digits);
        effective.output.notation = session.notation.value_or(defaults.output.notation);
        effective.output.scientific_from = session.scientific_from.value_or(defaults.output.scientific_from);
        effective.output.scientific_below = session.scientific_below.value_or(defaults.output.scientific_below);
        effective.output.show_fraction = session.show_fraction.value_or(defaults.output.show_fraction);
        effective.output.group_digits = session.group_digits.value_or(defaults.output.group_digits);
        effective.show_time = session.show_time.value_or(defaults.show_time);
        return effective;
    }

    std::optional<dNumber::Notation> Notation_from_text(std::string_view text) {
        for (std::size_t i = 0; i < dNumber::NOTATION_NAMES.size(); i++) {
            if (Equal_ignoring_case(text, dNumber::NOTATION_NAMES[i])) {
                return static_cast<dNumber::Notation>(i);
            }
        }
        return std::nullopt;
    }

    std::string_view Notation_to_text(dNumber::Notation notation) {
        return dNumber::NOTATION_NAMES.at(static_cast<std::size_t>(notation));
    }

    std::string App_settings_to_json(const dSettings::App_settings& settings) {
        const dSettings::Calculation_settings& defaults = settings.defaults;
        json object;
        object["version"] = SETTINGS_VERSION;
        object["defaults"] = {
            {"significant_digits", defaults.significant_digits},
            {"guard_percent", defaults.guard_percent},
            {"output_digits", defaults.output.output_digits},
            {"notation", Notation_to_text(defaults.output.notation)},
            {"scientific_from", defaults.output.scientific_from},
            {"scientific_below", defaults.output.scientific_below},
            {"show_fraction", defaults.output.show_fraction},
            {"group_digits", defaults.output.group_digits},
            {"show_time", defaults.show_time},
            {"complex_results", defaults.complex_results},
        };
        object["font_size"] = settings.font_size;
        object["ui_scale"] = settings.ui_scale;
        object["light_theme"] = settings.light_theme;
        object["textbook_math"] = settings.textbook_math;
        object["restore_tabs"] = settings.restore_tabs;
        object["recent_sessions"] = settings.recent_sessions;
        return object.dump(4) + "\n";
    }

    dSettings::App_settings App_settings_from_json(std::string_view text, std::vector<std::string>& problems) {
        dSettings::App_settings settings;
        const json object = json::parse(text, nullptr, false); // No exception: a broken file gives "discarded"
        if (!object.is_object()) {
            problems.emplace_back("settings.json is broken, the default settings are used");
            return settings;
        }
        // Version 1 is the first one. Newer versions are read as well as possible.
        if (const auto defaults = object.find("defaults"); defaults != object.end() && defaults->is_object()) {
            Read_calculation_settings(*defaults, settings.defaults, problems);
        }
        Read_integer(object, "font_size", FONT_SIZE_RANGE, settings.font_size, problems);
        Read_integer(object, "ui_scale", UI_SCALE_RANGE, settings.ui_scale, problems);
        Read_bool(object, "light_theme", settings.light_theme, problems);
        Read_bool(object, "textbook_math", settings.textbook_math, problems);
        Read_bool(object, "restore_tabs", settings.restore_tabs, problems);
        if (const auto recent = object.find("recent_sessions"); recent != object.end()) {
            if (!recent->is_array()) {
                problems.emplace_back("recent_sessions must be a list of paths");
            } else {
                for (const json& path : *recent) {
                    if (path.is_string()) {
                        settings.recent_sessions.push_back(path.get<std::string>());
                    } else if (problems.empty() || problems.back() != "recent_sessions must contain only paths, the rest is left out") {
                        problems.emplace_back("recent_sessions must contain only paths, the rest is left out");
                    }
                }
                if (settings.recent_sessions.size() > MAX_RECENT_SESSIONS) {
                    settings.recent_sessions.resize(MAX_RECENT_SESSIONS);
                }
            }
        }
        return settings;
    }

    dSettings::App_settings Load_app_settings(const std::filesystem::path& path, std::vector<std::string>& problems) {
        const std::optional<std::string> text = util::Try_read_file(path);
        if (!text) {
            return dSettings::App_settings{};
        }
        return App_settings_from_json(*text, problems);
    }

    void Save_app_settings(const dSettings::App_settings& settings, const std::filesystem::path& path) {
        util::Write_file(path, App_settings_to_json(settings));
    }

    void Add_recent(std::vector<std::string>& recent, const std::string& path) {
        if (path.empty()) {
            return;
        }
        std::erase(recent, path);
        recent.insert(recent.begin(), path);
        if (recent.size() > MAX_RECENT_SESSIONS) {
            recent.resize(MAX_RECENT_SESSIONS);
        }
    }

    std::int32_t Font_size_after_wheel(std::int32_t font_size, float wheel, float& rest) {
        if ((rest > 0.0f && wheel < 0.0f) || (rest < 0.0f && wheel > 0.0f)) {
            rest = 0.0f; // The other way: what was left of the old way does not count
        }
        rest += wheel;
        const auto steps = static_cast<std::int32_t>(rest); // Toward 0, so -0.4 is no step yet
        rest -= static_cast<float>(steps);
        const std::int32_t new_size = std::clamp(font_size + steps, FONT_SIZE_RANGE.minimum, FONT_SIZE_RANGE.maximum);
        if (new_size != font_size + steps) {
            rest = 0.0f; // At the limit: what is left would only delay the way back
        }
        return new_size;
    }
}
