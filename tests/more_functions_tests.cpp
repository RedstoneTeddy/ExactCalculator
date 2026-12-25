#include "test_tools.hpp"

#include <format>
#include <string>
#include <vector>

#include "calculation_tools.hpp"

// Tests for the functions of milestone 11: parts of numbers, hyperbolic functions, whole numbers, statistics and
// the list functions. Also that i, the imaginary unit, can not get a value.
// Reference digits come from Python's "decimal" module with 320 digits.

using namespace calculation_tests;

// "Library-private" functions
namespace {
    // The first digits of two inputs agree
    void Check_same(const std::string& left, const std::string& right, std::int64_t at_least = 115, const Precision& precision = DEFAULT) {
        const std::int64_t digits = precision.Working_digits() + 10;
        const std::int64_t same = Same_digits(To_decimal(Value(left, precision), digits), To_decimal(Value(right, precision), digits));
        if (same < at_least) {
            throw std::runtime_error(std::format("{} and {}: only {} same digits, expected {}", left, right, same, at_least));
        }
    }

    // The first digits of an input agree with a reference like "1.2345e-30"
    void Check_digits(const std::string& input, const std::string& reference, std::int64_t at_least = 115,
                      const Precision& precision = DEFAULT) {
        const Number expected = Number::From_text(reference, Precision{400, 0});
        const std::int64_t same = Same_digits(To_decimal(expected, 200), To_decimal(Value(input, precision), 200));
        if (same < at_least) {
            throw std::runtime_error(std::format("{}: only {} same digits as the reference, expected {}", input, same, at_least));
        }
    }

    void Check_error_start(const std::string& input, const std::string& start) {
        const std::string error = Marked_error(input);
        if (!error.starts_with(start)) {
            throw std::runtime_error("The error of " + input + " is\n" + error + "\nexpected the start\n" + start);
        }
    }

    void Test_parts() {
        Check_text("Sign negative", Exact("Sign(-5/2)"), "-1");
        Check_text("Sign zero", Exact("Sign(0)"), "0");
        Check_text("Sign positive", Exact("Sign(1e-300)"), "1");
        Check_text("Sign of a rounded number", Exact("Sign(E)"), "~1");
        Check_text("Sign of an exact form", Exact("Sign(Sqrt(2) - 1)"), "1");
        Check_text("Sign close to 0", Exact("Sign(Sqrt(2) - 1414213562373095048801688724209698078569671875376948074/10^54)"), "-1");
        Check_text("Sign of a list", Result("Sign([-3, 0, 2])"), "= [-1, 0, 1]");
        Check_text("Trunc down", Exact("Trunc(27/10)"), "2");
        Check_text("Trunc up", Exact("Trunc(-27/10)"), "-2");
        Check_text("Trunc small", Exact("Trunc(-0.05)"), "0");
        Check_text("Trunc whole", Exact("Trunc(-4)"), "-4");
        Check_text("Trunc rounded", Exact("Trunc(-E)"), "~-2");
        Check_text("Trunc of an exact form", Exact("Trunc(-Sqrt(2))"), "-1");
        Check_text("Floor of an exact form", Exact("Floor(Pi * 10^50)"), "314159265358979323846264338327950288419716939937510");
        Check_text("Round of an exact form", Exact("Round((1 + Sqrt(5))/2)"), "2");
        Check_text("Frac of an exact form", Exact("Frac(Pi)"), "Pi - 3 (form)");
        Check_text("Frac", Exact("Frac(7/4)"), "3/4");
        Check_text("Frac negative", Exact("Frac(-9/4)"), "-1/4");
        Check_text("Frac whole", Exact("Frac(5)"), "0");
        Check_same("Frac(Pi)", "Pi - 3");
        Check_same("Frac(-E)", "2 - E");
    }

