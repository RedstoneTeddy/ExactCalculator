#include "test_tools.hpp"

#include <array>
#include <atomic>
#include <format>
#include <numeric>
#include <string>
#include <vector>

#include "../functions/builtins.hpp"
#include "../functions/integer_functions.hpp"
#include "../functions/random_functions.hpp"
#include "../language/language_error.hpp"
#include "../language/list_builtins.hpp"
#include "../language/session.hpp"
#include "../number/cancel.hpp"
#include "../number/number_text.hpp"

// Tests for functions/ and how the evaluator calls them (If, Sum, Prod, errors)

using dNumber::Precision;
using lang::Session;
using num::BigInt;
using num::Number;

// "Library-private" functions
namespace {
    const Precision DEFAULT{};    // N = 100, G = 20
    const Precision SMALL{10, 5}; // 15 working digits
    constexpr std::uint64_t SEED = 12345;
    const std::string APPROX = "\xE2\x89\x88 ";

    // "= 7" or "≈ 1.2…e+30", with the default output settings
    std::string Result(Session& session, std::string_view input, const Precision& precision = DEFAULT) {
        return lang::Result_to_text(session.Calculate(input, precision).value.Get_number(), dNumber::Output_settings{}, precision);
    }

    std::string Result(std::string_view input, const Precision& precision = DEFAULT) {
        Session session(SEED);
        return Result(session, input, precision);
    }

    // Every digit: "120", "-7/2", or "~4.0238e2567 (decimal)"
    std::string Exact(Session& session, std::string_view input, const Precision& precision = DEFAULT) {
        const Number value = session.Calculate(input, precision).value.Get_number();
        if (value.Is_fraction()) {
            const num::Fraction& fraction = value.Get_fraction();
            std::string text = value.Is_exact() ? "" : "~";
            text += fraction.numerator.To_text();
            if (!num::Is_integer(fraction)) {
                text += "/" + fraction.denominator.To_text();
            }
            return text;
        }
        return std::string(value.Is_exact() ? "" : "~") + value.Get_decimal().mantissa.To_text() + "e"
             + std::to_string(value.Get_decimal().exponent) + " (decimal)";
    }

    std::string Exact(std::string_view input, const Precision& precision = DEFAULT) {
        Session session(SEED);
        return Exact(session, input, precision);
    }

    std::string Marked_error(Session& session, std::string_view input, const Precision& precision = DEFAULT) {
        try {
            session.Calculate(input, precision);
        } catch (const lang::Language_error& e) {
            return lang::Mark_in_input(input, e.Get_span(), e.what());
        }
        return "(no error)";
    }

    std::string Marked_error(std::string_view input, const Precision& precision = DEFAULT) {
        Session session(SEED);
        return Marked_error(session, input, precision);
    }

    // "position+length: reason | ..."
    std::string Losses(std::string_view input, const Precision& precision) {
        Session session(SEED);
        std::string text;
        for (const dLanguage::Loss& loss : session.Calculate(input, precision).losses) {
            text += std::format("{}{}+{}: {}", text.empty() ? "" : " | ", loss.span.position, loss.span.length, loss.reason);
        }
        return text;
    }

    // The digits as the user would see them with D digits, without "=", "≈" or "…".
    // "…" only says whether digits were cut, and that depends on how many digits the value holds.
    std::string Shown(std::string_view input, const Precision& precision, int digits) {
        Session session(SEED);
        dNumber::Output_settings output;
        output.output_digits = digits;
        std::string text = num::To_text(session.Calculate(input, precision).value.Get_number(), output, precision);
        if (const auto at = text.find(num::ELLIPSIS); at != std::string::npos) {
            text.erase(at, num::ELLIPSIS.size());
        }
        return text;
    }

    std::int64_t Floor_divide(std::int64_t a, std::int64_t b) { // b > 0
        return a >= 0 ? a / b : -((-a + b - 1) / b);
    }

