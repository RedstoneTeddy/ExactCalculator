#include "test_tools.hpp"

#include <array>
#include <string>
#include <vector>

#include "../language/language_error.hpp"
#include "../language/tokenizer.hpp"

// Tests for language/tokenizer and language/language_error

using dLanguage::Token;
using dLanguage::Token_kind;

// "Library-private" functions
namespace {
    constexpr std::array<std::string_view, static_cast<std::size_t>(Token_kind::COUNT)> KIND_NAMES = {
        "NUMBER", "NAME", "PLUS", "MINUS", "STAR", "SLASH", "PERCENT", "AT", "CARET", "LEFT_PAREN", "RIGHT_PAREN",
        "LEFT_BRACKET", "RIGHT_BRACKET", "COMMA", "ASSIGN", "DEFINE", "EQUAL", "NOT_EQUAL", "LESS", "GREATER",
        "LESS_EQUAL", "GREATER_EQUAL", "AND", "OR", "NOT", "END",
    };

    // The token texts with spaces between them, without END: "x = 2"
    std::string Texts(std::string_view input) {
        std::string text;
        for (const Token& token : lang::Tokenize(input)) {
            if (token.kind != Token_kind::END) {
                text += (text.empty() ? "" : " ") + token.text;
            }
        }
        return text;
    }

    // The kinds with spaces between them, with END: "NAME ASSIGN NUMBER END"
    std::string Kinds(std::string_view input) {
        std::string text;
        for (const Token& token : lang::Tokenize(input)) {
            text += (text.empty() ? "" : " ") + std::string(KIND_NAMES[static_cast<std::size_t>(token.kind)]);
        }
        return text;
    }

    // The error message, marked in the input: "2x\n^^ Write * between a number and a name"
    std::string Marked_error(std::string_view input) {
        try {
            lang::Tokenize(input);
        } catch (const lang::Language_error& e) {
            return lang::Mark_in_input(input, e.Get_span(), e.what());
        }
        return "(no error)";
    }

    void Test_tokens() {
        Check_text("Texts", Texts("x = 2 + 3.5e-3*f(4)"), "x = 2 + 3.5e-3 * f ( 4 )");
        Check_text("Kinds", Kinds("x = 2 + 3.5e-3*f(4)"),
                   "NAME ASSIGN NUMBER PLUS NUMBER STAR NAME LEFT_PAREN NUMBER RIGHT_PAREN END");
        Check_text("Empty", Kinds(""), "END");
        Check_text("Only spaces", Kinds(" \t\r\n "), "END");
        Check_text("No spaces", Texts("1+2*(3-4)/5%6^7"), "1 + 2 * ( 3 - 4 ) / 5 % 6 ^ 7");
        Check_text("Lists", Kinds("[1,2][0]"), "LEFT_BRACKET NUMBER COMMA NUMBER RIGHT_BRACKET LEFT_BRACKET NUMBER RIGHT_BRACKET END");
    }

    void Test_numbers() {
        for (const std::string text : {"12", "0", "007", "3.25", ".5", "5.", "1.5e10", "2E-3", "1e+5", "1.e5", ".5e-0"}) {
            Check_text(text + " kinds", Kinds(text), "NUMBER END");
            Check_text(text + " text", Texts(text), text);
        }
        const std::string long_number(10000, '7');
        Check_text("10000 digits", Kinds(long_number + ".5"), "NUMBER END");
        // A sign belongs to the number only after "e"
        Check_text("Minus", Kinds("-5"), "MINUS NUMBER END");
        Check_text("1e-3-2", Texts("1e-3-2"), "1e-3 - 2");
        // Two numbers next to each other are tokens; the parser complains about them
        Check_text("2 3", Kinds("2 3"), "NUMBER NUMBER END");
        Check_text("2 e", Kinds("2 e"), "NUMBER NAME END");
    }

    void Test_names() {
        Check_text("Names", Texts("x x_1 _a B2 Sqrt ans e"), "x x_1 _a B2 Sqrt ans e");
        Check_text("Kinds", Kinds("x_1 _"), "NAME NAME END");
        Check_text("Name then number", Kinds("x 2"), "NAME NUMBER END");
    }

    void Test_symbols() {
        Check_text("Comparisons", Kinds("< > <= >= == !="), "LESS GREATER LESS_EQUAL GREATER_EQUAL EQUAL NOT_EQUAL END");
        Check_text("Logic", Kinds("& | && || !"), "AND OR AND OR NOT END");
        Check_text("Assign and define", Kinds("= :="), "ASSIGN DEFINE END");
        Check_text("Not and assign", Kinds("! ="), "NOT ASSIGN END");
        Check_text("Matrix product", Kinds("A@B"), "NAME AT NAME END");
        Check_text("Imaginary numbers", Kinds("4i + 2.5e3i - i"), "NUMBER PLUS NUMBER MINUS NAME END");
        Check_text("Imaginary text", Texts("3i/4"), "3i / 4");
        Check_text("Not i, a name", Marked_error("2in"), "2in\n^^^ Write * between a number and a name");
        Check_text("!!x", Kinds("!!x"), "NOT NOT NAME END");
        Check_text("x<=-1", Kinds("x<=-1"), "NAME LESS_EQUAL MINUS NUMBER END");
        Check_text("x==-1", Kinds("x==-1"), "NAME EQUAL MINUS NUMBER END");
        Check_text("===", Kinds("==="), "EQUAL ASSIGN END");
        Check_text("&&&", Kinds("&&&"), "AND AND END");
    }

