#include "list_builtins.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "../functions/list_functions.hpp"
#include "../functions/power_functions.hpp"
#include "../number/cancel.hpp"
#include "matrix.hpp"

// "Library-private" functions
namespace {
    using fn::Argument_error;
    using lang::Value;
    using num::Number;

    const std::vector<Value>& List_argument(std::span<const Value> arguments, std::size_t index, std::string_view function) {
        if (!arguments[index].Is_list()) {
            throw Argument_error(index, std::string(function) + " needs a list here, this is a number");
        }
        return arguments[index].Get_items();
    }

    const Number& Number_argument(std::span<const Value> arguments, std::size_t index, std::string_view function) {
        if (arguments[index].Is_list()) {
            throw Argument_error(index, std::string(function) + " needs a number here, not a list");
        }
        if (arguments[index].Is_complex()) {
            throw Argument_error(index, std::string(function) + " needs a real number here, not a complex number");
        }
        return arguments[index].Get_number();
    }

    // The numbers of a list (real or complex); lists in it are an error
    std::vector<num::Complex> Complex_numbers_of(std::span<const Value> arguments, std::size_t index, std::string_view function) {
        std::vector<num::Complex> numbers;
        for (const Value& item : List_argument(arguments, index, function)) {
            if (item.Is_list()) {
                throw Argument_error(index, std::string(function) + " needs a list of numbers, not lists in a list");
            }
            numbers.push_back(item.Get_complex());
        }
        return numbers;
    }

    // The real numbers of a list; lists or complex numbers in it are an error
    fn::Arguments Numbers_of(std::span<const Value> arguments, std::size_t index, std::string_view function) {
        fn::Arguments numbers;
        for (const num::Complex& number : Complex_numbers_of(arguments, index, function)) {
            if (!number.Is_real()) {
                throw Argument_error(index, std::string(function) + " needs real numbers, not complex numbers");
            }
            numbers.push_back(number.Get_real());
        }
        return numbers;
    }

    Value Not_exact(const Value& value, const dNumber::Precision&) {
        return lang::Element_wise(value, [](const Number& number) { return number.Not_exact(); },
                                  [](const num::Complex& z) { return num::Complex(z.Get_real().Not_exact(), z.Get_imaginary().Not_exact()); });
    }

    // Equal numbers, or lists with equal items. "exact" becomes false when a rounded number was compared:
    // rounded numbers that look equal could really be different, or the other way around.
    bool Same(const Value& a, const Value& b, bool& exact) {
        if (a.Is_list() != b.Is_list()) {
            return false;
        }
        if (!a.Is_list()) {
            exact = exact && a.Is_exact() && b.Is_exact();
            return num::Equal(a.Get_complex(), b.Get_complex());
        }
        const std::vector<Value>& left = a.Get_items();
        const std::vector<Value>& right = b.Get_items();
        if (left.size() != right.size()) {
            return false;
        }
        for (std::size_t i = 0; i < left.size(); i++) {
            if (!Same(left[i], right[i], exact)) {
                return false;
            }
        }
        return true;
    }

    // A whole number from an index argument; may be negative (from the end)
    std::int64_t Whole_argument(std::span<const Value> arguments, std::size_t index, std::string_view function,
                                const dNumber::Precision& precision) {
        const Number& value = Number_argument(arguments, index, function);
        const auto limit = static_cast<std::int64_t>(lang::MAX_LIST_LENGTH);
        const fn::Arguments numbers{value};
        if (!value.Is_integer()) {
            throw Argument_error(index, std::string(function) + " needs a whole number here");
        }
        if (num::Compare(num::Abs(value), Number::From_int(limit)) > 0) {
            return value.Sign() < 0 ? -limit : limit; // Far outside anyway: the same as the end
        }
        return fn::To_small_integer(numbers, 0, function, -limit, limit, precision);
    }

    Value Reverse(std::span<const Value> arguments, fn::Call_context&) {
        std::vector<Value> items = List_argument(arguments, 0, "Reverse");
        std::ranges::reverse(items);
        return Value::Make_list(std::move(items));
    }

    Value Unique(std::span<const Value> arguments, fn::Call_context& context) {
        const std::vector<Value>& items = List_argument(arguments, 0, "Unique");
        std::vector<Value> kept;
        bool exact = true;
        for (const Value& item : items) {
            num::Check_cancel(context.cancel);
            if (!std::ranges::any_of(kept, [&](const Value& other) { return Same(item, other, exact); })) {
                kept.push_back(item);
            }
        }
        Value result = Value::Make_list(std::move(kept));
        return exact ? result : Not_exact(result, context.precision);
    }

    Value Count(std::span<const Value> arguments, fn::Call_context& context) {
        bool exact = arguments[1].Is_exact();
        std::int64_t count = 0;
        for (const Value& item : List_argument(arguments, 0, "Count")) {
            num::Check_cancel(context.cancel);
            count += Same(item, arguments[1], exact) ? 1 : 0;
        }
        return fn::With_exact(Number::From_int(count), exact, context.precision);
    }

    Value Find(std::span<const Value> arguments, fn::Call_context& context) {
        bool exact = arguments[1].Is_exact();
        const std::vector<Value>& items = List_argument(arguments, 0, "Find");
        std::int64_t found = -1;
        for (std::size_t i = 0; i < items.size() && found < 0; i++) {
            num::Check_cancel(context.cancel);
            if (Same(items[i], arguments[1], exact)) {
                found = static_cast<std::int64_t>(i);
            }
        }
        return fn::With_exact(Number::From_int(found), exact, context.precision);
    }

