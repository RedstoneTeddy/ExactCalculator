#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_number.hpp"
#include "../number/number.hpp"

namespace lang {

    // What a calculation gives. Lists come with milestone 7 (docs/PLAN.md, section 5.3).
    using Value = num::Number;

    // The values of one session
    struct Variables {
        std::map<std::string, Value, std::less<>> values; // User names are case-sensitive
        std::optional<Value> ans;                         // The last result
    };

    struct Evaluation {
        Value value;
        std::map<std::string, Value, std::less<>> assigned; // "x = ..." in this line, stored only if no error came
        std::vector<dLanguage::Loss> losses;                // Where exactness was lost, each place once
        std::mt19937_64 random;                             // The generator after the line (Random moves it on)
    };

    // Calculates a tree. Does not change the variables: assignments are returned, so a line with an error
    // changes nothing. Throws a Language_error that points at the node where the error happened.
    // When "cancel" becomes true (from another thread), it stops soon with a Cancelled_error.
    Evaluation Evaluate(const dLanguage::Node& tree, const Variables& variables, const dNumber::Precision& precision,
                        const std::mt19937_64& random, const std::atomic<bool>* cancel = nullptr);

    // "= 0.25" or "≈ 0.3333333333…": "=" when the value is exact, "≈" when something was rounded
    std::string Result_to_text(const Value& value, const dNumber::Output_settings& output, const dNumber::Precision& precision);

    // "ans", "Ans" and "ANS" are the same. Built-in names do not depend on the case.
    bool Is_ans(std::string_view name);
}
