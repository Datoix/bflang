#include "bflang/frontend/lexer.hpp"

#include <cctype>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace bflang {
namespace {

/// Keyword spellings → token kinds. Identifiers fall through as `Ident`.
///
/// A C array rather than `std::array<T, N>`: the size comes from the
/// initializer, so adding a keyword cannot desync a hand-counted `N`. That bug
/// already shipped once when `not` / `continue` were added.
constexpr std::pair<std::string_view, TokenKind> kKeywords[]{
    {"fun", TokenKind::KwFun},
    {"end", TokenKind::KwEnd},
    {"uint8", TokenKind::KwUint8},
    {"uint16", TokenKind::KwUint16},
    {"void", TokenKind::KwVoid},
    {"bool", TokenKind::KwBool},
    {"mut", TokenKind::KwMut},
    {"if", TokenKind::KwIf},
    {"else", TokenKind::KwElse},
    {"while", TokenKind::KwWhile},
    {"for", TokenKind::KwFor},
    {"true", TokenKind::KwTrue},
    {"false", TokenKind::KwFalse},
    {"print", TokenKind::KwPrint},
    {"read", TokenKind::KwRead},
    {"break", TokenKind::KwBreak},
    {"continue", TokenKind::KwContinue},
    {"and", TokenKind::KwAnd},
    {"or", TokenKind::KwOr},
    {"not", TokenKind::KwNot},
};

[[nodiscard]] TokenKind keyword_or_ident(std::string_view text) {
    for (const auto& [spelling, kind] : kKeywords) {
        if (text == spelling) {
            return kind;
        }
    }
    return TokenKind::Ident;
}

/// One escape letter after a backslash, shared by char and string literals.
[[nodiscard]] std::optional<std::uint8_t> decode_escape(char glyph) {
    switch (glyph) {
        case 'n':
            return static_cast<std::uint8_t>('\n');
        case 't':
            return static_cast<std::uint8_t>('\t');
        case 'r':
            return static_cast<std::uint8_t>('\r');
        case '\\':
            return static_cast<std::uint8_t>('\\');
        case '\'':
            return static_cast<std::uint8_t>('\'');
        case '"':
            return static_cast<std::uint8_t>('"');
        case '0':
            return 0;
        default:
            return std::nullopt;
    }
}

/// One-character tokens with no lookahead (not `=`, `!`, or `-`). Size is
/// implied by the initializer, same reasoning as `kKeywords`.
constexpr std::pair<char, TokenKind> kSingleCharTokens[]{
    {'(', TokenKind::LParen},
    {')', TokenKind::RParen},
    {'[', TokenKind::LBracket},
    {']', TokenKind::RBracket},
    {';', TokenKind::Semi},
    {',', TokenKind::Comma},
    {'+', TokenKind::Plus},
    {'*', TokenKind::Star},
    {'/', TokenKind::Slash},
    {'%', TokenKind::Percent},
    {'&', TokenKind::Ampersand},
    {'|', TokenKind::Pipe},
    {'^', TokenKind::Caret},
    {'~', TokenKind::Tilde},
};

[[nodiscard]] const TokenKind* single_char_token(char ch) {
    for (const auto& [glyph, kind] : kSingleCharTokens) {
        if (ch == glyph) {
            return &kind;
        }
    }
    return nullptr;
}

}  // namespace

Lexer::Lexer(std::string_view source, std::string_view filename,
             Diagnostics& diagnostics)
    : source_(source), filename_(filename), diagnostics_(diagnostics) {}

bool Lexer::at_end() const noexcept {
    return index_ >= source_.size();
}

bool Lexer::at_line_end() const noexcept {
    return at_end() || peek() == '\n';
}

char Lexer::peek() const noexcept {
    return at_end() ? '\0' : source_[index_];
}

char Lexer::advance() noexcept {
    const char ch = source_[index_++];
    if (ch == '\n') {
        ++line_;
        column_ = 1;
    } else {
        ++column_;
    }
    return ch;
}

SourceLocation Lexer::here() const noexcept {
    return SourceLocation{filename_, line_, column_};
}

void Lexer::emit_error(std::string_view message) {
    diagnostics_.emit(DiagnosticSeverity::Error, here(), message);
}

void Lexer::skip_trivia() {
    for (;;) {
        if (at_end()) {
            return;
        }
        const char ch = peek();
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            advance();
            continue;
        }
        if (ch == '/' && index_ + 1 < source_.size() &&
            source_[index_ + 1] == '/') {
            while (!at_end() && peek() != '\n') {
                advance();
            }
            continue;
        }
        return;
    }
}

Token Lexer::make(TokenKind kind, std::size_t begin) const {
    Token token;
    token.kind = kind;
    token.text = source_.substr(begin, index_ - begin);
    token.location = SourceLocation{filename_, line_, column_ - (index_ - begin)};
    // Recompute location from begin for correctness across newlines is hard;
    // tokens here do not span newlines, so start column = current - length.
    if (token.location.column == 0) {
        token.location.column = 1;
    }
    return token;
}

Token Lexer::lex_ident_or_keyword(std::size_t begin) {
    while (!at_end() && (std::isalnum(static_cast<unsigned char>(peek())) != 0 ||
                         peek() == '_')) {
        advance();
    }
    const std::string_view text = source_.substr(begin, index_ - begin);
    Token token;
    token.kind = keyword_or_ident(text);
    token.text = text;
    // Approximate start location: column after consuming word.
    token.location =
        SourceLocation{filename_, line_, column_ - text.size()};
    if (token.location.column == 0) {
        token.location.column = 1;
    }
    return token;
}

