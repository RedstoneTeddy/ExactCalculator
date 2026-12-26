#include "commands.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <set>
#include <string>

#include "../functions/builtins.hpp"
#include "../functions/constants.hpp"
#include "../functions/function_help.hpp"
#include "../utilities/file_handler.hpp"
#include "console_export.hpp"
#include "language_error.hpp"
#include "parser.hpp"
#include "session_file.hpp"
#include "settings.hpp"
#include "tokenizer.hpp"

// "Library-private" functions
namespace {
    // Whether the text has the name "name" (a text the tokenizer refuses: no, its error is shown elsewhere)
    bool Reads_name_token(std::string_view text, std::string_view name) {
        try {
            for (const dLanguage::Token& token : lang::Tokenize(text)) {
                if (token.kind == dLanguage::Token_kind::NAME && token.text == name) {
                    return true;
                }
            }
        } catch (const std::exception&) {
            // The parser shows the error
        }
        return false;
    }

    std::string_view Trimmed(std::string_view text) {
        const std::size_t first = text.find_first_not_of(" \t");
        if (first == std::string_view::npos) {
            return {};
        }
        return text.substr(first, text.find_last_not_of(" \t") + 1 - first);
    }

    // The names a tree reads, and the names it binds (Sum(k, k=1, 5) binds k)
    void Collect_names(const dLanguage::Node& node, std::set<std::string>& names, std::set<std::string>& bound) {
        if (node.kind == dLanguage::Node_kind::NAME) {
            names.insert(node.text);
        } else if (node.kind == dLanguage::Node_kind::ASSIGN) {
            bound.insert(node.text);
        }
        for (const auto& child : node.children) {
            Collect_names(*child, names, bound);
        }
    }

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

    // Splits at spaces: "/delete  x f" -> {"/delete", "x", "f"}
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

    // ---- /settings: shows them; they are changed in the settings window ----

    struct Integer_setting {
        std::string_view label; // "N (significant digits)"
        std::optional<std::int32_t> Session_settings::* session_value;
        std::int32_t (*default_value)(const Calculation_settings&);
    };

    const std::array<Integer_setting, 5> INTEGER_SETTINGS = {{
        {"N (significant digits)", &Session_settings::significant_digits,
         [](const Calculation_settings& d) { return d.significant_digits; }},
        {"G (guard digits, in % of N)", &Session_settings::guard_percent, [](const Calculation_settings& d) { return d.guard_percent; }},
        {"D (shown digits)", &Session_settings::output_digits, [](const Calculation_settings& d) { return d.output.output_digits; }},
        {"a (Auto: scientific from 10^a)", &Session_settings::scientific_from,
         [](const Calculation_settings& d) { return d.output.scientific_from; }},
        {"b (Auto: scientific below 10^-b)", &Session_settings::scientific_below,
         [](const Calculation_settings& d) { return d.output.scientific_below; }},
    }};

    std::string On_off(const std::optional<bool>& own, bool default_value) {
        return std::string(own.value_or(default_value) ? "on" : "off") + Origin(own.has_value());
    }

