/// @file ir.cpp
/// AST → IR implementation.
///
/// `Lowering` (anonymous namespace) is the private worker behind `lower_to_ir`:
/// name→cell map, emit helpers, expression eval, and control-flow patterns.
/// Not in the header on purpose — callers only need `lower_to_ir` / `IrModule`.
///
/// Tape layout after planning:
/// `[main locals…][inline frame pool…][scratch0…3][cond][else_flag][zero_probe][break_flag]`.
/// Non-recursive calls are inlined; callee params/locals use the frame pool.

#include "bflang/ir/ir.hpp"

#include <algorithm>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace bflang {
namespace {

struct LocalBinding {
    std::size_t cell = 0;
    bool is_mutable = false;
    TypeName type = TypeName::Uint8;
};

[[nodiscard]] std::size_t count_local_cells(const FunctionDefinition& function) {
    std::size_t cells = 0;
    std::function<void(const std::vector<Statement>&)> walk =
        [&](const std::vector<Statement>& statements) {
            for (const Statement& statement : statements) {
                if (statement.kind == StatementKind::Declaration ||
                    statement.kind == StatementKind::For) {
                    ++cells;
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

/// Mutable lowering state while walking one function body (or inlined callee).
struct Lowering {
    Diagnostics& diagnostics;
    const Program& program;
    std::unordered_map<std::string, const FunctionDefinition*> functions;
    std::unordered_map<std::string, LocalBinding> locals;
    std::unordered_set<std::string> inlining;
    IrModule module;

    std::size_t frame_base = 0;
    std::size_t frame_ptr = 0;

    std::size_t scratch0 = 0;     ///< CopyCell / AddCell temp (codegen).
    std::size_t scratch1 = 0;     ///< Compare left working cell.
    std::size_t scratch2 = 0;     ///< Compare right working cell.
    std::size_t scratch3 = 0;     ///< Compare / bool invert flag.
    std::size_t cond_cell = 0;    ///< while / if condition (0 or 1).
    std::size_t else_flag = 0;    ///< if/else and less-than branch select.
    std::size_t zero_probe = 0;   ///< Non-destructive zero tests.
    std::size_t break_flag = 0;   ///< Set by `break;` to exit the nearest loop.
    std::size_t loop_depth = 0;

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

    void sub_immediate(std::uint8_t value) {
        if (value != 0) {
            emit(IrInstruction{IrInstructionKind::SubImmediate, 0, 0, value});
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

    void loop_open() { emit(IrInstruction{IrInstructionKind::LoopOpen, 0, 0, 0}); }

    void loop_close() {
        emit(IrInstruction{IrInstructionKind::LoopClose, 0, 0, 0});
    }

    /// target -= amount_cell; amount_cell cleared. Uses uint8 wrap.
    void subtract_into(std::size_t amount_cell, std::size_t target) {
        go_to(amount_cell);
        loop_open();
        sub_immediate(1);
        go_to(target);
        sub_immediate(1);
        go_to(amount_cell);
        loop_close();
    }

    /// dest = 1 if cell == 0 else 0. Destroys cell. Uses scratch3 as flag.
    void is_zero_into(std::size_t cell, std::size_t dest) {
        set_immediate(scratch3, 1);
        go_to(cell);
        loop_open();
        set_immediate(scratch3, 0);
        go_to(cell);
        clear();
        loop_close();
        copy_cell(scratch3, dest);
    }

    /// Invert 0/1 in place using scratch3.
    void invert_bool(std::size_t cell) {
        set_immediate(scratch3, 1);
        go_to(cell);
        loop_open();
        set_immediate(scratch3, 0);
        go_to(cell);
        clear();
        loop_close();
        copy_cell(scratch3, cell);
    }

    /// dest = 1 iff a_cell < b_cell. Destroys both working cells.
    void less_than_into(std::size_t a_cell, std::size_t b_cell,
                        std::size_t dest) {
        set_immediate(dest, 0);
        go_to(b_cell);
        loop_open();
        // scratch3 = 1 if a_cell == 0 (probe without destroying a yet).
        copy_cell(a_cell, zero_probe);
        is_zero_into(zero_probe, scratch3);

        set_immediate(else_flag, 1);
        go_to(scratch3);
        loop_open();
        set_immediate(else_flag, 0);
        set_immediate(dest, 1);
        go_to(b_cell);
        clear();
        go_to(scratch3);
        clear();
        loop_close();

        go_to(else_flag);
        loop_open();
        go_to(a_cell);
        sub_immediate(1);
        go_to(b_cell);
        sub_immediate(1);
        go_to(else_flag);
        clear();
        loop_close();

        go_to(b_cell);
        loop_close();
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

    [[nodiscard]] bool is_uint8_operand(const Expression& expression) {
        if (expression.kind == ExpressionKind::Uint8Literal ||
            expression.kind == ExpressionKind::CharLiteral ||
            expression.kind == ExpressionKind::Negate) {
            return true;
        }
        if (expression.kind == ExpressionKind::Variable) {
            const auto it = locals.find(expression.name);
            return it != locals.end() && it->second.type == TypeName::Uint8;
        }
        if (expression.kind == ExpressionKind::Add ||
            expression.kind == ExpressionKind::Sub) {
            return expression.left && expression.right &&
                   is_uint8_operand(*expression.left) &&
                   is_uint8_operand(*expression.right);
        }
        return false;
    }

    [[nodiscard]] bool expression_ok(const Expression& expression) {
        switch (expression.kind) {
            case ExpressionKind::Uint8Literal:
            case ExpressionKind::CharLiteral:
            case ExpressionKind::BoolLiteral:
            case ExpressionKind::Variable:
            case ExpressionKind::Call:
                return true;
            case ExpressionKind::Negate:
                return expression.right && expression_ok(*expression.right);
            case ExpressionKind::Add:
            case ExpressionKind::Sub:
                if (!expression.left || !expression.right) {
                    return false;
                }
                return expression_ok(*expression.left) &&
                       expression_ok(*expression.right);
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

    [[nodiscard]] bool eval_into(const Expression& expression,
                                 std::size_t dest_cell);

    [[nodiscard]] bool eval_compare(const Expression& expression,
                                    std::size_t dest_cell) {
        if (!expression.left || !expression.right) {
            return false;
        }

        const bool ordering =
            expression.kind == ExpressionKind::Less ||
            expression.kind == ExpressionKind::LessEqual ||
            expression.kind == ExpressionKind::Greater ||
            expression.kind == ExpressionKind::GreaterEqual;
        if (ordering && (!is_uint8_operand(*expression.left) ||
                         !is_uint8_operand(*expression.right))) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "ordering compares require uint8 operands");
            return false;
        }

        if (!eval_into(*expression.left, scratch1)) {
            return false;
        }
        if (!eval_into(*expression.right, scratch2)) {
            return false;
        }

        switch (expression.kind) {
            case ExpressionKind::Equal:
                subtract_into(scratch2, scratch1);
                is_zero_into(scratch1, dest_cell);
                return true;
            case ExpressionKind::NotEqual:
                subtract_into(scratch2, scratch1);
                is_zero_into(scratch1, dest_cell);
                invert_bool(dest_cell);
                return true;
            case ExpressionKind::Less:
                less_than_into(scratch1, scratch2, dest_cell);
                return true;
            case ExpressionKind::Greater:
                less_than_into(scratch2, scratch1, dest_cell);
                return true;
            case ExpressionKind::LessEqual:
                less_than_into(scratch2, scratch1, dest_cell);
                invert_bool(dest_cell);
                return true;
            case ExpressionKind::GreaterEqual:
                less_than_into(scratch1, scratch2, dest_cell);
                invert_bool(dest_cell);
                return true;
            default:
                return false;
        }
    }

    [[nodiscard]] bool eval_add_or_sub(const Expression& expression,
                                       std::size_t dest_cell, bool subtract) {
        const Expression& left = *expression.left;
        const Expression& right = *expression.right;

        const auto is_byte_lit = [](ExpressionKind kind) {
            return kind == ExpressionKind::Uint8Literal ||
                   kind == ExpressionKind::CharLiteral;
        };

        if (is_byte_lit(left.kind) && is_byte_lit(right.kind)) {
            const std::uint8_t value =
                subtract ? static_cast<std::uint8_t>(left.uint8_value -
                                                     right.uint8_value)
                         : static_cast<std::uint8_t>(left.uint8_value +
                                                     right.uint8_value);
            set_immediate(dest_cell, value);
            return true;
        }

        if (!eval_into(left, dest_cell)) {
            return false;
        }
        if (is_byte_lit(right.kind)) {
            go_to(dest_cell);
            if (subtract) {
                sub_immediate(right.uint8_value);
            } else {
                add_immediate(right.uint8_value);
            }
            return true;
        }
        if (!eval_into(right, scratch1)) {
            return false;
        }
        if (subtract) {
            subtract_into(scratch1, dest_cell);
        } else {
            add_cell(scratch1, dest_cell);
        }
        return true;
    }

    [[nodiscard]] bool eval_call(const Expression& expression,
                                 std::size_t dest_cell, bool allow_void) {
        const auto it = functions.find(expression.name);
        if (it == functions.end()) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "unknown function");
            return false;
        }
        const FunctionDefinition& callee = *it->second;
        if (inlining.contains(callee.name)) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "recursive calls are not supported");
            return false;
        }
        if (callee.return_type == TypeName::Void && !allow_void) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "void call cannot be used as a value");
            return false;
        }
        if (expression.elements.size() != callee.parameters.size()) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "wrong number of arguments");
            return false;
        }

        inlining.insert(callee.name);
        const std::size_t saved_frame = frame_ptr;
        auto saved_locals = locals;

        for (std::size_t i = 0; i < callee.parameters.size(); ++i) {
            const Parameter& parameter = callee.parameters[i];
            const Expression& argument = expression.elements[i];
            if (parameter.type != TypeName::Uint8 &&
                parameter.type != TypeName::Bool) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "unsupported parameter type");
                inlining.erase(callee.name);
                locals = std::move(saved_locals);
                frame_ptr = saved_frame;
                return false;
            }
            const std::size_t cell = frame_ptr++;
            locals[parameter.name] =
                LocalBinding{cell, parameter.is_mutable, parameter.type};
            if (!eval_into(argument, cell)) {
                inlining.erase(callee.name);
                locals = std::move(saved_locals);
                frame_ptr = saved_frame;
                return false;
            }
        }

        std::function<bool(const std::vector<Statement>&)> plan_locals =
            [&](const std::vector<Statement>& statements) -> bool {
            for (const Statement& statement : statements) {
                if (statement.kind == StatementKind::Declaration ||
                    statement.kind == StatementKind::For) {
                    if (locals.contains(statement.name)) {
                        diagnostics.emit(DiagnosticSeverity::Error, {},
                                         "variable already declared");
                        return false;
                    }
                    locals.emplace(statement.name,
                                   LocalBinding{frame_ptr, statement.is_mutable,
                                                statement.type});
                    ++frame_ptr;
                }
                if (statement.kind == StatementKind::If) {
                    if (!plan_locals(statement.then_body) ||
                        !plan_locals(statement.else_body)) {
                        return false;
                    }
                } else if (statement.kind == StatementKind::While ||
                           statement.kind == StatementKind::For) {
                    if (!plan_locals(statement.then_body)) {
                        return false;
                    }
                }
            }
            return true;
        };
        if (!plan_locals(callee.statements)) {
            inlining.erase(callee.name);
            locals = std::move(saved_locals);
            frame_ptr = saved_frame;
            return false;
        }

        if (!lower_statements(callee.statements)) {
            inlining.erase(callee.name);
            locals = std::move(saved_locals);
            frame_ptr = saved_frame;
            return false;
        }
        bool ok = true;
        if (callee.return_type != TypeName::Void) {
            ok = eval_into(callee.result, dest_cell);
        }
        inlining.erase(callee.name);
        locals = std::move(saved_locals);
        frame_ptr = saved_frame;
        return ok;
    }

    [[nodiscard]] bool lower_assignment(const std::string& name,
                                        const Expression& expression) {
        const auto it = locals.find(name);
        if (it == locals.end()) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "unknown variable");
            return false;
        }
        if (!it->second.is_mutable) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "cannot assign to immutable variable");
            return false;
        }
        return eval_into(expression, it->second.cell);
    }

    [[nodiscard]] bool lower_declaration(const Statement& statement) {
        if (statement.type != TypeName::Uint8 &&
            statement.type != TypeName::Bool) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "only uint8 and bool locals are supported");
            return false;
        }
        const auto it = locals.find(statement.name);
        if (it == locals.end()) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "internal: undeclared local");
            return false;
        }
        return eval_into(statement.expression, it->second.cell);
    }

    [[nodiscard]] bool lower_statements(const std::vector<Statement>& statements);

    [[nodiscard]] bool lower_while(
        const Expression& condition, const std::vector<Statement>& body,
        const std::function<bool()>* after_body = nullptr) {
        if (!eval_into(condition, cond_cell)) {
            return false;
        }
        go_to(cond_cell);
        loop_open();
        ++loop_depth;
        if (!lower_statements(body)) {
            --loop_depth;
            return false;
        }
        --loop_depth;

        // If break_flag set: clear cond. Else: optional step + re-eval cond.
        set_immediate(else_flag, 1);
        go_to(break_flag);
        loop_open();
        set_immediate(else_flag, 0);
        set_immediate(cond_cell, 0);
        go_to(break_flag);
        clear();
        loop_close();

        go_to(else_flag);
        loop_open();
        if (after_body != nullptr && !(*after_body)()) {
            return false;
        }
        if (!eval_into(condition, cond_cell)) {
            return false;
        }
        go_to(else_flag);
        clear();
        loop_close();

        go_to(cond_cell);
        loop_close();
        return true;
    }

    [[nodiscard]] bool lower_break() {
        if (loop_depth == 0) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "break outside of loop");
            return false;
        }
        set_immediate(break_flag, 1);
        return true;
    }

    [[nodiscard]] bool lower_if(const Statement& statement) {
        if (!eval_into(statement.condition, cond_cell)) {
            return false;
        }
        set_immediate(else_flag, 1);
        go_to(cond_cell);
        loop_open();
        set_immediate(else_flag, 0);
        if (!lower_statements(statement.then_body)) {
            return false;
        }
        go_to(cond_cell);
        clear();
        loop_close();

        go_to(else_flag);
        loop_open();
        if (!lower_statements(statement.else_body)) {
            return false;
        }
        go_to(else_flag);
        clear();
        loop_close();
        return true;
    }

    [[nodiscard]] bool lower_for(const Statement& statement) {
        if (!lower_declaration(statement)) {
            return false;
        }
        std::function<bool()> step = [&] {
            return lower_assignment(statement.step_name,
                                    statement.step_expression);
        };
        return lower_while(statement.condition, statement.then_body, &step);
    }

    [[nodiscard]] bool lower_print(const Statement& statement) {
        if (!eval_into(statement.expression, scratch1)) {
            return false;
        }
        emit(IrInstruction{IrInstructionKind::OutputCell, scratch1, 0, 0});
        return true;
    }

    [[nodiscard]] bool lower_read(const Statement& statement) {
        const auto it = locals.find(statement.name);
        if (it == locals.end()) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "unknown variable");
            return false;
        }
        if (!it->second.is_mutable) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "cannot read into immutable variable");
            return false;
        }
        if (it->second.type != TypeName::Uint8) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "read requires a mut uint8 variable");
            return false;
        }
        emit(IrInstruction{IrInstructionKind::InputCell, 0, it->second.cell, 0});
        return true;
    }

    [[nodiscard]] bool lower_statement(const Statement& statement) {
        switch (statement.kind) {
            case StatementKind::Declaration:
                return lower_declaration(statement);
            case StatementKind::Assignment:
                return lower_assignment(statement.name, statement.expression);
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
                return eval_call(statement.expression, scratch0, true);
        }
        return false;
    }
};

