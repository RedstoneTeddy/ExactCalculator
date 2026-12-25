#include "test_tools.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "../language/highlight.hpp"
#include "../language/math_layout.hpp"
#include "../language/session.hpp"

// Tests for formulas like in a textbook (language/math_layout): what is stacked, raised and under a root, where the
// pieces go, and the LaTeX (docs/PLAN.md, section 7.1)

using lang::Math_box;
using lang::Math_kind;
using lang::Math_layout;
using lang::Math_piece;

// "Library-private" functions
namespace {
    // The boxes as short text: "frac(1, 3)", "pow(x, 2)", "root(2)", "root(2, 3)", "(x)", "|x|", "mat[[1, 2], [3, 4]]"
    std::string Shape(const Math_box& box) {
        std::string text;
        switch (box.kind) {
            case Math_kind::TEXT:
                return box.text;
            case Math_kind::ROW:
                for (const Math_box& child : box.children) {
                    text += Shape(child);
                }
                return text;
            case Math_kind::FRACTION:
                return "frac(" + Shape(box.children[0]) + ", " + Shape(box.children[1]) + ")";
            case Math_kind::POWER:
                return "pow(" + Shape(box.children[0]) + ", " + Shape(box.children[1]) + ")";
            case Math_kind::ROOT:
                return "root(" + Shape(box.children[0]) + (box.children.size() > 1 ? ", " + Shape(box.children[1]) : "") + ")";
            case Math_kind::BRACKETS:
                return box.text + Shape(box.children[0]) + (box.text == "(" ? ")" : box.text == "[" ? "]" : box.text);
            case Math_kind::MATRIX:
                text = "mat[";
                for (std::size_t row = 0; row < box.children.size(); row++) {
                    text += row > 0 ? ", [" : "[";
                    for (std::size_t column = 0; column < box.children[row].children.size(); column++) {
                        text += (column > 0 ? ", " : "") + Shape(box.children[row].children[column]);
                    }
                    text += "]";
                }
                return text + "]";
        }
        return text;
    }

    std::string Input_shape(const std::string& input) {
        const std::optional<Math_box> box = lang::Math_of_input(input);
        return box ? Shape(*box) : "(text)";
    }

    std::string Result_shape(const std::string& text) {
        const std::optional<Math_box> box = lang::Math_of_result(text);
        return box ? Shape(*box) : "(text)";
    }

    std::string Latex(const std::string& input) {
        const std::optional<Math_box> box = lang::Math_of_input(input, {}, false);
        return box ? lang::Math_to_latex(*box) : "(text)";
    }

