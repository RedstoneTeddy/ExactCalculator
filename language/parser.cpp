#include "parser.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "language_error.hpp"
#include "tokenizer.hpp"

// "Library-private" functions
namespace {
    using dLanguage::Node;
    using dLanguage::Node_kind;
    using dLanguage::Operation;
    using dLanguage::Span;
    using dLanguage::Token;
    using dLanguage::Token_kind;
    using lang::Language_error;
    using Node_pointer = std::unique_ptr<Node>;

    constexpr std::array<std::string_view, static_cast<std::size_t>(Operation::COUNT)> OPERATION_NAMES = {
        "None",
        "Add", "Subtract", "Multiply", "Divide", "Modulo", "Power",
        "Negate", "Plus", "Not",
        "Less", "Greater", "Less_equal", "Greater_equal", "Equal", "Not_equal",
        "And", "Or", "Matrix_multiply",
    };

    struct Binary_operator {
        Token_kind token;
        Operation operation;
    };

    constexpr std::array<Binary_operator, 2> ADDITIVE = {{
        {Token_kind::PLUS, Operation::ADD}, {Token_kind::MINUS, Operation::SUBTRACT},
    }};
    constexpr std::array<Binary_operator, 4> MULTIPLICATIVE = {{
        {Token_kind::STAR, Operation::MULTIPLY}, {Token_kind::SLASH, Operation::DIVIDE}, {Token_kind::PERCENT, Operation::MODULO},
        {Token_kind::AT, Operation::MATRIX_MULTIPLY},
    }};
    constexpr std::array<Binary_operator, 4> COMPARISONS = {{
        {Token_kind::LESS, Operation::LESS}, {Token_kind::GREATER, Operation::GREATER},
        {Token_kind::LESS_EQUAL, Operation::LESS_EQUAL}, {Token_kind::GREATER_EQUAL, Operation::GREATER_EQUAL},
    }};
    constexpr std::array<Binary_operator, 2> EQUALITIES = {{
        {Token_kind::EQUAL, Operation::EQUAL}, {Token_kind::NOT_EQUAL, Operation::NOT_EQUAL},
    }};
    constexpr std::array<Binary_operator, 1> ANDS = {{{Token_kind::AND, Operation::AND}}};
    constexpr std::array<Binary_operator, 1> ORS = {{{Token_kind::OR, Operation::OR}}};

    template <std::size_t COUNT>
    std::optional<Operation> Find_operation(const std::array<Binary_operator, COUNT>& operators, Token_kind kind) {
        for (const Binary_operator& candidate : operators) {
            if (candidate.token == kind) {
                return candidate.operation;
            }
        }
        return std::nullopt;
    }

    // Solve and Roots (in any case) take equations as arguments: Solve(x + y = 3, x - y = 1)
    bool Takes_equations(std::string_view name) {
        const auto same = [&](std::string_view other) {
            return std::ranges::equal(name, other, [](char a, char b) {
                const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
                return lower(a) == lower(b);
            });
        };
        return same("solve") || same("roots");
    }

    bool Starts_a_value(Token_kind kind) {
        return kind == Token_kind::NUMBER || kind == Token_kind::NAME || kind == Token_kind::LEFT_PAREN
            || kind == Token_kind::LEFT_BRACKET;
    }

    // Sets the span from the first to the last child and the depth, and checks the depth limit
    Node_pointer Finish_node(Node_pointer node) {
        std::size_t deepest = 0;
        for (const Node_pointer& child : node->children) {
            deepest = std::max(deepest, child->depth);
        }
        node->depth = deepest + 1;
        if (node->depth > lang::MAX_TREE_DEPTH) {
            throw Language_error("The calculation is too long (more than " + std::to_string(lang::MAX_TREE_DEPTH)
                                 + " steps inside each other), split it into several lines", node->operator_span);
        }
        return node;
    }

