#include "test_tools.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "../language/language_error.hpp"
#include "../language/session.hpp"
#include "../number/number_text.hpp"
#include "calculation_tools.hpp"

// Random tests: many calculations of random input, each compared with an answer that is found another way (whole
// numbers of C++ for fractions, the math of C++ for doubles). They find what single examples miss.

using namespace calculation_tests;

// "Library-private" functions
namespace {
    using Int = __int128;
    constexpr Int LIMIT = static_cast<Int>(1) << 100; // Beyond this a reference value could overflow: the case is skipped

    Int Gcd(Int a, Int b) {
        a = a < 0 ? -a : a;
        b = b < 0 ? -b : b;
        while (b != 0) {
            const Int rest = a % b;
            a = b;
            b = rest;
        }
        return a;
    }

    std::string To_string(Int value) {
        if (value == 0) {
            return "0";
        }
        const bool negative = value < 0;
        std::string digits;
        for (Int rest = negative ? -value : value; rest > 0; rest /= 10) {
            digits.insert(digits.begin(), static_cast<char>('0' + static_cast<int>(rest % 10)));
        }
        return (negative ? "-" : "") + digits;
    }

    // An exact fraction for the reference, or nothing when it got too big (or has no value, like 1/0)
    struct Rational {
        Int numerator = 0;
        Int denominator = 1;

        static std::optional<Rational> Make(Int numerator, Int denominator) {
            if (denominator == 0) {
                return std::nullopt;
            }
            if (denominator < 0) {
                numerator = -numerator;
                denominator = -denominator;
            }
            const Int divisor = Gcd(numerator, denominator);
            if (divisor > 1) {
                numerator /= divisor;
                denominator /= divisor;
            }
            if (numerator > LIMIT || numerator < -LIMIT || denominator > LIMIT) {
                return std::nullopt;
            }
            return Rational{numerator, denominator};
        }
        std::string Text() const {
            return To_string(this->numerator) + (this->denominator == 1 ? "" : "/" + To_string(this->denominator));
        }
    };

    // Products of two values below LIMIT fit into 128 bits only when both are below 2^63: checked before multiplying
    bool Small(Int value) {
        return value < (static_cast<Int>(1) << 62) && value > -(static_cast<Int>(1) << 62);
    }

    std::optional<Rational> Add(const Rational& a, const Rational& b, bool subtract) {
        if (!Small(a.numerator) || !Small(a.denominator) || !Small(b.numerator) || !Small(b.denominator)) {
            return std::nullopt;
        }
        const Int other = subtract ? -b.numerator : b.numerator;
        return Rational::Make(a.numerator * b.denominator + other * a.denominator, a.denominator * b.denominator);
    }

    std::optional<Rational> Multiply(const Rational& a, const Rational& b, bool divide) {
        if (!Small(a.numerator) || !Small(a.denominator) || !Small(b.numerator) || !Small(b.denominator)) {
            return std::nullopt;
        }
        return divide ? Rational::Make(a.numerator * b.denominator, a.denominator * b.numerator)
                      : Rational::Make(a.numerator * b.numerator, a.denominator * b.denominator);
    }

    // a % b like Python: the sign of b, a = q*b + r with a whole q
    std::optional<Rational> Modulo(const Rational& a, const Rational& b) {
        if (b.numerator == 0) {
            return std::nullopt;
        }
        const std::optional<Rational> quotient = Multiply(a, b, true);
        if (!quotient) {
            return std::nullopt;
        }
        Int whole = quotient->numerator / quotient->denominator;
        if (quotient->numerator % quotient->denominator != 0 && quotient->numerator < 0) {
            whole--; // Floor
        }
        const std::optional<Rational> times = Multiply(b, Rational{whole, 1}, false);
        return times ? Add(a, *times, true) : std::nullopt;
    }

