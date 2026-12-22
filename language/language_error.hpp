#pragma once

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "../data_classes/data_language.hpp"

namespace lang {

    // An error that knows where in the input it happened, so it can be marked:
    //   5 + * 3
    //       ^ Expected a number here
    class Language_error : public std::runtime_error {
    public:
        Language_error(const std::string& message, const dLanguage::Span& span, std::string detail = {})
            : std::runtime_error(message), span(span), detail(std::move(detail)) {}

        const dLanguage::Span& Get_span() const { return this->span; }
        // More lines under the marked input, or empty. For an error inside a user function, its definition with
        // the place of the error marked:
        //   f(0) + 1
        //   ^^^^ Division by zero, inside f:
        //   f(x) := 1/x          <- the detail
        //           ^^^
        const std::string& Get_detail() const { return this->detail; }

    private:
        dLanguage::Span span;
        std::string detail;
    };

    // Two lines: the input, and below it "^" under the span, followed by the message.
    // Counts characters, not bytes, so the marks stay in place after "π" or other UTF-8 characters.
    std::string Mark_in_input(std::string_view input, const dLanguage::Span& span, std::string_view message);
    // Only the second line: "    ^^^ message"
    std::string Make_mark_line(std::string_view input, const dLanguage::Span& span, std::string_view message);
}
