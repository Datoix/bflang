/// @file ir_frame.cpp
/// Active-frame save/restore and bulk cell copies for the call stack.

#include "bflang/ir/lowering.hpp"

namespace bflang {

std::size_t LoweringContext::allocate_block_id() {
    return next_block_id++;
}

void LoweringContext::begin_block(std::size_t dispatch_block_id) {
    dispatch_blocks.push_back(DispatchBlock{dispatch_block_id, {}});
    emitter.block_sink = &dispatch_blocks.back().instructions;
}

void LoweringContext::end_block() {
    emitter.block_sink = nullptr;
}

void LoweringContext::save_active_frame_to_stack() {
    // stack[depth_cell] ← active frame (unrolled by depth).
    for (std::size_t depth = 0; depth < tape.max_call_depth; ++depth) {
        emitter.copy_cell(tape.depth_cell, scratch.work0);
        if (depth > 0) {
            emitter.go_to(scratch.work0);
            emitter.sub_immediate(static_cast<std::uint8_t>(depth));
        }
        is_zero_into(scratch.work0, scratch.work1);
        emitter.go_to(scratch.work1);
        emitter.loop_open();
        emitter.copy_cells(tape.frame_base,
                   tape.stack_base + depth * tape.frame_stride,
                   tape.frame_stride);
        emitter.go_to(scratch.work1);
        emitter.clear();
        emitter.loop_close();
    }
}

void LoweringContext::restore_active_frame_from_stack() {
    for (std::size_t depth = 0; depth < tape.max_call_depth; ++depth) {
        emitter.copy_cell(tape.depth_cell, scratch.work0);
        if (depth > 0) {
            emitter.go_to(scratch.work0);
            emitter.sub_immediate(static_cast<std::uint8_t>(depth));
        }
        is_zero_into(scratch.work0, scratch.work1);
        emitter.go_to(scratch.work1);
        emitter.loop_open();
        emitter.copy_cells(tape.stack_base + depth * tape.frame_stride, tape.frame_base,
                   tape.frame_stride);
        emitter.go_to(scratch.work1);
        emitter.clear();
        emitter.loop_close();
    }
}

void LoweringContext::emit_return_from_stack_function() {
    // Park continuation in dispatch_flag (restore clobbers work0/work1).
    emitter.copy_cell(tape.frame_base + kFrameContinuationSlot, scratch.dispatch_flag);

    // if depth != 0: depth--; restore caller frame
    emitter.copy_cell(tape.depth_cell, scratch.work0);
    is_zero_into(scratch.work0, scratch.work1);
    invert_bool(scratch.work1);
    emitter.go_to(scratch.work1);
    emitter.loop_open();
    emitter.go_to(tape.depth_cell);
    emitter.sub_immediate(1);
    restore_active_frame_from_stack();
    emitter.go_to(scratch.work1);
    emitter.clear();
    emitter.loop_close();

    emitter.copy_cell(scratch.dispatch_flag, tape.fn_id_cell);
    emitter.set_immediate(scratch.dispatch_flag, 0);
}

}  // namespace bflang
