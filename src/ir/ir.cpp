/// @file ir.cpp
/// AST → IR: allocate tape cells, emit cell ops for each AST node.
///
/// Tape: `[result=0 | main locals | inline frames | scratch…]`
/// Cell 0 is reserved for main's return value (keeps it off `scratch0`, which
/// CopyCell/AddCell use as their temporary). Calls are inlined into the frame
/// pool; recursion is rejected earlier.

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
    std::size_t length = 1;  ///< 1 for scalars; N for `uint8[N]`.
    bool is_mutable = false;
    bool is_array = false;
    TypeName type = TypeName::Uint8;
};

[[nodiscard]] bool is_byte_literal(ExpressionKind kind) {
    return kind == ExpressionKind::Uint8Literal ||
           kind == ExpressionKind::CharLiteral;
}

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

struct Lowering {
    Diagnostics& diagnostics;
    const Program& program;
    std::unordered_map<std::string, const FunctionDefinition*> functions;
    std::unordered_map<std::string, LocalBinding> locals;
    std::unordered_set<std::string> inlining;
    IrModule module;

    std::size_t frame_base = 0;
    std::size_t frame_ptr = 0;

    // Scratch = reserved tape cells used as compiler temporaries (BF has no
    // registers). Not language locals; any helper may overwrite them.
    std::size_t scratch0 = 0;  ///< CopyCell/AddCell only — do not hold values across them.
    std::size_t scratch1 = 0;  ///< General temp (add/sub RHS, compare LHS copy, …).
    std::size_t scratch2 = 0;  ///< General temp (compare RHS, div working copy, …).
    std::size_t scratch3 = 0;  ///< General temp (is_zero/invert_bool, index match, …).
    std::size_t scratch4 = 0;  ///< Mul counter / div remainder.
    std::size_t scratch5 = 0;  ///< Mul factor / div divisor.
    std::size_t continue_flag = 0;  ///< Div loop latch (`less_than_into` uses branch_flag).
    std::size_t cond_cell = 0;      ///< if/while/for condition value.
    std::size_t branch_flag = 0;    ///< Secondary arm (else, short-circuit, < internals).
    std::size_t zero_probe = 0;     ///< Scratch copy for zero-tests.
    std::size_t break_flag = 0;     ///< Set by break; loop recheck clears cond.
    std::size_t index_flag = 0;     ///< Hit flag in variable-index scan.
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

    void subtract_into(std::size_t amount_cell, std::size_t target) {
        go_to(amount_cell);
        loop_open();
        sub_immediate(1);
        go_to(target);
        sub_immediate(1);
        go_to(amount_cell);
        loop_close();
    }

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

    [[nodiscard]] bool load_uint8(const Expression& expression,
                                  std::size_t dest) {
        if (is_byte_literal(expression.kind)) {
            set_immediate(dest, expression.uint8_value);
            return true;
        }
        return eval_into(expression, dest);
    }

    /// Prefer `preferred`, but not scratch0/4/5/continue_flag (arith/CopyCell clash).
    [[nodiscard]] std::size_t arith_accumulator(std::size_t preferred) const {
        if (preferred == scratch0 || preferred == scratch4 ||
            preferred == scratch5 || preferred == continue_flag) {
            return cond_cell;
        }
        return preferred;
    }

    /// One division step. Preconditions: scratch4=rem, scratch5=div, quot cleared
    /// or holding the running quotient. Uses continue_flag / index_flag / zero_probe.
    void emit_div_step(std::size_t quot_cell) {
        // rem_lt_div = (scratch4 < scratch5); less_than_into destroys its inputs.
        copy_cell(scratch4, scratch1);
        copy_cell(scratch5, scratch2);
        less_than_into(scratch1, scratch2, zero_probe);

        // if (rem < div) stop; else rem -= div, ++quot
        set_immediate(index_flag, 1);

        go_to(zero_probe);
        loop_open();
        clear();
        set_immediate(index_flag, 0);
        set_immediate(continue_flag, 0);
        go_to(zero_probe);
        loop_close();

        go_to(index_flag);
        loop_open();
        clear();
        copy_cell(scratch5, scratch2);
        subtract_into(scratch2, scratch4);
        go_to(quot_cell);
        add_immediate(1);
        go_to(index_flag);
        loop_close();
    }

