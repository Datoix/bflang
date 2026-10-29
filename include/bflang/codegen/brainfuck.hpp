#pragma once

/// @file brainfuck.hpp
/// IR → Brainfuck text.

#include "bflang/ir/ir.hpp"

#include <string>

namespace bflang {

[[nodiscard]] std::string generate_brainfuck(const IrModule& module);

}  // namespace bflang
