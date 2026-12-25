#include "builtins.hpp"

#include <algorithm>
#include <array>

#include "basic_functions.hpp"
#include "complex_functions.hpp"
#include "hyperbolic_functions.hpp"
#include "integer_functions.hpp"
#include "list_functions.hpp"
#include "number_theory.hpp"
#include "power_functions.hpp"
#include "random_functions.hpp"
#include "trig_functions.hpp"

// "Library-private" functions
namespace {
    using fn::Builtin_kind;

    using enum fn::Function_category;

    // Sorted by category, so the help can list them in this order
    const auto BUILTINS = std::to_array<fn::Builtin>({
        {"Sqrt", POWERS, 1, 1, Builtin_kind::NORMAL, fn::Sqrt, "Sqrt(x)", "Square root: Sqrt(9/4) = 3/2. The same as x^(1/2)."},
        {"Cbrt", POWERS, 1, 1, Builtin_kind::NORMAL, fn::Cbrt, "Cbrt(x)", "Cube root, also of negative numbers: Cbrt(-27/8) = -3/2"},
        {"Root", POWERS, 2, 2, Builtin_kind::NORMAL, fn::Root, "Root(n, x)", "n-th root, the same as x^(1/n): Root(3, -8) = -2"},
        {"Exp", POWERS, 1, 1, Builtin_kind::NORMAL, fn::Exp, "Exp(x)", "e to the power of x: Exp(1) = 2.718281828..."},
        {"Ln", POWERS, 1, 1, Builtin_kind::NORMAL, fn::Ln, "Ln(x)", "Natural logarithm (base e): Ln(Exp(2)) = 2"},
        {"Log", POWERS, 2, 2, Builtin_kind::NORMAL, fn::Log, "Log(b, x)", "Logarithm to the base b: Log(2, 8) = 3, Log(10, 0.01) = -2"},
        {"Hypot", POWERS, 2, fn::ANY_COUNT, Builtin_kind::NORMAL, fn::Hypot, "Hypot(a, b, ...)",
         "Length of the long side of a right triangle, Sqrt(a^2 + b^2): Hypot(3, 4) = 5"},

        {"Sin", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Sin, "Sin(x)", "Sine of an angle in radians: Sin(Pi/2) = 1"},
        {"Cos", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Cos, "Cos(x)", "Cosine of an angle in radians: Cos(Pi) = -1"},
        {"Tan", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Tan, "Tan(x)", "Tangent, Sin(x) / Cos(x): Tan(Pi/4) = 1"},
        {"Sec", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Sec, "Sec(x)", "Secant, 1 / Cos(x): Sec(Pi) = -1"},
        {"Csc", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Csc, "Csc(x)", "Cosecant, 1 / Sin(x): Csc(Pi/2) = 1"},
        {"Cot", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Cot, "Cot(x)", "Cotangent, Cos(x) / Sin(x): Cot(Pi/4) = 1"},
        {"Asin", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Asin, "Asin(x)", "The angle from -Pi/2 to Pi/2 whose Sin is x: Asin(1) = Pi/2"},
        {"Acos", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Acos, "Acos(x)", "The angle from 0 to Pi whose Cos is x: Acos(-1) = Pi"},
        {"Atan", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Atan, "Atan(x)", "The angle from -Pi/2 to Pi/2 whose Tan is x: Atan(1) = Pi/4"},
        {"Atan2", TRIGONOMETRY, 2, 2, Builtin_kind::NORMAL, fn::Atan2, "Atan2(y, x)",
         "The angle of the point (x, y), from -Pi to Pi: Atan2(1, -1) = 3/4 Pi"},
        {"Deg", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Deg, "Deg(x)", "Radians to degrees: Deg(Pi/2) = 90"},
        {"Rad", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Rad, "Rad(x)", "Degrees to radians: Rad(180) = Pi, so Sin(Rad(30)) = 1/2"},
        {"Sinh", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Sinh, "Sinh(x)", "Hyperbolic sine, (e^x - e^-x) / 2"},
        {"Cosh", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Cosh, "Cosh(x)", "Hyperbolic cosine, (e^x + e^-x) / 2"},
        {"Tanh", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Tanh, "Tanh(x)", "Hyperbolic tangent, Sinh(x) / Cosh(x)"},
        {"Asinh", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Asinh, "Asinh(x)", "The x whose Sinh is the number: Asinh(Sinh(2)) = 2"},
        {"Acosh", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Acosh, "Acosh(x)", "The x >= 0 whose Cosh is the number (>= 1)"},
        {"Atanh", TRIGONOMETRY, 1, 1, Builtin_kind::NORMAL, fn::Atanh, "Atanh(x)", "The x whose Tanh is the number (from -1 to 1)"},

        {"Re", COMPLEX, 1, 1, Builtin_kind::NORMAL, fn::Re, "Re(z)", "The real part: Re(3 + 4i) = 3"},
        {"Im", COMPLEX, 1, 1, Builtin_kind::NORMAL, fn::Im, "Im(z)", "The imaginary part: Im(3 + 4i) = 4"},
        {"Conj", COMPLEX, 1, 1, Builtin_kind::NORMAL, fn::Conj, "Conj(z)", "The complex conjugate: Conj(3 + 4i) = 3 - 4i"},
        {"Arg", COMPLEX, 1, 1, Builtin_kind::NORMAL, fn::Arg, "Arg(z)",
         "The angle of z, from -Pi to Pi: Arg(i) = Pi/2. Abs(z) is its size."},

        {"Abs", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Abs, "Abs(x)", "Distance from 0: Abs(-3) = 3"},
        {"Sign", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Sign, "Sign(x)", "-1, 0 or 1: Sign(-2.5) = -1"},
        {"Round", ROUNDING, 1, 2, Builtin_kind::NORMAL, fn::Round, "Round(x), Round(x, d)",
         "Half away from 0: Round(2.5) = 3. With d digits after the point: Round(3.14159, 2) = 3.14"},
        {"Floor", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Floor, "Floor(x)", "Round down: Floor(-2.5) = -3"},
        {"Ceil", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Ceil, "Ceil(x)", "Round up: Ceil(2.1) = 3"},
        {"Trunc", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Trunc, "Trunc(x)", "Cut off the digits after the point: Trunc(-2.7) = -2"},
        {"Frac", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Frac, "Frac(x)", "The part after the point, x - Trunc(x): Frac(7/4) = 3/4"},
        {"Num", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Num, "Num(x)", "The numerator of a fraction: Num(6/4) = 3"},
        {"Den", ROUNDING, 1, 1, Builtin_kind::NORMAL, fn::Den, "Den(x)", "The denominator of a fraction: Den(6/4) = 2"},
        {"Fraction", ROUNDING, 1, 2, Builtin_kind::NORMAL, fn::Fraction_of, "Fraction(x), Fraction(x, m)",
         "The closest fraction with a denominator up to m (10^6 if not given): Fraction(Pi, 1000) = 355/113"},
        {"Min", ROUNDING, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Min, "Min(a, b, ...), Min(list)",
         "The smallest number: Min(4, -1, 7) = Min([4, -1, 7]) = -1"},
        {"Max", ROUNDING, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Max, "Max(a, b, ...), Max(list)",
         "The biggest number: Max(4, -1, 7) = Max([4, -1, 7]) = 7"},

        {"Gcd", WHOLE_NUMBERS, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Gcd, "Gcd(a, b, ...), Gcd(list)",
         "Greatest common divisor: Gcd(48, 18) = 6"},
        {"Lcm", WHOLE_NUMBERS, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Lcm, "Lcm(a, b, ...), Lcm(list)",
         "Least common multiple: Lcm(4, 6) = 12"},
        {"Isprime", WHOLE_NUMBERS, 1, 1, Builtin_kind::NORMAL, fn::Isprime, "Isprime(n)", "1 if n is a prime number, else 0: Isprime(97) = 1"},
        {"Nthprime", WHOLE_NUMBERS, 1, 1, Builtin_kind::NORMAL, fn::Nthprime, "Nthprime(n)", "The n-th prime number: Nthprime(3) = 5"},
        {"Factor", WHOLE_NUMBERS, 1, 1, Builtin_kind::NUMBER_TO_LIST, nullptr, "Factor(n)",
         "The prime factors: Factor(360) = [2, 2, 2, 3, 3, 5]", fn::Factor},
        {"Divisors", WHOLE_NUMBERS, 1, 1, Builtin_kind::NUMBER_TO_LIST, nullptr, "Divisors(n)",
         "All divisors: Divisors(12) = [1, 2, 3, 4, 6, 12]", fn::Divisors},
        {"Phi", WHOLE_NUMBERS, 1, 1, Builtin_kind::NORMAL, fn::Phi, "Phi(n)",
         "Euler's totient, how many of 1 to n have no common divisor with n: Phi(12) = 4"},
        {"Fib", WHOLE_NUMBERS, 1, 1, Builtin_kind::NORMAL, fn::Fib, "Fib(n)", "The n-th Fibonacci number: Fib(10) = 55"},

        {"Fac", COUNTING, 1, 1, Builtin_kind::NORMAL, fn::Fac, "Fac(n)", "Factorial n! = 1 * 2 * ... * n: Fac(5) = 120"},
        {"Choose", COUNTING, 2, 2, Builtin_kind::NORMAL, fn::Choose, "Choose(n, k)", "Ways to pick k of n, without order (nCr): Choose(5, 2) = 10"},
        {"Perm", COUNTING, 2, 2, Builtin_kind::NORMAL, fn::Perm, "Perm(n, k)", "Ways to pick k of n, in order (nPr): Perm(5, 2) = 20"},

        {"RandomInt", RANDOM, 1, 2, Builtin_kind::NORMAL, fn::Random_int, "RandomInt(n), RandomInt(a, b)",
         "Random whole number from 0 to n, or from a to b"},
        {"Random", RANDOM, 0, 0, Builtin_kind::NORMAL, fn::Random, "Random()", "Random number from 0 to 1, with N digits"},

        {"If", CONDITIONS, 3, 3, Builtin_kind::IF, nullptr, "If(c, a, b)", "a if c is true (not 0), otherwise b: If(x > 0, x, -x)"},
        {"Sum", CONDITIONS, 1, 3, Builtin_kind::SUM, nullptr, "Sum(list), Sum(k=a, b, f)",
         "The numbers of a list added, or f added up for k = a to b: Sum(k=1, 5, k^2) = 55"},
        {"Prod", CONDITIONS, 1, 3, Builtin_kind::PRODUCT, nullptr, "Prod(list), Prod(k=a, b, f)",
         "The numbers of a list multiplied, or f multiplied for k = a to b: Prod(k=1, 5, k) = 120"},

        {"Len", LISTS, 1, 1, Builtin_kind::LEN, nullptr, "Len(list)", "The number of items: Len([5, 1, 2]) = 3"},
        {"Sort", LISTS, 1, fn::ANY_COUNT, Builtin_kind::LIST_RESULT, nullptr, "Sort(list), Sort(a, b, ...)",
         "From small to big: Sort([3, 1, 2]) = [1, 2, 3]", fn::Sort},
        {"Reverse", LISTS, 1, 1, Builtin_kind::VALUES, nullptr, "Reverse(list)", "Backwards: Reverse([1, 2, 3]) = [3, 2, 1]"},
        {"Unique", LISTS, 1, 1, Builtin_kind::VALUES, nullptr, "Unique(list)",
         "Without repeats, the first of each stays: Unique([3, 1, 3, 2, 1]) = [3, 1, 2]"},
        {"Count", LISTS, 2, 2, Builtin_kind::VALUES, nullptr, "Count(list, v)", "How often v is in the list: Count([1, 2, 1], 1) = 2"},
        {"Find", LISTS, 2, 2, Builtin_kind::VALUES, nullptr, "Find(list, v)",
         "The index of the first v, or -1: Find([5, 7, 5], 7) = 1"},
        {"Slice", LISTS, 2, 3, Builtin_kind::VALUES, nullptr, "Slice(list, a), Slice(list, a, b)",
         "The items from index a up to before b: Slice([5, 6, 7, 8], 1, 3) = [6, 7]"},
        {"Concat", LISTS, 1, fn::ANY_COUNT, Builtin_kind::VALUES, nullptr, "Concat(a, b, ...)",
         "Lists (and numbers) joined: Concat([1, 2], [3], 4) = [1, 2, 3, 4]"},
        {"Cumsum", LISTS, 1, fn::ANY_COUNT, Builtin_kind::LIST_RESULT, nullptr, "Cumsum(list)",
         "The running sums: Cumsum([1, 2, 3]) = [1, 3, 6]", fn::Cumsum},
        {"Range", LISTS, 2, 3, Builtin_kind::RANGE, nullptr, "Range(a, b), Range(a, b, step)",
         "The list a, a + step, ... up to b: Range(1, 4) = [1, 2, 3, 4]"},

        {"Dot", MATRICES, 2, 2, Builtin_kind::VALUES, nullptr, "Dot(a, b)", "Dot product of two vectors: Dot([1, 2], [3, 4]) = 11"},
        {"Norm", MATRICES, 1, 1, Builtin_kind::VALUES, nullptr, "Norm(v)", "Length of a vector: Norm([3, 4]) = 5"},
        {"Cross", MATRICES, 2, 2, Builtin_kind::VALUES, nullptr, "Cross(a, b)",
         "Cross product of two vectors in space: Cross([1, 0, 0], [0, 1, 0]) = [0, 0, 1]"},
        {"Det", MATRICES, 1, 1, Builtin_kind::VALUES, nullptr, "Det(A)", "Determinant of a square matrix: Det([[1, 2], [3, 4]]) = -2"},
        {"Inv", MATRICES, 1, 1, Builtin_kind::VALUES, nullptr, "Inv(A)", "Inverse of a square matrix: Inv(A) @ A = Identity(n)"},
        {"Transpose", MATRICES, 1, 1, Builtin_kind::VALUES, nullptr, "Transpose(A)",
         "Rows become columns: Transpose([[1, 2], [3, 4]]) = [[1, 3], [2, 4]]"},
        {"Trace", MATRICES, 1, 1, Builtin_kind::VALUES, nullptr, "Trace(A)", "Sum of the diagonal: Trace([[1, 2], [3, 4]]) = 5"},
        {"Rank", MATRICES, 1, 1, Builtin_kind::VALUES, nullptr, "Rank(A)", "Number of independent rows: Rank([[1, 2], [2, 4]]) = 1"},
        {"Rref", MATRICES, 1, 1, Builtin_kind::VALUES, nullptr, "Rref(A)",
         "Reduced row echelon form (Gauss-Jordan): Rref([[2, 4], [1, 3]]) = [[1, 0], [0, 1]]"},
        {"Linsolve", MATRICES, 2, 2, Builtin_kind::VALUES, nullptr, "Linsolve(A, b)",
         "The x with A @ x = b: Linsolve([[2, 0], [0, 4]], [2, 2]) = [1, 1/2]"},
        {"Identity", MATRICES, 1, 1, Builtin_kind::VALUES, nullptr, "Identity(n)",
         "The n x n identity matrix: Identity(2) = [[1, 0], [0, 1]]"},
        {"Mpow", MATRICES, 2, 2, Builtin_kind::VALUES, nullptr, "Mpow(A, n)",
         "Matrix power A @ A @ ... (n times), with Inv(A) for n < 0: Mpow([[1, 1], [1, 0]], 10) = [[89, 55], [55, 34]]"},
        {"Shape", MATRICES, 1, 1, Builtin_kind::VALUES, nullptr, "Shape(A)", "Rows and columns: Shape([[1, 2, 3], [4, 5, 6]]) = [2, 3]"},

        {"Avg", STATISTICS, 1, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Avg, "Avg(list), Avg(a, b, ...)",
         "The mean: Avg([1, 2, 6]) = 3"},
        {"Median", STATISTICS, 1, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Median, "Median(list), Median(a, b, ...)",
         "The middle number after sorting: Median([5, 1, 3]) = 3"},
        {"Mode", STATISTICS, 1, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Mode, "Mode(list), Mode(a, b, ...)",
         "The number that comes most often (the smallest, if there is a tie): Mode([1, 3, 3, 2]) = 3"},
        {"Var", STATISTICS, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Var, "Var(list), Var(a, b, ...)",
         "Variance of a sample (divided by n - 1): Var([1, 2, 3, 4]) = 5/3"},
        {"Stdev", STATISTICS, 2, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Stdev, "Stdev(list), Stdev(a, b, ...)",
         "Standard deviation of a sample, Sqrt(Var): Stdev([2, 4, 4, 4, 5, 5, 7, 9]) = 2.138..."},
        {"Varp", STATISTICS, 1, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Varp, "Varp(list), Varp(a, b, ...)",
         "Variance of a whole population (divided by n): Varp([1, 2, 3, 4]) = 5/4"},
        {"Stdevp", STATISTICS, 1, fn::ANY_COUNT, Builtin_kind::REDUCE, fn::Stdevp, "Stdevp(list), Stdevp(a, b, ...)",
         "Standard deviation of a whole population: Stdevp([2, 4, 4, 4, 5, 5, 7, 9]) = 2"},
        {"Quantile", STATISTICS, 2, 2, Builtin_kind::VALUES, nullptr, "Quantile(list, p)",
         "The value below which the part p (0 to 1) lies: Quantile([1, 2, 3, 4], 0.5) = 2.5"},

        {"Solve", CALCULUS, 1, fn::ANY_COUNT, Builtin_kind::SOLVE, nullptr, "Solve(x=a, b, f), Solve(equations)",
         "An x from a to b where f is 0: Solve(x=1, 2, x^2 - 2) = Sqrt(2). Or equations: Solve(x + y = 3, x - y = 1) = [2, 1]"},
        {"Roots", CALCULUS, 1, 2, Builtin_kind::ROOTS, nullptr, "Roots(f), Roots(x, f)",
         "Every x where the polynomial f is 0, also complex ones: Roots(x^2 - 1) = [-1, 1], Roots(x^2 = -4) = [-2i, 2i]"},
        {"Derivative", CALCULUS, 2, 2, Builtin_kind::DERIVATIVE, nullptr, "Derivative(x=a, f)",
         "The slope of f at x = a: Derivative(x=3, x^2) = 6"},
        {"Integral", CALCULUS, 3, 3, Builtin_kind::INTEGRAL, nullptr, "Integral(x=a, b, f)",
         "The area under f from x = a to b (also Inf): Integral(x=0, 1, x^2) = 1/3"},
        {"Limit", CALCULUS, 2, 3, Builtin_kind::LIMIT, nullptr, "Limit(x=a, f), Limit(x=a, f, s)",
         "The value f gets close to when x gets close to a (also Inf): Limit(x=0, Sin(x)/x) = 1"},
    });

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
        if ((builtin.kind == Builtin_kind::REDUCE || builtin.kind == Builtin_kind::LIST_RESULT) && count == 1) {
            return true; // One list, or one number (then the evaluator checks the minimum)
        }
        const auto signed_count = static_cast<long long>(count);
        return signed_count >= builtin.minimum_arguments
            && (builtin.maximum_arguments == ANY_COUNT || signed_count <= builtin.maximum_arguments);
    }

    std::string Describe_argument_count(const Builtin& builtin) {
        const std::string start = std::string(builtin.name) + " needs ";
        if (builtin.kind == Builtin_kind::SUM || builtin.kind == Builtin_kind::PRODUCT) {
            return start + "a list, or 3 arguments: " + std::string(builtin.name) + "(k=a, b, f)";
        }
        if (builtin.kind == Builtin_kind::SOLVE) {
            return start + "3 arguments, Solve(x=a, b, f), or equations: Solve(x + y = 3, x - y = 1)";
        }
        if (builtin.kind == Builtin_kind::ROOTS) {
            return start + "a polynomial, and the variable first if it has other names: Roots(f), Roots(x, f)";
        }
        if (builtin.kind == Builtin_kind::DERIVATIVE || builtin.kind == Builtin_kind::INTEGRAL) {
            return start + Arguments_text(builtin.minimum_arguments) + ": " + std::string(builtin.usage);
        }
        if (builtin.kind == Builtin_kind::LIMIT) {
            return start + "2 or 3 arguments: " + std::string(builtin.usage);
        }
        if (builtin.kind == Builtin_kind::REDUCE || builtin.kind == Builtin_kind::LIST_RESULT) {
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
