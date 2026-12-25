#include "test_tools.hpp"

#include <chrono>
#include <string>
#include <vector>

#include "../language/console.hpp"
#include "../language/session_file.hpp"
#include "calculation_tools.hpp"

// Tests for lists (docs/PLAN.md, section 5.3): [...], indexing, item by item math, and the list functions

using namespace calculation_tests;

// "Library-private" functions
namespace {
    // Runs the lines one after the other in one session; the result of the last one
    std::string Result_after(const std::vector<std::string>& lines, const Precision& precision = DEFAULT) {
        Session session(SEED);
        std::string last;
        for (const std::string& line : lines) {
            last = lang::Result_to_text(session.Calculate(line, precision).value, dNumber::Output_settings{}, precision);
        }
        return last;
    }

    void Test_literals_and_index() {
        Check_text("List", Result("[1, 2, 3]"), "= [1, 2, 3]");
        Check_text("Empty", Result("[]"), "= []");
        Check_text("Calculated items", Result("[1 + 1, 2^3, -1/2]"), "= [2, 8, -0.5]");
        Check_text("Lists in lists", Result("[[1, 2], 3, []]"), "= [[1, 2], 3, []]");
        Check_text("Index", Result_after({"x = [5, 1, 2, 8]", "x[0]"}), "= 5");
        Check_text("From the end", Result_after({"x = [5, 1, 2, 8]", "x[-1]"}), "= 8");
        Check_text("First from the end", Result_after({"x = [5, 1, 2, 8]", "x[-4]"}), "= 5");
        Check_text("Index of a literal", Result("[5, 6][1]"), "= 6");
        Check_text("Inner list", Result("[[1, 2], [3, 4]][1][0]"), "= 3");
        Check_text("List of indices", Result_after({"x = [5, 1, 2, 8]", "x[[0, 2, -1]]"}), "= [5, 2, 8]");
        Check_text("Calculated index", Result_after({"x = [5, 1, 2, 8]", "x[Len(x) - 1]"}), "= 8");
        Check_text("Item of a function result", Result("Sort([3, 1, 2])[0]"), "= 1");

        Check_text("Outside", Marked_error("[1, 2, 3][3]"),
                   "[1, 2, 3][3]\n          ^ This index is outside the list: it has 3 items, from 0 to 2 (or -3 to -1 from the end)");
        Check("Outside from the end", Marked_error("[1, 2, 3][-4]").starts_with("[1, 2, 3][-4]\n          ^^ This index is outside"));
        Check("Huge index", Marked_error("[1][10^30]").starts_with("[1][10^30]\n    ^^^^^ This index is outside"));
        Check_text("Empty list", Marked_error("[][0]"), "[][0]\n   ^ The list is empty, it has no items");
        Check_text("Not whole", Marked_error("[1, 2][1/2]"), "[1, 2][1/2]\n       ^^^ An index must be a whole number");
        Check_text("A number has no items", Marked_error("x = 5[0]"), "x = 5[0]\n    ^ Only a list has items, this is a number");
        Check_text("Rounded index", Result("[10, 20][Round(E/2) - 1]"), APPROX + "10");
        Check_text("Exact index", Result("[10, 20][Round(Sqrt(2)) - 1]"), "= 10");
    }

