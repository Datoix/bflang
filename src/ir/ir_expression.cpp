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
    // Two-cell operands compare through the pair helpers.
    if (holds_uint16(*expression.left) || holds_uint16(*expression.right)) {
        return eval_uint16_compare(expression, dest_cell);
    }
    const bool ordering =
        expression.kind == ExpressionKind::Less ||
        expression.kind == ExpressionKind::LessEqual ||
        expression.kind == ExpressionKind::Greater ||
        expression.kind == ExpressionKind::GreaterEqual;
    if (ordering && (!is_uint8_operand(*expression.left) ||
                     !is_uint8_operand(*expression.right))) {
        emit_error("ordering compares require uint8 operands");
        return false;
    }
    if (!eval_into(*expression.left, scratch.work0)) {
        return false;
    }
    if (!eval_into(*expression.right, scratch.work1)) {
        return false;
    }
    switch (expression.kind) {
        case ExpressionKind::Equal:
            emitter.subtract_into(scratch.work1, scratch.work0);
            is_zero_into(scratch.work0, dest_cell);
            return true;
        case ExpressionKind::NotEqual:
            emitter.subtract_into(scratch.work1, scratch.work0);
            is_zero_into(scratch.work0, dest_cell);
            invert_bool(dest_cell);
            return true;
        case ExpressionKind::Less:
            less_than_into(scratch.work0, scratch.work1, dest_cell);
            return true;
        case ExpressionKind::Greater:
            less_than_into(scratch.work1, scratch.work0, dest_cell);
            return true;
        case ExpressionKind::LessEqual:
            less_than_into(scratch.work1, scratch.work0, dest_cell);
            invert_bool(dest_cell);
            return true;
        case ExpressionKind::GreaterEqual:
            less_than_into(scratch.work0, scratch.work1, dest_cell);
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

        // A two-cell operand cannot be combined in a byte context.
        if (holds_uint16(left) || holds_uint16(right)) {
            emit_error("uint16 arithmetic requires a uint16 destination");
            return false;
        }

        if (is_numeric_literal(left.kind) && is_numeric_literal(right.kind)) {
            const std::uint8_t value =
                subtract ? static_cast<std::uint8_t>(left.value -
                                                     right.value)
                         : static_cast<std::uint8_t>(left.value +
                                                     right.value);
            emitter.set_immediate(dest_cell, value);
            return true;
        }

        if (!eval_into(left, dest_cell)) {
            return false;
        }
        if (is_numeric_literal(right.kind)) {
            emitter.go_to(dest_cell);
            if (subtract) {
                emitter.sub_immediate(right.value);
            } else {
                emitter.add_immediate(right.value);
            }
            return true;
        }
        if (!eval_into(right, scratch.work0)) {
            return false;
        }
        if (subtract) {
            emitter.subtract_into(scratch.work0, dest_cell);
        } else {
            emitter.add_cell(scratch.work0, dest_cell);
        }
        return true;
    }

[[nodiscard]] bool LoweringContext::eval_mul(const Expression& expression,
                                std::size_t dest_cell) {
        const Expression& left = *expression.left;
        const Expression& right = *expression.right;

        if (is_numeric_literal(left.kind) && is_numeric_literal(right.kind)) {
            emitter.set_immediate(dest_cell,
                          static_cast<std::uint8_t>(left.value *
                                                    right.value));
            return true;
        }

        const std::size_t product = arith_dest_cell(dest_cell);
        if (!eval_into(left, product)) {
            return false;
        }
        emitter.copy_cell(product, scratch.arith_counter);  // before RHS eval clobbers product
        if (!load_uint8(right, scratch.arith_operand)) {
            return false;
        }

        emitter.set_immediate(product, 0);
        emitter.go_to(scratch.arith_counter);
        emitter.loop_open();
        emitter.add_cell(scratch.arith_operand, product);
        emitter.go_to(scratch.arith_counter);
        emitter.sub_immediate(1);
        emitter.loop_close();

        if (product != dest_cell) {
            emitter.copy_cell(product, dest_cell);
        }
        return true;
    }

