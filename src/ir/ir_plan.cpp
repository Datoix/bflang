/// @file ir_plan.cpp
#include <functional>
#include "bflang/ir/lowering.hpp"

#include <functional>
#include <utility>

namespace bflang {

[[nodiscard]] std::size_t count_local_cells(const FunctionDefinition& function) {
    std::size_t cells = 0;
    std::function<void(const std::vector<Statement>&)> walk =
        [&](const std::vector<Statement>& statements) {
            for (const Statement& statement : statements) {
                if (statement.kind == StatementKind::Declaration ||
                    statement.kind == StatementKind::For) {
                    cells += statement.array_length == 0 ? 1 : statement.array_length;
                }
                if (statement.kind == StatementKind::If) {
                    walk(statement.then_body);
                    walk(statement.else_body);
                } else if (statement.kind == StatementKind::While ||
                           statement.kind == StatementKind::For) {
                    walk(statement.then_body);
                }
            }
        };
    walk(function.statements);
    return cells;
}

[[nodiscard]] std::size_t count_scalar_params(const FunctionDefinition& function) {
    std::size_t cells = 0;
    for (const Parameter& parameter : function.parameters) {
        if (parameter.array_length == 0) {
            ++cells;
        }
    }
    return cells;
}

void collect_main_locals(const std::vector<Statement>& statements,
                         std::unordered_map<std::string, LocalBinding>& planned,
                         std::size_t& next_cell, Diagnostics& diagnostics,
                         bool& ok) {
    for (const Statement& statement : statements) {
        if (statement.kind == StatementKind::Declaration ||
            statement.kind == StatementKind::For) {
            if (statement.kind == StatementKind::For &&
                (statement.type != TypeName::Uint8 ||
                 statement.array_length != 0)) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "for init must be uint8");
                ok = false;
                return;
            }
            if (statement.array_length > 0 && statement.type != TypeName::Uint8) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "only uint8 arrays are supported");
                ok = false;
                return;
            }
            if (statement.type != TypeName::Uint8 &&
                statement.type != TypeName::Bool) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "only uint8 and bool locals are supported");
                ok = false;
                return;
            }
            if (planned.contains(statement.name)) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "variable already declared");
                ok = false;
                return;
            }
            const std::size_t length =
                statement.array_length == 0 ? 1 : statement.array_length;
            planned.emplace(statement.name,
                            LocalBinding{next_cell, length, statement.is_mutable,
                                         statement.array_length > 0,
                                         statement.type});
            next_cell += length;
        }
        if (statement.kind == StatementKind::If) {
            collect_main_locals(statement.then_body, planned, next_cell,
                                diagnostics, ok);
            if (!ok) {
                return;
            }
            collect_main_locals(statement.else_body, planned, next_cell,
                                diagnostics, ok);
            if (!ok) {
                return;
            }
        } else if (statement.kind == StatementKind::While ||
                   statement.kind == StatementKind::For) {
            collect_main_locals(statement.then_body, planned, next_cell,
                                diagnostics, ok);
            if (!ok) {
                return;
            }
        }
    }
}

[[nodiscard]] std::size_t max_inline_frame(
    const FunctionDefinition& function,
    const std::unordered_map<std::string, const FunctionDefinition*>& functions,
    std::unordered_set<std::string>& stack, Diagnostics& diagnostics,
    bool& ok) {
    if (stack.contains(function.name)) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "recursive calls are not supported");
        ok = false;
        return 0;
    }
    stack.insert(function.name);
    // Frame pool needs callee params/locals only; caller's locals live elsewhere.
    std::size_t self =
        count_scalar_params(function) + count_local_cells(function);
    std::size_t child_max = 0;
    const bool is_entry = function.name == "main";
    if (is_entry) {
        // main locals are already reserved before the frame pool.
        self = 0;
    }

    std::function<void(const Expression&)> walk_expr;
    std::function<void(const std::vector<Statement>&)> walk_stmts;

    walk_expr = [&](const Expression& expression) {
        if (expression.kind == ExpressionKind::Call) {
            const auto it = functions.find(expression.name);
            if (it == functions.end()) {
                return;
            }
            child_max =
                std::max(child_max, max_inline_frame(*it->second, functions,
                                                     stack, diagnostics, ok));
            for (const Expression& arg : expression.elements) {
                walk_expr(arg);
            }
        }
        if (expression.left) {
            walk_expr(*expression.left);
        }
        if (expression.right) {
            walk_expr(*expression.right);
        }
        for (const Expression& element : expression.elements) {
            if (expression.kind != ExpressionKind::Call) {
                walk_expr(element);
            }
        }
    };

    walk_stmts = [&](const std::vector<Statement>& statements) {
        for (const Statement& statement : statements) {
            walk_expr(statement.expression);
            walk_expr(statement.index);
            walk_expr(statement.condition);
            walk_expr(statement.step_expression);
            walk_stmts(statement.then_body);
            walk_stmts(statement.else_body);
            if (statement.kind == StatementKind::ExpressionStatement) {
                walk_expr(statement.expression);
            }
        }
    };

    walk_stmts(function.statements);
    walk_expr(function.result);
    stack.erase(function.name);
    return self + child_max;
}

}  // namespace bflang
