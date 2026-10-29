#pragma once

/// @file brainfuck.hpp
/// Public entry: IR → Brainfuck source text (`generate_brainfuck`).
/// Implementation tracks the tape pointer and expands CopyCell/AddCell with scratch.

#include "bflang/ir/ir.hpp"

#include <string>

namespace bflang {

[[nodiscard]] std::string generate_brainfuck(const IrModule& module);

}  // namespace bflang