    void less_than_into(std::size_t a_cell, std::size_t b_cell,
                        std::size_t dest) {
        set_immediate(dest, 0);
        go_to(b_cell);
        loop_open();
        copy_cell(a_cell, zero_probe);
        is_zero_into(zero_probe, scratch3);

        set_immediate(branch_flag, 1);
        go_to(scratch3);
        loop_open();
        set_immediate(branch_flag, 0);
        set_immediate(dest, 1);
        go_to(b_cell);
        clear();
        go_to(scratch3);
        clear();
        loop_close();

        go_to(branch_flag);
        loop_open();
        go_to(a_cell);
        sub_immediate(1);
        go_to(b_cell);
        sub_immediate(1);
        go_to(branch_flag);
        clear();
        loop_close();

        go_to(b_cell);
        loop_close();
    }

    [[nodiscard]] std::optional<LocalBinding> lookup_binding(
        const std::string& name) {
        const auto it = locals.find(name);
        if (it == locals.end()) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "unknown variable");
            return std::nullopt;
        }
        return it->second;
    }

    [[nodiscard]] bool is_uint8_operand(const Expression& expression) {
        if (is_byte_literal(expression.kind) ||
            expression.kind == ExpressionKind::Index ||
            expression.kind == ExpressionKind::Negate) {
            return true;
        }
        if (expression.kind == ExpressionKind::Variable) {
            const auto it = locals.find(expression.name);
            return it != locals.end() && !it->second.is_array &&
                   it->second.type == TypeName::Uint8;
        }
        if (expression.kind == ExpressionKind::Call) {
            const auto it = functions.find(expression.name);
            return it != functions.end() &&
                   it->second->return_type == TypeName::Uint8;
        }
        if (expression.kind == ExpressionKind::Add ||
            expression.kind == ExpressionKind::Sub ||
            expression.kind == ExpressionKind::Mul ||
            expression.kind == ExpressionKind::Div ||
            expression.kind == ExpressionKind::Mod) {
            return expression.left && expression.right &&
                   is_uint8_operand(*expression.left) &&
                   is_uint8_operand(*expression.right);
        }
        return false;
    }

    [[nodiscard]] bool expression_ok(const Expression& expression);
    [[nodiscard]] bool eval_into(const Expression& expression,
                                 std::size_t dest_cell);
    [[nodiscard]] bool lower_statements(const std::vector<Statement>& statements);
    [[nodiscard]] bool lower_statement(const Statement& statement);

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

        if (is_byte_literal(left.kind) && is_byte_literal(right.kind)) {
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
        if (is_byte_literal(right.kind)) {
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

    /// Repeated add: product += right, left times. scratch4=count, scratch5=factor.
    [[nodiscard]] bool eval_mul(const Expression& expression,
                                std::size_t dest_cell) {
        const Expression& left = *expression.left;
        const Expression& right = *expression.right;

        if (is_byte_literal(left.kind) && is_byte_literal(right.kind)) {
            set_immediate(dest_cell,
                          static_cast<std::uint8_t>(left.uint8_value *
                                                    right.uint8_value));
            return true;
        }

        const std::size_t product = arith_accumulator(dest_cell);
        if (!eval_into(left, product)) {
            return false;
        }
        copy_cell(product, scratch4);  // before RHS eval clobbers product
        if (!load_uint8(right, scratch5)) {
            return false;
        }

        set_immediate(product, 0);
        go_to(scratch4);
        loop_open();
        add_cell(scratch5, product);
        go_to(scratch4);
        sub_immediate(1);
        loop_close();

        if (product != dest_cell) {
            copy_cell(product, dest_cell);
        }
        return true;
    }

    /// while (!(rem < div)) { rem -= div; ++quot }. scratch4=rem, scratch5=div.
    [[nodiscard]] bool eval_div_or_mod(const Expression& expression,
                                       std::size_t dest_cell, bool modulo) {
        const Expression& left = *expression.left;
        const Expression& right = *expression.right;

        if (is_byte_literal(right.kind) && right.uint8_value == 0) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "division by zero");
            return false;
        }

        if (is_byte_literal(left.kind) && is_byte_literal(right.kind)) {
            const std::uint8_t value =
                modulo ? static_cast<std::uint8_t>(left.uint8_value %
                                                   right.uint8_value)
                       : static_cast<std::uint8_t>(left.uint8_value /
                                                   right.uint8_value);
            set_immediate(dest_cell, value);
            return true;
        }

        const std::size_t quot = arith_accumulator(dest_cell);
        if (!eval_into(left, quot)) {
            return false;
        }
        copy_cell(quot, scratch4);
        if (!load_uint8(right, scratch5)) {
            return false;
        }
        set_immediate(quot, 0);

        set_immediate(continue_flag, 1);
        go_to(continue_flag);
        loop_open();
        emit_div_step(quot);
        go_to(continue_flag);
        loop_close();

        if (modulo) {
            copy_cell(scratch4, dest_cell);
        } else if (quot != dest_cell) {
            copy_cell(quot, dest_cell);
        }
        return true;
    }

    [[nodiscard]] bool eval_and(const Expression& expression,
                                std::size_t dest_cell) {
        if (!eval_into(*expression.left, dest_cell)) {
            return false;
        }

        // branch_flag = (left != 0); dest cleared
        set_immediate(branch_flag, 0);
        go_to(dest_cell);
        loop_open();
        clear();
        set_immediate(branch_flag, 1);
        go_to(dest_cell);
        loop_close();

        go_to(branch_flag);
        loop_open();
        clear();
        if (!eval_into(*expression.right, dest_cell)) {
            return false;
        }
        go_to(branch_flag);
        loop_close();
        return true;
    }

    [[nodiscard]] bool eval_or(const Expression& expression,
                               std::size_t dest_cell) {
        if (!eval_into(*expression.left, dest_cell)) {
            return false;
        }

        // branch_flag = (left == 0)
        copy_cell(dest_cell, zero_probe);
        is_zero_into(zero_probe, branch_flag);

        go_to(branch_flag);
        loop_open();
        clear();
        if (!eval_into(*expression.right, dest_cell)) {
            return false;
        }
        go_to(branch_flag);
        loop_close();
        return true;
    }

    [[nodiscard]] bool eval_index(const Expression& expression,
                                  std::size_t dest_cell) {
        const auto binding = lookup_binding(expression.name);
        if (!binding) {
            return false;
        }
        if (!binding->is_array) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "index requires an array");
            return false;
        }
        if (!expression.left) {
            return false;
        }
        const Expression& index = *expression.left;
        if (is_byte_literal(index.kind)) {
            if (index.uint8_value >= binding->length) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "array index out of bounds");
                return false;
            }
            copy_cell(binding->cell + index.uint8_value, dest_cell);
            return true;
        }
        if (binding->length > 256) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "variable index requires array length <= 256");
            return false;
        }
        // Keep index in zero_probe so we can still clear dest (may be scratch1).
        if (!eval_into(index, zero_probe)) {
            return false;
        }
        set_immediate(dest_cell, 0);
        for (std::size_t offset = 0; offset < binding->length; ++offset) {
            copy_cell(zero_probe, scratch2);
            set_immediate(scratch3, static_cast<std::uint8_t>(offset));
            subtract_into(scratch3, scratch2);
            is_zero_into(scratch2, index_flag);
            go_to(index_flag);
            loop_open();
            copy_cell(binding->cell + offset, dest_cell);
            go_to(index_flag);
            clear();
            loop_close();
        }
        return true;
    }

    [[nodiscard]] bool store_index(const std::string& name,
                                   const Expression& index,
                                   const Expression& value) {
        const auto binding = lookup_binding(name);
        if (!binding) {
            return false;
        }
        if (!binding->is_array) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "index requires an array");
            return false;
        }
        if (!binding->is_mutable) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "cannot assign to immutable variable");
            return false;
        }
        // Value goes in scratch1 — scratch0 is the CopyCell temporary.
        if (!eval_into(value, scratch1)) {
            return false;
        }
        if (is_byte_literal(index.kind)) {
            if (index.uint8_value >= binding->length) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "array index out of bounds");
                return false;
            }
            copy_cell(scratch1, binding->cell + index.uint8_value);
            return true;
        }
        if (binding->length > 256) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "variable index requires array length <= 256");
            return false;
        }
        // Hold the value in cond_cell (idle between statements). Do not park it in
        // scratch0 — CopyCell uses scratch0 as its temporary and would corrupt it.
        copy_cell(scratch1, cond_cell);
        if (!eval_into(index, zero_probe)) {
            return false;
        }
        for (std::size_t offset = 0; offset < binding->length; ++offset) {
            copy_cell(zero_probe, scratch2);
            set_immediate(scratch3, static_cast<std::uint8_t>(offset));
            subtract_into(scratch3, scratch2);
            is_zero_into(scratch2, index_flag);
            go_to(index_flag);
            loop_open();
            copy_cell(cond_cell, binding->cell + offset);
            go_to(index_flag);
            clear();
            loop_close();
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
            if (parameter.array_length > 0) {
                if (argument.kind != ExpressionKind::Variable) {
                    diagnostics.emit(DiagnosticSeverity::Error, {},
                                     "array argument must be an array name");
                    inlining.erase(callee.name);
                    locals = std::move(saved_locals);
                    frame_ptr = saved_frame;
                    return false;
                }
                const auto binding = lookup_binding(argument.name);
                if (!binding || !binding->is_array ||
                    binding->length != parameter.array_length) {
                    diagnostics.emit(DiagnosticSeverity::Error, {},
                                     "array argument length mismatch");
                    inlining.erase(callee.name);
                    locals = std::move(saved_locals);
                    frame_ptr = saved_frame;
                    return false;
                }
                if (parameter.is_mutable && !binding->is_mutable) {
                    diagnostics.emit(DiagnosticSeverity::Error, {},
                                     "cannot pass immutable array as mut");
                    inlining.erase(callee.name);
                    locals = std::move(saved_locals);
                    frame_ptr = saved_frame;
                    return false;
                }
                locals[parameter.name] = LocalBinding{
                    binding->cell, binding->length, parameter.is_mutable, true,
                    TypeName::Uint8};
            } else {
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
                locals[parameter.name] = LocalBinding{
                    cell, 1, parameter.is_mutable, false, parameter.type};
                if (!eval_into(argument, cell)) {
                    inlining.erase(callee.name);
                    locals = std::move(saved_locals);
                    frame_ptr = saved_frame;
                    return false;
                }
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
                    const std::size_t length =
                        statement.array_length == 0 ? 1 : statement.array_length;
                    const bool is_array = statement.array_length > 0;
                    if (is_array && statement.type != TypeName::Uint8) {
                        diagnostics.emit(DiagnosticSeverity::Error, {},
                                         "only uint8 arrays are supported");
                        return false;
                    }
                    locals.emplace(
                        statement.name,
                        LocalBinding{frame_ptr, length, statement.is_mutable,
                                     is_array, statement.type});
                    frame_ptr += length;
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

    [[nodiscard]] bool lower_assignment(const Statement& statement) {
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

    [[nodiscard]] bool lower_declaration(const Statement& statement) {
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
        set_immediate(branch_flag, 1);
        go_to(break_flag);
        loop_open();
        set_immediate(branch_flag, 0);
        set_immediate(cond_cell, 0);
        go_to(break_flag);
        clear();
        loop_close();

        go_to(branch_flag);
        loop_open();
        if (after_body != nullptr && !(*after_body)()) {
            return false;
        }
        if (!eval_into(condition, cond_cell)) {
            return false;
        }
        go_to(branch_flag);
        clear();
        loop_close();

        go_to(cond_cell);
        loop_close();
        return true;
    }

    [[nodiscard]] bool lower_if(const Statement& statement) {
        if (!eval_into(statement.condition, cond_cell)) {
            return false;
        }
        set_immediate(branch_flag, 1);
        go_to(cond_cell);
        loop_open();
        set_immediate(branch_flag, 0);
        if (!lower_statements(statement.then_body)) {
            return false;
        }
        go_to(cond_cell);
        clear();
        loop_close();

        go_to(branch_flag);
        loop_open();
        if (!lower_statements(statement.else_body)) {
            return false;
        }
        go_to(branch_flag);
        clear();
        loop_close();
        return true;
    }

    [[nodiscard]] bool lower_for(const Statement& statement) {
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

    [[nodiscard]] bool lower_print(const Statement& statement) {
        if (!eval_into(statement.expression, scratch1)) {
            return false;
        }
        emit(IrInstruction{IrInstructionKind::OutputCell, scratch1, 0, 0});
        return true;
    }

    [[nodiscard]] bool lower_read(const Statement& statement) {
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

    [[nodiscard]] bool lower_break() {
        if (loop_depth == 0) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "break outside of loop");
            return false;
        }
        set_immediate(break_flag, 1);
        return true;
    }
};

bool Lowering::expression_ok(const Expression& expression) {
    switch (expression.kind) {
        case ExpressionKind::Uint8Literal:
        case ExpressionKind::CharLiteral:
        case ExpressionKind::BoolLiteral:
        case ExpressionKind::Variable:
        case ExpressionKind::Index:
        case ExpressionKind::Call:
            return true;
        case ExpressionKind::ArrayLiteral:
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "array literal not allowed here");
            return false;
        case ExpressionKind::Negate:
            return expression.right && expression_ok(*expression.right);
        case ExpressionKind::Add:
        case ExpressionKind::Sub:
        case ExpressionKind::Mul:
        case ExpressionKind::Div:
        case ExpressionKind::Mod:
        case ExpressionKind::And:
        case ExpressionKind::Or:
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
            const auto binding = lookup_binding(expression.name);
            if (!binding) {
                return false;
            }
            if (binding->is_array) {
                diagnostics.emit(DiagnosticSeverity::Error, {},
                                 "array value requires an index");
                return false;
            }
            copy_cell(binding->cell, dest_cell);
            return true;
        }
        case ExpressionKind::Index:
            return eval_index(expression, dest_cell);
        case ExpressionKind::Call:
            return eval_call(expression, dest_cell, false);
        case ExpressionKind::Negate: {
            if (!eval_into(*expression.right, dest_cell)) {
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
        case ExpressionKind::Add:
            return eval_add_or_sub(expression, dest_cell, false);
        case ExpressionKind::Sub:
            return eval_add_or_sub(expression, dest_cell, true);
        case ExpressionKind::Mul:
            return eval_mul(expression, dest_cell);
        case ExpressionKind::Div:
            return eval_div_or_mod(expression, dest_cell, false);
        case ExpressionKind::Mod:
            return eval_div_or_mod(expression, dest_cell, true);
        case ExpressionKind::And:
            return eval_and(expression, dest_cell);
        case ExpressionKind::Or:
            return eval_or(expression, dest_cell);
        case ExpressionKind::Equal:
        case ExpressionKind::NotEqual:
        case ExpressionKind::Less:
        case ExpressionKind::LessEqual:
        case ExpressionKind::Greater:
        case ExpressionKind::GreaterEqual:
            return eval_compare(expression, dest_cell);
        case ExpressionKind::ArrayLiteral:
            return false;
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

bool Lowering::lower_statement(const Statement& statement) {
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
            return eval_call(statement.expression, scratch0, true);
    }
    return false;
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
    std::size_t next_cell = 1;  // leave cell 0 for the result
    bool ok = true;
    collect_main_locals(main->statements, planned, next_cell, diagnostics, ok);
    if (!ok) {
        return std::nullopt;
    }

    std::unordered_set<std::string> stack;
    const std::size_t frame_pool =
        max_inline_frame(*main, functions, stack, diagnostics, ok);
    if (!ok) {
        return std::nullopt;
    }

    const std::size_t frame_base = next_cell;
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
    lowering.scratch4 = scratch_base + 4;
    lowering.scratch5 = scratch_base + 5;
    lowering.continue_flag = scratch_base + 6;
    lowering.cond_cell = scratch_base + 7;
    lowering.branch_flag = scratch_base + 8;
    lowering.zero_probe = scratch_base + 9;
    lowering.break_flag = scratch_base + 10;
    lowering.index_flag = scratch_base + 11;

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
