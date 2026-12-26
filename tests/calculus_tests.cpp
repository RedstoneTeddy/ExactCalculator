#include "test_tools.hpp"

#include <format>
#include <string>
#include <vector>

#include "calculation_tools.hpp"

// Tests for Derivative, Integral, Solve and Limit (language/calculus.hpp). The rounded results are checked against
// identities: Integral(x=0, 1, 4/(1+x^2)) = Pi, Solve(x=1, 2, x^2 - 2) = Sqrt(2), and so on.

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

    // |value| is below 10^-below
    void Check_tiny(const std::string& input, std::int64_t below) {
        const Number value = Value(input);
        if (!value.Is_zero() && num::Top_digit_position(To_decimal(value, 10)) >= -below) {
            throw std::runtime_error(input + " is not close enough to 0");
        }
    }

    // The result of the last line
    std::string Exact_after(const std::vector<std::string>& lines, const Precision& precision = DEFAULT) {
        Session session(SEED);
        Number last;
        for (const std::string& line : lines) {
            last = session.Calculate(line, precision).value.Get_number();
        }
        const std::string start = last.Is_exact() ? "" : "~";
        return start + (last.Is_fraction() ? num::To_text(last.Get_fraction()) : "(decimal)");
    }

    std::string Error_after(const std::vector<std::string>& lines) {
        Session session(SEED);
        for (std::size_t i = 0; i < lines.size(); i++) {
            try {
                session.Calculate(lines[i], DEFAULT);
            } catch (const lang::Language_error& e) {
                if (i + 1 == lines.size()) {
                    return lang::Mark_in_input(lines[i], e.Get_span(), e.what()) + (e.Get_detail().empty() ? "" : "\n" + e.Get_detail());
                }
                throw;
            }
        }
        return "(no error)";
    }

    void Test_derivative_exact() {
        Check_text("Power", Exact("Derivative(x=3, x^3)"), "27");
        Check_text("Polynomial", Exact("Derivative(x=2, 3*x^2 - 5*x + 7)"), "7");
        Check_text("Division", Exact("Derivative(x=2, 1/x)"), "-1/4");
        Check_text("Quotient", Exact("Derivative(x=1, (x + 1)/(x^2 + 1))"), "-1/2");
        Check_text("Constant", Exact("Derivative(x=5, 7)"), "0");
        Check_text("Other name", Exact("Derivative(t=1/2, t^2 + t)"), "2");
        Check_text("Sin at 0", Exact("Derivative(x=0, Sin(x))"), "1");
        // x^n at 0: the power rule n*x^(n-1) must not divide by 0 (x^0 is 1, x^1 is x)
        Check_text("x^0 at 0", Exact("Derivative(x=0, x^0)"), "0");
        Check_text("x^1 at 0", Exact("Derivative(x=0, x^1)"), "1");
        Check_text("x^2 at 0", Exact("Derivative(x=0, x^2)"), "0");
        Check_text("Polynomial with x^0 at 0", Exact("Derivative(x=0, 3*x^0 + 8*x^1 - x^2)"), "8");
        Check_text("Second derivative of x^1 at 0", Exact("Derivative(x=0, Derivative(x=x, x^1))"), "0");
        // The same with a variable as the power: only its value says it is 0 or 1
        Check_text("x^n, n = 0, at 0", Exact_after({"n = 0", "Derivative(x=0, x^n)"}), "0");
        Check_text("x^n, n = 1, at 0", Exact_after({"n = 1", "Derivative(x=0, x^n)"}), "1");
        Check_text("x^n, n = 3, at 2", Exact_after({"n = 3", "Derivative(x=2, x^n)"}), "12");
        Check_text("x^(n - 1), n = 1, at 0", Exact_after({"n = 1", "Derivative(x=0, x^(n - 1))"}), "0");
        Check_text("(2x)^n, n = 0", Exact_after({"n = 0", "Derivative(x=0, (2*x)^n)"}), "0");
        Check_text("Cos at 0", Exact("Derivative(x=0, Cos(x))"), "0");
        Check_text("Exp at 0", Exact("Derivative(x=0, Exp(2*x))"), "2");
        Check_text("Ln", Exact("Derivative(x=4, Ln(x))"), "1/4");
        Check_text("Sqrt", Exact("Derivative(x=4, Sqrt(x))"), "1/4");
        Check_text("Cbrt", Exact("Derivative(x=8, Cbrt(x))"), "1/12");
        Check_text("Root", Exact("Derivative(x=16, Root(4, x))"), "1/32");
        Check_text("Fraction power", Exact("Derivative(x=4, x^(3/2))"), "3");
        Check_text("Atan", Exact("Derivative(x=1, Atan(x))"), "1/2");
        Check_text("Atan2", Exact("Derivative(x=1, Atan2(x, 1))"), "1/2");
        Check_text("Asin at 0", Exact("Derivative(x=0, Asin(x))"), "1");
        Check_text("Sinh at 0", Exact("Derivative(x=0, Sinh(x))"), "1");
        Check_text("Tanh at 0", Exact("Derivative(x=0, Tanh(x))"), "1");
        Check_text("Atanh at 0", Exact("Derivative(x=0, Atanh(x))"), "1");
        Check_text("Asinh at 0", Exact("Derivative(x=0, Asinh(x))"), "1");
        Check_text("Hypot", Exact("Derivative(x=3, Hypot(x, 4))"), "3/5");
        Check_text("Abs", Exact("Derivative(x=-2, Abs(x))"), "-1");
        Check_text("Abs at 0", Exact("Derivative(x=0, Abs(x))"), "0");
        Check_text("Floor", Exact("Derivative(x=1/2, Floor(x) + x)"), "1");
        Check_text("Frac", Exact("Derivative(x=1/2, Frac(3*x))"), "3");
        Check_text("Max", Exact("Derivative(x=2, Max(x, 3))"), "0");
        Check_text("Max, other side", Exact("Derivative(x=4, Max(x, 3))"), "1");
        Check_text("Min of three", Exact("Derivative(x=2, Min(5, x^2, 9))"), "4");
        Check_text("If", Exact("Derivative(x=-1, If(x < 0, -x^3, x^2))"), "-3");
        Check_text("Modulo", Exact("Derivative(x=7/2, x % 2)"), "1");
        Check_text("Sum", Exact("Derivative(x=2, Sum(k=1, 3, x^k))"), "17");
        Check_text("Sum with x as loop variable", Exact("Derivative(x=2, x + Sum(x=1, 3, x))"), "1");
        Check_text("Second derivative", Exact("Derivative(x=1, Derivative(y=x, y^4))"), "12");
        Check_text("Mixed", Exact("Derivative(x=1, Derivative(y=2, x^2 * y^3))"), "24");
        Check_text("Integral with x as limit", Exact("Derivative(x=3, Integral(t=0, x, t^2))"), "9");
        Check_text("Integral with x inside", Exact("Derivative(x=2, Integral(t=0, 1, x*t))"), "1/2");
        Check_text("x^x", Exact("Derivative(x=1, x^x)"), "1");
        Check_text("A list", Result("Derivative(x=2, [x, x^2, 5])"), "= [1, 4, 0]");
        Check_text("Index", Exact("Derivative(x=2, [x, x^2][1])"), "4");
        Check_text("Dot", Exact("Derivative(x=1, Dot([x, 1], [x, x]))"), "3");
        Check_text("Norm", Exact("Derivative(x=3, Norm([x, 4]))"), "3/5");
        Check_text("Avg", Exact("Derivative(x=1, Avg(x, 3*x))"), "2");
        Check_same("Derivative(x=0, Deg(x))", "180 / Pi");
        Check_text("Point is a list", Result("Derivative(x=[1, 2], x^2)"), "= [2, 4]");
    }

    void Test_derivative_rounded() {
        Check_same("Derivative(x=1, Exp(x))", "E");
        Check_same("Derivative(x=2, x^x)", "4 * (1 + Ln(2))");
        Check_same("Derivative(x=1/2, Asin(x))", "2 / Sqrt(3)");
        Check_tiny("Derivative(x=1, Sin(x)^2 + Cos(x)^2)", 110);
        Check_same("Derivative(x=Pi/4, Tan(x))", "2");
        Check_same("Derivative(x=2, Log(2, x))", "1 / (2 * Ln(2))");
        Check_same("Derivative(x=2, Log(x, 8))", "-3 / (2 * Ln(2))");
        Check_same("Derivative(x=2, Acosh(x))", "1 / Sqrt(3)");
        Check_same("Derivative(x=1/3, Acos(x))", "-1 / Sqrt(8/9)");
        Check_text("Rounded point", Exact("Derivative(x=E, x^2)").substr(0, 1), "~");
        Check_text("Exact form as the point", Exact("Derivative(x=Sqrt(2), x^2)"), "2*Sqrt(2) (form)");
    }

    void Test_derivative_user_functions() {
        Check_text("User function", Exact_after({"f(x) := x^2 + 3*x", "Derivative(x=1, f(x))"}), "5");
        Check_text("Chain", Exact_after({"f(x) := x^2", "Derivative(x=3, f(2*x + 1))"}), "28");
        Check_text("Two parameters", Exact_after({"g(x, y) := x * y^2", "Derivative(x=2, g(x, x))"}), "12");
        Check_text("Only one depends", Exact_after({"g(x, y) := x * y^2", "Derivative(t=3, g(2, t))"}), "12");
        Check_text("Inside each other", Exact_after({"f(x) := x^3", "h(x) := f(x) + f(2*x)", "Derivative(x=1, h(x))"}), "27");
        Check_text("Recursion", Exact_after({"p(n, x) := If(n == 0, 1, x * p(n - 1, x))", "Derivative(x=2, p(5, x))"}), "80");
        Check_text("Derivative inside a function", Exact_after({"d(a) := Derivative(x=a, x^3)", "d(2) + d(3)"}), "39");
        Check_text("Derivative of a function made with Derivative",
                   Exact_after({"f(x) := x^4", "d(a) := Derivative(x=a, f(x))", "Derivative(x=1, d(x))"}), "12");
        Check_text("Same name as the variable", Exact_after({"x = 100", "Derivative(x=2, x^2) + x"}), "104");
    }

    void Test_derivative_errors() {
        Check_text("Fac", Marked_error("Derivative(x=3, Fac(x))"),
                   "Derivative(x=3, Fac(x))\n                ^^^^^^ A derivative can not go through Fac when it depends on x");
        Check_text("No value", Marked_error("Derivative(x=0, Sqrt(x))"),
                   "Derivative(x=0, Sqrt(x))\n                ^^^^^^^ The derivative has no value here: Division by zero");
        Check_text("f has no value", Marked_error("Derivative(x=-1, Ln(x))"),
                   "Derivative(x=-1, Ln(x))\n                    ^ Ln needs a number > 0" + COMPLEX_HINT);
        Check_text("Unknown function", Marked_error("Derivative(x=1, q(x))"),
                   "Derivative(x=1, q(x))\n                ^ There is no function \"q\"");
        Check_text("No variable", Marked_error("Derivative(1, x^2)"),
                   "Derivative(1, x^2)\n           ^ Write the first argument like x=1: Derivative(x=a, f)");
        Check_text("ans", Marked_error("Derivative(ans=1, ans)"), "Derivative(ans=1, ans)\n           ^^^^^ ans can not be the variable here");
        Check_text("Argument count", Marked_error("Derivative(x=1)"),
                   "Derivative(x=1)\n^^^^^^^^^^^^^^^ Derivative needs 2 arguments: Derivative(x=a, f)");
        Check_text("Limits of Sum", Marked_error("Derivative(x=2, Sum(k=1, x, k))"),
                   "Derivative(x=2, Sum(k=1, x, k))\n                ^^^^^^^^^^^^^^ A derivative can not go through the limits of Sum, they are whole numbers");
        Check_text("Inside a function", Error_after({"f(x) := Fac(x) + 1", "Derivative(x=2, f(x))"}),
                   "Derivative(x=2, f(x))\n                ^^^^ A derivative can not go through Fac when it depends on x, inside f:\n"
                   "f(x) := Fac(x) + 1\n        ^^^^^^");
        Check_text("No assignment in a function", Marked_error("f(x) := Derivative(y=x, y = 2)"),
                   "f(x) := Derivative(y=x, y = 2)\n                          ^ A function can not change variables, it only calculates a value");
    }

    void Test_integral_exact() {
        Check_text("x^2", Exact("Integral(x=0, 1, x^2)"), "1/3");
        Check_text("Polynomial", Exact("Integral(x=1, 3, 3*x^2 - 2*x + 1)"), "20");
        Check_text("Backwards", Exact("Integral(x=3, 1, x)"), "-4");
        Check_text("Constant", Exact("Integral(x=0, 2, 5)"), "10");
        Check_text("Same limits", Exact("Integral(x=1, 1, 1/x)"), "0");
        Check_text("Fraction limits", Exact("Integral(x=-1/2, 1/3, x^3 - x)"), Exact("(1/3)^4/4 - (1/3)^2/2 - ((-1/2)^4/4 - (-1/2)^2/2)"));
        Check_text("High degree", Exact("Integral(x=0, 1, (x + 1)^30)"), Exact("(2^31 - 1)/31"));
        Check_text("Degree 40", Exact("Integral(x=0, 2, x^40)"), Exact("2^41/41"));
        // Degree 200 is still a polynomial, but its values at the points get too long: then numerically
        Check_same("Integral(x=0, 2, x^200)", "2^201/201");
        Check_text("User function", Exact_after({"f(x) := (x + 1)^3", "Integral(x=0, 1, f(x))"}), "15/4");
        Check_text("Sum inside", Exact("Integral(x=0, 1, Sum(k=1, 3, k*x))"), "3");
        Check_same("Integral(x=0, 1, Sum(k=1, 3, x^k))", "13/12"); // x^k is no polynomial for the check, so numerically
        Check_text("Variable inside", Exact_after({"a = 3", "Integral(x=0, 1, a*x^2)"}), "1");
        Check_text("Rounded coefficient", Exact("Integral(x=0, 1, Sqrt(2)*x)").substr(0, 1), "~");
        Check_same("Integral(x=0, 1, Sqrt(2)*x)", "Sqrt(2)/2");
        Check_same("Integral(x=0, Pi, x)", "Pi^2/2");
    }

    void Test_integral_numerical() {
        Check_same("Integral(x=0, 1, 4/(1 + x^2))", "Pi");
        Check_same("Integral(x=1, 2, 1/x)", "Ln(2)");
        Check_same("Integral(x=0, Pi, Sin(x))", "2");
        Check_same("Integral(x=0, 1, Exp(x))", "E - 1");
        Check_same("Integral(x=-1, 1, Sqrt(1 - x^2))", "Pi/2");
        Check_same("Integral(x=0, 1, Ln(x))", "-1");             // Infinite at 0, but the area is finite
        Check_same("Integral(x=0, 1, 1/Sqrt(x))", "2");          // Infinite at 0
        Check_same("Integral(x=0, 1, 1/Sqrt(1 - x))", "2");      // Infinite at 1: the points close to 1 keep their digits
        Check_same("Integral(x=1, 3, Exp(-x^2))", "Integral(x=1, 2, Exp(-x^2)) + Integral(x=2, 3, Exp(-x^2))", 112);
        Check_same("Integral(x=10^6, 10^6 + 1, 1/x)", "Ln(1 + 10^-6)", 110);
        Check_same("Integral(x=0, 1, 4/(1 + x^2))", "Pi", 18, SMALL);
        Check_tiny("Integral(x=-1, 1, x^3 * Cos(x))", 110);
        Check_text("Losses", Losses("Integral(x=1, 2, 1/x)"), "0+21: This integral was calculated numerically, to 120 (N + G) digits");

        Check_text("Infinite", Marked_error("Integral(x=0, 1, 1/x)"),
                   "Integral(x=0, 1, 1/x)\n^^^^^^^^^^^^^^^^^^^^^ This integral can not be calculated to all digits: f grows too fast at an end (maybe the integral is infinite)");
        Check("Kink", Marked_error("Integral(x=0, 1, Abs(x - 1/3))").contains("This integral did not reach all digits"));
        Check_text("Kink split", Exact("Integral(x=0, 1/3, Abs(x - 1/3)) + Integral(x=1/3, 1, Abs(x - 1/3))").substr(0, 1), "~");
        Check_same("Integral(x=0, 1/3, Abs(x - 1/3)) + Integral(x=1/3, 1, Abs(x - 1/3))", "5/18");
        Check_text("Division inside", Marked_error("Integral(x=-1, 1, 1/x)"), "Integral(x=-1, 1, 1/x)\n                  ^^^ Division by zero");
        Check_text("A list", Marked_error("Integral(x=0, 1, [x, Sin(x)])"),
                   "Integral(x=0, 1, [x, Sin(x)])\n                 ^^^^^^^^^^^ Integral needs f to be a number, not a list");
        Check_text("List limit", Marked_error("Integral(x=0, [1], x)"), "Integral(x=0, [1], x)\n              ^^^ Integral needs a number here, not a list");
    }

    void Test_integral_to_infinity() {
        Check_same("Integral(x=0, Inf, Exp(-x))", "1");
        Check_same("Integral(x=-Inf, Inf, Exp(-x^2))", "Sqrt(Pi)");
        Check_same("Integral(x=1, Inf, 1/x^2)", "1");
        Check_same("Integral(x=0, Inf, 1/(1 + x^2))", "Pi/2");
        Check_same("Integral(x=-Inf, 0, Exp(x))", "1");
        Check_same("Integral(x=1, Inf, Ln(x)/x^2)", "1");
        Check_same("Integral(x=0, Inf, Exp(-x) * Sin(x))", "1/2");            // Needs a level more
        Check_same("Integral(x=0, Inf, x^3/(Exp(x) - 1))", "Pi^4/15");       // Exp(x) - 1 cancels next to 0
        Check_same("Integral(x=0, 1, x^3/(Exp(x) - 1)) + Integral(x=1, Inf, x^3/(Exp(x) - 1))", "Pi^4/15");
        Check_same("Integral(x=Pi, Inf, Exp(-x))", "Exp(-Pi)");
        Check_same("Integral(x=0, Inf, Exp(-x))", "1", 18, SMALL);
        // The other way around: minus the integral
        Check_same("Integral(x=Inf, 0, Exp(-x))", "-1");
        Check_same("Integral(x=0, -Inf, Exp(x))", "-1");
        Check_same("Integral(x=Inf, -Inf, Exp(-x^2))", "-Sqrt(Pi)");
        Check_text("Inf to Inf", Exact("Integral(x=Inf, Inf, x)"), "0");
        Check_text("Rounded", Exact("Integral(x=0, Inf, 1/(1 + x)^2)").substr(0, 1), "~");
        Check_text("Losses", Losses("Integral(x=0, Inf, Exp(-x))"), "0+27: This integral was calculated numerically, to 120 (N + G) digits");

        Check("1/x", Marked_error("Integral(x=1, Inf, 1/x)").contains("f grows too fast at an end (maybe the integral is infinite)"));
        Check("Exp(x)", Marked_error("Integral(x=0, Inf, Exp(x))").contains("far out, f is too big or too small for any number "
                                                                             "before it got small (maybe the integral is infinite)"));
        Check("Swinging", Marked_error("Integral(x=0, Inf, Sin(x)/x)").contains("Towards Inf, f must get small fast and smoothly"));
        Check_text("A list", Marked_error("Integral(x=0, Inf, [x, 1])"),
                   "Integral(x=0, Inf, [x, 1])\n                   ^^^^^^ Integral needs f to be a number, not a list");
    }

    void Test_limit_exact() {
        Check_text("Continuous", Exact("Limit(x=3, x^2)"), "9");
        Check_text("Sin(x)/x", Exact("Limit(x=0, Sin(x)/x)"), "1");
        Check_text("Twice L'Hopital", Exact("Limit(x=0, (1 - Cos(x))/x^2)"), "1/2");
        Check_text("Three times", Exact("Limit(x=0, (Sin(x) - x)/x^3)"), "-1/6");
        Check_text("Polynomial", Exact("Limit(x=2, (x^2 - 4)/(x - 2))"), "4");
        Check_text("Ln", Exact("Limit(x=1, Ln(x)/(x - 1))"), "1");
        Check_text("At a fraction", Exact("Limit(x=1/3, (3*x - 1)/(9*x^2 - 1))"), "1/2");
        Check_text("x/x", Exact("Limit(x=0, x/x)"), "1");
        Check_text("Exp", Exact("Limit(x=0, (Exp(x) - 1 - x)/x^2)"), "1/2");
        Check_text("From above", Exact("Limit(x=0, Floor(x), 1)"), "0");
        Check_text("Sqrt at 0", Exact("Limit(x=0, Sqrt(x))"), "0");    // Only the side where it has values
        Check_text("Other name", Exact("Limit(k=2, k^3)"), "8");
        Check_text("User function", Exact_after({"f(x) := Sin(x)/x", "Limit(x=0, f(x))"}), "~(decimal)"); // No quotient to see
        Check_text("Rounded point", Exact("Limit(x=E, Cos(x - E))").substr(0, 1), "~");
        Check_text("Exact form as the point", Exact("Limit(x=Pi, Cos(x))"), "-1");
        Check_same("Limit(x=Pi, Cos(x))", "-1");
        Check_text("No losses when exact", Losses("Limit(x=0, Sin(x)/x)"), "");
    }

    void Test_limit_numerical() {
        Check_same("Limit(x=Inf, (1 + 1/x)^x)", "E");
        Check_same("Limit(x=0, (1 + x)^(1/x))", "E");
        Check_same("Limit(x=Pi, Sin(x)/(x - Pi))", "-1");                   // A rounded point: no L'Hopital
        Check_same("Limit(x=Inf, Sqrt(x^2 + x) - x)", "1/2");
        Check_same("Limit(x=1, x^(1/(1 - x)))", "1/E");
        Check_same("Limit(x=Inf, x * Sin(1/x))", "1");
        Check_same("Limit(x=0, Floor(x), -1)", "-1");
        Check_same("Limit(x=0, Abs(x)/x, -1)", "-1");
        Check_same("Limit(x=Inf, (1 + 1/x)^x)", "E", 18, SMALL);
        Check_text("x Ln(x)", Exact("Limit(x=0, x*Ln(x))"), "~0");
        Check_text("At -Inf", Exact("Limit(x=-Inf, x*Exp(x))"), "~0");
        Check_text("1/x at Inf", Exact("Limit(x=Inf, 1/x)"), "~0");
        Check_text("Exp(-x) at Inf", Exact("Limit(x=Inf, Exp(-x))"), "~0");
        Check_text("Losses", Losses("Limit(x=Inf, (1 + 1/x)^x)"), "0+25: This limit was calculated numerically, to 120 (N + G) digits");
    }

    void Test_limit_errors() {
        Check_text("Sides", Marked_error("Limit(x=0, Abs(x)/x)"),
                   "Limit(x=0, Abs(x)/x)\n^^^^^^^^^^^^^^^^^^^^ The limits from both sides are different: -1 from below (x < a), 1 from above (x > a)");
        Check("Jump", Marked_error("Limit(x=1/2, Floor(2*x)/x)").contains("0 from below (x < a), 2 from above (x > a)"));
        Check("Pole", Marked_error("Limit(x=0, 1/x)").contains("-Inf from below (x < a), Inf from above (x > a)"));
        Check("Infinite", Marked_error("Limit(x=0, 1/x^2)").contains("f grows without end, the limit is Inf (that is no number)"));
        Check("Minus infinite", Marked_error("Limit(x=Inf, -x)").contains("the limit is -Inf"));
        Check("Swinging", Marked_error("Limit(x=0, Sin(1/x))").contains("This limit could not be found"));
        Check("At Inf swinging", Marked_error("Limit(x=Inf, Sin(x))").contains("This limit could not be found"));
        Check("No value", Marked_error("Limit(x=0, Sqrt(x), -1)").contains("f has no value close to this point"));
        Check_text("Side", Marked_error("Limit(x=0, x, 2)"), "Limit(x=0, x, 2)\n              ^ s must be 1 (only x > a) or -1 (only x < a)");
        Check_text("Side at Inf", Marked_error("Limit(x=Inf, 1/x, 1)"), "Limit(x=Inf, 1/x, 1)\n                  ^ A limit at Inf has only one side: leave s away");
        Check_text("A list", Marked_error("Limit(x=0, [x, 1])"), "Limit(x=0, [x, 1])\n           ^^^^^^ Limit needs f to be a number, not a list");
        Check_text("Count", Marked_error("Limit(x=0)"), "Limit(x=0)\n^^^^^^^^^^ Limit needs 2 or 3 arguments: Limit(x=a, f), Limit(x=a, f, s)");
        Check_text("Start", Marked_error("Limit(0, x)"), "Limit(0, x)\n      ^ Write the first argument like x=1: Limit(x=a, f)");
        Check_text("i", Marked_error("Limit(i=0, i)"), "Limit(i=0, i)\n      ^ " + lang::RESERVED_NAME_MESSAGE);
        Check_text("Derivative", Marked_error("Derivative(x=1, Limit(y=0, Sin(x*y)/y))"),
                   "Derivative(x=1, Limit(y=0, Sin(x*y)/y))\n                ^^^^^^^^^^^^^^^^^^^^^^ A derivative can not go through Limit when it depends on x");
        Check_text("Derivative of a number", Exact("Derivative(x=1, x + Limit(y=0, Sin(y)/y))"), "1");
    }

    void Test_solve() {
        Check_same("Solve(x=1, 2, x^2 - 2)", "Sqrt(2)");
        Check_same("Solve(x=2, 1, x^2 - 2)", "Sqrt(2)");
        Check_same("Solve(x=1, 2, x^3 - 2)", "Cbrt(2)");
        Check_same("Cos(Solve(x=0, 1, Cos(x) - x))", "Solve(x=0, 1, Cos(x) - x)");
        Check_same("Solve(x=3, 4, Sin(x))", "Pi");
        Check_same("Solve(x=0, 1, Exp(x) - 2)", "Ln(2)");
        Check_same("Solve(x=0, 10^-30, x - 10^-40 * Pi)", "10^-40 * Pi");
        Check_text("Exact fraction", Exact("Solve(x=0, 1, 3*x - 1)"), "1/3");
        Check_text("Exact hit", Exact("Solve(x=0, 2, x - 1)"), "1");
        Check_text("Zero at an end", Exact("Solve(x=1, 2, x - 1)"), "1");
        Check_text("Triple zero", Exact("Solve(x=0, 3, (x - 1)^3)"), "1");
        Check_text("Fraction found", Exact("Solve(x=0, 1, x^10 - 1/1024)"), "1/2");
        Check_text("Zero at 0", Exact("Solve(x=-1, 2, Sin(x))"), "0");
        Check_text("Rounded", Exact("Solve(x=1, 2, x^2 - 2)").substr(0, 1), "~");
        Check_text("Rounded limits", Exact("Solve(x=0, E, x - 1)").substr(0, 1), "~");
        Check_text("Exact limits with Pi", Exact("Solve(x=0, Pi, x - 1)"), "1");
        // Pi is exact, so the numerical part is the place where exactness got lost
        Check_text("Integral to Pi", Losses("Integral(x=0, Pi, Sin(x))"), "0+25: This integral was calculated numerically, to 120 (N + G) digits");
        Check_text("Roots with Pi", Losses("Roots(x^2 - Pi)"),
                   "0+15: Roots that are no fractions were found numerically (Aberth's method), to 120 (N + G) digits");
        Check_text("User function", Exact_after({"f(x) := x^2 - 9/4", "Solve(x=0, 5, f(x))"}), "3/2");
        Check_text("Losses", Losses("Solve(x=1, 2, x^2 - 2)"), "0+22: This zero was found numerically, to 120 (N + G) digits");
        Check_same("Solve(x=1, 2, x^2 - 2)", "Sqrt(2)", 18, SMALL);

        Check_text("Same sign", Marked_error("Solve(x=2, 3, x^2 - 2)"),
                   "Solve(x=2, 3, x^2 - 2)\n^^^^^^^^^^^^^^^^^^^^^^ f has the same sign at both ends, so there may be no zero between them. "
                   "Solve needs a and b with f(a) < 0 < f(b), or the other way around");
        // The first step lands exactly on this pole
        Check_text("Pole hit", Marked_error("Solve(x=1, 2, 1/(x - 3/2))"), "Solve(x=1, 2, 1/(x - 3/2))\n              ^^^^^^^^^^^ Division by zero");
        Check_text("Pole", Marked_error("Solve(x=0, 1, 1/(x - 1/Pi))"),
                   "Solve(x=0, 1, 1/(x - 1/Pi))\n^^^^^^^^^^^^^^^^^^^^^^^^^^^ f changes its sign between a and b, but it does not get close to 0 there (it has a pole or a jump)");
        // An end without a value: the first change of the sign between a and b where f has values
        Check_same("Solve(x=-10, 10, Ln(x) - 1)", "E");
        Check_same("Solve(x=10, -10, Ln(x) - 1)", "E");
        Check_same("Solve(x=-2, 2, Sqrt(x) - 1/2)", "1/4");
        Check_text("Values, but no change of the sign", Marked_error("Solve(x=-10, 2, Ln(x) - 1)"),
                   "Solve(x=-10, 2, Ln(x) - 1)\n                   ^ f has no value at x = -10 (Ln needs a number > 0), and Solve "
                   "found no place between a and b where f changes its sign");
        Check_text("No value anywhere", Marked_error("Solve(x=-10, -1, Ln(x) - 1)"),
                   "Solve(x=-10, -1, Ln(x) - 1)\n                    ^ Ln needs a number > 0");
        Check_text("Not defined", Marked_error("Solve(x=-1, 1, w*x)"), "Solve(x=-1, 1, w*x)\n               ^ \"w\" is not defined");
        Check_text("Jump", Marked_error("Solve(x=0, 1, Floor(2*x) - 1/2)"),
                   "Solve(x=0, 1, Floor(2*x) - 1/2)\n^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^ f changes its sign between a and b, but it does not get close to 0 there (it has a pole or a jump)");
    }

    // The result text of the last line
    std::string Result_after(const std::vector<std::string>& lines) {
        Session session(SEED);
        lang::Value last;
        for (const std::string& line : lines) {
            last = session.Calculate(line, DEFAULT).value;
        }
        return lang::Result_to_text(last, dNumber::Output_settings{}, DEFAULT);
    }

    void Test_roots() {
        Check_text("Two", Result("Roots(x^2 - 1)"), "= [-1, 1]");
        Check_text("Complex", Result("Roots(x^2 + 4)"), "= [-2i, 2i]");
        Check_text("Complex with fractions", Result("Roots(x^2 - 2*x + 5)"), "= [1 - 2i, 1 + 2i]");
        Check_text("Twice", Result("Roots(x^3 - x^2)"), "= [0, 0, 1]");
        Check_text("Fractions, one twice", Result("Roots((x - 1/3)^2 * (x + 2))"), "= [-2, 0.3333333333… (1/3), 0.3333333333… (1/3)]");
        Check_text("Three times", Result("Roots((2*x - 3)^3)"), "= [1.5, 1.5, 1.5]");
        Check_text("Equation", Result("Roots(x^2 = 9/4)"), "= [-1.5, 1.5]");
        Check_text("Equation x = ...", Result("Roots(x = 7)"), "= [7]");
        Check_text("Other name", Result("Roots(t, t^2 - 4*t)"), "= [0, 4]");
        Check_text("The only name without a value", Result("Roots(z^2 - 16)"), "= [-4, 4]");
        Check_text("Variable with a value", Result_after({"a = 9", "Roots(x^2 - a)"}), "= [-3, 3]");
        Check_text("x has a value", Result_after({"x = 5", "Roots(x^2 - 1)"}), "= [-1, 1]");
        Check_text("Complex coefficients", Result("Roots(x^2 - 2i)"), "= [-1 - i, 1 + i]");
        Check_text("A number", Result("Roots(5)"), "= []");
        Check_text("In any case", Result("roots(x - 2)"), "= [2]");
        // Eight whole roots, typed out
        std::string product;
        for (int k = 1; k <= 8; k++) {
            product += (k == 1 ? "" : " * ") + std::format("(x - {})", k);
        }
        Check_text("Eight roots", Result("Roots(" + product + ")"), "= [1, 2, 3, 4, 5, 6, 7, 8]");
        // Rounded roots have all digits
        Check_same("Roots(x^2 - 2)[1]", "Sqrt(2)");
        Check_same("Roots(x^2 - 2)[0]", "-Sqrt(2)");
        Check_same("Roots(x^3 - 2)[0]", "Cbrt(2)");
        Check_same("Im(Roots(x^3 = 8)[2])", "Sqrt(3)");
        Check_same("Re(Roots(x^3 = 8)[1])", "-1");
        Check_same("Roots(x^2 - Pi)[1]", "Sqrt(Pi)");
        Check_same("Roots(x^5 - x - 1)[0]", "Solve(x=1, 2, x^5 - x - 1)");
        Check_same("Roots(x^2 - 2)[1]", "Sqrt(2)", 18, SMALL);
        Check_text("Exact and rounded", Exact("Roots((x - 1/2) * (x^2 - 2))[1]"), "1/2");
        Check_text("Rounded mark", Exact("Roots(x^3 - 2)[0]").substr(0, 1), "~");
        Check_text("Losses", Losses("Roots(x^3 - 2)"), "0+14: Roots that are no fractions were found numerically (Aberth's method), to 120 (N + G) digits");
        // Two roots with a square root are exact (docs/PLAN.md, section 4.5)
        Check_text("Square roots", Exact("Roots(x^2 - 2)[1]"), "Sqrt(2) (form)");
        Check_text("Square roots and a fraction", Exact("Roots(x^3 - 2*x)[0]"), "-Sqrt(2) (form)");
        Check_text("With a denominator", Exact("Roots(2*x^2 - 3)[1]"), "Sqrt(6)/2 (form)");
        Check_text("Complex square roots", Result("Roots(x^2 + x + 1)"),
                   "= [-0.5 - 0.8660254038\xE2\x80\xA6i (-1/2 - Sqrt(3)/2*i), -0.5 + 0.8660254038\xE2\x80\xA6i (-1/2 + Sqrt(3)/2*i)]");
        Check_text("Twice", Exact("Roots((x^2 - 2)^2)[1]"), "-Sqrt(2) (form)");
        Check_text("No loss with square roots", Losses("Roots(x^3 - 2*x)"), "");
        Check_text("Too big for a form", Exact("Roots(x^2 - 10^40*x + 1)[0]").substr(0, 1), "~");
        Check_text("No loss when exact", Losses("Roots(x^2 - 1)"), "");

        Check_text("Zero", Marked_error("Roots(0)"), "Roots(0)\n^^^^^^^^ Every number is a root of 0");
        Check_text("No polynomial", Marked_error("Roots(Sin(x))"), "Roots(Sin(x))\n      ^^^^^^ Roots needs a polynomial in x, like x^3 - 2*x + 1");
        Check_text("Two names", Marked_error("Roots(a*x^2 - 1)"),
                   "Roots(a*x^2 - 1)\n^^^^^^^^^^^^^^^^ Which one is the variable? a and x have no value. Write it first, like Roots(a, f)");
        Check_text("Variable is no name", Marked_error("Roots(2, x)"), "Roots(2, x)\n      ^ Write the variable first, like Roots(x, x^2 - 2)");
        Check_text("Too many", Marked_error("Roots(x, x, x)").substr(0, 15), "Roots(x, x, x)\n");
    }

    void Test_solve_equations() {
        Check_text("Two linear", Result("Solve(x + y = 3, x - y = 1)"), "= [2, 1]");
        Check_text("One unknown: a number", Result("Solve(3*x = 2)"), "= 0.6666666667… (2/3)");
        Check_text("x = ...", Result("Solve(x = 2*y, x + y = 3)"), "= [2, 1]");
        Check_text("Three", Result("Solve(a + b + c = 6, a - b = 0, 2*c = a)"), "= [2.4, 2.4, 1.2]");
        Check_text("Order of the alphabet", Result("Solve(y = 1, x = 2)"), "= [2, 1]");
        Check_text("Known names", Result_after({"k = 2", "Solve(k*x + y = 5, x - y = 1)"}), "= [2, 1]");
        Check_text("Comparison ==", Result("Solve(x + y == 3, x - y == 1)"), "= [2, 1]");
        Check_text("Complex", Result("Solve(x + i*y = 1, x - i*y = 3)"), "= [2, i]");
        Check_text("More equations that agree", Result("Solve(x = 1, y = 2, x + y = 3)"), "= [1, 2]");
        Check_text("In a function", Result_after({"f(a) := Solve(x + y = a, x - y = 1)", "f(5)"}), "= [3, 2]");
        Check_text("Old form still", Exact("Solve(x=0, 1, 3*x - 1)"), "1/3");
        // Not linear: Newton's method
        Check_same("Solve(x^2 + y^2 = 4, y = x)[0]", "Sqrt(2)");
        Check_same("Solve(x^2 = 2)", "Sqrt(2)");
        Check_same("Solve(Exp(x) = 2)", "Ln(2)");
        Check_text("Not linear, exact", Exact("Solve(x^3 = 8)"), "2");
        Check_text("Not linear, exact pair", Result("Solve(x*y = 6, x + y = 5)").substr(0, 3), "= [");
        Check_text("Newton loss", Losses("Solve(x^2 = 2)"),
                   "0+14: This solution was found numerically (Newton's method), to 120 (N + G) digits. There can be other solutions");

        Check_text("Contradiction", Marked_error("Solve(x + y = 1, x + y = 2)"),
                   "Solve(x + y = 1, x + y = 2)\n^^^^^^^^^^^^^^^^^^^^^^^^^^^ These equations have no solution: they contradict each other");
        Check_text("Many", Marked_error("Solve(x + y = 1, 2*x + 2*y = 2)"),
                   "Solve(x + y = 1, 2*x + 2*y = 2)\n^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^ These equations have many solutions: they do not fix y. "
                   "Solve needs as many independent equations as unknowns");
        Check_text("Nothing to find", Marked_error("Solve(2 = 3)"),
                   "Solve(2 = 3)\n^^^^^^^^^^^^ Every name in these equations has a value, so there is nothing to find. Solve finds the names without a value");
        Check_text("Not square", Marked_error("Solve(x^2 = y)"),
                   "Solve(x^2 = y)\n^^^^^^^^^^^^^^ These equations are not linear, so Solve needs as many equations as unknowns: 1 for x and y");
        Check_text("Mixed", Marked_error("Solve(x=1, 2)"),
                   "Solve(x=1, 2)\n           ^ Solve needs 3 arguments, Solve(x=a, b, f), or equations: Solve(x + y = 3, x - y = 1)");
        Check_text("No solution found", Marked_error("Solve(x^2 = -1)").substr(0, 60),
                   std::string("Solve(x^2 = -1)\n^^^^^^^^^^^^^^^ Solve found no solution: Newton's method did not settle").substr(0, 60));
        Check_text("Two = in one", Marked_error("Solve(x + 1 = y = 2)"), "Solve(x + 1 = y = 2)\n                ^ An equation has only one =");
        Check_text("Elsewhere = is still no comparison", Marked_error("Abs(x + 1 = 2)"),
                   "Abs(x + 1 = 2)\n    ^^^^^ Only a name can get a value (use == to compare)");
        // A derivative through it only when it does not depend on x
        Check_text("Derivative through equations", Exact("Derivative(a=1, Solve(3*x = 2) * a)"), "2/3");
        Check_text("Derivative error", Marked_error("Derivative(a=1, Solve(x = a))").substr(0, 40),
                   std::string("Derivative(a=1, Solve(x = a))\n                ^^^^^^^^^^^^^ A derivative can not go through Solve").substr(0, 40));
    }

    void Test_cancel() {
        std::atomic<bool> cancel = true;
        std::mt19937_64 random;
        for (const std::string line : {"Integral(x=0, 1, Exp(x))", "Solve(x=1, 2, x^2 - 2)", "Derivative(x=1, Exp(x))",
                                       "Integral(x=0, Inf, Exp(-x))", "Limit(x=Inf, (1 + 1/x)^x)", "Limit(x=0, Sin(x)/x)"}) {
            Check_error(line, "Cancelled", [&] { lang::Calculate_line(line, lang::Variables{}, DEFAULT, random, &cancel); });
        }
    }
}

std::vector<Test> Get_calculus_tests() {
    return {
        Make_test("Calculus: exact derivatives", Test_derivative_exact),
        Make_test("Calculus: rounded derivatives", Test_derivative_rounded),
        Make_test("Calculus: derivatives of user functions", Test_derivative_user_functions),
        Make_test("Calculus: derivative errors", Test_derivative_errors),
        Make_test("Calculus: exact integrals", Test_integral_exact),
        Make_test("Calculus: numerical integrals", Test_integral_numerical),
        Make_test("Calculus: integrals to Inf", Test_integral_to_infinity),
        Make_test("Calculus: exact limits", Test_limit_exact),
        Make_test("Calculus: numerical limits", Test_limit_numerical),
        Make_test("Calculus: limit errors", Test_limit_errors),
        Make_test("Calculus: Solve", Test_solve),
        Make_test("Calculus: Roots", Test_roots),
        Make_test("Calculus: Solve with equations", Test_solve_equations),
        Make_test("Calculus: cancel", Test_cancel),
    };
}