    void Run_settings(const Arguments& arguments, Command_context& context, Command_result& result) {
        if (!arguments.empty()) {
            Add_error(result, "Settings are changed in the settings window (Ctrl+,), /settings only shows them");
            return;
        }
        const Session_settings& own = context.session_settings;
        const Calculation_settings& defaults = context.defaults;
        for (const Integer_setting& setting : INTEGER_SETTINGS) {
            const std::optional<std::int32_t>& value = own.*setting.session_value;
            Add_info(result, std::format("{} = {}{}", setting.label, value.value_or(setting.default_value(defaults)),
                                         Origin(value.has_value())));
        }
        Add_info(result, "Notation = " + std::string(lang::Notation_to_text(own.notation.value_or(defaults.output.notation)))
                         + Origin(own.notation.has_value()));
        Add_info(result, "Fraction behind the number = " + On_off(own.show_fraction, defaults.output.show_fraction));
        Add_info(result, "Digits in groups = " + On_off(own.group_digits, defaults.output.group_digits));
        Add_info(result, "Time behind the result = " + On_off(own.show_time, defaults.show_time));
        Add_info(result, "Complex results (Sqrt(-4) = 2i) = " + On_off(own.complex_results, defaults.complex_results));
        const dSettings::Effective_settings effective = lang::Get_effective_settings(defaults, own);
        Add_info(result, std::format("Calculations use N + G = {} digits", effective.precision.Working_digits()));
        Add_info(result, std::string(lang::SETTINGS_NOTE));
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
        Add_info(result, "Deleted all variables, functions and ans (/undo brings them back)");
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
            context.tab_name == nullptr ? std::string() : *context.tab_name,
            std::vector<dGraph::Graph>(context.graphs.begin(), context.graphs.end()),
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
        result.saved_or_loaded = true;
        Add_info(result, "Saved to " + util::Path_to_text(path) + (replaced ? " (the old file was replaced)" : ""));
    }

    void Run_export(const Arguments& arguments, Command_context& context, Command_result& result) {
        if (arguments.empty()) {
            Add_error(result, "Write a name, like /export notes.md (Markdown) or /export notes.tex (LaTeX)");
            return;
        }
        const std::filesystem::path path = lang::Get_export_path(context.sessions_folder, Join_words(arguments));
        const std::optional<lang::Export_format> format = lang::Export_format_of(path);
        if (!format) {
            Add_error(result, "/export writes Markdown (.md) or LaTeX (.tex), not " + util::Path_to_text(path.extension()));
            return;
        }
        const std::string title = context.tab_name == nullptr ? std::string() : *context.tab_name;
        const std::string text = *format == lang::Export_format::LATEX ? lang::Lines_to_latex(context.lines, title)
                                                                        : lang::Lines_to_markdown(context.lines, title);
        std::error_code ignored;
        const bool replaced = std::filesystem::exists(path, ignored);
        try {
            if (path.has_parent_path()) {
                std::filesystem::create_directories(path.parent_path());
            }
            util::Write_file(path, text);
        } catch (const std::exception& e) {
            Add_error(result, std::string("Could not export: ") + e.what());
            return;
        }
        Add_info(result, "Exported " + Count_text(context.lines.size(), "line", "lines") + " to " + util::Path_to_text(path)
                         + (replaced ? " (the old file was replaced)" : ""));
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
        if (context.tab_name != nullptr) {
            *context.tab_name = std::move(state.name); // A file without a name takes the old name away
        }
        result.loaded_lines = std::move(state.lines);
        result.loaded_inputs = std::move(state.inputs);
        result.loaded_graphs = std::move(state.graphs);
        result.saved_or_loaded = true;
        Add_info(result, "Loaded " + util::Path_to_text(path) + ": " + Count_text(variable_count, "variable", "variables")
                         + ", " + Count_text(function_count, "function", "functions"));
        for (const std::string& problem : problems) {
            Add_error(result, problem);
        }
    }

    void Run_clear(const Arguments&, Command_context&, Command_result& result) {
        result.clear_console = true;
    }

    void Run_undo(const Arguments&, Command_context&, Command_result& result) {
        result.undo = true; // The console has what /undo brings back
    }

    // "x^2, x^3": a point without "()" that reads x (or y in 3D) was meant as several functions. A curve has t, and
    // with "()" it is clearly a curve.
    bool Looks_like_several_functions(std::string_view text, bool three_d) {
        const std::optional<std::vector<lang::Point_part>> parts = lang::Split_point(text);
        if (!parts || (*parts)[0].start != text.find_first_not_of(" \t")) {
            return false;
        }
        try {
            for (const dLanguage::Token& token : lang::Tokenize(text)) {
                if (token.kind == dLanguage::Token_kind::NAME && (token.text == "x" || (three_d && token.text == "y"))) {
                    return true;
                }
            }
        } catch (const std::exception&) {
            // The parser shows the error
        }
        return false;
    }

