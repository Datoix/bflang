#pragma once

/// @file ir.hpp
/// Public IR types and `lower_to_ir` (AST → IR).
///
/// Pipeline role: sits between the frontend AST and Brainfuck text.
/// Instructions talk about absolute tape cells; codegen turns them into `><+-[]`.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/ast.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace bflang {

/// One tape-oriented operation. Flat list — control flow is `LoopOpen`/`LoopClose`.
enum class IrInstructionKind {
    GoToCell,       ///< Move pointer to `source_cell`.
    ClearCell,      ///< `[-]` on the current cell.
    AddImmediate,   ///< `+` × `immediate` on the current cell.
    SubImmediate,   ///< `-` × `immediate` on the current cell.
    CopyCell,       ///< `destination_cell = source_cell` (uses scratch).
    AddCell,        ///< `destination_cell += source_cell` (uses scratch).
    LoopOpen,       ///< `[` — pointer must already be on the loop cell.
    LoopClose,      ///< `]` — pointer must already be on the loop cell.
    OutputCell,     ///< `.` on `source_cell` (write one byte to stdout).
    InputCell,      ///< `,` into `destination_cell` (read one byte; EOF → 0).
};

struct IrInstruction {
    IrInstructionKind kind = IrInstructionKind::GoToCell;
    std::size_t source_cell = 0;
    std::size_t destination_cell = 0;
    std::uint8_t immediate = 0;
};

/// Lowered program ready for Brainfuck emission.
struct IrModule {
    std::vector<IrInstruction> instructions;
    /// Base of the scratch pool (`scratch0` for CopyCell/AddCell). Locals and
    /// frames live in `1 .. scratch_cell-1`; cell 0 is main's result.
    std::size_t scratch_cell = 0;
};

/// AST → IR. Rejects non-`main() -> uint8` and unsupported shapes via diagnostics.
[[nodiscard]] std::optional<IrModule> lower_to_ir(const Program& program,
                                                  Diagnostics& diagnostics);

}  // namespace bflang
