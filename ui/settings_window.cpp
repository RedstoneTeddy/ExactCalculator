#include "settings_window.hpp"

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "imgui/imgui.h"

#include "../language/settings.hpp"

// "Library-private" functions
namespace {
    using lang::Setting_range;

    constexpr float INPUT_WIDTH = 10.0f; // In font sizes

    void Help_marker(const char* text) {
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");
        if (ImGui::BeginItemTooltip()) {
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
            ImGui::TextUnformatted(text);
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }

    void Input_integer(const char* label, std::int32_t& value, Setting_range range, const char* help) {
        int shown = value;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * INPUT_WIDTH);
        if (ImGui::InputInt(label, &shown)) {
            value = std::clamp(shown, range.minimum, range.maximum);
        }
        Help_marker(help);
    }

    void Input_notation(const char* label, dNumber::Notation& value) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * INPUT_WIDTH);
        if (ImGui::BeginCombo(label, lang::Notation_to_text(value).data())) {
            for (std::size_t i = 0; i < dNumber::NOTATION_NAMES.size(); i++) {
                const auto notation = static_cast<dNumber::Notation>(i);
                if (ImGui::Selectable(dNumber::NOTATION_NAMES[i].data(), notation == value)) {
                    value = notation;
                }
            }
            ImGui::EndCombo();
        }
        Help_marker("Auto: scientific from 10^a and below 10^-b, otherwise plain");
    }

    // "Fast (16)  Normal (100)  Precise (1000)": buttons that set N. The one that matches N is highlighted.
    // Returns the chosen N, if a button was clicked.
    std::optional<std::int32_t> Precision_presets(std::int32_t current, bool enabled = true) {
        std::optional<std::int32_t> chosen;
        ImGui::BeginDisabled(!enabled);
        for (std::size_t i = 0; i < lang::PRECISION_PRESETS.size(); i++) {
            const lang::Precision_preset& preset = lang::PRECISION_PRESETS[i];
            if (i > 0) {
                ImGui::SameLine();
            }
            const bool active = preset.significant_digits == current;
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            }
            const std::string label = std::format("{} ({})", preset.name, preset.significant_digits);
            if (ImGui::Button(label.c_str())) {
                chosen = preset.significant_digits;
            }
            if (active) {
                ImGui::PopStyleColor();
            }
            ImGui::SetItemTooltip("%s", preset.description);
        }
        ImGui::EndDisabled();
        return chosen;
    }

    const char* const N_HELP = "N: the digits you can trust";
    const char* const G_HELP = "G: extra hidden digits, so rounding errors do not reach the N digits. At least 5.";
    const char* const D_HELP = "D: how many digits a result shows. Rounded results never show more than N.";
    const char* const A_HELP = "a: in Auto notation, numbers from 10^a are shown in scientific notation";
    const char* const B_HELP = "b: in Auto notation, numbers below 10^-b are shown in scientific notation";
    const char* const TEXTBOOK_HELP = "Older inputs and their results show fractions stacked, powers raised, roots with a "
                                      "root sign and Pi as \xCF\x80. The input line stays text. Copying still gives the text.";
    const char* const FRACTION_HELP = "Shows a short fraction behind a number that was cut: 0.3333333333... (1/3)";
    const char* const TIME_HELP = "Shows behind every result how long the calculation took";
    const char* const COMPLEX_HELP = "On: real numbers may give complex results, Sqrt(-4) = 2i, Ln(-1) = 3.14159...i, Asin(2). "
                                     "Off: those are errors, like on most calculators. With i (3 + 4i) complex numbers always work.";
    const char* const GROUP_HELP = "Long numbers in groups, so they are easier to read: 1 234 567 and 3.14159 26535 89793. Copying leaves the spaces out.";

    const char* const RESTORE_HELP = "On: at the end, every console is kept as it is (also unsaved work), and the next start "
                                     "opens them again. Off: closing the window asks about unsaved work.";

    void Draw_defaults(dSettings::App_settings& settings) {
        dSettings::Calculation_settings& defaults = settings.defaults;
        ImGui::SeparatorText("Calculation");
        if (const std::optional<std::int32_t> chosen = Precision_presets(defaults.significant_digits)) {
            defaults.significant_digits = *chosen;
        }
        Input_integer("N, significant digits", defaults.significant_digits, lang::SIGNIFICANT_DIGITS_RANGE, N_HELP);
        Input_integer("G, guard digits in %", defaults.guard_percent, lang::GUARD_PERCENT_RANGE, G_HELP);
        const dNumber::Precision precision = dNumber::Make_precision(defaults.significant_digits, defaults.guard_percent);
        ImGui::TextDisabled("Calculations use N + G = %lld digits", static_cast<long long>(precision.Working_digits()));
        ImGui::Checkbox("Complex results", &defaults.complex_results);
        Help_marker(COMPLEX_HELP);

        ImGui::SeparatorText("Results");
        Input_integer("D, shown digits", defaults.output.output_digits, lang::OUTPUT_DIGITS_RANGE, D_HELP);
        Input_notation("Notation", defaults.output.notation);
        Input_integer("a, scientific from 10^a", defaults.output.scientific_from, lang::SCIENTIFIC_LIMIT_RANGE, A_HELP);
        Input_integer("b, scientific below 10^-b", defaults.output.scientific_below, lang::SCIENTIFIC_LIMIT_RANGE, B_HELP);
        ImGui::Checkbox("Fraction behind the number", &defaults.output.show_fraction);
        Help_marker(FRACTION_HELP);
        ImGui::Checkbox("Digits in groups", &defaults.output.group_digits);
        Help_marker(GROUP_HELP);
        ImGui::Checkbox("Time behind the result", &defaults.show_time);
        Help_marker(TIME_HELP);
        ImGui::Checkbox("Textbook math in older lines", &settings.textbook_math);
        Help_marker(TEXTBOOK_HELP);

        ImGui::SeparatorText("Window");
        Input_integer("Font size", settings.font_size, lang::FONT_SIZE_RANGE, "In pixels, before the scale");
        Input_integer("Scale in %", settings.ui_scale, lang::UI_SCALE_RANGE, "On top of the scale of the operating system");
        ImGui::Checkbox("Light theme", &settings.light_theme);
        Help_marker("Dark text on a light background. Also for the graphs and their PNG files.");
        ImGui::Checkbox("Open the last tabs at the start", &settings.restore_tabs);
        Help_marker(RESTORE_HELP);
        ImGui::Spacing();
        if (ImGui::Button("Reset all to the defaults")) {
            std::vector<std::string> recent = std::move(settings.recent_sessions); // A list, not a setting
            settings = dSettings::App_settings{};
            settings.recent_sessions = std::move(recent);
        }
    }

    // A checkbox "own value"; without it the default is shown greyed out
    template <typename Value, typename Draw_input>
    void Optional_setting(const char* id, std::optional<Value>& own, const Value& default_value, Draw_input draw_input) {
        ImGui::PushID(id);
        bool has_own = own.has_value();
        if (ImGui::Checkbox("##own", &has_own)) {
            own = has_own ? std::optional<Value>(default_value) : std::nullopt;
        }
        ImGui::SetItemTooltip("Own value for this tab. Without it, the default is used.");
        ImGui::SameLine();
        if (own) {
            draw_input(*own);
        } else {
            Value shown = default_value;
            ImGui::BeginDisabled();
            draw_input(shown);
            ImGui::EndDisabled();
        }
        ImGui::PopID();
    }

    void Optional_integer(const char* label, std::optional<std::int32_t>& own, std::int32_t default_value, Setting_range range,
                          const char* help) {
        Optional_setting<std::int32_t>(label, own, default_value, [&](std::int32_t& value) {
            Input_integer(label, value, range, help);
        });
    }

    void Draw_session(const dSettings::Calculation_settings& defaults, dSettings::Session_settings& session) {
        ImGui::TextWrapped("Tick a box to give this tab its own value. The others follow the Default tab.");
        ImGui::SeparatorText("Calculation");
        // A preset gives this tab its own N
        if (const std::optional<std::int32_t> chosen = Precision_presets(session.significant_digits.value_or(defaults.significant_digits))) {
            session.significant_digits = *chosen;
        }
        Optional_integer("N, significant digits", session.significant_digits, defaults.significant_digits,
                         lang::SIGNIFICANT_DIGITS_RANGE, N_HELP);
        Optional_integer("G, guard digits in %", session.guard_percent, defaults.guard_percent, lang::GUARD_PERCENT_RANGE, G_HELP);
        const dSettings::Effective_settings effective = lang::Get_effective_settings(defaults, session);
        ImGui::TextDisabled("Calculations use N + G = %lld digits", static_cast<long long>(effective.precision.Working_digits()));
        Optional_setting<bool>("Complex", session.complex_results, defaults.complex_results, [](bool& value) {
            ImGui::Checkbox("Complex results", &value);
            Help_marker(COMPLEX_HELP);
        });

        ImGui::SeparatorText("Results");
        Optional_integer("D, shown digits", session.output_digits, defaults.output.output_digits, lang::OUTPUT_DIGITS_RANGE, D_HELP);
        Optional_setting<dNumber::Notation>("Notation", session.notation, defaults.output.notation,
                                            [](dNumber::Notation& value) { Input_notation("Notation", value); });
        Optional_integer("a, scientific from 10^a", session.scientific_from, defaults.output.scientific_from,
                         lang::SCIENTIFIC_LIMIT_RANGE, A_HELP);
        Optional_integer("b, scientific below 10^-b", session.scientific_below, defaults.output.scientific_below,
                         lang::SCIENTIFIC_LIMIT_RANGE, B_HELP);
        Optional_setting<bool>("Fraction", session.show_fraction, defaults.output.show_fraction, [](bool& value) {
            ImGui::Checkbox("Fraction behind the number", &value);
            Help_marker(FRACTION_HELP);
        });
        Optional_setting<bool>("Groups", session.group_digits, defaults.output.group_digits, [](bool& value) {
            ImGui::Checkbox("Digits in groups", &value);
            Help_marker(GROUP_HELP);
        });
        Optional_setting<bool>("Time", session.show_time, defaults.show_time, [](bool& value) {
            ImGui::Checkbox("Time behind the result", &value);
            Help_marker(TIME_HELP);
        });
        ImGui::Spacing();
        if (ImGui::Button("Use the defaults for everything")) {
            session = dSettings::Session_settings{};
        }
    }
}

namespace ui {

    void Draw_settings(dSettings::App_settings& settings, dSettings::Session_settings* session, const std::string& session_title) {
        if (!ImGui::BeginTabBar("settings_tabs")) {
            return;
        }
        if (ImGui::BeginTabItem("Default")) {
            Draw_defaults(settings);
            ImGui::EndTabItem();
        }
        const std::string session_tab = (session == nullptr ? std::string("This tab") : session_title) + "###session";
        if (ImGui::BeginTabItem(session_tab.c_str())) {
            if (session == nullptr) {
                ImGui::TextWrapped("Open a console tab to change its own settings.");
            } else {
                Draw_session(settings.defaults, *session);
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}
