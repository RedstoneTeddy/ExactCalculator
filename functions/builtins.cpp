#include "builtins.hpp"

#include <algorithm>
#include <array>

#include "basic_functions.hpp"
#include "integer_functions.hpp"
#include "list_functions.hpp"
#include "power_functions.hpp"
#include "random_functions.hpp"
#include "trig_functions.hpp"

// "Library-private" functions
namespace {
    using fn::Builtin_kind;

    using enum fn::Function_category;

    // Sorted by category, so the help can list them in this order
    const std::array<fn::Builtin, 33> BUILTINS = {{
        {"Sqrt", POWERS, 1, 1, Builtin_kind::NORMAL, fn::Sqrt, "Sqrt(x)", "Square root: Sqrt(9/4) = 3/2. The same as x^(1/2)."},
        {"Root", POWERS, 2, 2, Builtin_kind::NORMAL, fn::Root, "Root(n, x)", "n-th root, the same as x^(1/n): Root(3, -8) = -2"},
        {"Exp", POWERS, 1, 1, Builtin_kind::NORMAL, fn::Exp, "Exp(x)", "e to the power of x: Exp(1) = 2.718281828..."},
        {"Ln", POWERS, 1, 1, Builtin_kind::NORMAL, fn::Ln, "Ln(x)", "Natural logarithm (base e): Ln(Exp(2)) = 2"},
        {"Log", POWERS, 2, 2, Builtin_kind::NORMAL, fn::Log, "Log(b, x)", "Logarithm to the base b: Log(2, 8) = 3, Log(10, 0.01) = -2"},

        {"Sin", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Sin, "Sin(x)", "Sine of an angle in radians: Sin(Pi/2) = 1"},
        {"Cos", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Cos, "Cos(x)", "Cosine of an angle in radians: Cos(Pi) = -1"},
        {"Tan", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Tan, "Tan(x)", "Tangent, Sin(x) / Cos(x): Tan(Pi/4) = 1"},
        {"Asin", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Asin, "Asin(x)", "The angle from -Pi/2 to Pi/2 whose Sin is x: Asin(1) = Pi/2"},
        {"Acos", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Acos, "Acos(x)", "The angle from 0 to Pi whose Cos is x: Acos(-1) = Pi"},
        {"Atan", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Atan, "Atan(x)", "The angle from -Pi/2 to Pi/2 whose Tan is x: Atan(1) = Pi/4"},

        {"Abs", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Abs, "Abs(x)", "Distance from 0: Abs(-3) = 3"},
        {"Round", ROUNDING, 1, 2, Builtin_kind::NORMAL, fn::Round, "Round(x), Round(x, d)",
         "Half away from 0: Round(2.5) = 3. With d digits after the point: Round(3.14159, 2) = 3.14"},
        {"Floor", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Floor, "Floor(x)", "Round down: Floor(-2.5) = -3"},
        {"Ceil", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Ceil, "Ceil(x)", "Round up: Ceil(2.1) = 3"},
        {"Min", ROUNDING, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Min, "Min(a, b, ...), Min(list)",
         "The smallest number: Min(4, -1, 7) = Min([4, -1, 7]) = -1"},
        {"Max", ROUNDING, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Max, "Max(a, b, ...), Max(list)",
         "The biggest number: Max(4, -1, 7) = Max([4, -1, 7]) = 7"},

        {"Gcd", WHOLE_NUMBERS, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Gcd, "Gcd(a, b, ...), Gcd(list)",
         "Greatest common divisor: Gcd(48, 18) = 6"},
        {"Lcm", WHOLE_NUMBERS, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Lcm, "Lcm(a, b, ...), Lcm(list)",
         "Least common multiple: Lcm(4, 6) = 12"},
        {"Nthprime", WHOLE_NUMBERS, 1, 1, Builtin_kind::NORMAL, fn::Nthprime, "Nthprime(n)", "The n-th prime number: Nthprime(3) = 5"},

        {"Fac", COUNTING, 1, 1, Builtin_kind::NORMAL, fn::Fac, "Fac(n)", "Factorial n! = 1 * 2 * ... * n: Fac(5) = 120"},
        {"Choose", COUNTING, 2, 2, Builtin_kind::NORMAL, fn::Choose, "Choose(n, k)", "Ways to pick k of n, without order (nCr): Choose(5, 2) = 10"},
        {"Perm", COUNTING, 2, 2, Builtin_kind::NORMAL, fn::Perm, "Perm(n, k)", "Ways to pick k of n, in order (nPr): Perm(5, 2) = 20"},

        {"RandomInt", RANDOM, 1, 2, Builtin_kind::NORMAL, fn::Random_int, "RandomInt(n), RandomInt(a, b)",
         "Random whole number from 0 to n, or from a to b"},
        {"Random", RANDOM, 0, 0, Builtin_kind::NORMAL, fn::Random, "Random()", "Random number from 0 to 1, with N digits"},

        {"If", CONDITIONS, 3, 3, Builtin_kind::IF, nullptr, "If(c, a, b)", "a if c is true (not 0), otherwise b: If(x > 0, x, -x)"},
        {"Sum", CONDITIONS, 1, 3, Builtin_kind::SUM, nullptr, "Sum(list), Sum(i=a, b, f)",
         "The numbers of a list added, or f added up for i = a to b: Sum(i=1, 5, i^2) = 55"},
        {"Prod", CONDITIONS, 1, 3, Builtin_kind::PRODUCT, nullptr, "Prod(list), Prod(i=a, b, f)",
         "The numbers of a list multiplied, or f multiplied for i = a to b: Prod(i=1, 5, i) = 120"},

        {"Len", LISTS, 1, 1, Builtin_kind::LEN, nullptr, "Len(list)", "The number of items: Len([5, 1, 2]) = 3"},
        {"Avg", LISTS, 1, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Avg, "Avg(list), Avg(a, b, ...)",
         "The mean: Avg([1, 2, 6]) = 3"},
        {"Median", LISTS, 1, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Median, "Median(list), Median(a, b, ...)",
         "The middle number after sorting: Median([5, 1, 3]) = 3"},
        {"Sort", LISTS, 1, fn::ANY_COUNT, Builtin_kind::SORT, nullptr, "Sort(list), Sort(a, b, ...)",
         "From small to big: Sort([3, 1, 2]) = [1, 2, 3]"},
        {"Range", LISTS, 2, 3, Builtin_kind::RANGE, nullptr, "Range(a, b), Range(a, b, step)",
         "The list a, a + step, ... up to b: Range(1, 4) = [1, 2, 3, 4]"},
    }};

