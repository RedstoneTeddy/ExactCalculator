#include "test_tools.hpp"

#include <atomic>
#include <cmath>
#include <format>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

#include "../functions/real_math.hpp"
#include "../number/series.hpp"
#include "calculation_tools.hpp"

// Tests for ^, Sqrt, Root, Exp, Ln and Log (functions/power_functions and functions/real_math)

using namespace calculation_tests;
using dNumber::Precision;
using lang::Session;
using num::BigInt;
using num::Decimal;
using num::Number;

// "Library-private" functions
namespace {
    void Test_integer_root() {
        // Powers of 2 were wrong once: a rounded log10(2) made 8 look smaller than 2^3
        for (std::int64_t base = 2; base <= 40; base++) {
            for (std::uint64_t n = 2; n <= 70; n++) {
                const BigInt power = num::Power(BigInt(base), n);
                const std::string what = std::format("Root {} of {}^{}", n, base, n);
                Check_text(what, num::Integer_root(power, n).To_text(), std::to_string(base));
                Check_text(what + " - 1", num::Integer_root(power - BigInt(1), n).To_text(), std::to_string(base - 1));
                Check_text(what + " + 1", num::Integer_root(power + BigInt(1), n).To_text(), std::to_string(base));
            }
        }
        const BigInt big = BigInt::From_text("10000000000000000000000000000000000000007");
        for (std::uint64_t n : {2, 3, 7, 30}) {
            const BigInt power = num::Power(big, n);
            Check_text(std::format("Root {} of a big power", n), num::Integer_root(power, n).To_text(), big.To_text());
            Check_text(std::format("Root {} just below", n), num::Integer_root(power - BigInt(1), n).To_text(), (big - BigInt(1)).To_text());
        }
        Check_text("Zero", num::Integer_root(BigInt(0), 5).To_text(), "0");
        Check_text("One", num::Integer_root(BigInt(1), 5).To_text(), "1");
        Check_text("n = 1", num::Integer_root(BigInt(12345), 1).To_text(), "12345");
        Check_text("Huge n", num::Integer_root(BigInt(1000), 1'000'000'000'000).To_text(), "1");
    }

