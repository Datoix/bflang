#pragma once

/// @file parser.hpp
/// Tokens → abstract syntax tree.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/ast.hpp"
#include "bflang/frontend/token.hpp"

#include <cstddef>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace bflang {

struct Parser {
    Parser(std::span<const Token> tokens, Diagnostics& diagnostics);

    [[nodiscard]] std::optional<Program> parse();

private:
    [[nodiscard]] const Token& peek() const;
    [[nodiscard]] const Token& peek_next() const;
    [[nodiscard]] bool check(TokenKind kind) const;
    [[nodiscard]] bool check_any(std::initializer_list<TokenKind> kinds) const;
    const Token& advance();
    bool match(TokenKind kind);
    [[nodiscard]] bool expect(TokenKind kind, std::string_view message);

    [[nodiscard]] std::optional<FunctionDefinition> parse_function();
    [[nodiscard]] std::optional<Parameter> parse_parameter();
    /// Parses `uint8` / `bool` / `void`, optional `[N]` after `uint8`.
    [[nodiscard]] std::optional<std::pair<TypeName, std::size_t>> parse_type();
    [[nodiscard]] bool starts_declaration() const;
    [[nodiscard]] bool starts_assignment() const;
    [[nodiscard]] bool starts_call_statement() const;
    [[nodiscard]] bool starts_statement() const;
    [[nodiscard]] std::optional<Statement> parse_statement();
    [[nodiscard]] std::optional<Statement> parse_statement_inner();
    [[nodiscard]] std::optional<Statement> parse_declaration();
    [[nodiscard]] std::optional<Statement> parse_assignment(bool require_semicolon);
    [[nodiscard]] std::optional<Statement> parse_if();
    [[nodiscard]] std::optional<Statement> parse_while();
    [[nodiscard]] std::optional<Statement> parse_for();
    [[nodiscard]] std::optional<Statement> parse_print();
    [[nodiscard]] std::optional<Statement> parse_read();
    [[nodiscard]] std::optional<Statement> parse_break();
    [[nodiscard]] std::optional<Statement> parse_continue();
    [[nodiscard]] std::optional<std::vector<Statement>> parse_statement_list_until(
        TokenKind stop0, TokenKind stop1);
    [[nodiscard]] std::optional<Expression> parse_expression();
    [[nodiscard]] std::optional<Expression> parse_expression_inner();
    [[nodiscard]] std::optional<Expression> parse_condition();
    [[nodiscard]] std::optional<Expression> parse_bool_atom();
    /// Records the node's start position, then delegates to the `_inner` form.
    [[nodiscard]] std::optional<Expression> parse_primary();
    [[nodiscard]] std::optional<Expression> parse_primary_inner();
    /// `( expression )` — the parentheses themselves carry no node.
    [[nodiscard]] std::optional<Expression> parse_parenthesized();
    /// Prefix `-` / `~`, recursing so prefixes stack (`-~x`).
    [[nodiscard]] std::optional<Expression> parse_unary();
    /// Decimal literal; only `0..255` fits a `uint8`.
    [[nodiscard]] std::optional<Expression> parse_integer_literal();
    /// `'a'` / `'\n'` — a single `uint8` byte value.
    [[nodiscard]] std::optional<Expression> parse_char_literal();
    /// `"text"` — decoded by the lexer, valid only as a `print` operand.
    [[nodiscard]] std::optional<Expression> parse_string_literal();
    /// `true` / `false`.
    [[nodiscard]] std::optional<Expression> parse_bool_literal();
    /// `name`, `name[index]`, or `name(args…)`.
    [[nodiscard]] std::optional<Expression> parse_name_expression();
    [[nodiscard]] std::optional<Expression> parse_array_literal();
    [[nodiscard]] std::optional<std::size_t> parse_array_length();
    /// True if another binary arithmetic/bitwise op follows (needs parentheses).
    [[nodiscard]] bool check_arith_op() const;
    /// True if `and` / `or` or a comparison op follows (needs parentheses).
    [[nodiscard]] bool check_condition_op() const;
    void error_need_parens();

    void error_at(const Token& token, std::string_view message);

    std::span<const Token> tokens_;
    Diagnostics& diagnostics_;
    std::size_t index_ = 0;
};

}  // namespace bflang