    void Test_roots_and_angles() {
        Check_text("Cbrt negative", Exact("Cbrt(-27/8)"), "-3/2");
        Check_text("Cbrt", Exact("Cbrt(1000)"), "10");
        Check_same("Cbrt(2)^3", "2");
        Check_same("Cbrt(2)", "Root(3, 2)");
        Check_same("Cbrt(-5)", "-Root(3, 5)");
        Check_text("Hypot", Exact("Hypot(3, 4)"), "5");
        Check_text("Hypot negative", Exact("Hypot(-3, 4)"), "5");
        Check_text("Hypot of three", Exact("Hypot(1, 2, 2)"), "3");
        Check_text("Hypot of fractions", Exact("Hypot(5/13, 12/13)"), "1");
        Check_same("Hypot(1, 1)", "Sqrt(2)");
        Check_same("Hypot(1e-60, 1e-60)", "Sqrt(2) * 1e-60");
        Check_text("Hypot(1, 1)", Exact("Hypot(1, 1)"), "Sqrt(2) (form)");
        Check_text("Losses of Hypot", Losses("Hypot(1, E)"), "9+1: E is not a fraction, so it was rounded to 120 (N + G) digits");

        Check_text("Deg(0)", Exact("Deg(0)"), "0");
        Check_text("Rad(0)", Exact("Rad(0)"), "0");
        Check_text("Deg(Pi)", Result("Deg(Pi)"), "= 180");
        Check_same("Rad(180)", "Pi");
        Check_same("Deg(1)", "180 / Pi");
        Check_same("Rad(Deg(7/3))", "7/3");
        Check_text("Sin of degrees", Result("Sin(Rad(30))"), "= 0.5");
        Check_text("Sin of rounded degrees", Result("Sin(Rad(30 + 0 * E))"), APPROX + "0.5");

        Check_text("Atan2 on the positive x axis", Exact("Atan2(0, 5)"), "0");
        Check_text("Atan2(0, 0)", Exact("Atan2(0, 0)"), "0");
        Check_same("Atan2(1, 1)", "Pi/4");
        Check_same("Atan2(1, -1)", "3*Pi/4");
        Check_same("Atan2(-1, -1)", "-3*Pi/4");
        Check_same("Atan2(-1, 1)", "-Pi/4");
        Check_same("Atan2(0, -2)", "Pi");
        Check_same("Atan2(2, 0)", "Pi/2");
        Check_same("Atan2(-3, 0)", "-Pi/2");
        Check_same("Atan2(1, 2)", "Atan(1/2)");
        Check_same("Atan2(-10^-50, -1)", "Atan(10^-50) - Pi");
    }

