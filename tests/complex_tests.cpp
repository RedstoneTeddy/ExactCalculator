#include "test_tools.hpp"

#include <array>
#include <complex>
#include <format>
#include <string>
#include <vector>

#include "calculation_tools.hpp"

// Tests for complex numbers: 4i, printing, the math, the complex versions of the functions, their branch cuts,
// the "Complex results" setting and the errors. Exact digits are checked with identities like Exp(Ln(z)) = z,
// the cuts against values from Python's cmath, and random numbers against std::complex<double>.

using namespace calculation_tests;

// "Library-private" functions
namespace {
    Precision Complex_mode(Precision precision = DEFAULT) {
        precision.complex_results = true;
        return precision;
    }

    num::Complex Complex_value(std::string_view input, const Precision& precision) {
        Session session(SEED);
        return session.Calculate(input, precision).value.Get_complex();
    }

    std::complex<double> To_double(const num::Complex& value) {
        return {value.Get_real().To_double(), value.Get_imaginary().To_double()};
    }

    // left and right agree to at least this many digits (relative to the size of right)
    void Check_same(const std::string& left, const std::string& right, int digits = 110, const Precision& precision = Complex_mode()) {
        const double difference = Value(std::format("Abs(({}) - ({})) / Abs({})", left, right, right), precision).To_double();
        if (!(difference < std::pow(10.0, -digits))) {
            throw std::runtime_error(std::format("{} and {} differ by {:.3g} (relative)", left, right, difference));
        }
    }

    void Check_near_complex(const std::string& what, std::complex<double> actual, std::complex<double> expected, double error = 1e-12) {
        const double allowed = error * std::max(std::abs(expected), 1e-300);
        if (!(std::abs(actual - expected) <= allowed)) {
            throw std::runtime_error(std::format("{} is {:.17g} + {:.17g}i, expected {:.17g} + {:.17g}i", what, actual.real(),
                                                 actual.imag(), expected.real(), expected.imag()));
        }
    }

    void Test_literals_and_text() {
        Check_text("4i", Result("4i"), "= 4i");
        Check_text("i", Result("i"), "= i");
        Check_text("-i", Result("-i"), "= -i");
        Check_text("3 + 4i", Result("3 + 4i"), "= 3 + 4i");
        Check_text("3 - 4i", Result("3 - 4i"), "= 3 - 4i");
        Check_text("i * i", Result("i * i"), "= -1");
        Check_text("i^2 is real again", Result("i^2 + 1"), "= 0");
        Check_text("Decimal", Result("0.5i"), "= 0.5i");
        Check_text("Fraction", Result("1/3 + i/2"), "= 0.3333333333\xE2\x80\xA6 + 0.5i (1/3 + i/2)");
        Check_text("Write * before a name", Marked_error("2ix"), "2ix\n^^^ Write * between a number and a name");
        Check_text("Names are not i", Result("ii = 5"), "= 5");
        Check_text("A list", Result("[i, 1 + i, 2]"), "= [i, 1 + i, 2]");
        // The input text of a complex value can be read again
        Session session(SEED);
        const lang::Value value = session.Calculate("1/3 - 3i/4", DEFAULT).value;
        const std::string input = lang::Value_to_input_text(value, DEFAULT, 1000).value_or("(too long)");
        Check_text("Input text", input, "1/3 - 3i/4");
        Check_text("Read again", Result(input), "= 0.3333333333\xE2\x80\xA6 - 0.75i (1/3 - 3i/4)");
    }

    void Test_arithmetic() {
        Check_text("(1 + i)^2", Result("(1 + i)^2"), "= 2i");
        Check_text("(1 + 2i)(3 - i)", Result("(1 + 2i) * (3 - i)"), "= 5 + 5i");
        Check_text("Divide", Result("(1 + 2i) / (3 - 4i)"), "= -0.2 + 0.4i");
        Check_text("1 / i", Result("1 / i"), "= -i");
        Check_text("i^-1", Result("i^-1"), "= -i");
        Check_text("i^4", Result("i^4"), "= 1");
        Check_text("i^1001", Result("i^1001"), "= i");
        Check_text("Zero", Result("(2 + 3i) - (2 + 3i)"), "= 0");
        Check_text("Equal", Result("(1 + i)^2 == 2i"), "= 1");
        Check_text("Not equal", Result("i != -i"), "= 1");
        Check_text("And", Result("i & 1"), "= 1");
        Check_text("Not", Result("!i"), "= 0");
        Check_text("Atan(i)", Marked_error("Atan(i)"), "Atan(i)\n     ^ Atan is not defined at i and -i");
        Check_text("Division by zero", Marked_error("i / 0"), "i / 0\n^^^^^ Division by zero");
        Check_text("Sum", Result("Sum(k=0, 3, i^k)"), "= 0");
        Check_text("Sum of a list", Result("Sum([1, i, 2i])"), "= 1 + 3i");
        Check_text("Variable", Result("z = 3 - 4i"), "= 3 - 4i");
        Check_text("Function", Result("Abs(Sqrt(i))"), "= 1"); // Sqrt(i) is Sqrt(2)/2 + Sqrt(2)/2*i, exactly
        Check_text("Rounded function", Result("Abs(Sqrt(1 + 2i))").substr(0, APPROX.size()), APPROX);
    }