bool Lowering::eval_into(const Expression& expression, std::size_t dest_cell) {
    if (!expression_ok(expression)) {
        return false;
    }
    switch (expression.kind) {
        case ExpressionKind::Uint8Literal:
        case ExpressionKind::CharLiteral:
            set_immediate(dest_cell, expression.uint8_value);
            return true;
        case ExpressionKind::BoolLiteral:
            set_immediate(dest_cell, expression.bool_value ? 1 : 0);
            return true;
        case ExpressionKind::Variable: {
            const auto cell = lookup(expression.name);
            if (!cell) {
                return false;
            }
            copy_cell(*cell, dest_cell);
            return true;
        }
        case ExpressionKind::Call:
            return eval_call(expression, dest_cell, false);
        case ExpressionKind::Add:
            return eval_add_or_sub(expression, dest_cell, false);
        case ExpressionKind::Sub:
            return eval_add_or_sub(expression, dest_cell, true);
        case ExpressionKind::Negate: {
            if (!expression.right || !eval_into(*expression.right, dest_cell)) {
                return false;
            }
            // dest = 0 - dest (uint8 wrap). Keep operand in scratch2 first —
            // dest may be scratch1.
            copy_cell(dest_cell, scratch2);
            set_immediate(scratch1, 0);
            subtract_into(scratch2, scratch1);
            copy_cell(scratch1, dest_cell);
            return true;
        }
        case ExpressionKind::Equal:
        case ExpressionKind::NotEqual:
        case ExpressionKind::Less:
        case ExpressionKind::LessEqual:
        case ExpressionKind::Greater:
        case ExpressionKind::GreaterEqual:
            return eval_compare(expression, dest_cell);
    }
    return false;
}

