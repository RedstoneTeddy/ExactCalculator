#include "language_error.hpp"

#include <algorithm>

// "Library-private" functions
namespace {
    // UTF-8: every byte that is not of the form 10xxxxxx starts a new character
    std::size_t Count_characters(std::string_view text) {
        return static_cast<std::size_t>(std::ranges::count_if(text, [](char c) {
            return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
        }));
    }
}

namespace lang {

    std::string Mark_in_input(std::string_view input, const dLanguage::Span& span, std::string_view message) {
        return std::string(input) + "\n" + Make_mark_line(input, span, message);
    }

    std::string Make_mark_line(std::string_view input, const dLanguage::Span& span, std::string_view message) {
        const std::size_t start = std::min(span.position, input.size());
        const std::size_t end = std::min(span.End(), input.size());
        const std::size_t spaces = Count_characters(input.substr(0, start));
        // At least one "^", also for an empty span (like "the input ends here")
        const std::size_t marks = std::max<std::size_t>(1, Count_characters(input.substr(start, end - start)));

        std::string text = std::string(spaces, ' ') + std::string(marks, '^');
        if (!message.empty()) {
            text += " ";
            text += message;
        }
        return text;
    }
}
