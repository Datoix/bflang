#pragma once

/// @file lexer.hpp
/// Characters → tokens. Reports lexical errors via `Diagnostics`; does not
/// interpret grammar.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/token.hpp"

#include <string_view>
#include <vector>

namespace bflang {

/// Tokenizer over one source buffer.
struct Lexer {
    /// `source` and `filename` must outlive `tokenize()`. `diagnostics` must
    /// outlive this lexer.
    Lexer(std::string_view source, std::string_view filename,
          Diagnostics& diagnostics);

    /// Full scan ending with `TokenKind::EndOfFile`. Stub: EOF only.
    [[nodiscard]] std::vector<Token> tokenize();

private:
    std::string_view source_;
    std::string_view filename_;
    Diagnostics& diagnostics_;
};

}  // namespace bflang
