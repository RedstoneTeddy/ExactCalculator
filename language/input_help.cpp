#include "input_help.hpp"

#include <algorithm>

#include "../functions/builtins.hpp"
#include "../functions/constants.hpp"
#include "commands.hpp"
#include "../functions/function_help.hpp"

// "Library-private" functions
namespace {
    // "= 5", "≈ 1.414213562…", "a list of 1000 items": a variable in the list of completions
    std::string Short_value(const lang::Value& value, const dNumber::Output_settings& output = {}) {
        if (value.Is_list() && value.Get_items().size() > 5) {
            return "a list of " + std::to_string(value.Get_items().size()) + " items";
        }
        std::string text = lang::Result_to_text(value, output, dNumber::Precision{});
        if (text.size() > 60) {
            std::size_t end = 57;
            while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
                end--; // Not inside a character that has several bytes
            }
            text = text.substr(0, end) + "...";
        }
        return text;
    }

    bool Is_name_start(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
    bool Is_digit(char c) { return c >= '0' && c <= '9'; }
    bool Is_name_part(char c) { return Is_name_start(c) || Is_digit(c); }

    // An open bracket before the cursor
    struct Open_bracket {
        std::string name;   // The name right before "(", empty for "[" or a bracket without a name
        std::size_t commas = 0;
    };

    // One form as parts, with the parameter "active" marked. Past the last parameter of "a, b, ..." it stays on "...".
    std::vector<lang::Signature_part> Make_form(std::string_view name, const std::vector<std::string_view>& parameters,
                                                std::size_t active) {
        const bool any_count = !parameters.empty() && parameters.back() == "...";
        if (any_count && active >= parameters.size()) {
            active = parameters.size() - 1;
        }
        std::vector<lang::Signature_part> parts{{std::string(name) + "(", false}};
        for (std::size_t i = 0; i < parameters.size(); i++) {
            if (i > 0) {
                parts.push_back({", ", false});
            }
            parts.push_back({std::string(parameters[i]), i == active});
        }
        parts.push_back({")", false});
        return parts;
    }
}

namespace lang {

    std::optional<Call_at_cursor> Find_call_at(std::string_view input, std::size_t cursor) {
        const std::string_view text = input.substr(0, std::min(cursor, input.size()));
        std::vector<Open_bracket> open;
        std::string last_name; // The name just before, if nothing else came after it (spaces are fine)
        std::size_t i = 0;
        while (i < text.size()) {
            const char c = text[i];
            if (Is_name_start(c)) {
                const std::size_t start = i;
                while (i < text.size() && Is_name_part(text[i])) {
                    i++;
                }
                last_name = text.substr(start, i - start);
                continue;
            }
            if (Is_digit(c) || c == '.') {
                // A number, also "1.5e-3": its "e" is no name
                while (i < text.size() && (Is_name_part(text[i]) || text[i] == '.'
                       || ((text[i] == '-' || text[i] == '+') && (text[i - 1] == 'e' || text[i - 1] == 'E')))) {
                    i++;
                }
                last_name.clear();
                continue;
            }
            if (c == '(') {
                open.push_back({last_name, 0});
            } else if (c == '[') {
                open.push_back({"", 0});
            } else if ((c == ')' || c == ']') && !open.empty()) {
                open.pop_back();
            } else if (c == ',' && !open.empty()) {
                open.back().commas++;
            }
            if (c != ' ' && c != '\t') {
                last_name.clear();
            }
            i++;
        }
        for (auto bracket = open.rbegin(); bracket != open.rend(); ++bracket) {
            if (!bracket->name.empty()) {
                return Call_at_cursor{bracket->name, bracket->commas};
            }
        }
        return std::nullopt;
    }

