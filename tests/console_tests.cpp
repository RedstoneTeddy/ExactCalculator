#include "test_tools.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <string>
#include <vector>

#include "../functions/builtins.hpp"
#include "../functions/constants.hpp"
#include "../language/commands.hpp"
#include "../language/console.hpp"
#include "../language/language_error.hpp"
#include "../language/parser.hpp"
#include "../language/settings.hpp"
#include "../number/number_text.hpp"

// Tests for language/settings, language/commands, language/worker and language/console

using dConsole::Line_kind;
using dSettings::Calculation_settings;
using lang::Console;

// "Library-private" functions
namespace {
    constexpr auto TIMEOUT = std::chrono::seconds(20); // Only reached when something is broken
    const std::string APPROX = "\xE2\x89\x88 ";

    constexpr std::array<std::string_view, static_cast<std::size_t>(Line_kind::COUNT)> KIND_NAMES = {
        "input", "result", "rounded", "error", "info",
    };

    // Runs one line and waits for it. Returns the new lines as "kind: text", one per line.
    std::string Run(Console& console, const std::string& input, const Calculation_settings& defaults = {}) {
        const std::size_t before = console.Get_lines().size();
        Check("Submit " + input, console.Submit(input, defaults));
        Check("Done in time: " + input, console.Wait(TIMEOUT));
        std::string text;
        const auto& lines = console.Get_lines();
        for (std::size_t i = std::min(before, lines.size()); i < lines.size(); i++) {
            if (lines[i].kind == Line_kind::INPUT) {
                continue;
            }
            text += (text.empty() ? "" : "\n") + std::string(KIND_NAMES[static_cast<std::size_t>(lines[i].kind)])
                  + ": " + lines[i].text;
        }
        return text;
    }

    std::string Repeat(std::string_view text, std::size_t count) {
        std::string result;
        for (std::size_t i = 0; i < count; i++) {
            result += text;
        }
        return result;
    }

    void Test_effective_settings() {
        Calculation_settings defaults;
        dSettings::Session_settings session;
        dSettings::Effective_settings effective = lang::Get_effective_settings(defaults, session);
        Check_equal("Default N", effective.precision.significant_digits, 100);
        Check_equal("Default G", effective.precision.guard_digits, 20);
        Check_equal("Default D", effective.output.output_digits, 10);

        defaults.significant_digits = 50;
        defaults.output.output_digits = 30;
        session.output_digits = 5;
        session.notation = dNumber::Notation::PLAIN;
        effective = lang::Get_effective_settings(defaults, session);
        Check_equal("N from the defaults", effective.precision.significant_digits, 50);
        Check_equal("G at least 5 digits", effective.precision.guard_digits, 10);
        Check_equal("D from the session", effective.output.output_digits, 5);
        Check("Notation from the session", effective.output.notation == dNumber::Notation::PLAIN);

        session.significant_digits = 10;
        session.guard_percent = 0;
        effective = lang::Get_effective_settings(defaults, session);
        Check_equal("N from the session", effective.precision.significant_digits, 10);
        Check_equal("G minimum", effective.precision.guard_digits, dNumber::MINIMUM_GUARD_DIGITS);
    }

    void Test_font_wheel() {
        float rest = 0.0f;
        Check_equal("One step up", lang::Font_size_after_wheel(18, 1.0f, rest), 19);
        Check_equal("Two steps down", lang::Font_size_after_wheel(18, -2.0f, rest), 16);
        Check_equal("Not past the biggest", lang::Font_size_after_wheel(dSettings::MAX_FONT_SIZE, 3.0f, rest), dSettings::MAX_FONT_SIZE);
        Check_equal("Not past the smallest", lang::Font_size_after_wheel(dSettings::MIN_FONT_SIZE, -1.0f, rest), dSettings::MIN_FONT_SIZE);
        // A touchpad: small steps add up
        rest = 0.0f;
        Check_equal("A part of a step", lang::Font_size_after_wheel(18, 0.4f, rest), 18);
        Check_equal("Still a part", lang::Font_size_after_wheel(18, 0.4f, rest), 18);
        Check_equal("Now a whole step", lang::Font_size_after_wheel(18, 0.4f, rest), 19);
        Check("The rest is kept", rest > 0.15f && rest < 0.25f);
        Check_equal("The other way: the old rest does not count", lang::Font_size_after_wheel(19, -0.5f, rest), 19);
        Check("Only the new part", rest < -0.45f && rest > -0.55f);
        Check_equal("Then a whole step back", lang::Font_size_after_wheel(19, -0.5f, rest), 18);
        Check("Clamped: no rest", (lang::Font_size_after_wheel(dSettings::MAX_FONT_SIZE, 1.5f, rest), rest == 0.0f));
    }

