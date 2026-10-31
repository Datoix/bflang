/// @file ir_expression.cpp
#include "bflang/ir/lowering.hpp"

#include <functional>
#include <utility>

namespace bflang {

bool LoweringContext::eval_compare(const Expression& expression,
                                   std::size_t dest_cell) {
    if (!expression.left || !expression.right) {
        return false;
    }
    const bool ordering =
        expression.kind == ExpressionKind::Less ||
        expression.kind == ExpressionKind::LessEqual ||
        expression.kind == ExpressionKind::Greater ||
        expression.kind == ExpressionKind::GreaterEqual;
    if (ordering && (!is_uint8_operand(*expression.left) ||
                     !is_uint8_operand(*expression.right))) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "ordering compares require uint8 operands");
        return false;
    }
    if (!eval_into(*expression.left, tape.work0)) {
        return false;
    }
    if (!eval_into(*expression.right, tape.work1)) {
        return false;
    }
    switch (expression.kind) {
        case ExpressionKind::Equal:
            subtract_into(tape.work1, tape.work0);
            is_zero_into(tape.work0, dest_cell);
            return true;
        case ExpressionKind::NotEqual:
            subtract_into(tape.work1, tape.work0);
            is_zero_into(tape.work0, dest_cell);
            invert_bool(dest_cell);
            return true;
        case ExpressionKind::Less:
            less_than_into(tape.work0, tape.work1, dest_cell);
            return true;
        case ExpressionKind::Greater:
            less_than_into(tape.work1, tape.work0, dest_cell);
            return true;
        case ExpressionKind::LessEqual:
            less_than_into(tape.work1, tape.work0, dest_cell);
            invert_bool(dest_cell);
            return true;
        case ExpressionKind::GreaterEqual:
            less_than_into(tape.work0, tape.work1, dest_cell);
            invert_bool(dest_cell);
            return true;
        default:
            return false;
    }
}

[[nodiscard]] bool LoweringContext::eval_add_or_sub(const Expression& expression,
                                       std::size_t dest_cell, bool subtract) {
        const Expression& left = *expression.left;
        const Expression& right = *expression.right;

        if (is_byte_literal(left.kind) && is_byte_literal(right.kind)) {
            const std::uint8_t value =
                subtract ? static_cast<std::uint8_t>(left.uint8_value -
                                                     right.uint8_value)
                         : static_cast<std::uint8_t>(left.uint8_value +
                                                     right.uint8_value);
            set_immediate(dest_cell, value);
            return true;
        }

        if (!eval_into(left, dest_cell)) {
            return false;
        }
        if (is_byte_literal(right.kind)) {
            go_to(dest_cell);
            if (subtract) {
                sub_immediate(right.uint8_value);
            } else {
                add_immediate(right.uint8_value);
            }
            return true;
        }
        if (!eval_into(right, tape.work0)) {
            return false;
        }
        if (subtract) {
            subtract_into(tape.work0, dest_cell);
        } else {
            add_cell(tape.work0, dest_cell);
        }
        return true;
    }

[[nodiscard]] bool LoweringContext::eval_mul(const Expression& expression,
                                std::size_t dest_cell) {
        const Expression& left = *expression.left;
        const Expression& right = *expression.right;

        if (is_byte_literal(left.kind) && is_byte_literal(right.kind)) {
            set_immediate(dest_cell,
                          static_cast<std::uint8_t>(left.uint8_value *
                                                    right.uint8_value));
            return true;
        }

        const std::size_t product = arith_dest_cell(dest_cell);
        if (!eval_into(left, product)) {
            return false;
        }
        copy_cell(product, tape.arith_counter);  // before RHS eval clobbers product
        if (!load_uint8(right, tape.arith_operand)) {
            return false;
        }

        set_immediate(product, 0);
        go_to(tape.arith_counter);
        loop_open();
        add_cell(tape.arith_operand, product);
        go_to(tape.arith_counter);
        sub_immediate(1);
        loop_close();

        if (product != dest_cell) {
            copy_cell(product, dest_cell);
        }
        return true;
    }