    Node_pointer Make_node(Node_kind kind, Operation operation, std::string text, std::vector<Node_pointer> children,
                           Span span, Span operator_span) {
        auto node = std::make_unique<Node>();
        node->kind = kind;
        node->operation = operation;
        node->text = std::move(text);
        node->children = std::move(children);
        node->span = span;
        node->operator_span = operator_span;
        return Finish_node(std::move(node));
    }

    Node_pointer Make_binary(Operation operation, Node_pointer left, Node_pointer right, Span operator_span) {
        const Span span = dLanguage::Join(left->span, right->span);
        std::vector<Node_pointer> children;
        children.push_back(std::move(left));
        children.push_back(std::move(right));
        return Make_node(Node_kind::BINARY, operation, "", std::move(children), span, operator_span);
    }

    class Parser {
    public:
        explicit Parser(std::vector<Token> tokens) : tokens(std::move(tokens)) {}

        Node_pointer Parse_line() {
            if (this->Current().kind == Token_kind::END) {
                throw Language_error("The input is empty", this->Current().span);
            }
            Node_pointer node = this->Parse_expression();
            if (this->Current().kind == Token_kind::DEFINE) {
                node = this->Parse_definition(std::move(node));
            }
            if (this->Current().kind != Token_kind::END) {
                this->Throw_unexpected(nullptr);
            }
            return node;
        }

    private:
        std::vector<Token> tokens;
        std::size_t index = 0;
        std::size_t nesting = 0;

        // Counts the nesting while it lives
        class Nesting_guard {
        public:
            Nesting_guard(Parser& parser, const Span& span) : parser(parser) {
                if (++this->parser.nesting > lang::MAX_NESTING) {
                    throw Language_error("Too many brackets, signs or ^ inside each other, the limit is "
                                         + std::to_string(lang::MAX_NESTING), span);
                }
            }
            ~Nesting_guard() { this->parser.nesting--; }
            Nesting_guard(const Nesting_guard&) = delete;
            Nesting_guard& operator=(const Nesting_guard&) = delete;

        private:
            Parser& parser;
        };

        const Token& Current() const { return this->tokens[this->index]; }

        // The END token is never passed, so Current() is always valid
        const Token& Advance() {
            const Token& token = this->tokens[this->index];
            if (token.kind != Token_kind::END) {
                this->index++;
            }
            return token;
        }

        // The current token can not come here. "opening" is the bracket we are inside, if any.
        [[noreturn]] void Throw_unexpected(const Token* opening) const {
            const Token& token = this->Current();
            if (opening != nullptr && token.kind == Token_kind::END) {
                throw Language_error("This bracket is never closed", opening->span);
            }
            if (Starts_a_value(token.kind)) {
                throw Language_error("Missing operator before this (like + or *)", token.span);
            }
            const bool is_closing = token.kind == Token_kind::RIGHT_PAREN || token.kind == Token_kind::RIGHT_BRACKET;
            if (is_closing && opening == nullptr) {
                throw Language_error("This bracket has no opening bracket", token.span);
            }
            if (token.kind == Token_kind::DEFINE) {
                throw Language_error("A function can only be defined at the start of the line, like f(x) := x^2", token.span);
            }
            if (token.kind == Token_kind::COMMA) {
                throw Language_error("A comma only separates arguments or list items", token.span);
            }
            if (opening != nullptr) {
                const std::string closing = opening->kind == Token_kind::LEFT_BRACKET ? "]" : ")";
                throw Language_error("Expected \"" + closing + "\" here", token.span);
            }
            throw Language_error("Unexpected \"" + token.text + "\" here", token.span);
        }

        // Reads the closing bracket that belongs to "opening"
        const Token& Expect_closing(const Token& opening, Token_kind closing_kind) {
            if (this->Current().kind != closing_kind) {
                this->Throw_unexpected(&opening);
            }
            return this->Advance();
        }