    void Test_functions() {
        Check_text("Re", Result("Re(3 - 4i)"), "= 3");
        Check_text("Im", Result("Im(3 - 4i)"), "= -4");
        Check_text("Im of real", Result("Im(7)"), "= 0");
        Check_text("Conj", Result("Conj(3 - 4i)"), "= 3 + 4i");
        Check_text("Abs", Result("Abs(3 - 4i)"), "= 5");
        Check_text("Sign", Result("Sign(3 + 4i)"), "= 0.6 + 0.8i");
        Check_text("Arg of real", Result("Arg(-1)"), "= 3.141592654\xE2\x80\xA6 (Pi)");
        Check_same("Arg(i)", "Pi / 2");
        Check_same("Arg(-1 - i)", "-3 * Pi / 4");
        Check_text("Sqrt is exact", Result("Sqrt(3 + 4i)"), "= 2 + i");
        Check_text("Sqrt of -i", Result("Sqrt(-2i)"), "= 1 - i");
        Check_same("Exp(Pi * i)", "-1");
        Check_same("Exp(1 + i)", "Exp(1) * (Cos(1) + i * Sin(1))");
        Check_same("Ln(i)", "Pi / 2 * i");
        Check_same("Ln(-1 + 0i) + 0", "Pi * i");
        Check_same("Log(10, 10i)", "1 + Pi / (2 * Ln(10)) * i");
        Check_same("Root(3, 8i)", "Sqrt(3) + i");
        Check_text("Odd root of a real number stays real", Result("Root(3, -8)", Complex_mode()), "= -2");
        Check_same("Cbrt(8i)", "Sqrt(3) + i");
        Check_same("i^i", "Exp(-Pi / 2)");
        Check_same("2^i", "Cos(Ln(2)) + i * Sin(Ln(2))");
        // Identities with every digit
        const std::array<std::string, 4> values = {"3 + 4i", "-0.7 + 0.2i", "1/3 - 5i", "-2 - 1e-3i"};
        for (const std::string& z : values) {
            Check_same(std::format("Exp(Ln({}))", z), z);
            Check_same(std::format("Sqrt({})^2", z), z);
            Check_same(std::format("Sin({0})^2 + Cos({0})^2", z), "1");
            Check_same(std::format("Cosh({0})^2 - Sinh({0})^2", z), "1");
            Check_same(std::format("Tan({0}) * Cos({0})", z), std::format("Sin({})", z));
            Check_same(std::format("Sin(Asin({}))", z), z);
            Check_same(std::format("Cos(Acos({}))", z), z);
            Check_same(std::format("Tan(Atan({}))", z), z);
            Check_same(std::format("Sinh(Asinh({}))", z), z);
            Check_same(std::format("Cosh(Acosh({}))", z), z);
            Check_same(std::format("Tanh(Atanh({}))", z), z);
            Check_same(std::format("Sec({0}) * Cos({0})", z), "1");
        }
    }