    std::optional<Rational> Power(const Rational& base, int exponent) {
        if (base.numerator == 0 && exponent <= 0) {
            return std::nullopt; // 0^0 and 0^-1 are left out
        }
        Rational result{1, 1};
        for (int k = 0; k < std::abs(exponent); k++) {
            const std::optional<Rational> next = Multiply(result, base, false);
            if (!next) {
                return std::nullopt;
            }
            result = *next;
        }
        return exponent < 0 ? Rational::Make(result.denominator, result.numerator) : std::optional<Rational>(result);
    }

    // A random expression: its text (in two ways, with all brackets and with as few as the order of operators
    // needs) and its value
    struct Expression {
        enum class Kind { NUMBER, ADD, SUBTRACT, MULTIPLY, DIVIDE, MODULO, POWER, NEGATE };
        Kind kind = Kind::NUMBER;
        int number = 0;   // NUMBER, or the exponent of POWER
        std::unique_ptr<Expression> left;
        std::unique_ptr<Expression> right;
    };

    std::unique_ptr<Expression> Random_expression(std::mt19937_64& random, int depth) {
        auto expression = std::make_unique<Expression>();
        std::uniform_int_distribution<int> choice(0, 9);
        const int pick = depth <= 0 ? 0 : choice(random);
        if (pick <= 2) {
            expression->kind = Expression::Kind::NUMBER;
            expression->number = std::uniform_int_distribution<int>(-12, 12)(random);
            return expression;
        }
        constexpr std::array KINDS = {Expression::Kind::ADD, Expression::Kind::SUBTRACT, Expression::Kind::MULTIPLY,
                                      Expression::Kind::DIVIDE, Expression::Kind::MODULO, Expression::Kind::POWER,
                                      Expression::Kind::NEGATE};
        expression->kind = KINDS[static_cast<std::size_t>(pick - 3)];
        expression->left = Random_expression(random, depth - 1);
        if (expression->kind == Expression::Kind::POWER) {
            expression->number = std::uniform_int_distribution<int>(-3, 3)(random);
        } else if (expression->kind != Expression::Kind::NEGATE) {
            expression->right = Random_expression(random, depth - 1);
        }
        return expression;
    }

    std::optional<Rational> Value_of(const Expression& expression) {
        using Kind = Expression::Kind;
        if (expression.kind == Kind::NUMBER) {
            return Rational{expression.number, 1};
        }
        const std::optional<Rational> left = Value_of(*expression.left);
        if (!left) {
            return std::nullopt;
        }
        if (expression.kind == Kind::NEGATE) {
            return Rational{-left->numerator, left->denominator};
        }
        if (expression.kind == Kind::POWER) {
            return Power(*left, expression.number);
        }
        const std::optional<Rational> right = Value_of(*expression.right);
        if (!right) {
            return std::nullopt;
        }
        switch (expression.kind) {
            case Kind::ADD: return Add(*left, *right, false);
            case Kind::SUBTRACT: return Add(*left, *right, true);
            case Kind::MULTIPLY: return Multiply(*left, *right, false);
            case Kind::DIVIDE: return Multiply(*left, *right, true);
            case Kind::MODULO: return Modulo(*left, *right);
            default: return std::nullopt;
        }
    }

    // How strongly an operator binds (docs/PLAN.md: ^, then unary -, then * / %, then + -)
    int Strength(Expression::Kind kind) {
        using Kind = Expression::Kind;
        switch (kind) {
            case Kind::NUMBER: return 5;
            case Kind::POWER: return 4;
            case Kind::NEGATE: return 3;
            case Kind::MULTIPLY:
            case Kind::DIVIDE:
            case Kind::MODULO: return 2;
            default: return 1;
        }
    }

