#include "function_help.hpp"

#include <algorithm>

// "Library-private" functions
namespace {
    using fn::Function_help;

    const std::vector<Function_help> FUNCTION_HELP = {
        // ---- Powers, roots and logarithms ----
        {"Sqrt", {{{"x", "a number >= 0"}}},
         "The square root of x: the number that gives x when multiplied by itself.\n"
         "Exact when x is the square of a fraction: Sqrt(9/4) = 3/2, Sqrt(2^200) = 2^100. Otherwise it is rounded to "
         "N + G digits: Sqrt(2) = 1.414213562...\n"
         "Sqrt(-4) is an error: a negative number has no real square root. Sqrt(x) is the same as x^(1/2)."},
        {"Root", {{{"n", "which root: 3 for the cube root"}, {"x", "the number"}}},
         "The n-th root of x, the same as x^(1/n): Root(3, 8) = 2, Root(4, 81/16) = 3/2.\n"
         "A negative x needs an odd n: Root(3, -27) = -3, but Root(2, -4) is an error. n can be any number except 0, "
         "also a fraction: Root(1/2, 3) = 3^2 = 9.\n"
         "Exact when the root is a fraction, otherwise rounded to N + G digits."},
        {"Exp", {{{"x", "the power of e"}}},
         "e to the power of x, where e = 2.718281828... is Euler's number: Exp(1) = E, Exp(Ln(5)) = 5.\n"
         "Only Exp(0) = 1 is exact, every other result is rounded. Results up to about 10^(10^18) work: Exp(1000000) "
         "has 434295 digits before the point."},
        {"Ln", {{{"x", "a number > 0"}}},
         "The natural logarithm of x (to the base e): the power of e that gives x. Ln(E) = 1, Ln(Exp(2)) = 2.\n"
         "Only Ln(1) = 0 is exact. Close to 1 all digits stay right: Ln(1 + 10^-50) = 9.99...e-51.\n"
         "Ln(0) and Ln of a negative number are errors."},
        {"Log", {{{"b", "the base, > 0 and not 1"}, {"x", "a number > 0"}}},
         "The logarithm of x to the base b: the power of b that gives x. Log(2, 8) = 3, Log(10, 0.001) = -3.\n"
         "Exact when the result is a fraction: Log(4, 8) = 3/2, Log(9, 1/27) = -3/2. Otherwise rounded: Log(10, 2) = "
         "0.30102999...\n"
         "The base comes first, like in Root(n, x). Log(10, x) is the common logarithm, Log(2, x) the binary one."},

        // ---- Trigonometry ----
        {"Sin", {{{"x", "an angle in radians"}}},
         "The sine of the angle x, in radians (a full circle is 2*Pi): Sin(Pi/2) = 1, Sin(Pi/6) = 0.5.\n"
         "Only Sin(0) = 0 is exact. For degrees, multiply by Pi/180: Sin(30 * Pi/180) = 0.5.\n"
         "Pi itself is rounded, so Sin(Pi) gives a rounded 0 (\u2248 0): a result that is only the rounding error of x "
         "becomes 0. x may have up to 100000 digits before the point."},
        {"Cos", {{{"x", "an angle in radians"}}},
         "The cosine of the angle x, in radians: Cos(0) = 1, Cos(Pi) = -1, Cos(Pi/3) = 0.5.\n"
         "Only Cos(0) = 1 is exact. For degrees, multiply by Pi/180. Cos(Pi/2) gives a rounded 0, like Sin(Pi)."},
        {"Tan", {{{"x", "an angle in radians"}}},
         "The tangent of the angle x, Sin(x) / Cos(x): Tan(Pi/4) = 1.\n"
         "Only Tan(0) = 0 is exact. Where Cos(x) is 0, like at Pi/2, Tan has no value and gives an error."},
        {"Asin", {{{"x", "a number from -1 to 1"}}},
         "The angle from -Pi/2 to Pi/2 (in radians) whose sine is x: Asin(1) = Pi/2, Asin(1/2) = Pi/6.\n"
         "Only Asin(0) = 0 is exact. Numbers outside -1 to 1 give an error."},
        {"Acos", {{{"x", "a number from -1 to 1"}}},
         "The angle from 0 to Pi (in radians) whose cosine is x: Acos(-1) = Pi, Acos(1/2) = Pi/3.\n"
         "Only Acos(1) = 0 is exact. Numbers outside -1 to 1 give an error. Close to 1 all digits stay right."},
        {"Atan", {{{"x", "any number"}}},
         "The angle from -Pi/2 to Pi/2 (in radians) whose tangent is x: Atan(1) = Pi/4. Works for every x; a big x "
         "gives almost Pi/2.\n"
         "Only Atan(0) = 0 is exact."},

        // ---- Rounding and size ----
        {"Abs", {{{"x", "any number"}}},
         "The distance of x from 0, so the number without its sign: Abs(-3) = 3, Abs(5/2) = 5/2.\n"
         "Always exact when x is."},
        {"Round", {{{"x", "the number"}}, {{"x", "the number"}, {"d", "digits after the point; negative: before"}}},
         "Rounds x to the nearest whole number. A number exactly in the middle goes away from 0: Round(2.5) = 3, "
         "Round(-2.5) = -3.\n"
         "With d, it keeps d digits after the point: Round(3.14159, 2) = 3.14. A negative d rounds before the point: "
         "Round(1234, -2) = 1200.\n"
         "Exact when x is. With a rounded x the result is marked as rounded too, because x could have been just on the "
         "other side."},
        {"Floor", {{{"x", "the number"}}},
         "Rounds down to the next whole number: Floor(2.7) = 2, Floor(-2.5) = -3, Floor(4) = 4.\n"
         "Exact when x is."},
        {"Ceil", {{{"x", "the number"}}},
         "Rounds up to the next whole number: Ceil(2.1) = 3, Ceil(-2.5) = -2, Ceil(4) = 4.\n"
         "Exact when x is."},
        {"Min", {{{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}, {{"list", "a list of numbers"}}},
         "The smallest of the numbers: Min(4, -1, 7) = -1. Needs at least 2 numbers, or one list: Min([4, -1, 7]) = -1.\n"
         "The comparison is exact, also between a fraction and a rounded number."},
        {"Max", {{{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}, {{"list", "a list of numbers"}}},
         "The biggest of the numbers: Max(4, -1, 7) = 7. Needs at least 2 numbers, or one list: Max([4, -1, 7]) = 7.\n"
         "The comparison is exact, also between a fraction and a rounded number."},

        // ---- Whole numbers ----
        {"Gcd", {{{"a", "a whole number"}, {"b", "a whole number"}, {"...", "more whole numbers"}},
                 {{"list", "a list of whole numbers"}}},
         "The greatest common divisor: the biggest whole number that divides all of them. Gcd(48, 18) = 6, "
         "Gcd(12, 18, 27) = Gcd([12, 18, 27]) = 3.\n"
         "Signs do not matter, and Gcd(a, 0) = Abs(a). The numbers must be whole."},
        {"Lcm", {{{"a", "a whole number"}, {"b", "a whole number"}, {"...", "more whole numbers"}},
                 {{"list", "a list of whole numbers"}}},
         "The least common multiple: the smallest whole number > 0 that all of them divide. Lcm(4, 6) = 12, "
         "Lcm(2, 3, 4) = Lcm([2, 3, 4]) = 12.\n"
         "Signs do not matter. If one of them is 0, the result is 0. The numbers must be whole."},
        {"Nthprime", {{{"n", "which prime: 1 for the first"}}},
         "The n-th prime number: Nthprime(1) = 2, Nthprime(3) = 5, Nthprime(1000) = 7919.\n"
         "n must be a whole number from 1 to 10000000."},

        // ---- Counting ----
        {"Fac", {{{"n", "a whole number >= 0"}}},
         "The factorial n! = 1 * 2 * 3 * ... * n: Fac(5) = 120, Fac(0) = 1. The number of ways to put n things in an "
         "order.\n"
         "Always exact; a result with more than N + G digits is rounded like every long result. n can be up to "
         "10000000. Write Fac(n), because ! means \"not\"."},
        {"Choose", {{{"n", "how many there are"}, {"k", "how many are picked"}}},
         "The number of ways to pick k of n things, when the order does not matter (nCr, the binomial coefficient): "
         "Choose(5, 2) = 10. It is n! / (k! * (n-k)!).\n"
         "n and k are whole numbers >= 0. If k > n, the result is 0. Choose(49, 6) = 13983816 ways for a lottery."},
        {"Perm", {{{"n", "how many there are"}, {"k", "how many are picked"}}},
         "The number of ways to pick k of n things in an order (nPr): Perm(5, 2) = 20. It is n! / (n-k)!.\n"
         "n and k are whole numbers >= 0. If k > n, the result is 0."},

        // ---- Random numbers ----
        {"RandomInt", {{{"n", "the biggest possible number"}}, {{"a", "the smallest possible number"}, {"b", "the biggest possible number"}}},
         "A random whole number. RandomInt(n) is from 0 to n, RandomInt(a, b) from a to b; both ends are possible. "
         "RandomInt(1, 6) is a die.\n"
         "Every number in the range is equally likely, also for huge ranges. Each tab has its own random generator."},
        {"Random", {{}},
         "A random number from 0 to 1 (1 itself is never reached), with N random digits after the point. Every digit "
         "is random, and the value is exact: it is a fraction like 52394.../10^N.\n"
         "Random() needs the empty brackets, because it is a function."},

        // ---- Conditions and loops ----
        {"If", {{{"c", "the condition"}, {"a", "the result when c is true (not 0)"}, {"b", "the result when c is 0"}}},
         "a when the condition c is true (not 0), otherwise b: If(x > 0, x, -x) is Abs(x).\n"
         "Only the needed one of a and b is calculated, so If(x == 0, 0, 1/x) works for x = 0. This also makes "
         "functions that call themselves possible: fac(n) := If(n < 2, 1, n * fac(n - 1)).\n"
         "With a rounded condition the result is marked as rounded, because the choice could be wrong.\n"
         "A list as condition chooses item by item: If([1, 0, 1], 5, 7) = [5, 7, 5], and If(x > 0, x, 0) keeps the "
         "positive items of a list x. Then a and b are both calculated."},
        {"Sum", {{{"list", "a list of numbers"}},
                 {{"i=a", "the counting variable and its first value"}, {"b", "its last value"}, {"f", "what is added, for every i"}}},
         "Sum([1, 2, 3]) = 6 adds the numbers of a list; an empty list gives 0.\n"
         "Sum(i=a, b, f) adds f for every whole number i from a to b: Sum(i=1, 5, i^2) = 1 + 4 + 9 + 16 + 25 = 55. "
         "If f is a list, the result is a list: Sum(i=1, 3, [i, i^2]) = [6, 14].\n"
         "Any name works for i, and i only exists inside the Sum. a and b are whole numbers; if b < a, the result is "
         "0. At most 10^9 steps.\n"
         "The steps are calculated with more guard digits, so the rounding of many steps does not reach the N digits."},
        {"Prod", {{{"list", "a list of numbers"}},
                  {{"i=a", "the counting variable and its first value"}, {"b", "its last value"}, {"f", "what is multiplied, for every i"}}},
         "Prod([2, 3, 4]) = 24 multiplies the numbers of a list; an empty list gives 1.\n"
         "Prod(i=a, b, f) multiplies f for every whole number i from a to b: Prod(i=1, 5, i) = 120, "
         "Prod(k=1, 10, 1 + 1/k) = 11.\n"
         "Any name works for i, and i only exists inside the Prod. If b < a, the result is 1. At most 10^9 steps."},

        // ---- Lists ----
        {"Len", {{{"list", "a list"}}},
         "The number of items of a list: Len([5, 1, 2]) = 3, Len([]) = 0.\n"
         "A list in the list is one item: Len([[1, 2], 3]) = 2. The last item is x[Len(x) - 1], or shorter x[-1]."},
        {"Avg", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The mean: the sum divided by the count. Avg([1, 2, 6]) = 3, Avg(1, 2) = 3/2.\n"
         "Exact for exact numbers. Needs at least one number."},
        {"Median", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The number in the middle after sorting: Median([5, 1, 3]) = 3. With an even count it is the mean of the "
         "two in the middle: Median([1, 2, 3, 10]) = 5/2.\n"
         "Unlike Avg, one very big number does not move it much. Needs at least one number."},
        {"Sort", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The numbers from small to big: Sort([3, 1, 2]) = [1, 2, 3]. Big to small: -Sort(-x).\n"
         "The comparison is exact, also between a fraction and a rounded number."},
        {"Range", {{{"a", "the first number"}, {"b", "the end: the last number, if it is reached"}},
                   {{"a", "the first number"}, {"b", "the end: the last number, if it is reached"}, {"step", "the distance, not 0"}}},
         "The list a, a + step, a + 2*step, ... as long as it does not go past b. The step is 1 if it is left out: "
         "Range(1, 4) = [1, 2, 3, 4], Range(0, 1, 1/4) = [0, 1/4, 1/2, 3/4, 1], Range(5, 1, -2) = [5, 3, 1].\n"
         "With math on the list it makes tables: Range(1, 5)^2 = [1, 4, 9, 16, 25]. At most 1000000 items."},
    };

    bool Equal_ignoring_case(std::string_view a, std::string_view b) {
        return std::ranges::equal(a, b, [](char x, char y) {
            const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
            return lower(x) == lower(y);
        });
    }
}

namespace fn {

    const Function_help* Find_function_help(std::string_view name) {
        const auto found = std::ranges::find_if(FUNCTION_HELP, [&](const Function_help& help) {
            return Equal_ignoring_case(help.name, name);
        });
        return found == FUNCTION_HELP.end() ? nullptr : &*found;
    }

    const std::vector<Function_help>& Get_function_help() {
        return FUNCTION_HELP;
    }

    std::string Form_to_text(std::string_view name, const Function_form& form) {
        std::string text = std::string(name) + "(";
        for (std::size_t i = 0; i < form.size(); i++) {
            text += (i == 0 ? "" : ", ") + std::string(form[i].name);
        }
        return text + ")";
    }

    std::vector<Parameter_help> Get_all_parameters(const Function_help& help) {
        std::vector<Parameter_help> parameters;
        for (const Function_form& form : help.forms) {
            for (const Parameter_help& parameter : form) {
                if (std::ranges::none_of(parameters, [&](const Parameter_help& listed) { return listed.name == parameter.name; })) {
                    parameters.push_back(parameter);
                }
            }
        }
        return parameters;
    }
}
