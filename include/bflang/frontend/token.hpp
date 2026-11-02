#pragma once

/// @file token.hpp
/// Lexer output. The parser consumes only this stream — never raw characters.

#include "bflang/common/source_location.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace bflang {

enum class TokenKind {
    EndOfFile,

    Ident,
    IntegerLiteral,
    CharLiteral,
    StringLiteral,

    KwFun,
    KwEnd,
    KwUint8,
    KwUint16,
    KwVoid,
    KwBool,
    KwMut,
    KwIf,
    KwElse,
    KwWhile,
    KwFor,
    KwTrue,
    KwFalse,
    KwPrint,
    KwRead,
    KwBreak,
    KwContinue,
    KwAnd,
    KwOr,
    KwNot,

    LParen,
    RParen,
    LBracket,
    RBracket,
    Arrow,
    Semi,
    Comma,
    Equal,
    EqualEqual,
    BangEqual,
    Less,
    LessLess,     ///< `<<`
    LessEqual,
    Greater,
    GreaterGreater,  ///< `>>`
    GreaterEqual,
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    Ampersand,  ///< Bitwise `&`.
    Pipe,       ///< Bitwise `|`.
    Caret,      ///< Bitwise `^`.
    Tilde,      ///< Bitwise unary `~`.
};

struct Token {
    TokenKind kind = TokenKind::EndOfFile;
    std::string_view text{};
    SourceLocation location{};
    /// Decoded value of a `CharLiteral`, escapes already resolved by the lexer.
    /// Kept out of `text` so the parser never re-reads token spelling.
    std::uint8_t char_value = 0;
    /// Decoded bytes of a `StringLiteral`. Owned because escapes make the value
    /// differ from the source slice.
    std::string string_value{};
};

}  // namespace bflang
