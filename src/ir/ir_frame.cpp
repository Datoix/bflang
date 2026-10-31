/// @file ir_frame.cpp
/// Active-frame save/restore and bulk cell copies for the call stack.

#include "bflang/ir/lowering.hpp"

namespace bflang {

std::size_t LoweringContext::allocate_block_id() {
    return next_block_id++;
}

void LoweringContext::begin_block(std::size_t dispatch_block_id) {
    dispatch_blocks.push_back(DispatchBlock{dispatch_block_id, {}});
    block_sink = &dispatch_blocks.back().instructions;
}

void LoweringContext::end_block() {
    block_sink = nullptr;
}

void LoweringContext::copy_cells(std::size_t from_base, std::size_t to_base,
                                 std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        copy_cell(from_base + i, to_base + i);
    }
}

void LoweringContext::save_active_frame_to_stack() {
    // stack[depth_cell] ← active frame (unrolled by depth).
    for (std::size_t depth = 0; depth < tape.max_call_depth; ++depth) {
        copy_cell(tape.depth_cell, scratch.work0);
        if (depth > 0) {
            go_to(scratch.work0);
            sub_immediate(static_cast<std::uint8_t>(depth));
        }
        is_zero_into(scratch.work0, scratch.work1);
        go_to(scratch.work1);
        loop_open();
        copy_cells(tape.frame_base,
                   tape.stack_base + depth * tape.frame_stride,
                   tape.frame_stride);
        go_to(scratch.work1);
        clear();
        loop_close();
    }
}

void LoweringContext::restore_active_frame_from_stack() {
    for (std::size_t depth = 0; depth < tape.max_call_depth; ++depth) {
        copy_cell(tape.depth_cell, scratch.work0);
        if (depth > 0) {
            go_to(scratch.work0);
            sub_immediate(static_cast<std::uint8_t>(depth));
        }
        is_zero_into(scratch.work0, scratch.work1);
        go_to(scratch.work1);
        loop_open();
        copy_cells(tape.stack_base + depth * tape.frame_stride, tape.frame_base,
                   tape.frame_stride);
        go_to(scratch.work1);
        clear();
        loop_close();
    }
}

void LoweringContext::emit_return_from_stack_function() {
    // Park continuation in dispatch_flag (restore clobbers work0/work1).
    copy_cell(tape.frame_base + kFrameContinuationSlot, scratch.dispatch_flag);

    // if depth != 0: depth--; restore caller frame
    copy_cell(tape.depth_cell, scratch.work0);
    is_zero_into(scratch.work0, scratch.work1);
    invert_bool(scratch.work1);
    go_to(scratch.work1);
    loop_open();
    go_to(tape.depth_cell);
    sub_immediate(1);
    restore_active_frame_from_stack();
    go_to(scratch.work1);
    clear();
    loop_close();

    copy_cell(scratch.dispatch_flag, tape.fn_id_cell);
    set_immediate(scratch.dispatch_flag, 0);
}

}  // namespace bflang
