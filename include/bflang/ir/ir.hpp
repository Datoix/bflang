#pragma once

/// @file ir.hpp
/// Mid-level IR between AST and Brainfuck. Isolates syntax from tape-oriented
/// codegen and gives a place for later transforms / tests without the surface
/// language.

namespace bflang {

/// One module of IR. Ops/values appear once the tape memory model is fixed.
struct IrModule {};

}  // namespace bflang
