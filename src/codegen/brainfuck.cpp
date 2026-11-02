/// @file brainfuck.cpp
/// IR → Brainfuck text. `Emitter` (anonymous namespace) walks `IrInstruction`s,
/// tracks the current pointer, and expands CopyCell/AddCell using scratch_cell.

#include "bflang/codegen/brainfuck.hpp"

namespace bflang {
namespace {

struct Emitter {
    const IrModule& module;
    std::string out;
    std::size_t pointer = 0;

    void go_to(std::size_t cell) {
        if (cell > pointer) {
            out.append(cell - pointer, '>');
        } else if (cell < pointer) {
            out.append(pointer - cell, '<');
        }
        pointer = cell;
    }

    void clear() { out += "[-]"; }

    void add_immediate(std::uint8_t value) {
        out.append(static_cast<std::size_t>(value), '+');
    }

    void sub_immediate(std::uint8_t value) {
        out.append(static_cast<std::size_t>(value), '-');
    }

    /// Non-destructive copy from → to using scratch.
    void copy_cell(std::size_t from, std::size_t to) {
        const std::size_t scratch = module.scratch_cell;
        go_to(to);
        clear();
        go_to(scratch);
        clear();
        go_to(from);
        out += "[-";
        go_to(scratch);
        out += "+";
        go_to(to);
        out += "+";
        go_to(from);
        out += "]";
        go_to(scratch);
        out += "[-";
        go_to(from);
        out += "+";
        go_to(scratch);
        out += "]";
    }

    /// to += from (from unchanged), using scratch.
    void add_cell(std::size_t from, std::size_t to) {
        const std::size_t scratch = module.scratch_cell;
        go_to(scratch);
        clear();
        go_to(from);
        out += "[-";
        go_to(scratch);
        out += "+";
        go_to(from);
        out += "]";
        go_to(scratch);
        out += "[-";
        go_to(from);
        out += "+";
        go_to(to);
        out += "+";
        go_to(scratch);
        out += "]";
    }
};

}  // namespace

std::string generate_brainfuck(const IrModule& module) {
    Emitter emitter{module, {}, 0};
    for (const IrInstruction& instruction : module.instructions) {
        switch (instruction.kind) {
            case IrInstructionKind::GoToCell:
                emitter.go_to(instruction.source_cell);
                break;
            case IrInstructionKind::ClearCell:
                emitter.clear();
                break;
            case IrInstructionKind::AddImmediate:
                emitter.add_immediate(instruction.immediate);
                break;
            case IrInstructionKind::SubImmediate:
                emitter.sub_immediate(instruction.immediate);
                break;
            case IrInstructionKind::CopyCell:
                emitter.copy_cell(instruction.source_cell,
                                 instruction.destination_cell);
                break;
            case IrInstructionKind::AddCell:
                emitter.add_cell(instruction.source_cell,
                                instruction.destination_cell);
                break;
            case IrInstructionKind::LoopOpen:
                emitter.out += '[';
                break;
            case IrInstructionKind::LoopClose:
                emitter.out += ']';
                break;
            case IrInstructionKind::OutputCell:
                emitter.go_to(instruction.source_cell);
                emitter.out += '.';
                break;
            case IrInstructionKind::InputCell:
                emitter.go_to(instruction.destination_cell);
                emitter.out += ',';
                break;
            // Relative ops: emit the character, never a pointer delta. The
            // walk owns the pointer position until `WalkEnd` re-establishes it.
            case IrInstructionKind::WalkBegin:
                break;
            case IrInstructionKind::WalkEnd:
                emitter.pointer = instruction.source_cell;
                break;
            case IrInstructionKind::RelMoveRight:
                emitter.out.append(instruction.source_cell, '>');
                break;
            case IrInstructionKind::RelMoveLeft:
                emitter.out.append(instruction.source_cell, '<');
                break;
            case IrInstructionKind::RelAdd:
                emitter.out.append(instruction.immediate, '+');
                break;
            case IrInstructionKind::RelSub:
                emitter.out.append(instruction.immediate, '-');
                break;
            case IrInstructionKind::RelClear:
                emitter.out += "[-]";
                break;
            case IrInstructionKind::RelLoopOpen:
                emitter.out += '[';
                break;
            case IrInstructionKind::RelLoopClose:
                emitter.out += ']';
                break;
        }
    }
    emitter.go_to(0);
    return emitter.out;
}

}  // namespace bflang
