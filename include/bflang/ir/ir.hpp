#pragma once

/// @file ir.hpp
/// Mid-level IR between AST and Brainfuck.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/ast.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace bflang {

enum class IrOpKind {
    /// Write an immediate byte into a tape cell (absolute index).
    SetCellImm,
};

struct IrOp {
    IrOpKind kind = IrOpKind::SetCellImm;
    std::size_t cell = 0;
    std::uint8_t value = 0;
};

struct IrModule {
    std::vector<IrOp> ops;
};

/// Lower a parsed Ast to IR. Requires a single `main() -> uint8` with a
/// uint8 literal body for now.
[[nodiscard]] std::optional<IrModule> lower_to_ir(const Ast& ast,
                                                  Diagnostics& diagnostics);

}  // namespace bflang
