#pragma once

/// @file parser.hpp
/// Tokens → AST for the Phase-1 minimal grammar.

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

    /// @return nullopt if diagnostics recorded an error.
    [[nodiscard]] std::optional<Ast> parse();

private:
    [[nodiscard]] const Token& peek() const;
    [[nodiscard]] bool check(TokenKind kind) const;
    const Token& advance();
    bool match(TokenKind kind);
    [[nodiscard]] bool expect(TokenKind kind, std::string_view message);

    [[nodiscard]] std::optional<FunctionAst> parse_function();
    [[nodiscard]] std::optional<TypeAst> parse_type();
    [[nodiscard]] std::optional<Expr> parse_expr();

    void error_at(const Token& token, std::string_view message);

    std::span<const Token> tokens_;
    Diagnostics& diagnostics_;
    std::size_t index_ = 0;
};

}  // namespace bflang
