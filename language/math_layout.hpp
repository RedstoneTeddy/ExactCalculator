#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "highlight.hpp"

// Formulas like in a textbook (docs/PLAN.md, section 7.1): older inputs and results draw fractions stacked, powers
// raised, roots with a root sign and Pi as π. The input line itself stays text. The same boxes give LaTeX for the
// export. Nothing here draws: Layout_math only says where each piece goes, the window draws them.

namespace lang {

    enum class Math_kind {
        TEXT,     // "text"
        ROW,      // The children one after another
        FRACTION, // Children: numerator, denominator
        POWER,    // Children: base, exponent
        ROOT,     // Children: the number under the root, and the n of an n-th root (none for a square root)
        BRACKETS, // "text" is the opening bracket: "(", "[" or "|". Children: what is inside. Grows with it.
        MATRIX,   // Children: the rows, each a ROW with one child per cell. Drawn in square brackets.
    };

    // How a piece of text is colored, like the syntax highlighting of the input line
    enum class Math_style { PLAIN, NUMBER, BUILTIN };

    struct Math_box {
        Math_kind kind = Math_kind::TEXT;
        std::string text = {};
        Math_style style = Math_style::PLAIN;
        std::vector<Math_box> children = {};
    };

    // Longer inputs and deeper formulas stay text: a formula is never wrapped, and its layout costs time every frame
    constexpr std::size_t MAX_MATH_TEXT = 1000;
    constexpr std::size_t MAX_MATH_DEPTH = 40;

    // An input as a formula. "highlights" (from Get_highlights, may be empty) color numbers and built-in names.
    // Nothing for a command, for input that can not be read, and (with "only_if_different") for input that would
    // look the same as its text: "2 + 3" stays text, "1/3 + Sqrt(2)" becomes a formula.
    std::optional<Math_box> Math_of_input(std::string_view input, const std::vector<Highlight>& highlights = {},
                                          bool only_if_different = true);

    // A result line as a formula: the exact value in brackets ("= 1.414213562… (Sqrt(2))") and powers of ten
    // ("1.267650600…e+30") are drawn like in a textbook, the rest stays text. Nothing when nothing would change.
    std::optional<Math_box> Math_of_result(std::string_view text);

    // ---- Placing the pieces ----

    struct Math_piece {
        bool is_line = false;
        float x = 0.0f;  // Text: the top left corner. Line: the start.
        float y = 0.0f;
        float x2 = 0.0f; // Line: the end
        float y2 = 0.0f;
        float size = 0.0f; // Text: the font size. Line: the thickness.
        std::string text = {};
        Math_style style = Math_style::PLAIN;
    };

    struct Math_layout {
        float width = 0.0f;
        float height = 0.0f;
        float middle = 0.0f; // The height of the fraction bars and the middle of normal text, from the top
        std::vector<Math_piece> pieces; // Relative to the top left corner
    };

    // The width of a text in a font size: the font of the window, or a fixed one in tests
    using Text_width = std::function<float(std::string_view text, float font_size)>;

    Math_layout Layout_math(const Math_box& box, float font_size, const Text_width& text_width);

    // ---- LaTeX ----

    // The formula as LaTeX math (without $): "\frac{1}{3}", "2\sqrt{2}", "\pi^{2}"
    std::string Math_to_latex(const Math_box& box);
}