[[nodiscard]] bool LoweringContext::eval_div_or_mod(const Expression& expression,
                                       std::size_t dest_cell, bool modulo) {
        const Expression& left = *expression.left;
        const Expression& right = *expression.right;

        if (is_numeric_literal(right.kind) && right.value == 0) {
            emit_error("division by zero");
            return false;
        }

        if (is_numeric_literal(left.kind) && is_numeric_literal(right.kind)) {
            const std::uint8_t value =
                modulo ? static_cast<std::uint8_t>(left.value %
                                                   right.value)
                       : static_cast<std::uint8_t>(left.value /
                                                   right.value);
            emitter.set_immediate(dest_cell, value);
            return true;
        }

        const std::size_t quot = arith_dest_cell(dest_cell);
        if (!eval_into(left, quot)) {
            return false;
        }
        emitter.copy_cell(quot, scratch.arith_counter);
        if (!load_uint8(right, scratch.arith_operand)) {
            return false;
        }
        emitter.set_immediate(quot, 0);

        emitter.set_immediate(scratch.division_latch, 1);
        emitter.go_to(scratch.division_latch);
        emitter.loop_open();
        emit_division_iteration(quot);
        emitter.go_to(scratch.division_latch);
        emitter.loop_close();

        if (modulo) {
            emitter.copy_cell(scratch.arith_counter, dest_cell);
        } else if (quot != dest_cell) {
            emitter.copy_cell(quot, dest_cell);
        }
        return true;
    }

void LoweringContext::take_lowest_bit_and_halve(std::size_t value_cell,
                                                std::size_t bit_cell) {
    // Count `value_cell` down by ones while toggling `bit_cell`; every second
    // tick advances work1 (the half). Ends with LSB in bit_cell and value/2 in
    // value_cell. Scratch: work1, zero_probe, secondary_arm.
    emitter.set_immediate(bit_cell, 0);
    emitter.set_immediate(scratch.work1, 0);
    emitter.go_to(value_cell);
    emitter.loop_open();
    emitter.sub_immediate(1);
    invert_bool(bit_cell);
    emitter.copy_cell(bit_cell, scratch.zero_probe);
    is_zero_into(scratch.zero_probe, scratch.secondary_arm);
    emitter.go_to(scratch.secondary_arm);
    emitter.loop_open();
    emitter.clear();
    emitter.go_to(scratch.work1);
    emitter.add_immediate(1);
    emitter.go_to(scratch.secondary_arm);
    emitter.loop_close();
    emitter.go_to(value_cell);
    emitter.loop_close();
    emitter.copy_cell(scratch.work1, value_cell);
}

bool LoweringContext::combine_bitwise_bits(ExpressionKind kind) {
    // Left bit in index_flag, right bit in work0; leave combined 0/1 in work0.
    switch (kind) {
        case ExpressionKind::BitAnd: {
            // work0 = index_flag ? work0 : 0
            emitter.set_immediate(scratch.secondary_arm, 0);
            emitter.go_to(scratch.index_flag);
            emitter.loop_open();
            emitter.clear();
            emitter.copy_cell(scratch.work0, scratch.secondary_arm);
            emitter.go_to(scratch.index_flag);
            emitter.loop_close();
            emitter.copy_cell(scratch.secondary_arm, scratch.work0);
            return true;
        }
        case ExpressionKind::BitOr: {
            // work0 = index_flag | work0
            emitter.copy_cell(scratch.index_flag, scratch.secondary_arm);
            emitter.go_to(scratch.work0);
            emitter.loop_open();
            emitter.clear();
            emitter.set_immediate(scratch.secondary_arm, 1);
            emitter.go_to(scratch.work0);
            emitter.loop_close();
            emitter.copy_cell(scratch.secondary_arm, scratch.work0);
            return true;
        }
        case ExpressionKind::BitXor: {
            // work0 = index_flag XOR work0
            emitter.copy_cell(scratch.index_flag, scratch.secondary_arm);
            emitter.go_to(scratch.work0);
            emitter.loop_open();
            emitter.clear();
            invert_bool(scratch.secondary_arm);
            emitter.go_to(scratch.work0);
            emitter.loop_close();
            emitter.copy_cell(scratch.secondary_arm, scratch.work0);
            return true;
        }
        default:
            return false;
    }
}

