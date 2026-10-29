#include "bflang/compile.hpp"

#include "bflang/codegen/brainfuck.hpp"
#include "bflang/frontend/lexer.hpp"
#include "bflang/frontend/parser.hpp"
#include "bflang/ir/ir.hpp"

namespace bflang {

std::optional<std::string> compile_to_brainfuck(std::string_view source,
                                                std::string_view filename,
                                                Diagnostics& diagnostics) {
    Lexer lexer{source, filename, diagnostics};
    const auto tokens = lexer.tokenize();
    if (diagnostics.has_errors()) {
        return std::nullopt;
    }

    Parser parser{tokens, diagnostics};
    const auto ast = parser.parse();
    if (!ast || diagnostics.has_errors()) {
        return std::nullopt;
    }

    const auto ir = lower_to_ir(*ast, diagnostics);
    if (!ir || diagnostics.has_errors()) {
        return std::nullopt;
    }

    return generate_brainfuck(*ir);
}

}  // namespace bflang
