#include "test_tools.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "../language/console.hpp"
#include "../utilities/stack_info.hpp"
#include "calculation_tools.hpp"

// Tests for user functions: f(x, y) := ... (language/evaluator, language/session, language/console)

using namespace calculation_tests;
using dConsole::Line_kind;

// "Library-private" functions
namespace {
    constexpr auto TIMEOUT = std::chrono::seconds(20); // Only reached when something is broken
    const std::string WHY_SQRT = "This square root is not a fraction, so it was rounded to 120 (N + G) digits";

    // Runs the lines one after the other in one session; the result of the last one, like "= 17"
    std::string Result_after(Session& session, const std::vector<std::string>& lines) {
        std::string last;
        for (const std::string& line : lines) {
            last = lang::Result_to_text(session.Calculate(line, DEFAULT).value, dNumber::Output_settings{}, DEFAULT);
        }
        return last;
    }

    std::string Result_after(const std::vector<std::string>& lines) {
        Session session(SEED);
        return Result_after(session, lines);
    }

    // The marked error with its extra lines (the user function where it happened)
    std::string Full_error(Session& session, std::string_view input) {
        try {
            session.Calculate(input, DEFAULT);
        } catch (const lang::Language_error& e) {
            const std::string marked = lang::Mark_in_input(input, e.Get_span(), e.what());
            return e.Get_detail().empty() ? marked : marked + "\n" + e.Get_detail();
        }
        return "(no error)";
    }

    std::string Full_error_after(const std::vector<std::string>& definitions, std::string_view input) {
        Session session(SEED);
        for (const std::string& definition : definitions) {
            session.Calculate(definition, DEFAULT);
        }
        return Full_error(session, input);
    }

    void Test_definitions_and_calls() {
        Session session(SEED);
        const lang::Calculation_result defined = session.Calculate("f(x, y) := x*y + 2", DEFAULT);
        Check("Defined", defined.defined);
        Check("No ans from a definition", !session.Get_variables().ans.has_value());
        Check_text("Text", session.Get_variables().functions.at("f").text, "f(x, y) := x*y + 2");
        Check_text("Head", session.Get_variables().functions.at("f").Get_head(), "f(x, y)");
        Check_text("Call", Result_after(session, {"f(3, 5)"}), "= 17");
        Check_text("Exact fractions", Result_after(session, {"f(1/3, 6)"}), "= 4");
        Check_text("Inside a calculation", Result_after(session, {"2 * f(1, 1) - f(0, 0)"}), "= 4");
        Check_text("As an argument", Result_after(session, {"f(f(1, 1), 2)"}), "= 8");
        Check_text("ans after the call", Result_after(session, {"ans + 1"}), "= 9");

        Check_text("No parameters", Result_after({"seven() := 7", "seven() * 2"}), "= 14");
        Check_text("Built-ins inside", Result_after({"h(x) := Sqrt(x) + Fac(3)", "h(16)"}), "= 10");
        Check_text("Another function inside", Result_after({"sq(x) := x^2", "g(x) := sq(x) + sq(x + 1)", "g(3)"}), "= 25");
        Check_text("Defined later", Result_after({"g(x) := later(x) * 2", "later(x) := x + 1", "g(4)"}), "= 10");
        Check_text("Loop inside", Result_after({"s(n) := Sum(k=1, n, k^2)", "s(5)"}), "= 55");
        Check_text("In a loop", Result_after({"sq(x) := x^2", "Sum(k=1, 4, sq(k))"}), "= 30");
        Check_text("If inside", Result_after({"sign(x) := If(x < 0, -1, If(x == 0, 0, 1))", "sign(-5) + 10*sign(3)"}), "= 9");
        Check_text("Changed", Result_after({"f(x) := x + 1", "f(x) := x + 2", "f(1)"}), "= 3");
        Check_text("Spaces kept as typed", Result_after({"f( a ,b ):=a-b", "f(5, 3)"}), "= 2");
    }