bool Lowering::lower_statements(const std::vector<Statement>& statements) {
    for (const Statement& statement : statements) {
        if (!lower_statement(statement)) {
            return false;
        }
    }
    return true;
}

void collect_main_locals(const std::vector<Statement>& statements,
                         std::unordered_map<std::string, LocalBinding>& planned,
                         Diagnostics& diagnostics, bool& ok) {
    for (const Statement& statement : statements) {
        if (statement.kind == StatementKind::Declaration ||
            statement.kind == StatementKind::For) {
            if (statement.type != TypeName::Uint8 &&
                statement.type != TypeName::Bool) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "only uint8 and bool locals are supported");
                ok = false;
                return;
            }
            if (statement.kind == StatementKind::For &&
                statement.type != TypeName::Uint8) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "for init must be uint8");
                ok = false;
                return;
            }
            if (planned.contains(statement.name)) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "variable already declared");
                ok = false;
                return;
            }
            planned.emplace(
                statement.name,
                LocalBinding{planned.size(), statement.is_mutable,
                             statement.type});
        }
        if (statement.kind == StatementKind::If) {
            collect_main_locals(statement.then_body, planned, diagnostics, ok);
            if (!ok) {
                return;
            }
            collect_main_locals(statement.else_body, planned, diagnostics, ok);
            if (!ok) {
                return;
            }
        } else if (statement.kind == StatementKind::While ||
                   statement.kind == StatementKind::For) {
            collect_main_locals(statement.then_body, planned, diagnostics, ok);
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
    // Frame pool needs callee params/locals only; main locals live elsewhere.
    std::size_t self =
        function.parameters.size() + count_local_cells(function);
    std::size_t child_max = 0;
    if (function.name == "main") {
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
    };

    walk_stmts = [&](const std::vector<Statement>& statements) {
        for (const Statement& statement : statements) {
            walk_expr(statement.expression);
            walk_expr(statement.condition);
            walk_expr(statement.step_expression);
            walk_stmts(statement.then_body);
            walk_stmts(statement.else_body);
        }
    };

    walk_stmts(function.statements);
    walk_expr(function.result);
    stack.erase(function.name);
    return self + child_max;
}

}  // namespace

