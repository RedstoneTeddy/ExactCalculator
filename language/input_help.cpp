#include "input_help.hpp"

#include <algorithm>

#include "../functions/builtins.hpp"
#include "../functions/function_help.hpp"

// "Library-private" functions
namespace {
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
}
