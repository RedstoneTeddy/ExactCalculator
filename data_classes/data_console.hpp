#pragma once

#include <array>
#include <string>
#include <string_view>

// What a console tab shows

namespace dConsole {

    enum class Line_kind {
        INPUT,   // What the user typed, shown after "> "
        RESULT,  // "= 7"
        ROUNDED, // "≈ 0.3333…", shown a bit dimmer
        ERROR,   // A message, or "^^^ message" under the input
        INFO,    // Text of a command
        COUNT
    };
    // How the kinds are written in session files
    constexpr std::array<std::string_view, static_cast<std::size_t>(Line_kind::COUNT)> LINE_KIND_NAMES = {
        "Input", "Result", "Rounded", "Error", "Info",
    };

    // One line of the console. Lines are made once and never change (only "show_full"), so old results keep the
    // digits and the settings they were calculated with.
    struct Line {
        Line_kind kind = Line_kind::INFO;
        std::string text;
        std::string note = {};      // Shown dimmed behind the text, like "(2.5 ms)"; "Copy" leaves it out
        // Only for results:
        std::string full_text = {}; // The result with all N digits ("Show all digits"); empty when that is the text
        std::string copy_text = {}; // The value as it can be typed in again: "1/3", "1.4142135623730950488" ("Copy all digits")
        bool show_full = false;     // "Show all digits" was chosen. Only on the screen, not saved.

        const std::string& Shown_text() const { return this->show_full && !this->full_text.empty() ? this->full_text : this->text; }
    };
}
