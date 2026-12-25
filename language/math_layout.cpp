#include "math_layout.hpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <memory>
#include <utility>

#include "parser.hpp"

// "Library-private" functions
namespace {
    using dLanguage::Node;
    using dLanguage::Node_kind;
    using dLanguage::Operation;
    using lang::Math_box;
    using lang::Math_kind;
    using lang::Math_piece;
    using lang::Math_style;

    const std::string PI = "\xCF\x80";                // π
    const std::string INFINITY_SIGN = "\xE2\x88\x9E"; // ∞
    const std::string DOT = "\xC2\xB7";               // ·
    const std::string MINUS = "\xE2\x88\x92";         // − (longer than "-")
    const std::string LESS_EQUAL = "\xE2\x89\xA4";    // ≤
    const std::string GREATER_EQUAL = "\xE2\x89\xA5"; // ≥
    const std::string NOT_EQUAL = "\xE2\x89\xA0";     // ≠
    const std::string ELLIPSIS = "\xE2\x80\xA6";      // …
    const std::string APPROX = "\xE2\x89\x88";        // ≈

    Math_box Text(std::string text, Math_style style = Math_style::PLAIN) {
        return Math_box{Math_kind::TEXT, std::move(text), style, {}};
    }

    Math_box Make(Math_kind kind, std::string text, std::vector<Math_box> children) {
        return Math_box{kind, std::move(text), Math_style::PLAIN, std::move(children)};
    }

    Math_box Row(std::vector<Math_box> children) {
        return Make(Math_kind::ROW, "", std::move(children));
    }

    Math_box Bracketed(Math_box inside) {
        return Make(Math_kind::BRACKETS, "(", {std::move(inside)});
    }

