#include "test_tools.hpp"

#include <format>
#include <memory>
#include <array>
#include <string>
#include <vector>

#include "../language/language_error.hpp"
#include "../language/parser.hpp"
#include "../language/session.hpp"
#include "../number/number_text.hpp"

// Tests for language/evaluator and language/session

using dNumber::Precision;
using lang::Session;
using num::Number;

// "Library-private" functions
namespace {
    const Precision DEFAULT{};    // N = 100, G = 20
    const Precision SMALL{10, 5}; // 15 working digits

    // "= 7" or "≈ 1.267650600…e+30", with the default output settings
    std::string Result(Session& session, std::string_view input, const Precision& precision = DEFAULT) {
        return lang::Result_to_text(session.Calculate(input, precision).value.Get_number(), dNumber::Output_settings{}, precision);
    }

    std::string Result(std::string_view input, const Precision& precision = DEFAULT) {
        Session session;
        return Result(session, input, precision);
    }

    // The error message, marked in the input
    std::string Marked_error(Session& session, std::string_view input, const Precision& precision = DEFAULT) {
        try {
            session.Calculate(input, precision);
        } catch (const lang::Language_error& e) {
            return lang::Mark_in_input(input, e.Get_span(), e.what());
        }
        return "(no error)";
    }

    std::string Marked_error(std::string_view input, const Precision& precision = DEFAULT) {
        Session session;
        return Marked_error(session, input, precision);
    }

    // All places where exactness was lost, each as "position+length: reason"
    std::string Losses(Session& session, std::string_view input, const Precision& precision) {
        std::string text;
        for (const dLanguage::Loss& loss : session.Calculate(input, precision).losses) {
            text += std::format("{}{}+{}: {}", text.empty() ? "" : " | ", loss.span.position, loss.span.length, loss.reason);
        }
        return text;
    }

    std::string Losses(std::string_view input, const Precision& precision) {
        Session session;
        return Losses(session, input, precision);
    }

    const std::string APPROX = "\xE2\x89\x88 "; // "≈ "
    const std::string ROUNDED_RESULT = "The exact result has more than 15 (N + G) digits, so it was rounded";

    void Test_arithmetic() {
        Check_text("1 + 2 * 3", Result("1 + 2 * 3"), "= 7");
        Check_text("(1 + 2) * 3", Result("(1 + 2) * 3"), "= 9");
        Check_text("-2^2", Result("-2^2"), "= -4");
        Check_text("(-2)^2", Result("(-2)^2"), "= 4");
        Check_text("2^3^2", Result("2^3^2"), "= 512");
        Check_text("2^-2", Result("2^-2"), "= 0.25");
        Check_text("0^0", Result("0^0"), "= 1");
        Check_text("1/3", Result("1/3"), "= 0.3333333333" + num::ELLIPSIS + " (1/3)");
        Check_text("1/3*3", Result("1/3*3"), "= 1");
        Check_text("-7 % 3", Result("-7 % 3"), "= 2");
        Check_text("7 % -3", Result("7 % -3"), "= -2");
        Check_text("5.5 % 2", Result("5.5 % 2"), "= 1.5");
        Check_text("1 - -1", Result("1 - -1"), "= 2");
        Check_text("+5", Result("+5"), "= 5");
        Check_text("--5", Result("--5"), "= 5");
        Check_text("0.1 + 0.2", Result("0.1 + 0.2"), "= 0.3");
        Check_text("1.5e10", Result("1.5e10"), "= 1.5e+10");
        Check_text("1.5e8", Result("1.5e8"), "= 150000000");
        Check_text("2E-3", Result("2E-3"), "= 0.002");
        Check_text(".5 + 5.", Result(".5 + 5."), "= 5.5");
        Check_text("1.e2", Result("1.e2"), "= 100");
        Check_text("2^100", Result("2^100"), "= 1.267650600" + num::ELLIPSIS + "e+30");
        Check_text("Brackets around everything", Result("((((7))))"), "= 7");
    }