    void Test_hyperbolic() {
        Check_text("Sinh(0)", Exact("Sinh(0)"), "0");
        Check_text("Cosh(0)", Exact("Cosh(0)"), "1");
        Check_text("Tanh(0)", Exact("Tanh(0)"), "0");
        Check_text("Asinh(0)", Exact("Asinh(0)"), "0");
        Check_text("Acosh(1)", Exact("Acosh(1)"), "0");
        Check_text("Atanh(0)", Exact("Atanh(0)"), "0");

        Check_same("Sinh(1)", "(E - 1/E) / 2");
        Check_same("Cosh(2)", "(Exp(2) + Exp(-2)) / 2");
        Check_same("Tanh(1/2)", "Sinh(1/2) / Cosh(1/2)");
        Check_same("Cosh(3)^2 - Sinh(3)^2", "1", 110);
        Check_same("Sinh(-1)", "-Sinh(1)");
        Check_same("Tanh(-2)", "-Tanh(2)");
        Check_same("Cosh(-2)", "Cosh(2)");
        Check_same("Asinh(Sinh(2))", "2");
        Check_same("Acosh(Cosh(3/2))", "3/2");
        Check_same("Atanh(Tanh(1/3))", "1/3");
        Check_same("Asinh(1)", "Ln(1 + Sqrt(2))");
        Check_same("Asinh(-2)", "-Asinh(2)");
        Check_same("Acosh(2)", "Ln(2 + Sqrt(3))");
        Check_same("Atanh(1/2)", "Ln(3) / 2");
        Check_same("Atanh(-1/2)", "-Ln(3) / 2");

        // Close to 0 (and to 1) all digits stay right
        Check_digits("Sinh(10^-30)", "1.000000000000000000000000000000000000000000000000000000000000166666666666666666666666666666666666666666666666666666666667e-30");
        Check_digits("Asinh(10^-30)", "9.999999999999999999999999999999999999999999999999999999999998333333333333333333333333333333333333333333333333333333333334e-31");
        Check_digits("Tanh(10^-30)", "9.999999999999999999999999999999999999999999999999999999999996666666666666666666666666666666666666666666666666666666666668e-31");
        Check_digits("Acosh(1 + 10^-40)", "1.414213562373095048801688724209698078569660090263928297384606390584697397644785625183257769371987088720847225916243502531e-20");
        Check_digits("Atanh(1 - 10^-40)", "4.639827545016088633506844515441637243605975483975558714772689802409814900453189696189787576529017531061035642135601031554e+1");

        // Far from 0
        Check_same("Sinh(1000)", "Exp(1000) / 2");
        Check_same("Cosh(-1000)", "Exp(1000) / 2");
        Check_same("Tanh(10)", "(Exp(20) - 1) / (Exp(20) + 1)");
        Check_text("Tanh(1000) is almost 1", Result("Tanh(1000)"), APPROX + "1");
        Check_text("Tanh(-1000)", Result("Tanh(-1000)"), APPROX + "-1");
        Check_same("Asinh(10^70)", "Ln(2 * 10^70)");

        Check_text("Acosh below 1", Marked_error("Acosh(1/2)"), "Acosh(1/2)\n      ^^^ Acosh needs a number >= 1" + COMPLEX_HINT);
        Check_text("Atanh at 1", Marked_error("Atanh(1)"), "Atanh(1)\n      ^ Atanh needs a number between -1 and 1 (without -1 and 1)");
        Check_text("Losses", Losses("Sinh(1)"), "0+7: Sinh of a number other than 0 is not a fraction, so it was rounded to 120 (N + G) digits");
        Check_same("Sinh(1)", "(E - 1/E) / 2", 18, SMALL);
    }

    void Test_fractions() {
        Check_text("Num", Exact("Num(6/4)"), "3");
        Check_text("Den", Exact("Den(6/4)"), "2");
        Check_text("Num negative", Exact("Num(-0.75)"), "-3");
        Check_text("Den negative", Exact("Den(-0.75)"), "4");
        Check_text("Num whole", Exact("Num(5)"), "5");
        Check_text("Den whole", Exact("Den(5)"), "1");
        Check_text("Den small", Exact("Den(1e-5)"), "100000");
        Check_text("Num of a list", Result("Num([1/2, 4/6])"), "= [1, 2]");
        Check_text("Num of a rounded decimal", Marked_error("Num(Ln(2))"),
                   "Num(Ln(2))\n    ^^^^^ Num needs a fraction, but this number is a rounded decimal. Fraction(x) finds a fraction close to it.");
        Check_text("Num of an exact form", Marked_error("Num(Sqrt(2))"),
                   "Num(Sqrt(2))\n    ^^^^^^^ Num needs a fraction, but Sqrt(2) is not one. Fraction(x) finds a fraction close to it.");

        Check_text("Fraction of Pi", Exact("Fraction(Pi, 1000)"), "355/113");
        Check_text("Fraction of Pi, default", Exact("Fraction(Pi)"), "3126535/995207");
        Check_text("Fraction of Sqrt(2)", Exact("Fraction(Sqrt(2), 100)"), "140/99");
        Check_text("Fraction of Sqrt(2), default", Exact("Fraction(Sqrt(2))"), "941664/665857");
        Check_text("Fraction of E", Exact("Fraction(E)"), "1084483/398959");
        Check_text("Fraction of a decimal", Exact("Fraction(0.3333333333)"), "1/3");
        Check_text("Fraction of a fraction", Exact("Fraction(5/7, 3)"), "2/3");
        Check_text("Fraction that is whole", Exact("Fraction(-7/3, 1)"), "-2");
        Check_text("Fraction already short", Exact("Fraction(22/7)"), "22/7");
        Check_text("Rounding undone", Exact("Fraction(Sqrt(2)^2)"), "2");
        Check_text("Rounding undone, divided", Exact("Fraction(1/Sqrt(9/4)^2)"), "4/9");
        Check_text("Biggest denominator 0", Marked_error("Fraction(1/2, 0)"), "Fraction(1/2, 0)\n              ^ Fraction needs a biggest denominator >= 1");
    }

