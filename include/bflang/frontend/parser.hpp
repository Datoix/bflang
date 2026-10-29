#pragma once

/// @file parser.hpp
/// Tokens → AST. Syntax errors go to `Diagnostics`.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/ast.hpp"
#include "bflang/frontend/token.hpp"

#include <span>

namespace bflang {

/// Planned recursive-descent parser.
struct Parser {
    /// `tokens` should include a trailing `EndOfFile`. Both arguments must
    /// outlive this parser.
    Parser(std::span<const Token> tokens, Diagnostics& diagnostics);

    /// Stub returns an empty `Ast`.
    [[nodiscard]] Ast parse();

private:
    std::span<const Token> tokens_;
    Diagnostics& diagnostics_;
};

}  // namespace bflang
