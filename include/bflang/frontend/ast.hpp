#pragma once

/// @file ast.hpp
/// Phase-1 AST: one function with a trailing uint8 literal expression.

#include <cstdint>
#include <string>
#include <vector>

namespace bflang {

enum class TypeAst {
    Uint8,
    Void,
    Bool,
};

enum class ExprKind {
    Uint8Lit,
};

/// Expression node (only literals in Phase 1).
struct Expr {
    ExprKind kind = ExprKind::Uint8Lit;
    std::uint8_t uint8_value = 0;
};

struct FunctionAst {
    std::string name;
    TypeAst return_type = TypeAst::Uint8;
    /// Trailing block expression (function result).
    Expr body;
};

/// One translation unit.
struct Ast {
    std::vector<FunctionAst> functions;
};

}  // namespace bflang