    void Test_primes() {
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"97", "1"}, {"91", "0"}, {"1", "0"}, {"0", "0"}, {"2", "1"}, {"-7", "0"}, {"561", "0"}, {"2047", "0"},
            {"1000000007", "1"}, {"3825123056546413051", "0"}, {"2^61 - 1", "1"}, {"2^64 + 1", "0"},
            {"3317044064679887385961981", "0"}, // Fools the first 12 primes as bases, not the 13th
            {"2^89 - 1", "~1"},                 // Prime, but above the proven limit
            {"2^127 - 1", "~1"}, {"2^127 + 1", "0"}, {"(2^89 - 1) * (2^61 - 1)", "0"},
        };
        for (const auto& [n, expected] : cases) {
            Check_text("Isprime(" + n + ")", Exact("Isprime(" + n + ")"), expected);
        }
        Check_text("Isprime of a rounded number", Exact("Isprime(Round(E))"), "~1");
        Check_text("Isprime of an exact form", Exact("Isprime(Round(Sqrt(5)))"), "1");
        Check_text("Isprime of a fraction", Marked_error("Isprime(1/2)"), "Isprime(1/2)\n        ^^^ Isprime needs a whole number here");
        Check("Why not exact", Losses("Isprime(2^89 - 1)").contains("the prime test is no proof"));

        Check_text("Factor", Result("Factor(360)"), "= [2, 2, 2, 3, 3, 5]");
        Check_text("Factor of 1", Result("Factor(1)"), "= []");
        Check_text("Factor negative", Result("Factor(-12)"), "= [-1, 2, 2, 3]");
        Check_text("Factor of a prime", Result("Factor(97)"), "= [97]");
        Check_text("Factor of two big primes", Exact("Factor(998244359987710471)[1]"), "1000000007");
        Check_text("Factor of two big primes, first", Exact("Factor(998244359987710471)[0]"), "998244353");
        Check_text("Factor above 2^64", Exact("Factor(2^64 + 1)[1] + 0 * Len(Factor(2^64 + 1))"), "67280421310721");
        Check_text("Factor above 2^64, count", Exact("Len(Factor(2^64 + 1))"), "2");
        Check_text("Factor of 2^67 - 1", Exact("Factor(2^67 - 1)[1]"), "761838257287");
        Check_text("Factor of 2^67 - 1, first", Exact("Factor(2^67 - 1)[0]"), "193707721");
        Check_text("Factor of a power", Result("Factor(3^40)"), "= [" + [] {
            std::string threes;
            for (int i = 0; i < 40; i++) {
                threes += (i == 0 ? "3" : ", 3");
            }
            return threes;
        }() + "]");
        Check_text("Factor of a list", Result("Factor([12, 15])"), "= [[2, 2, 3], [3, 5]]");
        Check_text("Factor of 0", Marked_error("Factor(0)"), "Factor(0)\n       ^ Factor needs a whole number that is not 0");

        Check_text("Divisors", Result("Divisors(12)"), "= [1, 2, 3, 4, 6, 12]");
        Check_text("Divisors of 1", Result("Divisors(1)"), "= [1]");
        Check_text("Divisors negative", Result("Divisors(-6)"), "= [1, 2, 3, 6]");
        Check_text("Number of divisors", Exact("Len(Divisors(720720))"), "240");
        Check_text("Perfect number", Exact("Sum(Divisors(28)) - 28"), "28");

        Check_text("Phi(12)", Exact("Phi(12)"), "4");
        Check_text("Phi(1)", Exact("Phi(1)"), "1");
        Check_text("Phi of a prime", Exact("Phi(97)"), "96");
        Check_text("Phi(36)", Exact("Phi(36)"), "12");
        Check_text("Phi of a big number", Exact("Phi(2^64 + 1)"), "18446676793287966720");
        Check_text("Phi(0)", Marked_error("Phi(0)"), "Phi(0)\n    ^ Phi needs a whole number >= 1");
    }

    void Test_fibonacci() {
        Check_text("Fib(0)", Exact("Fib(0)"), "0");
        Check_text("Fib(1)", Exact("Fib(1)"), "1");
        Check_text("Fib(10)", Exact("Fib(10)"), "55");
        Check_text("Fib(-7)", Exact("Fib(-7)"), "13");
        Check_text("Fib(-8)", Exact("Fib(-8)"), "-21");
        Check_text("Fib(1000)", Exact("Fib(1000)", Precision{250, 10}),
                   "43466557686937456435688527675040625802564660517371780402481729089536555417949051890403879840079255169295922593080322634775209689623239873322471161642996440906533187938298969649928516003704476137795166849228875");
        Check_text("Rule", Exact("Fib(300) - Fib(299) - Fib(298)", Precision{100, 10}), "0");
        // Exact up to 100000, from Phi^n / Sqrt(5) above: both give the same digits
        Check_digits("Fib(200000)", "1.508568355798893899263687894817313444184841656165868974021430081400787583936394812351619099573209347117178105179626630e41797");
        Check_same("Fib(100000)", "((1 + Sqrt(5))/2)^100000 / Sqrt(5)", 112);
        Check_same("Fib(100001)", "((1 + Sqrt(5))/2)^100001 / Sqrt(5)", 112);
        Check_same("Fib(-100002)", "-((1 + Sqrt(5))/2)^100002 / Sqrt(5)", 112);
        Check_error_start("Fib(10^16)", "Fib(10^16)\n    ^^^^^ Fib needs a whole number from");
    }

    void Test_statistics() {
        Check_text("Var", Exact("Var([1, 2, 3, 4])"), "5/3");
        Check_text("Var of numbers", Exact("Var(1, 2)"), "1/2");
        Check_text("Varp", Exact("Varp([1, 2, 3, 4])"), "5/4");
        Check_text("Varp of one number", Exact("Varp(7)"), "0");
        Check_text("Stdevp", Exact("Stdevp([2, 4, 4, 4, 5, 5, 7, 9])"), "2");
        Check_same("Stdev([2, 4, 4, 4, 5, 5, 7, 9])", "Sqrt(32/7)");
        Check_same("Var([Pi, E, 1])", "((Pi - (Pi + E + 1)/3)^2 + (E - (Pi + E + 1)/3)^2 + (1 - (Pi + E + 1)/3)^2) / 2");
        Check_text("Var of one", Marked_error("Var([5])"), "Var([5])\n    ^^^ Var needs at least two numbers (for one number use Varp)");
        Check_text("Mode", Exact("Mode([1, 3, 3, 2])"), "3");
        Check_text("Mode with a tie", Exact("Mode([2, 1])"), "1");
        Check_text("Mode of numbers", Exact("Mode(5, 5, 1, 1, 7)"), "1");
        Check_text("Quantile middle", Exact("Quantile([1, 2, 3, 4], 1/2)"), "5/2");
        Check_text("Quantile unsorted", Exact("Quantile([4, 1, 3, 2], 0)"), "1");
        Check_text("Quantile top", Exact("Quantile([1, 2, 3, 4], 1)"), "4");
        Check_text("Quantile quarter", Exact("Quantile([1, 2, 3, 4], 1/4)"), "7/4");
        Check_text("Quantile of one", Exact("Quantile([7], 0.3)"), "7");
        Check_text("Quantile with p = 2", Marked_error("Quantile([1, 2], 2)"),
                   "Quantile([1, 2], 2)\n                 ^ Quantile needs p from 0 to 1, like 0.25 for the lower quartile");
        Check_text("Avg is still there", Exact("Avg([1, 2, 6])"), "3");
    }

    void Test_lists() {
        Check_text("Reverse", Result("Reverse([1, [2, 3], 4])"), "= [4, [2, 3], 1]");
        Check_text("Reverse empty", Result("Reverse([])"), "= []");
        Check_text("Unique", Result("Unique([3, 1, 3, 2, 1])"), "= [3, 1, 2]");
        Check_text("Unique lists", Result("Unique([[1, 2], [1, 2], 3, [1]])"), "= [[1, 2], 3, [1]]");
        Check_text("Unique with fractions", Result("Unique([1/2, 0.5, 2/4])"), "= [0.5]");
        Check_text("Count", Exact("Count([1, 2, 1, 1], 1)"), "3");
        Check_text("Count lists", Exact("Count([[1], [1], 1], [1])"), "2");
        Check_text("Count rounded", Exact("Count([E], E)"), "~1");
        Check_text("Count exact forms", Exact("Count([Sqrt(2), 2/Sqrt(2)], Sqrt(2))"), "2");
        Check_text("Find", Exact("Find([5, 7, 5], 5)"), "0");
        Check_text("Find second", Exact("Find([5, 7, 5], 7)"), "1");
        Check_text("Find nothing", Exact("Find([5, 7], 9)"), "-1");
        Check_text("Slice", Result("Slice([5, 6, 7, 8], 1, 3)"), "= [6, 7]");
        Check_text("Slice to the end", Result("Slice([5, 6, 7, 8], 1)"), "= [6, 7, 8]");
        Check_text("Slice from the end", Result("Slice([5, 6, 7, 8], -2)"), "= [7, 8]");
        Check_text("Slice backwards", Result("Slice([5, 6, 7, 8], 3, 1)"), "= []");
        Check_text("Slice outside", Result("Slice([5, 6], 0, 100)"), "= [5, 6]");
        Check_text("Slice huge", Result("Slice([5, 6], -10^30, 10^30)"), "= [5, 6]");
        Check_text("Slice not whole", Marked_error("Slice([5, 6], 1/2)"), "Slice([5, 6], 1/2)\n              ^^^ Slice needs a whole number here");
        Check_text("Concat", Result("Concat([1, 2], [3], 4)"), "= [1, 2, 3, 4]");
        Check_text("Concat one", Result("Concat([])"), "= []");
        Check_text("Concat lists in lists", Result("Concat([[1]], [[2]])"), "= [[1], [2]]");
        Check_text("Cumsum", Result("Cumsum([1, 2, 3])"), "= [1, 3, 6]");
        Check_text("Cumsum of numbers", Result("Cumsum(1/2, 1/3)"), "= [0.5, 0.8333333333" + num::ELLIPSIS + " (5/6)]");
        Check_text("Dot", Exact("Dot([1, 2, 3], [4, 5, 6])"), "32");
        Check_text("Dot of empty lists", Exact("Dot([], [])"), "0");
        Check_text("Norm", Exact("Norm([3, 4])"), "5");
        Check_text("Norm of a number", Exact("Norm(-3)"), "3");
        Check_text("Norm of nothing", Exact("Norm([])"), "0");
        Check_same("Norm([1, 1])", "Sqrt(2)");
        Check_text("Cross", Result("Cross([1, 0, 0], [0, 1, 0])"), "= [0, 0, 1]");
        Check_text("Cross 2", Result("Cross([1, 2, 3], [4, 5, 6])"), "= [-3, 6, -3]");

        Check_text("Reverse of a number", Marked_error("Reverse(5)"), "Reverse(5)\n        ^ Reverse needs a list here, this is a number");
        Check_text("Dot of different lengths", Marked_error("Dot([1, 2], [1])"),
                   "Dot([1, 2], [1])\n            ^^^ Dot needs two lists of the same length, these have 2 and 1 items");
        Check_text("Cross in the plane", Marked_error("Cross([1, 2], [3, 4])"),
                   "Cross([1, 2], [3, 4])\n      ^^^^^^ Cross needs two lists of 3 numbers (vectors in space)");
        Check_text("Dot of lists in lists", Marked_error("Dot([[1]], [1])"),
                   "Dot([[1]], [1])\n    ^^^^^ Dot needs a list of numbers, not lists in a list");
    }

    // i is the imaginary unit: it can not get a value in any way
    void Test_reserved_i() {
        const std::string message = lang::RESERVED_NAME_MESSAGE;
        Check_text("Variable", Marked_error("i = 5"), "i = 5\n^ " + message);
        Check_text("Item", Marked_error("i[0] = 1"), "i[0] = 1\n^ " + message);
        Check_text("Parameter", Marked_error("f(i) := i"), "f(i) := i\n  ^ " + message);
        Check_text("Function", Marked_error("i(x) := x"), "i(x) := x\n^ " + message);
        Check_text("Sum", Marked_error("Sum(i=1, 3, i)"), "Sum(i=1, 3, i)\n    ^ " + message);
        Check_text("Prod", Marked_error("Prod(i=1, 3, i)"), "Prod(i=1, 3, i)\n     ^ " + message);
        Check_text("Solve", Marked_error("Solve(i=0, 1, i)"), "Solve(i=0, 1, i)\n      ^ " + message);
        Check_text("Derivative", Marked_error("Derivative(i=0, i)"), "Derivative(i=0, i)\n           ^ " + message);
        Check_text("Integral", Marked_error("Integral(i=0, 1, i)"), "Integral(i=0, 1, i)\n         ^ " + message);
        Check_text("Read", Result("2 * i"), "= 2i");
        Check_text("Capital I is free", Result("I = 5"), "= 5");
        Check_text("Longer names are free", Result("ii = 5"), "= 5");
    }

    void Test_random_primes(std::mt19937_64& random) {
        const auto is_prime = [](std::int64_t n) {
            if (n < 2) {
                return false;
            }
            for (std::int64_t d = 2; d * d <= n; d++) {
                if (n % d == 0) {
                    return false;
                }
            }
            return true;
        };
        Session session(SEED);
        for (int i = 0; i < 300; i++) {
            const std::int64_t n = Random_int(random, -10, 2'000'000);
            Check_text(std::format("Isprime({})", n), lang::Result_to_text(session.Calculate(std::format("Isprime({})", n), DEFAULT).value,
                                                                          dNumber::Output_settings{}, DEFAULT),
                       is_prime(n) ? "= 1" : "= 0");
        }
        // The factors multiply to n, and they are primes from small to big
        for (int i = 0; i < 100; i++) {
            const std::int64_t n = Random_int(random, 2, 1'000'000'000'000'000);
            Check_text(std::format("Product of Factor({})", n), Exact(std::format("Prod(Factor({})) - {}", n, n)), "0");
            Check_text(std::format("Factors of {} are primes", n), Exact(std::format("Min(Isprime(Factor({})))", n)), "1");
            Check_text(std::format("Factors of {} are sorted", n), Exact(std::format("Sum(Sort(Factor({})) != Factor({}))", n, n)), "0");
        }
    }
}