    void Test_settings_json() {
        dSettings::App_settings settings;
        settings.defaults.significant_digits = 250;
        settings.defaults.guard_percent = 50;
        settings.defaults.output.output_digits = 33;
        settings.defaults.output.notation = dNumber::Notation::SCIENTIFIC;
        settings.defaults.output.scientific_from = 4;
        settings.defaults.output.scientific_below = 7;
        settings.defaults.output.show_fraction = false;
        settings.defaults.show_time = true;
        settings.font_size = 22;
        settings.ui_scale = 150;
        std::vector<std::string> problems;
        const dSettings::App_settings loaded = lang::App_settings_from_json(lang::App_settings_to_json(settings), problems);
        Check("Same after saving and loading", loaded == settings);
        Check_equal("No problems", problems.size(), 0u);
        Check("Text has names", lang::App_settings_to_json(settings).contains("\"notation\": \"Scientific\""));

        problems.clear();
        Check("Empty object", lang::App_settings_from_json("{}", problems) == dSettings::App_settings{});
        Check_equal("Empty object problems", problems.size(), 0u);

        Check("Broken", lang::App_settings_from_json("{ broken", problems) == dSettings::App_settings{});
        Check_equal("Broken problem", problems.size(), 1u);

        problems.clear();
        const dSettings::App_settings partly = lang::App_settings_from_json(
            R"({"defaults": {"significant_digits": 0, "guard_percent": "a", "output_digits": 12, "notation": "plain",
                "scientific_from": 1.5, "show_fraction": 1, "show_time": "yes"}, "font_size": 1000, "ui_scale": 120, "unknown": 5})", problems);
        Check_equal("Bad N", partly.defaults.significant_digits, 100);
        Check_equal("Bad G", partly.defaults.guard_percent, 20);
        Check_equal("Good D", partly.defaults.output.output_digits, 12);
        Check("Notation in any case", partly.defaults.output.notation == dNumber::Notation::PLAIN);
        Check_equal("Bad a", partly.defaults.output.scientific_from, 9);
        Check("Bad fraction", partly.defaults.output.show_fraction);
        Check_equal("Bad font size", partly.font_size, 18);
        Check_equal("Good scale", partly.ui_scale, 120);
        Check("Bad time", !partly.defaults.show_time);
        Check_equal("Problems", problems.size(), 6u);
        Check("Problem text", problems[0].contains("significant_digits must be a whole number from 1 to 1000000"));

        problems.clear();
        Check("Too big for int", lang::App_settings_from_json(R"({"font_size": 99999999999999999999})", problems).font_size == 18);
        Check_equal("Too big problem", problems.size(), 1u);
    }

    void Test_calculations() {
        Console console;
        Check_text("1 + 2", Run(console, "1 + 2"), "result: = 3");
        Check_text("1/3", Run(console, "1/3"), "result: = 0.3333333333" + num::ELLIPSIS + " (1/3)");
        Check_text("Variables", Run(console, "x = 4"), "result: = 4");
        Check_text("x * ans", Run(console, "x * ans"), "result: = 16");
        Check_text("Spaces around", Run(console, "   7   "), "result: = 7");
        Check_text("Empty", Run(console, "   "), "");
        // Like a terminal: an empty Enter is an empty input line, and nothing else
        Check("Empty line", console.Get_lines().back().kind == Line_kind::INPUT && console.Get_lines().back().text.empty());
        Run(console, "");
        Check("Two empty lines", console.Get_lines().size() >= 2 && console.Get_lines()[console.Get_lines().size() - 2].text.empty());
        Check_text("ans after empty lines", Run(console, "ans"), "result: = 7");
        Check_text("Error with mark", Run(console, "5 + * 3"), "error:     ^ Expected a number here");
        Check_text("Error in the calculation", Run(console, "1 + 1/0"), "error:     ^^^ Division by zero");
        Check_text("ans after errors", Run(console, "ans"), "result: = 7");
        Check_text("Copy an empty line", lang::Lines_to_text(console.Get_lines(), 10, 10), "");

        Calculation_settings small;
        small.significant_digits = 10;
        small.guard_percent = 0;
        Check_text("Rounded", Run(console, "2^100", small), "rounded: " + APPROX + "1.267650600" + num::ELLIPSIS + "e+30");
        Check_text("Why", Run(console, "/why"), "info: 2^100\ninfo: ^^^^^ The exact result has more than 15 (N + G) digits, so it was rounded");

        // The input line, then the result
        const auto& lines = console.Get_lines();
        Check("Input line", lines[lines.size() - 5].kind == Line_kind::INPUT && lines[lines.size() - 5].text == "2^100");
        Check_equal("Inputs", console.Get_inputs().size(), 11u); // Without the empty ones
        Check_text("Last input", console.Get_inputs().back(), "/why");
    }

    void Test_inputs() {
        Console console;
        Run(console, "1");
        Run(console, "1");
        Run(console, "2");
        Run(console, "1");
        Check_equal("Repeats in a row only once", console.Get_inputs().size(), 3u);
        Check_text("Trimmed", (Run(console, "  3 "), console.Get_inputs().back()), "3");
    }

    void Test_copy_lines() {
        Console console;
        Run(console, "1 + 2");
        Run(console, "5 + * 3");
        console.Get_settings().show_time = true;
        Run(console, "2^0.5");
        const std::vector<dConsole::Line>& lines = console.Get_lines();
        // > 1 + 2 | = 3 | > 5 + * 3 | error mark | > 2^0.5 | rounded (with a note)
        Check_equal("Lines", lines.size(), 6u);
        Check_text("One input: only its text", lang::Lines_to_text(lines, 0, 0), "1 + 2");
        Check_text("One result", lang::Lines_to_text(lines, 1, 1), "= 3");
        Check_text("Several, as on the screen", lang::Lines_to_text(lines, 0, 3), "> 1 + 2\n  = 3\n> 5 + * 3\n      ^ Expected a number here");
        Check_text("Any order", lang::Lines_to_text(lines, 3, 2), "> 5 + * 3\n      ^ Expected a number here");
        Check("Without the note", !lines[5].note.empty() && !lang::Lines_to_text(lines, 4, 5).contains(lines[5].note));
        Check_text("Past the end", lang::Lines_to_text(lines, 5, 100), lines[5].text);
        Check_text("Nothing", lang::Lines_to_text(lines, 6, 7), "");
        Check_text("No lines", lang::Lines_to_text({}, 0, 0), "");
    }

    void Test_setting_commands() {
        Console console;
        Calculation_settings defaults;
        Check_text("Old setting command is gone", Run(console, "/digits 20", defaults), "error: Unknown command /digits, see /help");
        Check_text("Settings take no values", Run(console, "/settings digits 20", defaults),
                   "error: Settings are changed in the settings window (Ctrl+,), /settings only shows them");

        // The settings window changes the tab's own values directly
        console.Get_settings().significant_digits = 20;
        Check_text("Rounded with 20", Run(console, "1/3 + 2^200", defaults).substr(0, 9), "rounded: ");
        console.Get_settings().output_digits = 3;
        Check_text("Shown digits used", Run(console, "1/7", defaults), "result: = 0.143" + num::ELLIPSIS + " (1/7)");
        console.Get_settings().notation = dNumber::Notation::SCIENTIFIC;
        Check_text("Notation used", Run(console, "1/4", defaults), "result: = 2.5e-1");
        console.Get_settings().significant_digits.reset();
        console.Get_settings().show_fraction = false;
        console.Get_settings().scientific_from = 3;

        // A changed default shows up where the tab has no own value
        defaults.output.scientific_below = 4;
        defaults.significant_digits = 30;
        Check_text("Settings", Run(console, "/settings", defaults),
                   "info: N (significant digits) = 30 (default)\n"
                   "info: G (guard digits, in % of N) = 20 (default)\n"
                   "info: D (shown digits) = 3 (this tab)\n"
                   "info: a (Auto: scientific from 10^a) = 3 (this tab)\n"
                   "info: b (Auto: scientific below 10^-b) = 4 (default)\n"
                   "info: Notation = Scientific (this tab)\n"
                   "info: Fraction behind the number = off (this tab)\n"
                   "info: Digits in groups = off (default)\n"
                   "info: Time behind the result = off (default)\n"
                   "info: Complex results (Sqrt(-4) = 2i) = off (default)\n"
                   "info: Calculations use N + G = 36 digits\n"
                   "info: " + std::string(lang::SETTINGS_NOTE));
    }

    // /func lists every function once, under its category, the categories in their order, then the constants
    void Test_function_help() {
        const std::string text = lang::Get_functions_text();
        std::size_t last_category = 0;
        for (std::size_t category = 0; category < fn::FUNCTION_CATEGORY_NAMES.size(); category++) {
            const std::string heading = "\n" + std::string(fn::FUNCTION_CATEGORY_NAMES[category]) + ":\n";
            const std::size_t at = text.find(heading);
            Check("Category " + heading, at != std::string::npos && at >= last_category);
            last_category = at;
        }
        for (const fn::Builtin& builtin : fn::Get_builtins()) {
            const std::string line = "\n  " + std::string(builtin.usage) + " ";
            const std::size_t at = text.find(line);
            Check("Listed: " + std::string(builtin.name), at != std::string::npos && text.find(line, at + 1) == std::string::npos);
            // Under its own heading: the last heading before it
            const std::size_t own = text.find("\n" + std::string(fn::FUNCTION_CATEGORY_NAMES[static_cast<std::size_t>(builtin.category)]) + ":\n");
            Check("Under its category: " + std::string(builtin.name), own < at);
            for (std::size_t other = static_cast<std::size_t>(builtin.category) + 1; other < fn::FUNCTION_CATEGORY_NAMES.size(); other++) {
                Check("Not under a later category: " + std::string(builtin.name),
                      text.find("\n" + std::string(fn::FUNCTION_CATEGORY_NAMES[other]) + ":\n") > at);
            }
        }
        // No empty category, and the table is sorted by category
        std::vector<int> counts(fn::FUNCTION_CATEGORY_NAMES.size(), 0);
        int last = 0;
        for (const fn::Builtin& builtin : fn::Get_builtins()) {
            counts[static_cast<std::size_t>(builtin.category)]++;
            Check("Sorted: " + std::string(builtin.name), static_cast<int>(builtin.category) >= last);
            last = static_cast<int>(builtin.category);
        }
        for (std::size_t category = 0; category < counts.size(); category++) {
            Check("Not empty: " + std::string(fn::FUNCTION_CATEGORY_NAMES[category]), counts[category] > 0);
        }
        const std::size_t constants = text.find("\nConstants:\n");
        Check("Constants after the functions", constants != std::string::npos && constants > last_category);
        for (const fn::Constant& constant : fn::Get_constants()) {
            const std::string line = "\n  " + std::string(constant.name) + " = " + std::string(constant.shown) + " ";
            Check("Listed: " + std::string(constant.name), text.find(line) > constants && text.find(line) != std::string::npos);
        }
        Check("Constants note", text.contains(lang::CONSTANTS_NOTE));
        Check("Syntax without the function list", !lang::Get_syntax_text().contains("Nthprime"));
        Check("Syntax names the constants", lang::Get_syntax_text().contains("Pi   E   G   C   U"));
        Check("Window lists", lang::Get_command_help().size() > 10 && lang::Get_syntax_help().size() > 5);
    }

    void Test_time() {
        Check_text("Microseconds", lang::Format_duration(0.0000523), "0.052 ms");
        Check_text("Milliseconds", lang::Format_duration(0.0123), "12.3 ms");
        Check_text("Seconds", lang::Format_duration(2.5), "2.50 s");
        Check_text("Long", lang::Format_duration(125.4), "125 s");

        Console console;
        Calculation_settings defaults;
        Run(console, "1 + 1", defaults);
        Check_text("Off by default", console.Get_lines().back().note, "");
        Check_text("Old command is gone", Run(console, "/time on", defaults), "error: Unknown command /time, see /help");
        console.Get_settings().show_time = true;
        Check_text("Result text without the time", Run(console, "E^2", defaults), "rounded: " + APPROX + "7.389056099" + num::ELLIPSIS);
        const std::string note = console.Get_lines().back().note;
        Check("Note " + note, note.starts_with("(") && (note.ends_with(" ms)") || note.ends_with(" s)")));
        Run(console, "1/0", defaults);
        Check_text("No time behind an error", console.Get_lines().back().note, "");
        console.Get_settings().show_time.reset();
        Run(console, "3", defaults);
        Check_text("Off again from the default", console.Get_lines().back().note, "");
        defaults.show_time = true;
        Run(console, "3", defaults);
        Check("Note from the default", !console.Get_lines().back().note.empty());
    }

    void Test_other_commands() {
        Console console;
        Check_text("No variables", Run(console, "/vars"), "info: There are no variables yet");
        Run(console, "b = 2");
        Run(console, "a = 1/3");
        Check_text("Vars", Run(console, "/vars"), "info: a = 0.3333333333" + num::ELLIPSIS + " (1/3)\ninfo: b = 2\ninfo: ans = 0.3333333333"
                   + num::ELLIPSIS + " (1/3)");
        Check_text("Old name", Run(console, "/get_all").substr(0, 8), "info: a ");
        Check_text("Delete", Run(console, "/delete a q ans"), "info: Deleted a\nerror: There is no variable or function \"q\"\n"
                   "error: ans can not be deleted, use /reset to delete everything");
        Check_text("Deleted", Run(console, "a"), "error: ^ \"a\" is not defined");
        Check_text("Delete nothing", Run(console, "/del"), "error: Write the names to delete, like /delete x f");
        Check_text("Reset", Run(console, "/reset"), "info: Deleted all variables, functions and ans (/undo brings them back)");
        Check_text("No ans", Run(console, "ans"), "error: ^^^ There is no result yet, so ans has no value");
        Check_text("Why without result", Run(console, "/why"), "info: There is no result yet");
        Run(console, "5");
        Check_text("Why exact", Run(console, "/why"), "info: The last result is exact");
        Check_text("Unknown", Run(console, "/foo"), "error: Unknown command /foo, see /help");
        Check_text("Only /", Run(console, "/"), "error: Write a command after the /, see /help");
        Check_text("Graph", Run(console, "/graph x^2"), "info: Opened a graph of x^2");
        Check_equal("A graph", console.Get_graphs().size(), std::size_t{1});
        Check("Help", Run(console, "/help").contains("/func [name]"));
        Check("No setting commands in the help", !Run(console, "/help").contains("/digits"));
        Check("Help lines", Run(console, "/HELP").starts_with("info: Commands:\ninfo:   /help"));
        Check("Syntax", Run(console, "/syntax").contains("Variables:"));
        Check("Other name in the help", Run(console, "/help").contains("/vars (/get_all)"));
        // Every command line has a gap of two spaces between the usage and the description
        const std::string help = lang::Get_help_text();
        std::size_t start = 0;
        while (start < help.size()) {
            std::size_t end = help.find('\n', start);
            end = end == std::string::npos ? help.size() : end;
            const std::string line = help.substr(start, end - start);
            if (line.starts_with("  /")) {
                const std::size_t gap = line.find("  ", 2);
                Check("Gap in: " + line, gap != std::string::npos && line.find_first_not_of(' ', gap) == 2 + 36);
            }
            start = end + 1;
        }
        Check("No exit yet", !console.Wants_to_exit());
        for (std::size_t i = 0; i < lang::MAX_CONSOLE_LINES; i++) {
            console.Submit("/why", {});
        }
        Check("Limited lines", console.Get_lines().size() <= lang::MAX_CONSOLE_LINES);
        Check("Still many lines", console.Get_lines().size() >= lang::MAX_CONSOLE_LINES * 8 / 10);
        Check_text("Newest kept", console.Get_lines().back().text, "The last result is exact");
        Run(console, "/clear");
        Check_equal("Cleared", console.Get_lines().size(), 0u);
        Run(console, "/quit");
        Check("Exit", console.Wants_to_exit());
    }

    void Test_cancel() {
        // A cancel flag that is already set stops at the first node
        std::atomic<bool> cancel = true;
        Check_error("Evaluate", "Cancelled", [&] {
            lang::Evaluate(*lang::Parse("1 + 2"), lang::Variables{}, dNumber::Precision{}, std::mt19937_64(), &cancel);
        });

        // Cancel right after the start: whether the thread was done or not, nothing of it is stored
        Console console;
        for (int i = 0; i < 20; i++) {
            Check("Submit", console.Submit("x = " + std::to_string(i), {}));
            Check("Busy", console.Is_busy());
            Check("No second one while busy", !console.Submit("y = 1", {}));
            console.Cancel();
            Check("Not busy after cancel", !console.Is_busy());
            Check_text("Cancelled line", console.Get_lines().back().text, "Cancelled");
            console.Update();
            Check_text("Still cancelled", console.Get_lines().back().text, "Cancelled");
        }
        Check_text("x was never stored", Run(console, "x"), "error: ^ \"x\" is not defined");
        Check_text("Works again", Run(console, "y = 3"), "result: = 3");
        console.Cancel(); // Nothing to cancel
        Check_text("Not cancelled", console.Get_lines().back().text, "= 3");
    }

    void Test_worker() {
        lang::Worker worker;
        Check("Nothing yet", !worker.Take_result().has_value());
        Check("Wait without job", worker.Wait(std::chrono::milliseconds(0)));
        auto variables = std::make_shared<lang::Variables>();
        variables->values.insert_or_assign("x", num::Number::From_int(5));
        worker.Start("x * 2", variables, std::mt19937_64(), lang::Get_effective_settings({}, {}));
        Check_error("Two at once", "still running", [&] { worker.Start("1", variables, std::mt19937_64(), lang::Get_effective_settings({}, {})); });
        Check("Done", worker.Wait(TIMEOUT));
        std::optional<lang::Job_result> result = worker.Take_result();
        Check("Has result", result.has_value() && result->evaluation.has_value());
        Check_text("Text", result->result_text, "= 10");
        Check("Free again", !worker.Is_busy() && !worker.Take_result().has_value());

        worker.Start("1/0 + x", variables, std::mt19937_64(), lang::Get_effective_settings({}, {}));
        Check("Done", worker.Wait(TIMEOUT));
        result = worker.Take_result();
        Check("Error", result.has_value() && !result->evaluation && result->error == "Division by zero");
        Check_equal("Error position", result->error_span->position, 0u);
    }

    // The worker thread has a smaller stack than the main thread on some systems; the deepest allowed
    // calculations must still work there
    void Test_deep_in_thread() {
        Console console;
        Check_text("1000 levels", Run(console, "1" + Repeat("+1", lang::MAX_TREE_DEPTH - 1)), "result: = 1000");
        std::string brackets = "1";
        for (std::size_t i = 1; i < lang::MAX_NESTING; i++) {
            brackets = "(" + brackets + "*1)";
        }
        Check_text("199 brackets", Run(console, brackets), "result: = 1");
        Check_text("Too deep", Run(console, Repeat("(", 300) + "1" + Repeat(")", 300)).substr(0, 7), "error: ");
    }
}

std::vector<Test> Get_console_tests() {
    return {
        Make_test("Settings: session and default", Test_effective_settings),
        Make_test("Settings: settings.json", Test_settings_json),
        Make_test("Settings: font size with Ctrl and the wheel", Test_font_wheel),
        Make_test("Console: calculations", Test_calculations),
        Make_test("Console: inputs for up and down", Test_inputs),
        Make_test("Console: copy lines", Test_copy_lines),
        Make_test("Console: /settings", Test_setting_commands),
        Make_test("Console: other commands", Test_other_commands),
        Make_test("Console: time behind the result", Test_time),
        Make_test("Console: function help by category", Test_function_help),
        Make_test("Console: cancel", Test_cancel),
        Make_test("Console: worker", Test_worker),
        Make_test("Console: deep calculations in the worker thread", Test_deep_in_thread),
    };
}