    void Test_positions() {
        const std::vector<Token> tokens = lang::Tokenize("  12 +x");
        Check_equal("Count", tokens.size(), 4u);
        Check_equal("12 position", tokens[0].span.position, 2u);
        Check_equal("12 length", tokens[0].span.length, 2u);
        Check_equal("+ position", tokens[1].span.position, 5u);
        Check_equal("x position", tokens[2].span.position, 6u);
        Check_equal("END position", tokens[3].span.position, 7u);
        Check_equal("END length", tokens[3].span.length, 0u);
        const std::vector<Token> symbols = lang::Tokenize("a<=b");
        Check_equal("<= position", symbols[1].span.position, 1u);
        Check_equal("<= length", symbols[1].span.length, 2u);
    }

    void Test_errors() {
        Check_text("2x", Marked_error("2x"), "2x\n^^ Write * between a number and a name");
        Check_text("2e", Marked_error("1 + 2e"), "1 + 2e\n    ^^ Write * between a number and a name");
        Check_text("3pi", Marked_error("3pi"), "3pi\n^^^ Write * between a number and a name");
        Check_text("1e-", Marked_error("1e-"), "1e-\n^^ Write * between a number and a name");
        Check_text("1e5x", Marked_error("1e5x"), "1e5x\n^^^^ Write * between a number and a name");
        Check_text("1.2.3", Marked_error("1.2.3"), "1.2.3\n   ^ A number can only have one point");
        Check_text("5..", Marked_error("5.."), "5..\n  ^ A number can only have one point");
        Check_text("1e5.5", Marked_error("1e5.5"), "1e5.5\n   ^ The exponent after \"e\" must be a whole number");
        Check_text("Point", Marked_error("x . 5"), "x . 5\n  ^ A point must be part of a number, like 0.5");
        Check_text("Curly", Marked_error("f{x}"), "f{x}\n ^ Curly brackets { } are not used, use ( )");
        Check_text("**", Marked_error("2**3"), "2**3\n ^^ Use ^ for powers");
        Check_text(":", Marked_error("f(x): x"), "f(x): x\n    ^ Unknown character \":\" (a function is defined with :=)");
        Check_text("$", Marked_error("1 $ 2"), "1 $ 2\n  ^ Unknown character \"$\"");
        Check_text(";", Marked_error("1;"), "1;\n ^ Unknown character \";\"");
        // UTF-8: the whole character is shown, and the mark counts characters, not bytes
        Check_text("×", Marked_error("2 \xC3\x97 3"), "2 \xC3\x97 3\n  ^ Unknown character \"\xC3\x97\"");
        const std::string emoji = "\xF0\x9F\x98\x80"; // 4 bytes
        Check_text("Emoji", Marked_error("1+" + emoji), "1+" + emoji + "\n  ^ Unknown character \"" + emoji + "\"");
    }

    void Test_marks() {
        using dLanguage::Span;
        Check_text("Middle", lang::Mark_in_input("5 + * 3", Span{4, 1}, "Expected a number here"),
                   "5 + * 3\n    ^ Expected a number here");
        Check_text("Longer", lang::Mark_in_input("Sqrt(2) + 1", Span{0, 7}, "Why"), "Sqrt(2) + 1\n^^^^^^^ Why");
        Check_text("At the end", lang::Mark_in_input("1 +", Span{3, 0}, "Ends"), "1 +\n   ^ Ends");
        // "π" has 2 bytes, but is one character: 4 spaces before the mark, not 5
        Check_text("After π", lang::Mark_in_input("\xCF\x80 + @", Span{5, 1}, "x"), "\xCF\x80 + @\n    ^ x");
        Check_text("No message", lang::Mark_in_input("ab", Span{1, 1}, ""), "ab\n ^");
        // A span behind the input (should not happen) is cut, not a crash
        Check_text("Behind", lang::Mark_in_input("ab", Span{10, 5}, "x"), "ab\n  ^ x");
    }
}

std::vector<Test> Get_tokenizer_tests() {
    return {
        Make_test("Tokenizer: tokens", Test_tokens),
        Make_test("Tokenizer: numbers", Test_numbers),
        Make_test("Tokenizer: names", Test_names),
        Make_test("Tokenizer: symbols", Test_symbols),
        Make_test("Tokenizer: positions", Test_positions),
        Make_test("Tokenizer: errors", Test_errors),
        Make_test("Tokenizer: marks under the input", Test_marks),
    };
}