    bool Same_name(std::string_view a, std::string_view b) { // Names of built-in functions work in any case
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
                   return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
               });
    }

    bool Is_digits(std::string_view text) {
        return !text.empty() && std::ranges::all_of(text, [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
    }

    // "30" -> "30", "+30" -> "30", "-30" -> "−30". Nothing when it is no whole number.
    std::optional<std::string> Exponent_text(std::string_view text) {
        if (!text.empty() && (text[0] == '+' || text[0] == '-')) {
            if (!Is_digits(text.substr(1))) {
                return std::nullopt;
            }
            return text[0] == '-' ? MINUS + std::string(text.substr(1)) : std::string(text.substr(1));
        }
        if (!Is_digits(text)) {
            return std::nullopt;
        }
        return std::string(text);
    }

    // m * 10^k: "1.5·" and the raised power of ten
    std::vector<Math_box> Power_of_ten(std::string mantissa, std::string exponent, Math_style style) {
        return {Text(std::move(mantissa), style), Text(DOT), Make(Math_kind::POWER, "", {Text("10", style), Text(std::move(exponent), style)})};
    }

    // A typed number: "1.5e10" as 1.5·10^10, everything else as typed
    Math_box Number_box(std::string_view text, Math_style style, bool& changed) {
        const std::size_t e = text.find_first_of("eE");
        if (e == std::string_view::npos || e == 0 || text.back() == 'i') {
            return Text(std::string(text), style);
        }
        const std::optional<std::string> exponent = Exponent_text(text.substr(e + 1));
        if (!exponent) {
            return Text(std::string(text), style);
        }
        changed = true;
        return Row(Power_of_ten(std::string(text.substr(0, e)), *exponent, style));
    }

    // How strongly an operator binds: a weaker part inside a stronger one needs brackets. A fraction is drawn
    // stacked, so it never needs them (except as the base of a power).
    int Precedence(const Node& node) {
        if (node.kind == Node_kind::UNARY) {
            return 6;
        }
        if (node.kind == Node_kind::ASSIGN || node.kind == Node_kind::DEFINE) {
            return -1;
        }
        if (node.kind != Node_kind::BINARY) {
            return 9;
        }
        switch (node.operation) {
            case Operation::OR:              return 0;
            case Operation::AND:             return 1;
            case Operation::EQUAL:
            case Operation::NOT_EQUAL:       return 2;
            case Operation::LESS:
            case Operation::GREATER:
            case Operation::LESS_EQUAL:
            case Operation::GREATER_EQUAL:   return 3;
            case Operation::ADD:
            case Operation::SUBTRACT:        return 4;
            case Operation::POWER:           return 7;
            case Operation::DIVIDE:          return 8;
            default:                         return 5; // * % @
        }
    }

    // Builds the boxes of a syntax tree. "changed": something is drawn other than typed (a fraction, π, ...).
    struct Builder {
        std::string_view input;
        const std::vector<lang::Highlight>& highlights;
        bool changed = false;

        Math_style Style_at(std::size_t position, Math_style fallback) const {
            if (this->highlights.empty()) {
                return fallback;
            }
            for (const lang::Highlight& part : this->highlights) {
                if (position >= part.position && position < part.position + part.length) {
                    return part.kind == lang::Highlight_kind::NUMBER    ? Math_style::NUMBER
                         : part.kind == lang::Highlight_kind::BUILTIN ? Math_style::BUILTIN
                                                                      : Math_style::PLAIN;
                }
            }
            return Math_style::PLAIN;
        }

        // A built-in name, not a user variable or function with that name (without highlights: by its name alone)
        bool Is_builtin(std::size_t position) const {
            return this->highlights.empty() || this->Style_at(position, Math_style::PLAIN) == Math_style::BUILTIN;
        }

        bool Is_call_of(const Node& node, std::string_view name, std::size_t arguments) const {
            return node.kind == Node_kind::CALL && Same_name(node.text, name) && node.children.size() == arguments
                && this->Is_builtin(node.operator_span.position);
        }

        bool Is_root(const Node& node) const {
            return this->Is_call_of(node, "Sqrt", 1) || this->Is_call_of(node, "Cbrt", 1) || this->Is_call_of(node, "Root", 2);
        }

        // A single letter or π, a root or |x|, or a power of one of them: "2" and it need no "·" between them
        bool Is_letter_like(const Node& node) const {
            if (node.kind == Node_kind::NAME) {
                return node.text.size() == 1 || (Same_name(node.text, "Pi") && this->Is_builtin(node.span.position));
            }
            if (node.kind == Node_kind::BINARY && node.operation == Operation::POWER) {
                return this->Is_letter_like(*node.children[0]);
            }
            return this->Is_root(node) || this->Is_call_of(node, "Abs", 1);
        }

        // A number or a fraction, or a product of them with letters that is written without "·": 2, 1/2, 2√2
        bool Starts_product(const Node& node) const {
            if (node.kind == Node_kind::NUMBER) {
                return node.text.find_first_of("eEi") == std::string::npos;
            }
            if (node.kind != Node_kind::BINARY) {
                return false;
            }
            if (node.operation == Operation::DIVIDE) {
                return true;
            }
            return node.operation == Operation::MULTIPLY && this->Starts_product(*node.children[0]) && this->Is_letter_like(*node.children[1]);
        }

        Math_box Joined(const std::vector<std::unique_ptr<Node>>& items) {
            std::vector<Math_box> parts;
            for (std::size_t i = 0; i < items.size(); i++) {
                if (i > 0) {
                    parts.push_back(Text(", "));
                }
                parts.push_back(this->Build(*items[i]));
            }
            return Row(std::move(parts));
        }

        Math_box Build(const Node& node) {
            switch (node.kind) {
                case Node_kind::NUMBER:
                    return Number_box(node.text, this->Style_at(node.span.position, Math_style::NUMBER), this->changed);
                case Node_kind::NAME:
                    return this->Name(node);
                case Node_kind::UNARY: {
                    const Node& value = *node.children[0];
                    Math_box inside = this->Build(value);
                    if (Precedence(value) < 6) {
                        inside = Bracketed(std::move(inside));
                    }
                    const std::string sign = node.operation == Operation::NEGATE ? MINUS : node.operation == Operation::NOT ? "!" : "+";
                    return Row({Text(sign), std::move(inside)});
                }
                case Node_kind::BINARY:
                    return this->Binary(node);
                case Node_kind::CALL:
                    return this->Call(node);
                case Node_kind::LIST:
                    return this->List(node);
                case Node_kind::INDEX: {
                    Math_box list = this->Build(*node.children[0]);
                    if (Precedence(*node.children[0]) < 9) {
                        list = Bracketed(std::move(list));
                    }
                    return Row({std::move(list), Make(Math_kind::BRACKETS, "[", {this->Build(*node.children[1])})});
                }
                case Node_kind::ASSIGN: { // x[1] = value: children are the value, then the indices
                    std::vector<Math_box> parts{Text(node.text)};
                    for (std::size_t i = 1; i < node.children.size(); i++) {
                        parts.push_back(Make(Math_kind::BRACKETS, "[", {this->Build(*node.children[i])}));
                    }
                    parts.push_back(Text(" = "));
                    parts.push_back(this->Build(*node.children[0]));
                    return Row(std::move(parts));
                }
                case Node_kind::DEFINE: { // f(x, y) := body: children are the parameters, then the body
                    std::vector<Math_box> parameters;
                    for (std::size_t i = 0; i + 1 < node.children.size(); i++) {
                        if (i > 0) {
                            parameters.push_back(Text(", "));
                        }
                        parameters.push_back(Text(node.children[i]->text));
                    }
                    return Row({Text(node.text), Bracketed(Row(std::move(parameters))), Text(" := "), this->Build(*node.children.back())});
                }
                case Node_kind::COUNT:
                    break;
            }
            return Text(node.text);
        }

        Math_box Name(const Node& node) {
            const Math_style style = this->Style_at(node.span.position, Math_style::PLAIN);
            if (this->Is_builtin(node.span.position)) {
                if (Same_name(node.text, "Pi")) {
                    this->changed = true;
                    return Text(PI, Math_style::BUILTIN);
                }
                if (Same_name(node.text, "Inf")) {
                    this->changed = true;
                    return Text(INFINITY_SIGN, Math_style::BUILTIN);
                }
            }
            return Text(node.text, style);
        }

        std::string Operator_text(const Node& node) {
            switch (node.operation) {
                case Operation::ADD:             return " + ";
                case Operation::SUBTRACT:        return " " + MINUS + " ";
                case Operation::MULTIPLY:        return " " + DOT + " ";
                case Operation::MODULO:          return " mod ";
                case Operation::MATRIX_MULTIPLY: return " @ ";
                case Operation::LESS:            return " < ";
                case Operation::GREATER:         return " > ";
                case Operation::AND:             return " & ";
                case Operation::OR:              return " | ";
                case Operation::LESS_EQUAL:
                    this->changed = true;
                    return " " + LESS_EQUAL + " ";
                case Operation::GREATER_EQUAL:
                    this->changed = true;
                    return " " + GREATER_EQUAL + " ";
                case Operation::NOT_EQUAL:
                    this->changed = true;
                    return " " + NOT_EQUAL + " ";
                case Operation::EQUAL: { // "=" in an equation of Solve, "==" as a comparison
                    const bool single = node.operator_span.length == 1;
                    return single ? " = " : " == ";
                }
                default:
                    return " ? ";
            }
        }

        Math_box Binary(const Node& node) {
            const Node& left = *node.children[0];
            const Node& right = *node.children[1];
            if (node.operation == Operation::DIVIDE) {
                this->changed = true;
                if (left.kind == Node_kind::UNARY && left.operation == Operation::NEGATE) { // -1/2: the minus before the bar
                    return Row({Text(MINUS), Make(Math_kind::FRACTION, "", {this->Build(*left.children[0]), this->Build(right)})});
                }
                return Make(Math_kind::FRACTION, "", {this->Build(left), this->Build(right)});
            }
            if (node.operation == Operation::POWER) {
                this->changed = true;
                Math_box base = this->Build(left);
                // (√2)², (1/2)², (−2)², (1.5·10³)²: without brackets they would read differently
                const bool number_with_power = left.kind == Node_kind::NUMBER && left.text.find_first_of("eEi") != std::string::npos;
                if (Precedence(left) < 9 || this->Is_root(left) || number_with_power) {
                    base = Bracketed(std::move(base));
                }
                return Make(Math_kind::POWER, "", {std::move(base), this->Build(right)});
            }
            const int level = Precedence(node);
            Math_box a = this->Build(left);
            if (Precedence(left) < level) {
                a = Bracketed(std::move(a));
            }
            Math_box b = this->Build(right);
            const bool b_brackets = Precedence(right) <= level || (right.kind == Node_kind::UNARY && level >= 4);
            if (b_brackets) {
                b = Bracketed(std::move(b));
            }
            // 2π, 3√2, (1/2)x, 2√2π², 2(a + b): like in a textbook, without "·"
            if (node.operation == Operation::MULTIPLY) {
                const bool plain_number = left.kind == Node_kind::NUMBER && left.text.find_first_of("eEi") == std::string::npos;
                if (this->Starts_product(left) && (this->Is_letter_like(right) || (plain_number && b_brackets))) {
                    return Row({std::move(a), std::move(b)});
                }
            }
            return Row({std::move(a), Text(this->Operator_text(node)), std::move(b)});
        }

        Math_box Call(const Node& node) {
            if (this->Is_call_of(node, "Sqrt", 1)) {
                this->changed = true;
                return Make(Math_kind::ROOT, "", {this->Build(*node.children[0])});
            }
            if (this->Is_call_of(node, "Cbrt", 1)) {
                this->changed = true;
                return Make(Math_kind::ROOT, "", {this->Build(*node.children[0]), Text("3", Math_style::NUMBER)});
            }
            if (this->Is_call_of(node, "Root", 2)) { // Root(n, x)
                this->changed = true;
                return Make(Math_kind::ROOT, "", {this->Build(*node.children[1]), this->Build(*node.children[0])});
            }
            if (this->Is_call_of(node, "Abs", 1)) {
                this->changed = true;
                return Make(Math_kind::BRACKETS, "|", {this->Build(*node.children[0])});
            }
            const Math_style style = this->Style_at(node.operator_span.position, Math_style::BUILTIN);
            if (node.children.size() == 1 && node.children[0]->kind == Node_kind::LIST) {
                Math_box list = this->List(*node.children[0]);
                if (list.kind == Math_kind::MATRIX) { // Det[...], not Det([...])
                    return Row({Text(node.text, style), std::move(list)});
                }
            }
            return Row({Text(node.text, style), Bracketed(this->Joined(node.children))});
        }

        Math_box List(const Node& node) {
            // A matrix: at least two rows, all lists of the same length
            const auto& rows = node.children;
            const bool matrix = rows.size() >= 2 && !rows[0]->children.empty()
                             && std::ranges::all_of(rows, [&rows](const std::unique_ptr<Node>& row) {
                                    return row->kind == Node_kind::LIST && row->children.size() == rows[0]->children.size();
                                });
            if (!matrix) {
                return Make(Math_kind::BRACKETS, "[", {this->Joined(node.children)});
            }
            this->changed = true;
            std::vector<Math_box> boxes;
            for (const std::unique_ptr<Node>& row : rows) {
                std::vector<Math_box> cells;
                for (const std::unique_ptr<Node>& cell : row->children) {
                    cells.push_back(this->Build(*cell));
                }
                boxes.push_back(Row(std::move(cells)));
            }
            return Make(Math_kind::MATRIX, "", std::move(boxes));
        }
    };

    std::string_view Trimmed(std::string_view text) {
        const std::size_t first = text.find_first_not_of(' ');
        if (first == std::string_view::npos) {
            return {};
        }
        return text.substr(first, text.find_last_not_of(' ') - first + 1);
    }

    // "[[1, 2], [3, 4]]" as rows of cells (as text). Nothing when it is no list of at least two rows that are lists
    // of the same length.
    std::optional<std::vector<std::vector<std::string_view>>> Matrix_cells(std::string_view text) {
        if (!text.starts_with("[[") || !text.ends_with("]]")) {
            return std::nullopt;
        }
        std::vector<std::vector<std::string_view>> rows;
        int depth = 0;
        std::size_t cell_start = 0;
        for (std::size_t i = 0; i < text.size(); i++) {
            const char c = text[i];
            if (c == '[' || c == '(') {
                depth++;
                if (depth == 2 && c == '[') {
                    rows.emplace_back();
                    cell_start = i + 1;
                } else if (depth == 2 || (depth > 2 && c == '[')) {
                    return std::nullopt; // A bracket between the rows, or a list in a cell
                }
            } else if (c == ']' || c == ')') {
                if (depth == 2 && c == ']') {
                    rows.back().push_back(Trimmed(text.substr(cell_start, i - cell_start)));
                }
                depth--;
                if (depth < 0 || (depth == 0 && i + 1 != text.size())) {
                    return std::nullopt;
                }
            } else if (c == ',' && depth == 2) {
                rows.back().push_back(Trimmed(text.substr(cell_start, i - cell_start)));
                cell_start = i + 1;
            } else if (depth == 1 && c != ',' && c != ' ') {
                return std::nullopt; // A number between the rows: no matrix
            }
        }
        const bool same_length = !rows.empty() && std::ranges::all_of(rows, [&rows](const std::vector<std::string_view>& row) {
            return row.size() == rows[0].size() && std::ranges::none_of(row, [](std::string_view cell) { return cell.empty(); });
        });
        if (depth != 0 || rows.size() < 2 || !same_length) {
            return std::nullopt;
        }
        return rows;
    }

    // Plain text of a result, with "…e+30" as "…·10^30"
    void Add_result_text(std::vector<Math_box>& parts, std::string_view text, bool& changed) {
        std::size_t start = 0;
        for (std::size_t i = 1; i + 1 < text.size(); i++) {
            const auto before = static_cast<unsigned char>(text[i - 1]);
            const bool after_digit = std::isdigit(before) != 0 || before == 0xA6; // The last byte of "…"
            if (text[i] != 'e' || !after_digit) {
                continue;
            }
            std::size_t end = i + 1;
            if (text[end] == '+' || text[end] == '-') {
                end++;
            }
            while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end])) != 0) {
                end++;
            }
            const std::optional<std::string> exponent = Exponent_text(text.substr(i + 1, end - i - 1));
            if (!exponent) {
                continue;
            }
            for (Math_box& part : Power_of_ten(std::string(text.substr(start, i - start)), *exponent, Math_style::PLAIN)) {
                parts.push_back(std::move(part));
            }
            changed = true;
            start = end;
            i = end;
        }
        if (start < text.size()) {
            parts.push_back(Text(std::string(text.substr(start))));
        }
    }

    // ---- Layout: positions relative to the left end of the middle line ----

    // The middle of the text is this far below its top, in font sizes
    constexpr float TEXT_MIDDLE = 0.55f;
    constexpr float EXPONENT_SCALE = 0.7f;
    constexpr float INDEX_SCALE = 0.55f;
    // Exponents of exponents and root indices get no smaller than this, so a tower like 2^2^2^2 stays readable
    constexpr float SMALLEST_SCALE = 0.6f;

    struct Placed {
        float width = 0.0f;
        float ascent = 0.0f;  // Above the middle line
        float descent = 0.0f; // Below it
        std::vector<Math_piece> pieces;
    };

    void Append(Placed& target, const Placed& part, float dx, float dy) {
        for (Math_piece piece : part.pieces) {
            piece.x += dx;
            piece.y += dy;
            piece.x2 += dx;
            piece.y2 += dy;
            target.pieces.push_back(std::move(piece));
        }
    }

    void Add_line(Placed& target, float x, float y, float x2, float y2, float thickness) {
        target.pieces.push_back(Math_piece{true, x, y, x2, y2, thickness, {}, Math_style::PLAIN});
    }

    float Thickness(float size) {
        return std::max(1.0f, size * 0.06f);
    }

    std::string Closing_of(std::string_view opening) {
        return opening == "(" ? ")" : opening == "[" ? "]" : std::string(opening);
    }

    class Layouter {
    public:
        Layouter(const lang::Text_width& text_width, float font_size)
            : text_width(text_width), smallest_size(font_size * SMALLEST_SCALE) {}

        Placed Place(const Math_box& box, float size) const {
            switch (box.kind) {
                case Math_kind::TEXT:     return this->Place_text(box.text, box.style, size);
                case Math_kind::ROW:      return this->Place_row(box.children, size);
                case Math_kind::FRACTION: return this->Place_fraction(box, size);
                case Math_kind::POWER:    return this->Place_power(box, size);
                case Math_kind::ROOT:     return this->Place_root(box, size);
                case Math_kind::BRACKETS: return this->Place_brackets(box, size);
                case Math_kind::MATRIX:   return this->Place_matrix(box, size);
            }
            return {};
        }

    private:
        const lang::Text_width& text_width;
        const float smallest_size;

        float Smaller(float size, float scale) const {
            return std::max(size * scale, std::min(size, this->smallest_size));
        }

        Placed Place_text(const std::string& text, Math_style style, float size) const {
            Placed placed;
            placed.width = this->text_width(text, size);
            placed.ascent = size * TEXT_MIDDLE;
            placed.descent = size * (1.0f - TEXT_MIDDLE);
            placed.pieces.push_back(Math_piece{false, 0.0f, -size * TEXT_MIDDLE, 0.0f, 0.0f, size, text, style});
            return placed;
        }

        Placed Place_row(const std::vector<Math_box>& children, float size) const {
            Placed row;
            for (const Math_box& child : children) {
                const Placed part = this->Place(child, size);
                Append(row, part, row.width, 0.0f);
                row.width += part.width;
                row.ascent = std::max(row.ascent, part.ascent);
                row.descent = std::max(row.descent, part.descent);
            }
            if (children.empty()) {
                row.ascent = size * TEXT_MIDDLE;
                row.descent = size * (1.0f - TEXT_MIDDLE);
            }
            return row;
        }

        Placed Place_fraction(const Math_box& box, float size) const {
            const Placed top = this->Place(box.children[0], size);
            const Placed bottom = this->Place(box.children[1], size);
            const float gap = size * 0.12f;
            const float pad = size * 0.15f;
            Placed placed;
            placed.width = std::max(top.width, bottom.width) + 2.0f * pad;
            Add_line(placed, pad * 0.5f, 0.0f, placed.width - pad * 0.5f, 0.0f, Thickness(size));
            Append(placed, top, (placed.width - top.width) / 2.0f, -(gap + top.descent));
            Append(placed, bottom, (placed.width - bottom.width) / 2.0f, gap + bottom.ascent);
            placed.ascent = gap + top.ascent + top.descent;
            placed.descent = gap + bottom.ascent + bottom.descent;
            return placed;
        }

        Placed Place_power(const Math_box& box, float size) const {
            const Placed base = this->Place(box.children[0], size);
            const Placed exponent = this->Place(box.children[1], this->Smaller(size, EXPONENT_SCALE));
            // The exponent ends a bit above the middle of normal text, and near the top of a tall base
            const float exponent_bottom = -base.ascent + size * 0.45f;
            const float dy = exponent_bottom - exponent.descent;
            const float dx = base.width + size * 0.05f;
            Placed placed;
            Append(placed, base, 0.0f, 0.0f);
            Append(placed, exponent, dx, dy);
            placed.width = dx + exponent.width;
            placed.ascent = std::max(base.ascent, exponent.ascent - dy);
            placed.descent = std::max(base.descent, dy + exponent.descent);
            return placed;
        }

        Placed Place_root(const Math_box& box, float size) const {
            const Placed inside = this->Place(box.children[0], size);
            const float thickness = Thickness(size);
            const float top = -(inside.ascent + size * 0.12f);
            const float bottom = inside.descent + size * 0.05f;
            const float sign_width = size * 0.55f;
            const float pad = size * 0.1f;
            Placed placed;
            float x0 = 0.0f;
            if (box.children.size() > 1) { // The n of an n-th root, small above the hook
                const Placed index = this->Place(box.children[1], this->Smaller(size, INDEX_SCALE));
                x0 = std::max(0.0f, index.width - size * 0.25f);
                Append(placed, index, x0 + size * 0.25f - index.width, bottom - size * 0.5f - index.descent);
                placed.ascent = std::max(placed.ascent, -(bottom - size * 0.5f - index.descent - index.ascent));
            }
            // The root sign: a small hook, down to the bottom, up to the top, and the line over the number
            const float hook_y = bottom - size * 0.42f;
            Add_line(placed, x0, hook_y + size * 0.04f, x0 + size * 0.12f, hook_y - size * 0.02f, thickness);
            Add_line(placed, x0 + size * 0.12f, hook_y - size * 0.02f, x0 + size * 0.28f, bottom, thickness * 1.4f);
            Add_line(placed, x0 + size * 0.28f, bottom, x0 + sign_width, top, thickness);
            placed.width = x0 + sign_width + pad + inside.width + pad * 0.5f;
            Add_line(placed, x0 + sign_width, top, placed.width, top, thickness);
            Append(placed, inside, x0 + sign_width + pad, 0.0f);
            placed.ascent = std::max(placed.ascent, -top + thickness);
            placed.descent = bottom + thickness;
            return placed;
        }

        // Brackets as lines, as tall as what is inside
        Placed Stretched(const Placed& inside, const std::string& opening, float size) const {
            const float thickness = Thickness(size);
            const float top = -inside.ascent - size * 0.05f;
            const float bottom = inside.descent + size * 0.05f;
            const float bracket = size * 0.35f;
            const float gap = size * 0.08f;
            Placed placed;
            placed.width = 2.0f * (bracket + gap) + inside.width;
            const float w = placed.width;
            const float bend = (bottom - top) * 0.2f;
            const auto both_sides = [&](float x, float y, float x2, float y2) {
                Add_line(placed, x, y, x2, y2, thickness);
                Add_line(placed, w - x, y, w - x2, y2, thickness);
            };
            if (opening == "(") {
                both_sides(bracket * 0.9f, top, bracket * 0.35f, top + bend);
                both_sides(bracket * 0.35f, top + bend, bracket * 0.35f, bottom - bend);
                both_sides(bracket * 0.35f, bottom - bend, bracket * 0.9f, bottom);
            } else if (opening == "[") {
                both_sides(bracket * 0.85f, top, bracket * 0.3f, top);
                both_sides(bracket * 0.3f, top, bracket * 0.3f, bottom);
                both_sides(bracket * 0.3f, bottom, bracket * 0.85f, bottom);
            } else {
                both_sides(bracket * 0.5f, top, bracket * 0.5f, bottom);
            }
            Append(placed, inside, bracket + gap, 0.0f);
            placed.ascent = -top + thickness;
            placed.descent = bottom + thickness;
            return placed;
        }

        Placed Place_brackets(const Math_box& box, float size) const {
            const Placed inside = this->Place(box.children[0], size);
            const bool fits_text = inside.ascent <= size * (TEXT_MIDDLE + 0.05f) && inside.descent <= size * (1.05f - TEXT_MIDDLE);
            if (!fits_text) {
                return this->Stretched(inside, box.text, size);
            }
            // Normal height: the brackets of the font, like in the rest of the line
            const Placed opening = this->Place_text(box.text, Math_style::PLAIN, size);
            const Placed closing = this->Place_text(Closing_of(box.text), Math_style::PLAIN, size);
            Placed placed;
            Append(placed, opening, 0.0f, 0.0f);
            Append(placed, inside, opening.width, 0.0f);
            Append(placed, closing, opening.width + inside.width, 0.0f);
            placed.width = opening.width + inside.width + closing.width;
            placed.ascent = std::max(opening.ascent, inside.ascent);
            placed.descent = std::max(opening.descent, inside.descent);
            return placed;
        }

        Placed Place_matrix(const Math_box& box, float size) const {
            std::vector<std::vector<Placed>> cells;
            std::vector<float> column_widths;
            for (const Math_box& row : box.children) {
                std::vector<Placed> placed_row;
                for (std::size_t column = 0; column < row.children.size(); column++) {
                    placed_row.push_back(this->Place(row.children[column], size));
                    if (column_widths.size() <= column) {
                        column_widths.push_back(0.0f);
                    }
                    column_widths[column] = std::max(column_widths[column], placed_row.back().width);
                }
                cells.push_back(std::move(placed_row));
            }
            const float column_gap = size * 0.9f;
            const float row_gap = size * 0.25f;
            float height = 0.0f;
            for (const std::vector<Placed>& row : cells) {
                float ascent = 0.0f;
                float descent = 0.0f;
                for (const Placed& cell : row) {
                    ascent = std::max(ascent, cell.ascent);
                    descent = std::max(descent, cell.descent);
                }
                height += ascent + descent;
            }
            height += row_gap * static_cast<float>(cells.size() - 1);
            Placed grid;
            float y = -height / 2.0f; // The middle of the matrix on the middle line
            for (const std::vector<Placed>& row : cells) {
                float ascent = 0.0f;
                float descent = 0.0f;
                for (const Placed& cell : row) {
                    ascent = std::max(ascent, cell.ascent);
                    descent = std::max(descent, cell.descent);
                }
                float x = 0.0f;
                for (std::size_t column = 0; column < row.size(); column++) {
                    Append(grid, row[column], x + (column_widths[column] - row[column].width) / 2.0f, y + ascent);
                    x += column_widths[column] + column_gap;
                }
                grid.width = std::max(grid.width, x - column_gap);
                y += ascent + descent + row_gap;
            }
            grid.ascent = height / 2.0f;
            grid.descent = height / 2.0f;
            return this->Stretched(grid, "[", size);
        }
    };

    // ---- LaTeX ----

    // Text in LaTeX math: names of more than one letter upright, symbols as commands
    std::string Latex_text(std::string_view text) {
        struct Symbol {
            std::string_view text;
            std::string_view latex;
        };
        static const std::vector<Symbol> SYMBOLS = {
            {PI, "\\pi "}, {INFINITY_SIGN, "\\infty "}, {DOT, "\\cdot "}, {MINUS, "-"}, {LESS_EQUAL, "\\le "},
            {GREATER_EQUAL, "\\ge "}, {NOT_EQUAL, "\\ne "}, {ELLIPSIS, "\\ldots "}, {APPROX, "\\approx "},
            {"%", "\\%"}, {"&", "\\&"}, {"#", "\\#"}, {"_", "\\_"}, {"{", "\\{"}, {"}", "\\}"}, {"~", "\\sim "},
            {"^", "\\hat{}"}, {"\\", "\\backslash "}, {"$", "\\$"}, {"@", "\\mathbin{@}"},
        };
        std::string latex;
        std::size_t i = 0;
        while (i < text.size()) {
            if (std::isalpha(static_cast<unsigned char>(text[i])) != 0) {
                std::size_t end = i;
                while (end < text.size() && std::isalpha(static_cast<unsigned char>(text[end])) != 0) {
                    end++;
                }
                const std::string_view word = text.substr(i, end - i);
                if (word == "mod") {
                    latex += end < text.size() && text[end] == ' ' ? "\\bmod" : "\\bmod ";
                } else if (word.size() == 1) {
                    latex += word;
                } else {
                    latex += "\\mathrm{" + std::string(word) + "}";
                }
                i = end;
                continue;
            }
            bool found = false;
            for (const Symbol& symbol : SYMBOLS) {
                if (text.substr(i).starts_with(symbol.text)) {
                    i += symbol.text.size();
                    // "\cdot b", not "\cdot  b": the space is only needed before a letter ("\pi x"), and at the end,
                    // where the next part may start with one
                    const bool space_follows = i < text.size() && text[i] == ' ';
                    latex += space_follows && symbol.latex.ends_with(' ') ? symbol.latex.substr(0, symbol.latex.size() - 1) : symbol.latex;
                    found = true;
                    break;
                }
            }
            if (!found) {
                latex += text[i];
                i++;
            }
        }
        return latex;
    }
}