    bool Equal_ignoring_case(std::string_view a, std::string_view b) {
        return std::ranges::equal(a, b, [](char x, char y) {
            const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
            return lower(x) == lower(y);
        });
    }

    std::string Arguments_text(int count) {
        return std::to_string(count) + (count == 1 ? " argument" : " arguments");
    }
}

namespace fn {

    const Builtin* Find_builtin(std::string_view name) {
        for (const Builtin& builtin : BUILTINS) {
            if (Equal_ignoring_case(name, builtin.name)) {
                return &builtin;
            }
        }
        return nullptr;
    }

    std::span<const Builtin> Get_builtins() {
        return BUILTINS;
    }

    bool Accepts_argument_count(const Builtin& builtin, std::size_t count) {
        if (builtin.kind == Builtin_kind::SUM || builtin.kind == Builtin_kind::PRODUCT) {
            return count == 1 || count == 3;
        }
        if ((builtin.kind == Builtin_kind::REDUCE || builtin.kind == Builtin_kind::SORT) && count == 1) {
            return true; // One list, or one number (then the evaluator checks the minimum)
        }
        const auto signed_count = static_cast<long long>(count);
        return signed_count >= builtin.minimum_arguments
            && (builtin.maximum_arguments == ANY_COUNT || signed_count <= builtin.maximum_arguments);
    }

    std::string Describe_argument_count(const Builtin& builtin) {
        const std::string start = std::string(builtin.name) + " needs ";
        if (builtin.kind == Builtin_kind::SUM || builtin.kind == Builtin_kind::PRODUCT) {
            return start + "a list, or 3 arguments: " + std::string(builtin.name) + "(i=a, b, f)";
        }
        if (builtin.kind == Builtin_kind::REDUCE || builtin.kind == Builtin_kind::SORT) {
            return start + (builtin.minimum_arguments > 1 ? "at least " + Arguments_text(builtin.minimum_arguments) + ", or one list"
                                                          : "numbers, or one list");
        }
        if (builtin.maximum_arguments == ANY_COUNT) {
            return start + "at least " + Arguments_text(builtin.minimum_arguments);
        }
        if (builtin.maximum_arguments == 0) {
            return start + "no arguments";
        }
        if (builtin.minimum_arguments == builtin.maximum_arguments) {
            return start + Arguments_text(builtin.minimum_arguments);
        }
        return start + std::to_string(builtin.minimum_arguments) + " or " + Arguments_text(builtin.maximum_arguments);
    }
}
