#include "bflang/frontend/parser.hpp"

#include <charconv>
#include <string>
#include <utility>

namespace bflang {

Parser::Parser(std::span<const Token> tokens, Diagnostics& diagnostics)
    : tokens_(tokens), diagnostics_(diagnostics) {}

const Token& Parser::peek() const {
    return tokens_[index_];
}

const Token& Parser::peek_next() const {
    if (index_ + 1 >= tokens_.size()) {
        return tokens_.back();
    }
    return tokens_[index_ + 1];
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

std::optional<TypeName> Parser::parse_type() {
    if (match(TokenKind::KwUint8)) {
        return TypeName::Uint8;
    }
    if (match(TokenKind::KwVoid)) {
        return TypeName::Void;
    }
    if (match(TokenKind::KwBool)) {
        return TypeName::Bool;
    }
    error_at(peek(), "expected type name");
    return std::nullopt;
}

bool Parser::starts_declaration() const {
    return check(TokenKind::KwMut) || check(TokenKind::KwUint8) ||
           check(TokenKind::KwVoid) || check(TokenKind::KwBool);
}

bool Parser::starts_assignment() const {
    return check(TokenKind::Ident) && peek_next().kind == TokenKind::Equal;
}

std::optional<Expression> Parser::parse_primary() {
    if (check(TokenKind::Uint8Literal)) {
        const Token& lit = advance();
        unsigned value = 0;
        const auto* first = lit.text.data();
        const auto* last = first + lit.text.size();
        const auto result = std::from_chars(first, last, value);
        if (result.ec != std::errc{} || result.ptr != last || value > 255) {
            error_at(lit, "uint8 literal out of range (0..255)");
            return std::nullopt;
        }
        Expression expression;
        expression.kind = ExpressionKind::Uint8Literal;
        expression.uint8_value = static_cast<std::uint8_t>(value);
        return expression;
    }
    if (check(TokenKind::Ident)) {
        Expression expression;
        expression.kind = ExpressionKind::Variable;
        expression.name = std::string{advance().text};
        return expression;
    }
    error_at(peek(), "expected expression");
    return std::nullopt;
}

std::optional<Expression> Parser::parse_expression() {
    auto left = parse_primary();
    if (!left) {
        return std::nullopt;
    }
    while (match(TokenKind::Plus)) {
        auto right = parse_primary();
        if (!right) {
            return std::nullopt;
        }
        Expression sum;
        sum.kind = ExpressionKind::Add;
        sum.left = std::make_unique<Expression>(std::move(*left));
        sum.right = std::make_unique<Expression>(std::move(*right));
        left = std::move(sum);
    }
    return left;
}

std::optional<Statement> Parser::parse_declaration() {
    Statement statement;
    statement.kind = StatementKind::Declaration;
    statement.is_mutable = match(TokenKind::KwMut);

    const auto type = parse_type();
    if (!type) {
        return std::nullopt;
    }
    statement.type = *type;

    if (!check(TokenKind::Ident)) {
        error_at(peek(), "expected variable name");
        return std::nullopt;
    }
    statement.name = std::string{advance().text};

    if (!expect(TokenKind::Equal, "expected '=' in declaration")) {
        return std::nullopt;
    }
    auto init = parse_expression();
    if (!init) {
        return std::nullopt;
    }
    statement.expression = std::move(*init);

    if (!expect(TokenKind::Semi, "expected ';' after declaration")) {
        return std::nullopt;
    }
    return statement;
}

std::optional<Statement> Parser::parse_assignment() {
    Statement statement;
    statement.kind = StatementKind::Assignment;
    statement.name = std::string{advance().text};
    if (!expect(TokenKind::Equal, "expected '='")) {
        return std::nullopt;
    }
    auto value = parse_expression();
    if (!value) {
        return std::nullopt;
    }
    statement.expression = std::move(*value);
    if (!expect(TokenKind::Semi, "expected ';' after assignment")) {
        return std::nullopt;
    }
    return statement;
}

std::optional<FunctionDefinition> Parser::parse_function() {
    if (!expect(TokenKind::KwFun, "expected 'fun'")) {
        return std::nullopt;
    }
    if (!check(TokenKind::Ident)) {
        error_at(peek(), "expected function name");
        return std::nullopt;
    }
    FunctionDefinition function;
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

    while (starts_declaration() || starts_assignment()) {
        if (starts_declaration()) {
            auto statement = parse_declaration();
            if (!statement) {
                return std::nullopt;
            }
            function.statements.push_back(std::move(*statement));
        } else {
            auto statement = parse_assignment();
            if (!statement) {
                return std::nullopt;
            }
            function.statements.push_back(std::move(*statement));
        }
    }

    auto result = parse_expression();
    if (!result) {
        return std::nullopt;
    }
    function.result = std::move(*result);

    if (!expect(TokenKind::KwEnd, "expected 'end'")) {
        return std::nullopt;
    }
    match(TokenKind::Semi);
    return function;
}

std::optional<Program> Parser::parse() {
    Program program;
    auto function = parse_function();
    if (!function) {
        return std::nullopt;
    }
    program.functions.push_back(std::move(*function));

    if (!check(TokenKind::EndOfFile)) {
        error_at(peek(), "expected end of file after function");
        return std::nullopt;
    }
    if (diagnostics_.has_errors()) {
        return std::nullopt;
    }
    return program;
}

}  // namespace bflang