    std::string Text_of(const Expression& expression, bool all_brackets) {
        using Kind = Expression::Kind;
        if (expression.kind == Kind::NUMBER) {
            return expression.number < 0 ? "(" + std::to_string(expression.number) + ")" : std::to_string(expression.number);
        }
        const int strength = Strength(expression.kind);
        // A part in brackets when it binds weaker; the right part of - / % also when it binds the same
        const auto part = [&](const Expression& child, bool right_side) {
            const std::string text = Text_of(child, all_brackets);
            const int child_strength = Strength(child.kind);
            const bool brackets = all_brackets ? child.kind != Kind::NUMBER
                                               : child_strength < strength || (right_side && child_strength == strength);
            return brackets ? "(" + text + ")" : text;
        };
        if (expression.kind == Kind::NEGATE) {
            return "-" + part(*expression.left, true);
        }
        if (expression.kind == Kind::POWER) {
            // The base in brackets unless it is a number of its own (2^3 is fine, -2^3 would be -(2^3))
            const Expression& base = *expression.left;
            const std::string base_text = base.kind == Kind::NUMBER ? Text_of(base, all_brackets) : "(" + Text_of(base, all_brackets) + ")";
            const std::string exponent = expression.number < 0 ? "(" + std::to_string(expression.number) + ")"
                                                               : std::to_string(expression.number);
            return base_text + "^" + exponent;
        }
        const char* symbol = expression.kind == Kind::ADD        ? " + "
                           : expression.kind == Kind::SUBTRACT   ? " - "
                           : expression.kind == Kind::MULTIPLY   ? " * "
                           : expression.kind == Kind::DIVIDE     ? " / "
                                                                  : " % ";
        return part(*expression.left, false) + symbol + part(*expression.right, true);
    }

    // The calculator's exact result, or "(error)"
    std::string Calculated(const std::string& input) {
        Session session(SEED);
        try {
            const Number value = session.Calculate(input, DEFAULT).value.Get_number();
            if (!value.Is_exact() || !value.Is_fraction()) {
                return "(not exact: " + num::To_text(value, dNumber::Output_settings{}, DEFAULT) + ")";
            }
            return num::To_text(value.Get_fraction());
        } catch (const lang::Language_error&) {
            return "(error)";
        }
    }

    // Random +, -, *, /, %, ^ and unary - with whole numbers: the exact result of the calculator is the fraction of
    // the reference, with all brackets and with as few as the order of the operators needs
    void Test_random_fractions() {
        std::mt19937_64 random(2026);
        int compared = 0;
        int errors_compared = 0;
        for (int round = 0; round < 3000; round++) {
            const std::unique_ptr<Expression> expression = Random_expression(random, 4);
            const std::optional<Rational> expected = Value_of(*expression);
            const std::string full = Text_of(*expression, true);
            const std::string short_text = Text_of(*expression, false);
            if (!expected) {
                // Too big for the reference, or no value: a division by 0 must be an error
                std::function<bool(const Expression&)> divides_by_zero = [&](const Expression& e) {
                    if (e.left && divides_by_zero(*e.left)) {
                        return true;
                    }
                    if (e.right && divides_by_zero(*e.right)) {
                        return true;
                    }
                    if (e.kind == Expression::Kind::DIVIDE || e.kind == Expression::Kind::MODULO) {
                        const std::optional<Rational> divisor = Value_of(*e.right);
                        return divisor && divisor->numerator == 0;
                    }
                    return false;
                };
                if (divides_by_zero(*expression)) {
                    Check_text("Division by 0 is an error: " + full, Calculated(full), "(error)");
                    errors_compared++;
                }
                continue;
            }
            Check_text(full, Calculated(full), expected->Text());
            Check_text(short_text, Calculated(short_text), expected->Text());
            compared++;
        }
        Check("Enough compared", compared > 1500 && errors_compared > 20);
    }

