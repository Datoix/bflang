/// @file ir_call.cpp
/// Calls: inline acyclic helpers; stack-dispatch recursive functions.

#include "bflang/ir/lowering.hpp"

#include <utility>

namespace bflang {
namespace {

/// Restores caller locals / frame / inlining set when an inlined call returns.
struct CallFrameGuard {
    LoweringContext& context;
    std::string callee_name;
    std::unordered_map<std::string, LocalBinding> saved_locals;
    std::size_t saved_frame = 0;

    CallFrameGuard(LoweringContext& context_in, std::string name)
        : context(context_in),
          callee_name(std::move(name)),
          saved_locals(context.locals),
          saved_frame(context.frames.frame_ptr) {
        context.inlining.insert(callee_name);
    }

    CallFrameGuard(const CallFrameGuard&) = delete;
    CallFrameGuard& operator=(const CallFrameGuard&) = delete;

    ~CallFrameGuard() {
        context.inlining.erase(callee_name);
        context.locals = std::move(saved_locals);
        context.frames.frame_ptr = saved_frame;
    }
};

/// Evaluate scalar arguments into this call's private parking window.
///
/// Arguments are evaluated while the *caller's* `locals` map is still the
/// active one. Binding a parameter first would insert its name into `locals`,
/// so an argument reusing that name (`f1(x)` where the caller also has `x`)
/// would read the fresh callee slot instead of the caller's variable.
///
/// The window is reserved from `frames.arg_park_cursor` up front, so a call nested in
/// an argument parks above cells this call has not filled yet.
[[nodiscard]] bool eval_args_to_park(LoweringContext& context,
                                     const FunctionDefinition& callee,
                                     const std::vector<Expression>& args,
                                     std::vector<std::size_t>& scalar_cells) {
    scalar_cells.clear();
    std::size_t scalar_count = 0;
    for (const Parameter& parameter : callee.parameters) {
        if (parameter.array_length == 0) {
            ++scalar_count;
        }
    }
    std::size_t park = context.scratch.arg_park_base + context.frames.arg_park_cursor;
    context.frames.arg_park_cursor += scalar_count;
    for (std::size_t i = 0; i < callee.parameters.size(); ++i) {
        const Parameter& parameter = callee.parameters[i];
        const Expression& argument = args[i];
        if (parameter.array_length > 0) {
            continue;
        }
        if (!context.eval_into(argument, park)) {
            return false;
        }
        scalar_cells.push_back(park);
        ++park;
    }
    return true;
}

}  // namespace

bool LoweringContext::bind_call_argument(const Parameter& parameter,
                                         const Expression& argument,
                                         std::size_t park_cell) {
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
    // The value already sits in `park_cell`. Copy it down and only then publish
    // the name: evaluating here would let the parameter shadow the caller's
    // variable of the same name.
    const std::size_t cell = frames.frame_ptr++;
    emitter.copy_cell(park_cell, cell);
    locals[parameter.name] = LocalBinding{
        cell, 1, parameter.is_mutable, false, parameter.type};
    return true;
}

bool LoweringContext::bind_call_arguments(
    const FunctionDefinition& callee, const std::vector<Expression>& args,
    const std::vector<std::size_t>& scalar_parks) {
    std::size_t park_index = 0;
    for (std::size_t i = 0; i < callee.parameters.size(); ++i) {
        const Parameter& parameter = callee.parameters[i];
        // Array params alias the caller's cells, so they hold no park slot.
        const std::size_t park =
            parameter.array_length > 0 ? 0 : scalar_parks[park_index++];
        if (!bind_call_argument(parameter, args[i], park)) {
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
            // Same rules as `main`; keeping one copy is what stops the two
            // planners from disagreeing about `for`-init and scalar types.
            if (const char* error = local_declaration_error(
                    statement.type, statement.array_length, statement.kind)) {
                diagnostics.emit(DiagnosticSeverity::Error, {}, error);
                return false;
            }
            const std::size_t length =
                statement.array_length == 0 ? 1 : statement.array_length;
            const bool is_array = statement.array_length > 0;
            locals.emplace(statement.name,
                           LocalBinding{frames.frame_ptr, length, statement.is_mutable,
                                        is_array, statement.type});
            frames.frame_ptr += length;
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

bool LoweringContext::emit_main_call(const Expression& expression,
                                     std::size_t dest_cell, bool allow_void) {
    const FunctionDefinition& callee = *functions.at(expression.name);
    if (expression.elements.size() != callee.parameters.size()) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "wrong number of arguments");
        return false;
    }
    if (callee.return_type == TypeName::Void && !allow_void) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "void call cannot be used as a value");
        return false;
    }

