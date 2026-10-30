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
    CharLiteral,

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
};

}  // namespace bflang