void LoweringContext::add_bit_weight_if_set(std::size_t weight_cell) {
    emitter.go_to(scratch.work0);
    emitter.loop_open();
    emitter.clear();
    emitter.add_cell(weight_cell, scratch.bit_acc);
    emitter.go_to(scratch.work0);
    emitter.loop_close();
}

[[nodiscard]] bool LoweringContext::eval_bitwise(const Expression& expression,
                                                 std::size_t dest_cell) {
    const Expression& left = *expression.left;
    const Expression& right = *expression.right;

    if (is_numeric_literal(left.kind) && is_numeric_literal(right.kind)) {
        std::uint8_t value = 0;
        switch (expression.kind) {
            case ExpressionKind::BitAnd:
                value = static_cast<std::uint8_t>(left.value &
                                                  right.value);
                break;
            case ExpressionKind::BitOr:
                value = static_cast<std::uint8_t>(left.value |
                                                 right.value);
                break;
            case ExpressionKind::BitXor:
                value = static_cast<std::uint8_t>(left.value ^
                                                  right.value);
                break;
            default:
                return false;
        }
        emitter.set_immediate(dest_cell, value);
        return true;
    }

    // Rebuild the byte bit-by-bit into bit_acc (safe if dest aliases scratches).
    if (!eval_into(left, scratch.bit_acc)) {
        return false;
    }
    emitter.copy_cell(scratch.bit_acc, scratch.arith_counter);
    if (!load_uint8(right, scratch.arith_operand)) {
        return false;
    }
    emitter.set_immediate(scratch.bit_acc, 0);

    for (int bit = 0; bit < 8; ++bit) {
        take_lowest_bit_and_halve(scratch.arith_counter, scratch.index_flag);
        take_lowest_bit_and_halve(scratch.arith_operand, scratch.work0);
        if (!combine_bitwise_bits(expression.kind)) {
            return false;
        }
        emitter.set_immediate(scratch.division_latch,
                      static_cast<std::uint8_t>(1u << bit));
        add_bit_weight_if_set(scratch.division_latch);
    }

    emitter.copy_cell(scratch.bit_acc, dest_cell);
    return true;
}

bool LoweringContext::fold_shift_literals(ExpressionKind kind,
                                          const Expression& left,
                                          const Expression& right,
                                          std::size_t dest_cell) {
    if (!is_numeric_literal(left.kind) || !is_numeric_literal(right.kind)) {
        return false;
    }
    const std::uint8_t amount = right.value;
    std::uint8_t value = 0;
    if (amount < 8) {
        if (kind == ExpressionKind::ShiftLeft) {
            value = static_cast<std::uint8_t>(left.value << amount);
        } else if (kind == ExpressionKind::ShiftRight) {
            value = static_cast<std::uint8_t>(left.value >> amount);
        } else {
            return false;
        }
    }
    emitter.set_immediate(dest_cell, value);
    return true;
}

void LoweringContext::shift_left_one(std::size_t value_cell) {
    emitter.copy_cell(value_cell, scratch.work0);
    emitter.add_cell(scratch.work0, value_cell);
}

