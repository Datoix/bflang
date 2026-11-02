#pragma once

/// @file lexer.hpp
/// Characters → tokens. Skips whitespace and `//` comments.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/token.hpp"

#include <cstddef>
#include <string_view>
#include <vector>

namespace bflang {

struct Lexer {
    Lexer(std::string_view source, std::string_view filename,
          Diagnostics& diagnostics);

    /// Full scan ending with `TokenKind::EndOfFile`.
    [[nodiscard]] std::vector<Token> tokenize();

private:
    [[nodiscard]] bool at_end() const noexcept;
    /// True at EOF or when the next character is a newline (literal cannot cross lines).
    [[nodiscard]] bool at_line_end() const noexcept;
    [[nodiscard]] char peek() const noexcept;
    char advance() noexcept;
    void skip_trivia();
    [[nodiscard]] SourceLocation here() const noexcept;
    void emit_error(std::string_view message);

    [[nodiscard]] Token make(TokenKind kind, std::size_t begin) const;
    [[nodiscard]] Token lex_ident_or_keyword(std::size_t begin);
    [[nodiscard]] Token lex_number(std::size_t begin);
    /// `'x'` or `'\n'`-style escapes; the lexer validates and decodes them.
    [[nodiscard]] Token lex_char_literal(std::size_t begin);
    /// `"…"` with the same escapes as a char literal, decoded into `string_value`.
    [[nodiscard]] Token lex_string_literal(std::size_t begin);
    /// Skip junk until a closing `'` or line end after a bad character literal.
    void recover_char_literal();

    std::string_view source_;
    std::string_view filename_;
    Diagnostics& diagnostics_;
    std::size_t index_ = 0;
    std::size_t line_ = 1;
    std::size_t column_ = 1;
};

}  // namespace bflang
