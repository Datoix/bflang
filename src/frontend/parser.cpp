#include "bflang/frontend/parser.hpp"

namespace bflang {

Parser::Parser(std::span<const Token> tokens, Diagnostics& diagnostics)
    : tokens_(tokens), diagnostics_(diagnostics) {}

Ast Parser::parse() {
    // Stub: ignore tokens until a grammar exists.
    (void)tokens_;
    (void)diagnostics_;
    return Ast{};
}

}  // namespace bflang