void LoweringContext::shift_right_one(std::size_t value_cell) {
    take_lowest_bit_and_halve(value_cell, scratch.work0);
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
    if (!load_uint8(right, scratch.arith_counter)) {
        return false;
    }

    emitter.go_to(scratch.arith_counter);
    emitter.loop_open();
    emitter.sub_immediate(1);
    if (expression.kind == ExpressionKind::ShiftLeft) {
        shift_left_one(value_cell);
    } else {
        shift_right_one(value_cell);
    }
    emitter.go_to(scratch.arith_counter);
    emitter.loop_close();

    if (value_cell != dest_cell) {
        emitter.copy_cell(value_cell, dest_cell);
    }
    return true;
}

bool LoweringContext::eval_bit_not(const Expression& expression,
                                   std::size_t dest_cell) {
    const Expression& operand = *expression.right;
    if (is_numeric_literal(operand.kind)) {
        emitter.set_immediate(dest_cell,
                      static_cast<std::uint8_t>(~operand.value));
        return true;
    }
    if (!eval_into(operand, dest_cell)) {
        return false;
    }
    // dest = 255 - dest (uint8 ones' complement). Park operand in work1 first —
    // dest may be work0.
    emitter.copy_cell(dest_cell, scratch.work1);
    emitter.set_immediate(scratch.work0, 255);
    emitter.subtract_into(scratch.work1, scratch.work0);
    emitter.copy_cell(scratch.work0, dest_cell);
    return true;
}

[[nodiscard]] bool LoweringContext::eval_and(const Expression& expression,
                                std::size_t dest_cell) {
        if (!eval_into(*expression.left, dest_cell)) {
            return false;
        }

        // scratch.secondary_arm = (left != 0); dest cleared
        emitter.set_immediate(scratch.secondary_arm, 0);
        emitter.go_to(dest_cell);
        emitter.loop_open();
        emitter.clear();
        emitter.set_immediate(scratch.secondary_arm, 1);
        emitter.go_to(dest_cell);
        emitter.loop_close();

        emitter.go_to(scratch.secondary_arm);
        emitter.loop_open();
        emitter.clear();
        if (!eval_into(*expression.right, dest_cell)) {
            return false;
        }
        emitter.go_to(scratch.secondary_arm);
        emitter.loop_close();
        return true;
    }

[[nodiscard]] bool LoweringContext::eval_or(const Expression& expression,
                               std::size_t dest_cell) {
        if (!eval_into(*expression.left, dest_cell)) {
            return false;
        }

        // scratch.secondary_arm = (left == 0)
        emitter.copy_cell(dest_cell, scratch.zero_probe);
        is_zero_into(scratch.zero_probe, scratch.secondary_arm);

        emitter.go_to(scratch.secondary_arm);
        emitter.loop_open();
        emitter.clear();
        if (!eval_into(*expression.right, dest_cell)) {
            return false;
        }
        emitter.go_to(scratch.secondary_arm);
        emitter.loop_close();
        return true;
    }

[[nodiscard]] bool LoweringContext::load_index_countdown(const Expression& index) {
    if (index.kind == ExpressionKind::Index) {
        // The scans own `index_lo` / `index_hi`, so an index expression that
        // indexes another array would clobber the countdown mid-scan.
        emit_error("nested array index is not supported");
        return false;
    }
    // Byte indices zero-extend; uint16 indices copy.
    return eval_into_as(index, scratch.index_lo, TypeName::Uint16);
}

bool LoweringContext::index_needs_wide_scan(const Expression& index,
                                            std::size_t length) const {
    // A uint16 index needs the wide scan even in a small array; a byte index
    // only needs it when the array itself exceeds 256 cells.
    return length > 255 || holds_uint16(index);
}