        // f(x, y) := body
        Node_pointer Parse_definition(Node_pointer head) {
            const Token define = this->Advance();
            if (head->kind != Node_kind::CALL) {
                throw Language_error("Write a function like f(x) := x^2", head->span);
            }
            for (std::size_t i = 0; i < head->children.size(); i++) {
                const Node& parameter = *head->children[i];
                if (parameter.kind != Node_kind::NAME) {
                    throw Language_error("A parameter must be a name", parameter.span);
                }
                for (std::size_t j = 0; j < i; j++) {
                    if (head->children[j]->text == parameter.text) {
                        throw Language_error("The parameter \"" + parameter.text + "\" is used twice", parameter.span);
                    }
                }
            }
            if (this->Current().kind == Token_kind::END) {
                throw Language_error("The function has no body after \":=\"", define.span);
            }
            Node_pointer body = this->Parse_expression();
            std::vector<Node_pointer> children = std::move(head->children);
            const Span span = dLanguage::Join(head->span, body->span);
            children.push_back(std::move(body));
            return Make_node(Node_kind::DEFINE, Operation::NONE, head->text, std::move(children), span, define.span);
        }

        // "equation": an argument of Solve or Roots, where "x^2 = 2" is an equation (see Parse_assignment)
        Node_pointer Parse_expression(bool equation = false) {
            const Nesting_guard guard(*this, this->Current().span);
            return this->Parse_assignment(equation);
        }

        // x = value. Right to left, so "x = y = 3" gives both the value 3.
        // In an equation the left side may be more than a name: "x + y = 3" is the comparison x + y == 3, which Solve
        // and Roots read as an equation. "x = 3" stays an assignment node; they read that as an equation too.
        Node_pointer Parse_assignment(bool equation) {
            Node_pointer left = this->Parse_binary_level(0);
            if (this->Current().kind != Token_kind::ASSIGN) {
                return left;
            }
            if (equation && left->kind != Node_kind::NAME) {
                const Span operator_span = this->Advance().span;
                Node_pointer right = this->Parse_binary_level(0);
                if (this->Current().kind == Token_kind::ASSIGN) {
                    throw Language_error("An equation has only one =", this->Current().span);
                }
                return Make_binary(Operation::EQUAL, std::move(left), std::move(right), operator_span);
            }
            const Token assign = this->Advance();
            // x[1][0] = 5: the indices, outermost first, and the variable under them
            std::vector<Node_pointer> indices;
            const Span left_span = left->span;
            Node_pointer target = std::move(left);
            while (target->kind == Node_kind::INDEX) {
                indices.insert(indices.begin(), std::move(target->children[1]));
                Node_pointer inner = std::move(target->children[0]);
                target = std::move(inner);
            }
            if (target->kind != Node_kind::NAME) {
                throw Language_error(indices.empty() ? "Only a name can get a value (use == to compare)"
                                                     : "Only an item of a variable can be changed, like x[0] = 1", left_span);
            }
            Node_pointer value = this->Parse_expression();
            const Span span = dLanguage::Join(left_span, value->span);
            std::vector<Node_pointer> children;
            children.push_back(std::move(value));
            for (Node_pointer& index : indices) {
                children.push_back(std::move(index));
            }
            return Make_node(Node_kind::ASSIGN, Operation::NONE, target->text, std::move(children), span, assign.span);
        }

        // The binary levels from weakest to strongest: | & (== !=) (< > <= >=) (+ -) (* / %).
        // Comparisons can not be chained: "1 < x < 3" would mean "(1 < x) < 3" in C, which is never meant.
        Node_pointer Parse_binary_level(int level) {
            switch (level) {
                case 0: return this->Parse_left_to_right(ORS, level);
                case 1: return this->Parse_left_to_right(ANDS, level);
                case 2: return this->Parse_not_chained(EQUALITIES, level);
                case 3: return this->Parse_not_chained(COMPARISONS, level);
                case 4: return this->Parse_left_to_right(ADDITIVE, level);
                case 5: return this->Parse_left_to_right(MULTIPLICATIVE, level);
                default: return this->Parse_unary();
            }
        }

