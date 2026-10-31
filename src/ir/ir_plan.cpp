/// @file ir_plan.cpp
/// Tape / frame sizing helpers used before lowering starts.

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
                    cells +=
                        statement.array_length == 0 ? 1 : statement.array_length;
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

[[nodiscard]] std::unordered_set<std::string> find_recursive_functions(
    const std::unordered_map<std::string, const FunctionDefinition*>& functions) {
    std::unordered_set<std::string> recursive;
    std::unordered_map<std::string, int> color;  // 0=unseen, 1=on stack, 2=done
    std::vector<std::string> stack;

    std::function<void(const FunctionDefinition&)> dfs =
        [&](const FunctionDefinition& function) {
            if (color[function.name] == 1) {
                bool mark = false;
                for (const std::string& seen : stack) {
                    if (seen == function.name) {
                        mark = true;
                    }
                    if (mark) {
                        recursive.insert(seen);
                    }
                }
                recursive.insert(function.name);
                return;
            }
            if (color[function.name] == 2) {
                return;
            }
            color[function.name] = 1;
            stack.push_back(function.name);
            std::function<void(const Expression&)> walk_expr;
            walk_expr = [&](const Expression& expression) {
                if (expression.kind == ExpressionKind::Call) {
                    const auto it = functions.find(expression.name);
                    if (it != functions.end()) {
                        dfs(*it->second);
                    }
                }
                if (expression.left) {
                    walk_expr(*expression.left);
                }
                if (expression.right) {
                    walk_expr(*expression.right);
                }
                for (const Expression& element : expression.elements) {
                    walk_expr(element);
                }
            };
            std::function<void(const std::vector<Statement>&)> walk_stmts =
                [&](const std::vector<Statement>& statements) {
                    for (const Statement& statement : statements) {
                        walk_expr(statement.expression);
                        walk_expr(statement.index);
                        walk_expr(statement.condition);
                        walk_expr(statement.step_expression);
                        walk_stmts(statement.then_body);
                        walk_stmts(statement.else_body);
                    }
                };
            walk_stmts(function.statements);
            walk_expr(function.result);
            stack.pop_back();
            color[function.name] = 2;
        };

    for (const auto& [name, function] : functions) {
        (void)name;
        if (color[function->name] == 0) {
            dfs(*function);
        }
    }
    return recursive;
}

[[nodiscard]] std::size_t max_frame_stride(
    const std::unordered_map<std::string, const FunctionDefinition*>& functions,
    const std::unordered_set<std::string>& recursive_functions) {
    // Cont slot + params + locals, plus nested acyclic inlines.
    std::function<std::size_t(const FunctionDefinition&)> nested =
        [&](const FunctionDefinition& function) -> std::size_t {
        std::size_t child_max = 0;
        std::function<void(const Expression&)> walk_expr;
        walk_expr = [&](const Expression& expression) {
            if (expression.kind == ExpressionKind::Call) {
                const auto it = functions.find(expression.name);
                if (it != functions.end() &&
                    !recursive_functions.contains(expression.name)) {
                    child_max = std::max(child_max, nested(*it->second));
                }
            }
            if (expression.left) {
                walk_expr(*expression.left);
            }
            if (expression.right) {
                walk_expr(*expression.right);
            }
            for (const Expression& element : expression.elements) {
                walk_expr(element);
            }
        };
        std::function<void(const std::vector<Statement>&)> walk_stmts =
            [&](const std::vector<Statement>& statements) {
                for (const Statement& statement : statements) {
                    walk_expr(statement.expression);
                    walk_expr(statement.index);
                    walk_expr(statement.condition);
                    walk_expr(statement.step_expression);
                    walk_stmts(statement.then_body);
                    walk_stmts(statement.else_body);
                }
            };
        walk_stmts(function.statements);
        walk_expr(function.result);
        const bool stack_frame = recursive_functions.contains(function.name);
        const std::size_t self =
            (stack_frame ? 1 : 0) + count_scalar_params(function) +
            count_local_cells(function);
        return self + child_max;
    };

    std::size_t widest = 1;
    for (const auto& [name, function] : functions) {
        if (name == "main") {
            // Main itself has no frame; measure inlined callees only.
            std::size_t child_max = 0;
            std::function<void(const Expression&)> walk_expr;
            walk_expr = [&](const Expression& expression) {
                if (expression.kind == ExpressionKind::Call) {
                    const auto it = functions.find(expression.name);
                    if (it != functions.end() &&
                        !recursive_functions.contains(expression.name)) {
                        child_max = std::max(child_max, nested(*it->second));
                    }
                }
                if (expression.left) {
                    walk_expr(*expression.left);
                }
                if (expression.right) {
                    walk_expr(*expression.right);
                }
                for (const Expression& element : expression.elements) {
                    walk_expr(element);
                }
            };
            std::function<void(const std::vector<Statement>&)> walk_stmts =
                [&](const std::vector<Statement>& statements) {
                    for (const Statement& statement : statements) {
                        walk_expr(statement.expression);
                        walk_expr(statement.index);
                        walk_expr(statement.condition);
                        walk_expr(statement.step_expression);
                        walk_stmts(statement.then_body);
                        walk_stmts(statement.else_body);
                    }
                };
            walk_stmts(function->statements);
            walk_expr(function->result);
            widest = std::max(widest, child_max);
            continue;
        }
        widest = std::max(widest, nested(*function));
    }
    return std::max(widest, std::size_t{1});
}

}  // namespace bflang