    // /graph and /graph3d: the functions are checked here, so a typo shows up in the console at once. Without
    // functions an empty graph opens, to write them in its sidebar.
    void Open_graph(const Arguments& arguments, Command_result& result, bool three_d) {
        const std::vector<std::string> texts = lang::Split_functions(Join_words(arguments));
        if (texts.empty()) {
            result.new_graph = std::vector<dGraph::Function>{};
            result.new_graph_3d = three_d;
            Add_info(result, three_d ? "Opened an empty 3D graph" : "Opened an empty graph");
            return;
        }
        bool all_fine = true;
        for (const std::string& text : texts) {
            // A relation like x^2 + y^2 = 4 or y < x^2 (section 8.5), or x^2 + y^2 + z^2 = 1 in 3D (section 8.9), each
            // side checked on its own
            if (const std::optional<lang::Relation> relation = lang::Split_relation(text)) {
                if (const std::string error = lang::Relation_error(text, *relation, three_d); !error.empty()) {
                    Add_error(result, "In " + text + ":");
                    Add_error(result, error);
                    all_fine = false;
                }
                continue;
            }
            if (Looks_like_several_functions(text, three_d)) {
                Add_error(result, "In " + text + ": a \",\" makes points or a curve, like (t, t^2) or [1, 2, 3], [2, 4, 5]");
                Add_error(result, three_d ? "For several functions use \";\": /graph3d x^2 + y^2; x*y"
                                          : "For several functions use \";\": /graph x^2; x^3");
                all_fine = false;
                continue;
            }
            try {
                if (lang::Parse_graph_function(text, three_d).Has_definition()) {
                    Add_error(result, text + (three_d ? ": define functions first, then draw them: /graph3d f(x, y)"
                                                      : ": define functions first, then draw them: /graph f(x)"));
                    all_fine = false;
                }
            } catch (const lang::Language_error& e) {
                Add_error(result, "In " + text + ":");
                Add_error(result, lang::Mark_in_input(text, e.Get_span(), e.what()));
                all_fine = false;
            }
        }
        if (!all_fine) {
            return;
        }
        std::vector<dGraph::Function> functions;
        std::string list;
        for (std::size_t i = 0; i < texts.size(); i++) {
            functions.push_back(dGraph::Function{texts[i], static_cast<int>(i % dGraph::COLOR_COUNT), true});
            list += (i == 0 ? "" : ", ") + texts[i];
        }
        result.new_graph = std::move(functions);
        result.new_graph_3d = three_d;
        Add_info(result, std::string(three_d ? "Opened a 3D graph of " : "Opened a graph of ") + list);
    }

    void Run_graph(const Arguments& arguments, Command_context&, Command_result& result) {
        Open_graph(arguments, result, false);
    }