    void Test_change_items() {
        Check_text("One item", Result_after({"x = [5, 1, 2]", "x[0] = 7"}), "= [7, 1, 2]");
        Check_text("Stored", Result_after({"x = [5, 1, 2]", "x[0] = 7", "x"}), "= [7, 1, 2]");
        Check_text("From the end", Result_after({"x = [5, 1, 2]", "x[-1] = 9", "x"}), "= [5, 1, 9]");
        Check_text("Calculated", Result_after({"x = [5, 1, 2]", "x[Len(x) - 2] = x[0] * 2", "x"}), "= [5, 10, 2]");
        Check_text("Item in an item", Result_after({"x = [[1, 2], 3]", "x[0][1] = 8", "x"}), "= [[1, 8], 3]");
        Check_text("A list as item", Result_after({"x = [1, 2]", "x[1] = [3, 4]", "x"}), "= [1, [3, 4]]");
        Check_text("ans is the list", Result_after({"x = [1, 2]", "x[1] = 5", "ans"}), "= [1, 5]");
        Check_text("Other copies stay", Result_after({"x = [1, 2]", "y = x", "x[0] = 9", "y"}), "= [1, 2]");
        Check_text("Twice in one line", Result_after({"x = [1, 2]", "(x[0] = 3) + (x[1] = 4)", "x"}), "= [3, 4]");
        Check_text("New in this line", Result_after({"z = [0, 0, 0]", "Sum(k=0, 2, z[k] = k^2)", "z"}), "= [0, 1, 4]");
        Check_text("Rounded index", Result_after({"x = [1, 2]", "x[Round(E/2) - 1] = 5"}), APPROX + "[5, 2]");
        Check_text("Rounded value", Result_after({"x = [1, 2]", "x[0] = E"}, SMALL), APPROX + "[2.718281828" + num::ELLIPSIS + ", 2]");
        Check_text("Exact form", Result_after({"x = [1, 2]", "x[0] = Sqrt(2)"}, SMALL), "= [1.414213562" + num::ELLIPSIS + " (Sqrt(2)), 2]");

        Check_text("Not defined", Marked_error("q[0] = 1"), "q[0] = 1\n^ \"q\" is not defined");
        Check_text("A number", Marked_error("ans[0] = 1"), "ans[0] = 1\n       ^ ans is the last result and can not be changed");
        Session session(SEED);
        session.Calculate("n = 5", DEFAULT);
        session.Calculate("x = [[1], 2]", DEFAULT);
        session.Calculate("f(t) := t", DEFAULT);
        const auto error = [&](std::string_view input) {
            try {
                session.Calculate(input, DEFAULT);
            } catch (const lang::Language_error& e) {
                return lang::Mark_in_input(input, e.Get_span(), e.what());
            }
            return std::string("(no error)");
        };
        Check_text("Number", error("n[0] = 1"), "n[0] = 1\n^ Only a list has items, n is a number");
        Check_text("Item is a number", error("x[1][0] = 1"), "x[1][0] = 1\n  ^ Only a list has items, this item is a number");
        Check_text("Outside", error("x[2] = 1"),
                   "x[2] = 1\n  ^ This index is outside the list: it has 2 items, from 0 to 1 (or -2 to -1 from the end)");
        Check_text("Not whole", error("x[1/2] = 1"), "x[1/2] = 1\n  ^^^ An index must be a whole number");
        Check_text("Several indices", error("x[[0, 1]] = 1"), "x[[0, 1]] = 1\n  ^^^^^^ Change one item at a time, like x[0] = 1");
        Check_text("Function", error("f[0] = 1"), "f[0] = 1\n^ f is a function, write f(t)");
        Check_text("Loop variable", error("Sum(k=1, 2, k[0] = 1)"),
                   "Sum(k=1, 2, k[0] = 1)\n            ^ Only a variable can be changed, k is a loop variable or parameter");
        Check_text("Loop start", error("Sum(k[0]=1, 2, k)"), "Sum(k[0]=1, 2, k)\n    ^^^^^^ Write the first argument like k=1: Sum(k=a, b, f)");
        Check_text("Not in a function", error("g(v) := v[0] = 1"),
                   "g(v) := v[0] = 1\n             ^ A function can not change variables, it only calculates a value");
        Check_text("Unchanged after errors", lang::Result_to_text(session.Get_variables().values.at("x"), {}, DEFAULT), "= [[1], 2]");
    }

