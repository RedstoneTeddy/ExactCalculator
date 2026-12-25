#include "test_tools.hpp"

#include <chrono>
#include <string>
#include <vector>

#include "../language/console.hpp"
#include "../language/console_export.hpp"
#include "../utilities/file_handler.hpp"

// Tests for the export of a console as Markdown or LaTeX, and "Copy as LaTeX" (language/console_export,
// docs/PLAN.md, section 7.2)

using dConsole::Line;
using dConsole::Line_kind;

// "Library-private" functions
namespace {
    // These inputs, each calculated to the end
    void Run_all(lang::Console& console, const std::vector<std::string>& inputs) {
        for (const std::string& input : inputs) {
            console.Submit(input, {});
            console.Wait(std::chrono::seconds(20));
        }
    }

    bool Contains(const std::string& text, const std::string& part) {
        return text.find(part) != std::string::npos;
    }

    Line Result_line(Line_kind kind, std::string text, std::string copy_text = {}) {
        Line line{kind, std::move(text)};
        line.copy_text = std::move(copy_text);
        return line;
    }

    void Test_copy_as_latex() {
        Check_text("Form", lang::Line_to_latex(Result_line(Line_kind::RESULT, "= 2.828427125\xE2\x80\xA6 (2*Sqrt(2))", "2*Sqrt(2)")),
                   "2\\sqrt{2}");
        Check_text("Fraction", lang::Line_to_latex(Result_line(Line_kind::RESULT, "= 0.3333333333\xE2\x80\xA6 (1/3)", "1/3")), "\\frac{1}{3}");
        Check_text("Whole number", lang::Line_to_latex(Result_line(Line_kind::RESULT, "= 7", "7")), "7");
        Check_text("Rounded: the digits", lang::Line_to_latex(Result_line(Line_kind::ROUNDED, "\xE2\x89\x88 0.6931471806\xE2\x80\xA6", "0.69314718055994530942")),
                   "0.6931471806\\ldots ");
        Check_text("Rounded and big", lang::Line_to_latex(Result_line(Line_kind::ROUNDED, "\xE2\x89\x88 1.267650600\xE2\x80\xA6" "e+30", "1.2676506e30")),
                   "1.267650600\\ldots \\cdot {10}^{30}");
        Check_text("Matrix", lang::Line_to_latex(Result_line(Line_kind::RESULT, "= [[1, 2], [3, 4]]", "[[1, 2], [3, 4]]")),
                   "\\begin{bmatrix}1 & 2 \\\\ 3 & 4\\end{bmatrix}");
        Check_text("Complex", lang::Line_to_latex(Result_line(Line_kind::RESULT, "= 2 + i", "2 + i")), "2 + i");
        Check_text("Input", lang::Line_to_latex(Line{Line_kind::INPUT, "Sqrt(8)/2"}), "\\frac{\\sqrt{8}}{2}");
        Check_text("Command", lang::Line_to_latex(Line{Line_kind::INPUT, "/graph x^2"}), "");
        Check_text("Error", lang::Line_to_latex(Line{Line_kind::ERROR, "^ Expected a number here"}), "");
        Check_text("Info", lang::Line_to_latex(Line{Line_kind::INFO, "Defined f(x)"}), "");
        // From a real console: the lines the window shows
        lang::Console console;
        Run_all(console, {"Cos(Pi/12)", "Sin(Pi/5)"});
        const std::vector<Line>& lines = console.Get_lines();
        Check_equal("Lines", lines.size(), std::size_t{4});
        if (lines.size() == 4) {
            Check_text("Exact result", lang::Line_to_latex(lines[1]), "\\frac{\\sqrt{2} + \\sqrt{6}}{4}");
            Check_text("Rounded result", lang::Line_to_latex(lines[3]), "0.5877852523\\ldots ");
        }
    }

    void Test_markdown() {
        lang::Console console;
        Run_all(console, {"Sqrt(8)", "f(t) := t^2/2", "Sqrt(2 +", "/vars", "x = 1/3"});
        const std::string text = lang::Lines_to_markdown(console.Get_lines(), "My notes");
        Check("Title", text.starts_with("# My notes\n\n"));
        Check("Input as code", Contains(text, "`Sqrt(8)`\n\n"));
        Check("Result as a formula", Contains(text, "$$\\sqrt{8} = 2.828427125\\ldots \\left(2\\sqrt{2}\\right)$$\n\n"));
        Check("Definition as text", Contains(text, "```text\n> f(t) := t^2/2\n  Defined f(t)\n```\n\n"));
        Check("Error with its mark", Contains(text, "```text\n> Sqrt(2 +\n") && Contains(text, "^ The input ends too early"));
        Check("Command as text", Contains(text, "> /vars\n"));
        Check("Assignment", Contains(text, "`x = 1/3`\n\n$$x = \\frac{1}{3} = 0.3333333333\\ldots \\left(\\frac{1}{3}\\right)$$"));
        Check("No time", !Contains(text, " ms)"));
        Check("Without a name", lang::Lines_to_markdown({}, "").starts_with("# ExactCalculator\n"));
        // Lines before the first input (a loaded session starts with its lines)
        const std::vector<Line> info = {Line{Line_kind::INFO, "Hello"}, Line{Line_kind::INPUT, "1/2"}, Result_line(Line_kind::RESULT, "= 0.5")};
        const std::string with_info = lang::Lines_to_markdown(info, "");
        Check("Info first", Contains(with_info, "```text\n  Hello\n```\n\n`1/2`\n\n$$\\frac{1}{2} = 0.5$$"));
        // Empty lines (Enter on an empty input) are left out
        const std::vector<Line> empty = {Line{Line_kind::INPUT, ""}, Line{Line_kind::INPUT, "1/2"}, Result_line(Line_kind::RESULT, "= 0.5"),
                                         Line{Line_kind::INPUT, ""}};
        Check_text("Empty lines left out", lang::Lines_to_markdown(empty, ""), "# ExactCalculator\n\n`1/2`\n\n$$\\frac{1}{2} = 0.5$$\n\n");
        Check("Empty lines left out in LaTeX", !Contains(lang::Lines_to_latex(empty, ""), "verbatim"));
        // A line with ``` gets another fence
        const std::vector<Line> fence = {Line{Line_kind::INFO, "a ``` b"}};
        Check("Other fence", Contains(lang::Lines_to_markdown(fence, ""), "~~~~text\n  a ``` b\n~~~~"));
    }

