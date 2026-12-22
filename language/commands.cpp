#include "commands.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <string>

#include "../functions/builtins.hpp"
#include "../functions/constants.hpp"
#include "../utilities/file_handler.hpp"
#include "session_file.hpp"
#include "settings.hpp"

// "Library-private" functions
namespace {
    using dConsole::Line;
    using dConsole::Line_kind;
    using dSettings::Calculation_settings;
    using dSettings::Session_settings;
    using lang::Command_context;
    using lang::Command_result;

    using Arguments = std::vector<std::string_view>;

    bool Equal_ignoring_case(std::string_view a, std::string_view b) {
        return std::ranges::equal(a, b, [](char x, char y) {
            const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
            return lower(x) == lower(y);
        });
    }

    // Splits at spaces: "/digits  50" -> {"/digits", "50"}
    Arguments Split_words(std::string_view text) {
        Arguments words;
        std::size_t position = 0;
        while (position < text.size()) {
            while (position < text.size() && (text[position] == ' ' || text[position] == '\t')) {
                position++;
            }
            const std::size_t start = position;
            while (position < text.size() && text[position] != ' ' && text[position] != '\t') {
                position++;
            }
            if (position > start) {
                words.push_back(text.substr(start, position - start));
            }
        }
        return words;
    }

    // One Line for every line of the text
    void Add_text(Command_result& result, Line_kind kind, std::string_view text) {
        std::size_t start = 0;
        while (true) {
            const std::size_t end = text.find('\n', start);
            result.lines.push_back(Line{kind, std::string(text.substr(start, end - start))});
            if (end == std::string_view::npos) {
                return;
            }
            start = end + 1;
        }
    }

    void Add_info(Command_result& result, std::string_view text) { Add_text(result, Line_kind::INFO, text); }
    void Add_error(Command_result& result, std::string_view text) { Add_text(result, Line_kind::ERROR, text); }

    std::string Origin(bool from_session) {
        return from_session ? " (this tab)" : " (default)";
    }

    // ---- Settings with a whole number: /digits, /guard, /shown, /sci_from, /sci_below ----

    struct Integer_setting {
        std::string_view label; // "N (significant digits)"
        lang::Setting_range range;
        std::optional<std::int32_t> Session_settings::* session_value;
        std::int32_t (*default_value)(const Calculation_settings&);
    };

    const Integer_setting DIGITS_SETTING{"N (significant digits)", lang::SIGNIFICANT_DIGITS_RANGE,
        &Session_settings::significant_digits, [](const Calculation_settings& d) { return d.significant_digits; }};
    const Integer_setting GUARD_SETTING{"G (guard digits, in % of N)", lang::GUARD_PERCENT_RANGE,
        &Session_settings::guard_percent, [](const Calculation_settings& d) { return d.guard_percent; }};
    const Integer_setting SHOWN_SETTING{"D (shown digits)", lang::OUTPUT_DIGITS_RANGE,
        &Session_settings::output_digits, [](const Calculation_settings& d) { return d.output.output_digits; }};
    const Integer_setting SCIENTIFIC_FROM_SETTING{"a (Auto: scientific from 10^a)", lang::SCIENTIFIC_LIMIT_RANGE,
        &Session_settings::scientific_from, [](const Calculation_settings& d) { return d.output.scientific_from; }};
    const Integer_setting SCIENTIFIC_BELOW_SETTING{"b (Auto: scientific below 10^-b)", lang::SCIENTIFIC_LIMIT_RANGE,
        &Session_settings::scientific_below, [](const Calculation_settings& d) { return d.output.scientific_below; }};

    std::string Describe_integer(const Integer_setting& setting, const Command_context& context) {
        const std::optional<std::int32_t>& own = context.session_settings.*setting.session_value;
        const std::int32_t value = own.value_or(setting.default_value(context.defaults));
        return std::format("{} = {}{}", setting.label, value, Origin(own.has_value()));
    }

