#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "../data_classes/data_number.hpp"
#include "../number/number.hpp"

// What a calculation gives: a number or a list (docs/PLAN.md, section 5.3). Lists can hold lists.

namespace lang {

    constexpr std::size_t MAX_LIST_LENGTH = 1'000'000; // Items of one list, so Range(1, 10^12) is an error, not a hang
    constexpr std::size_t MAX_LIST_DEPTH = 100;        // Lists in lists
    constexpr std::size_t MAX_SHOWN_ITEMS = 1000;      // A result text shows at most this many numbers

    class Value {
    public:
        Value();                     // 0, exact
        Value(num::Number number);   // A number is a value (not explicit, so number results can be returned as they are)
        // Throws std::runtime_error when the list would be too long or too deep
        static Value Make_list(std::vector<Value> items);

        bool Is_list() const { return this->data.index() == 1; }
        // Throw std::runtime_error when it is the other kind
        const num::Number& Get_number() const;
        const std::vector<Value>& Get_items() const;
        bool Is_exact() const;           // A list is exact when all its items are
        std::size_t Get_depth() const;   // 0 for a number, 1 for [1, 2], 2 for [[1], 2]

    private:
        struct List;
        std::variant<num::Number, std::shared_ptr<const List>> data; // Shared: a copy of a list costs nothing
    };

    struct Value::List {
        std::vector<Value> items;
        bool exact = true;
        std::size_t depth = 1;
    };

    // Calls "function" with numbers. A list goes item by item (lists in lists down to their numbers), a number is
    // used for every item: [1, 2] * 3 = [3, 6]. The lists of one level must have the same length; otherwise it
    // throws fn::Argument_error with the index of the value whose list does not fit. Checks "cancel" for every item.
    using Number_function = std::function<num::Number(const std::vector<num::Number>& numbers)>;
    Value Element_wise(std::span<const Value> values, const Number_function& function, const std::atomic<bool>* cancel = nullptr);
    Value Element_wise(const Value& value, const std::function<num::Number(const num::Number&)>& function);

    // "0.25" or "[1, 2/3, [4]]", without "=" or "≈". After MAX_SHOWN_ITEMS numbers it stops with "…" and the count.
    std::string Value_to_text(const Value& value, const dNumber::Output_settings& output, const dNumber::Precision& precision);
    // The value as text that can be typed in again (num::To_input_text, lists as "[1/3, -2]"). Nothing when it would
    // be longer than "max_bytes" (a list of a million numbers is no text for the clipboard).
    std::optional<std::string> Value_to_input_text(const Value& value, const dNumber::Precision& precision, std::size_t max_bytes);
}