namespace {
    void Test_sec_csc_cot() {
        Check_same("Sec(1)", "1/Cos(1)");
        Check_same("Csc(1)", "1/Sin(1)");
        Check_same("Cot(1)", "Cos(1)/Sin(1)");
        Check_same("Cot(-2)", "1/Tan(-2)");
        Check_same("Sec(Pi/3)", "2");
        Check_same("Csc(Pi/6)", "2");
        Check_same("Cot(Pi/4)", "1");
        Check_same("Sec(10^20)", "1/Cos(10^20)");                   // Far from 0 too
        Check_text("Sec(0) is exact", Exact("Sec(0)"), "1");
        Check_text("Sec(1) is rounded", Exact("Sec(1)").substr(0, 1), "~");
        Check_text("Cot(Pi/2) is an exact 0", Exact("Cot(Pi/2)"), "0");
        Check_text("Csc(0)", Marked_error("Csc(0)"), "Csc(0)\n    ^ Csc is not defined at 0: Sin(0) is 0");
        Check_text("Cot(0)", Marked_error("Cot(0)"), "Cot(0)\n    ^ Cot is not defined at 0: Sin(0) is 0");
        Check_text("Sec(Pi/2)", Marked_error("Sec(Pi/2)"), "Sec(Pi/2)\n    ^^^^ Sec is not defined here: Cos of this number is 0");
        Check_text("Csc(Pi)", Marked_error("Csc(Pi)"), "Csc(Pi)\n    ^^ Csc is not defined here: Sin of this number is 0");
        Check_text("Too big", Marked_error("Cot(10^100000)"), "Cot(10^100000)\n    ^^^^^^^^^ This number is too big for Cot");
        // Their derivatives
        Check_same("Derivative(x=1, Sec(x))", "Sec(1) * Tan(1)");
        Check_same("Derivative(x=1, Csc(x))", "-Csc(1) * Cot(1)");
        Check_same("Derivative(x=1, Cot(x))", "-1/Sin(1)^2");
        Check_same("Derivative(x=1, Sec(x^2))", "2 * Sec(1) * Tan(1)");
    }

