#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "../data_classes/data_console.hpp"

// The lines of a console as a Markdown or LaTeX document, and one result as LaTeX (docs/PLAN.md, section 7.2).
// Inputs stay text, so they can be typed in again; results become formulas (lang::Math_to_latex).

namespace lang {

    enum class Export_format { MARKDOWN, LATEX };

    // By the end of the file name: ".tex" is LaTeX, ".md" (or no ending) Markdown. Nothing for other endings.
    std::optional<Export_format> Export_format_of(const std::filesystem::path& path);

    // Where "/export name" writes: "name" in the folder of the sessions (a full path works too), with ".md" when it
    // has no ending
    std::filesystem::path Get_export_path(const std::filesystem::path& folder, std::string_view name);

    // The whole document. "title": the name of the tab, or empty.
    std::string Lines_to_markdown(std::span<const dConsole::Line> lines, std::string_view title);
    std::string Lines_to_latex(std::span<const dConsole::Line> lines, std::string_view title);

    // One line as LaTeX math, for "Copy as LaTeX": an exact result as its exact value ("2\sqrt{2}", "\frac{1}{3}"),
    // a rounded one as its shown digits ("0.6931471806\ldots"), an input as a formula. Empty for other lines.
    std::string Line_to_latex(const dConsole::Line& line);
}
