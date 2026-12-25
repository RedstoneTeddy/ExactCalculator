#include "console_export.hpp"

#include <algorithm>
#include <cctype>
#include <vector>

#include "../utilities/file_handler.hpp"
#include "math_layout.hpp"

// "Library-private" functions
namespace {
    using dConsole::Line;
    using dConsole::Line_kind;

    const std::string_view LATEX_START =
        "% Exported from ExactCalculator\n"
        "\\documentclass{article}\n"
        "\\usepackage{amsmath}\n"
        "\\usepackage{iftex}\n"
        "\\ifPDFTeX\n"
        "  % The characters of the console, for pdfLaTeX (XeLaTeX and LuaLaTeX know them)\n"
        "  \\usepackage[utf8]{inputenc}\n"
        "  \\DeclareUnicodeCharacter{2248}{\\ensuremath{\\approx}}\n"
        "  \\DeclareUnicodeCharacter{2026}{\\ldots}\n"
        "  \\DeclareUnicodeCharacter{03C0}{\\ensuremath{\\pi}}\n"
        "  \\DeclareUnicodeCharacter{00B7}{\\ensuremath{\\cdot}}\n"
        "  \\DeclareUnicodeCharacter{2212}{\\ensuremath{-}}\n"
        "  \\DeclareUnicodeCharacter{2264}{\\ensuremath{\\le}}\n"
        "  \\DeclareUnicodeCharacter{2265}{\\ensuremath{\\ge}}\n"
        "  \\DeclareUnicodeCharacter{2260}{\\ensuremath{\\ne}}\n"
        "  \\DeclareUnicodeCharacter{221E}{\\ensuremath{\\infty}}\n"
        "\\fi\n"
        "\\begin{document}\n";

    bool Is_result(const Line& line) {
        return line.kind == Line_kind::RESULT || line.kind == Line_kind::ROUNDED;
    }

    std::string Text_latex(std::string_view text) {
        return lang::Math_to_latex(lang::Math_box{lang::Math_kind::TEXT, std::string(text)});
    }

    // Empty when the input can not be read
    std::string Input_latex(std::string_view input) {
        const std::optional<lang::Math_box> box = lang::Math_of_input(input, {}, false);
        return box ? lang::Math_to_latex(*box) : std::string();
    }

    std::string Result_latex(std::string_view text) {
        const std::optional<lang::Math_box> box = lang::Math_of_result(text);
        return box ? lang::Math_to_latex(*box) : Text_latex(text);
    }

    // "= 2.828… (2*Sqrt(2))" without "= " or "≈ "
    std::string_view Without_mark(std::string_view text) {
        for (const std::string_view mark : {std::string_view("= "), std::string_view("\xE2\x89\x88 ")}) {
            if (text.starts_with(mark)) {
                return text.substr(mark.size());
            }
        }
        return text;
    }

    // An input and the lines after it, up to the next input (or the lines before the first input)
    struct Group {
        std::size_t begin = 0;
        std::size_t end = 0;
    };

    std::vector<Group> Groups(std::span<const Line> lines) {
        std::vector<Group> groups;
        for (std::size_t i = 0; i < lines.size(); i++) {
            if (lines[i].kind == Line_kind::INPUT && lines[i].text.empty()) {
                continue; // An empty line (Enter on an empty input) is only space on the screen
            }
            if (groups.empty() || lines[i].kind == Line_kind::INPUT) {
                groups.push_back(Group{i, i + 1});
            } else {
                groups.back().end = i + 1;
            }
        }
        return groups;
    }

    // A calculation with its result, which becomes one formula: "\sqrt{8} = 2.828\ldots \left(2\sqrt{2}\right)"
    bool Is_calculation(std::span<const Line> lines, const Group& group) {
        const Line& first = lines[group.begin];
        return first.kind == Line_kind::INPUT && !first.text.starts_with('/') && group.begin + 1 < group.end
            && Is_result(lines[group.begin + 1]);
    }

    std::string Calculation_latex(const Line& input, const Line& result) {
        const std::string left = Input_latex(input.text);
        const std::string right = Result_latex(result.Shown_text());
        return left.empty() ? right : left + " " + right;
    }

    // As on the screen: "> " before an input, two spaces before the rest, so "^" marks stay under the input
    std::string Screen_text(const Line& line) {
        return (line.kind == Line_kind::INPUT ? "> " : "  ") + line.Shown_text();
    }