[[nodiscard]] bool LoweringContext::eval_div_or_mod(const Expression& expression,
                                       std::size_t dest_cell, bool modulo) {
        const Expression& left = *expression.left;
        const Expression& right = *expression.right;

        if (is_byte_literal(right.kind) && right.uint8_value == 0) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "division by zero");
            return false;
        }

        if (is_byte_literal(left.kind) && is_byte_literal(right.kind)) {
            const std::uint8_t value =
                modulo ? static_cast<std::uint8_t>(left.uint8_value %
                                                   right.uint8_value)
                       : static_cast<std::uint8_t>(left.uint8_value /
                                                   right.uint8_value);
            set_immediate(dest_cell, value);
            return true;
        }

        const std::size_t quot = arith_dest_cell(dest_cell);
        if (!eval_into(left, quot)) {
            return false;
        }
        copy_cell(quot, tape.arith_counter);
        if (!load_uint8(right, tape.arith_operand)) {
            return false;
        }
        set_immediate(quot, 0);

        set_immediate(tape.division_latch, 1);
        go_to(tape.division_latch);
        loop_open();
        emit_division_iteration(quot);
        go_to(tape.division_latch);
        loop_close();

        if (modulo) {
            copy_cell(tape.arith_counter, dest_cell);
        } else if (quot != dest_cell) {
            copy_cell(quot, dest_cell);
        }
        return true;
    }

void LoweringContext::take_lowest_bit_and_halve(std::size_t value_cell,
                                                std::size_t bit_cell) {
    // Count `value_cell` down by ones while toggling `bit_cell`; every second
    // tick advances work1 (the half). Ends with LSB in bit_cell and value/2 in
    // value_cell. Scratch: work1, zero_probe, secondary_arm.
    set_immediate(bit_cell, 0);
    set_immediate(tape.work1, 0);
    go_to(value_cell);
    loop_open();
    sub_immediate(1);
    invert_bool(bit_cell);
    copy_cell(bit_cell, tape.zero_probe);
    is_zero_into(tape.zero_probe, tape.secondary_arm);
    go_to(tape.secondary_arm);
    loop_open();
    clear();
    go_to(tape.work1);
    add_immediate(1);
    go_to(tape.secondary_arm);
    loop_close();
    go_to(value_cell);
    loop_close();
    copy_cell(tape.work1, value_cell);
}

bool LoweringContext::combine_bitwise_bits(ExpressionKind kind) {
    // Left bit in index_flag, right bit in work0; leave combined 0/1 in work0.
    switch (kind) {
        case ExpressionKind::BitAnd: {
            // work0 = index_flag ? work0 : 0
            set_immediate(tape.secondary_arm, 0);
            go_to(tape.index_flag);
            loop_open();
            clear();
            copy_cell(tape.work0, tape.secondary_arm);
            go_to(tape.index_flag);
            loop_close();
            copy_cell(tape.secondary_arm, tape.work0);
            return true;
        }
        case ExpressionKind::BitOr: {
            // work0 = index_flag | work0
            copy_cell(tape.index_flag, tape.secondary_arm);
            go_to(tape.work0);
            loop_open();
            clear();
            set_immediate(tape.secondary_arm, 1);
            go_to(tape.work0);
            loop_close();
            copy_cell(tape.secondary_arm, tape.work0);
            return true;
        }
        case ExpressionKind::BitXor: {
            // work0 = index_flag XOR work0
            copy_cell(tape.index_flag, tape.secondary_arm);
            go_to(tape.work0);
            loop_open();
            clear();
            invert_bool(tape.secondary_arm);
            go_to(tape.work0);
            loop_close();
            copy_cell(tape.secondary_arm, tape.work0);
            return true;
        }
        default:
            return false;
    }
}

void LoweringContext::add_bit_weight_if_set(std::size_t weight_cell) {
    go_to(tape.work0);
    loop_open();
    clear();
    add_cell(weight_cell, tape.bit_acc);
    go_to(tape.work0);
    loop_close();
}

