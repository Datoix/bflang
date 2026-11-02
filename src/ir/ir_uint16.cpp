/// @file ir_uint16.cpp
/// Two-cell (`uint16`) values: storage, addition/subtraction and comparisons.
///
/// A `uint16` occupies `lo` then `hi`, little-endian. Byte arithmetic wraps at
/// 256, so carry/borrow is detected by comparing the byte before and after:
/// adding wrapped exactly when the new byte is smaller, subtracting when it is
/// larger. The top byte's borrow is the 16-bit borrow, which is also `<`.

#include "bflang/ir/lowering.hpp"

namespace bflang {
namespace {

[[nodiscard]] bool literal_uint32(const Expression& expression,
                                  std::uint32_t& out) {
    if (expression.kind == ExpressionKind::IntegerLiteral ||
        expression.kind == ExpressionKind::CharLiteral) {
        out = expression.value;
        return true;
    }
    return false;
}

}  // namespace

void LoweringContext::copy_uint16(std::size_t from_cell, std::size_t to_cell) {
    emitter.copy_cells(from_cell, to_cell, 2);
}

void LoweringContext::set_uint16_immediate(std::size_t dest_cell,
                                           std::uint32_t value) {
    emitter.set_immediate(dest_cell, static_cast<std::uint8_t>(value & 0xFFU));
    emitter.set_immediate(dest_cell + 1,
                          static_cast<std::uint8_t>((value >> 8) & 0xFFU));
}

void LoweringContext::zero_extend_into(std::size_t source_cell,
                                       std::size_t dest_cell) {
    emitter.copy_cell(source_cell, dest_cell);
    emitter.set_immediate(dest_cell + 1, 0);
}

void LoweringContext::zero_uint16_into(std::size_t value_cell,
                                       std::size_t dest_cell) {
    // lo == 0 and hi == 0. Summing the bytes would be wrong (128 + 128 wraps to
    // 0), so the two zero-tests are combined by gating.
    //
    // Only `work1` is used as scratch: `dest_cell` may be `work0` (a `print`
    // destination), so touching `work0` here would destroy the result.
    emitter.copy_cell(value_cell, scratch.work1);
    is_zero_into(scratch.work1, scratch.u16_flag_a);
    emitter.copy_cell(value_cell + 1, scratch.work1);
    is_zero_into(scratch.work1, scratch.u16_flag_b);

    // Invert the high-byte test: nonzero hi must clear the result.
    invert_bool(scratch.u16_flag_b);

    emitter.copy_cell(scratch.u16_flag_a, dest_cell);
    emitter.copy_cell(scratch.u16_flag_b, scratch.work1);
    emitter.go_to(scratch.work1);
    emitter.loop_open();
    emitter.set_immediate(dest_cell, 0);
    emitter.go_to(scratch.work1);
    emitter.clear();
    emitter.loop_close();
}

void LoweringContext::or_flag_into(std::size_t flag_cell,
                                   std::size_t dest_cell) {
    emitter.copy_cell(flag_cell, scratch.work0);
    emitter.go_to(scratch.work0);
    emitter.loop_open();
    emitter.set_immediate(dest_cell, 1);
    emitter.go_to(scratch.work0);
    emitter.clear();
    emitter.loop_close();
}

void LoweringContext::uint16_add_into(std::size_t dest_cell,
                                      std::size_t source_cell) {
    // lo += src_lo, and carry into hi when the byte wrapped (new < old).
    emitter.copy_cell(dest_cell, scratch.work0);
    emitter.add_cell(source_cell, dest_cell);
    emitter.copy_cell(dest_cell, scratch.work1);
    less_than_into(scratch.work1, scratch.work0, scratch.u16_flag_a);

    emitter.add_cell(source_cell + 1, dest_cell + 1);
    emitter.add_cell(scratch.u16_flag_a, dest_cell + 1);
}

void LoweringContext::uint16_subtract_into(std::size_t dest_cell,
                                           std::size_t source_cell) {
    // lo -= src_lo, and borrow into hi when the byte wrapped (new > old).
    emitter.copy_cell(dest_cell, scratch.work0);
    emitter.copy_cell(source_cell, scratch.work1);
    emitter.subtract_into(scratch.work1, dest_cell);
    emitter.copy_cell(dest_cell, scratch.work1);
    less_than_into(scratch.work0, scratch.work1, scratch.u16_flag_a);

    // hi -= src_hi; hi -= lo_borrow. The upper borrow is the 16-bit borrow.
    emitter.copy_cell(dest_cell + 1, scratch.work0);
    emitter.copy_cell(source_cell + 1, scratch.work1);
    emitter.subtract_into(scratch.work1, dest_cell + 1);
    emitter.copy_cell(scratch.u16_flag_a, scratch.work1);
    emitter.subtract_into(scratch.work1, dest_cell + 1);

    emitter.copy_cell(dest_cell + 1, scratch.work1);
    less_than_into(scratch.work0, scratch.work1, scratch.u16_flag_b);
}

bool LoweringContext::holds_uint16(const Expression& expression) const {
    switch (expression.kind) {
        case ExpressionKind::Variable: {
            const auto it = locals.find(expression.name);
            return it != locals.end() && !it->second.is_array &&
                   it->second.type == TypeName::Uint16;
        }
        case ExpressionKind::Call: {
            const auto it = functions.find(expression.name);
            return it != functions.end() &&
                   it->second->return_type == TypeName::Uint16;
        }
        case ExpressionKind::Add:
        case ExpressionKind::Sub:
        case ExpressionKind::Mul:
        case ExpressionKind::Div:
        case ExpressionKind::Mod:
            return expression.left && expression.right &&
                   (holds_uint16(*expression.left) ||
                    holds_uint16(*expression.right));
        default:
            return false;
    }
}

bool LoweringContext::eval_into_as(const Expression& expression,
                                   std::size_t dest_cell, TypeName type) {
    if (!expression.location.file.empty()) {
        current_location = expression.location;
    }
    if (type != TypeName::Uint16) {
        // No silent truncation: narrowing has to be spelled out.
        if (holds_uint16(expression)) {
            emit_error("cannot narrow uint16 to uint8");
            return false;
        }
        if ((expression.kind == ExpressionKind::IntegerLiteral ||
             expression.kind == ExpressionKind::CharLiteral) &&
            expression.value > 255U) {
            emit_error("integer literal out of range for uint8 (0..255)");
            return false;
        }
        // Calls go through `lower_call_binding`: inside a stack function the
        // recursive path has to park and dispatch, which `eval_call` refuses.
        if (expression.kind == ExpressionKind::Call) {
            return lower_call_binding(expression, dest_cell, false);
        }
        return eval_into(expression, dest_cell);
    }

    std::uint32_t constant = 0;
    if (literal_uint32(expression, constant)) {
        set_uint16_immediate(dest_cell, constant);
        return true;
    }

    switch (expression.kind) {
        case ExpressionKind::Variable: {
            const auto binding = lookup_binding(expression.name);
            if (!binding) {
                return false;
            }
            if (binding->is_array) {
                emit_error("array value requires an index");
                return false;
            }
            if (binding->type == TypeName::Uint16) {
                copy_uint16(binding->cell, dest_cell);
                return true;
            }
            zero_extend_into(binding->cell, dest_cell);
            return true;
        }
        case ExpressionKind::Call: {
            const auto it = functions.find(expression.name);
            if (it == functions.end()) {
                emit_error("unknown function");
                return false;
            }
            if (it->second->return_type == TypeName::Uint16) {
                return lower_call_binding(expression, dest_cell, false);
            }
            // Widen a byte result through a temp so `dest_cell` only ever
            // receives a finished pair.
            if (!lower_call_binding(expression, scratch.u16_right_lo, false)) {
                return false;
            }
            zero_extend_into(scratch.u16_right_lo, dest_cell);
            return true;
        }
        case ExpressionKind::Add:
            return eval_uint16_add_or_sub(expression, dest_cell, false);
        case ExpressionKind::Sub:
            return eval_uint16_add_or_sub(expression, dest_cell, true);
        case ExpressionKind::Mul:
        case ExpressionKind::Div:
        case ExpressionKind::Mod: {
            // The destination is a pair here, so an all-literal operand pair
            // folds in 16-bit space; anything else that really holds a pair
            // uses the repeated pair ops. Byte-valued products just widen on
            // the cheap byte path.
            std::uint32_t left_constant = 0;
            std::uint32_t right_constant = 0;
            const bool folds = expression.left && expression.right &&
                               literal_uint32(*expression.left, left_constant) &&
                               literal_uint32(*expression.right, right_constant);
            if (folds || holds_uint16(expression)) {
                if (expression.kind == ExpressionKind::Mul) {
                    return eval_uint16_mul(expression, dest_cell);
                }
                return eval_uint16_div_or_mod(
                    expression, dest_cell, expression.kind == ExpressionKind::Mod);
            }
            if (!eval_into(expression, scratch.u16_right_lo)) {
                return false;
            }
            zero_extend_into(scratch.u16_right_lo, dest_cell);
            return true;
        }
        default: {
            // Anything byte-valued (an array element, a byte product, …) widens:
            // evaluate it, then clear the high byte.
            if (!eval_into(expression, scratch.u16_right_lo)) {
                return false;
            }
            zero_extend_into(scratch.u16_right_lo, dest_cell);
            return true;
        }
    }
}

bool LoweringContext::eval_uint16_add_or_sub(const Expression& expression,
                                             std::size_t dest_cell,
                                             bool subtract) {
    if (!expression.left || !expression.right) {
        return false;
    }
    const Expression& left = *expression.left;
    const Expression& right = *expression.right;

    std::uint32_t left_constant = 0;
    std::uint32_t right_constant = 0;
    if (literal_uint32(left, left_constant) &&
        literal_uint32(right, right_constant)) {
        const std::uint32_t value =
            (subtract ? left_constant - right_constant
                      : left_constant + right_constant) &
            0xFFFFU;
        set_uint16_immediate(dest_cell, value);
        return true;
    }

    if (!eval_into_as(left, dest_cell, TypeName::Uint16)) {
        return false;
    }
    if (literal_uint32(right, right_constant)) {
        set_uint16_immediate(scratch.u16_right_lo, right_constant);
    } else if (!eval_into_as(right, scratch.u16_right_lo, TypeName::Uint16)) {
        return false;
    }

    if (subtract) {
        uint16_subtract_into(dest_cell, scratch.u16_right_lo);
    } else {
        uint16_add_into(dest_cell, scratch.u16_right_lo);
    }
    return true;
}

bool LoweringContext::eval_uint16_compare(const Expression& expression,
                                          std::size_t dest_cell) {
    if (!expression.left || !expression.right) {
        return false;
    }
    if (!eval_into_as(*expression.left, scratch.u16_left_lo,
                      TypeName::Uint16)) {
        return false;
    }
    if (!eval_into_as(*expression.right, scratch.u16_right_lo,
                      TypeName::Uint16)) {
        return false;
    }

    // diff = left - right; the final borrow (u16_flag_b) is exactly `left < right`.
    uint16_subtract_into(scratch.u16_left_lo, scratch.u16_right_lo);

    switch (expression.kind) {
        case ExpressionKind::Equal:
            zero_uint16_into(scratch.u16_left_lo, dest_cell);
            return true;
        case ExpressionKind::NotEqual:
            zero_uint16_into(scratch.u16_left_lo, dest_cell);
            invert_bool(dest_cell);
            return true;
        case ExpressionKind::Less:
            emitter.copy_cell(scratch.u16_flag_b, dest_cell);
            return true;
        case ExpressionKind::GreaterEqual:
            emitter.copy_cell(scratch.u16_flag_b, dest_cell);
            invert_bool(dest_cell);
            return true;
        case ExpressionKind::LessEqual:
            zero_uint16_into(scratch.u16_left_lo, dest_cell);
            or_flag_into(scratch.u16_flag_b, dest_cell);
            return true;
        case ExpressionKind::Greater:
            zero_uint16_into(scratch.u16_left_lo, dest_cell);
            or_flag_into(scratch.u16_flag_b, dest_cell);
            invert_bool(dest_cell);
            return true;
        default:
            emit_error("unsupported uint16 comparison");
            return false;
    }
}

void LoweringContext::decrement_uint16(std::size_t dest_cell) {
    // lo -= 1; borrow into hi when lo wrapped (old < new). Uses `work1` and a
    // flag cell, never `work0`: callers may hold their result there.
    emitter.copy_cell(dest_cell, scratch.u16_flag_c);
    emitter.go_to(dest_cell);
    emitter.sub_immediate(1);
    emitter.copy_cell(dest_cell, scratch.work1);
    less_than_into(scratch.u16_flag_c, scratch.work1, scratch.u16_flag_a);

    emitter.copy_cell(scratch.u16_flag_a, scratch.work1);
    emitter.subtract_into(scratch.work1, dest_cell + 1);
}

void LoweringContext::increment_uint16(std::size_t dest_cell) {
    // lo += 1; carry into hi when lo wrapped (new < old). Never touches work0.
    emitter.copy_cell(dest_cell, scratch.u16_flag_c);
    emitter.go_to(dest_cell);
    emitter.add_immediate(1);
    emitter.copy_cell(dest_cell, scratch.work1);
    less_than_into(scratch.work1, scratch.u16_flag_c, scratch.u16_flag_a);

    emitter.add_cell(scratch.u16_flag_a, dest_cell + 1);
}

void LoweringContext::uint16_is_nonzero_into(std::size_t value_cell,
                                             std::size_t dest_cell) {
    zero_uint16_into(value_cell, dest_cell);
    invert_bool(dest_cell);
}

void LoweringContext::uint16_multiply_into(std::size_t dest_cell,
                                           std::size_t source_cell) {
    // Repeated addition: dest = 0; repeat `source` times: dest += multiplicand.
    // Both operands are snapshotted into dedicated pairs first so that
    // `dest_cell == source_cell` (which nesting can produce) still works.
    copy_uint16(dest_cell, scratch.u16_work_a_lo);
    copy_uint16(source_cell, scratch.u16_work_b_lo);
    set_uint16_immediate(dest_cell, 0);

    // A repeat loop needs a latch that is re-armed inside the body, so the
    // latch cannot be the loop cell itself.
    uint16_is_nonzero_into(scratch.u16_work_b_lo, scratch.u16_loop_gate);
    emitter.go_to(scratch.u16_loop_gate);
    emitter.loop_open();
    emitter.clear();  // stays clear unless the body re-arms it

    uint16_add_into(dest_cell, scratch.u16_work_a_lo);
    decrement_uint16(scratch.u16_work_b_lo);
    uint16_is_nonzero_into(scratch.u16_work_b_lo, scratch.u16_loop_gate);

    emitter.go_to(scratch.u16_loop_gate);
    emitter.loop_close();
}

void LoweringContext::uint16_divide_into(std::size_t dividend_cell,
                                         std::size_t divisor_cell,
                                         std::size_t remainder_cell) {
    // Repeated subtraction: remainder = dividend; quotient = 0; then while
    // remainder >= divisor: remainder -= divisor; quotient += 1.
    copy_uint16(divisor_cell, scratch.u16_work_a_lo);  // aliasing-safe
    copy_uint16(dividend_cell, remainder_cell);
    set_uint16_immediate(dividend_cell, 0);

    // Latch = (remainder >= divisor) && (divisor != 0). The zero-divisor test
    // keeps a runtime division by zero from spinning forever; such a division
    // yields quotient 0 and remainder == dividend, which the docs call undefined.
    const auto arm_latch = [this, dividend_cell, remainder_cell] {
        copy_uint16(remainder_cell, scratch.u16_scratch_lo);
        uint16_subtract_into(scratch.u16_scratch_lo, scratch.u16_work_a_lo);
        emitter.copy_cell(scratch.u16_flag_b, scratch.u16_loop_gate);
        invert_bool(scratch.u16_loop_gate);

        copy_uint16(scratch.u16_work_a_lo, scratch.u16_scratch_lo);
        zero_uint16_into(scratch.u16_scratch_lo, scratch.u16_flag_a);
        emitter.copy_cell(scratch.u16_flag_a, scratch.work1);
        emitter.go_to(scratch.work1);
        emitter.loop_open();
        emitter.set_immediate(scratch.u16_loop_gate, 0);
        emitter.go_to(scratch.work1);
        emitter.clear();
        emitter.loop_close();

        emitter.go_to(dividend_cell);
    };

    arm_latch();
    emitter.go_to(scratch.u16_loop_gate);
    emitter.loop_open();
    emitter.clear();

    uint16_subtract_into(remainder_cell, scratch.u16_work_a_lo);
    increment_uint16(dividend_cell);
    arm_latch();

    emitter.go_to(scratch.u16_loop_gate);
    emitter.loop_close();
    emitter.go_to(dividend_cell);
}

bool LoweringContext::eval_uint16_mul(const Expression& expression,
                                      std::size_t dest_cell) {
    if (!expression.left || !expression.right) {
        return false;
    }
    const Expression& left = *expression.left;
    const Expression& right = *expression.right;

    std::uint32_t left_constant = 0;
    std::uint32_t right_constant = 0;
    if (literal_uint32(left, left_constant) &&
        literal_uint32(right, right_constant)) {
        set_uint16_immediate(dest_cell,
                             (left_constant * right_constant) & 0xFFFFU);
        return true;
    }

    if (!eval_into_as(left, dest_cell, TypeName::Uint16)) {
        return false;
    }
    if (literal_uint32(right, right_constant)) {
        set_uint16_immediate(scratch.u16_right_lo, right_constant);
    } else if (!eval_into_as(right, scratch.u16_right_lo, TypeName::Uint16)) {
        return false;
    }

    uint16_multiply_into(dest_cell, scratch.u16_right_lo);
    return true;
}

bool LoweringContext::eval_uint16_div_or_mod(const Expression& expression,
                                             std::size_t dest_cell,
                                             bool modulo) {
    if (!expression.left || !expression.right) {
        return false;
    }
    const Expression& left = *expression.left;
    const Expression& right = *expression.right;

    // Same rule as the byte path: a literal zero divisor is always an error,
    // whatever the numerator is.
    std::uint32_t right_constant = 0;
    if (literal_uint32(right, right_constant) && right_constant == 0) {
        emit_error("division by zero");
        return false;
    }

    std::uint32_t left_constant = 0;
    if (literal_uint32(left, left_constant) &&
        literal_uint32(right, right_constant)) {
        set_uint16_immediate(dest_cell, modulo ? left_constant % right_constant
                                               : left_constant / right_constant);
        return true;
    }

    if (!eval_into_as(left, dest_cell, TypeName::Uint16)) {
        return false;
    }
    if (literal_uint32(right, right_constant)) {
        set_uint16_immediate(scratch.u16_right_lo, right_constant);
    } else if (!eval_into_as(right, scratch.u16_right_lo, TypeName::Uint16)) {
        return false;
    }

    uint16_divide_into(dest_cell, scratch.u16_right_lo, scratch.u16_work_b_lo);
    if (modulo) {
        copy_uint16(scratch.u16_work_b_lo, dest_cell);
    }
    return true;
}

void LoweringContext::print_uint16(std::size_t value_cell) {
    // Work on a copy: `print x;` must not consume `x`.
    copy_uint16(value_cell, scratch.u16_left_lo);

    // Peel off decimal digits most significant first, one place at a time: the
    // digit is how many times that place value still fits. Dividing by ten and
    // then reversing would extract the same digits, but costs value/10 pair
    // subtractions for the top digit alone — 65535 would be 7280 iterations of
    // a loop whose body is itself thousands of BF ops. Counting per place is
    // at most 9 per digit, so the whole print is ~24 subtractions.
    const std::uint32_t place_values[5] = {10000, 1000, 100, 10, 1};

    for (std::size_t index = 0; index < 5; ++index) {
        const std::size_t digit = scratch.print_digits_base + index;
        set_uint16_immediate(scratch.u16_right_lo, place_values[index]);
        emitter.set_immediate(digit, 0);

        // Latch = (remaining >= place). It has to be re-armed inside the body,
        // so it cannot be the loop cell.
        const auto arm_latch = [this] {
            copy_uint16(scratch.u16_left_lo, scratch.u16_scratch_lo);
            uint16_subtract_into(scratch.u16_scratch_lo, scratch.u16_right_lo);
            emitter.copy_cell(scratch.u16_flag_b, scratch.u16_loop_gate);
            invert_bool(scratch.u16_loop_gate);  // borrow was `>=`, so invert
        };

        arm_latch();
        emitter.go_to(scratch.u16_loop_gate);
        emitter.loop_open();
        emitter.clear();

        uint16_subtract_into(scratch.u16_left_lo, scratch.u16_right_lo);
        emitter.go_to(digit);
        emitter.add_immediate(1);
        arm_latch();

        emitter.go_to(scratch.u16_loop_gate);
        emitter.loop_close();
    }

    // Emit most significant first, skipping zeros until something printed.
    // `print_digits_base[0]` holds the 10000s place, so this runs forwards.
    emitter.set_immediate(scratch.print_started, 0);
    for (std::size_t index = 0; index < 5; ++index) {
        const std::size_t digit = scratch.print_digits_base + index;

        emitter.copy_cell(digit, scratch.work1);
        is_zero_into(scratch.work1, scratch.u16_flag_a);
        invert_bool(scratch.u16_flag_a);              // 1 when digit != 0
        or_flag_into(scratch.u16_flag_a, scratch.print_started);

        emitter.copy_cell(digit, scratch.work1);
        emitter.go_to(scratch.work1);
        emitter.add_immediate(48);                    // '0' + digit

        // The gate is a drained copy, so `print_started` survives for the
        // digits that follow.
        emitter.copy_cell(scratch.print_started, scratch.work0);
        emitter.go_to(scratch.work0);
        emitter.loop_open();
        emitter.clear();
        emitter.go_to(scratch.work1);
        emitter.emit(
            IrInstruction{IrInstructionKind::OutputCell, scratch.work1, 0, 0});
        emitter.go_to(scratch.work0);
        emitter.loop_close();
    }

    // Zero never sets the flag, so it still owes the reader one digit.
    is_zero_into(scratch.print_started, scratch.u16_flag_a);
    emitter.set_immediate(scratch.work1, 48);
    emitter.copy_cell(scratch.u16_flag_a, scratch.work0);
    emitter.go_to(scratch.work0);
    emitter.loop_open();
    emitter.clear();
    emitter.go_to(scratch.work1);
    emitter.emit(IrInstruction{IrInstructionKind::OutputCell, scratch.work1, 0, 0});
    emitter.go_to(scratch.work0);
    emitter.loop_close();
    emitter.go_to(scratch.work0);
}

}  // namespace bflang
