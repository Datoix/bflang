#pragma once

/// @file brainfuck.hpp
/// IR → Brainfuck text (`><+-.,[]`) for `.bf` output or the interpreter.

#include "bflang/ir/ir.hpp"

#include <string>

namespace bflang {

/// Lower `module` to BF source. Stub returns empty string (not a defined
/// “empty program” contract yet).
[[nodiscard]] std::string generate_brainfuck(const IrModule& module);

}  // namespace bflang
