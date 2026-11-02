/// @file ir_statement.cpp
#include <functional>
#include "bflang/ir/lowering.hpp"

#include <functional>
#include <utility>

namespace bflang {

[[nodiscard]] bool LoweringContext::lower_assignment(const Statement& statement) {
        if (statement.is_indexed) {
            return store_index(statement.name, statement.index,
                               statement.expression);
        }
        const auto binding = lookup_binding(statement.name);
        if (!binding) {
            return false;
        }
        if (binding->is_array) {
            emit_error("cannot assign to whole array");
            return false;
        }
        if (!binding->is_mutable) {
            emit_error("cannot assign to immutable variable");
            return false;
        }
        return eval_into_as(statement.expression, binding->cell,
                            binding->type);
    }

[[nodiscard]] bool LoweringContext::lower_declaration(const Statement& statement) {
        const auto binding = lookup_binding(statement.name);
        if (!binding) {
            emit_error("internal: undeclared local");
            return false;
        }
        if (binding->is_array) {
            if (statement.expression.kind != ExpressionKind::ArrayLiteral) {
                emit_error("array declaration requires an array literal");
                return false;
            }
            if (statement.expression.elements.size() != binding->length) {
                emit_error("array literal length mismatch");
                return false;
            }
            // Wall (cell) and pad (cell + 1) must be zero: the return walk
            // stops on the wall, which is how the pointer becomes static again.
            emitter.set_immediate(binding->cell, 0);
            emitter.set_immediate(binding->cell + 1, 0);
            for (std::size_t i = 0; i < binding->length; ++i) {
                if (!eval_into(statement.expression.elements[i],
                               binding->cell + 2 + kArrayStride * i)) {
                    return false;
                }
                // Lanes must be zero at rest: the walk relies on it.
                emitter.set_immediate(binding->cell + 2 + kArrayStride * i + 1, 0);
                emitter.set_immediate(binding->cell + 2 + kArrayStride * i + 2, 0);
            }
            // The guard element (index `length`) must be clean too: an
            // out-of-range access walks onto it.
            emitter.set_immediate(
                binding->cell + 2 + kArrayStride * binding->length + 1, 0);
            emitter.set_immediate(
                binding->cell + 2 + kArrayStride * binding->length + 2, 0);
            return true;
        }
        if (statement.type != TypeName::Uint8 &&
            statement.type != TypeName::Uint16 &&
            statement.type != TypeName::Bool) {
            emit_error("only uint8, uint16, and bool locals are supported");
            return false;
        }
        return eval_into_as(statement.expression, binding->cell,
                            binding->type);
    }

bool LoweringContext::lower_while(
    const Expression& condition, const std::vector<Statement>& body,
    const std::function<bool()>* after_body) {
    if (inside_stack_function) {
        return lower_while_on_stack(condition, body, after_body);
    }
    return lower_while_with_loops(condition, body, after_body);
}

bool LoweringContext::lower_while_on_stack(
    const Expression& condition, const std::vector<Statement>& body,
    const std::function<bool()>* after_body) {
    const std::size_t header_block = frames.allocate_block_id();
    const std::size_t body_block = frames.allocate_block_id();
    const std::size_t exit_block = frames.allocate_block_id();

    frames.set_next_dispatch_block(header_block);
    frames.end_block();

    frames.begin_block(header_block);
    if (!eval_into(condition, scratch.condition_cell)) {
        return false;
    }
    frames.branch_on_condition_cell(body_block, exit_block);
    frames.end_block();

    frames.begin_block(body_block);
    ++loop_depth;
    if (!lower_statements(body)) {
        --loop_depth;
        return false;
    }
    --loop_depth;

    // Default: back to header. break_flag redirects to exit.
    frames.set_next_dispatch_block(header_block);
    emitter.go_to(scratch.break_flag);
    emitter.loop_open();
    frames.set_next_dispatch_block(exit_block);
    emitter.set_immediate(scratch.continue_flag, 0);
    emitter.go_to(scratch.break_flag);
    emitter.clear();
    emitter.loop_close();

    // for-step only when still continuing to the header.
    emitter.copy_cell(tape.fn_id_cell, scratch.work0);
    emitter.go_to(scratch.work0);
    emitter.sub_immediate(static_cast<std::uint8_t>(header_block));
    is_zero_into(scratch.work0, scratch.work1);
    emitter.go_to(scratch.work1);
    emitter.loop_open();
    if (after_body != nullptr && !(*after_body)()) {
        return false;
    }
    emitter.set_immediate(scratch.continue_flag, 0);
    emitter.go_to(scratch.work1);
    emitter.clear();
    emitter.loop_close();
    frames.end_block();

    frames.begin_block(exit_block);
    emitter.set_immediate(scratch.break_flag, 0);
    emitter.set_immediate(scratch.continue_flag, 0);
    return true;
}

bool LoweringContext::lower_while_with_loops(
    const Expression& condition, const std::vector<Statement>& body,
    const std::function<bool()>* after_body) {
    if (!eval_into(condition, scratch.condition_cell)) {
        return false;
    }
    emitter.go_to(scratch.condition_cell);
    emitter.loop_open();
    ++loop_depth;
    if (!lower_statements(body)) {
        --loop_depth;
        return false;
    }
    --loop_depth;

    // break_flag: clear cond (exit). Else (incl. continue): step + re-eval.
    emitter.set_immediate(scratch.secondary_arm, 1);
    emitter.go_to(scratch.break_flag);
    emitter.loop_open();
    emitter.set_immediate(scratch.secondary_arm, 0);
    emitter.set_immediate(scratch.condition_cell, 0);
    emitter.set_immediate(scratch.continue_flag, 0);
    emitter.go_to(scratch.break_flag);
    emitter.clear();
    emitter.loop_close();

    emitter.go_to(scratch.secondary_arm);
    emitter.loop_open();
    if (after_body != nullptr && !(*after_body)()) {
        return false;
    }
    if (!eval_into(condition, scratch.condition_cell)) {
        return false;
    }
    emitter.set_immediate(scratch.continue_flag, 0);
    emitter.go_to(scratch.secondary_arm);
    emitter.clear();
    emitter.loop_close();

    emitter.go_to(scratch.condition_cell);
    emitter.loop_close();
    return true;
}

bool LoweringContext::lower_if(const Statement& statement) {
    if (inside_stack_function) {
        return lower_if_on_stack(statement);
    }
    return lower_if_with_loops(statement);
}

bool LoweringContext::lower_if_on_stack(const Statement& statement) {
    // Branch via dispatch blocks so a recursive call inside an arm does not
    // split a Brainfuck `[` / `]` across blocks.
    if (!eval_into(statement.condition, scratch.condition_cell)) {
        return false;
    }
    const std::size_t then_block = frames.allocate_block_id();
    const std::size_t else_block = frames.allocate_block_id();
    const std::size_t join_block = frames.allocate_block_id();

    frames.branch_on_condition_cell(then_block, else_block);
    frames.end_block();

    frames.begin_block(then_block);
    if (!lower_statements(statement.then_body)) {
        return false;
    }
    frames.set_next_dispatch_block(join_block);
    frames.end_block();

    frames.begin_block(else_block);
    if (!lower_statements(statement.else_body)) {
        return false;
    }
    frames.set_next_dispatch_block(join_block);
    frames.end_block();

    frames.begin_block(join_block);
    return true;
}

bool LoweringContext::lower_if_with_loops(const Statement& statement) {
    if (!eval_into(statement.condition, scratch.condition_cell)) {
        return false;
    }
    emitter.set_immediate(scratch.secondary_arm, 1);
    emitter.go_to(scratch.condition_cell);
    emitter.loop_open();
    emitter.set_immediate(scratch.secondary_arm, 0);
    if (!lower_statements(statement.then_body)) {
        return false;
    }
    emitter.go_to(scratch.condition_cell);
    emitter.clear();
    emitter.loop_close();

    emitter.go_to(scratch.secondary_arm);
    emitter.loop_open();
    if (!lower_statements(statement.else_body)) {
        return false;
    }
    emitter.go_to(scratch.secondary_arm);
    emitter.clear();
    emitter.loop_close();
    return true;
}

[[nodiscard]] bool LoweringContext::lower_for(const Statement& statement) {
        if (!lower_declaration(statement)) {
            return false;
        }
        std::function<bool()> step = [&] {
            const auto binding = lookup_binding(statement.step_name);
            if (!binding) {
                return false;
            }
            if (binding->is_array || !binding->is_mutable) {
                emit_error("cannot assign to immutable variable");
                return false;
            }
            return eval_into(statement.step_expression, binding->cell);
        };
        return lower_while(statement.condition, statement.then_body, &step);
    }

[[nodiscard]] bool LoweringContext::lower_print(const Statement& statement) {
        // A string literal is lowered inline: one `set_immediate` + output per
        // byte, so there is no string type and no runtime loop.
        if (statement.expression.kind == ExpressionKind::StringLiteral) {
            for (const char glyph : statement.expression.text) {
                emitter.set_immediate(scratch.work0,
                                      static_cast<std::uint8_t>(glyph));
                emitter.emit(IrInstruction{IrInstructionKind::OutputCell,
                                           scratch.work0, 0, 0});
            }
            return true;
        }
        // A pair prints as decimal text rather than one raw byte: a `uint16`
        // has no single byte to hand to output.
        if (holds_uint16(statement.expression)) {
            if (!eval_into_as(statement.expression, scratch.u16_left_lo,
                              TypeName::Uint16)) {
                return false;
            }
            print_uint16(scratch.u16_left_lo);
            return true;
        }
        if (!eval_into(statement.expression, scratch.work0)) {
            return false;
        }
        emitter.emit(IrInstruction{IrInstructionKind::OutputCell, scratch.work0, 0, 0});
        return true;
    }

[[nodiscard]] bool LoweringContext::lower_read(const Statement& statement) {
        const auto binding = lookup_binding(statement.name);
        if (!binding) {
            return false;
        }
        if (statement.is_indexed) {
            if (!binding->is_array) {
                emit_error("index requires an array");
                return false;
            }
            if (!binding->is_mutable) {
                emit_error("cannot read into immutable variable");
                return false;
            }
            // Straight into the value temp, then the normal store path: `read`
            // is the only producer that needs no expression evaluation.
            emitter.emit(IrInstruction{IrInstructionKind::InputCell, 0,
                                       scratch.work0, 0});
            return store_index_from_cell(statement.name, statement.index,
                                         scratch.work0);
        }
        if (binding->is_array) {
            emit_error("read requires a mut uint8 variable");
            return false;
        }
        if (!binding->is_mutable) {
            emit_error("cannot read into immutable variable");
            return false;
        }
        if (binding->type != TypeName::Uint8) {
            emit_error("read requires a mut uint8 variable");
            return false;
        }
        emitter.emit(IrInstruction{IrInstructionKind::InputCell, 0, binding->cell, 0});
        return true;
    }

[[nodiscard]] bool LoweringContext::lower_break() {
        if (loop_depth == 0) {
            emit_error("break outside of loop");
            return false;
        }
        emitter.set_immediate(scratch.break_flag, 1);
        return true;
    }

[[nodiscard]] bool LoweringContext::lower_continue() {
        if (loop_depth == 0) {
            emit_error("continue outside of loop");
            return false;
        }
        emitter.set_immediate(scratch.continue_flag, 1);
        return true;
    }

/// Gate one statement: run only when break_flag and continue_flag are both clear.
bool LoweringContext::lower_statement_unless_skipped(const Statement& statement) {
    emitter.set_immediate(scratch.statement_gate, 1);

    emitter.copy_cell(scratch.break_flag, scratch.zero_probe);
    emitter.go_to(scratch.zero_probe);
    emitter.loop_open();
    emitter.set_immediate(scratch.statement_gate, 0);
    emitter.go_to(scratch.zero_probe);
    emitter.clear();
    emitter.loop_close();

    emitter.copy_cell(scratch.continue_flag, scratch.zero_probe);
    emitter.go_to(scratch.zero_probe);
    emitter.loop_open();
    emitter.set_immediate(scratch.statement_gate, 0);
    emitter.go_to(scratch.zero_probe);
    emitter.clear();
    emitter.loop_close();

    emitter.go_to(scratch.statement_gate);
    emitter.loop_open();
    emitter.clear();
    if (!lower_statement(statement)) {
        return false;
    }
    emitter.go_to(scratch.statement_gate);
    emitter.loop_close();
    return true;
}

bool LoweringContext::lower_statements(const std::vector<Statement>& statements) {
    for (const Statement& statement : statements) {
        // Inside a loop, skip remaining body work after break/continue.
        if (loop_depth > 0) {
            if (!lower_statement_unless_skipped(statement)) {
                return false;
            }
        } else if (!lower_statement(statement)) {
            return false;
        }
    }
    return true;
}

bool LoweringContext::lower_statement(const Statement& statement) {
    if (!statement.location.file.empty()) {
        current_location = statement.location;
    }
    switch (statement.kind) {
        case StatementKind::Declaration:
            return lower_declaration(statement);
        case StatementKind::Assignment:
            return lower_assignment(statement);
        case StatementKind::If:
            return lower_if(statement);
        case StatementKind::While:
            return lower_while(statement.condition, statement.then_body);
        case StatementKind::For:
            return lower_for(statement);
        case StatementKind::Print:
            return lower_print(statement);
        case StatementKind::Read:
            return lower_read(statement);
        case StatementKind::Break:
            return lower_break();
        case StatementKind::Continue:
            return lower_continue();
        case StatementKind::ExpressionStatement:
            return lower_call_binding(statement.expression, scratch.copy_temp,
                                      true);
    }
    return false;
}

// =============================================================================
// Layout planning (no emit)
// =============================================================================


}  // namespace bflang
