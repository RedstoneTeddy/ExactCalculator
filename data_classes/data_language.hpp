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
        NUMBER,         // 12, 3.25, 1.5e10
        NAME,           // x, Sqrt, ans
        PLUS,           // +
        MINUS,          // -
        STAR,           // *
        SLASH,          // /
        PERCENT,        // %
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
        NUMBER,    // text = the number as typed
        NAME,      // text = the name
        UNARY,     // operation, children = {value}
        BINARY,    // operation, children = {left, right}
        CALL,      // text = function name, children = arguments
        LIST,      // children = items
        INDEX,     // children = {list, index}
        ASSIGN,    // text = variable name, children = {value}
        DEFINE,    // text = function name, children = {parameter names (NAME nodes)..., body}
        COUNT
    };

    enum class Operation {
        NONE,
        ADD, SUBTRACT, MULTIPLY, DIVIDE, MODULO, POWER,
        NEGATE, PLUS, NOT,
        LESS, GREATER, LESS_EQUAL, GREATER_EQUAL, EQUAL, NOT_EQUAL,
        AND, OR,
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

    // A place in the input where exactness was lost, and why (for /why)
    struct Loss {
        Span span;
        std::string reason;
    };
}
