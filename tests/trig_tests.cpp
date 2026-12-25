#include "test_tools.hpp"

#include <atomic>
#include <cmath>
#include <format>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "../functions/constants.hpp"
#include "../functions/decimal_tools.hpp"
#include "../functions/real_math.hpp"
#include "../functions/trig_math.hpp"
#include "calculation_tools.hpp"

// Tests for Sin, Cos, Tan, Asin, Acos, Atan and the constants Pi, E, G, C, U
// (functions/trig_functions, functions/trig_math and functions/constants)

using namespace calculation_tests;
using num::BigInt;
using num::Decimal;
using num::Number;

// "Library-private" functions
namespace {
    const std::string PI_100 = "3.14159265358979323846264338327950288419716939937510582097494459230781640628620899862803482534211706798";
    const std::string WHY_DIGITS = " is not a fraction, so it was rounded to 120 (N + G) digits";

    // The first digits of two inputs agree (calculated in the same way as the user would type them)
    void Check_same(const std::string& left, const std::string& right, const Precision& precision, std::int64_t at_least) {
        const std::int64_t digits = precision.Working_digits() + 10;
        const std::int64_t same = Same_digits(To_decimal(Value(left, precision), digits), To_decimal(Value(right, precision), digits));
        if (same < at_least) {
            throw std::runtime_error(std::format("{} and {}: only {} same digits, expected {}", left, right, same, at_least));
        }
    }