    void Run_graph_3d(const Arguments& arguments, Command_context&, Command_result& result) {
        Open_graph(arguments, result, true);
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

    void Run_functions(const Arguments& arguments, Command_context& context, Command_result& result) {
        if (arguments.empty()) {
            Add_info(result, lang::Get_functions_text());
            return;
        }
        for (const std::string_view name : arguments) {
            const lang::Variables& variables = context.session.Get_variables();
            if (const auto function = variables.functions.find(name); function != variables.functions.end()) {
                Add_info(result, "Your function: " + function->second.text);
            } else if (const std::optional<std::string> details = lang::Get_function_details(name)) {
                Add_info(result, *details);
            } else {
                Add_error(result, "There is no function or constant \"" + std::string(name) + "\", see /func for all");
            }
        }
    }

    struct Command {
        std::string_view name;
        std::string_view other_name; // Like in the old version, or empty
        std::string_view arguments;  // For the help text
        std::string_view description;
        void (*run)(const Arguments&, Command_context&, Command_result&);
    };

    const std::array<Command, 16> COMMANDS = {{
        {"help", "", "", "Show this help", Run_help},
        {"syntax", "", "", "What you can type: numbers, operators, variables", Run_syntax},
        {"func", "", "[name]", "All functions by category, or the details of one: /func Round", Run_functions},
        {"why", "", "", "Show why the last result is not exact", Run_why},
        {"vars", "get_all", "", "Show all variables and functions", Run_vars},
        {"delete", "del", "x f ...", "Delete variables and functions", Run_delete},
        {"reset", "", "", "Delete all variables, functions and ans", Run_reset},
        {"clear", "", "", "Clear the console", Run_clear},
        {"undo", "", "", "Bring back what the last /clear, /reset or /delete took away", Run_undo},
        {"settings", "", "", "Show the settings of this tab (change them with Ctrl+,)", Run_settings},
        {"save", "", "[name]", "Save this tab: variables, functions, settings, lines", Run_save},
        {"load", "", "[name]", "Load a saved session into this tab; without a name: list them", Run_load},
        {"export", "", "name.md", "Write the lines of this tab as Markdown (.md) or LaTeX (.tex), with the results as formulas", Run_export},
        {"graph", "", "f(x); g(x)", "Draw functions of x, curves (x(t), y(t)) or relations like x^2 + y^2 = 4 and y < x^2 in a graph tab: /graph x^2; (Cos(t), Sin(t))", Run_graph},
        {"graph3d", "graph3", "f(x, y); ...", "Draw surfaces z = f(x, y), curves (x(t), y(t), z(t)) or surfaces (x(u, v), y(u, v), z(u, v)) in a 3D graph tab: /graph3d x^2 - y^2", Run_graph_3d},
        {"exit", "quit", "", "Close the program", Run_exit},
    }};

    // The command of "/del x": its entry in COMMANDS (by its name or other name, any case), or null
    const Command* Find_command(std::string_view name) {
        for (const Command& command : COMMANDS) {
            if (Equal_ignoring_case(name, command.name) || (!command.other_name.empty() && Equal_ignoring_case(name, command.other_name))) {
                return &command;
            }
        }
        return nullptr;
    }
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
        const Command* command = Find_command(name);
        if (command == nullptr) {
            Add_error(result, "Unknown command /" + std::string(name) + ", see /help");
        } else if (command->run == nullptr) {
            Add_error(result, "/" + std::string(command->name) + " comes in a later version");
        } else {
            command->run(words, context, result);
        }
        return result;
    }

    std::optional<std::string> Get_undoable_command(std::string_view line) {
        const Arguments words = Split_words(line);
        if (words.empty() || words[0].size() < 2) {
            return std::nullopt;
        }
        const Command* command = Find_command(words[0].substr(1));
        if (command == nullptr || (command->name != "clear" && command->name != "reset" && command->name != "delete")) {
            return std::nullopt;
        }
        return "/" + std::string(command->name);
    }