    std::string Code_block(std::span<const Line> lines) {
        const bool has_fence = std::ranges::any_of(lines, [](const Line& line) { return line.Shown_text().find("```") != std::string::npos; });
        const std::string fence = has_fence ? "~~~~" : "```";
        std::string text = fence + "text\n";
        for (const Line& line : lines) {
            text += Screen_text(line) + "\n";
        }
        return text + fence + "\n\n";
    }

    std::string Code_span(std::string_view text) {
        if (text.find('`') == std::string_view::npos) {
            return "`" + std::string(text) + "`";
        }
        return "`` " + std::string(text) + " ``";
    }

    // Text for LaTeX outside of math, like the title and \texttt
    std::string Tex_escape(std::string_view text) {
        std::string escaped;
        for (const char c : text) {
            switch (c) {
                case '\\': escaped += "\\textbackslash{}"; break;
                case '^':  escaped += "\\textasciicircum{}"; break;
                case '~':  escaped += "\\textasciitilde{}"; break;
                case '{': case '}': case '$': case '&': case '#': case '_': case '%':
                    escaped += '\\';
                    escaped += c;
                    break;
                default:
                    escaped += c;
            }
        }
        return escaped;
    }

    std::string Verbatim(std::span<const Line> lines) {
        std::string text = "\\begin{verbatim}\n";
        for (const Line& line : lines) {
            text += Screen_text(line) + "\n";
        }
        return text + "\\end{verbatim}\n\n";
    }
}

namespace lang {

    std::optional<Export_format> Export_format_of(const std::filesystem::path& path) {
        std::string ending = util::Path_to_text(path.extension());
        std::ranges::transform(ending, ending.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
        if (ending == ".tex") {
            return Export_format::LATEX;
        }
        if (ending.empty() || ending == ".md" || ending == ".markdown") {
            return Export_format::MARKDOWN;
        }
        return std::nullopt;
    }

    std::filesystem::path Get_export_path(const std::filesystem::path& folder, std::string_view name) {
        std::filesystem::path path = util::Text_to_path(std::string(name));
        if (!path.has_root_path()) {
            path = folder / path;
        }
        if (!path.has_extension()) {
            path += ".md";
        }
        return path;
    }

    std::string Lines_to_markdown(std::span<const dConsole::Line> lines, std::string_view title) {
        std::string text = "# " + std::string(title.empty() ? "ExactCalculator" : title) + "\n\n";
        for (const Group& group : Groups(lines)) {
            std::size_t rest = group.begin;
            if (Is_calculation(lines, group)) {
                text += Code_span(lines[group.begin].text) + "\n\n$$" + Calculation_latex(lines[group.begin], lines[group.begin + 1]) + "$$\n\n";
                rest = group.begin + 2;
            }
            if (rest < group.end) {
                text += Code_block(lines.subspan(rest, group.end - rest));
            }
        }
        return text;
    }

    std::string Lines_to_latex(std::span<const dConsole::Line> lines, std::string_view title) {
        std::string text(LATEX_START);
        text += "\\section*{" + Tex_escape(title.empty() ? "ExactCalculator" : title) + "}\n\n";
        for (const Group& group : Groups(lines)) {
            std::size_t rest = group.begin;
            if (Is_calculation(lines, group)) {
                text += "\\noindent\\texttt{" + Tex_escape("> " + lines[group.begin].text) + "}\n\\[ "
                      + Calculation_latex(lines[group.begin], lines[group.begin + 1]) + " \\]\n\n";
                rest = group.begin + 2;
            }
            if (rest < group.end) {
                text += Verbatim(lines.subspan(rest, group.end - rest));
            }
        }
        return text + "\\end{document}\n";
    }

    std::string Line_to_latex(const dConsole::Line& line) {
        if (line.kind == Line_kind::INPUT) {
            return line.text.starts_with('/') ? std::string() : Input_latex(line.text);
        }
        // An exact result: its exact value, also where the screen shows only some digits (1/3, 2*Sqrt(2))
        if (line.kind == Line_kind::RESULT && !line.copy_text.empty()) {
            if (const std::optional<Math_box> box = Math_of_input(line.copy_text, {}, false)) {
                return Math_to_latex(*box);
            }
        }
        if (Is_result(line)) {
            return Result_latex(Without_mark(line.Shown_text()));
        }
        return {};
    }
}
