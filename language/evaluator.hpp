#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_number.hpp"
#include "../number/number.hpp"
#include "value.hpp"

namespace lang {

    // f(x, y) := x*y + 2 (docs/PLAN.md, section 5.2)
    struct User_function {
        std::string text;                            // The definition as typed, for /vars, files and error marks
        std::shared_ptr<const dLanguage::Node> tree; // The DEFINE node of "text": parameter names, then the body

        const std::string& Get_name() const { return this->tree->text; }
        std::size_t Get_parameter_count() const { return this->tree->children.size() - 1; }
        const std::string& Get_parameter(std::size_t index) const { return this->tree->children[index]->text; }
        const dLanguage::Node& Get_body() const { return *this->tree->children.back(); }
        std::string Get_head() const; // "f(x, y)"
    };

    // The values of one session. A name is either a variable or a function, never both.
    struct Variables {
        std::map<std::string, Value, std::less<>> values;           // User names are case-sensitive
        std::map<std::string, User_function, std::less<>> functions;
        std::optional<Value> ans;                                   // The last result
    };

    struct Evaluation {
        Value value;                                        // 0 for a definition
        std::map<std::string, Value, std::less<>> assigned; // "x = ..." in this line, stored only if no error came
        std::vector<dLanguage::Loss> losses;                // Where exactness was lost, each place once
        std::mt19937_64 random;                             // The generator after the line (Random moves it on)
        std::optional<User_function> defined = {};          // "f(x) := ..." defines this instead of calculating
    };

    // Checks a definition "f(x) := ..." and makes the function from it. "text" is the line, "tree" its DEFINE node.
    // Throws a Language_error, for example when the body assigns a variable.
    User_function Make_user_function(std::string_view text, std::shared_ptr<const dLanguage::Node> tree);

    // Calculates a tree. Does not change the variables: assignments are returned, so a line with an error
    // changes nothing. Throws a Language_error that points at the node where the error happened.
    // When "cancel" becomes true (from another thread), it stops soon with a Cancelled_error.
    Evaluation Evaluate(const dLanguage::Node& tree, const Variables& variables, const dNumber::Precision& precision,
                        const std::mt19937_64& random, const std::atomic<bool>* cancel = nullptr);

    // "= 0.25" or "≈ 0.3333333333…": "=" when the value is exact, "≈" when something was rounded.
    // A list: "= [1, 2, 3]", with "≈" when any of its numbers was rounded.
    std::string Result_to_text(const Value& value, const dNumber::Output_settings& output, const dNumber::Precision& precision);

    // "ans", "Ans" and "ANS" are the same. Built-in names do not depend on the case.
    bool Is_ans(std::string_view name);

    // "i" is kept for complex numbers, which come in a later version: it can not be a variable, a function, a
    // parameter or the variable of Sum, Prod, Solve, Integral or Derivative. Only the small i; I is a normal name.
    bool Is_reserved_name(std::string_view name);
    inline const std::string RESERVED_NAME_MESSAGE = "i is kept for complex numbers (they come in a later version), "
                                                     "use another name";
}
