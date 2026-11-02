/// @file ir_emit.cpp
#include "bflang/ir/lowering.hpp"

#include <functional>
#include <utility>

namespace bflang {

bool is_numeric_literal(ExpressionKind kind) {
    return kind == ExpressionKind::IntegerLiteral ||
           kind == ExpressionKind::CharLiteral;
}

void LoweringContext::emit_error(std::string_view message) {
    diagnostics.emit(DiagnosticSeverity::Error, current_location, message);
}

void LoweringContext::is_zero_into(std::size_t cell, std::size_t dest) {
        emitter.set_immediate(scratch.work2, 1);
        emitter.go_to(cell);
        emitter.loop_open();
        emitter.set_immediate(scratch.work2, 0);
        emitter.go_to(cell);
        emitter.clear();
        emitter.loop_close();
        emitter.copy_cell(scratch.work2, dest);
    }

/// `dest = (cell == 0)`, writing the flag straight into `dest`.
///
/// `is_zero_into` parks the flag in `work2` and then copies it out, which is two
/// extra pointer crossings. In the index scans that runs once per array cell, so
/// the copy is worth avoiding; it is safe here because the scan's flag cell is
/// scratch that nothing else is holding.
void LoweringContext::is_zero_into_direct(std::size_t cell,
                                          std::size_t dest) {
        emitter.set_immediate(dest, 1);
        emitter.go_to(cell);
        emitter.loop_open();
        emitter.set_immediate(dest, 0);
        emitter.go_to(cell);
        emitter.clear();
        emitter.loop_close();
    }

void LoweringContext::invert_bool(std::size_t cell) {
        emitter.set_immediate(scratch.work2, 1);
        emitter.go_to(cell);
        emitter.loop_open();
        emitter.set_immediate(scratch.work2, 0);
        emitter.go_to(cell);
        emitter.clear();
        emitter.loop_close();
        emitter.copy_cell(scratch.work2, cell);
    }

[[nodiscard]] bool LoweringContext::load_uint8(const Expression& expression,
                                  std::size_t dest) {
        if (is_numeric_literal(expression.kind)) {
            emitter.set_immediate(dest, expression.value);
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
        emitter.copy_cell(scratch.arith_counter, scratch.work0);
        emitter.copy_cell(scratch.arith_operand, scratch.work1);
        less_than_into(scratch.work0, scratch.work1, scratch.zero_probe);

        // if (rem < div) stop; else rem -= div, ++quot
        emitter.set_immediate(scratch.index_flag, 1);

        emitter.go_to(scratch.zero_probe);
        emitter.loop_open();
        emitter.clear();
        emitter.set_immediate(scratch.index_flag, 0);
        emitter.set_immediate(scratch.division_latch, 0);
        emitter.go_to(scratch.zero_probe);
        emitter.loop_close();

        emitter.go_to(scratch.index_flag);
        emitter.loop_open();
        emitter.clear();
        emitter.copy_cell(scratch.arith_operand, scratch.work1);
        emitter.subtract_into(scratch.work1, scratch.arith_counter);
        emitter.go_to(quot_cell);
        emitter.add_immediate(1);
        emitter.go_to(scratch.index_flag);
        emitter.loop_close();
    }

void LoweringContext::less_than_into(std::size_t a_cell, std::size_t b_cell,
                        std::size_t dest) {
        emitter.set_immediate(dest, 0);
        emitter.go_to(b_cell);
        emitter.loop_open();
        emitter.copy_cell(a_cell, scratch.zero_probe);
        is_zero_into(scratch.zero_probe, scratch.work2);

        emitter.set_immediate(scratch.secondary_arm, 1);
        emitter.go_to(scratch.work2);
        emitter.loop_open();
        emitter.set_immediate(scratch.secondary_arm, 0);
        emitter.set_immediate(dest, 1);
        emitter.go_to(b_cell);
        emitter.clear();
        emitter.go_to(scratch.work2);
        emitter.clear();
        emitter.loop_close();

        emitter.go_to(scratch.secondary_arm);
        emitter.loop_open();
        emitter.go_to(a_cell);
        emitter.sub_immediate(1);
        emitter.go_to(b_cell);
        emitter.sub_immediate(1);
        emitter.go_to(scratch.secondary_arm);
        emitter.clear();
        emitter.loop_close();

        emitter.go_to(b_cell);
        emitter.loop_close();
    }

[[nodiscard]] std::optional<LocalBinding> LoweringContext::lookup_binding(
        const std::string& name) {
        const auto it = locals.find(name);
        if (it == locals.end()) {
            emit_error("unknown variable");
            return std::nullopt;
        }
        return it->second;
    }

[[nodiscard]] bool LoweringContext::is_uint8_operand(const Expression& expression) {
        if (is_numeric_literal(expression.kind) ||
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
