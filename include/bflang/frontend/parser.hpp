#pragma once

/// @file parser.hpp
/// Tokens → abstract syntax tree.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/ast.hpp"
#include "bflang/frontend/token.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace bflang {

struct Parser {
    Parser(std::span<const Token> tokens, Diagnostics& diagnostics);

    [[nodiscard]] std::optional<Program> parse();

private:
    [[nodiscard]] const Token& peek() const;
    [[nodiscard]] const Token& peek_next() const;
    [[nodiscard]] bool check(TokenKind kind) const;
    const Token& advance();
    bool match(TokenKind kind);
    [[nodiscard]] bool expect(TokenKind kind, std::string_view message);

    [[nodiscard]] std::optional<FunctionDefinition> parse_function();
    [[nodiscard]] std::optional<TypeName> parse_type();
    [[nodiscard]] bool starts_declaration() const;
    [[nodiscard]] bool starts_assignment() const;
    [[nodiscard]] std::optional<Statement> parse_declaration();
    [[nodiscard]] std::optional<Statement> parse_assignment();
    [[nodiscard]] std::optional<Expression> parse_expression();
    [[nodiscard]] std::optional<Expression> parse_primary();

    void error_at(const Token& token, std::string_view message);

    std::span<const Token> tokens_;
    Diagnostics& diagnostics_;
    std::size_t index_ = 0;
};

}  // namespace bflang
