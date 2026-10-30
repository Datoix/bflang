/// @file ir_call.cpp
/// Inlined function calls: bind arguments, plan callee locals, lower body.

#include "bflang/ir/lowering.hpp"

#include <utility>

namespace bflang {
namespace {

/// Restores caller locals / frame / inlining set when the call returns or fails.
struct CallFrameGuard {
    LoweringContext& context;
    std::string callee_name;
    std::unordered_map<std::string, LocalBinding> saved_locals;
    std::size_t saved_frame = 0;

    CallFrameGuard(LoweringContext& context_in, std::string name)
        : context(context_in),
          callee_name(std::move(name)),
          saved_locals(context.locals),
          saved_frame(context.frame_ptr) {
        context.inlining.insert(callee_name);
    }

    CallFrameGuard(const CallFrameGuard&) = delete;
    CallFrameGuard& operator=(const CallFrameGuard&) = delete;

    ~CallFrameGuard() {
        context.inlining.erase(callee_name);
        context.locals = std::move(saved_locals);
        context.frame_ptr = saved_frame;
    }
};

}  // namespace

bool LoweringContext::bind_call_argument(const Parameter& parameter,
                                         const Expression& argument) {
    if (parameter.array_length > 0) {
        if (argument.kind != ExpressionKind::Variable) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "array argument must be an array name");
            return false;
        }
        const auto binding = lookup_binding(argument.name);
        if (!binding || !binding->is_array ||
            binding->length != parameter.array_length) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "array argument length mismatch");
            return false;
        }
        if (parameter.is_mutable && !binding->is_mutable) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "cannot pass immutable array as mut");
            return false;
        }
        locals[parameter.name] = LocalBinding{
            binding->cell, binding->length, parameter.is_mutable, true,
            TypeName::Uint8};
        return true;
    }

    if (parameter.type != TypeName::Uint8 &&
        parameter.type != TypeName::Bool) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "unsupported parameter type");
        return false;
    }
    const std::size_t cell = frame_ptr++;
    locals[parameter.name] = LocalBinding{
        cell, 1, parameter.is_mutable, false, parameter.type};
    return eval_into(argument, cell);
}

bool LoweringContext::bind_call_arguments(
    const FunctionDefinition& callee, const std::vector<Expression>& args) {
    for (std::size_t i = 0; i < callee.parameters.size(); ++i) {
        if (!bind_call_argument(callee.parameters[i], args[i])) {
            return false;
        }
    }
    return true;
}

bool LoweringContext::plan_callee_locals(
    const std::vector<Statement>& statements) {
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
            locals.emplace(statement.name,
                           LocalBinding{frame_ptr, length, statement.is_mutable,
                                        is_array, statement.type});
            frame_ptr += length;
        }
        if (statement.kind == StatementKind::If) {
            if (!plan_callee_locals(statement.then_body) ||
                !plan_callee_locals(statement.else_body)) {
                return false;
            }
        } else if (statement.kind == StatementKind::While ||
                   statement.kind == StatementKind::For) {
            if (!plan_callee_locals(statement.then_body)) {
                return false;
            }
        }
    }
    return true;
}

bool LoweringContext::eval_call(const Expression& expression,
                                std::size_t dest_cell, bool allow_void) {
    const auto it = functions.find(expression.name);
    if (it == functions.end()) {
        diagnostics.emit(DiagnosticSeverity::Error, {}, "unknown function");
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

    CallFrameGuard guard{*this, callee.name};

    if (!bind_call_arguments(callee, expression.elements)) {
        return false;
    }
    if (!plan_callee_locals(callee.statements)) {
        return false;
    }
    if (!lower_statements(callee.statements)) {
        return false;
    }
    if (callee.return_type == TypeName::Void) {
        return true;
    }
    return eval_into(callee.result, dest_cell);
}

}  // namespace bflang
