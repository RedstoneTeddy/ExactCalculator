#include "test_tools.hpp"

#include <string>
#include <vector>

#include "../language/language_error.hpp"
#include "../language/parser.hpp"

// Tests for language/parser

// "Library-private" functions
namespace {
    std::string Tree(std::string_view input) {
        return lang::Tree_to_text(*lang::Parse(input));
    }

    // The error message, marked in the input: "5 + * 3\n    ^ Expected a number here"
    std::string Marked_error(std::string_view input) {
        try {
            lang::Parse(input);
        } catch (const lang::Language_error& e) {
            return lang::Mark_in_input(input, e.Get_span(), e.what());
        }
        return "(no error)";
    }

    std::string Repeat(std::string_view text, std::size_t count) {
        std::string result;
        for (std::size_t i = 0; i < count; i++) {
            result += text;
        }
        return result;
    }

    void Test_order_of_operators() {
        Check_text("Plan example", Tree("x = 2 + 3 * f(4)"), "Assign(x, Add(2, Multiply(3, Call(f, 4))))");
        Check_text("1 + 2 * 3", Tree("1 + 2 * 3"), "Add(1, Multiply(2, 3))");
        Check_text("1 * 2 + 3", Tree("1 * 2 + 3"), "Add(Multiply(1, 2), 3)");
        Check_text("Left to right -", Tree("1 - 2 - 3"), "Subtract(Subtract(1, 2), 3)");
        Check_text("Left to right /", Tree("8 / 4 / 2"), "Divide(Divide(8, 4), 2)");
        Check_text("% like *", Tree("5 % 3 / 2"), "Divide(Modulo(5, 3), 2)");
        Check_text("Brackets", Tree("(1 + 2) * 3"), "Multiply(Add(1, 2), 3)");
        Check_text("Double brackets", Tree("((1))"), "1");
        Check_text("Right side brackets", Tree("1 - (2 - 3)"), "Subtract(1, Subtract(2, 3))");
    }

    void Test_power_and_signs() {
        Check_text("Right to left ^", Tree("2^3^2"), "Power(2, Power(3, 2))");
        Check_text("-2^2", Tree("-2^2"), "Negate(Power(2, 2))");
        Check_text("(-2)^2", Tree("(-2)^2"), "Power(Negate(2), 2)");
        Check_text("2^-3", Tree("2^-3"), "Power(2, Negate(3))");
        Check_text("2^-3^2", Tree("2^-3^2"), "Power(2, Negate(Power(3, 2)))");
        Check_text("-2^-2", Tree("-2 ^ -2"), "Negate(Power(2, Negate(2)))");
        Check_text("-x*y", Tree("-x*y"), "Multiply(Negate(x), y)");
        Check_text("2*-3", Tree("2 * -3"), "Multiply(2, Negate(3))");
        Check_text("1 - -1", Tree("1 - -1"), "Subtract(1, Negate(1))");
        Check_text("1--1", Tree("1--1"), "Subtract(1, Negate(1))");
        Check_text("--5", Tree("--5"), "Negate(Negate(5))");
        Check_text("+5", Tree("+5"), "Plus(5)");
        Check_text("!!x", Tree("!!x"), "Not(Not(x))");
        Check_text("!x^2", Tree("!x^2"), "Not(Power(x, 2))");
        Check_text("x^2[0]", Tree("x^y[0]"), "Power(x, Index(y, 0))");
    }

    void Test_comparisons_and_logic() {
        Check_text("< below +", Tree("1 + 2 < 3 * 4"), "Less(Add(1, 2), Multiply(3, 4))");
        Check_text("== below <", Tree("a < b == c > d"), "Equal(Less(a, b), Greater(c, d))");
        Check_text("& below ==", Tree("a == b & c != d"), "And(Equal(a, b), Not_equal(c, d))");
        Check_text("| below &", Tree("a | b & c"), "Or(a, And(b, c))");
        Check_text("| left to right", Tree("a | b | c"), "Or(Or(a, b), c)");
        Check_text("& left to right", Tree("a & b & c"), "And(And(a, b), c)");
        Check_text("! is strong", Tree("!x == 0"), "Equal(Not(x), 0)");
        Check_text("<= >=", Tree("(a <= b) >= c"), "Greater_equal(Less_equal(a, b), c)");
        Check_text("&& ||", Tree("a && b || c"), "Or(And(a, b), c)");
    }

