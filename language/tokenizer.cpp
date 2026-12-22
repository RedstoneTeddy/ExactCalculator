#include "tokenizer.hpp"

#include <array>
#include <string>

#include "language_error.hpp"

// "Library-private" functions
namespace {
    using dLanguage::Span;
    using dLanguage::Token;
    using dLanguage::Token_kind;
    using lang::Language_error;

    bool Is_digit(char c) { return c >= '0' && c <= '9'; }
    bool Is_name_start(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
    bool Is_name_part(char c) { return Is_name_start(c) || Is_digit(c); }
    bool Is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

    struct Symbol {
        std::string_view text;
        Token_kind kind;
    };

    // Longer symbols first, so "<=" is found before "<"
    constexpr std::array<Symbol, 25> SYMBOLS = {{
        {":=", Token_kind::DEFINE}, {"==", Token_kind::EQUAL}, {"!=", Token_kind::NOT_EQUAL},
        {"<=", Token_kind::LESS_EQUAL}, {">=", Token_kind::GREATER_EQUAL},
        {"&&", Token_kind::AND}, {"||", Token_kind::OR},
        {"+", Token_kind::PLUS}, {"-", Token_kind::MINUS}, {"*", Token_kind::STAR}, {"/", Token_kind::SLASH},
        {"%", Token_kind::PERCENT}, {"@", Token_kind::AT}, {"^", Token_kind::CARET}, {"(", Token_kind::LEFT_PAREN},
        {")", Token_kind::RIGHT_PAREN}, {"[", Token_kind::LEFT_BRACKET}, {"]", Token_kind::RIGHT_BRACKET},
        {",", Token_kind::COMMA}, {"=", Token_kind::ASSIGN}, {"<", Token_kind::LESS}, {">", Token_kind::GREATER},
        {"&", Token_kind::AND}, {"|", Token_kind::OR}, {"!", Token_kind::NOT},
    }};

    class Tokenizer {
    public:
        explicit Tokenizer(std::string_view input) : input(input) {}

        std::vector<Token> Run() {
            std::vector<Token> tokens;
            while (true) {
                this->Skip_spaces();
                if (this->position >= this->input.size()) {
                    break;
                }
                tokens.push_back(this->Read_token());
            }
            tokens.push_back(Token{Token_kind::END, "", Span{this->input.size(), 0}});
            return tokens;
        }

    private:
        std::string_view input;
        std::size_t position = 0;

        char Peek(std::size_t ahead = 0) const {
            const std::size_t index = this->position + ahead;
            return index < this->input.size() ? this->input[index] : '\0';
        }

        void Skip_spaces() {
            while (this->position < this->input.size() && Is_space(this->input[this->position])) {
                this->position++;
            }
        }

        Token Make_token(Token_kind kind, std::size_t start) const {
            return Token{kind, std::string(this->input.substr(start, this->position - start)),
                         Span{start, this->position - start}};
        }

        Token Read_token() {
            const char c = this->Peek();
            if (Is_digit(c) || (c == '.' && Is_digit(this->Peek(1)))) {
                return this->Read_number();
            }
            if (Is_name_start(c)) {
                const std::size_t start = this->position;
                while (Is_name_part(this->Peek())) {
                    this->position++;
                }
                return this->Make_token(Token_kind::NAME, start);
            }
            this->Throw_if_misused_symbol();
            for (const Symbol& symbol : SYMBOLS) {
                if (this->input.substr(this->position).starts_with(symbol.text)) {
                    const std::size_t start = this->position;
                    this->position += symbol.text.size();
                    return this->Make_token(symbol.kind, start);
                }
            }
            this->Throw_unknown_character();
            return Token{}; // Never reached
        }

        // Things people type out of habit from other languages get a helpful message
        void Throw_if_misused_symbol() const {
            const char c = this->Peek();
            const Span here{this->position, 1};
            if (c == '{' || c == '}') {
                throw Language_error("Curly brackets { } are not used, use ( )", here);
            }
            if (c == '*' && this->Peek(1) == '*') {
                throw Language_error("Use ^ for powers", Span{this->position, 2});
            }
            if (c == ':' && this->Peek(1) != '=') {
                throw Language_error("Unknown character \":\" (a function is defined with :=)", here);
            }
            if (c == '.') {
                throw Language_error("A point must be part of a number, like 0.5", here);
            }
        }

        [[noreturn]] void Throw_unknown_character() const {
            // Mark the whole UTF-8 character, not just its first byte
            std::size_t length = 1;
            while (this->position + length < this->input.size()
                   && (static_cast<unsigned char>(this->input[this->position + length]) & 0xC0) == 0x80) {
                length++;
            }
            const std::string character(this->input.substr(this->position, length));
            throw Language_error("Unknown character \"" + character + "\"", Span{this->position, length});
        }

        // 12, 3.25, .5, 5., 1.5e10, 2E-3, and with an "i" behind it an imaginary number: 4i, 0.5i, 1e3i
        Token Read_number() {
            const std::size_t start = this->position;
            this->Skip_digits();
            if (this->Peek() == '.') {
                this->position++;
                this->Skip_digits();
            }
            if (this->Peek() == '.') {
                throw Language_error("A number can only have one point", Span{this->position, 1});
            }
            const bool has_exponent = this->Read_exponent();
            if (has_exponent && this->Peek() == '.') {
                throw Language_error("The exponent after \"e\" must be a whole number", Span{this->position, 1});
            }
            if (this->Peek() == 'i' && !Is_name_part(this->Peek(1))) {
                this->position++;
                return this->Make_token(Token_kind::NUMBER, start);
            }
            if (Is_name_start(this->Peek())) {
                // "2x", "2e", "3pi": we never multiply without "*", so this is a mistake
                std::size_t end = this->position;
                while (end < this->input.size() && Is_name_part(this->input[end])) {
                    end++;
                }
                throw Language_error("Write * between a number and a name", Span{start, end - start});
            }
            return this->Make_token(Token_kind::NUMBER, start);
        }

        void Skip_digits() {
            while (Is_digit(this->Peek())) {
                this->position++;
            }
        }

        // "e10", "E-3", "e+5". Only when digits follow, otherwise the "e" is not part of the number.
        bool Read_exponent() {
            if (this->Peek() != 'e' && this->Peek() != 'E') {
                return false;
            }
            std::size_t ahead = 1;
            if (this->Peek(ahead) == '+' || this->Peek(ahead) == '-') {
                ahead++;
            }
            if (!Is_digit(this->Peek(ahead))) {
                return false;
            }
            this->position += ahead;
            this->Skip_digits();
            return true;
        }
    };
}

namespace lang {

    std::vector<dLanguage::Token> Tokenize(std::string_view input) {
        return Tokenizer(input).Run();
    }
}