    void Test_item_by_item() {
        Check_text("List and list", Result("[1, 2] + [3, 4]"), "= [4, 6]");
        Check_text("List and number", Result("[1, 2, 3] * 2"), "= [2, 4, 6]");
        Check_text("Number and list", Result("1 / [1, 2, 4]"), "= [1, 0.5, 0.25]");
        Check_text("Power", Result("2^[1, 2, 3]"), "= [2, 4, 8]");
        Check_text("Power of a list", Result("[1, 2, 3]^2"), "= [1, 4, 9]");
        Check_text("Modulo", Result("[7, -7] % 3"), "= [1, 2]");
        Check_text("Negate", Result("-[1, -2]"), "= [-1, 2]");
        Check_text("Not", Result("![0, 2]"), "= [1, 0]");
        Check_text("Comparison", Result("[1, 2, 3] < 2"), "= [1, 0, 0]");
        Check_text("Equal", Result("[1, 2] == [1, 3]"), "= [1, 0]");
        Check_text("And", Result("[1, 0, 1] & [1, 1, 0]"), "= [1, 0, 0]");
        Check_text("Or with a number", Result("[1, 0] | 0"), "= [1, 0]");
        Check_text("Short circuit stays", Result("0 & [1, 1/0]"), "= 0");
        Check_text("Lists in lists", Result("[[1, 2], 3] * 10"), "= [[10, 20], 30]");
        Check_text("Lists in lists with a list", Result("[[1, 2], 3] + [1, 2]"), "= [[2, 3], 5]");
        Check_text("Empty", Result("[] * 5"), "= []");

        Check_text("Different lengths", Marked_error("[1, 2] + [1, 2, 3]"),
                   "[1, 2] + [1, 2, 3]\n^^^^^^^^^^^^^^^^^^ The lists do not have the same length: 2 items and 3 items");
        Check_text("Error in one item", Marked_error("1 / [1, 0]"), "1 / [1, 0]\n^^^^^^^^^^ Division by zero");

        Check_text("Functions", Result("Sqrt([4, 9, 1/4])"), "= [2, 3, 0.5]");
        Check_text("Two lists", Result("Round([1.25, 5.678], [1, 2])"), "= [1.3, 5.68]");
        Check_text("List and number", Result("Choose(4, [0, 1, 2])"), "= [1, 4, 6]");
        Check_text("Error marks the argument", Marked_error("Fac([3, 2.5])"), "Fac([3, 2.5])\n    ^^^^^^^^ Fac needs a whole number from 0 to 10000000 here");
        Check_text("Lengths in a call", Marked_error("Round([1, 2], [1, 2, 3])"),
                   "Round([1, 2], [1, 2, 3])\n              ^^^^^^^^^ The lists do not have the same length: 2 items and 3 items");
        Session session(SEED);
        const lang::Value dice = session.Calculate("RandomInt(1, [6, 6, 6])", DEFAULT).value;
        Check("Three random numbers", dice.Is_list() && dice.Get_items().size() == 3);
    }

