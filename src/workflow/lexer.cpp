#include "ac/lexer.hpp"

#include <cctype>
#include <cstdlib>

namespace ac {
namespace {

class Lexer {
public:
    explicit Lexer(std::string_view source) : source_(source) {}

    std::vector<Token> run() {
        std::vector<Token> tokens;
        while (true) {
            Token token = next();
            if (token.kind == TokenKind::Newline) {
                if (!tokens.empty() && tokens.back().kind == TokenKind::Newline) continue;
            }
            tokens.push_back(token);
            if (token.kind == TokenKind::End) break;
        }
        return tokens;
    }

private:
    bool eof() const { return pos_ >= source_.size(); }
    char peek(std::size_t ahead = 0) const {
        return pos_ + ahead < source_.size() ? source_[pos_ + ahead] : '\0';
    }
    char take() {
        if (eof()) return '\0';
        const char c = source_[pos_++];
        if (c == '\n') {
            ++line_;
            column_ = 1;
        } else {
            ++column_;
        }
        return c;
    }
    SourceSpan span() const { return SourceSpan{line_, column_}; }

    void skip_horizontal_space() {
        while (!eof()) {
            const char c = peek();
            if (c == ' ' || c == '\t' || c == '\r') {
                take();
            } else {
                break;
            }
        }
    }

    Token next() {
        skip_horizontal_space();
        if (eof()) return Token{TokenKind::End, "", 0, span()};
        const SourceSpan start = span();
        const char c = peek();

        if (c == '\n') {
            take();
            return Token{TokenKind::Newline, "\n", 0, start};
        }
        if (c == '#') {
            take();
            std::string text;
            while (!eof() && peek() != '\n') text.push_back(take());
            return Token{TokenKind::Comment, text, 0, start};
        }
        if (c == '"' || c == '\'') return lex_string(c, start);
        if (std::isdigit(static_cast<unsigned char>(c))) return lex_number(start);
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') return lex_identifier(start);

        // Multi-character punctuation.
        auto two = [&](char a, char b) { return peek() == a && peek(1) == b; };
        if (two('=', '=') || two('!', '=') || two('>', '=') || two('<', '=') ||
            two('&', '&') || two('|', '|') || two('?', '?')) {
            std::string op;
            op.push_back(take());
            op.push_back(take());
            return Token{TokenKind::Punct, op, 0, start};
        }
        static const std::string single = "{}()[]:;,=+-*/<>!?.";
        if (single.find(c) != std::string::npos) {
            take();
            return Token{TokenKind::Punct, std::string(1, c), 0, start};
        }
        throw DslError(std::string("unexpected character '") + c + "'", start);
    }

    Token lex_string(char quote, SourceSpan start) {
        take();  // opening quote
        std::string value;
        while (true) {
            if (eof()) throw DslError("unterminated string", start);
            const char c = take();
            if (c == quote) break;
            if (c == '\n') throw DslError("newline in string literal", start);
            if (c != '\\') {
                value.push_back(c);
                continue;
            }
            if (eof()) throw DslError("unterminated escape", start);
            const char esc = take();
            switch (esc) {
            case 'n': value.push_back('\n'); break;
            case 'r': value.push_back('\r'); break;
            case 't': value.push_back('\t'); break;
            case '"': value.push_back('"'); break;
            case '\'': value.push_back('\''); break;
            case '\\': value.push_back('\\'); break;
            default: throw DslError(std::string("unknown escape \\") + esc, start);
            }
        }
        return Token{TokenKind::String, std::move(value), 0, start};
    }

    Token lex_number(SourceSpan start) {
        std::string text;
        while (!eof() && std::isdigit(static_cast<unsigned char>(peek()))) text.push_back(take());
        if (!eof() && peek() == '.') {
            text.push_back(take());
            if (!std::isdigit(static_cast<unsigned char>(peek()))) {
                throw DslError("expected digits after decimal point", start);
            }
            while (!eof() && std::isdigit(static_cast<unsigned char>(peek()))) text.push_back(take());
        }
        const double value = std::strtod(text.c_str(), nullptr);

        // Duration suffix, only when directly attached.
        if (!eof() && std::isalpha(static_cast<unsigned char>(peek()))) {
            std::string suffix;
            while (!eof() && std::isalpha(static_cast<unsigned char>(peek()))) {
                suffix.push_back(take());
            }
            double multiplier = 0;
            if (suffix == "ms") multiplier = 1;
            else if (suffix == "s") multiplier = 1000;
            else if (suffix == "m") multiplier = 60 * 1000;
            else if (suffix == "h") multiplier = 60 * 60 * 1000;
            if (multiplier == 0) {
                throw DslError("unknown duration suffix: " + suffix, start);
            }
            return Token{TokenKind::Duration, text + suffix, value * multiplier, start};
        }
        return Token{TokenKind::Number, text, value, start};
    }

    Token lex_identifier(SourceSpan start) {
        std::string text;
        while (!eof()) {
            const char c = peek();
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
                text.push_back(take());
            } else {
                break;
            }
        }
        return Token{TokenKind::Identifier, std::move(text), 0, start};
    }

    std::string_view source_;
    std::size_t pos_ = 0;
    int line_ = 1;
    int column_ = 1;
};

}  // namespace

std::vector<Token> lex_dsl(std::string_view source) {
    Lexer lexer(source);
    return lexer.run();
}

}  // namespace ac