bool LoweringContext::eval_index(const Expression& expression,
                                 std::size_t dest_cell) {
    const auto binding = lookup_binding(expression.name);
    if (!binding) {
        return false;
    }
    if (!binding->is_array) {
        emit_error("index requires an array");
        return false;
    }
    if (!expression.left) {
        return false;
    }
    const Expression& index = *expression.left;
    if (index.kind == ExpressionKind::Index) {
        // Both scans own the index scratch cells, so a nested index would
        // clobber the offset mid-scan.
        emit_error("nested array index is not supported");
        return false;
    }
    if (is_numeric_literal(index.kind)) {
        if (index.value >= binding->length) {
            emit_error("array index out of bounds");
            return false;
        }
        emitter.copy_cell(binding->cell + 2 + kArrayStride * index.value, dest_cell);
        return true;
    }
    if (!index_needs_wide_scan(index, binding->length)) {
        // Walk to element `i` instead of unrolling a block per cell
        // (`docs/o1-indexing.md`). Layout: wall, pad, then 3 cells per element
        // (data, countdown/breadcrumb, carry). Offsets below match the verified
        // fragments: the count shrinks by one per element and dies on element i,
        // leaving 1s behind; the return walk consumes those and stops on the
        // wall, which is a known cell again.
        if (!eval_into(index, scratch.index_lo)) {
            return false;
        }
        // Clamp an out-of-range index onto the guard element, so a read there
        // sees 0 and a store is discarded (the documented OOB contract). Skip it
        // when the source has already proven the index is in range.
        if (bounds_check) {
        emitter.set_immediate(scratch.work1,
                              static_cast<std::uint8_t>(binding->length));
        emitter.copy_cell(scratch.index_lo, scratch.index_hi);
        less_than_into(scratch.index_hi, scratch.work1, scratch.index_flag);
        emitter.set_immediate(scratch.work1, 1);
        emitter.go_to(scratch.index_flag);
        emitter.loop_open();
        emitter.set_immediate(scratch.work1, 0);
        emitter.go_to(scratch.index_flag);
        emitter.clear();
        emitter.loop_close();
        emitter.go_to(scratch.work1);
        emitter.loop_open();
        emitter.set_immediate(scratch.index_lo,
                              static_cast<std::uint8_t>(binding->length));
        emitter.go_to(scratch.work1);
        emitter.clear();
        emitter.loop_close();
        }
        const std::size_t wall = binding->cell;
        const std::size_t count0 = binding->cell + 3;
        const std::size_t carry0 = binding->cell + 4;
        emitter.set_immediate(dest_cell, 0);
        emitter.copy_cell(scratch.index_lo, count0);  // seed C_0 = index
        emitter.go_to(count0);
        emitter.walk_begin(count0);

        // out: [-[- >>>+ <<<] + >>>]
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_right(3);
        emitter.rel_add(1);
        emitter.rel_move_left(3);
        emitter.rel_loop_close();
        emitter.rel_add(1);
        emitter.rel_move_right(3);
        emitter.rel_loop_close();

        // D_i -> X_i without destroying D_i (C_i is free): <[- >+ >+ < <] >[- <+ >] >
        emitter.rel_move_left(1);
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_right(1);
        emitter.rel_add(1);
        emitter.rel_move_right(1);
        emitter.rel_add(1);
        emitter.rel_move_left(2);
        emitter.rel_loop_close();
        emitter.rel_move_right(1);
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_left(1);
        emitter.rel_add(1);
        emitter.rel_move_right(1);
        emitter.rel_loop_close();
        emitter.rel_move_right(1);

        // home: <<<< [- >>>> [- <<<+ >>>] <<<<<<<]
        emitter.rel_move_left(4);
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_right(4);
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_left(3);
        emitter.rel_add(1);
        emitter.rel_move_right(3);
        emitter.rel_loop_close();
        emitter.rel_move_left(7);
        emitter.rel_loop_close();

        emitter.walk_end(wall);
        emitter.copy_cell(carry0, dest_cell);
        // The carry lane must be zero at rest, or the next walk's home pass
        // would add its value into this leftover.
        emitter.set_immediate(carry0, 0);
        return true;
    }
    if (!load_index_countdown(index)) {
        return false;
    }
    // Wide path: count the index down across the array. The countdown hits zero
    // exactly at the requested offset, so a runtime index past the end selects
    // nothing and `dest_cell` stays 0 (out-of-range reads are undefined).
    // Cost is O(N) instructions per access.
    emitter.set_immediate(dest_cell, 0);
    for (std::size_t offset = 0; offset < binding->length; ++offset) {
        zero_uint16_into(scratch.index_lo, scratch.index_flag);
        emitter.go_to(scratch.index_flag);
        emitter.loop_open();
        emitter.copy_cell(binding->cell + 2 + kArrayStride * offset, dest_cell);
        emitter.go_to(scratch.index_flag);
        emitter.clear();
        emitter.loop_close();
        if (offset + 1 < binding->length) {
            decrement_uint16(scratch.index_lo);
        }
    }
    return true;
}