namespace lang {

    std::optional<Math_box> Math_of_input(std::string_view input, const std::vector<Highlight>& highlights, bool only_if_different) {
        const std::size_t first = input.find_first_not_of(' ');
        if (input.size() > MAX_MATH_TEXT || first == std::string_view::npos || input[first] == '/') {
            return std::nullopt; // Too long, empty, or a command
        }
        std::unique_ptr<Node> tree;
        try {
            tree = Parse(input);
        } catch (const std::exception&) {
            return std::nullopt;
        }
        if (!tree || tree->depth > MAX_MATH_DEPTH) {
            return std::nullopt;
        }
        Builder builder{input, highlights};
        Math_box box = builder.Build(*tree);
        if (only_if_different && !builder.changed) {
            return std::nullopt;
        }
        return box;
    }

    std::optional<Math_box> Math_of_result(std::string_view text) {
        if (text.size() > MAX_MATH_TEXT) {
            return std::nullopt;
        }
        // A matrix: "= " and the rows, each cell like a result of its own
        if (const std::size_t start = text.find('['); start != std::string_view::npos) {
            if (const auto rows = Matrix_cells(Trimmed(text.substr(start)))) {
                std::vector<Math_box> boxes;
                for (const std::vector<std::string_view>& row : *rows) {
                    std::vector<Math_box> cells;
                    for (const std::string_view cell : row) {
                        std::optional<Math_box> box = Math_of_result(cell);
                        cells.push_back(box ? std::move(*box) : Text(std::string(cell)));
                    }
                    boxes.push_back(Row(std::move(cells)));
                }
                return Row({Text(std::string(text.substr(0, start))), Make(Math_kind::MATRIX, "", std::move(boxes))});
            }
        }
        std::vector<Math_box> parts;
        bool changed = false;
        std::size_t plain_start = 0;
        std::size_t i = 0;
        while (i < text.size()) {
            if (text[i] != '(') {
                i++;
                continue;
            }
            // "(...)" with brackets inside: the exact value, when it can be read as a formula
            std::size_t depth = 0;
            std::size_t end = i;
            for (; end < text.size(); end++) {
                if (text[end] == '(') {
                    depth++;
                } else if (text[end] == ')' && --depth == 0) {
                    break;
                }
            }
            if (end >= text.size()) {
                break;
            }
            if (std::optional<Math_box> value = Math_of_input(text.substr(i + 1, end - i - 1))) {
                Add_result_text(parts, text.substr(plain_start, i - plain_start), changed);
                parts.push_back(Bracketed(std::move(*value)));
                changed = true;
                plain_start = end + 1;
            }
            i = end + 1;
        }
        Add_result_text(parts, text.substr(plain_start), changed);
        if (!changed) {
            return std::nullopt;
        }
        return Row(std::move(parts));
    }