    // Every character as wide as 0.6 font sizes, like a monospace font
    float Fixed_width(std::string_view text, float size) {
        const auto characters = std::ranges::count_if(text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; });
        return 0.6f * size * static_cast<float>(characters);
    }

    Math_layout Layout(const std::string& input) {
        const std::optional<Math_box> box = lang::Math_of_input(input, {}, false);
        Check(input + " can be read", box.has_value());
        return lang::Layout_math(box.value_or(Math_box{}), 20.0f, Fixed_width);
    }

    const Math_piece* Find_text(const Math_layout& layout, const std::string& text) {
        const auto found = std::ranges::find_if(layout.pieces, [&](const Math_piece& piece) { return !piece.is_line && piece.text == text; });
        return found == layout.pieces.end() ? nullptr : &*found;
    }

    // Every piece inside the box of the layout
    bool Inside(const Math_layout& layout) {
        const float slack = 0.01f;
        return std::ranges::all_of(layout.pieces, [&](const Math_piece& piece) {
            const float left = piece.is_line ? std::min(piece.x, piece.x2) : piece.x;
            const float right = piece.is_line ? std::max(piece.x, piece.x2) : piece.x + Fixed_width(piece.text, piece.size);
            const float top = piece.is_line ? std::min(piece.y, piece.y2) : piece.y;
            const float bottom = piece.is_line ? std::max(piece.y, piece.y2) : piece.y + piece.size;
            return left >= -slack && top >= -slack && right <= layout.width + slack && bottom <= layout.height + slack;
        });
    }

    void Test_inputs() {
        Check_text("Fraction", Input_shape("1/3"), "frac(1, 3)");
        Check_text("Power", Input_shape("x^2"), "pow(x, 2)");
        Check_text("Square root", Input_shape("Sqrt(2)"), "root(2)");
        Check_text("Any case", Input_shape("sqrt(2)"), "root(2)");
        Check_text("Cube root", Input_shape("Cbrt(5)"), "root(5, 3)");
        Check_text("n-th root", Input_shape("Root(4, 72)"), "root(72, 4)");
        Check_text("Pi", Input_shape("2*Pi"), "2\xCF\x80");
        Check_text("Abs", Input_shape("Abs(x - 1)"), "|x \xE2\x88\x92 1|");
        Check_text("Inf", Input_shape("Integral(x=0, Inf, Exp(-x))"), "Integral(x = 0, \xE2\x88\x9E, Exp(\xE2\x88\x92x))");
        Check_text("Scientific", Input_shape("1.5e10 + 1"), "1.5\xC2\xB7pow(10, 10) + 1");
        Check_text("Negative exponent", Input_shape("2e-5"), "2\xC2\xB7pow(10, \xE2\x88\x92" "5)");
        // Stays text: nothing would look different
        Check_text("Plain", Input_shape("2 + 3*4"), "(text)");
        Check_text("Command", Input_shape("/graph x^2"), "(text)");
        Check_text("Not readable", Input_shape("2 +"), "(text)");
        Check_text("Empty", Input_shape(""), "(text)");
        // Brackets only where they are needed: a fraction needs none, the base of a power does
        Check_text("Fraction parts", Input_shape("(1 + 2)/(3 + 4)"), "frac(1 + 2, 3 + 4)");
        Check_text("Minus before the bar", Input_shape("-1/2 + x"), "\xE2\x88\x92" "frac(1, 2) + x");
        Check_text("Minus of a sum", Input_shape("-(1 + x)/2"), "\xE2\x88\x92" "frac(1 + x, 2)");
        Check_text("Base of a power", Input_shape("(1 + x)^2"), "pow((1 + x), 2)");
        Check_text("Fraction as base", Input_shape("(1/2)^2"), "pow((frac(1, 2)), 2)");
        Check_text("Root as base", Input_shape("Sqrt(2)^2"), "pow((root(2)), 2)");
        Check_text("Negative base", Input_shape("(-2)^2"), "pow((\xE2\x88\x92" "2), 2)");
        Check_text("Minus of a power", Input_shape("-2^2"), "\xE2\x88\x92pow(2, 2)");
        Check_text("Exponent without brackets", Input_shape("2^(1/3)"), "pow(2, frac(1, 3))");
        Check_text("Sum times", Input_shape("(a + b)*c/2"), "frac((a + b) \xC2\xB7 c, 2)");
        Check_text("Right side", Input_shape("a - (b - c) + 1/2"), "a \xE2\x88\x92 (b \xE2\x88\x92 c) + frac(1, 2)");
        Check_text("Unary on the right", Input_shape("2^2 * -3"), "pow(2, 2) \xC2\xB7 (\xE2\x88\x92" "3)");
        // Without "·" between a number and a letter, π or a root
        Check_text("Number and root", Input_shape("3*Sqrt(2)"), "3root(2)");
        Check_text("Fraction and letter", Input_shape("1/2*x"), "frac(1, 2)x");
        Check_text("Number and power", Input_shape("2*x^2"), "2pow(x, 2)");
        Check_text("Number and brackets", Input_shape("2*(1 + x)^2"), "2 \xC2\xB7 pow((1 + x), 2)");
        Check_text("Two numbers", Input_shape("2*3/4"), "frac(2 \xC2\xB7 3, 4)");
        Check_text("Long name", Input_shape("2*rate/3"), "frac(2 \xC2\xB7 rate, 3)");
        // Comparisons, assignments and functions
        Check_text("At most", Input_shape("x <= 1/2"), "x \xE2\x89\xA4 frac(1, 2)");
        Check_text("Not equal", Input_shape("x != 1"), "x \xE2\x89\xA0 1");
        Check_text("Equation", Input_shape("Solve(x^2 = 2)"), "Solve(pow(x, 2) = 2)");
        Check_text("Comparison", Input_shape("x^2 == 2"), "pow(x, 2) == 2");
        Check_text("Assignment", Input_shape("a = Sqrt(2)"), "a = root(2)");
        Check_text("Item", Input_shape("a[1] = 1/2"), "a[1] = frac(1, 2)");
        Check_text("Definition", Input_shape("f(x, y) := x^y"), "f(x, y) := pow(x, y)");
        Check_text("Matrix", Input_shape("Det([[1, 1/2], [3, 4]])"), "Detmat[[1, frac(1, 2)], [3, 4]]");
        Check_text("Matrix and more", Input_shape("Linsolve([[1, 2], [3, 4]], [1/2, 1])"), "Linsolve(mat[[1, 2], [3, 4]], [frac(1, 2), 1])");
        Check_text("Product of roots and Pi", Input_shape("2*Sqrt(2)*Pi^2"), "2root(2)pow(\xCF\x80, 2)");
        Check_text("Then a number", Input_shape("2*x*3/4"), "frac(2x \xC2\xB7 3, 4)");
        Check_text("Not a matrix", Input_shape("[1/2, [3]]"), "[frac(1, 2), [3]]");
        Check_text("One row", Input_shape("[[1/2, 1]]"), "[[frac(1, 2), 1]]");
        // A user variable named like a constant is not π (the highlights say what is built in)
        lang::Session session(1);
        session.Calculate("pi = 3", dNumber::Precision{});
        const std::string input = "2*pi/3";
        const std::optional<Math_box> user = lang::Math_of_input(input, lang::Get_highlights(input, session.Get_variables()));
        Check_text("User variable pi", user ? Shape(*user) : "(text)", "frac(2 \xC2\xB7 pi, 3)");
        const std::optional<Math_box> builtin = lang::Math_of_input(input, lang::Get_highlights(input, lang::Session(1).Get_variables()));
        Check_text("Built-in Pi", builtin ? Shape(*builtin) : "(text)", "frac(2\xCF\x80, 3)");
        Check("Built-in colored", builtin && builtin->children[0].children[1].style == lang::Math_style::BUILTIN);
        // Too deep or too long: text
        std::string deep = "2";
        for (int i = 0; i < 50; i++) {
            deep = "1/(" + deep + ")";
        }
        Check_text("Too deep", Input_shape(deep), "(text)");
        Check_text("Deep brackets are no levels", Input_shape(std::string(60, '(') + "1/2" + std::string(60, ')')), "frac(1, 2)");
        Check_text("Too long", Input_shape("1/2 + " + std::string(lang::MAX_MATH_TEXT, '1')), "(text)");
    }

    void Test_results() {
        Check_text("Exact value", Result_shape("= 0.3333333333\xE2\x80\xA6 (1/3)"), "= 0.3333333333\xE2\x80\xA6 (frac(1, 3))");
        Check_text("Form", Result_shape("= 2.828427125\xE2\x80\xA6 (2*Sqrt(2))"), "= 2.828427125\xE2\x80\xA6 (2root(2))");
        Check_text("Sum over a number", Result_shape("= 0.9659258263\xE2\x80\xA6 ((Sqrt(2) + Sqrt(6))/4)"),
                   "= 0.9659258263\xE2\x80\xA6 (frac(root(2) + root(6), 4))");
        Check_text("Pi", Result_shape("= 0.7853981634\xE2\x80\xA6 (Pi/4)"), "= 0.7853981634\xE2\x80\xA6 (frac(\xCF\x80, 4))");
        Check_text("In a list", Result_shape("= [0.5, 1.414213562\xE2\x80\xA6 (Sqrt(2))]"), "= [0.5, 1.414213562\xE2\x80\xA6 (root(2))]");
        Check_text("Complex", Result_shape("= 2.828427125\xE2\x80\xA6i (2*Sqrt(2)*i)"), "= 2.828427125\xE2\x80\xA6i (2root(2)i)");
        Check_text("Power of ten", Result_shape("= 1.267650600\xE2\x80\xA6" "e+30"), "= 1.267650600\xE2\x80\xA6\xC2\xB7pow(10, 30)");
        Check_text("Small", Result_shape("= 1.25e-10"), "= 1.25\xC2\xB7pow(10, \xE2\x88\x92" "10)");
        Check_text("Both", Result_shape("= 1.2e+30 (6/5e30)"), "= 1.2\xC2\xB7pow(10, 30) (frac(6, 5\xC2\xB7pow(10, 30)))");
        // Stays text
        Check_text("Whole number", Result_shape("= 7"), "(text)");
        Check_text("Rounded", Result_shape("\xE2\x89\x88 1.693147181\xE2\x80\xA6"), "(text)");
        Check_text("List", Result_shape("= [1, 2, 3]"), "(text)");
        Check_text("Brackets that are no formula", Result_shape("= 2 (exact)"), "(text)");
        Check_text("Open bracket", Result_shape("= 2 (1/2"), "(text)");
        Check_text("Name with e", Result_shape("= 5 (the value)"), "(text)");
        // Matrices
        Check_text("Matrix", Result_shape("= [[-2, 1], [1.5, -0.5]]"), "= mat[[-2, 1], [1.5, -0.5]]");
        Check_text("Matrix with forms", Result_shape("= [[1.414213562\xE2\x80\xA6 (Sqrt(2)), 1], [0, 2]]"),
                   "= mat[[1.414213562\xE2\x80\xA6 (root(2)), 1], [0, 2]]");
        Check_text("Complex cells", Result_shape("= [[1 + 2i, 0], [0, 1 - 2i]]"), "= mat[[1 + 2i, 0], [0, 1 - 2i]]");
        Check_text("One row", Result_shape("= [[1, 2]]"), "(text)");
        Check_text("Rows of other lengths", Result_shape("= [[1, 2], [3]]"), "(text)");
        Check_text("List of lists and numbers", Result_shape("= [[1, 2], 3, [4, 5]]"), "(text)");
        Check_text("Deeper", Result_shape("= [[[1], [2]], [[3], [4]]]"), "(text)");
    }

    void Test_layout() {
        // A fraction: the numerator above the bar, the denominator below, both in the middle
        const Math_layout fraction = Layout("1/3");
        const Math_piece* one = Find_text(fraction, "1");
        const Math_piece* three = Find_text(fraction, "3");
        const auto bar = std::ranges::find_if(fraction.pieces, [](const Math_piece& piece) { return piece.is_line; });
        Check("Fraction pieces", one != nullptr && three != nullptr && bar != fraction.pieces.end());
        if (one != nullptr && three != nullptr && bar != fraction.pieces.end()) {
            Check("Numerator above the bar", one->y + one->size <= bar->y);
            Check("Denominator below the bar", three->y >= bar->y);
            Check("Bar in the middle", bar->y == fraction.middle);
            Check("Centered", one->x == three->x);
            Check("Bar wider than the numbers", bar->x2 - bar->x > Fixed_width("1", 20.0f));
        }
        Check("Fraction taller than a line", fraction.height > 40.0f);
        Check("Fraction inside", Inside(fraction));

        // A power: the exponent smaller and higher than its base
        const Math_layout power = Layout("x^2");
        const Math_piece* x = Find_text(power, "x");
        const Math_piece* two = Find_text(power, "2");
        Check("Power pieces", x != nullptr && two != nullptr);
        if (x != nullptr && two != nullptr) {
            Check("Exponent smaller", two->size < x->size);
            Check("Exponent higher", two->y < x->y);
            Check("Exponent to the right", two->x >= x->x + Fixed_width("x", 20.0f));
        }
        Check("Power inside", Inside(power));
        // A tower of powers shrinks once, then the size stays readable, and each level is still higher
        const Math_layout tower = Layout("a^b^c^d^f");
        const Math_piece* a = Find_text(tower, "a");
        const Math_piece* b = Find_text(tower, "b");
        const Math_piece* c = Find_text(tower, "c");
        const Math_piece* f = Find_text(tower, "f");
        Check("Tower pieces", a != nullptr && b != nullptr && c != nullptr && f != nullptr);
        if (a != nullptr && b != nullptr && c != nullptr && f != nullptr) {
            Check("Tower shrinks", b->size < a->size && c->size < b->size);
            Check("Tower stays readable", f->size == c->size && f->size >= 0.6f * a->size - 0.01f);
            Check("Tower goes up", f->y < c->y && c->y < b->y);
        }
        Check("Tower inside", Inside(tower));
        const Math_layout root_tower = Layout("Root(3, 2^2^2)");
        const auto smallest = std::ranges::min_element(root_tower.pieces, {}, [](const Math_piece& piece) { return piece.is_line ? 1e9f : piece.size; });
        Check("Index of a root readable", smallest != root_tower.pieces.end() && smallest->size >= 0.6f * 20.0f - 0.01f);

        // A root: the line over the number, longer than it
        const Math_layout root = Layout("Sqrt(23)");
        const Math_piece* number = Find_text(root, "23");
        const auto top = std::ranges::find_if(root.pieces, [](const Math_piece& piece) { return piece.is_line && piece.y == piece.y2; });
        Check("Root pieces", number != nullptr && top != root.pieces.end());
        if (number != nullptr && top != root.pieces.end()) {
            Check("Line above", top->y < number->y);
            Check("Line over all of it", top->x <= number->x && top->x2 >= number->x + Fixed_width("23", 20.0f));
        }
        Check("Root inside", Inside(root));
        // The index of a cube root is small, left of the number
        const Math_layout cube = Layout("Cbrt(2)");
        const Math_piece* index = Find_text(cube, "3");
        const Math_piece* radicand = Find_text(cube, "2");
        Check("Index", index != nullptr && radicand != nullptr && index->size < radicand->size && index->x < radicand->x);
        Check("Cube root inside", Inside(cube));
        const Math_layout wide = Layout("Root(1000, 2)");
        Check("Wide index inside", Inside(wide));

        // Brackets around a fraction grow with it (lines), around text they are the letters of the font
        const Math_layout small = Layout("(a + b)^2");
        Check("Small brackets are text", Find_text(small, "(") != nullptr && Find_text(small, ")") != nullptr);
        const Math_layout tall = Layout("(1/2)^2");
        Check("Tall brackets are lines", Find_text(tall, "(") == nullptr);
        Check("Tall brackets inside", Inside(tall));

        // A matrix: rows one below the other, columns one after the other
        const Math_layout matrix = Layout("[[1, 2], [3, 4]]");
        const Math_piece* m1 = Find_text(matrix, "1");
        const Math_piece* m2 = Find_text(matrix, "2");
        const Math_piece* m3 = Find_text(matrix, "3");
        Check("Matrix pieces", m1 != nullptr && m2 != nullptr && m3 != nullptr);
        if (m1 != nullptr && m2 != nullptr && m3 != nullptr) {
            Check("Same row", m1->y == m2->y && m2->x > m1->x);
            Check("Same column", m1->x == m3->x && m3->y > m1->y);
        }
        Check("Matrix inside", Inside(matrix));

        // Everything together stays inside its box
        for (const std::string input : {"Sqrt(1/(1 + Sqrt(2)))^(2/3)", "f(x) := Abs(x^2 - 1)/Root(3, x)", "-((1/2)^(1/2))",
                                        "Det([[Sqrt(2), 1], [1/2, Pi^2]])", "1/(1/(1/(1/2)))"}) {
            const Math_layout layout = Layout(input);
            Check(input + " inside", Inside(layout));
            Check(input + " has a size", layout.width > 0.0f && layout.height > 0.0f && layout.middle > 0.0f && layout.middle < layout.height);
        }
        // Text alone: one line high, the middle where the text has it
        const Math_layout text = lang::Layout_math(Math_box{Math_kind::TEXT, "= 7"}, 20.0f, Fixed_width);
        Check("Text height", std::abs(text.height - 20.0f) < 0.01f && text.width == Fixed_width("= 7", 20.0f));
    }

    void Test_latex() {
        Check_text("Fraction", Latex("1/3"), "\\frac{1}{3}");
        Check_text("Root", Latex("2*Sqrt(2)"), "2\\sqrt{2}");
        Check_text("n-th root", Latex("Root(3, x)"), "\\sqrt[3]{x}");
        Check_text("Pi", Latex("Pi^2/6"), "\\frac{{\\pi }^{2}}{6}");
        Check_text("Sum", Latex("(Sqrt(6) - Sqrt(2))/4"), "\\frac{\\sqrt{6} - \\sqrt{2}}{4}");
        Check_text("Function", Latex("Sin(x) + 1"), "\\mathrm{Sin}\\left(x\\right) + 1");
        Check_text("Product", Latex("a*b"), "a \\cdot b");
        Check_text("Pi before a letter", Latex("2*Pi*x"), "2\\pi x");
        Check_text("Pi before a dot", Latex("2*Pi*3"), "2\\pi  \\cdot 3");
        Check_text("Abs", Latex("Abs(x)"), "\\left|x\\right|");
        Check_text("Matrix", Latex("[[1, 2], [3, 4]]"), "\\begin{bmatrix}1 & 2 \\\\ 3 & 4\\end{bmatrix}");
        Check_text("List", Latex("[1, 2]"), "\\left[1, 2\\right]");
        Check_text("Comparison", Latex("x <= 2"), "x \\le 2");
        Check_text("Modulo", Latex("7 % 3"), "7 \\bmod 3");
        Check_text("Scientific", Latex("1.5e10"), "1.5\\cdot {10}^{10}");
        Check_text("Minus", Latex("-x"), "-x");
        Check_text("Infinity", Latex("Inf"), "\\infty ");
        Check_text("Result", lang::Math_to_latex(*lang::Math_of_result("= 1.414213562\xE2\x80\xA6 (Sqrt(2))")),
                   "= 1.414213562\\ldots \\left(\\sqrt{2}\\right)");
        Check_text("Plain input", Latex("2 + 3"), "2 + 3");
    }
}

std::vector<Test> Get_math_layout_tests() {
    return {
        Make_test("Textbook math: inputs", Test_inputs),
        Make_test("Textbook math: results", Test_results),
        Make_test("Textbook math: layout", Test_layout),
        Make_test("Textbook math: LaTeX", Test_latex),
    };
}
