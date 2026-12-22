#pragma once

#include <vector>

#include "function_tools.hpp"

// Functions of the numbers of a list: Sum([1, 2, 3]), Avg, Median, Sort, and Range to make a list.
// The evaluator gives them the numbers of the list (or the numbers of the call: Avg(1, 2, 3)).

namespace fn {

    // Sum([...]) and Prod([...]). Empty: 0 and 1. Many items are added with more guard digits, like a loop.
    num::Number Sum_of(const Arguments& numbers, Call_context& context);
    num::Number Product_of(const Arguments& numbers, Call_context& context);
    // The mean: the sum divided by the count. At least one number.
    num::Number Avg(const Arguments& numbers, Call_context& context);
    // The middle number after sorting; with an even count the mean of the two in the middle. At least one number.
    num::Number Median(const Arguments& numbers, Call_context& context);
    // The variance and the standard deviation of a sample (divided by n - 1, at least two numbers), and of a
    // whole population (divided by n): Var, Stdev, Varp and Stdevp
    num::Number Var(const Arguments& numbers, Call_context& context);
    num::Number Stdev(const Arguments& numbers, Call_context& context);
    num::Number Varp(const Arguments& numbers, Call_context& context);
    num::Number Stdevp(const Arguments& numbers, Call_context& context);
    // The number that comes most often; with a tie the smallest of them. At least one number.
    num::Number Mode(const Arguments& numbers, Call_context& context);
    // The value below which the part p (0 to 1) of the sorted numbers lies, in a straight line between two numbers
    // (like Excel's PERCENTILE.INC and numpy's default): Quantile([1, 2, 3, 4], 1/2) = 5/2. Argument_error(1) for p.
    num::Number Quantile(const Arguments& numbers, const num::Number& p, Call_context& context);
    // The running sums: Cumsum([1, 2, 3]) = [1, 3, 6]
    std::vector<num::Number> Cumsum(const Arguments& numbers, Call_context& context);
    // From small to big. Equal numbers keep their order.
    std::vector<num::Number> Sort(const Arguments& numbers, Call_context& context);
    // Range(a, b): a, a + 1, ... up to b (b too, if it is reached). Range(a, b, step) with another step, also a
    // negative one or a fraction: Range(0, 1, 1/4) = [0, 1/4, 1/2, 3/4, 1]. Throws Argument_error for step 0, or
    // when the list would get more than "max_length" items.
    std::vector<num::Number> Range(const Arguments& arguments, Call_context& context, std::size_t max_length);
}