    void Test_assign_calls_lists() {
        Check_text("Assign", Tree("x = 1 + 2"), "Assign(x, Add(1, 2))");
        Check_text("Right to left =", Tree("x = y = 3"), "Assign(x, Assign(y, 3))");
        Check_text("= is weakest", Tree("x = a | b"), "Assign(x, Or(a, b))");
        Check_text("= inside brackets", Tree("(x = 2) * x"), "Multiply(Assign(x, 2), x)");
        Check_text("== is not =", Tree("x == 3"), "Equal(x, 3)");
        Check_text("Call", Tree("f(1, g(2), 3)"), "Call(f, 1, Call(g, 2), 3)");
        Check_text("No arguments", Tree("Random()"), "Call(Random)");
        Check_text("Loop syntax", Tree("Sum(i=1, 5, i^2)"), "Call(Sum, Assign(i, 1), 5, Power(i, 2))");
        Check_text("List", Tree("[1, 2 + 3, x]"), "List(1, Add(2, 3), x)");
        Check_text("Empty list", Tree("[]"), "List()");
        Check_text("Nested list", Tree("[[1, 2], [3]]"), "List(List(1, 2), List(3))");
        Check_text("Index", Tree("[1, 2][0]"), "Index(List(1, 2), 0)");
        Check_text("Index twice", Tree("x[0][-1]"), "Index(Index(x, 0), Negate(1))");
        Check_text("Index of a call", Tree("f(2)[1]"), "Index(Call(f, 2), 1)");
        Check_text("Define", Tree("f(x, y) := x*y + 2"), "Define(f, x, y, Add(Multiply(x, y), 2))");
        Check_text("Define without parameters", Tree("f() := 5"), "Define(f, 5)");
        Check_text("Define with =", Tree("f(x) := y = x"), "Define(f, x, Assign(y, x))");
    }

    void Test_spans() {
        const auto tree = lang::Parse("1 + (2 * 3)");
        Check_equal("Root position", tree->span.position, 0u);
        Check_equal("Root length", tree->span.length, 11u);
        Check_equal("Operator", tree->operator_span.position, 2u);
        // The brackets belong to the expression inside them
        Check_equal("Right position", tree->children[1]->span.position, 4u);
        Check_equal("Right length", tree->children[1]->span.length, 7u);
        Check_equal("Right operator", tree->children[1]->operator_span.position, 7u);

        const auto call = lang::Parse("  Sqrt(2, x)  ");
        Check_equal("Call position", call->span.position, 2u);
        Check_equal("Call length", call->span.length, 10u);
        Check_equal("Call name length", call->operator_span.length, 4u);

        const auto negative = lang::Parse("-x");
        Check_equal("Unary length", negative->span.length, 2u);
        Check_equal("Depth of -x", negative->depth, 2u);
        Check_equal("Depth of 1", lang::Parse("1")->depth, 1u);
        Check_equal("Depth of 1+2*3", lang::Parse("1+2*3")->depth, 3u);
    }

    void Test_errors() {
        Check_text("Plan example", Marked_error("5 + * 3"), "5 + * 3\n    ^ Expected a number here");
        Check_text("Empty", Marked_error(""), "\n^ The input is empty");
        Check_text("Spaces", Marked_error("   "), "   \n   ^ The input is empty");
        Check_text("Ends early", Marked_error("1 +"), "1 +\n   ^ The input ends too early, expected a number here");
        Check_text("Not closed", Marked_error("(1 + 2"), "(1 + 2\n^ This bracket is never closed");
        Check_text("Inner not closed", Marked_error("((1 + 2)"), "((1 + 2)\n^ This bracket is never closed");
        Check_text("Call not closed", Marked_error("f(1, 2"), "f(1, 2\n ^ This bracket is never closed");
        Check_text("No opening", Marked_error("1 + 2)"), "1 + 2)\n     ^ This bracket has no opening bracket");
        Check_text("No opening ]", Marked_error("1]"), "1]\n ^ This bracket has no opening bracket");
        Check_text("Wrong closing", Marked_error("(1 + 2]"), "(1 + 2]\n      ^ Expected \")\" here");
        Check_text("Wrong closing ]", Marked_error("[1, 2)"), "[1, 2)\n     ^ Expected \"]\" here");
        Check_text("Empty brackets", Marked_error("2 * ()"), "2 * ()\n     ^ Empty brackets, expected a number here");
        Check_text("Empty index", Marked_error("x[]"), "x[]\n  ^ The index is missing");
    }