    const std::size_t saved_park = frames.arg_park_cursor;
    std::vector<std::size_t> scalar_parks;
    if (!eval_args_to_park(*this, callee, expression.elements, scalar_parks)) {
        return false;
    }

    // Setup active frame: cont=0, copy scalar args, bind array names into
    // locals only for validation — body already lowered with its own map.
    emitter.set_immediate(tape.frame_base + kFrameContinuationSlot, 0);
    std::size_t slot = tape.frame_base + 1;
    std::size_t park_index = 0;
    for (std::size_t i = 0; i < callee.parameters.size(); ++i) {
        const Parameter& parameter = callee.parameters[i];
        if (parameter.array_length > 0) {
            diagnostics.emit(
                DiagnosticSeverity::Error, {},
                "recursive functions cannot take array parameters");
            return false;
        }
        emitter.copy_cell(scalar_parks[park_index++], slot++);
    }
    frames.arg_park_cursor = saved_park;  // parks have been copied into frame slots

    emitter.set_immediate(tape.depth_cell, 0);
    frames.set_next_dispatch_block(frames.function_entry_id.at(callee.name));
    emit_dispatch_loop();
    if (callee.return_type != TypeName::Void) {
        emitter.copy_cell(tape.return_cell, dest_cell);
    }
    return true;
}

bool LoweringContext::emit_stack_call(const Expression& expression,
                                      std::size_t continuation_id,
                                      bool allow_void) {
    const FunctionDefinition& callee = *functions.at(expression.name);
    if (expression.elements.size() != callee.parameters.size()) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "wrong number of arguments");
        return false;
    }
    if (callee.return_type == TypeName::Void && !allow_void) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "void call cannot be used as a value");
        return false;
    }
    for (const Parameter& parameter : callee.parameters) {
        if (parameter.array_length > 0) {
            diagnostics.emit(
                DiagnosticSeverity::Error, {},
                "recursive functions cannot take array parameters");
            return false;
        }
    }

    const std::size_t saved_park = frames.arg_park_cursor;
    std::vector<std::size_t> scalar_parks;
    if (!eval_args_to_park(*this, callee, expression.elements, scalar_parks)) {
        return false;
    }

    save_active_frame_to_stack();
    emitter.go_to(tape.depth_cell);
    emitter.add_immediate(1);

    emitter.set_immediate(tape.frame_base + kFrameContinuationSlot,
                  static_cast<std::uint8_t>(continuation_id));
    std::size_t slot = tape.frame_base + 1;
    for (std::size_t park : scalar_parks) {
        emitter.copy_cell(park, slot++);
    }
    frames.arg_park_cursor = saved_park;  // parks have been copied into frame slots
    frames.set_next_dispatch_block(frames.function_entry_id.at(callee.name));
    return true;
}

bool LoweringContext::lower_call_binding(const Expression& call,
                                         std::size_t dest_cell,
                                         bool allow_void) {
    const auto it = functions.find(call.name);
    if (it == functions.end()) {
        diagnostics.emit(DiagnosticSeverity::Error, {}, "unknown function");
        return false;
    }
    if (recursive_functions.contains(call.name)) {
        if (!inside_stack_function) {
            return emit_main_call(call, dest_cell, allow_void);
        }
        const std::size_t cont = frames.allocate_block_id();
        if (!emit_stack_call(call, cont, allow_void)) {
            return false;
        }
        frames.end_block();
        frames.begin_block(cont);
        if (!allow_void || it->second->return_type != TypeName::Void) {
            emitter.copy_cell(tape.return_cell, dest_cell);
        }
        return true;
    }
    return eval_call(call, dest_cell, allow_void);
}

bool LoweringContext::eval_call(const Expression& expression,
                                std::size_t dest_cell, bool allow_void) {
    const auto it = functions.find(expression.name);
    if (it == functions.end()) {
        diagnostics.emit(DiagnosticSeverity::Error, {}, "unknown function");
        return false;
    }
    const FunctionDefinition& callee = *it->second;

    if (recursive_functions.contains(callee.name)) {
        if (inside_stack_function) {
            diagnostics.emit(
                DiagnosticSeverity::Error, {},
                "recursive call result must be assigned to a local first");
            return false;
        }
        return emit_main_call(expression, dest_cell, allow_void);
    }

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

    // Evaluate arguments first, while the caller's bindings are still the
    // active ones, then bind. See `eval_args_to_park`.
    const std::size_t saved_park = frames.arg_park_cursor;
    std::vector<std::size_t> scalar_parks;
    if (!eval_args_to_park(*this, callee, expression.elements, scalar_parks)) {
        return false;
    }

    CallFrameGuard guard{*this, callee.name};

    if (!bind_call_arguments(callee, expression.elements, scalar_parks)) {
        return false;
    }
    frames.arg_park_cursor = saved_park;  // parks have been copied into frame slots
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
