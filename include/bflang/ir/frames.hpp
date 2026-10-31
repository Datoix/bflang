#pragma once

/// @file frames.hpp
/// Frame placement and the dispatch blocks that implement stack calls.
///
/// `Frames` answers two questions: where does the next callee's frame start,
/// and which dispatch blocks exist. It does not lower anything — the branch
/// tests and the dispatch loop itself stay with `LoweringContext`, because they
/// compose primitives (`is_zero_into`) rather than bookkeep frames.

#include "bflang/ir/emitter.hpp"
#include "bflang/ir/ir.hpp"
#include "bflang/ir/scratch.hpp"
#include "bflang/ir/tape_layout.hpp"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace bflang {

/// One basic block in the call-stack dispatch loop.
struct DispatchBlock {
    std::size_t id = 0;
    std::vector<IrInstruction> instructions;
};

/// Frame placement plus the dispatch-block registry.
struct Frames {
    Emitter& emitter;
    TapeLayout& tape;
    Scratch& scratch;

    std::size_t frame_ptr = 0;  ///< Next free cell in the active frame.
    /// Offset from `scratch.arg_park_base` of the next free argument-parking
    /// cell. A call reserves its window *before* evaluating arguments, so a call
    /// nested inside an argument (`f(g(1))`) parks above it instead of
    /// overwriting cells this call is still filling.
    std::size_t arg_park_cursor = 0;
    /// Next free dispatch block id (0 is reserved for "leave dispatch").
    std::size_t next_block_id = 1;
    /// Function name → entry block id.
    std::unordered_map<std::string, std::size_t> function_entry_id;
    /// All dispatch blocks (entry + continuations), in emission order.
    std::vector<DispatchBlock> dispatch_blocks;

    [[nodiscard]] std::size_t allocate_block_id();
    /// Start collecting instructions into `dispatch_block_id`'s block.
    void begin_block(std::size_t dispatch_block_id);
    /// Stop collecting into the current block; back to `module.instructions`.
    void end_block();
    /// Write `tape.fn_id_cell` so the dispatch loop runs `dispatch_block_id`.
    void set_next_dispatch_block(std::size_t dispatch_block_id);
    /// Default to `when_zero_block`; if `condition_cell` is nonzero, switch to
    /// `when_nonzero_block` and clear the condition (BF loop, balanced in-block).
    void branch_on_condition_cell(std::size_t when_nonzero_block,
                                  std::size_t when_zero_block);
};

}  // namespace bflang