    std::optional<std::string> Get_function_details(std::string_view name) {
        if (const fn::Constant* constant = fn::Find_constant(name)) {
            return std::string(constant->name) + " = " + std::string(constant->shown) + "\n  " + std::string(constant->description);
        }
        const fn::Builtin* builtin = fn::Find_builtin(name);
        const fn::Function_help* help = fn::Find_function_help(name);
        if (builtin == nullptr || help == nullptr) {
            return std::nullopt;
        }
        std::string text = std::string(builtin->usage) + "  (" + std::string(fn::FUNCTION_CATEGORY_NAMES[static_cast<std::size_t>(builtin->category)]) + ")";
        std::string_view details = help->details;
        while (!details.empty()) {
            const std::size_t end = std::min(details.find('\n'), details.size());
            text += "\n  " + std::string(details.substr(0, end));
            details.remove_prefix(std::min(end + 1, details.size()));
        }
        for (const fn::Parameter_help& parameter : fn::Get_all_parameters(*help)) {
            text += std::format("\n    {:<6}{}", parameter.name, parameter.description);
        }
        return text;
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
            {"Lists", "[5, 1, 2]   x[0]   x[-1]", "Index from 0, -1 is the last. Math goes item by item: [1, 2] * 3 = [3, 6]"},
            {"Change item", "x[0] = 7", "Only for a variable that holds a list. The result is the whole list."},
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
                    text += std::format("\n  {:<34} {}", builtin.usage, builtin.description);
                }
            }
        }
        text += "\nConstants:";
        for (const fn::Constant& constant : fn::Get_constants()) {
            text += std::format("\n  {:<34} {}", std::string(constant.name) + " = " + std::string(constant.shown),
                                constant.description);
        }
        text += "\n" + std::string(CONSTANTS_NOTE);
        return text;
    }

    std::optional<std::vector<Point_part>> Split_point(std::string_view text) {
        const std::size_t first = text.find_first_not_of(" \t");
        if (first == std::string_view::npos) {
            return std::nullopt;
        }
        const std::size_t last = text.find_last_not_of(" \t");
        // The commas outside of any bracket: "[1, 2], [3, 4]" is a point without its "()"
        const auto commas_at = [&](std::size_t from, std::size_t to, int inside) -> std::optional<std::vector<std::size_t>> {
            int depth = 0;
            std::vector<std::size_t> commas;
            for (std::size_t i = from; i <= to; i++) {
                const char c = text[i];
                if (c == '(' || c == '[') {
                    depth++;
                } else if (c == ')' || c == ']') {
                    depth--;
                    if (depth < 0 || (inside == 1 && depth == 0 && i != to)) {
                        return std::nullopt; // Like "(a, b) + (c, d)", or a ")" too many
                    }
                } else if (c == ',' && depth == inside) {
                    commas.push_back(i);
                }
            }
            if (commas.empty() || depth != 0) {
                return std::nullopt;
            }
            return commas;
        };
        std::size_t part_start = first;
        std::size_t part_end = last + 1;
        // "(x, y)": the "(" at the start must close at the end, with at least one "," directly inside
        std::optional<std::vector<std::size_t>> commas;
        if (text[first] == '(' && text[last] == ')') {
            commas = commas_at(first, last, 1);
            part_start = first + 1;
            part_end = last;
        }
        if (!commas) {
            commas = commas_at(first, last, 0);
            part_start = first;
            part_end = last + 1;
        }
        if (!commas) {
            return std::nullopt;
        }
        std::vector<Point_part> parts;
        for (const std::size_t comma : *commas) {
            parts.push_back(Point_part{text.substr(part_start, comma - part_start), part_start});
            part_start = comma + 1;
        }
        parts.push_back(Point_part{text.substr(part_start, part_end - part_start), part_start});
        return parts;
    }

    std::optional<Curve_parts> Split_curve(std::string_view text) {
        const std::optional<std::vector<Point_part>> parts = Split_point(text);
        if (!parts || parts->size() != 2) {
            return std::nullopt;
        }
        return Curve_parts{(*parts)[0].text, (*parts)[0].start, (*parts)[1].text, (*parts)[1].start};
    }

    bool Graph_trees::Has_definition() const {
        return std::ranges::any_of(std::array{this->x.get(), this->y.get(), this->z.get()}, [](const dLanguage::Node* tree) {
            return tree != nullptr && tree->kind == dLanguage::Node_kind::DEFINE;
        });
    }

    bool Relation::Is_function_of_x() const {
        return this->kind == Relation_kind::EQUAL && Trimmed(this->left) == "y" && !Reads_name_token(this->right, "y"); // y = y^2 + x is a curve
    }

    bool Relation::Is_function_of_xy() const {
        return this->kind == Relation_kind::EQUAL && Trimmed(this->left) == "z" && !Reads_name_token(this->right, "z");
    }

    std::string Relation::Difference() const {
        return "(" + this->left + ") - (" + this->right + ")";
    }

    std::optional<Relation> Split_relation(std::string_view text) {
        std::vector<dLanguage::Token> tokens;
        try {
            tokens = lang::Tokenize(text);
        } catch (const std::exception&) {
            return std::nullopt;
        }
        int depth = 0;
        std::optional<dLanguage::Token> found;
        for (const dLanguage::Token& token : tokens) {
            switch (token.kind) {
                case dLanguage::Token_kind::LEFT_PAREN:
                case dLanguage::Token_kind::LEFT_BRACKET: depth++; break;
                case dLanguage::Token_kind::RIGHT_PAREN:
                case dLanguage::Token_kind::RIGHT_BRACKET: depth--; break;
                case dLanguage::Token_kind::DEFINE: return std::nullopt; // f(x) := ...
                case dLanguage::Token_kind::ASSIGN:
                case dLanguage::Token_kind::EQUAL:
                case dLanguage::Token_kind::LESS:
                case dLanguage::Token_kind::LESS_EQUAL:
                case dLanguage::Token_kind::GREATER:
                case dLanguage::Token_kind::GREATER_EQUAL:
                    if (depth == 0) {
                        if (found) {
                            return std::nullopt; // 0 < x < 1: not one relation
                        }
                        found = token;
                    }
                    break;
                default: break;
            }
        }
        if (!found) {
            return std::nullopt;
        }
        Relation relation;
        const std::size_t end = found->span.position + found->span.length;
        relation.left = std::string(text.substr(0, found->span.position));
        relation.left_start = 0;
        relation.right = std::string(text.substr(end));
        relation.right_start = end;
        if (Trimmed(relation.left).empty() || Trimmed(relation.right).empty()) {
            return std::nullopt;
        }
        switch (found->kind) {
            case dLanguage::Token_kind::LESS: relation.kind = Relation_kind::LESS; break;
            case dLanguage::Token_kind::LESS_EQUAL: relation.kind = Relation_kind::LESS_EQUAL; break;
            case dLanguage::Token_kind::GREATER: relation.kind = Relation_kind::GREATER; break;
            case dLanguage::Token_kind::GREATER_EQUAL: relation.kind = Relation_kind::GREATER_EQUAL; break;
            default: relation.kind = Relation_kind::EQUAL; break;
        }
        return relation;
    }

    std::string Relation_error(std::string_view text, const Relation& relation, bool three_d, const Variables* variables) {
        std::vector<std::shared_ptr<const dLanguage::Node>> trees;
        std::vector<Graph_part> parts;
        for (const auto& [side, start] : {std::pair(&relation.left, relation.left_start), std::pair(&relation.right, relation.right_start)}) {
            try {
                trees.push_back(lang::Parse(*side));
                parts.push_back(Graph_part{trees.back().get(), start});
            } catch (const lang::Language_error& e) {
                const dLanguage::Span span = e.Get_span();
                return lang::Mark_in_input(text, dLanguage::Span{span.position + start, span.length}, e.what());
            }
        }
        if (three_d && relation.kind != Relation_kind::EQUAL) {
            return "A 3D graph draws only equations, like x^2 + y^2 + z^2 = 1 (a surface), not <, <=, > or >=";
        }
        if (variables != nullptr) {
            return Undefined_name_error(text, parts, *variables, three_d ? std::vector<std::string>{"x", "y", "z"} : std::vector<std::string>{"x", "y"});
        }
        return "";
    }

    std::string Undefined_name_error(std::string_view text, const std::vector<Graph_part>& parts, const Variables& variables,
                                     const std::vector<std::string>& graph_names, std::string_view hint) {
        std::set<std::string> names;
        std::set<std::string> bound(graph_names.begin(), graph_names.end());
        for (const Graph_part& part : parts) {
            Collect_names(*part.tree, names, bound);
        }
        // Depth first from the left: the first undefined name in the text, not the first in the alphabet
        const auto find = [&](this const auto& self, const dLanguage::Node& node) -> const dLanguage::Node* {
            if (node.kind == dLanguage::Node_kind::NAME && !bound.contains(node.text) && !Is_ans(node.text)
                && !variables.values.contains(node.text) && !variables.functions.contains(node.text)
                && fn::Find_constant(node.text) == nullptr && fn::Find_builtin(node.text) == nullptr) {
                return &node;
            }
            for (const auto& child : node.children) {
                if (const dLanguage::Node* found = self(*child)) {
                    return found;
                }
            }
            return nullptr;
        };
        for (const Graph_part& part : parts) {
            if (const dLanguage::Node* name = find(*part.tree)) {
                const dLanguage::Span span{name->span.position + part.start, name->span.length};
                return lang::Mark_in_input(text, span, "\"" + name->text + "\" is not defined" + std::string(hint));
            }
        }
        return "";
    }

    bool Graph_trees::Is_parametric_surface() const {
        if (this->x == nullptr || this->z == nullptr) {
            return false;
        }
        std::set<std::string> names;
        std::set<std::string> bound;
        for (const dLanguage::Node* tree : {this->x.get(), this->y.get(), this->z.get()}) {
            Collect_names(*tree, names, bound);
        }
        const auto reads = [&](const std::string& name) { return names.contains(name) && !bound.contains(name); };
        return !reads(CURVE_T) && (reads(SURFACE_U) || reads(SURFACE_V));
    }

    std::vector<std::string> Read_names(const std::vector<Graph_part>& parts, const std::vector<std::string>& candidates) {
        std::set<std::string> names;
        std::set<std::string> bound;
        for (const Graph_part& part : parts) {
            Collect_names(*part.tree, names, bound);
        }
        std::vector<std::string> read;
        for (const std::string& name : candidates) {
            if (names.contains(name) && !bound.contains(name)) {
                read.push_back(name);
            }
        }
        return read;
    }

    bool Is_parametric_surface_text(std::string_view text) {
        try {
            return Parse_graph_function(text, true).Is_parametric_surface();
        } catch (const std::exception&) {
            return false;
        }
    }

    Graph_trees Parse_graph_function(std::string_view text, bool three_d) {
        const std::optional<std::vector<Point_part>> parts = Split_point(text);
        if (!parts) {
            const std::shared_ptr<const dLanguage::Node> tree = lang::Parse(text);
            return three_d ? Graph_trees{nullptr, nullptr, tree} : Graph_trees{nullptr, tree, nullptr};
        }
        const std::size_t first = text.find_first_not_of(" \t");
        const dLanguage::Span whole{first, text.find_last_not_of(" \t") + 1 - first};
        if (three_d && parts->size() != 3) {
            throw Language_error("A curve in 3D needs three parts: (x(t), y(t), z(t))", whole);
        }
        if (!three_d && parts->size() != 2) {
            throw Language_error("A curve needs two parts: (x(t), y(t)). For a curve in 3D use /graph3d", whole);
        }
        // Each part on its own, with errors at their place in the whole text
        const auto parse_part = [](const Point_part& part) -> std::shared_ptr<const dLanguage::Node> {
            try {
                return lang::Parse(part.text);
            } catch (const Language_error& e) {
                const dLanguage::Span span = e.Get_span();
                throw Language_error(e.what(), dLanguage::Span{span.position + part.start, span.length}, e.Get_detail());
            }
        };
        Graph_trees trees{parse_part((*parts)[0]), parse_part((*parts)[1]), nullptr};
        if (three_d) {
            trees.z = parse_part((*parts)[2]);
        }
        return trees;
    }

    bool Is_graph_command(std::string_view name) {
        return Equal_ignoring_case(name, "/graph") || Equal_ignoring_case(name, "/graph3d") || Equal_ignoring_case(name, "/graph3");
    }

    std::vector<std::string> Split_functions(std::string_view text) {
        std::vector<std::string> parts;
        while (true) {
            const std::size_t end = std::min(text.find(';'), text.size());
            const std::string_view part = text.substr(0, end);
            const std::size_t first = part.find_first_not_of(" \t");
            if (first != std::string_view::npos) {
                const std::size_t last = part.find_last_not_of(" \t");
                parts.emplace_back(part.substr(first, last - first + 1));
            }
            if (end == text.size()) {
                return parts;
            }
            text.remove_prefix(end + 1);
        }
    }
}
