#pragma once

/// @file brainfuck.hpp
/// IR → Brainfuck text for `.bf` output or the interpreter.

#include "bflang/ir/ir.hpp"

#include <string>

namespace bflang {

/// Emit Brainfuck for `module`. `SetCellImm` at cell 0 becomes that many `+`.
[[nodiscard]] std::string generate_brainfuck(const IrModule& module);

}  // namespace bflang
