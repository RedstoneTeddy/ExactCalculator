#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "../data_classes/data_number.hpp"
#include "../number/complex.hpp"
#include "../number/number.hpp"

// What a calculation gives: a real number, a complex number or a list (docs/PLAN.md, sections 5.3 and 5.9). Lists can
// hold lists; a list of lists of the same length is also a matrix (section 5.10).

namespace lang {

    constexpr std::size_t MAX_LIST_LENGTH = 1'000'000; // Items of one list, so Range(1, 10^12) is an error, not a hang
    constexpr std::size_t MAX_LIST_DEPTH = 100;        // Lists in lists
    constexpr std::size_t MAX_SHOWN_ITEMS = 1000;      // A result text shows at most this many numbers

    // Behind the error of a real number that would have a complex result: "Sqrt of a negative number has no real
    // result. Turn on ..."
    constexpr std::string_view COMPLEX_RESULTS_HINT = ". Turn on \"Complex results\" in the settings (Ctrl+,) for a complex result";

    class Value {
    public:
        Value();                     // 0, exact
        Value(num::Number number);   // A number is a value (not explicit, so number results can be returned as they are)
        // A complex number with the imaginary part 0 is a real number. When that 0 was rounded, the real part is
        // marked as rounded: Exp(Pi i) is about -1.
        Value(const num::Complex& complex);
        // Throws std::runtime_error when the list would be too long or too deep
        static Value Make_list(std::vector<Value> items);

        bool Is_list() const { return std::holds_alternative<std::shared_ptr<const List>>(this->data); }
        bool Is_complex() const { return std::holds_alternative<num::Complex>(this->data); }
        // Throw std::runtime_error when it is another kind: a list, or a complex number for Get_number
        const num::Number& Get_number() const;
        const std::vector<Value>& Get_items() const;
        // A real or complex number as a complex number (a real one with the exact imaginary part 0)
        num::Complex Get_complex() const;
        bool Is_exact() const;           // Exact value (also an exact form like Sqrt(2)); a list when all its items are
        std::size_t Get_depth() const;   // 0 for a number, 1 for [1, 2], 2 for [[1], 2]

    private:
        struct List;
        // Shared: a copy of a list costs nothing
        std::variant<num::Number, num::Complex, std::shared_ptr<const List>> data;
    };

    struct Value::List {
        std::vector<Value> items;
        bool exact = true;
        std::size_t depth = 1;
    };

    // Calls "function" with numbers. A list goes item by item (lists in lists down to their numbers), a number is
    // used for every item: [1, 2] * 3 = [3, 6]. The lists of one level must have the same length; otherwise it
    // throws fn::Argument_error with the index of the value whose list does not fit. Checks "cancel" for every item.
    // Complex numbers are an error there (fn::Argument_error "Expected a real number here, not a complex number").
    using Number_function = std::function<num::Number(const std::vector<num::Number>& numbers)>;
    Value Element_wise(std::span<const Value> values, const Number_function& function, const std::atomic<bool>* cancel = nullptr);
    Value Element_wise(const Value& value, const std::function<num::Number(const num::Number&)>& function);

    // The same for functions that also work with complex numbers
    using Complex_function = std::function<num::Complex(const std::vector<num::Complex>& numbers)>;
    struct Scalar_functions {
        Number_function real;                 // When all numbers are real
        Complex_function complex = nullptr;   // When one of them is complex. Null: only real numbers work.
        // Real numbers that have no real result, but a complex one: Sqrt(-4). Null for none.
        std::function<bool(const std::vector<num::Number>& numbers)> needs_complex = nullptr;
        // The setting "Complex results" (dNumber::Precision::complex_results). On: those numbers go to "complex".
        // Off: "real" gives its error, with COMPLEX_RESULTS_HINT behind it.
        bool complex_results = false;
        // The error for a complex number when "complex" is null: "Floor needs a real number, not a complex number"
        std::string complex_error = "Expected a real number here, not a complex number";
    };
    Value Element_wise(std::span<const Value> values, const Scalar_functions& functions, const std::atomic<bool>* cancel = nullptr);
    // Every number of the value, real or complex
    Value Element_wise(const Value& value, const std::function<num::Number(const num::Number&)>& real,
                       const std::function<num::Complex(const num::Complex&)>& complex);

    // "0.25", "3 - 4i" or "[1, 2/3, [4]]", without "=" or "≈". After MAX_SHOWN_ITEMS numbers it stops with "…" and the count.
    std::string Value_to_text(const Value& value, const dNumber::Output_settings& output, const dNumber::Precision& precision);
    // The value as text that can be typed in again (num::To_input_text, "1/2 + 3i/4", lists as "[1/3, -2]"). Nothing when it would
    // be longer than "max_bytes" (a list of a million numbers is no text for the clipboard).
    std::optional<std::string> Value_to_input_text(const Value& value, const dNumber::Precision& precision, std::size_t max_bytes);
}