    void Test_list_functions() {
        Check_text("Len", Result("Len([5, 1, 2])"), "= 3");
        Check_text("Len of nothing", Result("Len([])"), "= 0");
        Check_text("A list is one item", Result("Len([[1, 2], 3])"), "= 2");
        Check_text("Len of a number", Marked_error("Len(5)"), "Len(5)\n    ^ Len needs a list, this is a number");
        Check_text("Sum", Result("Sum([1, 2, 3])"), "= 6");
        Check_text("Sum of nothing", Result("Sum([])"), "= 0");
        Check_text("Prod", Result("Prod([2, 3, 4])"), "= 24");
        Check_text("Prod of nothing", Result("Prod([])"), "= 1");
        Check_text("Sum of a number", Marked_error("Sum(5)"), "Sum(5)\n    ^ Sum needs a list, or 3 arguments: Sum(k=a, b, f)");
        Check_text("Loop with lists", Result("Sum(k=1, 3, [k, k^2])"), "= [6, 14]");
        Check_text("Avg", Result("Avg([1, 2, 6])"), "= 3");
        Check_text("Avg exact", Result("Avg(1, 2)"), "= 1.5");
        Check_text("Avg of nothing", Marked_error("Avg([])"), "Avg([])\n    ^^ Avg needs at least one number, the list is empty");
        Check_text("Median odd", Result("Median([5, 1, 3])"), "= 3");
        Check_text("Median even", Result("Median([1, 2, 3, 10])"), "= 2.5");
        Check_text("Sort", Result("Sort([3, 1/2, -2, 1])"), "= [-2, 0.5, 1, 3]");
        Check_text("Sort numbers", Result("Sort(3, 1, 2)"), "= [1, 2, 3]");
        Check_text("Sort nothing", Result("Sort([])"), "= []");
        Check_text("Sort rounded", Result("Sort([2, Ln(2)])", SMALL), APPROX + "[0.6931471806" + num::ELLIPSIS + ", 2]");
        Check_text("Sort exact forms", Result("Sort([2, Sqrt(2), Pi/2])", SMALL), "= [1.414213562" + num::ELLIPSIS + " (Sqrt(2)), 1.570796327"
                   + num::ELLIPSIS + " (Pi/2), 2]");

        Check_text("Max of a list", Result("Max([4, -1, 7])"), "= 7");
        Check_text("Min of a list", Result("Min([4, -1, 7])"), "= -1");
        Check_text("One item", Result("Max([4])"), "= 4");
        Check_text("Gcd of a list", Result("Gcd([12, 18, 27])"), "= 3");
        Check_text("Lcm of a list", Result("Lcm([2, 3, 4])"), "= 12");
        Check_text("Max of nothing", Marked_error("Max([])"), "Max([])\n    ^^ Max needs at least one number, the list is empty");
        Check_text("Lists in a list", Marked_error("Max([1, [2]])"), "Max([1, [2]])\n    ^^^^^^^^ Max needs a list of numbers, not lists in a list");
        Check_text("List and numbers", Marked_error("Max([1, 2], 3)"),
                   "Max([1, 2], 3)\n    ^^^^^^ Max takes numbers, or one list: Max([1, 2, 3])");
        Check_text("Error in an item marks the list", Marked_error("Gcd([4, 1/2])"), "Gcd([4, 1/2])\n    ^^^^^^^^ Gcd needs a whole number here");

        Check_text("Range", Result("Range(1, 4)"), "= [1, 2, 3, 4]");
        Check_text("Range with a step", Result("Range(0, 1, 1/4)"), "= [0, 0.25, 0.5, 0.75, 1]");
        Check_text("End not reached", Result("Range(0, 10, 3)"), "= [0, 3, 6, 9]");
        Check_text("Down", Result("Range(5, 1, -2)"), "= [5, 3, 1]");
        Check_text("Wrong direction", Result("Range(5, 1)"), "= []");
        Check_text("Table", Result("Range(1, 5)^2"), "= [1, 4, 9, 16, 25]");
        Check_text("Step 0", Marked_error("Range(1, 2, 0)"), "Range(1, 2, 0)\n            ^ The step can not be 0");
        Check_text("Too long", Marked_error("Range(1, 10^7)"), "Range(1, 10^7)\n         ^^^^ The list would have more than 1000000 items");
        Check_text("No lists", Marked_error("Range([1], 2)"), "Range([1], 2)\n      ^^^ Range needs numbers here, not a list");
    }

    void Test_if_and_exactness() {
        Check_text("If item by item", Result("If([1, 0, 1], 5, 7)"), "= [5, 7, 5]");
        Check_text("If with list branches", Result_after({"x = [-2, 3, -1]", "If(x > 0, x, 0)"}), "= [0, 3, 0]");
        Check_text("If with a number", Result("If(1, [1, 2], 0)"), "= [1, 2]");
        Check_text("If lengths", Marked_error("If([1, 0], [1, 2, 3], 0)"),
                   "If([1, 0], [1, 2, 3], 0)\n           ^^^^^^^^^ The lists do not have the same length: 2 items and 3 items");

        // "≈" when any item was rounded; /why marks where
        Check_text("One rounded item", Result("[1, E]", SMALL), APPROX + "[1, 2.718281828" + num::ELLIPSIS + "]");
        Check_text("Where", Losses("[1, Ln(2)] * 2", SMALL),
                   "4+5: Ln of a number other than 1 is not a fraction, so it was rounded to 25 (N + G) digits");
        Check_text("Rounded by the math", Losses("[1/3, 1] * 10^30", SMALL),
                   "0+16: The exact result has more than 25 (N + G) digits, so it was rounded");
        Check_text("Rounded condition", Result("If([2^100 > 0, 0], 1, 2)", SMALL), APPROX + "[1, 2]");
    }