    void Run_integer_setting(const Integer_setting& setting, const Arguments& arguments, Command_context& context,
                             Command_result& result) {
        std::optional<std::int32_t>& own = context.session_settings.*setting.session_value;
        if (arguments.size() > 1) {
            Add_error(result, "Give one value, or \"default\"");
            return;
        }
        if (arguments.size() == 1) {
            const std::string_view text = arguments[0];
            if (Equal_ignoring_case(text, "default")) {
                own.reset();
            } else {
                std::int64_t value = 0;
                const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
                if (parsed.ec != std::errc() || parsed.ptr != text.data() + text.size()
                    || value < setting.range.minimum || value > setting.range.maximum) {
                    Add_error(result, std::format("{} must be a whole number from {} to {}, or \"default\"",
                                                  setting.label, setting.range.minimum, setting.range.maximum));
                    return;
                }
                own = static_cast<std::int32_t>(value);
            }
        }
        Add_info(result, Describe_integer(setting, context));
    }

    // ---- The other commands ----

    void Run_notation(const Arguments& arguments, Command_context& context, Command_result& result) {
        std::optional<dNumber::Notation>& own = context.session_settings.notation;
        if (arguments.size() > 1) {
            Add_error(result, "Give one value: auto, plain, scientific or default");
            return;
        }
        if (arguments.size() == 1) {
            if (Equal_ignoring_case(arguments[0], "default")) {
                own.reset();
            } else if (const std::optional<dNumber::Notation> notation = lang::Notation_from_text(arguments[0])) {
                own = *notation;
            } else {
                Add_error(result, "The notation must be auto, plain, scientific or default");
                return;
            }
        }
        const dNumber::Notation value = own.value_or(context.defaults.output.notation);
        Add_info(result, "Notation = " + std::string(lang::Notation_to_text(value)) + Origin(own.has_value()));
    }

    // /fraction and /time: on, off or default; without a value it shows the setting
    void Run_on_off_setting(std::string_view label, std::optional<bool>& own, bool default_value, const Arguments& arguments,
                            Command_result& result) {
        if (arguments.size() > 1) {
            Add_error(result, "Give one value: on, off or default");
            return;
        }
        if (arguments.size() == 1) {
            if (Equal_ignoring_case(arguments[0], "default")) {
                own.reset();
            } else if (Equal_ignoring_case(arguments[0], "on")) {
                own = true;
            } else if (Equal_ignoring_case(arguments[0], "off")) {
                own = false;
            } else {
                Add_error(result, "Write on, off or default");
                return;
            }
        }
        const bool value = own.value_or(default_value);
        Add_info(result, std::string(label) + " = " + (value ? "on" : "off") + Origin(own.has_value()));
    }

    void Run_fraction(const Arguments& arguments, Command_context& context, Command_result& result) {
        Run_on_off_setting("Fraction behind the number", context.session_settings.show_fraction,
                           context.defaults.output.show_fraction, arguments, result);
    }

    void Run_time(const Arguments& arguments, Command_context& context, Command_result& result) {
        Run_on_off_setting("Time behind the result", context.session_settings.show_time, context.defaults.show_time, arguments, result);
    }

    void Run_settings(const Arguments&, Command_context& context, Command_result& result) {
        const dSettings::Effective_settings effective = lang::Get_effective_settings(context.defaults, context.session_settings);
        for (const Integer_setting* setting : {&DIGITS_SETTING, &GUARD_SETTING, &SHOWN_SETTING, &SCIENTIFIC_FROM_SETTING,
                                               &SCIENTIFIC_BELOW_SETTING}) {
            Add_info(result, Describe_integer(*setting, context));
        }
        Run_notation({}, context, result);
        Run_fraction({}, context, result);
        Run_time({}, context, result);
        Add_info(result, std::format("Calculations use N + G = {} digits", effective.precision.Working_digits()));
    }

    void Run_why(const Arguments&, Command_context& context, Command_result& result) {
        Add_info(result, context.session.Explain_last_result());
    }

    void Run_vars(const Arguments&, Command_context& context, Command_result& result) {
        const dSettings::Effective_settings effective = lang::Get_effective_settings(context.defaults, context.session_settings);
        const lang::Variables& variables = context.session.Get_variables();
        if (variables.values.empty() && variables.functions.empty() && !variables.ans) {
            Add_info(result, "There are no variables yet");
            return;
        }
        for (const auto& [name, value] : variables.values) { // A std::map, so sorted by name
            Add_info(result, name + " " + lang::Result_to_text(value, effective.output, effective.precision));
        }
        for (const auto& [name, function] : variables.functions) {
            Add_info(result, function.text);
        }
        if (variables.ans) {
            Add_info(result, "ans " + lang::Result_to_text(*variables.ans, effective.output, effective.precision));
        }
    }

