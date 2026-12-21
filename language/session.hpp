#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_number.hpp"
#include "evaluator.hpp"

namespace lang {

    struct Calculation_result {
        Value value;
        std::vector<dLanguage::Loss> losses; // Where exactness was lost (for /why)
    };

    // The state of one console tab: variables, ans, and what /why needs. Commands, history and session
    // settings come with milestone 3.
    class Session {
    public:
        // Parses and calculates one line. On success the assignments are stored and the result becomes ans.
        // On an error (a Language_error with the position) nothing changes.
        Calculation_result Calculate(std::string_view input, const dNumber::Precision& precision);

        const Variables& Get_variables() const { return this->variables; }

        // The text of /why for the last result:
        //   5 + 1/3*...
        //       ^^^^^^ The exact result has more than 120 (N + G) digits, so it was rounded
        std::string Explain_last_result() const;

    private:
        Variables variables;
        std::string last_input;
        std::vector<dLanguage::Loss> last_losses;
    };
}
