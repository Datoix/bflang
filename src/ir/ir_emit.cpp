/// @file ir_emit.cpp
#include "bflang/ir/lowering.hpp"

#include <functional>
#include <utility>

namespace bflang {

bool is_byte_literal(ExpressionKind kind) {
    return kind == ExpressionKind::Uint8Literal ||
           kind == ExpressionKind::CharLiteral;
}

void LoweringContext::emit(IrInstruction instruction) {
        if (block_sink != nullptr) {
            block_sink->push_back(instruction);
        } else {
            module.instructions.push_back(instruction);
        }
    }

void LoweringContext::go_to(std::size_t cell) {
        emit(IrInstruction{IrInstructionKind::GoToCell, cell, 0, 0});
    }

void LoweringContext::clear() {
        emit(IrInstruction{IrInstructionKind::ClearCell, 0, 0, 0});
    }

void LoweringContext::add_immediate(std::uint8_t value) {
        if (value != 0) {
            emit(IrInstruction{IrInstructionKind::AddImmediate, 0, 0, value});
        }
    }

void LoweringContext::sub_immediate(std::uint8_t value) {
        if (value != 0) {
            emit(IrInstruction{IrInstructionKind::SubImmediate, 0, 0, value});
        }
    }

void LoweringContext::set_immediate(std::size_t cell, std::uint8_t value) {
        go_to(cell);
        clear();
        add_immediate(value);
    }

void LoweringContext::copy_cell(std::size_t from, std::size_t to) {
        if (from != to) {
            emit(IrInstruction{IrInstructionKind::CopyCell, from, to, 0});
        }
    }

void LoweringContext::add_cell(std::size_t from, std::size_t to) {
        emit(IrInstruction{IrInstructionKind::AddCell, from, to, 0});
    }

void LoweringContext::loop_open() { emit(IrInstruction{IrInstructionKind::LoopOpen, 0, 0, 0}); }

void LoweringContext::loop_close() {
        emit(IrInstruction{IrInstructionKind::LoopClose, 0, 0, 0});
    }

void LoweringContext::subtract_into(std::size_t amount_cell, std::size_t target) {
        go_to(amount_cell);
        loop_open();
        sub_immediate(1);
        go_to(target);
        sub_immediate(1);
        go_to(amount_cell);
        loop_close();
    }

void LoweringContext::is_zero_into(std::size_t cell, std::size_t dest) {
        set_immediate(scratch.work2, 1);
        go_to(cell);
        loop_open();
        set_immediate(scratch.work2, 0);
        go_to(cell);
        clear();
        loop_close();
        copy_cell(scratch.work2, dest);
    }

void LoweringContext::invert_bool(std::size_t cell) {
        set_immediate(scratch.work2, 1);
        go_to(cell);
        loop_open();
        set_immediate(scratch.work2, 0);
        go_to(cell);
        clear();
        loop_close();
        copy_cell(scratch.work2, cell);
    }

[[nodiscard]] bool LoweringContext::load_uint8(const Expression& expression,
                                  std::size_t dest) {
        if (is_byte_literal(expression.kind)) {
            set_immediate(dest, expression.uint8_value);
            return true;
        }
        return eval_into(expression, dest);
    }

[[nodiscard]] std::size_t LoweringContext::arith_dest_cell(std::size_t preferred) const {
        if (preferred == scratch.copy_temp || preferred == scratch.arith_counter ||
            preferred == scratch.arith_operand || preferred == scratch.division_latch ||
            preferred == scratch.bit_acc) {
            return scratch.condition_cell;
        }
        return preferred;
    }

void LoweringContext::emit_division_iteration(std::size_t quot_cell) {
        // rem_lt_div = (scratch.arith_counter < scratch.arith_operand); less_than_into destroys its inputs.
        copy_cell(scratch.arith_counter, scratch.work0);
        copy_cell(scratch.arith_operand, scratch.work1);
        less_than_into(scratch.work0, scratch.work1, scratch.zero_probe);

        // if (rem < div) stop; else rem -= div, ++quot
        set_immediate(scratch.index_flag, 1);

        go_to(scratch.zero_probe);
        loop_open();
        clear();
        set_immediate(scratch.index_flag, 0);
        set_immediate(scratch.division_latch, 0);
        go_to(scratch.zero_probe);
        loop_close();

        go_to(scratch.index_flag);
        loop_open();
        clear();
        copy_cell(scratch.arith_operand, scratch.work1);
        subtract_into(scratch.work1, scratch.arith_counter);
        go_to(quot_cell);
        add_immediate(1);
        go_to(scratch.index_flag);
        loop_close();
    }

void LoweringContext::less_than_into(std::size_t a_cell, std::size_t b_cell,
                        std::size_t dest) {
        set_immediate(dest, 0);
        go_to(b_cell);
        loop_open();
        copy_cell(a_cell, scratch.zero_probe);
        is_zero_into(scratch.zero_probe, scratch.work2);

        set_immediate(scratch.secondary_arm, 1);
        go_to(scratch.work2);
        loop_open();
        set_immediate(scratch.secondary_arm, 0);
        set_immediate(dest, 1);
        go_to(b_cell);
        clear();
        go_to(scratch.work2);
        clear();
        loop_close();

        go_to(scratch.secondary_arm);
        loop_open();
        go_to(a_cell);
        sub_immediate(1);
        go_to(b_cell);
        sub_immediate(1);
        go_to(scratch.secondary_arm);
        clear();
        loop_close();

        go_to(b_cell);
        loop_close();
    }

[[nodiscard]] std::optional<LocalBinding> LoweringContext::lookup_binding(
        const std::string& name) {
        const auto it = locals.find(name);
        if (it == locals.end()) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "unknown variable");
            return std::nullopt;
        }
        return it->second;
    }

[[nodiscard]] bool LoweringContext::is_uint8_operand(const Expression& expression) {
        if (is_byte_literal(expression.kind) ||
            expression.kind == ExpressionKind::Index ||
            expression.kind == ExpressionKind::Negate ||
            expression.kind == ExpressionKind::BitNot) {
            return true;
        }
        if (expression.kind == ExpressionKind::Variable) {
            const auto it = locals.find(expression.name);
            return it != locals.end() && !it->second.is_array &&
                   it->second.type == TypeName::Uint8;
        }
        if (expression.kind == ExpressionKind::Call) {
            const auto it = functions.find(expression.name);
            return it != functions.end() &&
                   it->second->return_type == TypeName::Uint8;
        }
        if (expression.kind == ExpressionKind::Add ||
            expression.kind == ExpressionKind::Sub ||
            expression.kind == ExpressionKind::Mul ||
            expression.kind == ExpressionKind::Div ||
            expression.kind == ExpressionKind::Mod ||
            expression.kind == ExpressionKind::BitAnd ||
            expression.kind == ExpressionKind::BitOr ||
            expression.kind == ExpressionKind::BitXor ||
            expression.kind == ExpressionKind::ShiftLeft ||
            expression.kind == ExpressionKind::ShiftRight) {
            return expression.left && expression.right &&
                   is_uint8_operand(*expression.left) &&
                   is_uint8_operand(*expression.right);
        }
        return false;
    }


}  // namespace bflang