    std::optional<Signature_help> Get_signature_help(std::string_view input, std::size_t cursor, const Variables& variables) {
        const std::size_t first = input.find_first_not_of(" \t");
        if (first != std::string_view::npos && input[first] == '/') {
            return std::nullopt; // A command like "/func Round(" calls nothing
        }
        const std::optional<Call_at_cursor> call = Find_call_at(input, cursor);
        if (!call || variables.values.contains(call->name) || Is_ans(call->name)) {
            return std::nullopt;
        }
        Signature_help help;
        // The same order as the evaluator: a function of the user hides a built-in one
        if (const auto function = variables.functions.find(call->name); function != variables.functions.end()) {
            std::vector<std::string_view> parameters;
            for (std::size_t i = 0; i < function->second.Get_parameter_count(); i++) {
                parameters.push_back(function->second.Get_parameter(i));
            }
            help.forms.push_back(Make_form(call->name, parameters, call->argument_index));
            help.description = function->second.text;
            return help;
        }
        const fn::Builtin* builtin = fn::Find_builtin(call->name);
        const fn::Function_help* function_help = fn::Find_function_help(call->name);
        if (builtin == nullptr || function_help == nullptr) {
            return std::nullopt;
        }
        for (const fn::Function_form& form : function_help->forms) {
            std::vector<std::string_view> parameters;
            for (const fn::Parameter_help& parameter : form) {
                parameters.push_back(parameter.name);
            }
            help.forms.push_back(Make_form(builtin->name, parameters, call->argument_index));
            // The description of the active parameter, from the first form that has it
            if (help.active_parameter.empty() && !form.empty()) {
                const bool any_count = form.back().name == "...";
                const std::size_t index = any_count ? std::min(call->argument_index, form.size() - 1) : call->argument_index;
                if (index < form.size()) {
                    help.active_parameter = std::string(form[index].name) + ": " + std::string(form[index].description);
                }
            }
        }
        help.description = builtin->description;
        return help;
    }

    std::vector<Variable_row> Get_variable_rows(const Variables& variables, const dNumber::Output_settings& output) {
        std::vector<Variable_row> rows;
        if (variables.ans) {
            rows.push_back(Variable_row{"ans", Short_value(*variables.ans, output), "ans", Completion_kind::VARIABLE});
        }
        for (const auto& [name, value] : variables.values) {
            rows.push_back(Variable_row{name, Short_value(value, output), name, Completion_kind::VARIABLE});
        }
        for (const auto& [name, function] : variables.functions) {
            rows.push_back(Variable_row{function.Get_head(), function.text, name + "(", Completion_kind::USER_FUNCTION});
        }
        return rows;
    }

    std::string Text_for_insert(std::string_view value) {
        if (value.empty() || value.front() == '[') {
            return std::string(value);
        }
        if (value.front() == '-' || value.find('/') != std::string_view::npos) {
            return "(" + std::string(value) + ")";
        }
        return std::string(value);
    }

    bool Should_insert_ans(std::string_view input, unsigned int typed, bool has_ans) {
        if (!has_ans || input.find_first_not_of(" \t") != std::string_view::npos) {
            return false;
        }
        return typed == '*' || typed == '^' || typed == '%' || typed == '+';
    }