    Math_layout Layout_math(const Math_box& box, float font_size, const Text_width& text_width) {
        const Placed placed = Layouter(text_width, font_size).Place(box, font_size);
        Math_layout layout;
        layout.width = placed.width;
        layout.height = placed.ascent + placed.descent;
        layout.middle = placed.ascent;
        layout.pieces.reserve(placed.pieces.size());
        for (Math_piece piece : placed.pieces) {
            piece.y += placed.ascent;
            piece.y2 += placed.ascent;
            layout.pieces.push_back(std::move(piece));
        }
        return layout;
    }

    std::string Math_to_latex(const Math_box& box) {
        std::string latex;
        switch (box.kind) {
            case Math_kind::TEXT:
                return Latex_text(box.text);
            case Math_kind::ROW:
                for (const Math_box& child : box.children) {
                    latex += Math_to_latex(child);
                }
                return latex;
            case Math_kind::FRACTION:
                return "\\frac{" + Math_to_latex(box.children[0]) + "}{" + Math_to_latex(box.children[1]) + "}";
            case Math_kind::POWER:
                return "{" + Math_to_latex(box.children[0]) + "}^{" + Math_to_latex(box.children[1]) + "}";
            case Math_kind::ROOT:
                if (box.children.size() > 1) {
                    return "\\sqrt[" + Math_to_latex(box.children[1]) + "]{" + Math_to_latex(box.children[0]) + "}";
                }
                return "\\sqrt{" + Math_to_latex(box.children[0]) + "}";
            case Math_kind::BRACKETS: {
                const std::string opening = box.text == "|" ? "|" : box.text;
                return "\\left" + opening + Math_to_latex(box.children[0]) + "\\right" + Closing_of(box.text);
            }
            case Math_kind::MATRIX:
                latex = "\\begin{bmatrix}";
                for (std::size_t row = 0; row < box.children.size(); row++) {
                    if (row > 0) {
                        latex += " \\\\ ";
                    }
                    const std::vector<Math_box>& cells = box.children[row].children;
                    for (std::size_t column = 0; column < cells.size(); column++) {
                        latex += (column > 0 ? " & " : "") + Math_to_latex(cells[column]);
                    }
                }
                return latex + "\\end{bmatrix}";
        }
        return latex;
    }
}