    void Test_known_digits() {
        // The 100th shown digit is rounded, so compare the first 98
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"Pi", PI_100}, {"pi", PI_100}, {"PI", PI_100}, {"4 * Atan(1)", PI_100}, {"2 * Asin(1)", PI_100},
            {"Acos(-1)", PI_100}, {"6 * Asin(1/2)", PI_100}, {"3 * Acos(1/2)", PI_100},
            {"E", "2.7182818284590452353602874713526624977572470936999595749669676277240766303535475945713821785251664274"},
        };
        for (const auto& [input, digits] : cases) {
            Check_text(input, Digits(input, DEFAULT, 100).substr(0, 98), digits.substr(0, 98));
        }
        Check_text("Sin(1)", Digits("Sin(1)", DEFAULT, 40), "0.8414709848078965066525023216302989996226");
        Check_text("Cos(1)", Digits("Cos(1)", DEFAULT, 40), "0.5403023058681397174009366074429766037323");
        Check_text("Pi with N = 20", Digits("Pi", SMALL, 20), "3.1415926535897932385");
        Check_text("Sin(1) with N = 20", Digits("Sin(1)", SMALL, 20), "0.84147098480789650665");
        Check_text("E with N = 20", Digits("E", SMALL, 20), "2.7182818284590452354");
        // Pi alone with many digits, against itself with fewer: every digit of the shorter one is right
        const Decimal long_pi = fn::Pi(2000, nullptr);
        for (std::int64_t digits : {1, 2, 5, 17, 50, 333, 1000, 1999}) {
            const Decimal pi = fn::Pi(digits, nullptr);
            Check(std::format("Pi with {} digits", digits), Same_digits(long_pi, pi) >= digits - 1);
        }
        Check("E is Exp(1)", Same_digits(fn::E(1500, nullptr), To_decimal(Value("Exp(1)", Precision{1480, 20}), 1500)) >= 1499);
        // The constants come from series summed by binary splitting; here they meet other ways to the same number
        const std::int64_t many = 1500;
        const Decimal half{num::BigInt(5), -1};
        const Decimal third = fn::Divide_d(fn::Whole(1), fn::Whole(3), many + 20);
        const Decimal quarter_pi = fn::Add_d(fn::Atan_of_decimal(half, many + 10, nullptr), fn::Atan_of_decimal(third, many + 10, nullptr), many + 10);
        Check("Pi is 4 * (Atan(1/2) + Atan(1/3))", Same_digits(fn::Pi(many, nullptr), fn::Multiply_d(quarter_pi, fn::Whole(4), many)) >= many - 1);
        const Decimal ln_2 = fn::Ln_of_decimal(fn::Whole(2), many + 10, nullptr); // By Newton's method with Exp
        Check("Ln2 is Ln(2) by Newton", Same_digits(fn::Ln2(many, nullptr), ln_2) >= many - 1);
        const Decimal ln_10 = fn::Add_d(fn::Ln_of_decimal(Decimal{num::BigInt(25), -1}, many + 10, nullptr),
                                        fn::Multiply_d(ln_2, fn::Whole(2), many + 10), many + 10); // ln(2.5) + 2 ln(2)
        Check("Ln10 is Ln(2.5) + 2 Ln(2)", Same_digits(fn::Ln10(many, nullptr), ln_10) >= many - 1);
    }

    void Test_exact_results() {
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"Sin(0)", "0"}, {"Cos(0)", "1"}, {"Tan(0)", "0"}, {"Asin(0)", "0"}, {"Acos(1)", "0"}, {"Atan(0)", "0"},
            {"Sin(2 - 2)", "0"}, {"C", "299792458"}, {"C^2", "89875517873681764"},
            // A rounded 0 stays rounded
            {"Cos(0 * E)", "~1"}, {"Cos(0 * Pi)", "1"},
            // Exact values at multiples of Pi (exact forms)
            {"Sin(Pi)", "0"}, {"Cos(Pi)", "-1"}, {"Sin(Pi/6)", "1/2"}, {"Cos(Pi/3)", "1/2"}, {"Tan(Pi/4)", "1"},
            {"Sin(Pi/4)", "Sqrt(2)/2 (form)"}, {"Cos(5*Pi/6)", "-Sqrt(3)/2 (form)"}, {"Tan(Pi/3)", "Sqrt(3) (form)"},
            {"Sin(-Pi/3)", "-Sqrt(3)/2 (form)"}, {"Cos(Pi/12)", "(Sqrt(2) + Sqrt(6))/4 (form)"}, {"Tan(Pi/12)", "2 - Sqrt(3) (form)"},
            {"Cos(Pi/5)", "(1 + Sqrt(5))/4 (form)"}, {"Sin(Pi/10)", "(Sqrt(5) - 1)/4 (form)"}, {"Cos(2*Pi/5)", "(Sqrt(5) - 1)/4 (form)"},
            {"Sin(1001*Pi/6)", "1/2"}, {"Cos(-7*Pi/4)", "Sqrt(2)/2 (form)"}, {"Sec(Pi/4)", "Sqrt(2) (form)"},
            {"Csc(Pi/6)", "2"}, {"Cot(Pi/6)", "Sqrt(3) (form)"}, {"Sin(10^30 * Pi)", "0"},
            {"Asin(1/2)", "Pi/6 (form)"}, {"Asin(-1)", "-Pi/2 (form)"}, {"Acos(-1)", "Pi (form)"}, {"Acos(0)", "Pi/2 (form)"},
            {"Acos(-Sqrt(3)/2)", "5*Pi/6 (form)"}, {"Asin((Sqrt(5) - 1)/4)", "Pi/10 (form)"}, {"Atan(1)", "Pi/4 (form)"},
            {"Atan(-Sqrt(3))", "-Pi/3 (form)"}, {"Atan(2 - Sqrt(3))", "Pi/12 (form)"}, {"Atan2(1, -1)", "3*Pi/4 (form)"},
            {"Atan2(-1, 0)", "-Pi/2 (form)"}, {"Atan2(-Sqrt(3), -1)", "-2*Pi/3 (form)"}, {"Rad(180)", "Pi (form)"},
            {"Deg(Pi/6)", "30"}, {"Rad(45)", "Pi/4 (form)"}, {"Deg(1)", "180/Pi (form)"},
        };
        for (const auto& [input, expected] : cases) {
            Check_text(input, Exact(input), expected);
        }
        Check_text("G", Exact("G"), "~66743e-15 (decimal)");
        Check_text("U", Exact("U"), "~166053906892e-38 (decimal)");
        Check_text("Pi is exact", Result("Pi"), "= 3.141592654\xE2\x80\xA6 (Pi)");
        Check("Sin(1) is rounded", Result("Sin(1)").starts_with(APPROX));
        Check("Sin(Pi/5) is rounded (a root in a root)", Result("Sin(Pi/5)").starts_with(APPROX));
        Check("Sin(Pi/7) is rounded", Result("Sin(Pi/7)").starts_with(APPROX));
        Check("Sin(Pi^2) is rounded", Result("Sin(Pi^2)").starts_with(APPROX));
        Check_text("Cos(Pi)", Result("Cos(Pi)"), "= -1");
        Check_text("Sin(Pi/6)", Result("Sin(Pi/6)"), "= 0.5");
        Check_text("Tan(Pi/4)", Result("Tan(Pi/4)"), "= 1");
        Check_same("Sin(Pi/7)", "Sin(Pi/7 + 2*Pi)", DEFAULT, 118);
    }

    void Test_rounded_and_why() {
        Check_text("Pi", Losses("Pi"), "");
        Check_text("E", Losses("2 * E"), "4+1: E" + WHY_DIGITS);
        Check_text("G", Losses("2 * G"), "4+1: G is a measured constant (not exact)");
        Check_text("U", Losses("U"), "0+1: U is a measured constant (not exact)");
        Check_text("C", Losses("C * 2"), "");
        Check_text("Sin", Losses("Sin(1)"), "0+6: Sin of a number other than 0" + WHY_DIGITS);
        Check_text("Cos", Losses("Cos(1)"), "0+6: Cos of a number other than 0" + WHY_DIGITS);
        Check_text("Tan", Losses("Tan(1)"), "0+6: Tan of a number other than 0" + WHY_DIGITS);
        Check_text("Asin", Losses("Asin(1/3)"), "0+9: Asin of a number other than 0" + WHY_DIGITS);
        Check_text("Acos", Losses("Acos(1/3)"), "0+9: Acos of a number other than 1" + WHY_DIGITS);
        Check_text("Atan", Losses("Atan(2)"), "0+7: Atan of a number other than 0" + WHY_DIGITS);
        Check_text("Exact angles", Losses("Asin(1) + Acos(0) + Atan(1) + Sin(Pi/4)"), "");
        Check_text("Angle without a form", Losses("Sin(Pi/5)"),
                   "0+9: Sin of this number can not be written with fractions, roots and Pi, so it was rounded to 120 (N + G) digits");
        // Only where it was lost: Sin of the rounded E is not marked again
        Check_text("Only E", Losses("Sin(E)"), "4+1: E" + WHY_DIGITS);
        Check_text("Every place", Losses("E + E"), "0+1: E" + WHY_DIGITS + " | 4+1: E" + WHY_DIGITS);
        Check_text("No form", Losses("1/(1 + Pi)"), "0+10: The exact result can not be written with fractions, roots and Pi "
                                                    "(or it would be too long), so it was rounded to 120 (N + G) digits");
    }

    void Test_noise_rule() {
        // p is a rounded Pi (E/E is a rounded 1), so Sin(p) is only the rounding error of Pi: it becomes a rounded 0.
        // (Pi itself is exact: Sin(Pi) = 0, see Test_exact_results.)
        for (const std::string input : {"Sin(p)", "Sin(2*p)", "Sin(-p)", "Cos(p/2)", "Cos(3*p/2)", "Tan(p)",
                                        "Sin(1000*p)", "Sin(10^30 * p)"}) {
            Session session(SEED);
            session.Calculate("p = Pi * E / E", DEFAULT);
            const Number value = session.Calculate(input, DEFAULT).value.Get_number();
            Check(input + " is 0", value.Is_zero());
            Check(input + " is rounded", !value.Is_exact_value());
        }
        Check_text("Tan(Pi/2)", Marked_error("Tan(Pi/2)"), "Tan(Pi/2)\n    ^^^^ Tan is not defined here: Cos of this number is 0");
        Check("Tan(-5*Pi/2)", Marked_error("Tan(-5*Pi/2)").contains("Tan is not defined here"));
        Check("Cot(Pi)", Marked_error("Cot(Pi)").contains("Cot is not defined here: Sin of this number is 0"));
        // Not noise: a small result of a rounded x that is still bigger than |x| * 10^-N
        Check_near("Sin(Pi + 10^-50)", Value("Sin(Pi + 10^-50)").To_double(), -1e-50, 1e-12);
        Check_near("Sin(Sqrt(2) * 10^-60)", Value("Sin(Sqrt(2) * 10^-60)").To_double(), std::numbers::sqrt2 * 1e-60, 1e-12);
    }

    // An exact x close to a multiple of Pi/2: the first digits cancel out, the result still has all its digits
    void Test_close_to_multiples() {
        const Precision high{300, 20};
        for (const std::string x : {"355/113", "103993/33102", "-1146408/364913", "2^-100 + 7/1", "884279719003555/281474976710656"}) {
            // With 300 digits as a check: every digit of the result must be right, not only the first few
            const Decimal expected = To_decimal(Value("Sin(" + x + ")", high), 130);
            const Decimal actual = To_decimal(Value("Sin(" + x + ")"), 130);
            Check(std::format("Sin({}): same digits", x), Same_digits(expected, actual) >= 118);
            const Decimal expected_cos = To_decimal(Value("Cos(" + x + ")", high), 130);
            Check(std::format("Cos({}): same digits", x), Same_digits(expected_cos, To_decimal(Value("Cos(" + x + ")"), 130)) >= 118);
        }
        // sin(355/113) = -sin(355/113 - pi), and 355/113 - pi is about 2.7e-7
        Check_near("Sin(355/113)", Value("Sin(355/113)").To_double(), -2.6676418906241915e-07, 1e-12);
        // Big x: Pi needs as many more digits as x has before the point
        for (const std::string x : {"10^50", "-10^50 - 1/3", "2^300", "123456789/1000 * 10^80"}) {
            const Decimal low = To_decimal(Value("Sin(" + x + ")"), 130);
            const Decimal high_value = To_decimal(Value("Sin(" + x + ")", Precision{200, 20}), 130);
            Check(std::format("Sin({})", x), Same_digits(low, high_value) >= 118);
        }
        Check_near("Sin(10^22)", Value("Sin(10^22)").To_double(), -0.8522008497671888, 1e-14);
        // Acos close to 1 is close to 0: acos(1 - d) is about sqrt(2d), and x needs the digits of d
        Check_near("Acos(1 - 10^-50)", Value("Acos(1 - 10^-50)").To_double(), std::sqrt(2e-50), 1e-14);
        Check_near("Acos(-1 + 10^-50)", Value("Pi - Acos(-1 + 10^-50)").To_double(), std::sqrt(2e-50), 1e-14);
        Check_same("Asin(1 - 10^-50)", "Pi/2 - Acos(1 - 10^-50)", DEFAULT, 118);
    }

    void Test_errors() {
        Check_text("Asin", Marked_error("Asin(2)"), "Asin(2)\n     ^ Asin needs a number from -1 to 1" + COMPLEX_HINT);
        Check_text("Acos", Marked_error("Acos(-3/2)"), "Acos(-3/2)\n     ^^^^ Acos needs a number from -1 to 1" + COMPLEX_HINT);
        // 1 + 10^-100 still fits into 120 digits (1 + 10^-200 would already be rounded to 1)
        Check("Asin just above 1", Marked_error("Asin(1 + 10^-100)").contains("Asin needs a number from -1 to 1"));
        Check("Acos just below -1", Marked_error("Acos(-1 - 10^-100)").contains("Acos needs a number from -1 to 1"));
        Check_text("Too big", Marked_error("Sin(10^100000)"), "Sin(10^100000)\n    ^^^^^^^^^ This number is too big for Sin");
        Check("Cos too big", Marked_error("Cos(-1e100001)").contains("This number is too big"));
        Check_text("Pi(2)", Marked_error("Pi(2)"), "Pi(2)\n^^ Pi is a constant, not a function");
        Check_text("pi(2)", Marked_error("pi(2)"), "pi(2)\n^^ Pi is a constant, not a function");
        Check_text("Count", Marked_error("Sin(1, 2)"), "Sin(1, 2)\n^^^^^^^^^ Sin needs 1 argument");
        Check_text("Sin alone", Marked_error("Sin + 1"), "Sin + 1\n^^^ Sin is a function, write Sin(x)");
        // Only Pi works in any case: e, g, c and u stay free for variables
        for (const std::string name : {"e", "g", "c", "u", "Gg", "pI2"}) {
            Check_text(name, Marked_error(name), name + "\n" + std::string(name.size(), '^') + " \"" + name + "\" is not defined");
        }
        Check_text("ASIN of 1 is fine", Marked_error("ASIN(1)"), "(no error)");
    }

    void Test_constants() {
        Check("Find Pi", fn::Find_constant("pi") == fn::Find_constant("Pi") && fn::Find_constant("Pi") != nullptr);
        Check("Find E", fn::Find_constant("E") != nullptr && fn::Find_constant("e") == nullptr);
        for (const fn::Constant& constant : fn::Get_constants()) {
            Check(std::string(constant.name) + " found", fn::Find_constant(constant.name) == &constant);
            Check(std::string(constant.name) + " has a description", !constant.description.empty() && !constant.shown.empty());
        }
        // A variable hides a constant, and the constant is back when it is deleted
        Session session(SEED);
        session.Calculate("E = 5", DEFAULT);
        Check_text("E hidden", num::To_text(session.Calculate("E * 2", DEFAULT).value.Get_number().Get_fraction()), "10");
        session.Calculate("e = 3", DEFAULT);
        Check_text("e is a variable", num::To_text(session.Calculate("e + E", DEFAULT).value.Get_number().Get_fraction()), "8");
        session.Calculate("pi = 3", DEFAULT);
        Check_text("pi hides Pi", num::To_text(session.Calculate("pi", DEFAULT).value.Get_number().Get_fraction()), "3");
        Check("Pi is still there", !session.Calculate("Pi", DEFAULT).value.Get_number().Is_exact());
        // A constant inside a loop, also with the raised precision of loops
        Check_same("Sum(k=1, 50, Pi)", "50 * Pi", DEFAULT, 118);
        Check_same("Sum(k=1, 3, Sin(k * Pi / 7))", "Sin(Pi/7) + Sin(2*Pi/7) + Sin(3*Pi/7)", DEFAULT, 115);
        Check_near("G", Value("G").To_double(), 6.6743e-11, 1e-15);
        Check_near("U", Value("U").To_double(), 1.66053906892e-27, 1e-15);
        Check_near("Few digits", Value("G", Precision{3, 0}).To_double(), 6.67e-11, 1e-15);
    }

    void Test_cancel() {
        std::atomic<bool> stop = true;
        const Decimal two{BigInt(2), 0};
        Check_error("Pi", "Cancelled", [&] { fn::Pi(1000, &stop); });
        Check_error("E", "Cancelled", [&] { fn::E(1000, &stop); });
        Check_error("Sin", "Cancelled", [&] { fn::Sin_cos_of_decimal(two, 1000, &stop); });
        Check_error("Atan", "Cancelled", [&] { fn::Atan_of_decimal(two, 1000, &stop); });
        Check_error("Asin", "Cancelled", [&] { fn::Asin_of_decimal(Decimal{BigInt(1), -1}, 1000, &stop); });
    }

    void Test_random_against_double(std::mt19937_64& random) {
        for (int i = 0; i < 100; i++) {
            auto [x, x_double] = Random_number(random, 12, -22, -8); // Up to 10000
            if (Random_int(random, 0, 1) == 1) {
                x = "-" + x;
                x_double = -x_double;
            }
            // A double rounds x, so the error of its Sin grows with |x|
            const double size = std::max(1.0, std::fabs(x_double));
            const auto check = [&](const std::string& name, double expected) {
                const std::string input = name + "(" + x + ")";
                if (std::fabs(expected) > 1e-3) {
                    Check_near(input, Value(input, SMALL).To_double(), expected, 1e-13 * size / std::min(1.0, std::fabs(expected)));
                }
            };
            check("Sin", std::sin(x_double));
            check("Cos", std::cos(x_double));
            if (std::fabs(std::cos(x_double)) > 1e-3) {
                check("Tan", std::tan(x_double));
            }
            check("Atan", std::atan(x_double));

            const auto [a, a_double] = Random_number(random, 12, -12, -12); // From 0.1 to 1
            // Close to 1 the slope of Asin and Acos is 1 / sqrt(1 - a^2): the double rounding of a grows by that much
            // (Acos(0.999942411476) of std::acos was off in the 13th digit, the calculator was right)
            const double slope = 1.0 / std::sqrt(1.0 - a_double * a_double);
            for (const auto& [text, value] : {std::pair{a, a_double}, std::pair{"-" + a, -a_double}}) {
                const double asin = std::asin(value);
                const double acos = std::acos(value);
                Check_near("Asin(" + text + ")", Value("Asin(" + text + ")", SMALL).To_double(), asin, 1e-13 * slope / std::fabs(asin));
                Check_near("Acos(" + text + ")", Value("Acos(" + text + ")", SMALL).To_double(), acos,
                           1e-13 * slope / std::min(1.0, std::fabs(acos)));
            }
            const auto [tiny, tiny_double] = Random_number(random, 12, -60, -20); // Close to 0
            Check_near("Sin(" + tiny + ")", Value("Sin(" + tiny + ")", SMALL).To_double(), std::sin(tiny_double), 1e-14);
            Check_near("Tan(" + tiny + ")", Value("Tan(" + tiny + ")", SMALL).To_double(), std::tan(tiny_double), 1e-14);
            Check_near("Atan(" + tiny + ")", Value("Atan(" + tiny + ")", SMALL).To_double(), std::atan(tiny_double), 1e-14);
            Check_near("Asin(" + tiny + ")", Value("Asin(" + tiny + ")", SMALL).To_double(), std::asin(tiny_double), 1e-14);
        }
    }

    // Rules that hold for every x, checked with 200 digits
    void Test_random_identities(std::mt19937_64& random) {
        const Precision precision{200, 20};
        for (int i = 0; i < 10; i++) {
            const auto [x, x_double] = Random_number(random, 30, -30, -26); // Up to 10000
            const auto [a, a_double] = Random_number(random, 30, -30, -30); // From 0.1 to 1
            const std::vector<std::pair<std::string, std::string>> pairs = {
                {"Sin(x)^2 + Cos(x)^2", "1"}, {"Sin(2*x)", "2 * Sin(x) * Cos(x)"}, {"Tan(x)", "Sin(x) / Cos(x)"},
                {"Asin(Sin(a))", "a"}, {"Acos(Cos(a))", "a"}, {"Atan(Tan(a))", "a"}, {"Sin(Asin(a))", "a"},
                {"Cos(Acos(-a))", "-a"}, {"Tan(Atan(x))", "x"}, {"Asin(a) + Acos(a)", "Pi / 2"},
                {"Atan(x) + Atan(1/x)", "Pi / 2"}, {"Sin(a + 2*Pi)", "Sin(a)"}, {"Cos(Pi/2 - a)", "Sin(a)"},
                {"Atan(a/3) + Atan(1/7)", "Atan((7*a + 3) / (21 - a))"},
            };
            Session session(SEED);
            session.Calculate("x = " + x, precision);
            session.Calculate("a = " + a, precision);
            for (const auto& [left, right] : pairs) {
                const Decimal left_value = To_decimal(session.Calculate(left, precision).value.Get_number(), 230);
                const Decimal right_value = To_decimal(session.Calculate(right, precision).value.Get_number(), 230);
                const std::int64_t same = Same_digits(left_value, right_value);
                if (same < 195) {
                    throw std::runtime_error(std::format("{} and {} with x = {}, a = {}: only {} same digits", left, right, x, a, same));
                }
            }
        }
    }
}

std::vector<Test> Get_trig_tests() {
    return {
        Make_test("Trigonometry: known digits", Test_known_digits),
        Make_test("Trigonometry: exact results", Test_exact_results),
        Make_test("Trigonometry: rounded results and /why", Test_rounded_and_why),
        Make_test("Trigonometry: rounded x and the noise rule", Test_noise_rule),
        Make_test("Trigonometry: close to multiples of Pi/2", Test_close_to_multiples),
        Make_test("Trigonometry: errors", Test_errors),
        Make_test("Trigonometry: constants", Test_constants),
        Make_test("Trigonometry: cancel", Test_cancel),
        Make_random_test("Trigonometry: random against double", Test_random_against_double),
        Make_random_test("Trigonometry: random identities with 200 digits", Test_random_identities),
    };
}