    // The value of f at the double "x", as the calculator gets it in "text", lies between f at the doubles next to
    // x (the exact x lies between them), give or take a few units of the last place of C++'s own error
    bool Within_neighbors(double calculated, const std::function<double(double)>& f, double x) {
        const double below = f(std::nextafter(x, -INFINITY));
        const double at = f(x);
        const double above = f(std::nextafter(x, INFINITY));
        const double low = std::min({below, at, above});
        const double high = std::max({below, at, above});
        const double slack = 4.0 * std::numeric_limits<double>::epsilon() * std::max({std::fabs(low), std::fabs(high), 1e-300});
        return calculated >= low - slack && calculated <= high + slack;
    }

    // Sin, Exp, Ln, ... at random places: their 100 digits rounded to a double agree with the math of C++
    void Test_random_functions() {
        struct Function_case {
            const char* name;
            std::function<double(double)> reference;
            double from;
            double to;
        };
        const std::vector<Function_case> cases = {
            {"Sin", [](double x) { return std::sin(x); }, -100.0, 100.0},
            {"Cos", [](double x) { return std::cos(x); }, -100.0, 100.0},
            {"Tan", [](double x) { return std::tan(x); }, -20.0, 20.0},
            {"Exp", [](double x) { return std::exp(x); }, -60.0, 60.0},
            {"Ln", [](double x) { return std::log(x); }, 0.001, 1000.0},
            {"Log(10, ", [](double x) { return std::log10(x); }, 0.001, 1e6},
            {"Log(2, ", [](double x) { return std::log2(x); }, 0.001, 1e6},
            {"Sqrt", [](double x) { return std::sqrt(x); }, 0.0, 1e6},
            {"Cbrt", [](double x) { return std::cbrt(x); }, -1000.0, 1000.0},
            {"Atan", [](double x) { return std::atan(x); }, -100.0, 100.0},
            {"Asin", [](double x) { return std::asin(x); }, -1.0, 1.0},
            {"Acos", [](double x) { return std::acos(x); }, -1.0, 1.0},
            {"Sinh", [](double x) { return std::sinh(x); }, -30.0, 30.0},
            {"Cosh", [](double x) { return std::cosh(x); }, -30.0, 30.0},
            {"Tanh", [](double x) { return std::tanh(x); }, -10.0, 10.0},
            {"Asinh", [](double x) { return std::asinh(x); }, -1000.0, 1000.0},
            {"Acosh", [](double x) { return std::acosh(x); }, 1.0, 1000.0},
            {"Atanh", [](double x) { return std::atanh(x); }, -0.999, 0.999},
        };
        std::mt19937_64 random(7);
        for (const Function_case& function : cases) {
            std::uniform_real_distribution<double> place(function.from, function.to);
            for (int round = 0; round < 60; round++) {
                // Up to 6 digits after the point, as typed; the double nearest to it is what C++ gets
                const std::string argument = std::format("{:.6f}", place(random));
                const double x = std::stod(argument);
                const std::string name = function.name;
                const std::string input = (name.ends_with(", ") ? name : name + "(") + argument + ")";
                Session session(SEED);
                double calculated = NAN;
                try {
                    calculated = session.Calculate(input, DEFAULT).value.Get_number().To_double();
                } catch (const std::exception& e) {
                    Check_text("No error: " + input, e.what(), "");
                }
                if (!Within_neighbors(calculated, function.reference, x)) {
                    Check_text(input, std::format("{:.17g}", calculated), std::format("{:.17g}", function.reference(x)));
                }
            }
        }
    }

