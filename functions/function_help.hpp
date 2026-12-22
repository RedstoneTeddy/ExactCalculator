#pragma once

#include <string>
#include <string_view>
#include <vector>

// The longer help of every built-in function: its parameters (shown in a small popup while typing a call) and a few
// sentences with examples (the Help window and "/func Name"). The short description stays in builtins.hpp.

namespace fn {

    struct Parameter_help {
        std::string_view name;        // "x", "i=a", "..."
        std::string_view description; // A few words: "digits after the point"
    };

    // One way to call it. Round has two: Round(x) and Round(x, d).
    using Function_form = std::vector<Parameter_help>;

    struct Function_help {
        std::string_view name;            // As in builtins.hpp
        std::vector<Function_form> forms;
        std::string_view details;         // Paragraphs separated by "\n"
    };

    // Like Find_builtin: the case of the name does not matter. Null if there is none.
    const Function_help* Find_function_help(std::string_view name);
    const std::vector<Function_help>& Get_function_help();

    // "Round(x, d)"
    std::string Form_to_text(std::string_view name, const Function_form& form);

    // Every parameter once, also when it is in several forms: Round gives x and d
    std::vector<Parameter_help> Get_all_parameters(const Function_help& help);
}
