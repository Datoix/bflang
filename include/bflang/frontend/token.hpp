#pragma once

/// @file token.hpp
/// Lexer output. The parser consumes only this stream — never raw characters.

#include "bflang/common/source_location.hpp"

#include <string_view>

namespace bflang {

enum class TokenKind {
    EndOfFile,

    Ident,
    Uint8Literal,

    KwFun,
    KwEnd,
    KwUint8,
    KwVoid,
    KwBool,
    KwMut,
    KwIf,
    KwElse,
    KwWhile,
    KwFor,

    LParen,
    RParen,
    Arrow,
    Semi,
    Equal,
    EqualEqual,
    BangEqual,
    Plus,
};

struct Token {
    TokenKind kind = TokenKind::EndOfFile;
    std::string_view text{};
    SourceLocation location{};
};

}  // namespace bflang
