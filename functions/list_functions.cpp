#include "list_functions.hpp"

#include <algorithm>

#include "../number/cancel.hpp"
#include "basic_functions.hpp"
#include "power_functions.hpp"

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

    // The sum of the squared distances from the mean, with more digits, divided by n - 1 (sample) or n
    Number Variance(const fn::Arguments& numbers, fn::Call_context& context, bool sample, std::string_view function) {
        const std::size_t needed = sample ? 2 : 1;
        if (numbers.size() < needed) {
            throw fn::Argument_error(0, std::string(function) + (sample ? " needs at least two numbers (for one number use "
                                                                         + std::string(function) + "p)"
                                                                       : " needs at least one number, the list is empty"));
        }
        dNumber::Precision more = fn::Loop_precision(context.precision, numbers.size());
        more.guard_digits += 5;
        const Number count = Number::From_int(static_cast<std::int64_t>(numbers.size()));
        Number sum;
        for (const Number& number : numbers) {
            num::Check_cancel(context.cancel);
            sum = num::Add(sum, number, more);
        }
        const Number mean = num::Divide(sum, count, more);
        Number squares;
        for (const Number& number : numbers) {
            num::Check_cancel(context.cancel);
            const Number distance = num::Subtract(number, mean, more);
            squares = num::Add(squares, num::Multiply(distance, distance, more), more);
        }
        const Number divisor = Number::From_int(static_cast<std::int64_t>(numbers.size() - (sample ? 1 : 0)));
        return fn::Round_to_precision(num::Divide(squares, divisor, more), context.precision);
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

    num::Number Var(const Arguments& numbers, Call_context& context) {
        return Variance(numbers, context, true, "Var");
    }

    num::Number Varp(const Arguments& numbers, Call_context& context) {
        return Variance(numbers, context, false, "Varp");
    }

    num::Number Stdev(const Arguments& numbers, Call_context& context) {
        return Sqrt(Arguments{Variance(numbers, context, true, "Stdev")}, context);
    }

    num::Number Stdevp(const Arguments& numbers, Call_context& context) {
        return Sqrt(Arguments{Variance(numbers, context, false, "Stdevp")}, context);
    }

    num::Number Mode(const Arguments& numbers, Call_context& context) {
        Check_not_empty(numbers, "Mode");
        const std::vector<Number> sorted = Sorted(numbers);
        std::size_t best = 0;
        std::size_t best_count = 0;
        for (std::size_t start = 0; start < sorted.size();) {
            std::size_t end = start + 1;
            while (end < sorted.size() && num::Compare(sorted[end], sorted[start]) == 0) {
                end++;
            }
            if (end - start > best_count) { // Only more: with a tie the smaller number stays
                best = start;
                best_count = end - start;
            }
            start = end;
        }
        // Rounded numbers that look equal could really be different, or the other way around
        return With_exact(sorted[best], All_exact(numbers), context.precision);
    }

    num::Number Quantile(const Arguments& numbers, const num::Number& p, Call_context& context) {
        Check_not_empty(numbers, "Quantile");
        if (p.Sign() < 0 || num::Compare(p, Number::From_int(1)) > 0) {
            throw Argument_error(1, "Quantile needs p from 0 to 1, like 0.25 for the lower quartile");
        }
        const std::vector<Number> sorted = Sorted(numbers);
        // The position (n - 1) * p in the sorted list, between two items in a straight line
        const Number position = num::Multiply(Number::From_int(static_cast<std::int64_t>(sorted.size()) - 1), p, context.precision);
        const Number below = Floor(Arguments{position}, context);
        const std::int64_t index = To_small_integer(Arguments{below}, 0, "Quantile", 0,
                                                    static_cast<std::int64_t>(sorted.size()) - 1, context.precision);
        const Number part = num::Subtract(position, below, context.precision);
        Number result = sorted[static_cast<std::size_t>(index)];
        if (!part.Is_zero()) {
            const Number step = num::Subtract(sorted[static_cast<std::size_t>(index) + 1], result, context.precision);
            result = num::Add(result, num::Multiply(part, step, context.precision), context.precision);
        }
        return With_exact(result, result.Is_exact() && All_exact(numbers) && p.Is_exact(), context.precision);
    }

    std::vector<num::Number> Cumsum(const Arguments& numbers, Call_context& context) {
        const dNumber::Precision more = Loop_precision(context.precision, numbers.size());
        std::vector<Number> sums;
        sums.reserve(numbers.size());
        Number sum;
        for (const Number& number : numbers) {
            num::Check_cancel(context.cancel);
            sum = num::Add(sum, number, more);
            sums.push_back(Round_to_precision(sum, context.precision));
        }
        return sums;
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