    void Test_comparisons_and_logic() {
        Check_text("2 < 3", Result("2 < 3"), "= 1");
        Check_text("3 < 3", Result("3 < 3"), "= 0");
        Check_text("3 <= 3", Result("3 <= 3"), "= 1");
        Check_text("4 > 3", Result("4 > 3"), "= 1");
        Check_text("3 >= 4", Result("3 >= 4"), "= 0");
        Check_text("3 == 3", Result("3 == 3"), "= 1");
        Check_text("3 != 3", Result("3 != 3"), "= 0");
        Check_text("1/3*3 == 1", Result("1/3*3 == 1"), "= 1");
        Check_text("0.1 + 0.2 == 0.3", Result("0.1 + 0.2 == 0.3"), "= 1");
        Check_text("Fraction and decimal", Result("1/2 == 0.5"), "= 1");
        Check_text("1 + 1 == 2", Result("1 + 1 == 2"), "= 1");
        Check_text("-1 < -0.5", Result("-1 < -0.5"), "= 1");
        Check_text("!0", Result("!0"), "= 1");
        Check_text("!5", Result("!5"), "= 0");
        Check_text("!-0.5", Result("!-0.5"), "= 0");
        Check_text("!!5", Result("!!5"), "= 1");
        Check_text("1 & 0", Result("1 & 0"), "= 0");
        Check_text("2 & 3 gives 1", Result("2 & 3"), "= 1");
        Check_text("0 | 0", Result("0 | 0"), "= 0");
        Check_text("0 | 7 gives 1", Result("0 | 7"), "= 1");
        Check_text("&& ||", Result("1 && 0 || 1"), "= 1");
        Check_text("Comparison as number", Result("(2 < 3) + (3 < 4)"), "= 2");
        // Only the needed side is calculated, like in C
        Check_text("0 & 1/0", Result("0 & 1/0"), "= 0");
        Check_text("1 | 1/0", Result("1 | 1/0"), "= 1");
        Check_text("1 & 1/0", Marked_error("1 & 1/0"), "1 & 1/0\n    ^^^ Division by zero");
        Check_text("0 | 1/0", Marked_error("0 | 1/0"), "0 | 1/0\n    ^^^ Division by zero");
    }

    void Test_variables() {
        Session session;
        Check_text("x = 5", Result(session, "x = 5"), "= 5");
        Check_text("x * 2", Result(session, "x * 2"), "= 10");
        Check_text("x = x + 1", Result(session, "x = x + 1"), "= 6");
        Check_text("x", Result(session, "x"), "= 6");
        Check_text("x = y = 3", Result(session, "x = y = 3"), "= 3");
        Check_text("x + y", Result(session, "x + y"), "= 6");
        // Names are case-sensitive
        Check_text("X", Marked_error(session, "X + 1"), "X + 1\n^ \"X\" is not defined");
        Check_text("Underscore", Result(session, "_a1 = 2"), "= 2");
        Check_text("Used in the same line", Result(session, "(z = 4) * z"), "= 16");
        Check_text("New value in the same line", Result(session, "(z = 2) + z"), "= 4");
        Check_text("z later", Result(session, "z"), "= 2");
        Check_equal("Variable count", session.Get_variables().values.size(), 4u); // x, y, _a1, z (ans is not a variable)
    }

    void Test_ans() {
        Session session;
        Check_text("No ans yet", Marked_error(session, "ans + 1"), "ans + 1\n^^^ There is no result yet, so ans has no value");
        Check_text("5", Result(session, "5"), "= 5");
        Check_text("ans + 1", Result(session, "ans + 1"), "= 6");
        Check_text("Any case", Result(session, "ANS * Ans"), "= 36");
        Check_text("ans * ans", Result(session, "ans * ans"), "= 1296");
        Check_text("Assignment gives ans", Result(session, "x = 4"), "= 4");
        Check_text("ans", Result(session, "ans"), "= 4");
        Check_text("ans = 3", Marked_error(session, "ans = 3"), "ans = 3\n    ^ ans is the last result and can not be changed");
        Check_text("Ans = 3", Marked_error(session, "(Ans = 3)"), "(Ans = 3)\n     ^ ans is the last result and can not be changed");
        Check_text("ans after the errors", Result(session, "ans"), "= 4");
        Check_text("anss is a normal name", Marked_error(session, "anss"), "anss\n^^^^ \"anss\" is not defined");
    }

    void Test_errors_change_nothing() {
        Session session;
        Result(session, "x = 1");
        Check_text("Error", Marked_error(session, "x = 2 + 1/0"), "x = 2 + 1/0\n        ^^^ Division by zero");
        Check_text("x stays", Result(session, "x"), "= 1");
        Check_text("Error after the assignment", Marked_error(session, "(y = 5) + 1/0"), "(y = 5) + 1/0\n          ^^^ Division by zero");
        Check_text("y not stored", Marked_error(session, "y"), "y\n^ \"y\" is not defined");
        Result(session, "7");
        Check_text("Parse error", Marked_error(session, "x = 3 +"), "x = 3 +\n       ^ The input ends too early, expected a number here");
        Check_text("ans stays", Result(session, "ans"), "= 7");
        Check_text("x still", Result(session, "x"), "= 1");
    }