        template <std::size_t COUNT>
        Node_pointer Parse_left_to_right(const std::array<Binary_operator, COUNT>& operators, int level) {
            Node_pointer left = this->Parse_binary_level(level + 1);
            while (const std::optional<Operation> operation = Find_operation(operators, this->Current().kind)) {
                const Span operator_span = this->Advance().span;
                Node_pointer right = this->Parse_binary_level(level + 1);
                left = Make_binary(*operation, std::move(left), std::move(right), operator_span);
            }
            return left;
        }

        template <std::size_t COUNT>
        Node_pointer Parse_not_chained(const std::array<Binary_operator, COUNT>& operators, int level) {
            Node_pointer left = this->Parse_binary_level(level + 1);
            const std::optional<Operation> operation = Find_operation(operators, this->Current().kind);
            if (!operation) {
                return left;
            }
            const Span operator_span = this->Advance().span;
            Node_pointer right = this->Parse_binary_level(level + 1);
            if (Find_operation(operators, this->Current().kind)) {
                throw Language_error("Comparisons can not be chained, write (a < b) & (b < c)", this->Current().span);
            }
            return Make_binary(*operation, std::move(left), std::move(right), operator_span);
        }

        // -x, +x, !x. Weaker than ^, so -2^2 = -4.
        Node_pointer Parse_unary() {
            const Token& token = this->Current();
            Operation operation = Operation::NONE;
            if (token.kind == Token_kind::MINUS) {
                operation = Operation::NEGATE;
            } else if (token.kind == Token_kind::PLUS) {
                operation = Operation::PLUS;
            } else if (token.kind == Token_kind::NOT) {
                operation = Operation::NOT;
            } else {
                return this->Parse_power();
            }
            const Nesting_guard guard(*this, token.span);
            const Span operator_span = this->Advance().span;
            Node_pointer value = this->Parse_unary();
            const Span span = dLanguage::Join(operator_span, value->span);
            std::vector<Node_pointer> children;
            children.push_back(std::move(value));
            return Make_node(Node_kind::UNARY, operation, "", std::move(children), span, operator_span);
        }

        // a ^ b, right to left: 2^3^2 = 2^9. The exponent may have a sign: 2^-3.
        Node_pointer Parse_power() {
            Node_pointer base = this->Parse_postfix();
            if (this->Current().kind != Token_kind::CARET) {
                return base;
            }
            const Nesting_guard guard(*this, this->Current().span);
            const Span operator_span = this->Advance().span;
            Node_pointer exponent = this->Parse_unary();
            return Make_binary(Operation::POWER, std::move(base), std::move(exponent), operator_span);
        }

        // x[0], x[1][2]
        Node_pointer Parse_postfix() {
            Node_pointer node = this->Parse_primary();
            while (true) {
                if (this->Current().kind == Token_kind::LEFT_PAREN) {
                    // "(2)(3)" or "x[0](3)": only a name can be called
                    throw Language_error("Missing operator before this (like + or *)", this->Current().span);
                }
                if (this->Current().kind != Token_kind::LEFT_BRACKET) {
                    return node;
                }
                const Token opening = this->Advance();
                if (this->Current().kind == Token_kind::RIGHT_BRACKET) {
                    throw Language_error("The index is missing", this->Current().span);
                }
                Node_pointer position = this->Parse_expression();
                const Token& closing = this->Expect_closing(opening, Token_kind::RIGHT_BRACKET);
                const Span span = dLanguage::Join(node->span, closing.span);
                std::vector<Node_pointer> children;
                children.push_back(std::move(node));
                children.push_back(std::move(position));
                node = Make_node(Node_kind::INDEX, Operation::NONE, "", std::move(children), span, opening.span);
            }
        }

