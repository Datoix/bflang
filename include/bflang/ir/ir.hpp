#pragma once

/// @file ir.hpp
/// Intermediate representation between the AST and Brainfuck text.
///
/// **Lowering** means rewriting a higher-level program into a simpler form with
/// the same meaning. Here, `lower_to_ir` walks the AST once and emits a flat
/// list of absolute tape-cell operations (`IrModule`). Brainfuck codegen then
/// expands those ops into `><+-[].,`.
///
/// One shared context (`LoweringContext` in `lowering.hpp`) owns the tape
/// layout, locals map, and instruction stream. That is intentional: expression
/// and statement lowering share scratches and emit into one module. See
/// `docs/ir.md` for the tape map and control-flow patterns.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/ast.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bflang {

/// One tape-oriented operation. Control flow is only `LoopOpen` / `LoopClose`
/// (Brainfuck `[` / `]`); the pointer must already sit on the loop cell.
enum class IrInstructionKind {
    GoToCell,       ///< Move pointer to `source_cell`.
    ClearCell,      ///< `[-]` on the current cell.
    AddImmediate,   ///< `+` × `immediate` on the current cell.
    SubImmediate,   ///< `-` × `immediate` on the current cell.
    CopyCell,       ///< `destination_cell = source_cell` (uses module scratch).
    AddCell,        ///< `destination_cell += source_cell` (uses module scratch).
    LoopOpen,       ///< `[`
    LoopClose,      ///< `]`
    OutputCell,     ///< `.` on `source_cell`.
    InputCell,      ///< `,` into `destination_cell` (EOF → 0).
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
    /// Base of the scratch pool; equals lowering `copy_temp` (CopyCell/AddCell
    /// temporary). Locals/frames occupy `1 .. scratch_cell-1`; cell 0 is main's
    /// result.
    std::size_t scratch_cell = 0;
};

/// AST → IR. Requires `main() -> uint8` with no parameters.
[[nodiscard]] std::optional<IrModule> lower_to_ir(const Program& program,
                                                  Diagnostics& diagnostics);

/// One instruction per line for debugging (e.g. `CopyCell 2 -> 4`).
[[nodiscard]] std::string format_ir_module(const IrModule& module);

}  // namespace bflang
