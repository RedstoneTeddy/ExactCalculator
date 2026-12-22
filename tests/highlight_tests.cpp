#include "test_tools.hpp"

#include <optional>
#include <string>
#include <vector>

#include "../language/highlight.hpp"
#include "../language/session.hpp"

// Tests for the syntax highlighting (language/highlight): which part of an input gets which color

// "Library-private" functions
namespace {
    using lang::Highlight_kind;

    // The parts as text: "N{12}P{ + }B{Sqrt}P{(}..." (P plain, N number, B built-in, C command, K bracket)
    std::string Show(std::string_view input, const lang::Variables& variables, std::optional<std::size_t> cursor = std::nullopt) {
        const std::vector<lang::Highlight> parts = lang::Get_highlights(input, variables, cursor);
        std::string text;
        std::size_t covered = 0;
        for (const lang::Highlight& part : parts) {
            if (part.position != covered || part.length == 0) {
                return "gap or empty part at " + std::to_string(part.position);
            }
            covered += part.length;
            const char* letters = "PNBCK";
            text += letters[static_cast<int>(part.kind)];
            text += "{" + std::string(input.substr(part.position, part.length)) + "}";
        }
        return covered == input.size() ? text : "not all covered";
    }

    std::string Error_at(std::string_view input) {
        const std::optional<dLanguage::Span> span = lang::Find_token_error(input);
        return span ? std::to_string(span->position) + "+" + std::to_string(span->length) : "none";
    }

    void Test_kinds() {
        const lang::Variables none;
        Check_text("Numbers and built-ins", Show("12 + Sqrt(2.5e-3)*pi", none), "N{12}P{ + }B{Sqrt}P{(}N{2.5e-3}P{)*}B{pi}");
        Check_text("Names of the user", Show("a1 = x + ans", none), "P{a1 = x + ans}");
        Check_text("Point numbers", Show(".5 + 1.", none), "N{.5}P{ + }N{1.}");
        Check_text("An e that is no exponent", Show("2e + E", none), "N{2}P{e + }B{E}");
        Check_text("e is no constant, E is", Show("e*E", none), "P{e*}B{E}");
        Check_text("Empty", Show("", none), "");
        Check_text("Unfinished", Show("Round(Sqrt(2), ", none), "B{Round}P{(}B{Sqrt}P{(}N{2}P{), }");
        Check_text("Not a token", Show("2x @ 3", none), "N{2}P{x @ }N{3}");
        Check_text("Imaginary numbers", Show("3 + 4i - i", none), "N{3}P{ + }N{4i}P{ - }B{i}");
        Check_text("Lists", Show("[1, 2][0]", none), "P{[}N{1}P{, }N{2}P{][}N{0}P{]}");

        // A variable of the user with the name of a constant is the user's
        lang::Session session(1);
        session.Calculate("E = 5", dNumber::Precision{});
        Check_text("Own E", Show("E + Pi", session.Get_variables()), "P{E + }B{Pi}");

        Check_text("Command", Show("/save my test 2", none), "C{/save my test 2}");
        Check_text("Command with spaces before", Show("  /why", none), "P{  }C{/why}");
        Check_text("Functions of /graph", Show("/graph x^2; Sin(x)", none), "C{/graph}P{ x^}N{2}P{; }B{Sin}P{(x)}");
    }

    void Test_brackets() {
        const lang::Variables none;
        // The cursor right after a bracket marks it and its match; right before one too; after wins
        Check_text("After (", Show("Max(1, (2))", none, 4), "B{Max}K{(}N{1}P{, (}N{2}P{)}K{)}");
        Check_text("After )", Show("Max(1, (2))", none, 10), "B{Max}P{(}N{1}P{, }K{(}N{2}K{)}P{)}");
        Check_text("Before (", Show("(1)", none, 0), "K{(}N{1}K{)}");
        Check_text("After wins", Show("(1)(2)", none, 3), "K{(}N{1}K{)}P{(}N{2}P{)}");
        Check_text("Not at a bracket", Show("(1 + 2)", none, 3), "P{(}N{1}P{ + }N{2}P{)}");
        Check_text("No match yet", Show("Max(1, ", none, 4), "B{Max}P{(}N{1}P{, }");
        Check_text("Wrong kind", Show("(1]", none, 1), "P{(}N{1}P{]}");
        Check_text("Square brackets", Show("[1, [2]]", none, 8), "K{[}N{1}P{, [}N{2}P{]}K{]}");
        Check_text("No brackets in commands", Show("/save (a)", none, 7), "C{/save (a)}");
        Check_text("Cursor past the end", Show("(1)", none, 99), "P{(}N{1}P{)}");
        Check_text("No cursor", Show("(1)", none), "P{(}N{1}P{)}");
    }

    void Test_token_errors() {
        Check_text("Fine", Error_at("Sqrt(2) + x"), "none");
        Check_text("Unfinished is fine", Error_at("2 + (3"), "none");
        Check_text("Number and name", Error_at("1 + 2x"), "4+2");
        Check_text("Unknown sign", Error_at("3 $ 4"), "2+1");
        Check_text("Two points: the second", Error_at("1.2.3"), "3+1");
        Check_text("Commands are not checked", Error_at("/save a@b"), "none");
        Check_text("Empty", Error_at(""), "none");
    }
}

std::vector<Test> Get_highlight_tests() {
    return {
        Make_test("Highlighting: kinds", Test_kinds),
        Make_test("Highlighting: matching brackets", Test_brackets),
        Make_test("Highlighting: text that is no token", Test_token_errors),
    };
}