    // A function sees the variables of the session as they are when it is called (like Python)
    void Test_names() {
        Check_text("Variable at call time", Result_after({"a = 2", "f(x) := a*x", "a = 5", "f(3)"}), "= 15");
        Check_text("Parameter hides a variable", Result_after({"x = 100", "f(x) := x + 1", "f(1) + x"}), "= 102");
        Check_text("Constant", Result_after({"twice(x) := 2*x*C", "twice(1)"}), "= 599584916");
        Check_text("Parameter hides a constant", Result_after({"f(C) := C + 1", "f(1)"}), "= 2");
        Check_text("Variable of this line", Result_after({"f(x) := x + b", "(b = 2) + f(1)"}), "= 5");
        Check_text("Loop variable as argument", Result_after({"f(x) := 2*x", "Sum(k=1, 3, f(k))"}), "= 12");

        // A function does not see the loop variables or parameters of its caller
        Check_text("Caller's loop variable", Full_error_after({"g(y) := y + k"}, "Sum(k=1, 3, g(k))"),
                   "Sum(k=1, 3, g(k))\n            ^^^^ \"k\" is not defined, inside g:\ng(y) := y + k\n            ^");
        Check_text("Caller's parameter", Full_error_after({"inner() := x", "outer(x) := inner()"}, "outer(1)"),
                   "outer(1)\n^^^^^^^^ \"x\" is not defined, inside inner:\ninner() := x\n           ^");

        // One name is a variable or a function, never both
        Session session(SEED);
        session.Calculate("x = 5", DEFAULT);
        session.Calculate("x(t) := t + 1", DEFAULT);
        Check("Variable deleted", !session.Get_variables().values.contains("x"));
        Check_text("Name of a function", Full_error(session, "x * 2"), "x * 2\n^ x is a function, write x(t)");
        session.Calculate("x = 3", DEFAULT);
        Check("Function deleted", !session.Get_variables().functions.contains("x"));
        Check_text("Variable again", Full_error(session, "x(2)"), "x(2)\n^ \"x\" is a variable, not a function");

        // User names are case-sensitive and hide built-in functions and constants of the same spelling
        Check_text("Hides Sqrt", Result_after({"Sqrt(x) := 5", "Sqrt(4)"}), "= 5");
        Check_text("Other spelling", Result_after({"Sqrt(x) := 5", "sqrt(4)"}), "= 2");
        Check_text("Hides Pi", Result_after({"Pi(x) := x", "Pi(3)"}), "= 3");
        Check_text("Case-sensitive", Full_error_after({"f(x) := x"}, "F(1)"), "F(1)\n^ There is no function \"F\"");
    }

    void Test_recursion() {
        Check_text("Factorial", Result_after({"fac(n) := If(n < 2, 1, n * fac(n - 1))", "fac(20) == 2432902008176640000"}), "= 1");
        Check_text("Fibonacci", Result_after({"fib(n) := If(n < 2, n, fib(n - 1) + fib(n - 2))", "fib(15)"}), "= 610");
        Check_text("Each other", Result_after({"even(n) := If(n == 0, 1, odd(n - 1))", "odd(n) := If(n == 0, 0, even(n - 1))",
                                               "even(10) * 10 + odd(7)"}), "= 11");
        Check_text("Gcd", Result_after({"gcd(a, b) := If(b == 0, a, gcd(b, a % b))", "gcd(1071, 462)"}), "= 21");
        // Deep, but with an end (about 4 KB of stack per level; Linux has 8 MB, Windows 64 MB, see the Makefile)
        Check_text("1000 deep", Result_after({"down(n) := If(n == 0, 0, 1 + down(n - 1))", "down(1000)"}), "= 1000");
        // Without an end it stops with an error instead of a crash, and the error says where
        const std::string endless = Full_error_after({"loop(n) := loop(n + 1)"}, "loop(1)");
        Check("Endless: message", endless.starts_with("loop(1)\n^^^^^^^ Too many function calls inside each other. Does the recursion have an end?"));
        // Where in the body the limit is reached depends on the stack frames, so only the function is checked
        Check("Endless: place", endless.contains("\nloop(n) := loop(n + 1)\n"));
        Check("Endless with a calculation", Full_error_after({"r(n) := 1 + 2 * r(n - 1)"}, "r(3)").contains("Too many function calls"));
        // The limit is 5000 calls inside each other. Linux has only 8 MB of stack (about 2000 calls), Windows 64 MB.
        #ifdef _WIN32
            Check_text("4000 deep", Result_after({"down(n) := If(n == 0, 0, 1 + down(n - 1))", "down(4000)"}), "= 4000");
        #endif
        Check("5001 deep", Full_error_after({"down(n) := If(n == 0, 0, 1 + down(n - 1))"}, "down(5001)").contains("Too many function calls"));
    }

    // The evaluator stops a deep recursion by comparing the stack position with the end of the stack. That only works
    // when the position really is on the stack: with AddressSanitizer, a local variable can live in a "fake stack"
    // on the heap, and the address of one said nothing about the stack (the recursion test then crashed).
    void Test_stack_position() {
        const auto check_here = [](const std::string& where) {
            const std::uintptr_t limit = util::Get_stack_limit();
            if (limit == 0) {
                return; // Not known on this system: the evaluator then uses a fixed budget
            }
            const std::uintptr_t position = util::Get_stack_position();
            constexpr std::uintptr_t MAX_STACK = std::uintptr_t{1} << 30; // Far more than any stack we use (64 MB)
            Check(where + ": above the end of the stack", position > limit);
            Check(where + ": inside the stack", position - limit < MAX_STACK);
        };
        check_here("Main thread");
        std::thread thread([&] { check_here("Other thread"); });
        thread.join();
    }

