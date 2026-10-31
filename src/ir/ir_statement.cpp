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
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "cannot assign to whole array");
            return false;
        }
        if (!binding->is_mutable) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "cannot assign to immutable variable");
            return false;
        }
        if (statement.expression.kind == ExpressionKind::Call) {
            return lower_call_binding(statement.expression, binding->cell,
                                      false);
        }
        return eval_into(statement.expression, binding->cell);
    }

[[nodiscard]] bool LoweringContext::lower_declaration(const Statement& statement) {
        const auto binding = lookup_binding(statement.name);
        if (!binding) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "internal: undeclared local");
            return false;
        }
        if (binding->is_array) {
            if (statement.expression.kind != ExpressionKind::ArrayLiteral) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "array declaration requires an array literal");
                return false;
            }
            if (statement.expression.elements.size() != binding->length) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "array literal length mismatch");
                return false;
            }
            for (std::size_t i = 0; i < binding->length; ++i) {
                if (!eval_into(statement.expression.elements[i],
                               binding->cell + i)) {
                    return false;
                }
            }
            return true;
        }
        if (statement.type != TypeName::Uint8 &&
            statement.type != TypeName::Bool) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "only uint8 and bool locals are supported");
            return false;
        }
        if (statement.expression.kind == ExpressionKind::Call) {
            return lower_call_binding(statement.expression, binding->cell,
                                      false);
        }
        return eval_into(statement.expression, binding->cell);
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
    const std::size_t header_block = allocate_block_id();
    const std::size_t body_block = allocate_block_id();
    const std::size_t exit_block = allocate_block_id();

    set_next_dispatch_block(header_block);
    end_block();

    begin_block(header_block);
    if (!eval_into(condition, scratch.condition_cell)) {
        return false;
    }
    branch_on_condition_cell(body_block, exit_block);
    end_block();

    begin_block(body_block);
    ++loop_depth;
    if (!lower_statements(body)) {
        --loop_depth;
        return false;
    }
    --loop_depth;

    // Default: back to header. break_flag redirects to exit.
    set_next_dispatch_block(header_block);
    go_to(scratch.break_flag);
    loop_open();
    set_next_dispatch_block(exit_block);
    set_immediate(scratch.continue_flag, 0);
    go_to(scratch.break_flag);
    clear();
    loop_close();

    // for-step only when still continuing to the header.
    copy_cell(tape.fn_id_cell, scratch.work0);
    go_to(scratch.work0);
    sub_immediate(static_cast<std::uint8_t>(header_block));
    is_zero_into(scratch.work0, scratch.work1);
    go_to(scratch.work1);
    loop_open();
    if (after_body != nullptr && !(*after_body)()) {
        return false;
    }
    set_immediate(scratch.continue_flag, 0);
    go_to(scratch.work1);
    clear();
    loop_close();
    end_block();

    begin_block(exit_block);
    set_immediate(scratch.break_flag, 0);
    set_immediate(scratch.continue_flag, 0);
    return true;
}

bool LoweringContext::lower_while_with_loops(
    const Expression& condition, const std::vector<Statement>& body,
    const std::function<bool()>* after_body) {
    if (!eval_into(condition, scratch.condition_cell)) {
        return false;
    }
    go_to(scratch.condition_cell);
    loop_open();
    ++loop_depth;
    if (!lower_statements(body)) {
        --loop_depth;
        return false;
    }
    --loop_depth;

    // break_flag: clear cond (exit). Else (incl. continue): step + re-eval.
    set_immediate(scratch.secondary_arm, 1);
    go_to(scratch.break_flag);
    loop_open();
    set_immediate(scratch.secondary_arm, 0);
    set_immediate(scratch.condition_cell, 0);
    set_immediate(scratch.continue_flag, 0);
    go_to(scratch.break_flag);
    clear();
    loop_close();

    go_to(scratch.secondary_arm);
    loop_open();
    if (after_body != nullptr && !(*after_body)()) {
        return false;
    }
    if (!eval_into(condition, scratch.condition_cell)) {
        return false;
    }
    set_immediate(scratch.continue_flag, 0);
    go_to(scratch.secondary_arm);
    clear();
    loop_close();

    go_to(scratch.condition_cell);
    loop_close();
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
    const std::size_t then_block = allocate_block_id();
    const std::size_t else_block = allocate_block_id();
    const std::size_t join_block = allocate_block_id();

    branch_on_condition_cell(then_block, else_block);
    end_block();

    begin_block(then_block);
    if (!lower_statements(statement.then_body)) {
        return false;
    }
    set_next_dispatch_block(join_block);
    end_block();

    begin_block(else_block);
    if (!lower_statements(statement.else_body)) {
        return false;
    }
    set_next_dispatch_block(join_block);
    end_block();

    begin_block(join_block);
    return true;
}

