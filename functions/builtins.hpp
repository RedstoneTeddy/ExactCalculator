#pragma once

#include <array>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "function_tools.hpp"

namespace fn {

    enum class Builtin_kind {
        NORMAL,  // The arguments are calculated first, then "function" gets them. Lists go item by item: Sqrt([4, 9]).
        REDUCE,  // Numbers, or the numbers of one list: Max(4, 7) and Max([4, 7]). "function" gets the numbers.
        LIST_RESULT,    // Like REDUCE, but the result is a list: "list_function" (Sort, Cumsum)
        NUMBER_TO_LIST, // Like NORMAL, but every number gives a list: "list_function" (Factor, Divisors)
        VALUES,  // Gets the values as they are, lists in lists too (language/list_builtins: Reverse, Concat, Dot, Det, ...)
        RANGE,   // Numbers in, a list out (fn::Range)
        LEN,     // The number of items of a list (the evaluator does it)
        IF,      // If(cond, a, b): only the needed branch is calculated (the evaluator does it)
        SUM,     // Sum(k=a, b, f): f is calculated for every k (the evaluator does it). Sum(list) adds the list.
        PRODUCT,
        SOLVE,      // Solve(x=a, b, f), Derivative(x=a, f), Integral(x=a, b, f) and Limit(x=a, f): like Sum, x only
        DERIVATIVE, // exists inside f
        INTEGRAL,
        LIMIT,
        ROOTS,      // Roots(f), Roots(x, f): all x where the polynomial f is 0 (the evaluator does it)
        COUNT
    };

    constexpr int ANY_COUNT = -1;

    // The groups of the help (Help window, tab "Functions", and /func). In this order.
    enum class Function_category {
        POWERS,
        TRIGONOMETRY,
        COMPLEX,
        ROUNDING,
        WHOLE_NUMBERS,
        COUNTING,
        RANDOM,
        CONDITIONS,
        LISTS,
        MATRICES,
        STATISTICS,
        CALCULUS,
        COUNT
    };
    constexpr std::array<std::string_view, static_cast<std::size_t>(Function_category::COUNT)> FUNCTION_CATEGORY_NAMES = {
        "Powers, roots and logarithms", "Trigonometry (in radians) and hyperbolic functions", "Complex numbers",
        "Rounding, parts and size", "Whole numbers", "Counting", "Random numbers", "Conditions and loops", "Lists",
        "Matrices and vectors", "Statistics",
        "Solving, derivatives and integrals",
    };

    struct Builtin {
        std::string_view name;   // How it is written in messages and the help: "RandomInt"
        Function_category category;
        int minimum_arguments;   // REDUCE and LIST_RESULT: the numbers, when it does not get a single list
        int maximum_arguments;   // ANY_COUNT for "as many as you like"
        Builtin_kind kind;
        num::Number (*function)(const Arguments& arguments, Call_context& context); // Only for NORMAL and REDUCE
        std::string_view usage;  // "Round(x), Round(x, d)"
        std::string_view description;
        // Only for LIST_RESULT and NUMBER_TO_LIST
        std::vector<num::Number> (*list_function)(const Arguments& arguments, Call_context& context) = nullptr;
    };

    // Built-in names do not depend on the case: "fac", "Fac" and "FAC" are the same. Null if there is none.
    const Builtin* Find_builtin(std::string_view name);
    std::span<const Builtin> Get_builtins();

    // REDUCE and LIST_RESULT also accept one argument: it can be a list. SUM and PRODUCT take 1 (a list) or 3.
    bool Accepts_argument_count(const Builtin& builtin, std::size_t count);
    std::string Describe_argument_count(const Builtin& builtin); // "Round needs 1 or 2 arguments"
}
