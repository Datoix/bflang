#pragma once

/// @file ast.hpp
/// Structured program after parsing, before IR lowering. Node types and
/// ownership (tree of `unique_ptr` vs arena) land with the first real grammar.

namespace bflang {

/// Root of one translation unit. Placeholder until nodes exist.
struct Ast {};

}  // namespace bflang
