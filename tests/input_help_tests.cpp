#include "test_tools.hpp"

#include <chrono>
#include <string>
#include <vector>

#include "../functions/builtins.hpp"
#include "../functions/function_help.hpp"
#include "../language/commands.hpp"
#include "../language/console.hpp"
#include "../language/input_help.hpp"
#include "../language/session.hpp"

// Tests for the longer function help (functions/function_help, "/func Name") and the help while typing
// (language/input_help: which call the cursor is in, and its parameters)

// "Library-private" functions
namespace {
    // The call at the end of the input, as "Name:index", or "none"
    std::string Call_at_end(std::string_view input) {
        const std::optional<lang::Call_at_cursor> call = lang::Find_call_at(input, input.size());
        return call ? call->name + ":" + std::to_string(call->argument_index) : "none";
    }

    // The first form of the signature help as text, with the active parameter in [ ]
    std::string Form_text(const lang::Signature_help& help, std::size_t form = 0) {
        std::string text;
        for (const lang::Signature_part& part : help.forms.at(form)) {
            text += part.active ? "[" + part.text + "]" : part.text;
        }
        return text;
    }

    std::string Run(lang::Console& console, const std::string& input) {
        Check("Submit " + input, console.Submit(input, {}));
        Check("Done in time: " + input, console.Wait(std::chrono::seconds(20)));
        std::string text;
        for (const dConsole::Line& line : console.Get_lines()) {
            if (line.kind != dConsole::Line_kind::INPUT) {
                text += (text.empty() ? "" : "\n") + line.text;
            }
        }
        console.Submit("/clear", {});
        return text;
    }

    void Test_function_help() {
        for (const fn::Builtin& builtin : fn::Get_builtins()) {
            const fn::Function_help* help = fn::Find_function_help(builtin.name);
            Check("Help for " + std::string(builtin.name), help != nullptr);
            if (help == nullptr) {
                continue;
            }
            Check("Details for " + std::string(builtin.name), !help->details.empty() && !help->details.ends_with("\n"));
            // The forms are the same as the short usage text
            std::string usage;
            for (const fn::Function_form& form : help->forms) {
                usage += (usage.empty() ? "" : ", ") + fn::Form_to_text(builtin.name, form);
            }
            Check_text("Usage of " + std::string(builtin.name), usage, std::string(builtin.usage));
            for (const fn::Function_form& form : help->forms) {
                for (const fn::Parameter_help& parameter : form) {
                    Check("Parameter text of " + std::string(builtin.name), !parameter.name.empty() && !parameter.description.empty());
                }
            }
        }
        Check_equal("One help per function", fn::Get_function_help().size(), fn::Get_builtins().size());
        Check("Case", fn::Find_function_help("rOUND") == fn::Find_function_help("Round"));
        Check("Unknown", fn::Find_function_help("Foo") == nullptr);
        Check_text("Form", fn::Form_to_text("Round", fn::Find_function_help("Round")->forms[1]), "Round(x, d)");
        const std::vector<fn::Parameter_help> parameters = fn::Get_all_parameters(*fn::Find_function_help("Round"));
        Check("Every parameter once", parameters.size() == 2 && parameters[0].name == "x" && parameters[1].name == "d");
        Check_text("No parameter", fn::Form_to_text("Random", fn::Find_function_help("Random")->forms[0]), "Random()");
    }

    void Test_func_command() {
        lang::Console console;
        const std::string round = Run(console, "/func round");
        Check("Usage first", round.starts_with("Round(x), Round(x, d)  (Rounding, parts and size)\n  Rounds x"));
        Check("Parameter", round.contains("\n    d     digits after the point"));
        Check("Parameter once", round.find("    x     the number") == round.rfind("    x     the number"));
        Check("Constant", Run(console, "/func pi").starts_with("Pi = 3.14159"));
        Check_text("Unknown", Run(console, "/func Foo"), "There is no function or constant \"Foo\", see /func for all");
        Run(console, "f(x) := x^2 + 1");
        Check_text("User function", Run(console, "/func f"), "Your function: f(x) := x^2 + 1");
        Check("All of them without a name", Run(console, "/func").contains("Round"));
        Check("Details of every function", lang::Get_function_details("Sum").has_value() && lang::Get_function_details("x") == std::nullopt);
    }