    void Test_error_positions() {
        Check_text("Not defined", Marked_error("2 + y"), "2 + y\n    ^ \"y\" is not defined");
        Check_text("Division by zero", Marked_error("5 + 1/0"), "5 + 1/0\n    ^^^ Division by zero");
        Check_text("Zero from a calculation", Marked_error("1/(2-2) + 3"), "1/(2-2) + 3\n^^^^^^^ Division by zero");
        Check_text("Modulo by zero", Marked_error("5 % 0"), "5 % 0\n^^^^^ Division by zero (in %)");
        Check_text("0^-1", Marked_error("2 * 0^-1"), "2 * 0^-1\n    ^^^^ Division by zero (0 to a negative power)");
        Check_text("Bracket marked too", Marked_error("2 * (1/0)"), "2 * (1/0)\n    ^^^^^ Division by zero");
        Check_text("No real power", Marked_error("1 + (-2)^0.5"), "1 + (-2)^0.5\n    ^^^^^^^^ A negative number to this power has no real result" + std::string(lang::COMPLEX_RESULTS_HINT));
        Check_text("Too big", Marked_error("1 + 1e9999999999999999"),
                   "1 + 1e9999999999999999\n    ^^^^^^^^^^^^^^^^^^ The number is too big");
        Check_text("Too big power", Marked_error("10^(10^16)"), "10^(10^16)\n^^^^^^^^^^ The number is too big");
        Check_text("No function", Marked_error("1 + f(2)"), "1 + f(2)\n    ^ There is no function \"f\"");
        Check_text("Index of a number", Marked_error("1 + 5[0]"), "1 + 5[0]\n    ^ Only a list has items, this is a number");
        Check_text("Define with an assignment", Marked_error("f(x) := y = x"), "f(x) := y = x\n          ^ A function can not change variables, it only calculates a value");
        Session session;
        Result(session, "x = 2");
        Check_text("Variable call", Marked_error(session, "x(3)"), "x(3)\n^ \"x\" is a variable, not a function");
        // The first error from the left wins, because the left side is calculated first
        Check_text("Two errors", Marked_error("a + 1/0"), "a + 1/0\n^ \"a\" is not defined");
    }

    void Test_losses() {
        // Exact things have no losses
        Check_text("Exact", Losses("1/3 + 1/7", SMALL), "");
        Check_text("Comparison of exact", Losses("1/3 < 1/2", SMALL), "");

        // Only the place where it was lost is marked, not what follows from it
        Check_text("Power", Losses("2^100", SMALL), "0+5: " + ROUNDED_RESULT);
        Check_text("Following", Losses("3 * 2^100 + 1", SMALL), "4+5: " + ROUNDED_RESULT);
        Check_text("Two places", Losses("2^100 - 2^100", SMALL), "0+5: " + ROUNDED_RESULT + " | 8+5: " + ROUNDED_RESULT);
        Check_text("Long product", Losses("123456789 * 987654321", SMALL), "0+21: " + ROUNDED_RESULT);
        Check_text("Long power inside", Losses("1/3^40", SMALL), "2+4: " + ROUNDED_RESULT);
        Check_text("With brackets", Losses("1 + (2^100)", SMALL), "4+7: " + ROUNDED_RESULT);
        Check_text("Comparison", Losses("2^100 > 0", SMALL), "0+5: " + ROUNDED_RESULT);
        Check_text("Long number", Losses("1 + 12345678901234567890", SMALL),
                   "4+20: This number has more than 15 (N + G) digits, so it was rounded");
        // 20 digits, but only 2 of them are not zero: still exact
        Check_text("Long number with zeros", Losses("10000000000000000000", SMALL), "");

        Session session;
        Check_text("Rounded x", Losses(session, "x = 2^100", SMALL), "4+5: " + ROUNDED_RESULT);
        Check_text("x used", Losses(session, "x + 1", SMALL), "0+1: x was already rounded when it got its value");
        Check_text("ans used", Losses(session, "1 + ans", SMALL), "4+3: ans was already rounded");
        Check_text("Not ans", Losses(session, "1 + 1", SMALL), "");
    }