    void Test_missing_operators() {
        Check_text("2 3", Marked_error("2 3"), "2 3\n  ^ Missing operator before this (like + or *)");
        Check_text("x y", Marked_error("x y"), "x y\n  ^ Missing operator before this (like + or *)");
        Check_text("2 (3)", Marked_error("2 (3)"), "2 (3)\n  ^ Missing operator before this (like + or *)");
        Check_text("(2)(3)", Marked_error("(2)(3)"), "(2)(3)\n   ^ Missing operator before this (like + or *)");
        Check_text("f(1)(2)", Marked_error("f(1)(2)"), "f(1)(2)\n    ^ Missing operator before this (like + or *)");
        Check_text("Inside brackets", Marked_error("(1 2)"), "(1 2)\n   ^ Missing operator before this (like + or *)");
        Check_text("Inside a call", Marked_error("f(1 2)"), "f(1 2)\n    ^ Missing operator before this (like + or *)");
        Check_text("Comma outside", Marked_error("1, 2"), "1, 2\n ^ A comma only separates arguments or list items");
        Check_text("Comma at the end", Marked_error("f(1,)"), "f(1,)\n    ^ Expected a number here");
        Check_text("Comma first", Marked_error("f(,1)"), "f(,1)\n  ^ Expected a number here");
        Check_text("Two commas", Marked_error("[1,,2]"), "[1,,2]\n   ^ Expected a number here");
        Check_text("Operator at the start", Marked_error("* 2"), "* 2\n^ Expected a number here");
        Check_text("Closing first", Marked_error(")"), ")\n^ Expected a number here");
        Check_text("Second =", Marked_error("1 + (x = 2 = )"), "1 + (x = 2 = )\n         ^ Only a name can get a value (use == to compare)");
    }

    void Test_wrong_assign_and_define() {
        Check_text("Number = ", Marked_error("2 = 3"), "2 = 3\n^ Only a name can get a value (use == to compare)");
        Check_text("Sum = ", Marked_error("x + 1 = 3"), "x + 1 = 3\n^^^^^ Only a name can get a value (use == to compare)");
        Check_text("Call = ", Marked_error("f(x) = 3"), "f(x) = 3\n^^^^ Only a name can get a value (use == to compare)");
        Check_text("Item = ", Tree("x[0] = 1"), "Assign(x, 1, 0)");
        Check_text("Item in an item = ", Tree("x[1][i + 1] = y = 2"), "Assign(x, Assign(y, 2), 1, Add(i, 1))");
        Check_text("Item of no variable", Marked_error("[1, 2][0] = 1"),
                   "[1, 2][0] = 1\n^^^^^^^^^ Only an item of a variable can be changed, like x[0] = 1");
        Check_text("Item of a call", Marked_error("f(2)[0] = 1"),
                   "f(2)[0] = 1\n^^^^^^^ Only an item of a variable can be changed, like x[0] = 1");
        Check_text("x = ", Marked_error("x ="), "x =\n   ^ The input ends too early, expected a number here");
        Check_text("Name := ", Marked_error("x := 5"), "x := 5\n^ Write a function like f(x) := x^2");
        Check_text("Sum := ", Marked_error("1 + f(x) := 3"), "1 + f(x) := 3\n^^^^^^^^ Write a function like f(x) := x^2");
        Check_text("Number parameter", Marked_error("f(1) := 5"), "f(1) := 5\n  ^ A parameter must be a name");
        Check_text("Twice", Marked_error("f(x, y, x) := 1"), "f(x, y, x) := 1\n        ^ The parameter \"x\" is used twice");
        Check_text("No body", Marked_error("f(x) :="), "f(x) :=\n     ^^ The function has no body after \":=\"");
        Check_text("Two :=", Marked_error("f(x) := g(x) := 1"),
                   "f(x) := g(x) := 1\n             ^^ A function can only be defined at the start of the line, like f(x) := x^2");
        Check_text(":= in brackets", Marked_error("(f(x) := 1)"), "(f(x) := 1)\n      ^^ A function can only be defined at the start of the line, like f(x) := x^2");
    }

