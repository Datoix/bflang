/// @file ir_dispatch.cpp
/// Dispatch-block wiring and recursive function body lowering.

#include "bflang/ir/lowering.hpp"

namespace bflang {
namespace {

void emit_if_dispatch_block_equals(LoweringContext& context,
                                   std::size_t dispatch_block_id,
                                   const std::vector<IrInstruction>& body) {
    context.emitter.copy_cell(context.tape.fn_id_cell, context.scratch.work0);
    if (dispatch_block_id > 0) {
        context.emitter.go_to(context.scratch.work0);
        context.emitter.sub_immediate(static_cast<std::uint8_t>(dispatch_block_id));
    }
    context.is_zero_into(context.scratch.work0, context.scratch.work1);
    context.emitter.go_to(context.scratch.work1);
    context.emitter.loop_open();
    for (const IrInstruction& instruction : body) {
        context.emitter.emit(instruction);
    }
    context.emitter.go_to(context.scratch.work1);
    context.emitter.clear();
    context.emitter.loop_close();
}

}  // namespace

void LoweringContext::set_next_dispatch_block(std::size_t dispatch_block_id) {
    emitter.set_immediate(tape.fn_id_cell,
                  static_cast<std::uint8_t>(dispatch_block_id));
}

void LoweringContext::branch_on_condition_cell(std::size_t when_nonzero_block,
                                               std::size_t when_zero_block) {
    set_next_dispatch_block(when_zero_block);
    emitter.go_to(scratch.condition_cell);
    emitter.loop_open();
    set_next_dispatch_block(when_nonzero_block);
    emitter.go_to(scratch.condition_cell);
    emitter.clear();
    emitter.loop_close();
}

void LoweringContext::emit_dispatch_loop() {
    emitter.copy_cell(tape.fn_id_cell, scratch.dispatch_flag);
    emitter.go_to(scratch.dispatch_flag);
    emitter.loop_open();
    for (const DispatchBlock& block : dispatch_blocks) {
        emit_if_dispatch_block_equals(*this, block.id, block.instructions);
    }
    emitter.copy_cell(tape.fn_id_cell, scratch.dispatch_flag);
    emitter.go_to(scratch.dispatch_flag);
    emitter.loop_close();
}

bool LoweringContext::lower_stack_function_body(
    const FunctionDefinition& function) {
    const std::size_t entry_id = function_entry_id.at(function.name);
    begin_block(entry_id);
    inside_stack_function = true;

    locals.clear();
    frame_ptr = tape.frame_base + 1;  // slot 0 = continuation

    for (const Parameter& parameter : function.parameters) {
        if (parameter.type != TypeName::Uint8 &&
            parameter.type != TypeName::Bool) {
            diagnostics.emit(DiagnosticSeverity::Error, {},
                             "unsupported parameter type");
            end_block();
            inside_stack_function = false;
            return false;
        }
        locals[parameter.name] = LocalBinding{
            frame_ptr++, 1, parameter.is_mutable, false, parameter.type};
    }
    if (!plan_callee_locals(function.statements)) {
        end_block();
        inside_stack_function = false;
        return false;
    }

    if (!lower_statements(function.statements)) {
        end_block();
        inside_stack_function = false;
        return false;
    }

    if (function.return_type == TypeName::Void) {
        emit_return_from_stack_function();
        end_block();
        inside_stack_function = false;
        return true;
    }

    if (function.result.kind == ExpressionKind::Call) {
        const std::size_t cont = allocate_block_id();
        if (!emit_stack_call(function.result, cont, false)) {
            end_block();
            inside_stack_function = false;
            return false;
        }
        end_block();
        begin_block(cont);
        emit_return_from_stack_function();
        end_block();
        inside_stack_function = false;
        return true;
    }

    if (!eval_into(function.result, tape.return_cell)) {
        end_block();
        inside_stack_function = false;
        return false;
    }
    emit_return_from_stack_function();
    end_block();
    inside_stack_function = false;
    return true;
}

bool LoweringContext::lower_stack_functions() {
    for (const FunctionDefinition& function : program.functions) {
        if (!recursive_functions.contains(function.name)) {
            continue;
        }
        function_entry_id[function.name] = allocate_block_id();
    }
    for (const FunctionDefinition& function : program.functions) {
        if (!recursive_functions.contains(function.name)) {
            continue;
        }
        if (!lower_stack_function_body(function)) {
            return false;
        }
    }
    return true;
}

}  // namespace bflang
