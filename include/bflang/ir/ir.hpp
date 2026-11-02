#pragma once

/// @file ir.hpp
/// Intermediate representation between the AST and Brainfuck text.
///
/// **Lowering** means rewriting a higher-level program into a simpler form with
/// the same meaning. Here, `lower_to_ir` walks the AST once and emits a flat
/// list of absolute tape-cell operations (`IrModule`). Brainfuck codegen then
/// expands those ops into `><+-[].,`.
///
/// Non-`main` calls use a bounded stack: an **active frame** window holds the
/// current callee's locals at fixed cells; caller frames are saved beside it.
/// A small `fn_id` dispatch loop runs each function body once (recursion-safe).
/// See `docs/ir.md`.

#include "bflang/common/diagnostics.hpp"
#include "bflang/compile.hpp"
#include "bflang/frontend/ast.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bflang {

/// Maximum nested non-main calls (active frame + saved frames).
inline constexpr std::size_t kMaxCallDepth = 32;

/// Slot 0 of every stack frame: continuation `fn_id` to resume after return.
inline constexpr std::size_t kFrameContinuationSlot = 0;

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
    // Relative ops: the pointer is at a *data-dependent* cell, so only deltas
    // known at compile time are legal. Used to walk an array to a runtime index
    // (`docs/o1-indexing.md`) instead of unrolling one block per element.
    WalkBegin,      ///< Marker: walk starts with the pointer at `source_cell`.
    WalkEnd,        ///< Marker: the walk lands back on `source_cell` (known).
    RelMoveRight,   ///< `>` × `source_cell`.
    RelMoveLeft,    ///< `<` × `source_cell`.
    RelAdd,         ///< `+` × `immediate`.
    RelSub,         ///< `-` × `immediate`.
    RelClear,       ///< `[-]` on the current cell.
    RelLoopOpen,    ///< `[` on the current cell.
    RelLoopClose,   ///< `]` on the current cell.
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
    /// temporary). Locals/frames occupy cells below; cell 0 is main's result.
    std::size_t scratch_cell = 0;
    /// Runtime call depth (number of saved frames; 0 = running first callee).
    std::size_t depth_cell = 0;
    /// Dispatch selector: 0 = leave dispatch loop; otherwise a block id.
    std::size_t fn_id_cell = 0;
    /// Callee result parking cell (absolute).
    std::size_t return_cell = 0;
    /// Start of the active frame window (`stride` cells).
    std::size_t active_frame_base = 0;
    /// Start of saved-frame stack (`max_call_depth * frame_stride` cells).
    std::size_t stack_base = 0;
    /// Cells per frame: continuation slot + scalar params/locals.
    std::size_t frame_stride = 0;
    std::size_t max_call_depth = kMaxCallDepth;
};

/// AST → IR. Requires `main() -> uint8` with no parameters.
[[nodiscard]] std::optional<IrModule> lower_to_ir(
    const Program& program, Diagnostics& diagnostics,
    CompileOptions options = {});

/// One instruction per line for debugging (e.g. `CopyCell 2 -> 4`).
[[nodiscard]] std::string format_ir_module(const IrModule& module);

}  // namespace bflang
