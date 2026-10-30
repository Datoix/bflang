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
        return eval_into(statement.expression, binding->cell);
    }

bool LoweringContext::lower_while(
    const Expression& condition, const std::vector<Statement>& body,
    const std::function<bool()>* after_body) {
        if (!eval_into(condition, tape.condition_cell)) {
            return false;
        }
        go_to(tape.condition_cell);
        loop_open();
        ++loop_depth;
        if (!lower_statements(body)) {
            --loop_depth;
            return false;
        }
        --loop_depth;

        // If tape.break_flag set: clear cond. Else: optional step + re-eval cond.
        set_immediate(tape.secondary_arm, 1);
        go_to(tape.break_flag);
        loop_open();
        set_immediate(tape.secondary_arm, 0);
        set_immediate(tape.condition_cell, 0);
        go_to(tape.break_flag);
        clear();
        loop_close();

        go_to(tape.secondary_arm);
        loop_open();
        if (after_body != nullptr && !(*after_body)()) {
            return false;
        }
        if (!eval_into(condition, tape.condition_cell)) {
            return false;
        }
        go_to(tape.secondary_arm);
        clear();
        loop_close();

        go_to(tape.condition_cell);
        loop_close();
        return true;
    }

[[nodiscard]] bool LoweringContext::lower_if(const Statement& statement) {
        if (!eval_into(statement.condition, tape.condition_cell)) {
            return false;
        }
        set_immediate(tape.secondary_arm, 1);
        go_to(tape.condition_cell);
        loop_open();
        set_immediate(tape.secondary_arm, 0);
        if (!lower_statements(statement.then_body)) {
            return false;
        }
        go_to(tape.condition_cell);
        clear();
        loop_close();

        go_to(tape.secondary_arm);
        loop_open();
        if (!lower_statements(statement.else_body)) {
            return false;
        }
        go_to(tape.secondary_arm);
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
        if (!eval_into(statement.expression, tape.work0)) {
            return false;
        }
        emit(IrInstruction{IrInstructionKind::OutputCell, tape.work0, 0, 0});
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
        set_immediate(tape.break_flag, 1);
        return true;
    }

bool LoweringContext::lower_statements(const std::vector<Statement>& statements) {
    for (const Statement& statement : statements) {
        if (!lower_statement(statement)) {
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
        case StatementKind::ExpressionStatement:
            return eval_call(statement.expression, tape.copy_temp, true);
    }
    return false;
}

// =============================================================================
// Layout planning (no emit)
// =============================================================================


}  // namespace bflang