    void Test_chained_comparisons() {
        Check_text("<<", Marked_error("1 < x < 3"), "1 < x < 3\n      ^ Comparisons can not be chained, write (a < b) & (b < c)");
        Check_text("< <=", Marked_error("1 < x <= 3"), "1 < x <= 3\n      ^^ Comparisons can not be chained, write (a < b) & (b < c)");
        Check_text("== !=", Marked_error("a == b != c"), "a == b != c\n       ^^ Comparisons can not be chained, write (a < b) & (b < c)");
        // With brackets it is allowed
        Check_text("Brackets", Tree("(1 < x) < 3"), "Less(Less(1, x), 3)");
    }

    void Test_limits() {
        const std::size_t nesting = lang::MAX_NESTING;
        // The whole line counts as one level, so MAX_NESTING - 1 brackets are allowed
        Check_text("Deep brackets", Tree(Repeat("(", nesting - 1) + "1" + Repeat(")", nesting - 1)), "1");
        Check_error("Too deep brackets", "Too many brackets", [&] {
            lang::Parse(Repeat("(", nesting) + "1" + Repeat(")", nesting));
        });
        Check_error("10000 brackets", "Too many brackets", [] {
            lang::Parse(Repeat("(", 10000) + "1" + Repeat(")", 10000));
        });
        Check_error("10000 not closed", "Too many brackets", [] { lang::Parse(Repeat("(", 10000)); });
        Check_error("Many signs", "Too many brackets", [] { lang::Parse(Repeat("-", 10000) + "1"); });
        Check_error("Many ^", "Too many brackets", [] { lang::Parse(Repeat("2^", 10000) + "2"); });
        Check_error("Many lists", "Too many brackets", [] { lang::Parse(Repeat("[", 10000)); });
        Check_error("Many calls", "Too many brackets", [] { lang::Parse(Repeat("f(", 10000)); });
        Check_error("Many =", "Too many brackets", [] { lang::Parse(Repeat("x=", 10000) + "1"); });
        Check_text("Some signs", Tree(Repeat("-", 100) + "1").substr(0, 14), "Negate(Negate(");

        // 1000 levels of tree: "1+1+...+1" with 1000 ones has 999 additions and 1000 levels
        const std::string long_sum = "1" + Repeat("+1", lang::MAX_TREE_DEPTH - 1);
        Check_equal("Long sum depth", lang::Parse(long_sum)->depth, lang::MAX_TREE_DEPTH);
        Check_error("Too long sum", "The calculation is too long", [&] { lang::Parse(long_sum + "+1"); });
        Check_error("100000 terms", "The calculation is too long", [] { lang::Parse("1" + Repeat("*1", 100000)); });
        // Wide is fine, only deep is limited
        Check(">1000 items in a list", lang::Parse("[" + Repeat("1,", 5000) + "1]")->children.size() == 5001);
    }
}

std::vector<Test> Get_parser_tests() {
    return {
        Make_test("Parser: order of operators", Test_order_of_operators),
        Make_test("Parser: power and signs", Test_power_and_signs),
        Make_test("Parser: comparisons and logic", Test_comparisons_and_logic),
        Make_test("Parser: assign, calls, lists, define", Test_assign_calls_lists),
        Make_test("Parser: positions", Test_spans),
        Make_test("Parser: errors", Test_errors),
        Make_test("Parser: missing operators", Test_missing_operators),
        Make_test("Parser: wrong assign and define", Test_wrong_assign_and_define),
        Make_test("Parser: chained comparisons", Test_chained_comparisons),
        Make_test("Parser: limits", Test_limits),
    };
}
