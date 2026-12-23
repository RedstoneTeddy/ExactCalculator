#include "highlight.hpp"

#include "../functions/builtins.hpp"
#include "../functions/constants.hpp"
#include "commands.hpp"
#include "language_error.hpp"
#include "tokenizer.hpp"

// "Library-private" functions
namespace {
    using lang::Highlight;
    using lang::Highlight_kind;

    bool Is_name_start(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
    bool Is_digit(char c) { return c >= '0' && c <= '9'; }
    bool Is_name_part(char c) { return Is_name_start(c) || Is_digit(c); }
    bool Is_space(char c) { return c == ' ' || c == '\t'; }
    bool Is_open(char c) { return c == '(' || c == '['; }
    bool Is_close(char c) { return c == ')' || c == ']'; }

    // Adds a part, or makes the last part longer if it has the same kind
    void Add(std::vector<Highlight>& parts, std::size_t position, std::size_t length, Highlight_kind kind) {
        if (length == 0) {
            return;
        }
        if (!parts.empty() && parts.back().kind == kind && parts.back().position + parts.back().length == position) {
            parts.back().length += length;
            return;
        }
        parts.push_back(Highlight{position, length, kind});
    }

    // The end of a number that starts at "i": digits and points, then an exponent like "e10" or "E-3", then maybe
    // the "i" of an imaginary number
    std::size_t Number_end(std::string_view text, std::size_t i) {
        while (i < text.size() && (Is_digit(text[i]) || text[i] == '.')) {
            i++;
        }
        if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
            std::size_t exponent = i + 1;
            if (exponent < text.size() && (text[exponent] == '+' || text[exponent] == '-')) {
                exponent++;
            }
            if (exponent < text.size() && Is_digit(text[exponent])) {
                i = exponent;
                while (i < text.size() && Is_digit(text[i])) {
                    i++;
                }
            }
        }
        // An imaginary number: 4i
        if (i < text.size() && text[i] == 'i' && (i + 1 >= text.size() || !Is_name_part(text[i + 1]))) {
            i++;
        }
        return i;
    }

    bool Is_builtin_name(std::string_view name, const lang::Variables& variables) {
        if (variables.values.contains(name) || variables.functions.contains(name)) {
            return false; // The user's own name, even if it looks like a constant
        }
        return fn::Find_builtin(name) != nullptr || fn::Find_constant(name) != nullptr;
    }

    // Numbers and names of a calculation, from "start" to the end, as parts (all with "offset" added)
    void Add_expression(std::vector<Highlight>& parts, std::string_view text, std::size_t offset,
                        const lang::Variables& variables) {
        std::size_t i = 0;
        while (i < text.size()) {
            const char c = text[i];
            if (Is_name_start(c)) {
                const std::size_t start = i;
                while (i < text.size() && Is_name_part(text[i])) {
                    i++;
                }
                const bool builtin = Is_builtin_name(text.substr(start, i - start), variables);
                Add(parts, offset + start, i - start, builtin ? Highlight_kind::BUILTIN : Highlight_kind::PLAIN);
            } else if (Is_digit(c) || (c == '.' && i + 1 < text.size() && Is_digit(text[i + 1]))) {
                const std::size_t end = Number_end(text, i);
                Add(parts, offset + i, end - i, Highlight_kind::NUMBER);
                i = end;
            } else {
                Add(parts, offset + i, 1, Highlight_kind::PLAIN);
                i++;
            }
        }
    }

    // The bracket that matches the one at "at" (any kind of bracket counts for the depth, like the parser)
    std::optional<std::size_t> Find_match(std::string_view text, std::size_t at) {
        int depth = 0;
        if (Is_open(text[at])) {
            for (std::size_t i = at; i < text.size(); i++) {
                depth += Is_open(text[i]) ? 1 : Is_close(text[i]) ? -1 : 0;
                if (depth == 0) {
                    return (text[at] == '(') == (text[i] == ')') ? std::optional<std::size_t>(i) : std::nullopt;
                }
            }
            return std::nullopt;
        }
        for (std::size_t i = at + 1; i-- > 0;) {
            depth += Is_close(text[i]) ? 1 : Is_open(text[i]) ? -1 : 0;
            if (depth == 0) {
                return (text[at] == ')') == (text[i] == '(') ? std::optional<std::size_t>(i) : std::nullopt;
            }
        }
        return std::nullopt;
    }

    // Splits the part that contains "position" so that one byte there gets the kind BRACKET
    void Mark_bracket(std::vector<Highlight>& parts, std::size_t position) {
        for (std::size_t i = 0; i < parts.size(); i++) {
            const Highlight part = parts[i];
            if (position < part.position || position >= part.position + part.length) {
                continue;
            }
            std::vector<Highlight> pieces;
            if (position > part.position) {
                pieces.push_back(Highlight{part.position, position - part.position, part.kind});
            }
            pieces.push_back(Highlight{position, 1, Highlight_kind::BRACKET});
            if (position + 1 < part.position + part.length) {
                pieces.push_back(Highlight{position + 1, part.position + part.length - position - 1, part.kind});
            }
            parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(i));
            parts.insert(parts.begin() + static_cast<std::ptrdiff_t>(i), pieces.begin(), pieces.end());
            return;
        }
    }

    // Where a command line starts, or nothing for a calculation
    std::optional<std::size_t> Command_start(std::string_view input) {
        std::size_t start = 0;
        while (start < input.size() && Is_space(input[start])) {
            start++;
        }
        if (start < input.size() && input[start] == '/') {
            return start;
        }
        return std::nullopt;
    }
}

namespace lang {

    std::vector<Highlight> Get_highlights(std::string_view input, const Variables& variables,
                                          std::optional<std::size_t> cursor) {
        std::vector<Highlight> parts;
        bool brackets = true;
        if (const std::optional<std::size_t> start = Command_start(input)) {
            std::size_t name_end = *start + 1;
            while (name_end < input.size() && !Is_space(input[name_end])) {
                name_end++;
            }
            Add(parts, 0, *start, Highlight_kind::PLAIN);
            Add(parts, *start, name_end - *start, Highlight_kind::COMMAND);
            if (Is_graph_command(input.substr(*start, name_end - *start))) {
                // The functions of /graph and /graph3d are calculations, so they are colored like one
                Add_expression(parts, input.substr(name_end), name_end, variables);
            } else {
                Add(parts, name_end, input.size() - name_end, Highlight_kind::COMMAND); // Names of files, settings, ...
                brackets = false;
            }
        } else {
            Add_expression(parts, input, 0, variables);
        }

        if (brackets && cursor) {
            std::optional<std::size_t> at;
            if (*cursor > 0 && *cursor <= input.size() && (Is_open(input[*cursor - 1]) || Is_close(input[*cursor - 1]))) {
                at = *cursor - 1;
            } else if (*cursor < input.size() && (Is_open(input[*cursor]) || Is_close(input[*cursor]))) {
                at = *cursor;
            }
            if (at) {
                if (const std::optional<std::size_t> match = Find_match(input, *at)) {
                    Mark_bracket(parts, *at);
                    Mark_bracket(parts, *match);
                }
            }
        }
        return parts;
    }

    std::optional<dLanguage::Span> Find_token_error(std::string_view input) {
        if (Command_start(input)) {
            return std::nullopt;
        }
        try {
            Tokenize(input);
        } catch (const Language_error& e) {
            dLanguage::Span span = e.Get_span();
            if (span.position >= input.size()) {
                return std::nullopt; // At the end: only unfinished
            }
            span.length = std::max<std::size_t>(span.length, 1);
            return span;
        }
        return std::nullopt;
    }
}