    void Run_delete(const Arguments& arguments, Command_context& context, Command_result& result) {
        if (arguments.empty()) {
            Add_error(result, "Write the names to delete, like /delete x f");
            return;
        }
        for (const std::string_view name : arguments) {
            if (lang::Is_ans(name)) {
                Add_error(result, "ans can not be deleted, use /reset to delete everything");
            } else if (context.session.Delete_name(name)) {
                Add_info(result, "Deleted " + std::string(name));
            } else {
                Add_error(result, "There is no variable or function \"" + std::string(name) + "\"");
            }
        }
    }

    void Run_reset(const Arguments&, Command_context& context, Command_result& result) {
        context.session.Delete_all();
        Add_info(result, "Deleted all variables, functions and ans");
    }

    // "3 variables", "1 function"
    std::string Count_text(std::size_t count, std::string_view one, std::string_view many) {
        return std::to_string(count) + " " + std::string(count == 1 ? one : many);
    }

    // The words again, for a file name with spaces
    std::string Join_words(const Arguments& arguments) {
        std::string text;
        for (const std::string_view word : arguments) {
            text += (text.empty() ? "" : " ") + std::string(word);
        }
        return text;
    }

    void Run_save(const Arguments& arguments, Command_context& context, Command_result& result) {
        if (context.file == nullptr) {
            Add_error(result, "This console can not save");
            return;
        }
        std::filesystem::path path;
        if (arguments.empty()) {
            if (context.file->empty()) {
                Add_error(result, "Write a name, like /save my_session");
                return;
            }
            path = *context.file;
        } else {
            path = lang::Get_session_path(context.sessions_folder, Join_words(arguments));
        }
        const lang::Session_state state{
            context.session.Get_variables(), context.session.Get_last_input(), context.session.Get_last_losses(),
            context.session_settings, std::vector<Line>(context.lines.begin(), context.lines.end()),
            std::vector<std::string>(context.inputs.begin(), context.inputs.end()),
        };
        std::error_code ignored;
        const bool replaced = path != *context.file && std::filesystem::exists(path, ignored);
        try {
            if (path.has_parent_path()) {
                std::filesystem::create_directories(path.parent_path());
            }
            util::Write_file(path, lang::Session_to_json(state));
        } catch (const std::exception& e) {
            Add_error(result, std::string("Could not save: ") + e.what());
            return;
        }
        *context.file = path;
        Add_info(result, "Saved to " + util::Path_to_text(path) + (replaced ? " (the old file was replaced)" : ""));
    }

    void Run_load(const Arguments& arguments, Command_context& context, Command_result& result) {
        if (context.file == nullptr) {
            Add_error(result, "This console can not load");
            return;
        }
        if (arguments.empty()) {
            const std::vector<std::string> names = lang::List_session_files(context.sessions_folder);
            const std::string folder = util::Path_to_text(context.sessions_folder);
            if (names.empty()) {
                Add_info(result, "There are no saved sessions in " + folder + " yet. Save one with /save name.");
                return;
            }
            Add_info(result, "Saved sessions in " + folder + ":");
            for (const std::string& name : names) {
                Add_info(result, "  " + name);
            }
            Add_info(result, "Load one with /load name");
            return;
        }
        const std::filesystem::path path = lang::Get_session_path(context.sessions_folder, Join_words(arguments));
        const std::optional<std::string> text = util::Try_read_file(path);
        if (!text) {
            Add_error(result, "There is no file " + util::Path_to_text(path) + " (see /load for the saved sessions)");
            return;
        }
        std::vector<std::string> problems;
        lang::Session_state state;
        try {
            state = lang::Session_from_json(*text, problems);
        } catch (const std::exception& e) {
            Add_error(result, "Could not load " + util::Path_to_text(path) + ": " + e.what());
            return; // Nothing changed
        }
        const std::size_t variable_count = state.variables.values.size();
        const std::size_t function_count = state.variables.functions.size();
        context.session.Restore(std::move(state.variables), std::move(state.last_input), std::move(state.last_losses));
        context.session_settings = state.settings;
        *context.file = path;
        result.loaded_lines = std::move(state.lines);
        result.loaded_inputs = std::move(state.inputs);
        Add_info(result, "Loaded " + util::Path_to_text(path) + ": " + Count_text(variable_count, "variable", "variables")
                         + ", " + Count_text(function_count, "function", "functions"));
        for (const std::string& problem : problems) {
            Add_error(result, problem);
        }
    }

