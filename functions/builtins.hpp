#pragma once

#include <array>
#include <span>
#include <string>
#include <string_view>

#include "function_tools.hpp"

namespace fn {

    enum class Builtin_kind {
        NORMAL, // The arguments are calculated first, then "function" gets them
        IF,     // If(cond, a, b): only the needed branch is calculated (the evaluator does it)
        SUM,    // Sum(i=a, b, f): f is calculated for every i (the evaluator does it)
        PRODUCT,
        COUNT
    };

    constexpr int ANY_COUNT = -1;

    // The groups of the help (Help window, tab "Functions", and /func). In this order.
    enum class Function_category {
        POWERS,
        TRIGONOMETRY,
        ROUNDING,
        WHOLE_NUMBERS,
        COUNTING,
        RANDOM,
        CONDITIONS,
        COUNT
    };
    constexpr std::array<std::string_view, static_cast<std::size_t>(Function_category::COUNT)> FUNCTION_CATEGORY_NAMES = {
        "Powers, roots and logarithms", "Trigonometry (in radians)", "Rounding and size", "Whole numbers", "Counting", "Random numbers",
        "Conditions and loops",
    };

    struct Builtin {
        std::string_view name;   // How it is written in messages and the help: "RandomInt"
        Function_category category;
        int minimum_arguments;
        int maximum_arguments;   // ANY_COUNT for "as many as you like"
        Builtin_kind kind;
        num::Number (*function)(const Arguments& arguments, Call_context& context); // Only for NORMAL
        std::string_view usage;  // "Round(x), Round(x, d)"
        std::string_view description;
    };

    // Built-in names do not depend on the case: "fac", "Fac" and "FAC" are the same. Null if there is none.
    const Builtin* Find_builtin(std::string_view name);
    std::span<const Builtin> Get_builtins();

    bool Accepts_argument_count(const Builtin& builtin, std::size_t count);
    std::string Describe_argument_count(const Builtin& builtin); // "Round needs 1 or 2 arguments"
}
