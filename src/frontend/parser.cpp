#include "bflang/frontend/parser.hpp"

#include <array>
#include <charconv>
#include <initializer_list>
#include <string>
#include <utility>

namespace bflang {
namespace {

constexpr std::array<std::pair<TokenKind, TypeName>, 4> kTypeKeywords{{
    {TokenKind::KwUint8, TypeName::Uint8},
    {TokenKind::KwUint16, TypeName::Uint16},
    {TokenKind::KwVoid, TypeName::Void},
    {TokenKind::KwBool, TypeName::Bool},
}};

}  // namespace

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

bool Parser::check_any(std::initializer_list<TokenKind> kinds) const {
    for (const TokenKind kind : kinds) {
        if (check(kind)) {
            return true;
        }
    }
    return false;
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

std::optional<std::size_t> Parser::parse_array_length() {
    if (!check(TokenKind::IntegerLiteral)) {
        error_at(peek(), "expected array length");
        return std::nullopt;
    }
    const Token& lit = advance();
    std::size_t value = 0;
    const auto* first = lit.text.data();
    const auto* last = first + lit.text.size();
    const auto result = std::from_chars(first, last, value);
    if (result.ec != std::errc{} || result.ptr != last || value == 0) {
        error_at(lit, "array length must be a positive integer");
        return std::nullopt;
    }
    return value;
}

std::optional<std::pair<TypeName, std::size_t>> Parser::parse_type() {
    for (const auto& [token_kind, type] : kTypeKeywords) {
        if (!match(token_kind)) {
            continue;
        }
        std::size_t array_length = 0;
        if (type == TypeName::Uint8 && match(TokenKind::LBracket)) {
            const auto length = parse_array_length();
            if (!length) {
                return std::nullopt;
            }
            if (!expect(TokenKind::RBracket, "expected ']' after array length")) {
                return std::nullopt;
            }
            array_length = *length;
        } else if (match(TokenKind::LBracket)) {
            error_at(peek(), "only uint8 arrays are supported");
            return std::nullopt;
        }
        return std::pair{type, array_length};
    }
    error_at(peek(), "expected type name");
    return std::nullopt;
}

bool Parser::starts_declaration() const {
    return check_any({TokenKind::KwMut, TokenKind::KwUint8, TokenKind::KwVoid,
                      TokenKind::KwBool});
}

bool Parser::starts_assignment() const {
    if (!check(TokenKind::Ident)) {
        return false;
    }
    if (peek_next().kind == TokenKind::Equal) {
        return true;
    }
    // Indexed assign: Ident '[' … ']' '=' — not a bare index expression.
    if (peek_next().kind != TokenKind::LBracket) {
        return false;
    }
    std::size_t i = index_ + 2;
    int depth = 1;
    while (i < tokens_.size() && depth > 0) {
        if (tokens_[i].kind == TokenKind::LBracket) {
            ++depth;
        } else if (tokens_[i].kind == TokenKind::RBracket) {
            --depth;
        } else if (tokens_[i].kind == TokenKind::EndOfFile) {
            return false;
        }
        ++i;
    }
    return i < tokens_.size() && tokens_[i].kind == TokenKind::Equal;
}

bool Parser::starts_call_statement() const {
    // Call statement only when `name(...);` — not a trailing call expression.
    if (!check(TokenKind::Ident) || peek_next().kind != TokenKind::LParen) {
        return false;
    }
    std::size_t i = index_ + 2;
    int depth = 1;
    while (i < tokens_.size() && depth > 0) {
        if (tokens_[i].kind == TokenKind::LParen) {
            ++depth;
        } else if (tokens_[i].kind == TokenKind::RParen) {
            --depth;
        } else if (tokens_[i].kind == TokenKind::EndOfFile) {
            return false;
        }
        ++i;
    }
    return i < tokens_.size() && tokens_[i].kind == TokenKind::Semi;
}

bool Parser::starts_statement() const {
    if (starts_declaration() || starts_assignment() || starts_call_statement()) {
        return true;
    }
    return check_any({TokenKind::KwIf, TokenKind::KwWhile, TokenKind::KwFor,
                      TokenKind::KwPrint, TokenKind::KwRead, TokenKind::KwBreak,
                      TokenKind::KwContinue});
}

std::optional<Expression> Parser::parse_array_literal() {
    Expression expression{.kind = ExpressionKind::ArrayLiteral};
    advance();  // [
    if (match(TokenKind::RBracket)) {
        error_at(peek(), "array literal cannot be empty");
        return std::nullopt;
    }
    while (true) {
        auto element = parse_expression();
        if (!element) {
            return std::nullopt;
        }
        expression.elements.push_back(std::move(*element));
        if (match(TokenKind::Comma)) {
            continue;
        }
        break;
    }
    if (!expect(TokenKind::RBracket, "expected ']' after array literal")) {
        return std::nullopt;
    }
    return expression;
}

bool Parser::check_arith_op() const {
    return check_any({TokenKind::Plus, TokenKind::Minus, TokenKind::Star,
                      TokenKind::Slash, TokenKind::Percent, TokenKind::Ampersand,
                      TokenKind::Pipe, TokenKind::Caret, TokenKind::LessLess,
                      TokenKind::GreaterGreater});
}

bool Parser::check_condition_op() const {
    return check_any({TokenKind::KwAnd, TokenKind::KwOr, TokenKind::EqualEqual,
                      TokenKind::BangEqual, TokenKind::Less, TokenKind::LessEqual,
                      TokenKind::Greater, TokenKind::GreaterEqual});
}

void Parser::error_need_parens() {
    error_at(peek(), "use parentheses to combine operators");
}

std::optional<Expression> Parser::parse_primary() {
    // One place stamps every expression node, so lowering can always name a
    // position. Inner nodes that already carry a location keep it.
    const SourceLocation start = peek().location;
    auto expression = parse_primary_inner();
    if (expression && expression->location.file.empty()) {
        expression->location = start;
    }
    return expression;
}

std::optional<Expression> Parser::parse_primary_inner() {
    if (check(TokenKind::LBracket)) {
        return parse_array_literal();
    }
    if (check(TokenKind::LParen)) {
        return parse_parenthesized();
    }
    if (check(TokenKind::Minus) || check(TokenKind::Tilde)) {
        return parse_unary();
    }
    if (check(TokenKind::IntegerLiteral)) {
        return parse_integer_literal();
    }
    if (check(TokenKind::CharLiteral)) {
        return parse_char_literal();
    }
    if (check(TokenKind::StringLiteral)) {
        return parse_string_literal();
    }
    if (check(TokenKind::KwTrue) || check(TokenKind::KwFalse)) {
        return parse_bool_literal();
    }
    if (check(TokenKind::Ident)) {
        return parse_name_expression();
    }
    error_at(peek(), "expected expression");
    return std::nullopt;
}

std::optional<Expression> Parser::parse_parenthesized() {
    advance();  // (
    auto inner = parse_expression();
    if (!inner) {
        return std::nullopt;
    }
    if (!expect(TokenKind::RParen, "expected ')' after expression")) {
        return std::nullopt;
    }
    return inner;
}

std::optional<Expression> Parser::parse_unary() {
    // Recursing through `parse_primary` lets prefixes stack: `-~x`, `--x`.
    const bool is_negation = check(TokenKind::Minus);
    advance();  // `-` or `~`
    auto operand = parse_primary();
    if (!operand) {
        return std::nullopt;
    }
    return Expression{
        .kind = is_negation ? ExpressionKind::Negate : ExpressionKind::BitNot,
        .right = std::make_unique<Expression>(std::move(*operand)),
    };
}

std::optional<Expression> Parser::parse_integer_literal() {
    const Token& literal = advance();
    unsigned value = 0;
    const auto* first = literal.text.data();
    const auto* last = first + literal.text.size();
    const auto result = std::from_chars(first, last, value);
    if (result.ec != std::errc{} || result.ptr != last || value > 65535U) {
        error_at(literal, "integer literal out of range (0..65535)");
        return std::nullopt;
    }
    return Expression{
        .kind = ExpressionKind::IntegerLiteral,
        .value = value,
    };
}

std::optional<Expression> Parser::parse_char_literal() {
    // Shape and escapes were validated by the lexer, which also decoded the
    // byte into `char_value`.
    const Token& literal = advance();
    return Expression{
        .kind = ExpressionKind::CharLiteral,
        .value = literal.char_value,
    };
}

std::optional<Expression> Parser::parse_string_literal() {
    const Token& literal = advance();
    return Expression{
        .kind = ExpressionKind::StringLiteral,
        .text = literal.string_value,
    };
}

std::optional<Expression> Parser::parse_bool_literal() {
    const bool value = check(TokenKind::KwTrue);
    advance();  // `true` or `false`
    return Expression{
        .kind = ExpressionKind::BoolLiteral,
        .bool_value = value,
    };
}

std::optional<Expression> Parser::parse_name_expression() {
    Expression expression{.name = std::string{advance().text}};
    if (match(TokenKind::LBracket)) {
        auto index = parse_expression();
        if (!index) {
            return std::nullopt;
        }
        if (!expect(TokenKind::RBracket, "expected ']' after index")) {
            return std::nullopt;
        }
        expression.kind = ExpressionKind::Index;
        expression.left = std::make_unique<Expression>(std::move(*index));
        return expression;
    }
    if (match(TokenKind::LParen)) {
        expression.kind = ExpressionKind::Call;
        if (!check(TokenKind::RParen)) {
            while (true) {
                auto argument = parse_expression();
                if (!argument) {
                    return std::nullopt;
                }
                expression.elements.push_back(std::move(*argument));
                if (match(TokenKind::Comma)) {
                    continue;
                }
                break;
            }
        }
        if (!expect(TokenKind::RParen, "expected ')' after call arguments")) {
            return std::nullopt;
        }
        return expression;
    }
    expression.kind = ExpressionKind::Variable;
    return expression;
}

std::optional<Expression> Parser::parse_expression() {
    const SourceLocation start = peek().location;
    auto expression = parse_expression_inner();
    if (expression && expression->location.file.empty()) {
        expression->location = start;
    }
    return expression;
}

std::optional<Expression> Parser::parse_expression_inner() {
    auto left = parse_primary();
    if (!left) {
        return std::nullopt;
    }

    ExpressionKind kind = ExpressionKind::Add;
    if (match(TokenKind::Plus)) {
        kind = ExpressionKind::Add;
    } else if (match(TokenKind::Minus)) {
        kind = ExpressionKind::Sub;
    } else if (match(TokenKind::Star)) {
        kind = ExpressionKind::Mul;
    } else if (match(TokenKind::Slash)) {
        kind = ExpressionKind::Div;
    } else if (match(TokenKind::Percent)) {
        kind = ExpressionKind::Mod;
    } else if (match(TokenKind::Ampersand)) {
        kind = ExpressionKind::BitAnd;
    } else if (match(TokenKind::Pipe)) {
        kind = ExpressionKind::BitOr;
    } else if (match(TokenKind::Caret)) {
        kind = ExpressionKind::BitXor;
    } else if (match(TokenKind::LessLess)) {
        kind = ExpressionKind::ShiftLeft;
    } else if (match(TokenKind::GreaterGreater)) {
        kind = ExpressionKind::ShiftRight;
    } else {
        return left;
    }

    auto right = parse_primary();
    if (!right) {
        return std::nullopt;
    }
    if (check_arith_op()) {
        error_need_parens();
        return std::nullopt;
    }
    return Expression{
        .kind = kind,
        .left = std::make_unique<Expression>(std::move(*left)),
        .right = std::make_unique<Expression>(std::move(*right)),
    };
}

std::optional<Expression> Parser::parse_bool_atom() {
    // Prefix `not` binds tighter than `and`/`or`: `not a and b` → `(not a) and b`.
    if (match(TokenKind::KwNot)) {
        auto operand = parse_bool_atom();
        if (!operand) {
            return std::nullopt;
        }
        return Expression{
            .kind = ExpressionKind::Not,
            .right = std::make_unique<Expression>(std::move(*operand)),
        };
    }

    // `(…)` may be `(Expression)` (e.g. `(a + b) == 3`) or `(Condition)`
    // (e.g. `(a and b) or c`). Prefer a complete expression through `)`.
    if (check(TokenKind::LParen)) {
        const std::size_t saved = index_;
        advance();  // (
        auto as_expression = parse_expression();
        if (as_expression && match(TokenKind::RParen)) {
            // Fall through to optional compare below using this expression.
            auto left = std::move(*as_expression);
            ExpressionKind kind = ExpressionKind::Equal;
            bool have_compare = true;
            if (match(TokenKind::EqualEqual)) {
                kind = ExpressionKind::Equal;
            } else if (match(TokenKind::BangEqual)) {
                kind = ExpressionKind::NotEqual;
            } else if (match(TokenKind::LessEqual)) {
                kind = ExpressionKind::LessEqual;
            } else if (match(TokenKind::Less)) {
                kind = ExpressionKind::Less;
            } else if (match(TokenKind::GreaterEqual)) {
                kind = ExpressionKind::GreaterEqual;
            } else if (match(TokenKind::Greater)) {
                kind = ExpressionKind::Greater;
            } else {
                have_compare = false;
            }
            if (!have_compare) {
                return left;
            }
            auto right = parse_primary();
            if (!right) {
                return std::nullopt;
            }
            if (check_any({TokenKind::EqualEqual, TokenKind::BangEqual,
                           TokenKind::Less, TokenKind::LessEqual,
                           TokenKind::Greater, TokenKind::GreaterEqual})) {
                error_need_parens();
                return std::nullopt;
            }
            return Expression{
                .kind = kind,
                .left = std::make_unique<Expression>(std::move(left)),
                .right = std::make_unique<Expression>(std::move(*right)),
            };
        }
        index_ = saved;
        advance();  // (
        auto as_condition = parse_condition();
        if (!as_condition) {
            return std::nullopt;
        }
        if (!expect(TokenKind::RParen, "expected ')' after condition")) {
            return std::nullopt;
        }
        return as_condition;
    }

    auto left = parse_primary();
    if (!left) {
        return std::nullopt;
    }

    ExpressionKind kind = ExpressionKind::Equal;
    bool have_compare = true;
    if (match(TokenKind::EqualEqual)) {
        kind = ExpressionKind::Equal;
    } else if (match(TokenKind::BangEqual)) {
        kind = ExpressionKind::NotEqual;
    } else if (match(TokenKind::LessEqual)) {
        kind = ExpressionKind::LessEqual;
    } else if (match(TokenKind::Less)) {
        kind = ExpressionKind::Less;
    } else if (match(TokenKind::GreaterEqual)) {
        kind = ExpressionKind::GreaterEqual;
    } else if (match(TokenKind::Greater)) {
        kind = ExpressionKind::Greater;
    } else {
        have_compare = false;
    }

    if (!have_compare) {
        return left;
    }

    auto right = parse_primary();
    if (!right) {
        return std::nullopt;
    }
    if (check_any({TokenKind::EqualEqual, TokenKind::BangEqual, TokenKind::Less,
                   TokenKind::LessEqual, TokenKind::Greater,
                   TokenKind::GreaterEqual})) {
        error_need_parens();
        return std::nullopt;
    }
    return Expression{
        .kind = kind,
        .left = std::make_unique<Expression>(std::move(*left)),
        .right = std::make_unique<Expression>(std::move(*right)),
    };
}

std::optional<Expression> Parser::parse_condition() {
    auto left = parse_bool_atom();
    if (!left) {
        return std::nullopt;
    }

    ExpressionKind kind = ExpressionKind::And;
    if (match(TokenKind::KwAnd)) {
        kind = ExpressionKind::And;
    } else if (match(TokenKind::KwOr)) {
        kind = ExpressionKind::Or;
    } else {
        return left;
    }

    auto right = parse_bool_atom();
    if (!right) {
        return std::nullopt;
    }
    if (check_condition_op()) {
        error_need_parens();
        return std::nullopt;
    }
    return Expression{
        .kind = kind,
        .left = std::make_unique<Expression>(std::move(*left)),
        .right = std::make_unique<Expression>(std::move(*right)),
    };
}

std::optional<Statement> Parser::parse_declaration() {
    Statement statement;
    statement.kind = StatementKind::Declaration;
    statement.is_mutable = match(TokenKind::KwMut);

    const auto type = parse_type();
    if (!type) {
        return std::nullopt;
    }
    statement.type = type->first;
    statement.array_length = type->second;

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

std::optional<Statement> Parser::parse_assignment(bool require_semicolon) {
    Statement statement;
    statement.kind = StatementKind::Assignment;
    statement.name = std::string{advance().text};
    if (match(TokenKind::LBracket)) {
        statement.is_indexed = true;
        auto index = parse_expression();
        if (!index) {
            return std::nullopt;
        }
        statement.index = std::move(*index);
        if (!expect(TokenKind::RBracket, "expected ']' after index")) {
            return std::nullopt;
        }
    }
    if (!expect(TokenKind::Equal, "expected '='")) {
        return std::nullopt;
    }
    auto value = parse_expression();
    if (!value) {
        return std::nullopt;
    }
    statement.expression = std::move(*value);
    if (require_semicolon &&
        !expect(TokenKind::Semi, "expected ';' after assignment")) {
        return std::nullopt;
    }
    return statement;
}

std::optional<std::vector<Statement>> Parser::parse_statement_list_until(
    TokenKind stop0, TokenKind stop1) {
    std::vector<Statement> statements;
    while (starts_statement()) {
        auto statement = parse_statement();
        if (!statement) {
            return std::nullopt;
        }
        statements.push_back(std::move(*statement));
    }
    if (!check(stop0) && !check(stop1)) {
        error_at(peek(), "expected statement or block end");
        return std::nullopt;
    }
    return statements;
}

std::optional<Statement> Parser::parse_if() {
    Statement statement;
    statement.kind = StatementKind::If;
    advance();  // if
    auto condition = parse_condition();
    if (!condition) {
        return std::nullopt;
    }
    statement.condition = std::move(*condition);

    auto then_body =
        parse_statement_list_until(TokenKind::KwElse, TokenKind::KwEnd);
    if (!then_body) {
        return std::nullopt;
    }
    statement.then_body = std::move(*then_body);

    if (match(TokenKind::KwElse)) {
        auto else_body =
            parse_statement_list_until(TokenKind::KwEnd, TokenKind::KwEnd);
        if (!else_body) {
            return std::nullopt;
        }
        statement.else_body = std::move(*else_body);
    }
    if (!expect(TokenKind::KwEnd, "expected 'end' after if")) {
        return std::nullopt;
    }
    return statement;
}

std::optional<Statement> Parser::parse_while() {
    Statement statement;
    statement.kind = StatementKind::While;
    advance();  // while
    auto condition = parse_condition();
    if (!condition) {
        return std::nullopt;
    }
    statement.condition = std::move(*condition);

    auto body = parse_statement_list_until(TokenKind::KwEnd, TokenKind::KwEnd);
    if (!body) {
        return std::nullopt;
    }
    statement.then_body = std::move(*body);
    if (!expect(TokenKind::KwEnd, "expected 'end' after while")) {
        return std::nullopt;
    }
    return statement;
}

std::optional<Statement> Parser::parse_for() {
    Statement statement;
    statement.kind = StatementKind::For;
    advance();  // for

    auto init = parse_declaration();
    if (!init) {
        return std::nullopt;
    }
    statement.is_mutable = init->is_mutable;
    statement.type = init->type;
    statement.array_length = init->array_length;
    statement.name = init->name;
    statement.expression = std::move(init->expression);

    auto condition = parse_condition();
    if (!condition) {
        return std::nullopt;
    }
    statement.condition = std::move(*condition);
    if (!expect(TokenKind::Semi, "expected ';' after for condition")) {
        return std::nullopt;
    }

    if (!starts_assignment()) {
        error_at(peek(), "expected assignment in for step");
        return std::nullopt;
    }
    auto step = parse_assignment(false);
    if (!step) {
        return std::nullopt;
    }
    statement.step_name = step->name;
    statement.step_expression = std::move(step->expression);

    auto body = parse_statement_list_until(TokenKind::KwEnd, TokenKind::KwEnd);
    if (!body) {
        return std::nullopt;
    }
    statement.then_body = std::move(*body);
    if (!expect(TokenKind::KwEnd, "expected 'end' after for")) {
        return std::nullopt;
    }
    return statement;
}

std::optional<Statement> Parser::parse_print() {
    advance();  // print
    auto value = parse_expression();
    if (!value) {
        return std::nullopt;
    }
    if (!expect(TokenKind::Semi, "expected ';' after print")) {
        return std::nullopt;
    }
    return Statement{
        .kind = StatementKind::Print,
        .expression = std::move(*value),
    };
}

std::optional<Statement> Parser::parse_read() {
    advance();  // read
    if (!check(TokenKind::Ident)) {
        error_at(peek(), "expected variable name after read");
        return std::nullopt;
    }
    std::string name{advance().text};
    // `read a[i];` fills one element; `read a;` fills a scalar.
    std::optional<Expression> index;
    if (match(TokenKind::LBracket)) {
        auto parsed = parse_expression();
        if (!parsed) {
            return std::nullopt;
        }
        if (!expect(TokenKind::RBracket, "expected ']' after index")) {
            return std::nullopt;
        }
        index = std::move(*parsed);
    }
    if (!expect(TokenKind::Semi, "expected ';' after read")) {
        return std::nullopt;
    }
    Statement statement{.kind = StatementKind::Read, .name = std::move(name)};
    if (index) {
        statement.is_indexed = true;
        statement.index = std::move(*index);
    }
    return statement;
}

std::optional<Statement> Parser::parse_break() {
    advance();  // break
    if (!expect(TokenKind::Semi, "expected ';' after break")) {
        return std::nullopt;
    }
    return Statement{.kind = StatementKind::Break};
}

std::optional<Statement> Parser::parse_continue() {
    advance();  // continue
    if (!expect(TokenKind::Semi, "expected ';' after continue")) {
        return std::nullopt;
    }
    return Statement{.kind = StatementKind::Continue};
}

std::optional<Statement> Parser::parse_statement() {
    const SourceLocation start = peek().location;
    auto statement = parse_statement_inner();
    if (statement && statement->location.file.empty()) {
        statement->location = start;
    }
    return statement;
}

std::optional<Statement> Parser::parse_statement_inner() {
    if (check(TokenKind::KwIf)) {
        return parse_if();
    }
    if (check(TokenKind::KwWhile)) {
        return parse_while();
    }
    if (check(TokenKind::KwFor)) {
        return parse_for();
    }
    if (check(TokenKind::KwPrint)) {
        return parse_print();
    }
    if (check(TokenKind::KwRead)) {
        return parse_read();
    }
    if (check(TokenKind::KwBreak)) {
        return parse_break();
    }
    if (check(TokenKind::KwContinue)) {
        return parse_continue();
    }
    if (starts_declaration()) {
        return parse_declaration();
    }
    if (starts_call_statement()) {
        // Call used as a statement: `foo(...);`
        auto call = parse_primary();
        if (!call || call->kind != ExpressionKind::Call) {
            return std::nullopt;
        }
        if (!expect(TokenKind::Semi, "expected ';' after call")) {
            return std::nullopt;
        }
        return Statement{
            .kind = StatementKind::ExpressionStatement,
            .expression = std::move(*call),
        };
    }
    if (starts_assignment()) {
        return parse_assignment(true);
    }
    error_at(peek(), "expected statement");
    return std::nullopt;
}

std::optional<Parameter> Parser::parse_parameter() {
    const SourceLocation start = peek().location;
    const bool is_mutable = match(TokenKind::KwMut);
    const auto type = parse_type();
    if (!type) {
        return std::nullopt;
    }
    if (!check(TokenKind::Ident)) {
        error_at(peek(), "expected parameter name");
        return std::nullopt;
    }
    return Parameter{
        .is_mutable = is_mutable,
        .type = type->first,
        .array_length = type->second,
        .name = std::string{advance().text},
        .location = start,
    };
}

std::optional<FunctionDefinition> Parser::parse_function() {
    const SourceLocation start = peek().location;
    if (!expect(TokenKind::KwFun, "expected 'fun'")) {
        return std::nullopt;
    }
    if (!check(TokenKind::Ident)) {
        error_at(peek(), "expected function name");
        return std::nullopt;
    }
    FunctionDefinition function;
    function.location = start;
    function.name = std::string{advance().text};

    if (!expect(TokenKind::LParen, "expected '('")) {
        return std::nullopt;
    }
    if (!check(TokenKind::RParen)) {
        while (true) {
            auto parameter = parse_parameter();
            if (!parameter) {
                return std::nullopt;
            }
            function.parameters.push_back(std::move(*parameter));
            if (match(TokenKind::Comma)) {
                continue;
            }
            break;
        }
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
    if (return_type->second != 0) {
        error_at(peek(), "functions cannot return arrays");
        return std::nullopt;
    }
    function.return_type = return_type->first;

    while (starts_statement()) {
        auto statement = parse_statement();
        if (!statement) {
            return std::nullopt;
        }
        function.statements.push_back(std::move(*statement));
    }

    if (function.return_type == TypeName::Void) {
        function.result = Expression{
            .kind = ExpressionKind::IntegerLiteral,
            .value = 0,
        };
    } else {
        auto result = parse_expression();
        if (!result) {
            return std::nullopt;
        }
        function.result = std::move(*result);
    }

    if (!expect(TokenKind::KwEnd, "expected 'end'")) {
        return std::nullopt;
    }
    match(TokenKind::Semi);
    return function;
}

std::optional<Program> Parser::parse() {
    Program program;
    while (check(TokenKind::KwFun)) {
        auto function = parse_function();
        if (!function) {
            return std::nullopt;
        }
        program.functions.push_back(std::move(*function));
    }

    if (program.functions.empty()) {
        error_at(peek(), "expected 'fun'");
        return std::nullopt;
    }
    if (!check(TokenKind::EndOfFile)) {
        error_at(peek(), "expected end of file after functions");
        return std::nullopt;
    }
    if (diagnostics_.has_errors()) {
        return std::nullopt;
    }
    return program;
}

}  // namespace bflang
