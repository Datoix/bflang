#pragma once

/// @file ast.hpp
/// Abstract syntax tree for parsed bflang source.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bflang {

enum class TypeName {
    Uint8,
    Void,
    Bool,
};

enum class ExpressionKind {
    Uint8Literal,
    Variable,
    Add,
};

/// Value-producing node (literal, variable, or `a + b`).
struct Expression {
    ExpressionKind kind = ExpressionKind::Uint8Literal;
    std::uint8_t uint8_value = 0;
    std::string name;
    std::unique_ptr<Expression> left;
    std::unique_ptr<Expression> right;
};

enum class StatementKind {
    Declaration,
    Assignment,
};

/// Side-effecting construct ending with `;` (declare or assign).
struct Statement {
    StatementKind kind = StatementKind::Declaration;
    bool is_mutable = false;
    TypeName type = TypeName::Uint8;
    std::string name;
    Expression expression;
};

struct FunctionDefinition {
    std::string name;
    TypeName return_type = TypeName::Uint8;
    std::vector<Statement> statements;
    /// Trailing expression: function result (no `;`).
    Expression result;
};

struct Program {
    std::vector<FunctionDefinition> functions;
};

}  // namespace bflang
