#pragma once

/// @file token.hpp
/// Lexer output. The parser consumes only this stream — never raw characters.

#include "bflang/common/source_location.hpp"

#include <string_view>

namespace bflang {

/// Lexeme category. Grow as Phase-1+ grammar expands.
enum class TokenKind {
    EndOfFile,

    Ident,
    Uint8Lit,

    KwFun,
    KwEnd,
    KwUint8,
    KwVoid,
    KwBool,

    LParen,
    RParen,
    Arrow,  // ->
    Semi,
};

/// One lexeme. `text` views the original source; that buffer must outlive the
/// token.
struct Token {
    TokenKind kind = TokenKind::EndOfFile;
    std::string_view text{};
    SourceLocation location{};
};

}  // namespace bflang