    void Test_exact_flags() {
        Check("2^100 > 0 is not exact", Result("2^100 > 0", SMALL) == APPROX + "1");
        Check("Short-circuit with exact left", Result("0 & 2^100", SMALL) == "= 0");
        Check("Short-circuit with rounded left", Result("2^100 | 0", SMALL) == APPROX + "1");
        Check("! of rounded", Result("!(2^100)", SMALL) == APPROX + "0");
        Check("Negated rounded", Result("-(2^100)", SMALL).starts_with(APPROX));
        Check("Exact zero from rounded", Result("2^100 - 2^100", SMALL) == APPROX + "0");
        Check("Exact with default precision", Result("2^100 - 2^100") == "= 0");
    }

    void Test_why() {
        Session session;
        Check_text("No result", session.Explain_last_result(), "There is no result yet");
        Result(session, "1/3", SMALL);
        Check_text("Exact", session.Explain_last_result(), "The last result is exact");
        Result(session, "5 + 2^100", SMALL);
        Check_text("Rounded", session.Explain_last_result(), "5 + 2^100\n    ^^^^^ " + ROUNDED_RESULT);
        Result(session, "2^100 + 3^100", SMALL);
        Check_text("Two places", session.Explain_last_result(),
                   "2^100 + 3^100\n^^^^^ " + ROUNDED_RESULT + "\n2^100 + 3^100\n        ^^^^^ " + ROUNDED_RESULT);
        // An error does not change it
        Marked_error(session, "1/0", SMALL);
        Check_text("After an error", session.Explain_last_result(), "2^100 + 3^100\n^^^^^ " + ROUNDED_RESULT
                   + "\n2^100 + 3^100\n        ^^^^^ " + ROUNDED_RESULT);
        Result(session, "ans * 2", SMALL);
        Check_text("From ans", session.Explain_last_result(), "ans * 2\n^^^ ans was already rounded");
    }

    void Test_long_calculations() {
        std::string sum = "1";
        for (std::size_t i = 1; i < lang::MAX_TREE_DEPTH; i++) {
            sum += "+1";
        }
        Check_text("1000 ones", Result(sum), "= 1000");
        std::string brackets = "1";
        for (std::size_t i = 1; i < lang::MAX_NESTING; i++) {
            brackets = "(" + brackets + "+1)";
        }
        Check_text("199 brackets", Result(brackets), "= 200");
        std::string signs(150, '-');
        Check_text("150 minus", Result(signs + "1"), "= 1"); // An even count
    }

    // Random trees of + - * / ^ and -, printed with as few brackets as possible. The parser has to read them
    // back to the same tree, so the result must be the same as calculating the tree directly.
    struct Random_expression {
        std::string text;
        int strength = 0; // How strongly the outermost operator binds: 1 + -, 2 * /, 3 unary -, 4 ^, 5 a number
        std::function<Number()> calculate;
    };

    Random_expression Make_random_expression(std::mt19937_64& random, int depth) {
        if (depth == 0 || Random_int(random, 0, 3) == 0) {
            const std::int64_t value = Random_int(random, 0, 20);
            return Random_expression{std::to_string(value), 5, [value] { return Number::From_int(value); }};
        }
        const std::int64_t kind = Random_int(random, 0, 5);
        if (kind == 5) {
            Random_expression inner = Make_random_expression(random, depth - 1);
            // "-x" needs brackets around x when x binds weaker than the sign: -(1+2)
            const std::string inner_text = inner.strength < 3 ? "(" + inner.text + ")" : inner.text;
            return Random_expression{"-" + inner_text, 3, [inner] { return num::Negate(inner.calculate()); }};
        }
        if (kind == 4) {
            // a ^ e with a small whole exponent. The base needs brackets unless it is a number: (-2)^2, (1+2)^2.
            Random_expression base = Make_random_expression(random, depth - 1);
            const std::int64_t exponent = Random_int(random, -2, 3);
            const std::string base_text = base.strength < 5 ? "(" + base.text + ")" : base.text;
            return Random_expression{base_text + "^" + std::to_string(exponent), 4, [base, exponent] {
                return num::Power(base.calculate(), Number::From_int(exponent), DEFAULT);
            }};
        }
        static const std::array<std::string, 4> SYMBOLS = {"+", "-", "*", "/"};
        Random_expression left = Make_random_expression(random, depth - 1);
        Random_expression right = Make_random_expression(random, depth - 1);
        const int strength = kind < 2 ? 1 : 2;
        // Left to right: the left side needs brackets if it binds weaker, the right side also if it binds the same.
        // A sign on the right needs none: "1 - -2", "2 * -3".
        const std::string left_text = left.strength < strength ? "(" + left.text + ")" : left.text;
        const bool right_needs = right.strength < strength || (right.strength == strength);
        const std::string right_text = right_needs ? "(" + right.text + ")" : right.text;
        const auto operation = kind;
        return Random_expression{left_text + " " + SYMBOLS[static_cast<std::size_t>(kind)] + " " + right_text, strength,
            [left, right, operation] {
                const Number a = left.calculate();
                const Number b = right.calculate();
                switch (operation) {
                    case 0: return num::Add(a, b, DEFAULT);
                    case 1: return num::Subtract(a, b, DEFAULT);
                    case 2: return num::Multiply(a, b, DEFAULT);
                    default: return num::Divide(a, b, DEFAULT);
                }
            }};
    }

