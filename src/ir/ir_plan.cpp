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

void assign_scratch_cells(TapeLayout& tape, std::size_t base) {
    std::size_t next = base;
    tape.copy_temp = next++;
    tape.work0 = next++;
    tape.work1 = next++;
    tape.work2 = next++;
    tape.arith_counter = next++;
    tape.arith_operand = next++;
    tape.division_latch = next++;
    tape.bit_acc = next++;
    tape.condition_cell = next++;
    tape.secondary_arm = next++;
    tape.zero_probe = next++;
    tape.break_flag = next++;
    tape.continue_flag = next++;
    tape.statement_gate = next++;
    tape.index_flag = next++;
    tape.dispatch_flag = next++;
    tape.arg_park_base = next++;
}

const char* local_declaration_error(TypeName type, std::size_t array_length,
                                    StatementKind kind) {
    if (kind == StatementKind::For &&
        (type != TypeName::Uint8 || array_length != 0)) {
        return "for init must be uint8";
    }
    if (array_length > 0 && type != TypeName::Uint8) {
        return "only uint8 arrays are supported";
    }
    if (array_length == 0 && type != TypeName::Uint8 &&
        type != TypeName::Bool) {
        return "only uint8 and bool locals are supported";
    }
    return nullptr;
}

void collect_main_locals(const std::vector<Statement>& statements,
                         std::unordered_map<std::string, LocalBinding>& planned,
                         std::size_t& next_cell, Diagnostics& diagnostics,
                         bool& ok) {
    for (const Statement& statement : statements) {
        if (statement.kind == StatementKind::Declaration ||
            statement.kind == StatementKind::For) {
            if (const char* error = local_declaration_error(
                    statement.type, statement.array_length, statement.kind)) {
                diagnostics.emit(DiagnosticSeverity::Error, {}, error);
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
    // Cells an inlined callee needs: continuation slot (stack frames only),
    // scalar params, locals — plus whatever its own inlined callees stack on
    // top. Memoized by function name: without the cache a diamond-shaped call
    // graph recomputes shared subtrees and the walk is exponential in depth.
    std::unordered_map<std::string, std::size_t> frame_cells_by_name;

    std::function<std::size_t(const FunctionDefinition&)> frame_cells;
    std::function<std::size_t(const FunctionDefinition&)> widest_child;

    // Widest inlined callee chain reachable from `function`'s own body.
    widest_child = [&](const FunctionDefinition& function) -> std::size_t {
        std::size_t child_max = 0;
        std::function<void(const Expression&)> walk_expr;
        walk_expr = [&](const Expression& expression) {
            if (expression.kind == ExpressionKind::Call) {
                const auto it = functions.find(expression.name);
                if (it != functions.end() &&
                    !recursive_functions.contains(expression.name)) {
                    child_max = std::max(child_max, frame_cells(*it->second));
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
        return child_max;
    };

    frame_cells = [&](const FunctionDefinition& function) -> std::size_t {
        if (const auto known = frame_cells_by_name.find(function.name);
            known != frame_cells_by_name.end()) {
            return known->second;
        }
        const bool stack_frame = recursive_functions.contains(function.name);
        const std::size_t self =
            (stack_frame ? 1 : 0) + count_scalar_params(function) +
            count_local_cells(function);
        const std::size_t total = self + widest_child(function);
        frame_cells_by_name.emplace(function.name, total);
        return total;
    };

    std::size_t widest = 1;
    for (const auto& [name, function] : functions) {
        if (name == "main") {
            // Main has no frame of its own; only its inlined callees need room.
            widest = std::max(widest, widest_child(*function));
            continue;
        }
        widest = std::max(widest, frame_cells(*function));
    }
    return std::max(widest, std::size_t{1});
}

}  // namespace bflang
