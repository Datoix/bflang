#include "bflang/frontend/parser.hpp"

#include <charconv>
#include <string>

namespace bflang {

Parser::Parser(std::span<const Token> tokens, Diagnostics& diagnostics)
    : tokens_(tokens), diagnostics_(diagnostics) {}

const Token& Parser::peek() const {
    return tokens_[index_];
}

bool Parser::check(TokenKind kind) const {
    return peek().kind == kind;
}

const Token& Parser::advance() {
    const Token& token = peek();
    if (token.kind != TokenKind::EndOfFile) {
        ++index_;
    }
    return token;
}

bool Parser::match(TokenKind kind) {
    if (!check(kind)) {
        return false;
    }
    advance();
    return true;
}

bool Parser::expect(TokenKind kind, std::string_view message) {
    if (match(kind)) {
        return true;
    }
    error_at(peek(), message);
    return false;
}

void Parser::error_at(const Token& token, std::string_view message) {
    diagnostics_.emit(DiagnosticSeverity::Error, token.location, message);
}

std::optional<TypeAst> Parser::parse_type() {
    if (match(TokenKind::KwUint8)) {
        return TypeAst::Uint8;
    }
    if (match(TokenKind::KwVoid)) {
        return TypeAst::Void;
    }
    if (match(TokenKind::KwBool)) {
        return TypeAst::Bool;
    }
    error_at(peek(), "expected type name");
    return std::nullopt;
}

std::optional<Expr> Parser::parse_expr() {
    if (!check(TokenKind::Uint8Lit)) {
        error_at(peek(), "expected uint8 literal");
        return std::nullopt;
    }
    const Token& lit = advance();
    unsigned value = 0;
    const auto* first = lit.text.data();
    const auto* last = first + lit.text.size();
    const auto result = std::from_chars(first, last, value);
    if (result.ec != std::errc{} || result.ptr != last || value > 255) {
        error_at(lit, "uint8 literal out of range (0..255)");
        return std::nullopt;
    }
    Expr expr;
    expr.kind = ExprKind::Uint8Lit;
    expr.uint8_value = static_cast<std::uint8_t>(value);
    return expr;
}

std::optional<FunctionAst> Parser::parse_function() {
    if (!expect(TokenKind::KwFun, "expected 'fun'")) {
        return std::nullopt;
    }
    if (!check(TokenKind::Ident)) {
        error_at(peek(), "expected function name");
        return std::nullopt;
    }
    FunctionAst function;
    function.name = std::string{advance().text};

    if (!expect(TokenKind::LParen, "expected '('")) {
        return std::nullopt;
    }
    if (!expect(TokenKind::RParen, "expected ')'")) {
        return std::nullopt;
    }
    if (!expect(TokenKind::Arrow, "expected '->'")) {
        return std::nullopt;
    }

    const auto return_type = parse_type();
    if (!return_type) {
        return std::nullopt;
    }
    function.return_type = *return_type;

    const auto body = parse_expr();
    if (!body) {
        return std::nullopt;
    }
    function.body = *body;

    if (!expect(TokenKind::KwEnd, "expected 'end'")) {
        return std::nullopt;
    }
    match(TokenKind::Semi);  // optional end;
    return function;
}

std::optional<Ast> Parser::parse() {
    Ast ast;
    const auto function = parse_function();
    if (!function) {
        return std::nullopt;
    }
    ast.functions.push_back(*function);

    if (!check(TokenKind::EndOfFile)) {
        error_at(peek(), "expected end of file after function");
        return std::nullopt;
    }
    if (diagnostics_.has_errors()) {
        return std::nullopt;
    }
    return ast;
}

}  // namespace bflang