    // Floor, Ceil, Round, Trunc, Frac, Abs, Sign, Num, Den and comparisons of random fractions agree with whole
    // numbers of C++
    void Test_random_parts() {
        std::mt19937_64 random(99);
        std::uniform_int_distribution<int> numerator(-1000, 1000);
        std::uniform_int_distribution<int> denominator(1, 40);
        for (int round = 0; round < 300; round++) {
            const std::optional<Rational> value = Rational::Make(numerator(random), denominator(random));
            const std::optional<Rational> other = Rational::Make(numerator(random), denominator(random));
            const std::string text = "(" + value->Text() + ")";
            const Int p = value->numerator;
            const Int q = value->denominator;
            const Int floor = p >= 0 ? p / q : -((-p + q - 1) / q);
            const Int ceil = -(-p >= 0 ? -p / q : -((p + q - 1) / q));
            const Int trunc = p / q;
            // Half away from 0: Round(2.5) = 3, Round(-2.5) = -3
            const Int twice = 2 * (p < 0 ? -p : p) + q;
            const Int round_away = (p < 0 ? -1 : 1) * (twice / (2 * q));
            Check_text("Floor" + text, Calculated("Floor" + text), To_string(floor));
            Check_text("Ceil" + text, Calculated("Ceil" + text), To_string(ceil));
            Check_text("Trunc" + text, Calculated("Trunc" + text), To_string(trunc));
            Check_text("Round" + text, Calculated("Round" + text), To_string(round_away));
            Check_text("Frac" + text, Calculated("Frac" + text), Rational::Make(p - trunc * q, q)->Text());
            Check_text("Abs" + text, Calculated("Abs" + text), Rational::Make(p < 0 ? -p : p, q)->Text());
            Check_text("Sign" + text, Calculated("Sign" + text), To_string(p > 0 ? 1 : (p < 0 ? -1 : 0)));
            Check_text("Num" + text, Calculated("Num" + text), To_string(p));
            Check_text("Den" + text, Calculated("Den" + text), To_string(q));
            const std::string pair = text + " < (" + other->Text() + ")";
            const bool less = value->numerator * other->denominator < other->numerator * value->denominator;
            Check_text(pair, Calculated(pair), less ? "1" : "0");
        }
    }

    // Numbers typed with many digits keep all of them: the calculator gives back the exact fraction
    void Test_random_decimals() {
        std::mt19937_64 random(5);
        std::uniform_int_distribution<std::int64_t> digits(-999'999'999'999, 999'999'999'999);
        std::uniform_int_distribution<int> places(0, 12);
        for (int round = 0; round < 300; round++) {
            const std::int64_t mantissa = digits(random);
            const int point = places(random);
            std::string text = std::to_string(mantissa < 0 ? -mantissa : mantissa);
            while (static_cast<int>(text.size()) <= point) {
                text.insert(text.begin(), '0');
            }
            if (point > 0) {
                text.insert(text.end() - point, '.');
            }
            Int power = 1;
            for (int k = 0; k < point; k++) {
                power *= 10;
            }
            const std::string typed = (mantissa < 0 ? "-" : "") + text;
            Check_text(typed, Calculated(typed), Rational::Make(mantissa, power)->Text());
        }
    }

    std::string Matrix_text(const std::vector<std::vector<Int>>& rows) {
        std::string text = "[";
        for (std::size_t r = 0; r < rows.size(); r++) {
            text += r == 0 ? "[" : ", [";
            for (std::size_t c = 0; c < rows[r].size(); c++) {
                text += (c == 0 ? "" : ", ") + To_string(rows[r][c]);
            }
            text += "]";
        }
        return text + "]";
    }

    // The determinant of a whole-number matrix with the Bareiss method (all steps stay whole numbers)
    Int Determinant(std::vector<std::vector<Int>> m) {
        const std::size_t n = m.size();
        Int sign = 1;
        Int previous = 1;
        for (std::size_t k = 0; k + 1 < n; k++) {
            if (m[k][k] == 0) {
                std::size_t swap = k + 1;
                while (swap < n && m[swap][k] == 0) {
                    swap++;
                }
                if (swap == n) {
                    return 0;
                }
                std::swap(m[k], m[swap]);
                sign = -sign;
            }
            for (std::size_t i = k + 1; i < n; i++) {
                for (std::size_t j = k + 1; j < n; j++) {
                    m[i][j] = (m[i][j] * m[k][k] - m[i][k] * m[k][j]) / previous;
                }
            }
            previous = m[k][k];
        }
        return sign * m[n - 1][n - 1];
    }

