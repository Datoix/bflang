/// @file ir_format_tests.cpp
/// IR dump formatting and a smoke lower for `format_ir_module`.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/lexer.hpp"
#include "bflang/frontend/parser.hpp"
#include "bflang/ir/ir.hpp"
#include "bflang/ir/lowering.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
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

TEST_CASE("scratch cells are assigned once each from the pool base", "[ir]") {
    // Contiguity from `base` is what proves distinctness. Two features sharing
    // a scratch cell is exactly the bug class this guards against (an earlier
    // uint16 branch borrowed `arg_park_base` and clobbered parked call args).
    bflang::Scratch scratch{};
    bflang::assign_scratch_cells(scratch, 40);
    const std::array<std::size_t, 40> cells{
        scratch.copy_temp,      scratch.work0,          scratch.work1,
        scratch.work2,          scratch.arith_counter,  scratch.arith_operand,
        scratch.division_latch, scratch.bit_acc,        scratch.condition_cell,
        scratch.secondary_arm,  scratch.zero_probe,     scratch.break_flag,
        scratch.continue_flag,  scratch.statement_gate, scratch.index_flag,
        scratch.dispatch_flag,  scratch.u16_left_lo,    scratch.u16_left_hi,
        scratch.u16_right_lo,   scratch.u16_right_hi,   scratch.u16_flag_a,
        scratch.u16_flag_b,     scratch.u16_flag_c,     scratch.index_value,
        scratch.index_lo,       scratch.index_hi,       scratch.u16_loop_gate,
        scratch.u16_scratch_lo, scratch.u16_scratch_hi, scratch.u16_work_a_lo,
        scratch.u16_work_a_hi,  scratch.u16_work_b_lo,  scratch.u16_work_b_hi,
        scratch.print_digits_base,     scratch.print_digits_base + 1,
        scratch.print_digits_base + 2, scratch.print_digits_base + 3,
        scratch.print_digits_base + 4, scratch.print_started,
        scratch.arg_park_base};
    for (std::size_t index = 0; index < cells.size(); ++index) {
        CHECK(cells[index] == 40 + index);
    }
}