    // The real numbers outside of the domain: values from Python's cmath, like cmath.asin(2)
    void Test_branch_cuts() {
        const Precision complex = Complex_mode();
        const auto check = [&](const std::string& input, std::complex<double> expected) {
            Check_near_complex(input, To_double(Complex_value(input, complex)), expected);
        };
        check("Sqrt(-4)", {0, 2});
        check("Ln(-1)", {0, 3.141592653589793});
        check("Ln(-2)", {0.6931471805599453, 3.141592653589793});
        check("Log(10, -100)", {2, 1.3643763538418414});
        check("Acosh(-2)", {1.3169578969248166, 3.141592653589793});
        check("Acosh(0.5)", {0, 1.0471975511965979});
        check("Acos(2)", {0, 1.3169578969248166}); // DLMF: Acos = Pi/2 - Asin (cmath gives -1.3169…i here)
        check("Asin(-2)", {-1.5707963267948966, 1.3169578969248166});
        check("Atanh(2)", {0.5493061443340549, 1.5707963267948966});
        check("Atanh(-2)", {-0.5493061443340549, 1.5707963267948966});
        check("(-8)^(1/3)", {1, 1.7320508075688772});
        check("(-1)^0.5", {0, 1});
        check("Root(4, -16)", {1.4142135623730951, 1.4142135623730951});
        check("Asinh(2i)", {1.3169578969248166, 1.5707963267948966});
        check("Asinh(-2i)", {-1.3169578969248166, -1.5707963267948966});
        check("Atan(2i)", {1.5707963267948966, 0.5493061443340549});
        check("Atan(-2i)", {1.5707963267948966, -0.5493061443340549});
        check("Atan(i/2)", {0, 0.5493061443340549});
        // Exact where the real result was exact
        Check_text("Sqrt(-4) is exact", Result("Sqrt(-4)", complex), "= 2i");
        Check_text("Sqrt(-1/4)", Result("Sqrt(-1/4)", complex), "= 0.5i");
        Check_text("Inside the domain nothing changes", Result("Sqrt(4) + Ln(1) + Acos(1)", complex), "= 2");
        Check_text("Lists", Result("Sqrt([-4, 4])", complex), "= [2i, 2]");
    }

    // With "Complex results" off, a real number that would have a complex result gives an error that names the
    // setting. Only then: Ln(0) or Atanh(1) have no complex result either, so their errors stay as they were.
    void Test_hint_to_the_setting() {
        const std::string hint = std::string(lang::COMPLEX_RESULTS_HINT);
        const std::vector<std::pair<std::string, std::string>> with_hint = {
            {"Sqrt(-4)", "Sqrt(-4)\n     ^^ Sqrt of a negative number has no real result"},
            {"Root(4, -16)", "Root(4, -16)\n        ^^^ Root(n, x) of a negative x needs an odd n"},
            {"(-4)^0.5", "(-4)^0.5\n^^^^^^^^ A negative number to this power has no real result"},
            {"Ln(-1)", "Ln(-1)\n   ^^ Ln needs a number > 0"},
            {"Log(2, -8)", "Log(2, -8)\n       ^^ Log needs a number > 0"},
            {"Log(-2, 8)", "Log(-2, 8)\n    ^^ Log needs a base > 0 that is not 1"},
            {"Asin(2)", "Asin(2)\n     ^ Asin needs a number from -1 to 1"},
            {"Acos(-2)", "Acos(-2)\n     ^^ Acos needs a number from -1 to 1"},
            {"Acosh(0)", "Acosh(0)\n      ^ Acosh needs a number >= 1"},
            {"Atanh(2)", "Atanh(2)\n      ^ Atanh needs a number between -1 and 1 (without -1 and 1)"},
            {"Sqrt([4, -4])", "Sqrt([4, -4])\n     ^^^^^^^ Sqrt of a negative number has no real result"},
        };
        for (const auto& [input, error] : with_hint) {
            Check_text(input, Marked_error(input), error + hint);
            Check("Works with the setting: " + input, !Result(input, Complex_mode()).starts_with("("));
        }
        const std::vector<std::pair<std::string, std::string>> without_hint = {
            {"Ln(0)", "Ln(0)\n   ^ Ln needs a number > 0"},
            {"Atanh(1)", "Atanh(1)\n      ^ Atanh needs a number between -1 and 1 (without -1 and 1)"},
            {"Log(1, 5)", "Log(1, 5)\n    ^ Log needs a base > 0 that is not 1"},
            {"0^-1", "0^-1\n^^^^ Division by zero (0 to a negative power)"},
        };
        for (const auto& [input, error] : without_hint) {
            Check_text(input, Marked_error(input), error);
        }
    }

