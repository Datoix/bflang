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
    CharLiteral,  ///< `'…'` — stored in `uint8_value`.
    BoolLiteral,
    Variable,
    Call,  ///< `name(args…)` — `elements` holds arguments.
    Add,
    Sub,     ///< Binary `left - right`.
    Negate,  ///< Unary `-right`.
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
};

/// Value-producing node (literals, variable, ops, calls, comparisons).
struct Expression {
    ExpressionKind kind = ExpressionKind::Uint8Literal;
    std::uint8_t uint8_value = 0;
    bool bool_value = false;
    std::string name;
    std::unique_ptr<Expression> left;
    std::unique_ptr<Expression> right;
    std::vector<Expression> elements;
};

enum class StatementKind {
    Declaration,
    Assignment,
    If,
    While,
    For,
    Print,
    Read,
    Break,
    ExpressionStatement,  ///< Call used as a statement (`foo();`).
};

/// Function parameter (`mut?` type name).
struct Parameter {
    bool is_mutable = false;
    TypeName type = TypeName::Uint8;
    std::string name;
};

/// Declaration, assignment, or control-flow statement.
struct Statement {
    StatementKind kind = StatementKind::Declaration;
    bool is_mutable = false;
    TypeName type = TypeName::Uint8;
    std::string name;
    Expression expression;

    Expression condition;
    std::vector<Statement> then_body;
    std::vector<Statement> else_body;

    /// For-loop step target and RHS (`i = i + 1`).
    std::string step_name;
    Expression step_expression;
};

struct FunctionDefinition {
    std::string name;
    TypeName return_type = TypeName::Uint8;
    std::vector<Parameter> parameters;
    std::vector<Statement> statements;
    /// Trailing expression: function result (no `;`). Omitted for `void`.
    Expression result;
};

struct Program {
    std::vector<FunctionDefinition> functions;
};

}  // namespace bflang