        Node_pointer Parse_primary() {
            const Token& token = this->Current();
            switch (token.kind) {
                case Token_kind::NUMBER:
                    this->Advance();
                    return Make_node(Node_kind::NUMBER, Operation::NONE, token.text, {}, token.span, token.span);
                case Token_kind::NAME:
                    this->Advance();
                    if (this->Current().kind == Token_kind::LEFT_PAREN) {
                        return this->Parse_call(token);
                    }
                    return Make_node(Node_kind::NAME, Operation::NONE, token.text, {}, token.span, token.span);
                case Token_kind::LEFT_PAREN: {
                    const Token opening = this->Advance();
                    if (this->Current().kind == Token_kind::RIGHT_PAREN) {
                        throw Language_error("Empty brackets, expected a number here", this->Current().span);
                    }
                    Node_pointer inside = this->Parse_expression();
                    const Token& closing = this->Expect_closing(opening, Token_kind::RIGHT_PAREN);
                    // The brackets belong to the expression, so errors and /why marks include them
                    inside->span = dLanguage::Join(opening.span, closing.span);
                    return inside;
                }
                case Token_kind::LEFT_BRACKET: {
                    const Token opening = this->Advance();
                    std::vector<Node_pointer> items = this->Parse_items(opening, Token_kind::RIGHT_BRACKET);
                    const Span span = dLanguage::Join(opening.span, this->Advance().span);
                    return Make_node(Node_kind::LIST, Operation::NONE, "", std::move(items), span, opening.span);
                }
                case Token_kind::END:
                    throw Language_error("The input ends too early, expected a number here", token.span);
                default:
                    throw Language_error("Expected a number here", token.span);
            }
        }

        // name(arguments). The name token was already read.
        Node_pointer Parse_call(const Token& name) {
            const Token opening = this->Advance();
            std::vector<Node_pointer> arguments = this->Parse_items(opening, Token_kind::RIGHT_PAREN, Takes_equations(name.text));
            const Span span = dLanguage::Join(name.span, this->Advance().span);
            return Make_node(Node_kind::CALL, Operation::NONE, name.text, std::move(arguments), span, name.span);
        }

        // "a, b, c" up to the closing bracket, which is not read. Empty is allowed: f(), [].
        std::vector<Node_pointer> Parse_items(const Token& opening, Token_kind closing_kind, bool equations = false) {
            const Nesting_guard guard(*this, opening.span);
            std::vector<Node_pointer> items;
            if (this->Current().kind == closing_kind) {
                return items;
            }
            while (true) {
                if (this->Current().kind == Token_kind::COMMA || this->Current().kind == closing_kind) {
                    throw Language_error("Expected a number here", this->Current().span);
                }
                items.push_back(this->Parse_expression(equations));
                if (this->Current().kind == closing_kind) {
                    return items;
                }
                if (this->Current().kind != Token_kind::COMMA) {
                    this->Throw_unexpected(&opening);
                }
                this->Advance();
            }
        }
    };
}

namespace lang {

    std::unique_ptr<dLanguage::Node> Parse(std::string_view input) {
        return Parser(Tokenize(input)).Parse_line();
    }

    std::string Tree_to_text(const dLanguage::Node& node) {
        std::string name;
        std::vector<std::string> parts;
        switch (node.kind) {
            case Node_kind::NUMBER:
            case Node_kind::NAME:
                return node.text;
            case Node_kind::UNARY:
            case Node_kind::BINARY:
                name = OPERATION_NAMES[static_cast<std::size_t>(node.operation)];
                break;
            case Node_kind::CALL:   name = "Call";   parts.push_back(node.text); break;
            case Node_kind::LIST:   name = "List";   break;
            case Node_kind::INDEX:  name = "Index";  break;
            case Node_kind::ASSIGN: name = "Assign"; parts.push_back(node.text); break;
            case Node_kind::DEFINE: name = "Define"; parts.push_back(node.text); break;
            case Node_kind::COUNT:  break;
        }
        for (const Node_pointer& child : node.children) {
            parts.push_back(Tree_to_text(*child));
        }
        std::string text = name + "(";
        for (std::size_t i = 0; i < parts.size(); i++) {
            text += (i == 0 ? "" : ", ") + parts[i];
        }
        return text + ")";
    }
}