    void Test_errors() {
        Check_text("Less", Marked_error("i < 1"), "i < 1\n^^^^^ Complex numbers can not be compared with < (only with == and !=)");
        Check_text("Greater equal", Marked_error("1 >= i"), "1 >= i\n^^^^^^ Complex numbers can not be compared with >= (only with == and !=)");
        Check_text("Floor", Marked_error("Floor(1 + i)"), "Floor(1 + i)\n      ^^^^^ Floor needs real numbers, not complex numbers");
        Check_text("Modulo", Marked_error("i % 2"), "i % 2\n^^^^^ % needs real numbers, not complex numbers");
        Check_text("Max", Marked_error("Max(1, i)"), "Max(1, i)\n       ^ Max needs real numbers, not complex numbers");
        Check_text("Assign", Marked_error("i = 2"), "i = 2\n^ " + std::string(lang::RESERVED_NAME_MESSAGE));
        Check_text("Integral", Marked_error("Integral(x=0, 1, i * x)"),
                   "Integral(x=0, 1, i * x)\n                 ^^^^^ Integral needs f to be a real number, not a complex number");
        Check_text("Sum limits", Marked_error("Sum(k=1, i, k)"), "Sum(k=1, i, k)\n         ^ Expected a real number here, not a complex number");
    }

    // /why marks where a complex result was rounded, with the same words as for real numbers
    void Test_why() {
        const std::string digits = "120 (N + G) digits";
        Check_text("Exact", Losses("(1 + i)^2 + Sqrt(3 + 4i)"), "");
        Check_text("Function", Losses("1 + Sqrt(1 + 2i)"), "4+12: Sqrt of this number is not a fraction, so it was rounded to " + digits);
        Check_text("Power", Losses("1 + (1 + i)^(1/3)"), "4+13: This power is not a fraction, so it was rounded to " + digits);
        Check_text("Power with the setting", Losses("(-8)^(1/3)", Complex_mode()),
                   "0+10: This power is not a fraction, so it was rounded to " + digits);
    }

    // Random numbers against std::complex<double>, away from the branch cuts (the imaginary part is at least 0.1)
    void Test_random(std::mt19937_64& random) {
        using C = std::complex<double>;
        struct Function {
            const char* name;
            C (*reference)(C);
        };
        const std::array<Function, 15> functions = {{
            {"Sqrt", [](C z) { return std::sqrt(z); }}, {"Exp", [](C z) { return std::exp(z); }},
            {"Ln", [](C z) { return std::log(z); }}, {"Sin", [](C z) { return std::sin(z); }},
            {"Cos", [](C z) { return std::cos(z); }}, {"Tan", [](C z) { return std::tan(z); }},
            {"Sinh", [](C z) { return std::sinh(z); }}, {"Cosh", [](C z) { return std::cosh(z); }},
            {"Tanh", [](C z) { return std::tanh(z); }}, {"Asin", [](C z) { return std::asin(z); }},
            {"Acos", [](C z) { return std::acos(z); }}, {"Atan", [](C z) { return std::atan(z); }},
            {"Asinh", [](C z) { return std::asinh(z); }}, {"Acosh", [](C z) { return std::acosh(z); }},
            {"Atanh", [](C z) { return std::atanh(z); }},
        }};
        const Precision precision = Complex_mode(SMALL);
        for (int round = 0; round < 200; round++) {
            const auto [real_text, real_size] = Random_number(random, 6, -6, -5);
            const auto [imaginary_text, imaginary_size] = Random_number(random, 6, -5, -5);
            const bool negative_real = Random_int(random, 0, 1) == 0;
            const bool negative_imaginary = Random_int(random, 0, 1) == 0;
            const std::string z = std::format("({}{} {} ({} + 0.1) * i)", negative_real ? "-" : "", real_text,
                                              negative_imaginary ? "-" : "+", imaginary_text);
            const C value{negative_real ? -real_size : real_size, (negative_imaginary ? -1 : 1) * (imaginary_size + 0.1)};
            const Function& function = functions[static_cast<std::size_t>(Random_int(random, 0, functions.size() - 1))];
            const std::string input = std::format("{}({})", function.name, z);
            Check_near_complex(input, To_double(Complex_value(input, precision)), function.reference(value), 1e-11);
            // A power with a complex exponent
            const std::string power = std::format("{0}^({0})", z);
            Check_near_complex(power, To_double(Complex_value(power, precision)), std::pow(value, value), 1e-11);
        }
    }
}

std::vector<Test> Get_complex_tests() {
    return {
        Make_test("Complex: 4i and the text", Test_literals_and_text),
        Make_test("Complex: + - * / ^", Test_arithmetic),
        Make_test("Complex: functions", Test_functions),
        Make_test("Complex: real numbers outside the domain", Test_branch_cuts),
        Make_test("Complex: errors", Test_errors),
        Make_test("Complex: the hint to the setting", Test_hint_to_the_setting),
        Make_test("Complex: /why", Test_why),
        Make_random_test("Complex: random against std::complex", Test_random),
    };
}