[[nodiscard]] bool LoweringContext::store_index(const std::string& name,
                                  const Expression& index,
                                  const Expression& value) {
    // The value gets its own cell: `copy_temp` belongs to CopyCell, and the
    // index scans reuse `work1` / `work2`.
    if (!eval_into(value, scratch.work0)) {
        return false;
    }
    return store_index_from_cell(name, index, scratch.work0);
}

[[nodiscard]] bool LoweringContext::store_index_from_cell(
    const std::string& name, const Expression& index, std::size_t value_cell) {
    const auto binding = lookup_binding(name);
    if (!binding) {
        return false;
    }
    if (!binding->is_array) {
        emit_error("index requires an array");
        return false;
    }
    if (!binding->is_mutable) {
        emit_error("cannot assign to immutable variable");
        return false;
    }
    if (index.kind == ExpressionKind::Index) {
        emit_error("nested array index is not supported");
        return false;
    }
    if (is_numeric_literal(index.kind)) {
        if (index.value >= binding->length) {
            emit_error("array index out of bounds");
            return false;
        }
        emitter.copy_cell(value_cell, binding->cell + 2 + kArrayStride * index.value);
        return true;
    }
    emitter.copy_cell(value_cell, scratch.index_value);
    if (!index_needs_wide_scan(index, binding->length)) {
        // Same walk as `eval_index`, but the value rides outward in the carry
        // lane and is deposited on element i (`docs/o1-indexing.md`).
        if (!eval_into(index, scratch.index_lo)) {
            return false;
        }
        // Clamp an out-of-range index onto the guard element, so a read there
        // sees 0 and a store is discarded (the documented OOB contract). Skip it
        // when the source has already proven the index is in range.
        if (bounds_check) {
        emitter.set_immediate(scratch.work1,
                              static_cast<std::uint8_t>(binding->length));
        emitter.copy_cell(scratch.index_lo, scratch.index_hi);
        less_than_into(scratch.index_hi, scratch.work1, scratch.index_flag);
        emitter.set_immediate(scratch.work1, 1);
        emitter.go_to(scratch.index_flag);
        emitter.loop_open();
        emitter.set_immediate(scratch.work1, 0);
        emitter.go_to(scratch.index_flag);
        emitter.clear();
        emitter.loop_close();
        emitter.go_to(scratch.work1);
        emitter.loop_open();
        emitter.set_immediate(scratch.index_lo,
                              static_cast<std::uint8_t>(binding->length));
        emitter.go_to(scratch.work1);
        emitter.clear();
        emitter.loop_close();
        }
        const std::size_t wall = binding->cell;
        const std::size_t count0 = binding->cell + 3;
        const std::size_t carry0 = binding->cell + 4;
        emitter.copy_cell(scratch.index_lo, count0);   // seed C_0 = index
        emitter.copy_cell(scratch.index_value, carry0);  // value into X_0
        emitter.go_to(count0);
        emitter.walk_begin(count0);

        // out, carrying the value: [-[- >>>+ <<<] + > [- <<<+ >>>] >>]
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_right(3);
        emitter.rel_add(1);
        emitter.rel_move_left(3);
        emitter.rel_loop_close();
        emitter.rel_add(1);
        emitter.rel_move_right(1);  // -> X_k
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_right(3);  // X_k -> X_{k+1}
        emitter.rel_add(1);
        emitter.rel_move_left(3);
        emitter.rel_loop_close();
        emitter.rel_move_right(2);  // -> C_{k+1}
        emitter.rel_loop_close();

        // deposit on element i: overwrite D_i from X_i
        emitter.rel_move_right(1);  // -> X_i
        emitter.rel_move_left(2);   // -> D_i
        emitter.rel_clear();
        emitter.rel_move_right(2);  // -> X_i
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_left(2);
        emitter.rel_add(1);
        emitter.rel_move_right(2);
        emitter.rel_loop_close();

        // home: same breadcrumb walk as the load
        emitter.rel_move_left(4);
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_right(4);
        emitter.rel_loop_open();
        emitter.rel_sub(1);
        emitter.rel_move_left(3);
        emitter.rel_add(1);
        emitter.rel_move_right(3);
        emitter.rel_loop_close();
        emitter.rel_move_left(7);
        emitter.rel_loop_close();

        emitter.walk_end(wall);
        // Discard anything an out-of-range store put on the guard element, so
        // the contract stays "store dropped" (and a later OOB read sees 0).
        emitter.set_immediate(binding->cell + 2 + kArrayStride * binding->length,
                              0);
        return true;
    }
    if (!load_index_countdown(index)) {
        return false;
    }
    for (std::size_t offset = 0; offset < binding->length; ++offset) {
        zero_uint16_into(scratch.index_lo, scratch.index_flag);
        emitter.go_to(scratch.index_flag);
        emitter.loop_open();
        emitter.copy_cell(scratch.index_value, binding->cell + 2 + kArrayStride * offset);
        emitter.go_to(scratch.index_flag);
        emitter.clear();
        emitter.loop_close();
        if (offset + 1 < binding->length) {
            decrement_uint16(scratch.index_lo);
        }
    }
    return true;
}