    void Run_clear(const Arguments&, Command_context&, Command_result& result) {
        result.clear_console = true;
    }

    void Run_exit(const Arguments&, Command_context&, Command_result& result) {
        result.exit = true;
    }

    void Run_help(const Arguments&, Command_context&, Command_result& result) {
        Add_info(result, lang::Get_help_text());
    }

    void Run_syntax(const Arguments&, Command_context&, Command_result& result) {
        Add_info(result, lang::Get_syntax_text());
    }

    void Run_functions(const Arguments&, Command_context&, Command_result& result) {
        Add_info(result, lang::Get_functions_text());
    }

    struct Command {
        std::string_view name;
        std::string_view other_name; // Like in the old version, or empty
        std::string_view arguments;  // For the help text
        std::string_view description;
        void (*run)(const Arguments&, Command_context&, Command_result&);
    };

    const std::array<Command, 21> COMMANDS = {{
        {"help", "", "", "Show this help", Run_help},
        {"syntax", "", "", "What you can type: numbers, operators, variables", Run_syntax},
        {"func", "", "", "All functions, by category", Run_functions},
        {"why", "", "", "Show why the last result is not exact", Run_why},
        {"vars", "get_all", "", "Show all variables and functions", Run_vars},
        {"delete", "del", "x f ...", "Delete variables and functions", Run_delete},
        {"reset", "", "", "Delete all variables, functions and ans", Run_reset},
        {"clear", "", "", "Clear the console", Run_clear},
        {"settings", "", "", "Show the settings of this tab", Run_settings},
        {"digits", "", "[N]", "Significant digits N",
         [](const Arguments& a, Command_context& c, Command_result& r) { Run_integer_setting(DIGITS_SETTING, a, c, r); }},
        {"guard", "", "[G]", "Guard digits G, in % of N",
         [](const Arguments& a, Command_context& c, Command_result& r) { Run_integer_setting(GUARD_SETTING, a, c, r); }},
        {"shown", "", "[D]", "Shown digits D of a result",
         [](const Arguments& a, Command_context& c, Command_result& r) { Run_integer_setting(SHOWN_SETTING, a, c, r); }},
        {"notation", "", "[auto|plain|scientific]", "How results are written", Run_notation},
        {"sci_from", "", "[a]", "Auto notation: scientific from 10^a",
         [](const Arguments& a, Command_context& c, Command_result& r) { Run_integer_setting(SCIENTIFIC_FROM_SETTING, a, c, r); }},
        {"sci_below", "", "[b]", "Auto notation: scientific below 10^-b",
         [](const Arguments& a, Command_context& c, Command_result& r) { Run_integer_setting(SCIENTIFIC_BELOW_SETTING, a, c, r); }},
        {"fraction", "", "[on|off]", "Show a short fraction behind a cut number",
         [](const Arguments& a, Command_context& c, Command_result& r) { Run_fraction(a, c, r); }},
        {"time", "", "[on|off]", "Show how long each calculation took", Run_time},
        {"save", "", "[name]", "Save this tab: variables, functions, settings, lines", Run_save},
        {"load", "", "[name]", "Load a saved session into this tab; without a name: list them", Run_load},
        {"exit", "quit", "", "Close the program", Run_exit},
        // Planned, so the help can say when they come
        {"graph", "", "f(x)", "Draw a graph (comes in a later version)", nullptr},
    }};
}

namespace lang {