Token Lexer::lex_number(std::size_t begin) {
    while (!at_end() &&
           std::isdigit(static_cast<unsigned char>(peek())) != 0) {
        advance();
    }
    Token token;
    token.kind = TokenKind::IntegerLiteral;
    token.text = source_.substr(begin, index_ - begin);
    token.location =
        SourceLocation{filename_, line_, column_ - token.text.size()};
    if (token.location.column == 0) {
        token.location.column = 1;
    }
    return token;
}

void Lexer::recover_char_literal() {
    while (!at_line_end() && peek() != '\'') {
        advance();
    }
    if (peek() == '\'') {
        advance();
    }
}

Token Lexer::lex_char_literal(std::size_t begin) {
    advance();  // opening '

    if (at_line_end()) {
        emit_error("unterminated character literal");
        return make(TokenKind::CharLiteral, begin);
    }
    if (peek() == '\'') {
        emit_error("empty character literal");
        advance();  // closing '
        return make(TokenKind::CharLiteral, begin);
    }

    // Body: one plain character, or '\' plus one escape character. Decoding
    // belongs to the scope that owns characters, so the parser never has to
    // re-read token spelling to learn the value.
    std::uint8_t value = 0;
    if (peek() == '\\') {
        advance();
        if (at_line_end()) {
            emit_error("unterminated character literal");
            return make(TokenKind::CharLiteral, begin);
        }
        const auto decoded = decode_escape(peek());
        if (!decoded) {
            emit_error("unknown character escape");
        } else {
            value = *decoded;
        }
        advance();
    } else {
        value = static_cast<std::uint8_t>(peek());
        advance();
    }

    if (peek() != '\'') {
        emit_error("expected closing ' in character literal");
        recover_char_literal();
        return make(TokenKind::CharLiteral, begin);
    }
    advance();  // closing '
    Token token = make(TokenKind::CharLiteral, begin);
    token.char_value = value;
    return token;
}

Token Lexer::lex_string_literal(std::size_t begin) {
    advance();  // opening "
    std::string decoded;
    for (;;) {
        if (at_line_end()) {
            emit_error("unterminated string literal");
            break;
        }
        const char glyph = peek();
        if (glyph == '"') {
            advance();  // closing "
            break;
        }
        if (glyph == '\\') {
            advance();
            if (at_line_end()) {
                emit_error("unterminated string literal");
                break;
            }
            const auto escape = decode_escape(peek());
            if (!escape) {
                emit_error("unknown character escape");
            } else {
                decoded.push_back(static_cast<char>(*escape));
            }
            advance();
            continue;
        }
        decoded.push_back(glyph);
        advance();
    }
    Token token = make(TokenKind::StringLiteral, begin);
    token.string_value = std::move(decoded);
    return token;
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    while (!at_end()) {
        skip_trivia();
        if (at_end()) {
            break;
        }

        const std::size_t begin = index_;
        const char ch = peek();

        if (std::isalpha(static_cast<unsigned char>(ch)) != 0 || ch == '_') {
            tokens.push_back(lex_ident_or_keyword(begin));
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(ch)) != 0) {
            tokens.push_back(lex_number(begin));
            continue;
        }
        if (ch == '\'') {
            tokens.push_back(lex_char_literal(begin));
            continue;
        }
        if (ch == '"') {
            tokens.push_back(lex_string_literal(begin));
            continue;
        }

        if (const TokenKind* kind = single_char_token(ch); kind != nullptr) {
            advance();
            tokens.push_back(make(*kind, begin));
            continue;
        }
        if (ch == '=') {
            advance();
            if (peek() == '=') {
                advance();
                tokens.push_back(make(TokenKind::EqualEqual, begin));
            } else {
                tokens.push_back(make(TokenKind::Equal, begin));
            }
            continue;
        }
        if (ch == '!') {
            advance();
            if (peek() == '=') {
                advance();
                tokens.push_back(make(TokenKind::BangEqual, begin));
            } else {
                emit_error("unexpected character");
            }
            continue;
        }
        if (ch == '<') {
            advance();
            if (peek() == '<') {
                advance();
                tokens.push_back(make(TokenKind::LessLess, begin));
            } else if (peek() == '=') {
                advance();
                tokens.push_back(make(TokenKind::LessEqual, begin));
            } else {
                tokens.push_back(make(TokenKind::Less, begin));
            }
            continue;
        }
        if (ch == '>') {
            advance();
            if (peek() == '>') {
                advance();
                tokens.push_back(make(TokenKind::GreaterGreater, begin));
            } else if (peek() == '=') {
                advance();
                tokens.push_back(make(TokenKind::GreaterEqual, begin));
            } else {
                tokens.push_back(make(TokenKind::Greater, begin));
            }
            continue;
        }
        if (ch == '-') {
            advance();
            if (peek() == '>') {
                advance();
                tokens.push_back(make(TokenKind::Arrow, begin));
            } else {
                tokens.push_back(make(TokenKind::Minus, begin));
            }
            continue;
        }

        emit_error("unexpected character");
        advance();
    }

    Token eof;
    eof.kind = TokenKind::EndOfFile;
    eof.location = here();
    tokens.push_back(eof);
    return tokens;
}

}  // namespace bflang