    // The result text of a line, "= ..." or "(error)"
    std::string Result_or_error(const std::string& input) {
        try {
            return Result(input);
        } catch (const lang::Language_error&) {
            return "(error)";
        }
    }

    // Det, Inv and Linsolve of random whole-number matrices
    void Test_random_matrices() {
        std::mt19937_64 random(31);
        std::uniform_int_distribution<int> entry(-9, 9);
        std::uniform_int_distribution<int> size(1, 5);
        int inverted = 0;
        for (int round = 0; round < 120; round++) {
            const std::size_t n = static_cast<std::size_t>(size(random));
            std::vector<std::vector<Int>> m(n, std::vector<Int>(n));
            std::vector<Int> x(n);
            for (std::size_t r = 0; r < n; r++) {
                for (std::size_t c = 0; c < n; c++) {
                    // Now and then a row that depends on the one before, so the determinant 0 comes up too
                    m[r][c] = r > 0 && round % 7 == 0 ? 2 * m[r - 1][c] : entry(random);
                }
                x[r] = entry(random);
            }
            const std::string a = Matrix_text(m);
            const Int det = Determinant(m);
            Check_text("Det(" + a + ")", Calculated("Det(" + a + ")"), To_string(det));
            std::vector<std::vector<Int>> identity(n, std::vector<Int>(n, 0));
            for (std::size_t k = 0; k < n; k++) {
                identity[k][k] = 1;
            }
            // b = A @ x: Linsolve finds x again
            std::vector<Int> b(n, 0);
            std::string x_text = "[";
            std::string b_text = "[";
            for (std::size_t r = 0; r < n; r++) {
                for (std::size_t c = 0; c < n; c++) {
                    b[r] += m[r][c] * x[c];
                }
                x_text += (r == 0 ? "" : ", ") + To_string(x[r]);
                b_text += (r == 0 ? "" : ", ") + To_string(b[r]);
            }
            x_text += "]";
            b_text += "]";
            if (det != 0) {
                Check_text("Inv(" + a + ") @ A", Result_or_error("Inv(" + a + ") @ " + a), "= " + Matrix_text(identity));
                Check_text("A @ Inv(" + a + ")", Result_or_error(a + " @ Inv(" + a + ")"), "= " + Matrix_text(identity));
                Check_text("Linsolve(" + a + ", " + b_text + ")", Result_or_error("Linsolve(" + a + ", " + b_text + ")"), "= " + x_text);
                inverted++;
            } else {
                Check_text("No inverse: " + a, Result_or_error("Inv(" + a + ")"), "(error)");
            }
        }
        Check("Enough inverted", inverted > 50);
    }

