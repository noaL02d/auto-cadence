#pragma once

#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "ac/error.hpp"

namespace ac {

class DslError : public std::runtime_error {
public:
    DslError(std::string message, SourceSpan span)
        : std::runtime_error(std::move(message)), span(span) {}
    SourceSpan span;
};

enum class TokenKind {
    Identifier,
    String,
    Number,
    Duration,
    Punct,
    Newline,
    Comment,
    End,
};

struct Token {
    TokenKind kind = TokenKind::End;
    std::string text;
    double number = 0.0;  // duration values are milliseconds
    SourceSpan span;

    bool is(std::string_view value) const { return text == value; }
    bool is_ident() const { return kind == TokenKind::Identifier; }
};

// Tokenize a workflow DSL source. Throws DslError on lexical errors.
std::vector<Token> lex_dsl(std::string_view source);

}  // namespace ac
