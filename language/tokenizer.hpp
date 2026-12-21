#pragma once

#include <string_view>
#include <vector>

#include "../data_classes/data_language.hpp"

namespace lang {

    // Splits the input into tokens. The last token is always END (at the end of the input).
    // Throws a Language_error for text that can not be a token: "2x", "1.2.3", "@", "{", ...
    // Numbers are only checked here, not converted: that needs the precision, so the evaluator does it.
    std::vector<dLanguage::Token> Tokenize(std::string_view input);
}
