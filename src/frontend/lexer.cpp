#include "bflang/frontend/lexer.hpp"

namespace bflang {

Lexer::Lexer(std::string_view source, std::string_view filename,
             Diagnostics& diagnostics)
    : source_(source), filename_(filename), diagnostics_(diagnostics) {}

std::vector<Token> Lexer::tokenize() {
    // Stub until scanning exists: single EOF so the pipeline still type-checks.
    (void)source_;
    (void)diagnostics_;

    Token eof;
    eof.kind = TokenKind::EndOfFile;
    eof.text = {};
    eof.location.file = filename_;
    eof.location.line = 1;
    eof.location.column = 1;
    return {std::move(eof)};
}

}  // namespace bflang