    void Test_abs_and_rounding() {
        Check_text("Abs", Result("Abs(-3)"), "= 3");
        Check_text("Abs of 0", Result("Abs(0)"), "= 0");
        Check_text("Abs of a fraction", Exact("Abs(-7/2)"), "7/2");
        Check_text("Any case", Result("aBs(-2.5)"), "= 2.5");

        const std::vector<std::pair<std::string, std::string>> cases = {
            {"Round(2.5)", "3"}, {"Round(-2.5)", "-3"}, {"Round(2.4999)", "2"}, {"Round(-0.5)", "-1"}, {"Round(0.49)", "0"},
            {"Round(0.05)", "0"}, {"Round(-0.05)", "0"}, {"Round(7/2)", "4"}, {"Round(-7/2)", "-4"}, {"Round(5/3)", "2"},
            {"Floor(2.5)", "2"}, {"Floor(-2.5)", "-3"}, {"Floor(7)", "7"}, {"Floor(-1/3)", "-1"}, {"Floor(-0.01)", "-1"},
            {"Floor(0.99)", "0"}, {"Ceil(2.1)", "3"}, {"Ceil(-2.1)", "-2"}, {"Ceil(1/3)", "1"}, {"Ceil(0.01)", "1"},
            {"Ceil(-0.01)", "0"}, {"Ceil(-7)", "-7"},
            // Decimals far from 1, which are never written out as fractions
            {"Floor(1e-5000)", "0"}, {"Floor(-1e-5000)", "-1"}, {"Ceil(1e-5000)", "1"}, {"Ceil(-1e-5000)", "0"},
            {"Round(1e-5000)", "0"}, {"Round(-1e-5000)", "0"},
            {"Round(3.14159, 2)", "157/50"}, {"Round(1234.5, -2)", "1200"}, {"Round(-1.005, 2)", "-101/100"},
            {"Round(2/3, 3)", "667/1000"}, {"Round(1/3, 0)", "0"}, {"Round(5, 3)", "5"}, {"Round(-2.5, 0)", "-3"},
        };
        for (const auto& [input, expected] : cases) {
            Check_text(input, Exact(input), expected);
        }
        Check_text("Floor(1e5000) stays", Result("Floor(1e5000)"), "= 1e+5000");
        Check_text("Round of a tiny number with many digits", Result("Round(1.5e-5000, 5000)"), "= 2e-5000");
        // A rounded decimal with digits after the point: 2^70 / 3^40 = 97.1067…
        Check_text("Floor of a decimal", Exact("Floor(2^70 / 3^40)", SMALL), "~97");
        Check_text("Ceil of a decimal", Exact("Ceil(2^70 / 3^40)", SMALL), "~98");
        Check_text("Round of a decimal", Exact("Round(2^70 / 3^40)", SMALL), "~97");
        // Not exact in, not exact out: Floor(0.999…) could really be 1
        Check("Rounded input", Result("Floor(2^100/3)", SMALL).starts_with(APPROX));
        Check("Rounded tiny input", Result("Floor(1/3^100)", SMALL) == APPROX + "0");
        Check_text("Digits not whole", Marked_error("Round(1, 1.5)"),
                   "Round(1, 1.5)\n         ^^^ Round needs a whole number from -1000000 to 1000000 here");
    }

    void Test_min_max() {
        Check_text("Min", Result("Min(3, 1, 2)"), "= 1");
        Check_text("Max", Result("Max(-1, -1/2)"), "= -0.5");
        Check_text("Max of close values", Exact("Max(1/3, 0.3333)"), "1/3");
        Check_text("Equal values", Exact("Min(2, 2.0, 4/2)"), "2");
        Check_text("Many", Result("Max(1, 2, 3, 4, 5, 6, 7, 8, 9, 10)"), "= 10");
        Check("Rounded argument", Result("Max(1, 2^100)", SMALL).starts_with(APPROX));
        Check("Rounded argument not chosen", Result("Min(1, 2^100)", SMALL) == APPROX + "1");
        Check_text("One argument", Marked_error("Min(5)"), "Min(5)\n^^^^^^ Min needs at least 2 arguments, or one list");
    }

