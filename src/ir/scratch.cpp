/// @file scratch.cpp
/// Scratch cell allocation: one counter, declaration order.

#include "bflang/ir/scratch.hpp"

namespace bflang {

void assign_scratch_cells(Scratch& scratch, std::size_t base) {
    std::size_t next = base;
    scratch.copy_temp = next++;
    scratch.work0 = next++;
    scratch.work1 = next++;
    scratch.work2 = next++;
    scratch.arith_counter = next++;
    scratch.arith_operand = next++;
    scratch.division_latch = next++;
    scratch.bit_acc = next++;
    scratch.condition_cell = next++;
    scratch.secondary_arm = next++;
    scratch.zero_probe = next++;
    scratch.break_flag = next++;
    scratch.continue_flag = next++;
    scratch.statement_gate = next++;
    scratch.index_flag = next++;
    scratch.dispatch_flag = next++;
    scratch.u16_left_lo = next++;
    scratch.u16_left_hi = next++;
    scratch.u16_right_lo = next++;
    scratch.u16_right_hi = next++;
    scratch.u16_flag_a = next++;
    scratch.u16_flag_b = next++;
    scratch.u16_flag_c = next++;
    scratch.index_value = next++;
    scratch.index_lo = next++;
    scratch.index_hi = next++;
    scratch.u16_loop_gate = next++;
    scratch.u16_scratch_lo = next++;
    scratch.u16_scratch_hi = next++;
    scratch.u16_work_a_lo = next++;
    scratch.u16_work_a_hi = next++;
    scratch.u16_work_b_lo = next++;
    scratch.u16_work_b_hi = next++;
    scratch.print_digits_base = next;
    next += 5;  // one cell per decimal digit of a uint16
    scratch.print_started = next++;
    scratch.arg_park_base = next++;
}

}  // namespace bflang
