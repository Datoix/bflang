#pragma once

/// @file ast.hpp
/// Abstract syntax tree for parsed bflang source.

#include "bflang/common/source_location.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bflang {

enum class TypeName {
    Uint8,
    Uint16,  ///< Two little-endian tape cells: `lo`, then `hi`.
    Void,
    Bool,
};

enum class ExpressionKind {
    IntegerLiteral,  ///< Decimal literal — also char literals; see `value`.
    CharLiteral,     ///< `'…'` — the byte value is in `value`.
    StringLiteral,   ///< `"…"` — decoded bytes in `text`; only valid in `print`.
    BoolLiteral,
    Variable,
    Index,         ///< `name[index]` — `left` holds the index expression.
    ArrayLiteral,  ///< `[e0, e1, …]` — `elements` holds the values.
    Call,          ///< `name(args…)` — `elements` holds arguments.
    Add,
    Sub,           ///< Binary `left - right`.
    Mul,           ///< Binary `left * right` (uint8 wrap).
    Div,           ///< Binary `left / right` (uint8).
    Mod,           ///< Binary `left % right` (uint8).
    BitAnd,        ///< Binary `left & right` (uint8 bits).
    BitOr,         ///< Binary `left | right` (uint8 bits).
    BitXor,        ///< Binary `left ^ right` (uint8 bits).
    ShiftLeft,     ///< Binary `left << right` (uint8 logical).
    ShiftRight,    ///< Binary `left >> right` (uint8 logical).
    Negate,        ///< Unary `-right`.
    BitNot,        ///< Unary `~right` (uint8 ones' complement).
    And,           ///< Short-circuit `left and right` (conditions).
    Or,            ///< Short-circuit `left or right` (conditions).
    Not,           ///< Unary `not right` (conditions; bool invert).
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
};

/// Value-producing node (literals, variable, ops, calls, indexing).
struct Expression {
    ExpressionKind kind = ExpressionKind::IntegerLiteral;
    /// Numeric payload of a literal. Wide enough for any integer the lexer
    /// accepts; lowering decides how many tape cells the value needs.
    std::uint32_t value = 0;
    bool bool_value = false;
    std::string name;
    /// Decoded bytes of a `StringLiteral`; escapes were resolved by the lexer.
    std::string text;
    std::unique_ptr<Expression> left;
    std::unique_ptr<Expression> right;
    std::vector<Expression> elements;

    /// Where this node starts in the source; empty `file` means "not recorded"
    /// (the parser fills it in `parse_primary`).
    SourceLocation location{};
};

enum class StatementKind {
    Declaration,
    Assignment,  ///< `name = expr` or `name[index] = expr` when `is_indexed`.
    If,
    While,
    For,
    Print,
    Read,
    Break,
    Continue,  ///< `continue;` — nearest while/for next iteration.
    ExpressionStatement,  ///< Call used as a statement (`foo();`).
};

/// Function parameter (`mut?` type name, optional `uint8[N]`).
struct Parameter {
    bool is_mutable = false;
    TypeName type = TypeName::Uint8;
    std::size_t array_length = 0;  ///< 0 = scalar; >0 = `uint8[N]`.
    std::string name;

    /// Where the parameter is declared.
    SourceLocation location{};
};

/// Declaration, assignment, or control-flow statement.
struct Statement {
    StatementKind kind = StatementKind::Declaration;
    bool is_mutable = false;
    TypeName type = TypeName::Uint8;
    /// 0 = scalar local; >0 = `uint8[N]` local length.
    std::size_t array_length = 0;
    std::string name;
    Expression expression;
    /// True for `name[index] = expression` assignments.
    bool is_indexed = false;
    Expression index;

    Expression condition;
    std::vector<Statement> then_body;
    std::vector<Statement> else_body;

    /// For-loop step target and RHS (`i = i + 1`).
    std::string step_name;
    Expression step_expression;

    /// Where this statement starts; empty `file` means "not recorded". Set by
    /// `parse_statement`, so lowering can report a position for every statement.
    SourceLocation location{};
};

struct FunctionDefinition {
    std::string name;
    TypeName return_type = TypeName::Uint8;
    std::vector<Parameter> parameters;
    std::vector<Statement> statements;
    /// Trailing expression: function result (no `;`).
    Expression result;

    /// Where `fun` appeared in the source.
    SourceLocation location{};
};

struct Program {
    std::vector<FunctionDefinition> functions;
};

}  // namespace bflang