    void Test_known_digits() {
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"Sqrt(2)", "1.4142135623730950488016887242096980785696718753769480731766797379907324784621070388503875343276415727"},
            {"Exp(1)", "2.7182818284590452353602874713526624977572470936999595749669676277240766303535475945713821785251664274"},
            {"Ln(2)", "0.69314718055994530941723212145817656807550013436025525412068000949339362196969471560586332699641868754"},
            {"Ln(10)", "2.30258509299404568401799145468436420760110148862877297603332790096757260967735248023599720508959829834"},
            {"Root(3, 2)", "1.25992104989487316476721060727822835057025146470150798008197511215529967651395948372939656243625509415"},
            {"2^0.5", "1.4142135623730950488016887242096980785696718753769480731766797379907324784621070388503875343276415727"},
            {"Exp(Ln(2) / 2)", "1.4142135623730950488016887242096980785696718753769480731766797379907324784621070388503875343276415727"},
        };
        for (const auto& [input, digits] : cases) {
            // The 100th shown digit is rounded, so compare the first 98
            const std::string shown = Digits(input, DEFAULT, 100);
            const std::size_t compare = digits.size() - 3;
            Check_text(input, shown.substr(0, compare), digits.substr(0, compare));
        }
        // The same digits with few working digits
        Check_text("Sqrt(2) with N = 20", Digits("Sqrt(2)", SMALL, 20), "1.4142135623730950488");
        Check_text("Exp(1) with N = 20", Digits("Exp(1)", SMALL, 20), "2.7182818284590452354");
    }

    void Test_exact_results() {
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"Sqrt(9/4)", "3/2"}, {"Sqrt(0)", "0"}, {"Sqrt(1)", "1"}, {"Sqrt(2^200)", "1267650600228229401496703205376"},
            {"Root(3, 8)", "2"}, {"Root(3, -27)", "-3"}, {"Root(-2, 4)", "1/2"}, {"Root(1, 7)", "7"}, {"Root(1/2, 3)", "9"},
            {"Root(100, 2^100)", "2"}, {"Root(3, 10^60)", "100000000000000000000"},
            {"8^(2/3)", "4"}, {"(-8)^(1/3)", "-2"}, {"(-8)^(2/3)", "4"}, {"(-32)^(3/5)", "-8"}, {"16^0.75", "8"},
            {"8^(-2/3)", "1/4"}, {"(4/9)^(3/2)", "8/27"}, {"0^(1/2)", "0"}, {"1^(1/3)", "1"}, {"2^(2/2)", "2"},
            {"Sqrt(4e-300)", "2e-150 (decimal)"}, {"(1e-300)^(1/3)", "1e-100 (decimal)"},
            {"Log(2, 8)", "3"}, {"Log(4, 8)", "3/2"}, {"Log(8, 2)", "1/3"}, {"Log(10, 0.001)", "-3"}, {"Log(1/2, 8)", "-3"},
            {"Log(9, 1/27)", "-3/2"}, {"Log(7, 1)", "0"}, {"Log(16, 32)", "5/4"}, {"Log(2, 2^300)", "300"},
            {"Log(2/3, 9/4)", "-2"}, {"Ln(1)", "0"}, {"Exp(0)", "1"},
            // A rounded input gives a rounded result, even when the root fits
            {"Sqrt(4 + 0 * E)", "~2e0 (decimal)"},
            // Exact forms: the roots of fractions are kept as roots
            {"Sqrt(4 + 0 * Sqrt(2))", "2"}, {"Sqrt(2)", "Sqrt(2) (form)"}, {"Sqrt(8)", "2*Sqrt(2) (form)"},
            {"Sqrt(2)^2", "2"}, {"2^0.5", "Sqrt(2) (form)"}, {"Sqrt(1/2)", "Sqrt(2)/2 (form)"}, {"Root(3, 16)", "2*Cbrt(2) (form)"},
            {"Cbrt(-2)", "-Cbrt(2) (form)"}, {"Root(4, 4)", "Sqrt(2) (form)"}, {"Sqrt(Sqrt(2))", "Root(4, 2) (form)"},
            {"8^(1/6)", "Sqrt(2) (form)"}, {"2^(-3/2)", "Sqrt(2)/4 (form)"}, {"Sqrt(12)/Sqrt(3)", "2"},
        };
        for (const auto& [input, expected] : cases) {
            Check_text(input, Exact(input), expected);
        }
    }

    void Test_rounded_and_why() {
        Check("Sqrt(2) is exact", Result("Sqrt(2)").starts_with("= 1.414213562"));
        Check("Sqrt(Pi) is rounded", Result("Sqrt(Pi)").starts_with(APPROX));
        Check("Exp(1) is rounded", Result("Exp(1)").starts_with(APPROX));
        const std::string digits = "120 (N + G) digits";
        Check_text("Exact root", Losses("Sqrt(2)"), "");
        Check_text("Sqrt", Losses("Sqrt(Pi)"), "0+8: This square root is not a fraction, so it was rounded to " + digits);
        Check_text("Power", Losses("1 + Pi^0.5"), "4+6: This power is not a fraction, so it was rounded to " + digits);
        Check_text("Root", Losses("Root(3, E)"), "8+1: E is not a fraction, so it was rounded to " + digits);
        Check_text("Root of Pi", Losses("Root(3, Pi)"), "0+11: This root is not a fraction, so it was rounded to " + digits);
        Check_text("Exp", Losses("Exp(1)"), "0+6: Exp of a number other than 0 is not a fraction, so it was rounded to " + digits);
        Check_text("Ln", Losses("Ln(2)"), "0+5: Ln of a number other than 1 is not a fraction, so it was rounded to " + digits);
        Check_text("Log", Losses("Log(10, 2)"), "0+10: This logarithm is not a fraction, so it was rounded to " + digits);
        // Only where it was lost: the square of a rounded root is not marked again
        Check_text("Only the root", Losses("Sqrt(Pi)^2"), "0+8: This square root is not a fraction, so it was rounded to " + digits);
        // An exact root that is too long is rounded for the usual reason
        Check_text("Too long", Losses("Sqrt(4)^(1000/2)"),
                   "0+16: The exact result has more than 120 (N + G) digits, so it was rounded");
        Check_text("Exact", Losses("Sqrt(4) + Log(2, 8)"), "");
    }

    void Test_errors() {
        Check_text("Sqrt", Marked_error("Sqrt(-4)"), "Sqrt(-4)\n     ^^ Sqrt of a negative number has no real result" + COMPLEX_HINT);
        Check_text("Root even", Marked_error("Root(2, -4)"), "Root(2, -4)\n        ^^ Root(n, x) of a negative x needs an odd n" + COMPLEX_HINT);
        Check_text("Root 2/3", Marked_error("Root(2/3, -4)"), "Root(2/3, -4)\n          ^^ Root(n, x) of a negative x needs an odd n");
        Check_text("Root 0", Marked_error("Root(0, 5)"), "Root(0, 5)\n     ^ Root needs an n that is not 0");
        Check_text("Ln 0", Marked_error("Ln(0)"), "Ln(0)\n   ^ Ln needs a number > 0");
        Check_text("Ln negative", Marked_error("Ln(-1)"), "Ln(-1)\n   ^^ Ln needs a number > 0" + COMPLEX_HINT);
        Check_text("Log base 1", Marked_error("Log(1, 5)"), "Log(1, 5)\n    ^ Log needs a base > 0 that is not 1");
        Check_text("Log base 0", Marked_error("Log(0, 5)"), "Log(0, 5)\n    ^ Log needs a base > 0 that is not 1");
        Check_text("Log of 0", Marked_error("Log(2, 0)"), "Log(2, 0)\n       ^ Log needs a number > 0");
        Check_text("Count", Marked_error("Sqrt(1, 2)"), "Sqrt(1, 2)\n^^^^^^^^^^ Sqrt needs 1 argument");
        Check("Negative to 1/2", Marked_error("(-8)^(1/2)").contains("A negative number to this power has no real result"));
        Check("Negative to a decimal", Marked_error("(-2)^Sqrt(2)").contains("A negative number to this power has no real result"));
        Check("Zero to -1/2", Marked_error("0^(-1/2)").contains("Division by zero"));
        Check("Exp too big", Marked_error("Exp(10^19)").contains("The number is too big"));
        Check("Exp too small", Marked_error("Exp(-10^19)").contains("The number is too small"));
        Check("Power too big", Marked_error("10^(10^18 + 1/2)").contains("The number is too big"));
        Check("Power too small", Marked_error("10^(-10^18 - 1/2)").contains("The number is too small"));
        // A big result that still fits
        Check("Exp(10^6)", Result("Exp(10^6)", SMALL).ends_with("e+434294"));
    }

    void Test_close_to_one() {
        // Close to 1 the logarithm is close to 0; its digits must not get lost
        Check_near("Ln(1 + 10^-50)", Value("Ln(1 + 10^-50)", NEAR_ONE).To_double(), 1e-50, 1e-15);
        Check_near("Ln(1 - 10^-40)", Value("Ln(1 - 10^-40)", NEAR_ONE).To_double(), -1e-40, 1e-15);
        Check_text("Ln(1 + 10^-50) digits", Digits("Ln(1 + 10^-50)", NEAR_ONE, 60),
                   "9.99999999999999999999999999999999999999999999999995e-51");
        // 0.9999 is not exact as a double, so std::log(0.9999) is off in the 14th digit; log1p is exact here
        Check_near("Ln(0.9999)", Value("Ln(0.9999)", SMALL).To_double(), std::log1p(-1e-4), 1e-14);
        Check_near("Log(1 + 10^-30, 2)", Value("Log(1 + 10^-30, 2)", NEAR_ONE).To_double(), std::log(2.0) / 1e-30, 1e-14);
        Check_near("Log of a decimal close to 1", Value("Log(10, 1.0000000000001)", SMALL).To_double(),
                   1e-13 / std::log(10.0), 1e-12);
        // Exponents past the limits of Newton's method go through Exp and Ln
        Check_near("2^(1/100000)", Value("2^(1/100000)", SMALL).To_double(), std::pow(2.0, 1e-5), 1e-15);
        Check_near("2^(3000001/1000000)", Value("2^(3000001/1000000)", SMALL).To_double(), std::pow(2.0, 3.000001), 1e-14);
        Check_near("Root(7919, 2)", Value("Root(7919, 2)", SMALL).To_double(), std::pow(2.0, 1.0 / 7919), 1e-15);
        Check_near("Root(10^6, 10)", Value("Root(10^6, 10)", SMALL).To_double(), std::pow(10.0, 1e-6), 1e-15);
        // A huge whole exponent with a base close to 1 stays a normal number: (1 + 1/n)^n is about E
        Check_near("(1 + 10^-20)^(10^20)", Value("(1 + 10^-20)^(10^20)", SMALL).To_double(), std::exp(1.0), 1e-15);
        Check_near("(1 - 10^-30)^(-10^30)", Value("(1 - 10^-30)^(-10^30)", NEAR_ONE).To_double(), std::exp(1.0), 1e-15);
        Check_near("(1 + 10^-20)^(2 * 10^20 + 1)", Value("(1 + 10^-20)^(2 * 10^20 + 1)", SMALL).To_double(), std::exp(2.0), 1e-15);
        Check_near("(-1 - 10^-20)^(10^20 + 1)", Value("(-1 - 10^-20)^(10^20 + 1)", SMALL).To_double(), -std::exp(1.0), 1e-15);
        Check("Huge power is rounded", !Value("(1 + 10^-20)^(10^20)", SMALL).Is_exact());
        // Beyond 10^308 (the end of a double)
        Check_near("(1 + 10^-400)^(10^400)", Value("(1 + 10^-400)^(10^400)", Precision{420, 5}).To_double(), std::exp(1.0), 1e-15);
        Check("10^400 power too big", Marked_error("(1 + 10^-20)^(10^400)").contains("The number is too big"));
        // Far from 1 it is still too big or too small
        Check("2^(10^20)", Marked_error("2^(10^20)").contains("The number is too big"));
        Check("(1/2)^(10^20)", Marked_error("(1/2)^(10^20)").contains("The number is too small"));
    }

    void Test_cancel() {
        std::atomic<bool> stop = true;
        const Decimal two{BigInt(2), 0};
        Check_error("Root", "Cancelled", [&] { fn::Root_of_decimal(two, 3, 1000, &stop); });
        Check_error("Exp", "Cancelled", [&] { fn::Exp_of_decimal(two, 1000, &stop); });
        Check_error("Ln", "Cancelled", [&] { fn::Ln_of_decimal(Decimal{BigInt(3), 0}, 1000, &stop); });
        Check_error("Ln10", "Cancelled", [&] { fn::Ln10(1000, &stop); });
        Check_error("Bit method", "Cancelled", [&] {
            fn::Power_by_square_roots(two, num::Make_fraction(BigInt(1), BigInt(3)), 1000, &stop);
        });
    }

    void Test_random_against_double(std::mt19937_64& random) {
        for (int i = 0; i < 100; i++) {
            const auto [x, x_double] = Random_number(random, 12, -20, 8);
            const std::int64_t n = Random_int(random, 2, 12);
            Check_near("Sqrt(" + x + ")", Value("Sqrt(" + x + ")", SMALL).To_double(), std::sqrt(x_double), 1e-13);
            const std::string root = std::format("Root({}, {})", n, x);
            Check_near(root, Value(root, SMALL).To_double(), std::pow(x_double, 1.0 / static_cast<double>(n)), 1e-13);

            const std::int64_t p = Random_int(random, -50, 50);
            const std::int64_t q = Random_int(random, 1, 20);
            const double exponent = static_cast<double>(p) / static_cast<double>(q);
            const std::string power = std::format("({})^({}/{})", x, p, q);
            // A double rounds y * ln(x), and its error grows with the size of y * ln(x)
            const double size = std::max(1.0, std::fabs(exponent * std::log(x_double)));
            const double expected = std::pow(x_double, exponent);
            if (std::isnormal(expected)) { // Not beyond what a double can hold
                Check_near(power, Value(power, SMALL).To_double(), expected, 1e-13 * size);
            }

            const auto [t, t_double] = Random_number(random, 8, -10, -6); // Up to 100
            Check_near("Exp(" + t + ")", Value("Exp(" + t + ")", SMALL).To_double(), std::exp(t_double), 1e-13 * std::max(1.0, t_double));
            Check_near("Exp(-" + t + ")", Value("Exp(-" + t + ")", SMALL).To_double(), std::exp(-t_double), 1e-13 * std::max(1.0, t_double));
            if (std::fabs(std::log(x_double)) > 1e-3) {
                Check_near("Ln(" + x + ")", Value("Ln(" + x + ")", SMALL).To_double(), std::log(x_double), 1e-13);
                const std::string log = std::format("Log({}, {})", n, x);
                Check_near(log, Value(log, SMALL).To_double(), std::log(x_double) / std::log(static_cast<double>(n)), 1e-13);
            }
        }
    }

    // Rules that hold for every x, checked with 200 digits
    void Test_random_identities(std::mt19937_64& random) {
        const Precision precision{200, 20};
        for (int i = 0; i < 15; i++) {
            const auto [x, x_double] = Random_number(random, 30, -50, 0);
            const auto [a, a_double] = Random_number(random, 15, -15, -13); // From 0.1 to 100
            const std::int64_t base = Random_int(random, 2, 30);
            const std::vector<std::pair<std::string, std::string>> pairs = {
                {"Sqrt(x)^2", "x"}, {"Root(7, x)^7", "x"}, {"Exp(Ln(x))", "x"}, {"Ln(x^3)", "3 * Ln(x)"},
                {std::format("Log({}, x) * Ln({})", base, base), "Ln(x)"}, {"x^(1/3)", "Root(3, x)"},
                {"x^(5/7)", "Exp(5/7 * Ln(x))"}, {"Exp(a) * Exp(-a/3)", "Exp(2*a/3)"}, {"Ln(Exp(a))", "a"},
            };
            Session session(SEED);
            session.Calculate("x = " + x, precision);
            session.Calculate("a = " + a, precision);
            for (const auto& [left, right] : pairs) {
                const Decimal left_value = To_decimal(session.Calculate(left, precision).value.Get_number(), 230);
                const Decimal right_value = To_decimal(session.Calculate(right, precision).value.Get_number(), 230);
                const std::int64_t same = Same_digits(left_value, right_value);
                if (same < 197) {
                    throw std::runtime_error(std::format("{} and {} with x = {}, a = {}: only {} same digits", left, right, x, a, same));
                }
            }
        }
    }

    // The three ways to calculate x^(p/q) give the same digits, also the bit method of the old project
    void Test_random_three_methods(std::mt19937_64& random) {
        for (int i = 0; i < 25; i++) {
            const std::int64_t digits = i % 5 == 0 ? 150 : 50;
            const Decimal x = num::Make_decimal(BigInt::From_text(Random_number(random, 20, 0, 0).first.substr(0, 20)),
                                                Random_int(random, -40, 20), 20).value;
            const std::int64_t q = Random_int(random, 2, 40);
            const std::int64_t p = Random_int(random, 1, 3 * q);
            const num::Fraction exponent = num::Make_fraction(BigInt(p), BigInt(q));
            const Decimal by_root = fn::Power_by_root(x, p, static_cast<std::uint64_t>(q), digits + 3, nullptr);
            const Decimal by_exp_ln = fn::Power_by_exp_ln(x, num::Fraction_to_decimal(exponent, digits + 30).value, digits + 3, nullptr);
            const Decimal by_square_roots = fn::Power_by_square_roots(x, exponent, digits + 3, nullptr);
            const std::string what = std::format("({}e{})^({}/{}) with {} digits", x.mantissa.To_text(), x.exponent, p, q, digits);
            Check(what + ": root and Exp/Ln", Same_digits(by_root, by_exp_ln) >= digits);
            Check(what + ": root and square roots", Same_digits(by_root, by_square_roots) >= digits);
        }
    }

    // ((a/b)^q)^(p/q) = (a/b)^p and Log(c^i, c^j) = j/i, all exact
    void Test_random_exact(std::mt19937_64& random) {
        for (int i = 0; i < 100; i++) {
            const std::int64_t a = Random_int(random, 1, 1'000'000);
            const std::int64_t b = Random_int(random, 1, 1'000'000);
            const std::int64_t q = Random_int(random, 2, 7);
            const std::int64_t p = Random_int(random, -5, 5);
            const std::string root = std::format("(({}/{})^{})^({}/{})", a, b, q, p, q);
            Check_text(root, Exact(root), Exact(std::format("({}/{})^{}", a, b, p)));

            const std::int64_t c = Random_int(random, 2, 50);
            const std::int64_t first = Random_int(random, 1, 12);
            const std::int64_t second = Random_int(random, -12, 12);
            const std::int64_t divisor = std::gcd(first, second);
            const std::string expected = second / divisor == 0 ? "0"
                : (first / divisor == 1 ? std::to_string(second / divisor) : std::format("{}/{}", second / divisor, first / divisor));
            const std::string log = std::format("Log({}^{}, {}^{})", c, first, c, second);
            Check_text(log, Exact(log), expected);
        }
    }
}

std::vector<Test> Get_power_tests() {
    return {
        Make_test("Powers: whole roots", Test_integer_root),
        Make_test("Powers: known digits", Test_known_digits),
        Make_test("Powers: exact results", Test_exact_results),
        Make_test("Powers: rounded results and /why", Test_rounded_and_why),
        Make_test("Powers: errors", Test_errors),
        Make_test("Powers: close to 1 and big n", Test_close_to_one),
        Make_test("Powers: cancel", Test_cancel),
        Make_random_test("Powers: random against double", Test_random_against_double),
        Make_random_test("Powers: random identities with 200 digits", Test_random_identities),
        Make_random_test("Powers: random, the three methods agree", Test_random_three_methods),
        Make_random_test("Powers: random exact roots and logarithms", Test_random_exact),
    };
}