    void Test_gcd_lcm() {
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"Gcd(48, 18)", "6"}, {"Gcd(-4, 6)", "2"}, {"Gcd(0, 0)", "0"}, {"Gcd(0, -5)", "5"}, {"Gcd(12, 18, 27)", "3"},
            {"Lcm(4, 6)", "12"}, {"Lcm(-4, 6)", "12"}, {"Lcm(0, 5)", "0"}, {"Lcm(2, 3, 4)", "12"}, {"Lcm(1, 1)", "1"},
            {"Gcd(2^100, 2^50 * 3)", "1125899906842624"}, {"Gcd(1e30, 1e20)", "100000000000000000000"},
            {"Lcm(2^40, 3^20)", "3833759992447475122176"},
        };
        for (const auto& [input, expected] : cases) {
            Check_text(input, Exact(input), expected);
        }
        Check_text("Not whole", Marked_error("Gcd(2.5, 5)"), "Gcd(2.5, 5)\n    ^^^ Gcd needs a whole number here");
        Check_text("Second not whole", Marked_error("Lcm(4, 1/3)"), "Lcm(4, 1/3)\n       ^^^ Lcm needs a whole number here");
        Check_text("Too big to write out", Marked_error("Gcd(1e1000000, 5)"),
                   "Gcd(1e1000000, 5)\n    ^^^^^^^^^ This number is too big for Gcd");
        // A big Lcm has more than N + G digits
        Check("Rounded Lcm", Result("Lcm(2^100, 3^100)", SMALL).starts_with(APPROX));
        Check_text("Lcm loss", Losses("Lcm(2^30, 3^19)", SMALL), "0+15: The exact result has more than 15 (N + G) digits, so it was rounded");
    }

    void Test_factorial() {
        Check_text("0!", Exact("Fac(0)"), "1");
        Check_text("1!", Exact("Fac(1)"), "1");
        Check_text("5!", Exact("Fac(5)"), "120");
        Check_text("25!", Exact("Fac(25)"), "15511210043330985984000000");
        Check_text("Whole decimal", Exact("Fac(5.0)"), "120");
        Check_text("1000!", Result("Fac(1000)"), APPROX + "4.023872601" + num::ELLIPSIS + "e+2567");
        Check_text("1000! is marked", Losses("1 + Fac(1000)", DEFAULT),
                   "4+9: The exact result has more than 120 (N + G) digits, so it was rounded");
        Check_text("Negative", Marked_error("Fac(-1)"), "Fac(-1)\n    ^^ Fac needs a whole number from 0 to 10000000 here");
        Check_text("Not whole", Marked_error("Fac(2.5)"), "Fac(2.5)\n    ^^^ Fac needs a whole number from 0 to 10000000 here");
        Check_text("Too big", Marked_error("Fac(10000001)"), "Fac(10000001)\n    ^^^^^^^^ Fac needs a whole number from 0 to 10000000 here");
        Check_text("Huge", Marked_error("Fac(1e100)"), "Fac(1e100)\n    ^^^^^ Fac needs a whole number from 0 to 10000000 here");
        Check_text("No arguments", Marked_error("Fac()"), "Fac()\n^^^^^ Fac needs 1 argument");
        Check_text("Two arguments", Marked_error("1 + fac(1, 2)"), "1 + fac(1, 2)\n    ^^^^^^^^^ Fac needs 1 argument");
    }

    // A long product with rounding in every step must still have N correct digits: compare with the exact
    // value, calculated with enough digits to stay a fraction
    void Test_loops_keep_their_digits() {
        const Precision exact{3000, 600};
        const Precision small{20, 0}; // Only 5 guard digits
        Check_text("Fac(1000)", Shown("Fac(1000)", small, 20), Shown("Fac(1000)", exact, 20));
        Check_text("Choose(1000, 500)", Shown("Choose(1000, 500)", small, 20), Shown("Choose(1000, 500)", exact, 20));
        Check_text("Perm(1000, 400)", Shown("Perm(1000, 400)", small, 20), Shown("Perm(1000, 400)", exact, 20));
        Check_text("Sum of 1/i", Shown("Sum(k=1, 1000, 1/k)", small, 20), Shown("Sum(k=1, 1000, 1/k)", exact, 20));
        Check_text("Prod of (1+1/i^2)", Shown("Prod(k=1, 300, 1 + 1/k^2)", small, 20), Shown("Prod(k=1, 300, 1 + 1/k^2)", exact, 20));
    }

    void Test_choose_perm() {
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"Choose(5, 2)", "10"}, {"Choose(5, 0)", "1"}, {"Choose(5, 5)", "1"}, {"Choose(5, 6)", "0"}, {"Choose(0, 0)", "1"},
            {"Choose(100, 50)", "100891344545564193334812497256"}, {"Choose(10^20, 2)", "4999999999999999999950000000000000000000"},
            {"Choose(10^20, 10^20 - 1)", "100000000000000000000"},
            {"Perm(5, 2)", "20"}, {"Perm(5, 0)", "1"}, {"Perm(5, 6)", "0"}, {"Perm(10, 10)", "3628800"}, {"Perm(0, 0)", "1"},
        };
        for (const auto& [input, expected] : cases) {
            Check_text(input, Exact(input), expected);
        }
        Check_text("Negative n", Marked_error("Choose(-1, 2)"), "Choose(-1, 2)\n       ^^ Choose needs n >= 0");
        Check_text("Negative k", Marked_error("Perm(5, -1)"), "Perm(5, -1)\n        ^^ Perm needs k >= 0");
        Check_text("Not whole", Marked_error("Choose(5, 1/2)"), "Choose(5, 1/2)\n          ^^^ Choose needs a whole number here");
        Check_text("Too many steps", Marked_error("Choose(10^9, 5 * 10^8)"),
                   "Choose(10^9, 5 * 10^8)\n             ^^^^^^^^ Choose is only calculated up to k = 10000000 for now");
        Check_text("Wrong count", Marked_error("Choose(5)"), "Choose(5)\n^^^^^^^^^ Choose needs 2 arguments");
    }

    void Test_nthprime() {
        const std::vector<std::pair<int, std::string>> cases = {
            {1, "2"}, {2, "3"}, {3, "5"}, {4, "7"}, {5, "11"}, {6, "13"}, {7, "17"}, {100, "541"}, {1000, "7919"},
            {10000, "104729"}, {1000000, "15485863"},
        };
        for (const auto& [n, expected] : cases) {
            Check_text(std::format("Nthprime({})", n), Exact(std::format("Nthprime({})", n)), expected);
        }
        Check_text("Zero", Marked_error("Nthprime(0)"), "Nthprime(0)\n         ^ Nthprime needs a whole number from 1 to 10000000 here");
        Check_text("Too big", Marked_error("Nthprime(10000001)").substr(0, 21), "Nthprime(10000001)\n  ");
    }

    void Test_random() {
        Session session(SEED);
        for (int i = 0; i < 200; i++) {
            const Number value = session.Calculate("RandomInt(10)", DEFAULT).value.Get_number();
            Check("RandomInt(10) is whole", value.Is_integer() && value.Is_exact());
            Check("RandomInt(10) in range", num::Compare(value, Number::From_int(0)) >= 0 && num::Compare(value, Number::From_int(10)) <= 0);
            const Number between = session.Calculate("RandomInt(-3, 3)", DEFAULT).value.Get_number();
            Check("RandomInt(-3, 3) in range", num::Compare(between, Number::From_int(-3)) >= 0 && num::Compare(between, Number::From_int(3)) <= 0);
            const Number fraction = session.Calculate("Random()", SMALL).value.Get_number();
            Check("Random() is exact", fraction.Is_exact() && fraction.Is_fraction());
            Check("Random() in range", fraction.Sign() >= 0 && num::Compare(fraction, Number::From_int(1)) < 0);
            // Every digit is random, but there are only N of them
            Check("Random() has N digits", num::Divide(BigInt::Power_of_ten(10), fraction.Get_fraction().denominator).remainder.Is_zero());
        }
        Check_text("One value", Result(session, "RandomInt(5, 5)"), "= 5");
        Check_text("Zero", Result(session, "RandomInt(0)"), "= 0");
        Check("Big", Exact(session, "RandomInt(10^30)").size() <= 31);
        Check_text("Wrong order", Marked_error(session, "RandomInt(3, 1)"), "RandomInt(3, 1)\n             ^ RandomInt(a, b) needs a <= b");
        Check_text("Negative", Marked_error(session, "RandomInt(-1)"), "RandomInt(-1)\n          ^^ RandomInt(n) needs n >= 0");
        Check_text("Arguments", Marked_error(session, "Random(1)"), "Random(1)\n^^^^^^^^^ Random needs no arguments");

        // The same seed gives the same numbers; a line with an error does not move the generator on
        Session first(SEED);
        Session second(SEED);
        const std::string a = Exact(first, "RandomInt(10^9)");
        Check_text("Error", Marked_error(second, "RandomInt(10^9) + 1/0").substr(0, 5), "Rando");
        Check_text("Same after the error", Exact(second, "RandomInt(10^9)"), a);
        Check("Moves on", Exact(first, "RandomInt(10^18)") != Exact(first, "RandomInt(10^18)"));

        // Both values of RandomInt(1) come about equally often
        int ones = 0;
        for (int i = 0; i < 4000; i++) {
            ones += session.Calculate("RandomInt(1)", DEFAULT).value.Get_number().Is_zero() ? 0 : 1;
        }
        Check(std::format("About half are 1: {}", ones), ones > 1800 && ones < 2200);
    }

    void Test_random_below(std::mt19937_64& random) {
        for (const std::string limit_text : {"1", "2", "9", "10", "11", "999999999", "1000000000", "1000000001",
                                             "1000000000000000007", "123456789012345678901234567890"}) {
            const BigInt limit = BigInt::From_text(limit_text);
            for (int i = 0; i < 200; i++) {
                const BigInt value = fn::Random_below(limit, random);
                Check("Below " + limit_text, !value.Is_negative() && value < limit);
            }
        }
        // All 10 digits appear for a limit of 10 (the top limb is not cut wrongly)
        std::array<int, 10> counts{};
        for (int i = 0; i < 2000; i++) {
            counts[static_cast<std::size_t>(fn::Random_below(BigInt(10), random).To_int64())]++;
        }
        for (const int count : counts) {
            Check(std::format("Digit count {}", count), count > 120 && count < 290);
        }
        Check_error("Zero limit", "positive", [&] { fn::Random_below(BigInt(0), random); });
    }

    void Test_if() {
        Check_text("True", Result("If(1, 2, 3)"), "= 2");
        Check_text("False", Result("If(0, 2, 3)"), "= 3");
        Check_text("Any number is true", Result("If(-0.5, 2, 3)"), "= 2");
        Check_text("With a comparison", Result("If(2 > 3, 10, 20)"), "= 20");
        Check_text("Other branch is not calculated", Result("If(0, 1/0, 5)"), "= 5");
        Check_text("Other branch is not calculated 2", Result("If(1, 5, 1/0)"), "= 5");
        Check_text("Like a safe division", Result("x = 0"), "= 0");
        Session session(SEED);
        Result(session, "x = 0");
        Check_text("Safe division", Result(session, "If(x == 0, 0, 1/x)"), "= 0");
        Check_text("Error in the branch", Marked_error("If(1, 1/0, 5)"), "If(1, 1/0, 5)\n      ^^^ Division by zero");
        Check("Rounded condition", Result("If(2^100 > 0, 1, 2)", SMALL) == APPROX + "1");
        Check_text("Wrong count", Marked_error("If(1, 2)"), "If(1, 2)\n^^^^^^^^ If needs 3 arguments");
    }

    void Test_sum_prod() {
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"Sum(k=1, 5, k^2)", "55"}, {"Prod(k=1, 5, k)", "120"}, {"Sum(k=1, 0, k)", "0"}, {"Prod(k=5, 1, k)", "1"},
            {"Sum(k=-2, 2, k)", "0"}, {"Sum(k=1, 1, 7)", "7"}, {"Sum(k=1, 3, Sum(j=1, k, j))", "10"},
            {"Sum(k=1, 3, Sum(k=1, k, k))", "10"}, // The inner i hides the outer one
            {"Sum(k=1, 100, 1/k)", "14466636279520351160221518043104131447711/2788815009188499086581352357412492142272"},
            {"SUM(k=1, 10, k)", "55"}, {"Prod(k=1, 3, Sum(j=1, k, 1))", "6"}, {"Sum(k=10^20, 10^20 + 2, k)", "300000000000000000003"},
            {"Sum(k=2*1, 6/2, k)", "5"},
        };
        for (const auto& [input, expected] : cases) {
            Check_text(input, Exact(input), expected);
        }

        Session session(SEED);
        Result(session, "x = 100");
        Check_text("Loop variable hides x", Result(session, "Sum(x=1, 3, x)"), "= 6");
        Check_text("x is still 100", Result(session, "x"), "= 100");
        Check_text("i is gone", Marked_error(session, "Sum(k=1, 3, k) + k"), "Sum(k=1, 3, k) + k\n                 ^ \"k\" is not defined");
        Check_text("Assignment in the loop", Result(session, "Sum(k=1, 3, y = k)"), "= 6");
        Check_text("Last assignment stays", Result(session, "y"), "= 3");

        Check_text("Not whole", Marked_error("Sum(k=1.5, 3, k)"), "Sum(k=1.5, 3, k)\n      ^^^ Sum needs whole numbers as limits");
        Check_text("End not whole", Marked_error("Prod(k=1, 1/2, k)"), "Prod(k=1, 1/2, k)\n          ^^^ Prod needs whole numbers as limits");
        Check_text("No i=", Marked_error("Sum(1, 3, k)"), "Sum(1, 3, k)\n    ^ Write the first argument like k=1: Sum(k=a, b, f)");
        Check_text("Too many steps", Marked_error("Sum(k=1, 10^10, k)"),
                   "Sum(k=1, 10^10, k)\n^^^^^^^^^^^^^^^^^^ Sum can do at most 1000000000 steps");
        Check_text("Huge decimal limit", Marked_error("Sum(k=1, 1e500, k)"),
                   "Sum(k=1, 1e500, k)\n         ^^^^^ Sum can do at most 1000000000 steps");
        Check_text("ans", Marked_error("Sum(ans=1, 2, ans)"), "Sum(ans=1, 2, ans)\n    ^^^^^ ans can not be the loop variable");
        Check_text("Error inside", Marked_error("Sum(k=-1, 1, 1/k)"), "Sum(k=-1, 1, 1/k)\n             ^^^ Division by zero");
        Check_text("Wrong count", Marked_error("Sum(k=1, 2)"), "Sum(k=1, 2)\n^^^^^^^^^^^ Sum needs a list, or 3 arguments: Sum(k=a, b, f)");

        // Each term is exact, but the sum gets too long: the Sum itself is marked, once
        Check_text("Sum is marked", Losses("Sum(k=1, 1000, 1/k)", SMALL),
                   "0+19: The exact result has more than 15 (N + G) digits, so it was rounded");
        // A rounded term is marked where it is rounded, not at the Sum
        Check_text("Term is marked", Losses("Sum(k=1, 3, Fac(30))", SMALL),
                   "12+7: The exact result has more than 18 (N + G) digits, so it was rounded");
    }

    void Test_names_and_errors() {
        Check_text("Name without call", Marked_error("Fac + 1"), "Fac + 1\n^^^ Fac is a function, write Fac(n)");
        Check_text("Name in any case", Marked_error("2 * sum"), "2 * sum\n    ^^^ Sum is a function, write Sum(list), Sum(k=a, b, f)");
        Check_text("Unknown", Marked_error("sinus(2)"), "sinus(2)\n^^^^^ There is no function \"sinus\"");
        Session session(SEED);
        Check_text("A user variable hides a built-in name", Result(session, "fac = 3"), "= 3");
        Check_text("The variable", Result(session, "fac + 1"), "= 4");
        Check_text("Call of the variable", Marked_error(session, "fac(2)"), "fac(2)\n^^^ \"fac\" is a variable, not a function");
        Check_text("Other case is still the function", Result(session, "Fac(3)"), "= 6");
        Check_text("Error in an argument", Marked_error("Max(1, 2/0)"), "Max(1, 2/0)\n       ^^^ Division by zero");

        // Every built-in has a usage and a description for /func, and a sensible argument count
        for (const fn::Builtin& builtin : fn::Get_builtins()) {
            Check(std::string(builtin.name) + " usage", builtin.usage.starts_with(builtin.name));
            Check(std::string(builtin.name) + " description", !builtin.description.empty());
            Check(std::string(builtin.name) + " found", fn::Find_builtin(builtin.name) == &builtin);
            const bool needs_function = builtin.kind == fn::Builtin_kind::NORMAL || builtin.kind == fn::Builtin_kind::REDUCE;
            Check(std::string(builtin.name) + " function", needs_function == (builtin.function != nullptr));
            const bool needs_list_function = builtin.kind == fn::Builtin_kind::LIST_RESULT || builtin.kind == fn::Builtin_kind::NUMBER_TO_LIST;
            Check(std::string(builtin.name) + " list function", needs_list_function == (builtin.list_function != nullptr));
            Check(std::string(builtin.name) + " values function",
                  (builtin.kind == fn::Builtin_kind::VALUES) == (lang::Find_list_function(builtin.name) != nullptr));
        }
        Check("Unknown name", fn::Find_builtin("Sinus") == nullptr);
    }

    void Test_cancel_in_functions() {
        std::atomic<bool> cancel = true;
        std::mt19937_64 random;
        fn::Call_context context{DEFAULT, random, &cancel};
        Check_error("Fac", "Cancelled", [&] { fn::Fac({Number::From_int(100)}, context); });
        Check_error("Nthprime", "Cancelled", [&] { fn::Nthprime({Number::From_int(100000)}, context); });
        Check_error("Choose", "Cancelled", [&] { fn::Choose({Number::From_int(100), Number::From_int(50)}, context); });
        Check_error("Sum", "Cancelled", [&] {
            lang::Calculate_line("Sum(k=1, 10, k)", lang::Variables{}, DEFAULT, random, &cancel);
        });
    }

    // ---- Random tests against plain C++ ----

    void Test_random_rounding(std::mt19937_64& random) {
        for (int i = 0; i < 300; i++) {
            const std::int64_t p = Random_int(random, -1000, 1000);
            const std::int64_t q = Random_int(random, 1, 40);
            const std::string x = std::format("({}/{})", p, q);
            const std::int64_t floor = Floor_divide(p, q);
            const std::int64_t ceil = -Floor_divide(-p, q);
            const std::int64_t round = p >= 0 ? Floor_divide(2 * p + q, 2 * q) : -Floor_divide(-2 * p + q, 2 * q);
            Check_text("Floor" + x, Exact("Floor" + x), std::to_string(floor));
            Check_text("Ceil" + x, Exact("Ceil" + x), std::to_string(ceil));
            Check_text("Round" + x, Exact("Round" + x), std::to_string(round));
            // The same as a decimal with digits after the point
            const std::string decimal = std::format("({}.{:03})", p, Random_int(random, 1, 999));
            const std::int64_t decimal_floor = decimal[1] == '-' ? p - 1 : p;
            Check_text("Floor" + decimal, Exact("Floor" + decimal), std::to_string(decimal_floor));
        }
    }

    void Test_random_integers(std::mt19937_64& random) {
        for (int i = 0; i < 300; i++) {
            const std::int64_t a = Random_int(random, -100000, 100000);
            const std::int64_t b = Random_int(random, -100000, 100000);
            const std::int64_t c = Random_int(random, 1, 1000);
            Check_text(std::format("Gcd({}, {})", a, b), Exact(std::format("Gcd({}, {})", a, b)), std::to_string(std::gcd(a, b)));
            Check_text(std::format("Lcm({}, {})", a, b), Exact(std::format("Lcm({}, {})", a, b)), std::to_string(std::lcm(a, b)));
            Check_text(std::format("Gcd({}, {}, {})", a, b, c), Exact(std::format("Gcd({}, {}, {})", a, b, c)),
                       std::to_string(std::gcd(std::gcd(a, b), c)));
            Check_text(std::format("Min({}, {})", a, b), Exact(std::format("Min({}, {})", a, b)), std::to_string(std::min(a, b)));
            Check_text(std::format("Max({}, {}, {})", a, b, c), Exact(std::format("Max({}, {}, {})", a, b, c)),
                       std::to_string(std::max({a, b, c})));
        }
    }

    void Test_random_combinatorics(std::mt19937_64& random) {
        // Pascal's triangle up to 80 rows, exactly
        std::vector<std::vector<BigInt>> pascal(81);
        for (std::size_t n = 0; n < pascal.size(); n++) {
            pascal[n].assign(n + 1, BigInt(1));
            for (std::size_t k = 1; k < n; k++) {
                pascal[n][k] = pascal[n - 1][k - 1] + pascal[n - 1][k];
            }
        }
        for (int i = 0; i < 200; i++) {
            const auto n = static_cast<std::size_t>(Random_int(random, 0, 80));
            const auto k = static_cast<std::size_t>(Random_int(random, 0, 85));
            const std::string expected = k > n ? "0" : pascal[n][k].To_text();
            Check_text(std::format("Choose({}, {})", n, k), Exact(std::format("Choose({}, {})", n, k)), expected);
            // Perm(n, k) = Choose(n, k) * k!
            BigInt factorial(1);
            for (std::size_t j = 2; j <= k; j++) {
                factorial *= BigInt(static_cast<std::int64_t>(j));
            }
            const std::string perm = k > n ? "0" : (pascal[n][k] * factorial).To_text();
            Check_text(std::format("Perm({}, {})", n, k), Exact(std::format("Perm({}, {})", n, k)), perm);
            if (k <= n) {
                Check_text(std::format("Fac({})", k), Exact(std::format("Fac({})", k)), factorial.To_text());
            }
        }
    }

    void Test_random_primes(std::mt19937_64& random) {
        std::vector<std::int64_t> primes;
        for (std::int64_t candidate = 2; primes.size() < 3000; candidate++) {
            bool prime = true;
            for (const std::int64_t p : primes) {
                if (p * p > candidate) {
                    break;
                }
                if (candidate % p == 0) {
                    prime = false;
                    break;
                }
            }
            if (prime) {
                primes.push_back(candidate);
            }
        }
        for (int i = 0; i < 100; i++) {
            const auto n = static_cast<std::size_t>(Random_int(random, 1, 3000));
            Check_text(std::format("Nthprime({})", n), Exact(std::format("Nthprime({})", n)), std::to_string(primes[n - 1]));
        }
    }

    void Test_random_sums(std::mt19937_64& random) {
        for (int i = 0; i < 50; i++) {
            const std::int64_t a = Random_int(random, -50, 50);
            const std::int64_t b = Random_int(random, -50, 200);
            std::int64_t sum = 0;
            std::int64_t square_sum = 0;
            for (std::int64_t j = a; j <= b; j++) {
                sum += j;
                square_sum += j * j;
            }
            Check_text(std::format("Sum i from {} to {}", a, b), Exact(std::format("Sum(k={}, {}, k)", a, b)), std::to_string(sum));
            Check_text(std::format("Sum i^2 from {} to {}", a, b), Exact(std::format("Sum(k={}, {}, k^2)", a, b)), std::to_string(square_sum));
            const double expected = std::pow(1.5, static_cast<double>(std::max<std::int64_t>(0, std::min<std::int64_t>(b, 60) - a + 1)));
            const std::string input = std::format("Prod(k={}, {}, 1.5)", a, std::min<std::int64_t>(b, 60));
            Session session(SEED);
            Check_near(input, session.Calculate(input, DEFAULT).value.Get_number().To_double(), expected);
        }
    }
}

