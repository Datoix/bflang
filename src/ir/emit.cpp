/// @file emit.cpp
/// Instruction primitives: the only place tape operations are appended.

#include "bflang/ir/emitter.hpp"

namespace bflang {

void Emitter::emit(IrInstruction instruction) {
    if (block_sink != nullptr) {
        block_sink->push_back(instruction);
        return;
    }
    module.instructions.push_back(instruction);
}

void Emitter::go_to(std::size_t cell) {
    emit(IrInstruction{IrInstructionKind::GoToCell, cell, 0, 0});
}

void Emitter::clear() {
    emit(IrInstruction{IrInstructionKind::ClearCell, 0, 0, 0});
}

void Emitter::add_immediate(std::uint8_t value) {
    if (value != 0) {
        emit(IrInstruction{IrInstructionKind::AddImmediate, 0, 0, value});
    }
}

void Emitter::sub_immediate(std::uint8_t value) {
    if (value != 0) {
        emit(IrInstruction{IrInstructionKind::SubImmediate, 0, 0, value});
    }
}

void Emitter::set_immediate(std::size_t cell, std::uint8_t value) {
    go_to(cell);
    clear();
    add_immediate(value);
}

void Emitter::copy_cell(std::size_t from, std::size_t to) {
    if (from != to) {
        emit(IrInstruction{IrInstructionKind::CopyCell, from, to, 0});
    }
}

void Emitter::add_cell(std::size_t from, std::size_t to) {
    emit(IrInstruction{IrInstructionKind::AddCell, from, to, 0});
}

void Emitter::loop_open() {
    emit(IrInstruction{IrInstructionKind::LoopOpen, 0, 0, 0});
}

void Emitter::loop_close() {
    emit(IrInstruction{IrInstructionKind::LoopClose, 0, 0, 0});
}

void Emitter::subtract_into(std::size_t amount_cell, std::size_t target) {
    go_to(amount_cell);
    loop_open();
    sub_immediate(1);
    go_to(target);
    sub_immediate(1);
    go_to(amount_cell);
    loop_close();
}

void Emitter::copy_cells(std::size_t from_base, std::size_t to_base,
                         std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        copy_cell(from_base + i, to_base + i);
    }
}

void Emitter::walk_begin(std::size_t cell) {
    emit(IrInstruction{IrInstructionKind::WalkBegin, cell, 0, 0});
}

void Emitter::walk_end(std::size_t cell) {
    emit(IrInstruction{IrInstructionKind::WalkEnd, cell, 0, 0});
}

void Emitter::rel_move_right(std::size_t cells) {
    if (cells != 0) {
        emit(IrInstruction{IrInstructionKind::RelMoveRight, cells, 0, 0});
    }
}

void Emitter::rel_move_left(std::size_t cells) {
    if (cells != 0) {
        emit(IrInstruction{IrInstructionKind::RelMoveLeft, cells, 0, 0});
    }
}

void Emitter::rel_add(std::uint8_t value) {
    if (value != 0) {
        emit(IrInstruction{IrInstructionKind::RelAdd, 0, 0, value});
    }
}

void Emitter::rel_sub(std::uint8_t value) {
    if (value != 0) {
        emit(IrInstruction{IrInstructionKind::RelSub, 0, 0, value});
    }
}

void Emitter::rel_clear() {
    emit(IrInstruction{IrInstructionKind::RelClear, 0, 0, 0});
}

void Emitter::rel_loop_open() {
    emit(IrInstruction{IrInstructionKind::RelLoopOpen, 0, 0, 0});
}

void Emitter::rel_loop_close() {
    emit(IrInstruction{IrInstructionKind::RelLoopClose, 0, 0, 0});
}

}  // namespace bflang