[[nodiscard]] bool LoweringContext::eval_bitwise(const Expression& expression,
                                                 std::size_t dest_cell) {
    const Expression& left = *expression.left;
    const Expression& right = *expression.right;

    if (is_byte_literal(left.kind) && is_byte_literal(right.kind)) {
        std::uint8_t value = 0;
        switch (expression.kind) {
            case ExpressionKind::BitAnd:
                value = static_cast<std::uint8_t>(left.uint8_value &
                                                  right.uint8_value);
                break;
            case ExpressionKind::BitOr:
                value = static_cast<std::uint8_t>(left.uint8_value |
                                                 right.uint8_value);
                break;
            case ExpressionKind::BitXor:
                value = static_cast<std::uint8_t>(left.uint8_value ^
                                                  right.uint8_value);
                break;
            default:
                return false;
        }
        set_immediate(dest_cell, value);
        return true;
    }

    // Rebuild the byte bit-by-bit into bit_acc (safe if dest aliases scratches).
    if (!eval_into(left, tape.bit_acc)) {
        return false;
    }
    copy_cell(tape.bit_acc, tape.arith_counter);
    if (!load_uint8(right, tape.arith_operand)) {
        return false;
    }
    set_immediate(tape.bit_acc, 0);

    for (int bit = 0; bit < 8; ++bit) {
        take_lowest_bit_and_halve(tape.arith_counter, tape.index_flag);
        take_lowest_bit_and_halve(tape.arith_operand, tape.work0);
        if (!combine_bitwise_bits(expression.kind)) {
            return false;
        }
        set_immediate(tape.division_latch,
                      static_cast<std::uint8_t>(1u << bit));
        add_bit_weight_if_set(tape.division_latch);
    }

    copy_cell(tape.bit_acc, dest_cell);
    return true;
}

bool LoweringContext::fold_shift_literals(ExpressionKind kind,
                                          const Expression& left,
                                          const Expression& right,
                                          std::size_t dest_cell) {
    if (!is_byte_literal(left.kind) || !is_byte_literal(right.kind)) {
        return false;
    }
    const std::uint8_t amount = right.uint8_value;
    std::uint8_t value = 0;
    if (amount < 8) {
        if (kind == ExpressionKind::ShiftLeft) {
            value = static_cast<std::uint8_t>(left.uint8_value << amount);
        } else if (kind == ExpressionKind::ShiftRight) {
            value = static_cast<std::uint8_t>(left.uint8_value >> amount);
        } else {
            return false;
        }
    }
    set_immediate(dest_cell, value);
    return true;
}

void LoweringContext::shift_left_one(std::size_t value_cell) {
    copy_cell(value_cell, tape.work0);
    add_cell(tape.work0, value_cell);
}

void LoweringContext::shift_right_one(std::size_t value_cell) {
    take_lowest_bit_and_halve(value_cell, tape.work0);
}

bool LoweringContext::eval_shift(const Expression& expression,
                                 std::size_t dest_cell) {
    const Expression& left = *expression.left;
    const Expression& right = *expression.right;

    if (fold_shift_literals(expression.kind, left, right, dest_cell)) {
        return true;
    }

    const std::size_t value_cell = arith_dest_cell(dest_cell);
    if (!eval_into(left, value_cell)) {
        return false;
    }
    if (!load_uint8(right, tape.arith_counter)) {
        return false;
    }

    go_to(tape.arith_counter);
    loop_open();
    sub_immediate(1);
    if (expression.kind == ExpressionKind::ShiftLeft) {
        shift_left_one(value_cell);
    } else {
        shift_right_one(value_cell);
    }
    go_to(tape.arith_counter);
    loop_close();

    if (value_cell != dest_cell) {
        copy_cell(value_cell, dest_cell);
    }
    return true;
}

bool LoweringContext::eval_bit_not(const Expression& expression,
                                   std::size_t dest_cell) {
    const Expression& operand = *expression.right;
    if (is_byte_literal(operand.kind)) {
        set_immediate(dest_cell,
                      static_cast<std::uint8_t>(~operand.uint8_value));
        return true;
    }
    if (!eval_into(operand, dest_cell)) {
        return false;
    }
    // dest = 255 - dest (uint8 ones' complement). Park operand in work1 first —
    // dest may be work0.
    copy_cell(dest_cell, tape.work1);
    set_immediate(tape.work0, 255);
    subtract_into(tape.work1, tape.work0);
    copy_cell(tape.work0, dest_cell);
    return true;
}

