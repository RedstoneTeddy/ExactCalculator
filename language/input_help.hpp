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

    // For a built-in function or a function of the user ("variables"). Nothing for an unknown name, or a name that
    // is a variable (calling it would be an error anyway), or in a command.
    std::optional<Signature_help> Get_signature_help(std::string_view input, std::size_t cursor, const Variables& variables);
}