    void Test_random_expressions(std::mt19937_64& random) {
        for (int i = 0; i < 300; i++) {
            const Random_expression expression = Make_random_expression(random, 4);
            std::string expected_error;
            Number expected;
            try {
                expected = expression.calculate();
            } catch (const std::exception& e) {
                expected_error = e.what();
            }
            Session session;
            if (!expected_error.empty()) {
                Check_error(expression.text, expected_error, [&] { session.Calculate(expression.text, DEFAULT); });
                continue;
            }
            const Number actual = session.Calculate(expression.text, DEFAULT).value.Get_number();
            if (num::Compare(actual, expected) != 0 || actual.Is_exact() != expected.Is_exact()) {
                throw std::runtime_error(expression.text + " gives " + lang::Result_to_text(actual, {}, DEFAULT)
                                         + ", expected " + lang::Result_to_text(expected, {}, DEFAULT));
            }
        }
    }

    // Comparisons and logic against C++ with whole numbers
    void Test_random_logic(std::mt19937_64& random) {
        static const std::array<std::string, 6> COMPARISONS = {"<", ">", "<=", ">=", "==", "!="};
        for (int i = 0; i < 300; i++) {
            const std::int64_t a = Random_int(random, -3, 3);
            const std::int64_t b = Random_int(random, -3, 3);
            const std::int64_t c = Random_int(random, -3, 3);
            const std::size_t first = static_cast<std::size_t>(Random_int(random, 0, 5));
            const std::size_t second = static_cast<std::size_t>(Random_int(random, 0, 5));
            const bool use_and = Random_int(random, 0, 1) == 0;
            const bool negate = Random_int(random, 0, 1) == 0;
            const auto compare = [](std::size_t which, std::int64_t x, std::int64_t y) {
                switch (which) {
                    case 0: return x < y;
                    case 1: return x > y;
                    case 2: return x <= y;
                    case 3: return x >= y;
                    case 4: return x == y;
                    default: return x != y;
                }
            };
            // "!(a < b) & b >= c": the second comparison binds stronger than & and |
            const std::string text = std::format("{}({} {} {}) {} {} {} {}", negate ? "!" : "", a, COMPARISONS[first], b,
                                                 use_and ? "&" : "|", b, COMPARISONS[second], c);
            const bool left = negate != compare(first, a, b);
            const bool right = compare(second, b, c);
            const bool expected = use_and ? (left && right) : (left || right);
            Check_text(text, Result(text), expected ? "= 1" : "= 0");
            // Truth of any number: only 0 is false
            Check_text(std::format("!{}", a), Result(std::format("!({})", a)), a == 0 ? "= 1" : "= 0");
        }
    }
}

std::vector<Test> Get_evaluator_tests() {
    return {
        Make_test("Evaluator: arithmetic", Test_arithmetic),
        Make_test("Evaluator: comparisons and logic", Test_comparisons_and_logic),
        Make_test("Evaluator: variables", Test_variables),
        Make_test("Evaluator: ans", Test_ans),
        Make_test("Evaluator: errors change nothing", Test_errors_change_nothing),
        Make_test("Evaluator: error positions", Test_error_positions),
        Make_test("Evaluator: where exactness was lost", Test_losses),
        Make_test("Evaluator: exact flags", Test_exact_flags),
        Make_test("Evaluator: /why text", Test_why),
        Make_test("Evaluator: long calculations", Test_long_calculations),
        Make_random_test("Evaluator: random expressions", Test_random_expressions),
        Make_random_test("Evaluator: random comparisons and logic", Test_random_logic),
    };
}