[[nodiscard]] bool LoweringContext::eval_and(const Expression& expression,
                                std::size_t dest_cell) {
        if (!eval_into(*expression.left, dest_cell)) {
            return false;
        }

        // tape.secondary_arm = (left != 0); dest cleared
        set_immediate(tape.secondary_arm, 0);
        go_to(dest_cell);
        loop_open();
        clear();
        set_immediate(tape.secondary_arm, 1);
        go_to(dest_cell);
        loop_close();

        go_to(tape.secondary_arm);
        loop_open();
        clear();
        if (!eval_into(*expression.right, dest_cell)) {
            return false;
        }
        go_to(tape.secondary_arm);
        loop_close();
        return true;
    }

[[nodiscard]] bool LoweringContext::eval_or(const Expression& expression,
                               std::size_t dest_cell) {
        if (!eval_into(*expression.left, dest_cell)) {
            return false;
        }

        // tape.secondary_arm = (left == 0)
        copy_cell(dest_cell, tape.zero_probe);
        is_zero_into(tape.zero_probe, tape.secondary_arm);

        go_to(tape.secondary_arm);
        loop_open();
        clear();
        if (!eval_into(*expression.right, dest_cell)) {
            return false;
        }
        go_to(tape.secondary_arm);
        loop_close();
        return true;
    }

[[nodiscard]] bool LoweringContext::eval_index(const Expression& expression,
                                  std::size_t dest_cell) {
        const auto binding = lookup_binding(expression.name);
        if (!binding) {
            return false;
        }
        if (!binding->is_array) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "index requires an array");
            return false;
        }
        if (!expression.left) {
            return false;
        }
        const Expression& index = *expression.left;
        if (is_byte_literal(index.kind)) {
            if (index.uint8_value >= binding->length) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "array index out of bounds");
                return false;
            }
            copy_cell(binding->cell + index.uint8_value, dest_cell);
            return true;
        }
        if (binding->length > 256) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "variable index requires array length <= 256");
            return false;
        }
        // Keep index in tape.zero_probe so we can still clear dest (may be tape.work0).
        if (!eval_into(index, tape.zero_probe)) {
            return false;
        }
        set_immediate(dest_cell, 0);
        for (std::size_t offset = 0; offset < binding->length; ++offset) {
            copy_cell(tape.zero_probe, tape.work1);
            set_immediate(tape.work2, static_cast<std::uint8_t>(offset));
            subtract_into(tape.work2, tape.work1);
            is_zero_into(tape.work1, tape.index_flag);
            go_to(tape.index_flag);
            loop_open();
            copy_cell(binding->cell + offset, dest_cell);
            go_to(tape.index_flag);
            clear();
            loop_close();
        }
        return true;
    }

[[nodiscard]] bool LoweringContext::store_index(const std::string& name,
                                   const Expression& index,
                                   const Expression& value) {
        const auto binding = lookup_binding(name);
        if (!binding) {
            return false;
        }
        if (!binding->is_array) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "index requires an array");
            return false;
        }
        if (!binding->is_mutable) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "cannot assign to immutable variable");
            return false;
        }
        // Value goes in tape.work0 — tape.copy_temp is the CopyCell temporary.
        if (!eval_into(value, tape.work0)) {
            return false;
        }
        if (is_byte_literal(index.kind)) {
            if (index.uint8_value >= binding->length) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "array index out of bounds");
                return false;
            }
            copy_cell(tape.work0, binding->cell + index.uint8_value);
            return true;
        }
        if (binding->length > 256) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "variable index requires array length <= 256");
            return false;
        }
        // Hold the value in tape.condition_cell (idle between statements). Do not park it in
        // tape.copy_temp — CopyCell uses tape.copy_temp as its temporary and would corrupt it.
        copy_cell(tape.work0, tape.condition_cell);
        if (!eval_into(index, tape.zero_probe)) {
            return false;
        }
        for (std::size_t offset = 0; offset < binding->length; ++offset) {
            copy_cell(tape.zero_probe, tape.work1);
            set_immediate(tape.work2, static_cast<std::uint8_t>(offset));
            subtract_into(tape.work2, tape.work1);
            is_zero_into(tape.work1, tape.index_flag);
            go_to(tape.index_flag);
            loop_open();
            copy_cell(tape.condition_cell, binding->cell + offset);
            go_to(tape.index_flag);
            clear();
            loop_close();
        }
        return true;
    }

