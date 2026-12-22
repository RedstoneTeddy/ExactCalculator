#include "list_functions.hpp"

#include <algorithm>

#include "../number/cancel.hpp"
#include "basic_functions.hpp"

// "Library-private" functions
namespace {
    using num::Number;

    // Adds or multiplies all numbers with more guard digits, then rounds to the normal precision
    Number Fold(const fn::Arguments& numbers, fn::Call_context& context, bool product) {
        const dNumber::Precision precision = fn::Loop_precision(context.precision, numbers.size());
        Number result = Number::From_int(product ? 1 : 0);
        for (const Number& number : numbers) {
            num::Check_cancel(context.cancel);
            result = product ? num::Multiply(result, number, precision) : num::Add(result, number, precision);
        }
        return fn::Round_to_precision(result, context.precision);
    }

    void Check_not_empty(const fn::Arguments& numbers, std::string_view function) {
        if (numbers.empty()) {
            throw fn::Argument_error(0, std::string(function) + " needs at least one number, the list is empty");
        }
    }

    std::vector<Number> Sorted(const fn::Arguments& numbers) {
        // The positions are sorted, not the numbers: then no number is moved around while sorting
        // (and g++ 13 does not warn about moving a Number in std::stable_sort, which is a false alarm)
        std::vector<std::size_t> order(numbers.size());
        for (std::size_t i = 0; i < order.size(); i++) {
            order[i] = i;
        }
        std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) { return num::Compare(numbers[a], numbers[b]) < 0; });
        std::vector<Number> sorted;
        sorted.reserve(numbers.size());
        for (std::size_t i : order) {
            sorted.push_back(numbers[i]);
        }
        return sorted;
    }
}

namespace fn {

    num::Number Sum_of(const Arguments& numbers, Call_context& context) {
        return Fold(numbers, context, false);
    }

    num::Number Product_of(const Arguments& numbers, Call_context& context) {
        return Fold(numbers, context, true);
    }

    num::Number Avg(const Arguments& numbers, Call_context& context) {
        Check_not_empty(numbers, "Avg");
        const Number sum = Fold(numbers, context, false);
        return num::Divide(sum, Number::From_int(static_cast<std::int64_t>(numbers.size())), context.precision);
    }

    num::Number Median(const Arguments& numbers, Call_context& context) {
        Check_not_empty(numbers, "Median");
        const std::vector<Number> sorted = Sorted(numbers);
        const std::size_t middle = sorted.size() / 2;
        // With a rounded number the order itself could be wrong
        const bool exact = All_exact(numbers);
        if (sorted.size() % 2 == 1) {
            return With_exact(sorted[middle], exact, context.precision);
        }
        const Number sum = num::Add(sorted[middle - 1], sorted[middle], context.precision);
        const Number mean = num::Divide(sum, Number::From_int(2), context.precision);
        return With_exact(mean, mean.Is_exact() && exact, context.precision);
    }

    std::vector<num::Number> Sort(const Arguments& numbers, Call_context&) {
        return Sorted(numbers);
    }

    std::vector<num::Number> Range(const Arguments& arguments, Call_context& context, std::size_t max_length) {
        const Number& first = arguments.at(0);
        const Number& last = arguments.at(1);
        const Number step = arguments.size() > 2 ? arguments[2] : Number::From_int(1);
        if (step.Is_zero()) {
            throw Argument_error(2, "The step can not be 0");
        }
        // The steps from first to last: Floor((last - first) / step), and one item more
        const Number steps = num::Divide(num::Subtract(last, first, context.precision), step, context.precision);
        if (num::Compare(steps, Number::From_int(0)) < 0) {
            return {}; // Range(5, 1): the step goes away from the end
        }
        if (num::Compare(steps, Number::From_int(static_cast<std::int64_t>(max_length))) >= 0) {
            throw Argument_error(1, "The list would have more than " + std::to_string(max_length) + " items");
        }
        const Number whole_steps = Floor(Arguments{steps}, context);
        const std::int64_t count = To_small_integer(Arguments{whole_steps}, 0, "Range", 0,
                                                    static_cast<std::int64_t>(max_length), context.precision) + 1;
        const bool exact = All_exact(arguments);
        std::vector<Number> items;
        items.reserve(static_cast<std::size_t>(count));
        for (std::int64_t i = 0; i < count; i++) {
            num::Check_cancel(context.cancel);
            const Number item = num::Add(first, num::Multiply(Number::From_int(i), step, context.precision), context.precision);
            // With a rounded limit or step the count itself could be wrong
            items.push_back(With_exact(item, item.Is_exact() && exact, context.precision));
        }
        return items;
    }
}
