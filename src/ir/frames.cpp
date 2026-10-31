/// @file frames.cpp
/// Frame pointer placement and dispatch-block bookkeeping.

#include "bflang/ir/frames.hpp"

namespace bflang {

std::size_t Frames::allocate_block_id() {
    return next_block_id++;
}

void Frames::begin_block(std::size_t dispatch_block_id) {
    dispatch_blocks.push_back(DispatchBlock{dispatch_block_id, {}});
    emitter.block_sink = &dispatch_blocks.back().instructions;
}

void Frames::end_block() {
    emitter.block_sink = nullptr;
}

void Frames::set_next_dispatch_block(std::size_t dispatch_block_id) {
    emitter.set_immediate(tape.fn_id_cell,
                          static_cast<std::uint8_t>(dispatch_block_id));
}

void Frames::branch_on_condition_cell(std::size_t when_nonzero_block,
                                      std::size_t when_zero_block) {
    set_next_dispatch_block(when_zero_block);
    emitter.go_to(scratch.condition_cell);
    emitter.loop_open();
    set_next_dispatch_block(when_nonzero_block);
    emitter.go_to(scratch.condition_cell);
    emitter.clear();
    emitter.loop_close();
}

}  // namespace bflang