    Value Slice(std::span<const Value> arguments, fn::Call_context& context) {
        const std::vector<Value>& items = List_argument(arguments, 0, "Slice");
        const auto size = static_cast<std::int64_t>(items.size());
        // Like Python: a negative index counts from the end, and an index outside the list is the end
        const auto place = [&](std::int64_t index) { return std::clamp<std::int64_t>(index < 0 ? index + size : index, 0, size); };
        const std::int64_t start = place(Whole_argument(arguments, 1, "Slice", context.precision));
        const std::int64_t end = arguments.size() > 2 ? place(Whole_argument(arguments, 2, "Slice", context.precision)) : size;
        std::vector<Value> part;
        for (std::int64_t i = start; i < end; i++) {
            part.push_back(items[static_cast<std::size_t>(i)]);
        }
        Value result = Value::Make_list(std::move(part));
        const bool exact = std::all_of(arguments.begin() + 1, arguments.end(), [](const Value& value) { return value.Is_exact(); });
        return exact ? result : Not_exact(result, context.precision); // With a rounded index other items could be meant
    }

    Value Concat(std::span<const Value> arguments, fn::Call_context& context) {
        std::vector<Value> items;
        for (const Value& argument : arguments) {
            num::Check_cancel(context.cancel);
            if (argument.Is_list()) {
                if (items.size() + argument.Get_items().size() > lang::MAX_LIST_LENGTH) {
                    throw std::runtime_error("The list would have more than " + std::to_string(lang::MAX_LIST_LENGTH) + " items");
                }
                items.insert(items.end(), argument.Get_items().begin(), argument.Get_items().end());
            } else {
                items.push_back(argument); // A number is one item
            }
        }
        return Value::Make_list(std::move(items));
    }

    // The sum of a[k] * b[k], without complex conjugation (like a @ b)
    Value Dot(std::span<const Value> arguments, fn::Call_context& context) {
        const std::vector<num::Complex> a = Complex_numbers_of(arguments, 0, "Dot");
        const std::vector<num::Complex> b = Complex_numbers_of(arguments, 1, "Dot");
        if (a.size() != b.size()) {
            throw Argument_error(1, "Dot needs two lists of the same length, these have " + std::to_string(a.size())
                                    + " and " + std::to_string(b.size()) + " items");
        }
        const dNumber::Precision more = fn::Loop_precision(context.precision, a.size());
        num::Complex sum;
        for (std::size_t i = 0; i < a.size(); i++) {
            num::Check_cancel(context.cancel);
            sum = num::Add(sum, num::Multiply(a[i], b[i], more), more);
        }
        return Value(num::Complex(fn::Round_to_precision(sum.Get_real(), context.precision),
                                  fn::Round_to_precision(sum.Get_imaginary(), context.precision)));
    }

    Value Norm(std::span<const Value> arguments, fn::Call_context& context) {
        if (!arguments[0].Is_list()) {
            const num::Complex number = arguments[0].Get_complex();
            return number.Is_real() ? num::Abs(number.Get_real()) : fn::Hypot({number.Get_real(), number.Get_imaginary()}, context);
        }
        // The square root of the sum of the squares of the sizes: |a + bi|^2 = a^2 + b^2
        fn::Arguments parts;
        for (const num::Complex& number : Complex_numbers_of(arguments, 0, "Norm")) {
            parts.push_back(number.Get_real());
            if (!number.Is_real()) {
                parts.push_back(number.Get_imaginary());
            }
        }
        if (parts.empty()) {
            return Number();
        }
        return fn::Hypot(parts, context);
    }

    Value Cross(std::span<const Value> arguments, fn::Call_context& context) {
        const fn::Arguments a = Numbers_of(arguments, 0, "Cross");
        const fn::Arguments b = Numbers_of(arguments, 1, "Cross");
        for (std::size_t i = 0; i < 2; i++) {
            if ((i == 0 ? a : b).size() != 3) {
                throw Argument_error(i, "Cross needs two lists of 3 numbers (vectors in space)");
            }
        }
        const dNumber::Precision& precision = context.precision;
        const auto part = [&](std::size_t first, std::size_t second) {
            return num::Subtract(num::Multiply(a[first], b[second], precision), num::Multiply(a[second], b[first], precision), precision);
        };
        return Value::Make_list({part(1, 2), part(2, 0), part(0, 1)});
    }

    Value Quantile(std::span<const Value> arguments, fn::Call_context& context) {
        const fn::Arguments numbers = Numbers_of(arguments, 0, "Quantile");
        return fn::Quantile(numbers, Number_argument(arguments, 1, "Quantile"), context);
    }

    constexpr std::array<std::pair<std::string_view, lang::List_function>, 10> LIST_FUNCTIONS = {{
        {"Reverse", Reverse}, {"Unique", Unique}, {"Count", Count}, {"Find", Find}, {"Slice", Slice},
        {"Concat", Concat}, {"Dot", Dot}, {"Norm", Norm}, {"Cross", Cross}, {"Quantile", Quantile},
    }};
}

namespace lang {

    List_function Find_list_function(std::string_view builtin_name) {
        for (const auto& [name, function] : LIST_FUNCTIONS) {
            if (name == builtin_name) {
                return function;
            }
        }
        return Find_matrix_function(builtin_name);
    }
}