bool LoweringContext::expression_ok(const Expression& expression) {
    switch (expression.kind) {
        case ExpressionKind::Uint8Literal:
        case ExpressionKind::CharLiteral:
        case ExpressionKind::BoolLiteral:
        case ExpressionKind::Variable:
        case ExpressionKind::Index:
        case ExpressionKind::Call:
            return true;
        case ExpressionKind::ArrayLiteral:
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "array literal not allowed here");
            return false;
        case ExpressionKind::Negate:
        case ExpressionKind::BitNot:
        case ExpressionKind::Not:
            return expression.right && expression_ok(*expression.right);
        case ExpressionKind::Add:
        case ExpressionKind::Sub:
        case ExpressionKind::Mul:
        case ExpressionKind::Div:
        case ExpressionKind::Mod:
        case ExpressionKind::BitAnd:
        case ExpressionKind::BitOr:
        case ExpressionKind::BitXor:
        case ExpressionKind::ShiftLeft:
        case ExpressionKind::ShiftRight:
        case ExpressionKind::And:
        case ExpressionKind::Or:
        case ExpressionKind::Equal:
        case ExpressionKind::NotEqual:
        case ExpressionKind::Less:
        case ExpressionKind::LessEqual:
        case ExpressionKind::Greater:
        case ExpressionKind::GreaterEqual:
            if (!expression.left || !expression.right) {
                return false;
            }
            return expression_ok(*expression.left) &&
                   expression_ok(*expression.right);
    }
    return false;
}

bool LoweringContext::eval_into(const Expression& expression, std::size_t dest_cell) {
    if (!expression_ok(expression)) {
        return false;
    }
    switch (expression.kind) {
        case ExpressionKind::Uint8Literal:
        case ExpressionKind::CharLiteral:
            set_immediate(dest_cell, expression.uint8_value);
            return true;
        case ExpressionKind::BoolLiteral:
            set_immediate(dest_cell, expression.bool_value ? 1 : 0);
            return true;
        case ExpressionKind::Variable: {
            const auto binding = lookup_binding(expression.name);
            if (!binding) {
                return false;
            }
            if (binding->is_array) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "array value requires an index");
                return false;
            }
            copy_cell(binding->cell, dest_cell);
            return true;
        }
        case ExpressionKind::Index:
            return eval_index(expression, dest_cell);
        case ExpressionKind::Call:
            return eval_call(expression, dest_cell, false);
        case ExpressionKind::Negate: {
            if (!eval_into(*expression.right, dest_cell)) {
                return false;
            }
            // dest = 0 - dest (uint8 wrap). Keep operand in tape.work1 first —
            // dest may be tape.work0.
            copy_cell(dest_cell, tape.work1);
            set_immediate(tape.work0, 0);
            subtract_into(tape.work1, tape.work0);
            copy_cell(tape.work0, dest_cell);
            return true;
        }
        case ExpressionKind::Not: {
            if (!eval_into(*expression.right, dest_cell)) {
                return false;
            }
            invert_bool(dest_cell);
            return true;
        }
        case ExpressionKind::BitNot:
            return eval_bit_not(expression, dest_cell);
        case ExpressionKind::Add:
            return eval_add_or_sub(expression, dest_cell, false);
        case ExpressionKind::Sub:
            return eval_add_or_sub(expression, dest_cell, true);
        case ExpressionKind::Mul:
            return eval_mul(expression, dest_cell);
        case ExpressionKind::Div:
            return eval_div_or_mod(expression, dest_cell, false);
        case ExpressionKind::Mod:
            return eval_div_or_mod(expression, dest_cell, true);
        case ExpressionKind::BitAnd:
        case ExpressionKind::BitOr:
        case ExpressionKind::BitXor:
            return eval_bitwise(expression, dest_cell);
        case ExpressionKind::ShiftLeft:
        case ExpressionKind::ShiftRight:
            return eval_shift(expression, dest_cell);
        case ExpressionKind::And:
            return eval_and(expression, dest_cell);
        case ExpressionKind::Or:
            return eval_or(expression, dest_cell);
        case ExpressionKind::Equal:
        case ExpressionKind::NotEqual:
        case ExpressionKind::Less:
        case ExpressionKind::LessEqual:
        case ExpressionKind::Greater:
        case ExpressionKind::GreaterEqual:
            return eval_compare(expression, dest_cell);
        case ExpressionKind::ArrayLiteral:
            return false;
    }
    return false;
}


}  // namespace bflang