    Command_result Run_command(std::string_view line, Command_context& context) {
        Command_result result;
        Arguments words = Split_words(line);
        if (words.empty() || words[0].size() < 2) {
            Add_error(result, "Write a command after the /, see /help");
            return result;
        }
        const std::string_view name = words[0].substr(1);
        words.erase(words.begin());
        for (const Command& command : COMMANDS) {
            if (Equal_ignoring_case(name, command.name) || (!command.other_name.empty() && Equal_ignoring_case(name, command.other_name))) {
                if (command.run == nullptr) {
                    Add_error(result, "/" + std::string(command.name) + " comes in a later version");
                } else {
                    command.run(words, context, result);
                }
                return result;
            }
        }
        Add_error(result, "Unknown command /" + std::string(name) + ", see /help");
        return result;
    }

    std::vector<Command_help> Get_command_help() {
        std::vector<Command_help> help;
        for (const Command& command : COMMANDS) {
            if (command.run == nullptr) {
                continue; // Planned for a later version
            }
            std::string usage = "/" + std::string(command.name) + (command.arguments.empty() ? "" : " " + std::string(command.arguments));
            if (!command.other_name.empty()) {
                usage += " (/" + std::string(command.other_name) + ")";
            }
            help.push_back(Command_help{std::move(usage), std::string(command.description)});
        }
        return help;
    }

    std::string Get_help_text() {
        std::string text = "Commands:";
        for (const Command_help& command : Get_command_help()) {
            text += std::format("\n  {:<36}{}", command.usage, command.description); // Room for the longest usage and 2 spaces
        }
        text += "\n" + std::string(SETTINGS_NOTE);
        return text;
    }

    std::vector<Syntax_help> Get_syntax_help() {
        return {
            {"Numbers", "12   3.25   .5   1.5e10   2E-3", ""},
            {"Operators", "+ - * / % ^", "2^3^2 = 2^9,  -2^2 = -4,  -7 % 3 = 2"},
            {"Powers", "2^0.5   8^(2/3)   (-8)^(1/3)", "Exact when possible: 8^(2/3) = 4"},
            {"Compare", "< > <= >= == !=", "Give 1 (true) or 0 (false)"},
            {"Logic", "& | !", "0 is false, every other number is true"},
            {"Brackets", "( )", "Multiply with *: 2*x, not 2x"},
            {"Variables", "x = 5", "Then x * 2. Names are case-sensitive: x and X are two variables."},
            {"Last result", "ans", "The result of the last line"},
            {"Own functions", "f(x, y) := x*y + 2", "Then f(3, 5). Can call itself: fac(n) := If(n < 2, 1, n * fac(n - 1))"},
            {"Functions", "Sqrt(2)   Max(1, 2, 3)", "Names work in any case: fac(5) = Fac(5). See /func."},
            {"Constants", "Pi   E   G   C   U", "Sin(Pi/6) = 0.5 (angles in radians). E, G, C, U only as capitals."},
        };
    }

    std::string Get_syntax_text() {
        std::string text = "What you can type:";
        for (const Syntax_help& row : Get_syntax_help()) {
            std::string line = std::format("\n  {:<13}{:<32}{}", row.what + ":", row.example, row.note);
            line.erase(line.find_last_not_of(' ') + 1); // No spaces at the end when there is no note
            text += line;
        }
        text += "\n" + std::string(RESULT_NOTE);
        return text;
    }

    std::string Get_functions_text() {
        std::string text = "Functions (names work in any case):";
        for (std::size_t category = 0; category < fn::FUNCTION_CATEGORY_NAMES.size(); category++) {
            text += "\n" + std::string(fn::FUNCTION_CATEGORY_NAMES[category]) + ":";
            for (const fn::Builtin& builtin : fn::Get_builtins()) {
                if (static_cast<std::size_t>(builtin.category) == category) {
                    text += std::format("\n  {:<32}{}", builtin.usage, builtin.description);
                }
            }
        }
        text += "\nConstants:";
        for (const fn::Constant& constant : fn::Get_constants()) {
            text += std::format("\n  {:<32}{}", std::string(constant.name) + " = " + std::string(constant.shown),
                                constant.description);
        }
        text += "\n" + std::string(CONSTANTS_NOTE);
        text += "\n" + std::string(LATER_NOTE);
        return text;
    }
}
