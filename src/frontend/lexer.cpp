#include "bflang/frontend/lexer.hpp"

#include <cctype>

namespace bflang {

Lexer::Lexer(std::string_view source, std::string_view filename,
             Diagnostics& diagnostics)
    : source_(source), filename_(filename), diagnostics_(diagnostics) {}

bool Lexer::at_end() const noexcept {
    return index_ >= source_.size();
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
    TokenKind kind = TokenKind::Ident;
    if (text == "fun") {
        kind = TokenKind::KwFun;
    } else if (text == "end") {
        kind = TokenKind::KwEnd;
    } else if (text == "uint8") {
        kind = TokenKind::KwUint8;
    } else if (text == "void") {
        kind = TokenKind::KwVoid;
    } else if (text == "bool") {
        kind = TokenKind::KwBool;
    } else if (text == "mut") {
        kind = TokenKind::KwMut;
    }
    Token token;
    token.kind = kind;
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
    token.kind = TokenKind::Uint8Literal;
    token.text = source_.substr(begin, index_ - begin);
    token.location =
        SourceLocation{filename_, line_, column_ - token.text.size()};
    if (token.location.column == 0) {
        token.location.column = 1;
    }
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

        if (ch == '(') {
            advance();
            tokens.push_back(make(TokenKind::LParen, begin));
            continue;
        }
        if (ch == ')') {
            advance();
            tokens.push_back(make(TokenKind::RParen, begin));
            continue;
        }
        if (ch == ';') {
            advance();
            tokens.push_back(make(TokenKind::Semi, begin));
            continue;
        }
        if (ch == '=') {
            advance();
            tokens.push_back(make(TokenKind::Equal, begin));
            continue;
        }
        if (ch == '+') {
            advance();
            tokens.push_back(make(TokenKind::Plus, begin));
            continue;
        }
        if (ch == '-' && index_ + 1 < source_.size() &&
            source_[index_ + 1] == '>') {
            advance();
            advance();
            tokens.push_back(make(TokenKind::Arrow, begin));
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