    void Test_latex() {
        lang::Console console;
        Run_all(console, {"Cos(Pi/12)", "Sqrt(2 +", "50% of"});
        const std::string text = lang::Lines_to_latex(console.Get_lines(), "Pi & me_2");
        Check("Document", text.starts_with("% Exported from ExactCalculator\n\\documentclass{article}") && text.ends_with("\\end{document}\n"));
        Check("Title escaped", Contains(text, "\\section*{Pi \\& me\\_2}"));
        Check("Input as text", Contains(text, "\\noindent\\texttt{> Cos(Pi/12)}\n"));
        Check("Result as a formula", Contains(text, "\\[ \\mathrm{Cos}\\left(\\frac{\\pi }{12}\\right) = 0.9659258263\\ldots "
                                                    "\\left(\\frac{\\sqrt{2} + \\sqrt{6}}{4}\\right) \\]"));
        Check("Error verbatim", Contains(text, "\\begin{verbatim}\n> Sqrt(2 +\n"));
        Check("Characters for pdfLaTeX", Contains(text, "\\DeclareUnicodeCharacter{2248}"));
        Check("Escaped input", lang::Lines_to_latex(std::vector<Line>{Line{Line_kind::INPUT, "a_1^2 % 3"}, Result_line(Line_kind::RESULT, "= 1")}, "")
                                   .find("\\texttt{> a\\_1\\textasciicircum{}2 \\% 3}") != std::string::npos);
    }

    void Test_export_command() {
        Temporary_folder temporary;
        lang::Console console;
        console.Set_sessions_folder(temporary.Get());
        console.Set_name("Work");
        console.Submit("1/3 + Sqrt(2)", {});
        console.Wait(std::chrono::seconds(20));
        console.Submit("/export notes", {});
        const std::string markdown = util::Try_read_file(temporary.Get() / "notes.md").value_or("");
        Check("Markdown written", markdown.starts_with("# Work\n") && Contains(markdown, "\\frac{1}{3} + \\sqrt{2}"));
        Check("Not the export itself", !Contains(markdown, "/export"));
        Check_text("Message", console.Get_lines().back().text.substr(0, 17), "Exported 2 lines ");
        console.Submit("/export notes.tex", {});
        const std::string latex = util::Try_read_file(temporary.Get() / "notes.tex").value_or("");
        Check("LaTeX written", latex.starts_with("% Exported") && Contains(latex, "\\section*{Work}"));
        console.Submit("/export notes.md", {});
        Check("Replaced", console.Get_lines().back().text.ends_with("(the old file was replaced)"));
        console.Submit("/export notes.pdf", {});
        Check_text("Other ending", console.Get_lines().back().text, "/export writes Markdown (.md) or LaTeX (.tex), not .pdf");
        Check("Error line", console.Get_lines().back().kind == Line_kind::ERROR);
        console.Submit("/export", {});
        Check_text("No name", console.Get_lines().back().text, "Write a name, like /export notes.md (Markdown) or /export notes.tex (LaTeX)");
        // A full path, and a folder that is made for it
        console.Submit("/export " + util::Path_to_text(temporary.Get() / "deeper" / "x.TEX"), {});
        Check("Full path", util::Try_read_file(temporary.Get() / "deeper" / "x.TEX").value_or("").starts_with("% Exported"));
        // Endings
        Check("md", lang::Export_format_of("a.md") == lang::Export_format::MARKDOWN);
        Check("markdown", lang::Export_format_of("a.markdown") == lang::Export_format::MARKDOWN);
        Check("none", lang::Export_format_of("a") == lang::Export_format::MARKDOWN);
        Check("tex", lang::Export_format_of("a.Tex") == lang::Export_format::LATEX);
        Check("txt", !lang::Export_format_of("a.txt").has_value());
        Check("Path", lang::Get_export_path("f", "n") == std::filesystem::path("f") / "n.md");
    }
}

std::vector<Test> Get_console_export_tests() {
    return {
        Make_test("Export: Copy as LaTeX", Test_copy_as_latex),
        Make_test("Export: Markdown", Test_markdown),
        Make_test("Export: LaTeX", Test_latex),
        Make_test("Export: /export", Test_export_command),
    };
}