    void Test_variables_and_functions() {
        Check_text("ans", Result_after({"[1, 2]", "ans * 2"}), "= [2, 4]");
        Check_text("User function", Result_after({"mean(v) := Sum(v) / Len(v)", "mean([1, 2, 6])"}), "= 3");
        Check_text("Item by item in a function", Result_after({"f(x) := x^2 + 1", "f([1, 2])"}), "= [2, 5]");
        Check_text("Loop over a list", Result_after({"v = [3, 4]", "Sum(k=0, Len(v) - 1, v[k]^2)"}), "= 25");
        Check_text("Loop limit", Marked_error("Sum(k=1, [3], k)"), "Sum(k=1, [3], k)\n         ^^^ Sum needs whole numbers as limits, not a list");

        // Lists in lists, at most MAX_LIST_DEPTH levels
        Session session(SEED);
        session.Calculate("x = 1", DEFAULT);
        for (std::size_t i = 0; i < lang::MAX_LIST_DEPTH; i++) {
            session.Calculate("x = [x]", DEFAULT);
        }
        Check_equal("Deep", session.Get_variables().values.at("x").Get_depth(), lang::MAX_LIST_DEPTH);
        Check_error("Too deep", "at most 100 levels", [&] { session.Calculate("x = [x]", DEFAULT); });

        // A long list shows its first numbers
        const std::string text = Result("Range(1, 2000)");
        Check("Long list", text.starts_with("= [1, 2, 3") && text.ends_with(", " + num::ELLIPSIS + " (2000 items)]"));
        Check("Numbers shown", text.contains(", 1000, ") && !text.contains(", 1001"));
    }

    void Test_lists_in_files_and_console() {
        Session session(SEED);
        session.Calculate("x = [1/3, [Ln(2), []], 5]", SMALL);
        lang::Session_state state{session.Get_variables(), session.Get_last_input(), session.Get_last_losses(), {}, {}, {}, {}};
        std::vector<std::string> problems;
        const std::string text = lang::Session_to_json(state);
        const lang::Session_state loaded = lang::Session_from_json(text, problems);
        Check_equal("No problems", problems.size(), std::size_t{0});
        Check_text("Same file", lang::Session_to_json(loaded), text);
        const lang::Value& x = loaded.variables.values.at("x");
        Check("Shape", x.Is_list() && x.Get_items().size() == 3 && x.Get_items()[1].Get_items()[1].Get_items().empty());
        Check("Rounded item", !x.Is_exact() && x.Get_items()[0].Is_exact());

        const std::string broken = R"({"program": "ExactCalculator", "kind": "session", "version": 1,
            "variables": {"a": {"list": 5}, "b": {"list": [{"fraction": "1", "exact": true}, {"fraction": "x"}]}}})";
        problems.clear();
        const lang::Session_state partly = lang::Session_from_json(broken, problems);
        Check_equal("Broken lists left out", problems.size(), std::size_t{2});
        Check_text("Problem", problems.at(0), "The variable a was left out: \"list\" must be a list of values");
        Check("Nothing loaded", partly.variables.values.empty());

        lang::Console console;
        console.Submit("v = Range(1, 3) / 2", {});
        Check("Done", console.Wait(std::chrono::seconds(20)));
        Check_text("Console", console.Get_lines().back().text, "= [0.5, 1, 1.5]");
        console.Submit("/vars", {});
        Check_text("/vars", console.Get_lines().at(console.Get_lines().size() - 2).text, "v = [0.5, 1, 1.5]");
    }
}

std::vector<Test> Get_list_tests() {
    return {
        Make_test("Lists: [...] and the index", Test_literals_and_index),
        Make_test("Lists: change one item", Test_change_items),
        Make_test("Lists: item by item", Test_item_by_item),
        Make_test("Lists: list functions", Test_list_functions),
        Make_test("Lists: If and exactness", Test_if_and_exactness),
        Make_test("Lists: variables and functions", Test_variables_and_functions),
        Make_test("Lists: files and the console", Test_lists_in_files_and_console),
    };
}
