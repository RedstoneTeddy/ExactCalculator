#pragma once

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "evaluator.hpp"

// Syntax highlighting of the input line and of older inputs (docs/PLAN.md, section 7). Works on unfinished input
// like "Round(Sqrt(2), ", so it does not use the tokenizer (that would throw); the colors still follow its rules.

namespace lang {

    enum class Highlight_kind {
        PLAIN,    // User variables and functions, operators, brackets, spaces
        NUMBER,   // 12, 3.25, 1.5e10
        BUILTIN,  // Built-in functions and constants: Sqrt, Pi, E (not when the user has a variable of that name)
        COMMAND,  // "/save" at the start of a line, and the words after it (except the functions of /graph)
        BRACKET,  // The bracket at the cursor and the one that matches it
    };

    struct Highlight {
        std::size_t position = 0; // Bytes in the input
        std::size_t length = 0;
        Highlight_kind kind = Highlight_kind::PLAIN;
        bool operator==(const Highlight& other) const = default;
    };

    // The parts of the input in order, together they cover all of it; neighbours never have the same kind.
    // "cursor": a byte position, or nothing (older lines). A bracket right after or right before the cursor is
    // highlighted with its match (after wins, like in code editors), if it has one.
    std::vector<Highlight> Get_highlights(std::string_view input, const Variables& variables,
                                          std::optional<std::size_t> cursor = std::nullopt);

    // Text that can never be a token ("2x", "1.2.3", "@"): where the input line underlines it in red. Nothing for
    // input that is only unfinished ("2 +"), because that is normal while typing. Commands have no such errors.
    std::optional<dLanguage::Span> Find_token_error(std::string_view input);
}
