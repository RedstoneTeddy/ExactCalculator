#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "evaluator.hpp"

// Help while typing: which function call the cursor is in, and what its arguments are.
// Works on unfinished input like "Round(Sqrt(2), ", so it does not use the tokenizer (that would throw).

namespace lang {

    struct Call_at_cursor {
        std::string name;               // "Round"
        std::size_t argument_index = 0; // 0 for the first argument: the commas before the cursor in this call
    };

    // The innermost call around the cursor (a byte position in the input). Brackets that are no call are skipped:
    // in "Max((1 + |" the cursor is in Max. Nothing when the cursor is not inside a call.
    std::optional<Call_at_cursor> Find_call_at(std::string_view input, std::size_t cursor);

    struct Signature_part {
        std::string text;    // "Round(", "x", ", ", "d", ")"
        bool active = false; // The parameter where the cursor is
    };

    struct Signature_help {
        std::vector<std::vector<Signature_part>> forms; // One line per way to call it
        std::string active_parameter;                   // "d: digits after the point; ...", or empty
        std::string description;                        // The short description, or the definition of a user function
    };

    // ---- Completion with Tab ----

    enum class Completion_kind { VARIABLE, USER_FUNCTION, BUILTIN, CONSTANT, COMMAND };

    struct Completion {
        std::string text;   // What replaces the word: "Sqrt(", "Pi", "my_value", "/save "
        Completion_kind kind;
        std::string detail; // A few words for the list: "Square root", "5", "f(x) := x^2"
    };

    struct Completion_result {
        std::size_t start = 0; // The word at the cursor, which a completion replaces: input[start, end)
        std::size_t end = 0;
        std::vector<Completion> items; // Never empty. The user's names first, then built-ins, then constants.
    };

    // What the word at the cursor can become: names of the user (case-sensitive), built-in functions (any case),
    // constants, ans, and /commands at the start of a line. Nothing when the cursor is not at a word, the word is part
    // of a number ("2e"), it is an argument of a command other than /graph, or nothing fits.
    std::optional<Completion_result> Get_completions(std::string_view input, std::size_t cursor, const Variables& variables);

    struct Completed {
        std::string text;
        std::size_t cursor = 0; // Behind the inserted name (inside its bracket)
    };
    // The input with the word replaced by item "index". A "(" that already follows the word is not doubled.
    Completed Apply_completion(std::string_view input, const Completion_result& result, std::size_t index);
    // The longest start all items share ("Random" for Random( and RandomInt(): Tab first completes that far
    std::string Common_start(const Completion_result& result);

    // ---- The variables panel ----

    struct Variable_row {
        std::string name;   // "x", "ans", "f(x, y)"
        std::string value;  // "= 5", "a list of 7 items", "f(x, y) := x + y"
        std::string insert; // What a click puts into the input line: "x", "f("
        Completion_kind kind; // VARIABLE (also ans) or USER_FUNCTION
    };
    // ans first, then the variables, then the functions (each by name). Values are short: shown with "output",
    // cut after 60 bytes; a list of more than 5 items only says how long it is.
    std::vector<Variable_row> Get_variable_rows(const Variables& variables, const dNumber::Output_settings& output);

    // A result put into the input line (double-click): in brackets when it could join with what is around it
    // ("(1/3)", "(-2)"), otherwise as it is ("42", "1.5e+30", "[1, 2]"). "value" is dConsole::Line::copy_text.
    std::string Text_for_insert(std::string_view value);

    // Typing "*" (or "^", "%", "+") into an empty input line means "ans *", like on most calculators.
    // Not "-": that starts a negative number. Not "/": that starts a command (/help).
    bool Should_insert_ans(std::string_view input, unsigned int typed, bool has_ans);

    // For a built-in function or a function of the user ("variables"). Nothing for an unknown name, or a name that
    // is a variable (calling it would be an error anyway), or in a command.
    std::optional<Signature_help> Get_signature_help(std::string_view input, std::size_t cursor, const Variables& variables);
}