    // Integral and Derivative of random polynomials are exact, and agree with the rules for powers
    void Test_random_calculus() {
        std::mt19937_64 random(17);
        std::uniform_int_distribution<int> coefficient(-9, 9);
        std::uniform_int_distribution<int> degree(0, 7);
        std::uniform_int_distribution<int> halves(-8, 8); // Ends and places in steps of 1/2
        for (int round = 0; round < 80; round++) {
            const int d = degree(random);
            std::vector<Int> c(static_cast<std::size_t>(d) + 1);
            std::string polynomial;
            for (int k = 0; k <= d; k++) {
                c[static_cast<std::size_t>(k)] = coefficient(random);
                polynomial += (k == 0 ? "" : " + ") + std::string("(") + To_string(c[static_cast<std::size_t>(k)]) + ")*x^" + std::to_string(k);
            }
            const Rational a{halves(random), 2};
            const Rational b{halves(random), 2};
            const auto power = [](const Rational& base, int exponent) {
                if (exponent == 0) {
                    return Rational{1, 1}; // 0^0 = 1, as in the calculator
                }
                return *Power(Rational::Make(base.numerator, base.denominator).value(), exponent);
            };
            // The integral: sum of c_k (b^(k+1) - a^(k+1)) / (k + 1)
            Rational integral{0, 1};
            for (int k = 0; k <= d; k++) {
                const Rational top = *Add(power(b, k + 1), power(a, k + 1), true);
                integral = *Add(integral, *Multiply(top, Rational{c[static_cast<std::size_t>(k)], k + 1}, false), false);
            }
            const Rational simple_a = *Rational::Make(a.numerator, a.denominator);
            const Rational simple_b = *Rational::Make(b.numerator, b.denominator);
            const std::string input = "Integral(x=" + simple_a.Text() + ", " + simple_b.Text() + ", " + polynomial + ")";
            Check_text(input, Calculated(input), integral.Text());
            // The derivative at a: sum of k c_k a^(k-1)
            Rational slope{0, 1};
            for (int k = 1; k <= d; k++) {
                slope = *Add(slope, *Multiply(power(a, k - 1), Rational{k * c[static_cast<std::size_t>(k)], 1}, false), false);
            }
            const std::string derivative = "Derivative(x=" + simple_a.Text() + ", " + polynomial + ")";
            Check_text(derivative, Calculated(derivative), slope.Text());
        }
    }
}

namespace {
    // Polynomials made of random fraction roots, some of them twice, with a random factor of complex roots: Roots
    // gives exactly those roots back, the real ones sorted
    void Test_random_roots() {
        std::mt19937_64 random(23);
        std::uniform_int_distribution<int> count(1, 6);
        std::uniform_int_distribution<int> top(-9, 9);
        std::uniform_int_distribution<int> bottom(1, 4);
        std::uniform_int_distribution<int> coin(0, 3);
        for (int round = 0; round < 25; round++) {
            std::vector<Rational> roots;
            std::string polynomial;
            const int n = count(random);
            for (int k = 0; k < n; k++) {
                const Rational root = *Rational::Make(top(random), bottom(random));
                const int times = coin(random) == 0 ? 2 : 1;
                for (int t = 0; t < times; t++) {
                    roots.push_back(root);
                    // (q x - p) has the root p/q
                    polynomial += (polynomial.empty() ? "" : " * ") + std::string("(") + To_string(root.denominator) + "*x - ("
                                + To_string(root.numerator) + "))";
                }
            }
            const bool complex = coin(random) == 0;
            if (complex) {
                polynomial += " * (x^2 + 1)"; // The roots -i and i, after the real ones
            }
            std::ranges::sort(roots, [](const Rational& a, const Rational& b) {
                return a.numerator * b.denominator < b.numerator * a.denominator;
            });
            const std::string input = "Roots(" + polynomial + ")";
            for (std::size_t k = 0; k < roots.size(); k++) {
                Check_text(input + " [" + std::to_string(k) + "]", Calculated(input + "[" + std::to_string(k) + "]"), roots[k].Text());
            }
            Check_text(input + " count", Calculated("Len(" + input + ")"), std::to_string(roots.size() + (complex ? 2 : 0)));
            if (complex) {
                Check_text(input + " -i", Calculated("Im(" + input + "[" + std::to_string(roots.size()) + "])"), "-1");
            }
        }
    }
}

std::vector<Test> Get_random_tests() {
    return {
        Make_test("Random: fractions with + - * / % ^", Test_random_fractions),
        Make_test("Random: functions agree with C++", Test_random_functions),
        Make_test("Random: parts of fractions and comparisons", Test_random_parts),
        Make_test("Random: typed decimals stay exact", Test_random_decimals),
        Make_test("Random: Det, Inv and Linsolve of whole-number matrices", Test_random_matrices),
        Make_test("Random: Integral and Derivative of polynomials", Test_random_calculus),
        Make_test("Random: Roots of polynomials with fraction roots", Test_random_roots),
    };
}
