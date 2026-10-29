#pragma once

/// @file token.hpp
/// Lexer output. The parser consumes only this stream — never raw characters.

#include "bflang/common/source_location.hpp"

#include <string_view>

namespace bflang {

/// Lexeme category. Grow with keywords/operators as the grammar appears.
enum class TokenKind {
    /// Always last in a successful `tokenize()` result.
    EndOfFile,
};

/// One lexeme. `text` views the original source; that buffer must outlive the
/// token.
struct Token {
    TokenKind kind = TokenKind::EndOfFile;

    /// Spelling in the source; empty for synthetic tokens (e.g. EOF).
    std::string_view text{};

    /// First character of the lexeme.
    SourceLocation location{};
};

}  // namespace bflang
