#pragma once

/// @file ir.hpp
/// Intermediate representation (IR) between the AST and Brainfuck.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/ast.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace bflang {

enum class IrInstructionKind {
    /// Move tape pointer to absolute `source_cell`.
    GoToCell,
    /// Clear the current cell (`[-]`).
    ClearCell,
    /// Add `immediate` to the current cell.
    AddImmediate,
    /// Non-destructive copy: destination_cell = source_cell (uses scratch).
    CopyCell,
    /// Non-destructive add: destination_cell += source_cell (uses scratch).
    AddCell,
};

struct IrInstruction {
    IrInstructionKind kind = IrInstructionKind::GoToCell;
    std::size_t source_cell = 0;
    std::size_t destination_cell = 0;
    std::uint8_t immediate = 0;
};

struct IrModule {
    std::vector<IrInstruction> instructions;
    std::size_t scratch_cell = 0;
};

[[nodiscard]] std::optional<IrModule> lower_to_ir(const Program& program,
                                                  Diagnostics& diagnostics);

}  // namespace bflang
