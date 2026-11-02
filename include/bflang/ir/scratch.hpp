#pragma once

/// @file scratch.hpp
/// Compiler temporaries on the tape: named cells the lowering reuses for
/// intermediate values. Source locals never live here.
///
/// These were once fields on `TapeLayout`, numbered by hand (`scratch_base + 7`),
/// which let two features quietly share a cell and clobber each other. A single
/// counter assigns them now, and `assign_scratch_cells` is its only writer.

#include <cstddef>

namespace bflang {

/// Named temporary tape cells, one cell each, allocated contiguously.
///
/// Nested helpers may clobber `work*` / `arith_*`; anything that must survive a
/// nested evaluation belongs in a local, not in here.
struct Scratch {
    std::size_t copy_temp = 0;       ///< CopyCell/AddCell only — do not park values here.
    std::size_t work0 = 0;           ///< General temp (add RHS, compare operand, …).
    std::size_t work1 = 0;           ///< General temp (compare RHS, div copy, …).
    std::size_t work2 = 0;           ///< General temp (is_zero / invert_bool, …).
    std::size_t arith_counter = 0;   ///< Mul loop count / div remainder / bitwise left copy.
    std::size_t arith_operand = 0;   ///< Mul factor / div divisor / bitwise right copy.
    std::size_t division_latch = 0;  ///< Div outer loop; bitwise current bit weight (`1 << bit`).
    std::size_t bit_acc = 0;         ///< Bitwise `&` `|` `^` accumulator (avoids scratch aliases).
    std::size_t condition_cell = 0;  ///< if/while/for condition (0/1).
    std::size_t secondary_arm = 0;   ///< Else / short-circuit / compare / bitwise arm.
    std::size_t zero_probe = 0;      ///< Disposable copy for zero-tests.
    std::size_t break_flag = 0;      ///< Set by break; loop recheck clears condition.
    std::size_t continue_flag = 0;   ///< Set by continue; skip rest of body, then step/recheck.
    std::size_t statement_gate = 0;  ///< 1 while body stmts should still run (not broken/continued).
    std::size_t index_flag = 0;      ///< Match flag in variable-index scan / bitwise left bit.
    std::size_t dispatch_flag = 0;   ///< Nonzero while the call dispatch loop should run.
    // uint16 (two-cell) operands and flags. Kept apart from `work*` and from
    // `arg_park_base`: a parked call argument must survive an operand build.
    std::size_t u16_left_lo = 0;   ///< Left operand lo.
    std::size_t u16_left_hi = 0;   ///< Left operand hi.
    std::size_t u16_right_lo = 0;  ///< Right operand lo.
    std::size_t u16_right_hi = 0;  ///< Right operand hi.
    std::size_t u16_flag_a = 0;    ///< Compare/borrow flag.
    std::size_t u16_flag_b = 0;    ///< Second compare flag.
    std::size_t u16_flag_c = 0;    ///< Third compare flag.
    // Array indexing. Separate from the u16 operand cells so an index
    // expression may itself use the uint16 helpers without clobbering these.
    std::size_t index_value = 0;   ///< Byte being stored by `name[i] = value`.
    std::size_t index_lo = 0;      ///< Remaining index countdown, lo.
    std::size_t index_hi = 0;      ///< Remaining index countdown, hi.
    /// Loop latch for the `uint16` arithmetic loops (mul/div are repeated
    /// add/sub, which need a gate that can be re-armed inside the body).
    std::size_t u16_loop_gate = 0;
    std::size_t u16_scratch_lo = 0;  ///< Internal pair copy (div comparison).
    std::size_t u16_scratch_hi = 0;
    std::size_t u16_work_a_lo = 0;   ///< Multiplicand / divisor snapshot.
    std::size_t u16_work_a_hi = 0;
    std::size_t u16_work_b_lo = 0;   ///< Mul countdown / div remainder.
    std::size_t u16_work_b_hi = 0;
    /// Five decimal digits of a `uint16`, least significant at offset 0.
    std::size_t print_digits_base = 0;
    /// 1 once a non-zero digit has been emitted (leading-zero suppression).
    std::size_t print_started = 0;
    /// Absolute parking for scalar args while saving the active frame.
    std::size_t arg_park_base = 0;
};

/// Assign every cell from `base` upward, in declaration order.
///
/// One counter, so adding a temp cannot reuse or skip a cell. Tests pin the
/// numbering: two features sharing a scratch cell is the bug this prevents.
void assign_scratch_cells(Scratch& scratch, std::size_t base);

}  // namespace bflang
