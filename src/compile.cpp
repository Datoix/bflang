/// @file compile.cpp
/// Wires the pipeline; no lowering or BF logic lives here.

#include "bflang/compile.hpp"

#include "bflang/codegen/brainfuck.hpp"
#include "bflang/frontend/lexer.hpp"
#include "bflang/frontend/parser.hpp"
#include "bflang/ir/ir.hpp"

namespace bflang {

std::optional<std::string> compile_to_brainfuck(std::string_view source,
                                                std::string_view filename,
                                                Diagnostics& diagnostics,
                                                CompileOptions options) {
    Lexer lexer{source, filename, diagnostics};
    const auto tokens = lexer.tokenize();
    if (diagnostics.has_errors()) {
        return std::nullopt;
    }

    Parser parser{tokens, diagnostics};
    const auto program = parser.parse();
    if (!program || diagnostics.has_errors()) {
        return std::nullopt;
    }

    const auto ir = lower_to_ir(*program, diagnostics, options);
    if (!ir || diagnostics.has_errors()) {
        return std::nullopt;
    }

    return generate_brainfuck(*ir);
}

}  // namespace bflang