bool LoweringContext::lower_if_with_loops(const Statement& statement) {
    if (!eval_into(statement.condition, scratch.condition_cell)) {
        return false;
    }
    set_immediate(scratch.secondary_arm, 1);
    go_to(scratch.condition_cell);
    loop_open();
    set_immediate(scratch.secondary_arm, 0);
    if (!lower_statements(statement.then_body)) {
        return false;
    }
    go_to(scratch.condition_cell);
    clear();
    loop_close();

    go_to(scratch.secondary_arm);
    loop_open();
    if (!lower_statements(statement.else_body)) {
        return false;
    }
    go_to(scratch.secondary_arm);
    clear();
    loop_close();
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
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "cannot assign to immutable variable");
                return false;
            }
            return eval_into(statement.step_expression, binding->cell);
        };
        return lower_while(statement.condition, statement.then_body, &step);
    }

[[nodiscard]] bool LoweringContext::lower_print(const Statement& statement) {
        if (!eval_into(statement.expression, scratch.work0)) {
            return false;
        }
        emit(IrInstruction{IrInstructionKind::OutputCell, scratch.work0, 0, 0});
        return true;
    }

[[nodiscard]] bool LoweringContext::lower_read(const Statement& statement) {
        const auto binding = lookup_binding(statement.name);
        if (!binding) {
            return false;
        }
        if (binding->is_array) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "read requires a mut uint8 variable");
            return false;
        }
        if (!binding->is_mutable) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "cannot read into immutable variable");
            return false;
        }
        if (binding->type != TypeName::Uint8) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "read requires a mut uint8 variable");
            return false;
        }
        emit(IrInstruction{IrInstructionKind::InputCell, 0, binding->cell, 0});
        return true;
    }

[[nodiscard]] bool LoweringContext::lower_break() {
        if (loop_depth == 0) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "break outside of loop");
            return false;
        }
        set_immediate(scratch.break_flag, 1);
        return true;
    }

[[nodiscard]] bool LoweringContext::lower_continue() {
        if (loop_depth == 0) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "continue outside of loop");
            return false;
        }
        set_immediate(scratch.continue_flag, 1);
        return true;
    }

/// Gate one statement: run only when break_flag and continue_flag are both clear.
bool LoweringContext::lower_statement_unless_skipped(const Statement& statement) {
    set_immediate(scratch.statement_gate, 1);

    copy_cell(scratch.break_flag, scratch.zero_probe);
    go_to(scratch.zero_probe);
    loop_open();
    set_immediate(scratch.statement_gate, 0);
    go_to(scratch.zero_probe);
    clear();
    loop_close();

    copy_cell(scratch.continue_flag, scratch.zero_probe);
    go_to(scratch.zero_probe);
    loop_open();
    set_immediate(scratch.statement_gate, 0);
    go_to(scratch.zero_probe);
    clear();
    loop_close();

    go_to(scratch.statement_gate);
    loop_open();
    clear();
    if (!lower_statement(statement)) {
        return false;
    }
    go_to(scratch.statement_gate);
    loop_close();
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