    void Test_inf() {
        const std::string message = "Inf is no number. It can only be an end of Integral or the point of Limit: "
                                    "Integral(x=0, Inf, f), Limit(x=Inf, f)";
        Check_text("Alone", Marked_error("Inf"), "Inf\n^^^ " + message);
        Check_text("Any case", Marked_error("2 + inf"), "2 + inf\n    ^^^ " + message);
        Check_text("In a function", Marked_error("Exp(-INF)"), "Exp(-INF)\n     ^^^ " + message);
        Check_text("Not as a sum limit", Marked_error("Sum(k=1, Inf, 1/k^2)"), "Sum(k=1, Inf, 1/k^2)\n         ^^^ " + message);
        // A variable called Inf hides it, like any constant
        Session session(SEED);
        session.Calculate("Inf = 3", DEFAULT);
        Check_text("Variable", num::To_text(session.Calculate("Integral(x=0, Inf, x)", DEFAULT).value.Get_number().Get_fraction()), "9/2");
    }
}

std::vector<Test> Get_more_functions_tests() {
    return {
        Make_test("More functions: Sign, Trunc, Frac", Test_parts),
        Make_test("More functions: Cbrt, Hypot, Deg, Rad, Atan2", Test_roots_and_angles),
        Make_test("More functions: hyperbolic", Test_hyperbolic),
        Make_test("More functions: Num, Den, Fraction", Test_fractions),
        Make_test("More functions: primes, Factor, Divisors, Phi", Test_primes),
        Make_test("More functions: Fib", Test_fibonacci),
        Make_test("More functions: statistics", Test_statistics),
        Make_test("More functions: lists", Test_lists),
        Make_test("More functions: i can not get a value", Test_reserved_i),
        Make_test("More functions: Sec, Csc, Cot", Test_sec_csc_cot),
        Make_test("More functions: Inf", Test_inf),
        Make_random_test("More functions: random primes and factors", Test_random_primes),
    };
}