std::optional<IrModule> lower_to_ir(const Program& program,
                                    Diagnostics& diagnostics) {
    if (program.functions.empty()) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "expected at least one function");
        return std::nullopt;
    }

    std::unordered_map<std::string, const FunctionDefinition*> functions;
    const FunctionDefinition* main = nullptr;
    for (const FunctionDefinition& function : program.functions) {
        if (functions.contains(function.name)) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "duplicate function name");
            return std::nullopt;
        }
        functions.emplace(function.name, &function);
        if (function.name == "main") {
            main = &function;
        }
    }
    if (main == nullptr) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "entry function must be named main");
        return std::nullopt;
    }
    if (!main->parameters.empty()) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "main cannot take parameters");
        return std::nullopt;
    }
    if (main->return_type != TypeName::Uint8) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "main must return uint8");
        return std::nullopt;
    }

    std::unordered_map<std::string, LocalBinding> planned;
    bool ok = true;
    collect_main_locals(main->statements, planned, diagnostics, ok);
    if (!ok) {
        return std::nullopt;
    }

    std::unordered_set<std::string> stack;
    const std::size_t frame_pool =
        max_inline_frame(*main, functions, stack, diagnostics, ok);
    if (!ok) {
        return std::nullopt;
    }

    const std::size_t frame_base = planned.size();
    const std::size_t scratch_base = frame_base + frame_pool;

    Lowering lowering{diagnostics, program, std::move(functions), {}, {}, {}};
    lowering.locals = planned;
    lowering.frame_base = frame_base;
    lowering.frame_ptr = frame_base;
    lowering.module.scratch_cell = scratch_base;
    lowering.scratch0 = scratch_base;
    lowering.scratch1 = scratch_base + 1;
    lowering.scratch2 = scratch_base + 2;
    lowering.scratch3 = scratch_base + 3;
    lowering.cond_cell = scratch_base + 4;
    lowering.else_flag = scratch_base + 5;
    lowering.zero_probe = scratch_base + 6;
    lowering.break_flag = scratch_base + 7;

    if (!lowering.lower_statements(main->statements)) {
        return std::nullopt;
    }
    if (!lowering.eval_into(main->result, 0)) {
        return std::nullopt;
    }
    // Leave the BF pointer on the result cell for the interpreter / callers.
    lowering.go_to(0);
    if (diagnostics.has_errors()) {
        return std::nullopt;
    }
    return std::move(lowering.module);
}

}  // namespace bflang
