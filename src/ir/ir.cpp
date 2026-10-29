#include "bflang/ir/ir.hpp"

#include <string>
#include <unordered_map>
#include <utility>

namespace bflang {
namespace {

struct LocalBinding {
    std::size_t cell = 0;
    bool is_mutable = false;
};

struct Lowering {
    Diagnostics& diagnostics;
    std::unordered_map<std::string, LocalBinding> locals;
    IrModule module;

    void emit(IrInstruction instruction) {
        module.instructions.push_back(instruction);
    }

    void go_to(std::size_t cell) {
        emit(IrInstruction{IrInstructionKind::GoToCell, cell, 0, 0});
    }

    void clear() {
        emit(IrInstruction{IrInstructionKind::ClearCell, 0, 0, 0});
    }

    void add_immediate(std::uint8_t value) {
        if (value != 0) {
            emit(IrInstruction{IrInstructionKind::AddImmediate, 0, 0, value});
        }
    }

    void set_immediate(std::size_t cell, std::uint8_t value) {
        go_to(cell);
        clear();
        add_immediate(value);
    }

    void copy_cell(std::size_t from, std::size_t to) {
        if (from != to) {
            emit(IrInstruction{IrInstructionKind::CopyCell, from, to, 0});
        }
    }

    void add_cell(std::size_t from, std::size_t to) {
        emit(IrInstruction{IrInstructionKind::AddCell, from, to, 0});
    }

    [[nodiscard]] std::optional<std::size_t> lookup(const std::string& name) {
        const auto it = locals.find(name);
        if (it == locals.end()) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "unknown variable");
            return std::nullopt;
        }
        return it->second.cell;
    }

    [[nodiscard]] bool expression_ok(const Expression& expression) {
        switch (expression.kind) {
            case ExpressionKind::Uint8Literal:
            case ExpressionKind::Variable:
                return true;
            case ExpressionKind::Add:
                if (!expression.left || !expression.right) {
                    return false;
                }
                if (expression.left->kind == ExpressionKind::Add ||
                    expression.right->kind == ExpressionKind::Add) {
                    diagnostics.emit(DiagnosticSeverity::Error, {},
                                     "only simple additions are supported");
                    return false;
                }
                return expression_ok(*expression.left) &&
                       expression_ok(*expression.right);
        }
        return false;
    }

    [[nodiscard]] bool eval_into(const Expression& expression,
                                 std::size_t dest_cell) {
        if (!expression_ok(expression)) {
            return false;
        }

        switch (expression.kind) {
            case ExpressionKind::Uint8Literal:
                set_immediate(dest_cell, expression.uint8_value);
                return true;

            case ExpressionKind::Variable: {
                const auto cell = lookup(expression.name);
                if (!cell) {
                    return false;
                }
                copy_cell(*cell, dest_cell);
                return true;
            }

            case ExpressionKind::Add: {
                const Expression& left = *expression.left;
                const Expression& right = *expression.right;

                if (left.kind == ExpressionKind::Uint8Literal &&
                    right.kind == ExpressionKind::Uint8Literal) {
                    set_immediate(dest_cell,
                                  static_cast<std::uint8_t>(left.uint8_value +
                                                            right.uint8_value));
                    return true;
                }

                if (left.kind == ExpressionKind::Variable &&
                    right.kind == ExpressionKind::Uint8Literal) {
                    const auto cell = lookup(left.name);
                    if (!cell) {
                        return false;
                    }
                    copy_cell(*cell, dest_cell);
                    go_to(dest_cell);
                    add_immediate(right.uint8_value);
                    return true;
                }

                if (left.kind == ExpressionKind::Uint8Literal &&
                    right.kind == ExpressionKind::Variable) {
                    const auto cell = lookup(right.name);
                    if (!cell) {
                        return false;
                    }
                    copy_cell(*cell, dest_cell);
                    go_to(dest_cell);
                    add_immediate(left.uint8_value);
                    return true;
                }

                if (left.kind == ExpressionKind::Variable &&
                    right.kind == ExpressionKind::Variable) {
                    const auto left_cell = lookup(left.name);
                    const auto right_cell = lookup(right.name);
                    if (!left_cell || !right_cell) {
                        return false;
                    }
                    copy_cell(*left_cell, dest_cell);
                    add_cell(*right_cell, dest_cell);
                    return true;
                }

                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "unsupported addition shape");
                return false;
            }
        }
        return false;
    }
};

}  // namespace

std::optional<IrModule> lower_to_ir(const Program& program,
                                    Diagnostics& diagnostics) {
    if (program.functions.size() != 1) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "expected exactly one function");
        return std::nullopt;
    }

    const FunctionDefinition& function = program.functions.front();
    if (function.name != "main") {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "entry function must be named main");
        return std::nullopt;
    }
    if (function.return_type != TypeName::Uint8) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "main must return uint8");
        return std::nullopt;
    }

    // Pre-assign cell indices so scratch sits after all locals.
    std::unordered_map<std::string, LocalBinding> planned;
    for (const Statement& statement : function.statements) {
        if (statement.kind != StatementKind::Declaration) {
            continue;
        }
        if (statement.type != TypeName::Uint8) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "only uint8 locals are supported");
            return std::nullopt;
        }
        if (planned.contains(statement.name)) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "variable already declared");
            return std::nullopt;
        }
        planned.emplace(statement.name,
                        LocalBinding{planned.size(), statement.is_mutable});
    }

    Lowering lowering{diagnostics, {}, {}};
    lowering.module.scratch_cell = planned.size();

    for (const Statement& statement : function.statements) {
        if (statement.kind == StatementKind::Declaration) {
            const LocalBinding binding = planned.at(statement.name);
            lowering.locals.emplace(statement.name, binding);
            if (!lowering.eval_into(statement.expression, binding.cell)) {
                return std::nullopt;
            }
            continue;
        }

        const auto it = lowering.locals.find(statement.name);
        if (it == lowering.locals.end()) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "unknown variable");
            return std::nullopt;
        }
        if (!it->second.is_mutable) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "cannot assign to immutable variable");
            return std::nullopt;
        }
        if (!lowering.eval_into(statement.expression, it->second.cell)) {
            return std::nullopt;
        }
    }

    if (!lowering.eval_into(function.result, 0)) {
        return std::nullopt;
    }
    if (diagnostics.has_errors()) {
        return std::nullopt;
    }
    return std::move(lowering.module);
}

}  // namespace bflang
