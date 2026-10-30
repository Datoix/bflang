/// @file ir_format_tests.cpp
/// IR dump formatting and a smoke lower for `format_ir_module`.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/lexer.hpp"
#include "bflang/frontend/parser.hpp"
#include "bflang/ir/ir.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

namespace {

[[nodiscard]] bflang::IrModule lower_ok(std::string_view source) {
    bflang::Diagnostics diagnostics;
    bflang::Lexer lexer{source, "test.bfl", diagnostics};
    const auto tokens = lexer.tokenize();
    REQUIRE_FALSE(diagnostics.has_errors());
    bflang::Parser parser{tokens, diagnostics};
    auto ast = parser.parse();
    REQUIRE(ast.has_value());
    auto module = bflang::lower_to_ir(*ast, diagnostics);
    REQUIRE(module.has_value());
    REQUIRE_FALSE(diagnostics.has_errors());
    return *module;
}

}  // namespace

TEST_CASE("format_ir_module prints one op per line", "[ir]") {
    bflang::IrModule module;
    module.instructions = {
        {bflang::IrInstructionKind::GoToCell, 3, 0, 0},
        {bflang::IrInstructionKind::ClearCell, 0, 0, 0},
        {bflang::IrInstructionKind::AddImmediate, 0, 0, 5},
        {bflang::IrInstructionKind::CopyCell, 2, 4, 0},
        {bflang::IrInstructionKind::LoopOpen, 0, 0, 0},
        {bflang::IrInstructionKind::LoopClose, 0, 0, 0},
    };
    const std::string text = bflang::format_ir_module(module);
    CHECK(text ==
          "GoToCell 3\n"
          "ClearCell\n"
          "AddImmediate 5\n"
          "CopyCell 2 -> 4\n"
          "LoopOpen\n"
          "LoopClose\n");
}

TEST_CASE("format_ir_module dumps lowered literal main", "[ir]") {
    const auto module = lower_ok("fun main() -> uint8\n42\nend");
    const std::string text = bflang::format_ir_module(module);
    CHECK(text.find("GoToCell 0\n") != std::string::npos);
    CHECK(text.find("AddImmediate 42\n") != std::string::npos);
}