std::vector<Test> Get_functions_tests() {
    return {
        Make_test("Functions: Abs and rounding", Test_abs_and_rounding),
        Make_test("Functions: Min and Max", Test_min_max),
        Make_test("Functions: Gcd and Lcm", Test_gcd_lcm),
        Make_test("Functions: Fac", Test_factorial),
        Make_test("Functions: loops keep their digits", Test_loops_keep_their_digits),
        Make_test("Functions: Choose and Perm", Test_choose_perm),
        Make_test("Functions: Nthprime", Test_nthprime),
        Make_test("Functions: random numbers", Test_random),
        Make_test("Functions: If", Test_if),
        Make_test("Functions: Sum and Prod", Test_sum_prod),
        Make_test("Functions: names and errors", Test_names_and_errors),
        Make_test("Functions: cancel", Test_cancel_in_functions),
        Make_random_test("Functions: random limits for random numbers", Test_random_below),
        Make_random_test("Functions: random rounding", Test_random_rounding),
        Make_random_test("Functions: random Gcd, Lcm, Min, Max", Test_random_integers),
        Make_random_test("Functions: random Choose, Perm, Fac", Test_random_combinatorics),
        Make_random_test("Functions: random Nthprime", Test_random_primes),
        Make_random_test("Functions: random Sum and Prod", Test_random_sums),
    };
}