bool LoweringContext::expression_ok(const Expression& expression) {
    switch (expression.kind) {
        case ExpressionKind::IntegerLiteral:
        case ExpressionKind::CharLiteral:
        case ExpressionKind::BoolLiteral:
        case ExpressionKind::Variable:
        case ExpressionKind::Index:
        case ExpressionKind::Call:
            return true;
        case ExpressionKind::ArrayLiteral:
            emit_error("array literal not allowed here");
            return false;
        case ExpressionKind::StringLiteral:
            emit_error("string literal is only valid in print");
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
    // Innermost node wins: expression errors point at the subexpression.
    if (!expression.location.file.empty()) {
        current_location = expression.location;
    }
    if (!expression_ok(expression)) {
        return false;
    }
    switch (expression.kind) {
        case ExpressionKind::IntegerLiteral:
        case ExpressionKind::CharLiteral:
            if (expression.value > 255U) {
                emit_error("integer literal out of range for uint8 (0..255)");
                return false;
            }
            emitter.set_immediate(dest_cell,
                                  static_cast<std::uint8_t>(expression.value));
            return true;
        case ExpressionKind::BoolLiteral:
            emitter.set_immediate(dest_cell, expression.bool_value ? 1 : 0);
            return true;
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
                emit_error("uint16 value requires a uint16 context");
                return false;
            }
            emitter.copy_cell(binding->cell, dest_cell);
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
            // dest = 0 - dest (uint8 wrap). Keep operand in scratch.work1 first —
            // dest may be scratch.work0.
            emitter.copy_cell(dest_cell, scratch.work1);
            emitter.set_immediate(scratch.work0, 0);
            emitter.subtract_into(scratch.work1, scratch.work0);
            emitter.copy_cell(scratch.work0, dest_cell);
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
        case ExpressionKind::StringLiteral:
            // A string only ever reaches lowering as a `print` operand, where
            // `lower_print` handles it; `expression_ok` has already rejected
            // any other use with a location.
            return false;
    }
    return false;
}


}  // namespace bflang
