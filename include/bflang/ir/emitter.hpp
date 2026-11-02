#pragma once

/// @file emitter.hpp
/// The instruction stream and its primitives.
///
/// Every tape operation in the compiler is appended here, so the stream has
/// exactly one owner. Lowering code describes *what* to compute; this decides
/// *which* `IrInstruction` encodes it and whether it lands in the module or in
/// the dispatch block currently being built.

#include "bflang/ir/ir.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace bflang {

/// Appends instructions to `module`, or to `block_sink` while a dispatch block
/// is being lowered. All primitives are relative to absolute cells; the caller
/// must have positioned the pointer with `go_to` where an op needs it.
struct Emitter {
    IrModule module;
    /// Instruction sink while building a dispatch block; null appends to
    /// `module.instructions`.
    std::vector<IrInstruction>* block_sink = nullptr;

    void emit(IrInstruction instruction);
    void go_to(std::size_t cell);
    void clear();
    void add_immediate(std::uint8_t value);
    void sub_immediate(std::uint8_t value);
    void set_immediate(std::size_t cell, std::uint8_t value);
    void copy_cell(std::size_t from, std::size_t to);
    void add_cell(std::size_t from, std::size_t to);
    void loop_open();
    void loop_close();
    /// `target -= amount_cell` while draining `amount_cell`.
    void subtract_into(std::size_t amount_cell, std::size_t target);
    /// One `CopyCell` per cell in `[from_base, from_base + count)`.
    void copy_cells(std::size_t from_base, std::size_t to_base,
                    std::size_t count);

    // ----- pointer-relative ops (array walks, `docs/o1-indexing.md`) -----
    // Between `walk_begin` and `walk_end` the pointer position is
    // data-dependent, so only these may be used.
    void walk_begin(std::size_t cell);
    void walk_end(std::size_t cell);
    void rel_move_right(std::size_t cells);
    void rel_move_left(std::size_t cells);
    void rel_add(std::uint8_t value);
    void rel_sub(std::uint8_t value);
    void rel_clear();
    void rel_loop_open();
    void rel_loop_close();
};

}  // namespace bflang