    void Test_find_call() {
        Check_text("Empty", Call_at_end(""), "none");
        Check_text("No call", Call_at_end("1 + 2"), "none");
        Check_text("Open call", Call_at_end("Round("), "Round:0");
        Check_text("Second argument", Call_at_end("Round(1/3, "), "Round:1");
        Check_text("Closed call", Call_at_end("Round(1/3, 2)"), "none");
        Check_text("Nested", Call_at_end("Max(1, Sqrt(2"), "Sqrt:0");
        Check_text("Back to the outer one", Call_at_end("Max(1, Sqrt(2), "), "Max:2");
        Check_text("Plain brackets skipped", Call_at_end("Max((1 + 2"), "Max:0");
        Check_text("Comma in plain brackets", Call_at_end("Max(1, (2"), "Max:1");
        Check_text("Number with e", Call_at_end("Round(1.5e-3, "), "Round:1");
        Check_text("A number is no name", Call_at_end("2e5("), "none");
        Check_text("Space before the bracket", Call_at_end("Sqrt (2"), "Sqrt:0");
        Check_text("Operator before the bracket", Call_at_end("x * (2"), "none");
        Check_text("A list is the argument of the call", Call_at_end("Max([1, 2, "), "Max:0");
        Check_text("List closed", Call_at_end("Max([1, 2], "), "Max:1");
        Check_text("Sum", Call_at_end("Sum(k=1, 10, k^2"), "Sum:2");
        Check_text("Too many closing brackets", Call_at_end("1)) + Ln("), "Ln:0");

        // The cursor in the middle of the input
        const std::string input = "Round(Sqrt(2), 3)";
        Check_text("Cursor in Sqrt", lang::Find_call_at(input, 11)->name, "Sqrt");
        Check_equal("Cursor after the comma", lang::Find_call_at(input, 15)->argument_index, std::size_t{1});
        Check("Cursor at the start", !lang::Find_call_at(input, 0));
        Check_text("Cursor past the end", lang::Find_call_at("Ln(", 100)->name, "Ln");
    }

    void Test_signature_help() {
        lang::Session session;
        // Not kept as a reference: every change of the variables makes a new copy
        const auto help_at_end = [&](std::string_view input) {
            return lang::Get_signature_help(input, input.size(), session.Get_variables());
        };

        const auto round = help_at_end("round(2.5, ");
        Check("Round", round.has_value());
        if (round) {
            Check_equal("Two forms", round->forms.size(), std::size_t{2});
            Check_text("First form", Form_text(*round, 0), "Round(x)");
            Check_text("Second form", Form_text(*round, 1), "Round(x, [d])");
            Check("Active parameter", round->active_parameter.starts_with("d: digits after the point"));
            Check_text("Description", round->description, std::string(fn::Find_builtin("Round")->description));
        }
        const auto max = help_at_end("Max(1, 2, 3, 4, ");
        Check("Max", max.has_value() && Form_text(*max) == "Max(a, b, [...])" && max->active_parameter == "...: more numbers");
        const auto first = help_at_end("Max(");
        Check("First parameter", first.has_value() && Form_text(*first) == "Max([a], b, ...)");
        const auto random = help_at_end("Random(");
        Check("No parameter", random.has_value() && Form_text(*random) == "Random()" && random->active_parameter.empty());
        const auto too_many = help_at_end("Sqrt(1, ");
        Check("Too many arguments", too_many.has_value() && Form_text(*too_many) == "Sqrt(x)" && too_many->active_parameter.empty());
        // The new functions of milestone 11, also the ones written like Sum
        const auto integral = help_at_end("Integral(x=0, 1, ");
        Check("Integral", integral.has_value() && Form_text(*integral) == "Integral(x=a, b, [f])");
        const auto solve_start = help_at_end("Solve(");
        Check("Solve", solve_start.has_value() && Form_text(*solve_start) == "Solve([x=a], b, f)");
        const auto slice = help_at_end("Slice([1, 2, 3], ");
        Check("Slice", slice.has_value() && slice->forms.size() == 2 && slice->active_parameter.starts_with("a: "));
        const auto sinh = help_at_end("sinh(");
        Check("Sinh", sinh.has_value() && Form_text(*sinh) == "Sinh([x])");
        Check("Unknown function", !help_at_end("Foo("));
        Check("Not in a call", !help_at_end("1 + 2"));
        Check("Not in a command", !help_at_end(" /func Round("));

        Check("Defined", session.Calculate("g(a, b) := a + b", {}).defined);
        session.Calculate("Sqrt(t) := t", {});
        session.Calculate("v = 5", {});
        const auto user = help_at_end("g(1, ");
        Check("User function", user.has_value() && Form_text(*user) == "g(a, [b])" && user->description == "g(a, b) := a + b");
        const auto hidden = help_at_end("Sqrt(");
        Check("A user function hides a built-in one", hidden.has_value() && hidden->description == "Sqrt(t) := t");
        Check("A variable is no function", !help_at_end("v("));
        Check("ans is no function", !help_at_end("ans("));
    }
}

std::vector<Test> Get_input_help_tests() {
    return {
        Make_test("Input help: every function has details", Test_function_help),
        Make_test("Input help: /func Name", Test_func_command),
        Make_test("Input help: the call at the cursor", Test_find_call),
        Make_test("Input help: the parameters of a call", Test_signature_help),
    };
}