    void Test_definition_errors() {
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"ans(x) := x", "ans(x) := x\n^^^ ans is the last result, it can not be a function"},
            {"f(ans) := 1", "f(ans) := 1\n  ^^^ ans can not be a parameter"},
            {"f(x) := y = x", "f(x) := y = x\n          ^ A function can not change variables, it only calculates a value"},
            {"f(x) := Sum(k=(j=2), 3, k)", "f(x) := Sum(k=(j=2), 3, k)\n                ^ A function can not change variables, it only calculates a value"},
            {"f(x, x) := 1", "f(x, x) := 1\n     ^ The parameter \"x\" is used twice"},
            {"f(2) := 1", "f(2) := 1\n  ^ A parameter must be a name"},
            {"f := 1", "f := 1\n^ Write a function like f(x) := x^2"},
            {"f(x) :=", "f(x) :=\n     ^^ The function has no body after \":=\""},
            {"1 + f(x) := 2", "1 + f(x) := 2\n^^^^^^^^ Write a function like f(x) := x^2"},
        };
        for (const auto& [input, expected] : cases) {
            Check_text(input, Full_error_after({}, input), expected);
        }
        Check_text("Loop variable is fine", Result_after({"f(n) := Sum(k=1, n, k)", "f(4)"}), "= 10");

        // A definition with an error changes nothing
        Session session(SEED);
        session.Calculate("f(x) := x", DEFAULT);
        Full_error(session, "f(x) := y = 2");
        Check_text("Old f stays", Result_after(session, {"f(7)"}), "= 7");
    }

    void Test_call_errors() {
        Check_text("Division by zero", Full_error_after({"f(x) := 1/x"}, "f(0) + 1"),
                   "f(0) + 1\n^^^^ Division by zero, inside f:\nf(x) := 1/x\n        ^^^");
        // Deeper inside: the innermost function is shown
        Check_text("Nested", Full_error_after({"f(x) := 1/x", "g(x) := f(x) * 2"}, "3 + g(0)"),
                   "3 + g(0)\n    ^^^^ Division by zero, inside f:\nf(x) := 1/x\n        ^^^");
        Check_text("Built-in error inside", Full_error_after({"f(x) := Sqrt(x)"}, "f(-1)"),
                   "f(-1)\n^^^^^ Sqrt of a negative number has no real result" + COMPLEX_HINT + ", inside f:\nf(x) := Sqrt(x)\n             ^");
        Check_text("Argument count", Full_error_after({"f(x) := x"}, "f(1, 2)"), "f(1, 2)\n^^^^^^^ f needs 1 argument: f(x)");
        Check_text("Argument count 0", Full_error_after({"f(a, b) := a"}, "f()"), "f()\n^^^ f needs 2 arguments: f(a, b)");
        // An error in an argument is marked in the line itself
        Check_text("Error in the argument", Full_error_after({"f(x) := x"}, "f(1/0)"), "f(1/0)\n  ^^^ Division by zero");
        // A call with an error changes nothing
        Session session(SEED);
        session.Calculate("f(x) := 1/x", DEFAULT);
        session.Calculate("y = 1", DEFAULT);
        Full_error(session, "y = f(0)");
        Check_text("y stays", Result_after(session, {"y"}), "= 1");
    }

    void Test_why() {
        Session session(SEED);
        session.Calculate("r(x) := Sqrt(x) + 1", DEFAULT);
        session.Calculate("3 * r(2)", DEFAULT);
        Check_text("Inside", session.Explain_last_result(),
                   "3 * r(2)\n    ^^^^ Rounded inside r:\nr(x) := Sqrt(x) + 1\n        ^^^^^^^ " + WHY_SQRT);
        // Defining a function does not change ans or /why
        session.Calculate("z(x) := x", DEFAULT);
        Check_text("Still the same", session.Explain_last_result(),
                   "3 * r(2)\n    ^^^^ Rounded inside r:\nr(x) := Sqrt(x) + 1\n        ^^^^^^^ " + WHY_SQRT);
        session.Calculate("r(4)", DEFAULT);
        Check_text("Exact call", session.Explain_last_result(), "The last result is exact");
        // A rounded argument is marked where it is, not inside
        session.Calculate("r(Pi)", DEFAULT);
        Check_text("Rounded argument", session.Explain_last_result(),
                   "r(Pi)\n  ^^ Pi is not a fraction, so it was rounded to 120 (N + G) digits");
        // Deeper inside: the call in the line, the place in the innermost function
        session.Calculate("q(x) := 2 * r(x)", DEFAULT);
        session.Calculate("q(2) + q(3)", DEFAULT);
        Check_text("Nested and twice", session.Explain_last_result(),
                   "q(2) + q(3)\n^^^^ Rounded inside r:\nr(x) := Sqrt(x) + 1\n        ^^^^^^^ " + WHY_SQRT
                   + "\nq(2) + q(3)\n       ^^^^ Rounded inside r:\nr(x) := Sqrt(x) + 1\n        ^^^^^^^ " + WHY_SQRT);
        // Many calls in a loop: marked once
        session.Calculate("Sum(k=2, 50, r(k))", DEFAULT);
        Check_equal("Once in a loop", session.Explain_last_result().find("Rounded inside r:"),
                    session.Explain_last_result().rfind("Rounded inside r:"));
        // A rounded variable inside a function
        session.Calculate("v = Sqrt(3)", DEFAULT);
        session.Calculate("uses_v(x) := x + v", DEFAULT);
        session.Calculate("uses_v(1)", DEFAULT);
        Check_text("Variable inside", session.Explain_last_result(),
                   "uses_v(1)\n^^^^^^^^^ Rounded inside uses_v:\nuses_v(x) := x + v\n                 ^ v was already rounded when it got its value");
    }

    // Commands and the worker thread
    void Test_console() {
        lang::Console console;
        const auto run = [&](const std::string& input) {
            const std::size_t before = console.Get_lines().size();
            Check("Submit " + input, console.Submit(input, {}));
            Check("Done in time: " + input, console.Wait(TIMEOUT));
            std::string text;
            const auto& lines = console.Get_lines();
            for (std::size_t i = before + 1; i < lines.size(); i++) { // Without the input line
                text += (text.empty() ? "" : "\n") + lines[i].text;
            }
            return text;
        };
        Check_text("Defined", run("f(x) := x^2"), "Defined f(x)");
        Check("An info line", console.Get_lines().back().kind == Line_kind::INFO);
        Check_text("Call", run("f(4)"), "= 16");
        Check_text("Changed", run("f(x) := x^3"), "Changed f(x)");
        Check_text("Call again", run("f(2)"), "= 8");
        run("g = 1");
        Check_text("Replaces a variable", run("g(a, b) := a + b"), "Defined g(a, b) (the variable g is deleted)");
        Check_text("Hides a built-in", run("Fac(n) := n"), "Defined Fac(n) (it hides the built-in Fac)");
        Check_text("Hides a constant", run("E(n) := n"), "Defined E(n) (it hides the constant E)");
        Check_text("Vars", run("/vars"), "E(n) := n\nFac(n) := n\nf(x) := x^3\ng(a, b) := a + b\nans = 1");
        Check_text("Error with the function", run("h(x) := 1/x"), "Defined h(x)");
        Check_text("Error lines", run("h(0)"), "^^^^ Division by zero, inside h:\nh(x) := 1/x\n        ^^^");
        Check("Error kind", console.Get_lines().back().kind == Line_kind::ERROR);
        Check_text("Delete", run("/delete f g"), "Deleted f\nDeleted g");
        Check_text("Deleted", run("f(1)"), "^ There is no function \"f\"");
        Check_text("Reset", run("/reset"), "Deleted all variables, functions and ans (/undo brings them back)");
        Check_text("Nothing left", run("/vars"), "There are no variables yet");
        // Endless recursion in the worker thread: an error, no crash (the thread has the smallest stack)
        run("loop(n) := loop(n + 1) + 1");
        Check("Endless in the worker", run("loop(0)").contains("Too many function calls inside each other"));
        run("down(n) := If(n == 0, 0, 1 + down(n - 1))");
        Check_text("Deep in the worker", run("down(1000)"), "= 1000");
    }
}

std::vector<Test> Get_user_function_tests() {
    return {
        Make_test("User functions: definitions and calls", Test_definitions_and_calls),
        Make_test("User functions: names", Test_names),
        Make_test("User functions: recursion", Test_recursion),
        Make_test("User functions: the stack position is on the stack", Test_stack_position),
        Make_test("User functions: definition errors", Test_definition_errors),
        Make_test("User functions: errors in a call", Test_call_errors),
        Make_test("User functions: /why", Test_why),
        Make_test("User functions: console and worker", Test_console),
    };
}