    std::optional<Completion_result> Get_completions(std::string_view input, std::size_t cursor, const Variables& variables) {
        cursor = std::min(cursor, input.size());
        std::size_t start = cursor;
        while (start > 0 && Is_name_part(input[start - 1])) {
            start--;
        }
        std::size_t end = cursor;
        while (end < input.size() && Is_name_part(input[end])) {
            end++;
        }

        // A command at the start of the line
        const std::size_t first = input.find_first_not_of(" \t");
        const bool command_line = first != std::string_view::npos && input[first] == '/';
        if (command_line && start == first + 1) {
            const std::string_view typed = input.substr(start, cursor - start);
            Completion_result result{first, end, {}};
            for (const Command_help& help : Get_command_help()) {
                const std::size_t name_end = help.usage.find(' ');
                const std::string name = help.usage.substr(0, name_end); // "/func"
                const bool has_arguments = name_end != std::string::npos && help.usage.find('(', name_end) != name_end + 1;
                if (name.size() > 1 && name.compare(1, typed.size(), typed) == 0 && name.size() - 1 >= typed.size()) {
                    result.items.push_back(Completion{name + (has_arguments ? " " : ""), Completion_kind::COMMAND, help.description});
                }
            }
            std::ranges::sort(result.items, {}, &Completion::text);
            if (result.items.empty()) {
                return std::nullopt;
            }
            return result;
        }
        if (command_line) {
            // Only the functions of /graph and /graph3d are calculations; other arguments are names of files and so on
            const std::size_t name_end = input.find_first_of(" \t", first);
            if (!Is_graph_command(input.substr(first, name_end - first))) {
                return std::nullopt;
            }
        }
        if (start == cursor || !Is_name_start(input[start])) {
            return std::nullopt; // No word, or the word is part of a number ("2e", "1x")
        }
        if (start > 0 && (Is_digit(input[start - 1]) || input[start - 1] == '.')) {
            return std::nullopt;
        }

        const std::string_view typed = input.substr(start, cursor - start);
        const auto starts_with = [&](std::string_view name, bool any_case) {
            if (name.size() < typed.size()) {
                return false;
            }
            for (std::size_t i = 0; i < typed.size(); i++) {
                const char a = name[i];
                const char b = typed[i];
                if (any_case ? (a | 0x20) != (b | 0x20) : a != b) {
                    return false;
                }
            }
            return true;
        };
        Completion_result result{start, end, {}};
        for (const auto& [name, value] : variables.values) {
            if (starts_with(name, false)) {
                result.items.push_back(Completion{name, Completion_kind::VARIABLE, Short_value(value)});
            }
        }
        if (variables.ans && starts_with("ans", true)) {
            result.items.push_back(Completion{"ans", Completion_kind::VARIABLE, "The last result " + Short_value(*variables.ans)});
        }
        for (const auto& [name, function] : variables.functions) {
            if (starts_with(name, false)) {
                result.items.push_back(Completion{name + "(", Completion_kind::USER_FUNCTION, function.text});
            }
        }
        std::vector<Completion> builtins;
        for (const fn::Builtin& builtin : fn::Get_builtins()) {
            if (starts_with(builtin.name, true) && !variables.functions.contains(builtin.name)) {
                builtins.push_back(Completion{std::string(builtin.name) + "(", Completion_kind::BUILTIN, std::string(builtin.description)});
            }
        }
        std::ranges::sort(builtins, {}, &Completion::text);
        result.items.insert(result.items.end(), builtins.begin(), builtins.end());
        for (const fn::Constant& constant : fn::Get_constants()) {
            if (starts_with(constant.name, constant.any_case) && !variables.values.contains(constant.name)) {
                result.items.push_back(Completion{std::string(constant.name), Completion_kind::CONSTANT, std::string(constant.description)});
            }
        }
        if (result.items.empty()) {
            return std::nullopt;
        }
        return result;
    }

    Completed Apply_completion(std::string_view input, const Completion_result& result, std::size_t index) {
        std::string inserted = result.items.at(index).text;
        const std::size_t end = std::min(result.end, input.size());
        if (inserted.ends_with('(') && end < input.size() && input[end] == '(') {
            inserted.pop_back(); // "Sq|(2" becomes "Sqrt(2", not "Sqrt((2"
        }
        Completed done;
        done.text = std::string(input.substr(0, result.start)) + inserted + std::string(input.substr(end));
        done.cursor = result.start + inserted.size() + (inserted.size() < result.items.at(index).text.size() ? 1 : 0);
        return done;
    }

    std::string Common_start(const Completion_result& result) {
        std::string common = result.items.front().text;
        for (const Completion& item : result.items) {
            std::size_t length = 0;
            while (length < common.size() && length < item.text.size() && common[length] == item.text[length]) {
                length++;
            }
            common.resize(length);
        }
        return common;
    }
}
