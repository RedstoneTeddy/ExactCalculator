#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

// Plain data of the language: tokens and the tree that the parser builds

namespace dLanguage {

    // A part of the input text. Positions count bytes from the start of the input.
    struct Span {
        std::size_t position = 0;
        std::size_t length = 0;

        std::size_t End() const { return this->position + this->length; }
    };

    // Covers both spans and everything between them
    inline Span Join(const Span& first, const Span& last) {
        return Span{first.position, last.End() - first.position};
    }

    enum class Token_kind {
        NUMBER,         // 12, 3.25, 1.5e10, and imaginary numbers: 4i, 2.5e3i
        NAME,           // x, Sqrt, ans
        PLUS,           // +
        MINUS,          // -
        STAR,           // *
        SLASH,          // /
        PERCENT,        // %
        AT,             // @ (matrix product)
        CARET,          // ^
        LEFT_PAREN,     // (
        RIGHT_PAREN,    // )
        LEFT_BRACKET,   // [
        RIGHT_BRACKET,  // ]
        COMMA,          // ,
        ASSIGN,         // =
        DEFINE,         // :=
        EQUAL,          // ==
        NOT_EQUAL,      // !=
        LESS,           // <
        GREATER,        // >
        LESS_EQUAL,     // <=
        GREATER_EQUAL,  // >=
        AND,            // & (or &&)
        OR,             // | (or ||)
        NOT,            // !
        END,            // After the last token, so the parser never reads past the end
        COUNT
    };

    struct Token {
        Token_kind kind = Token_kind::END;
        std::string text; // As typed
        Span span;
    };

    enum class Node_kind {
        NUMBER,    // text = the number as typed ("4i" for an imaginary number)
        NAME,      // text = the name
        UNARY,     // operation, children = {value}
        BINARY,    // operation, children = {left, right}
        CALL,      // text = function name, children = arguments
        LIST,      // children = items
        INDEX,     // children = {list, index}
        ASSIGN,    // text = variable name, children = {value, indices...}: "x[1][0] = 5" has the indices 1 and 0
        DEFINE,    // text = function name, children = {parameter names (NAME nodes)..., body}
        COUNT
    };

    enum class Operation {
        NONE,
        ADD, SUBTRACT, MULTIPLY, DIVIDE, MODULO, POWER,
        NEGATE, PLUS, NOT,
        LESS, GREATER, LESS_EQUAL, GREATER_EQUAL, EQUAL, NOT_EQUAL,
        AND, OR,
        MATRIX_MULTIPLY, // @
        COUNT
    };

    // One node of the tree. The tree is parsed once and can be evaluated many times.
    struct Node {
        Node_kind kind = Node_kind::NUMBER;
        Operation operation = Operation::NONE;
        std::string text;
        std::vector<std::unique_ptr<Node>> children;
        Span span;          // The whole expression of this node in the input
        Span operator_span; // The operator of UNARY and BINARY nodes, the "=" of ASSIGN, the ":=" of DEFINE
        std::size_t depth = 1; // Levels of the tree from here down. The parser limits it (lang::MAX_TREE_DEPTH).
    };

    // A place in the input where exactness was lost, and why (for /why).
    // Inside a user function, "span" is the call in the input, and the place in the function is extra:
    //   3 * f(2)
    //       ^^^^ Rounded inside f:
    //   f(x) := Sqrt(x) + 1
    //           ^^^^^^^ This square root is not a fraction, so it was rounded to 120 (N + G) digits
    struct Loss {
        Span span;
        std::string reason;
        std::string function_name = {}; // Empty when it was not inside a user function
        std::string function_text = {}; // The definition, as typed: "f(x) := Sqrt(x) + 1"
        Span function_span = {};        // The place in function_text
    };
}
