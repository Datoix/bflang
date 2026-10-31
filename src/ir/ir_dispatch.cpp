/// @file ir_dispatch.cpp
/// Lower recursive functions into dispatch blocks and emit the fn_id loop.

#include "bflang/ir/lowering.hpp"

namespace bflang {
namespace {

void emit_if_fn_equals(LoweringContext& context, std::size_t block_id,
                       const std::vector<IrInstruction>& body) {
    context.copy_cell(context.tape.fn_id_cell, context.tape.work0);
    if (block_id > 0) {
        context.go_to(context.tape.work0);
        context.sub_immediate(static_cast<std::uint8_t>(block_id));
    }
    context.is_zero_into(context.tape.work0, context.tape.work1);
    context.go_to(context.tape.work1);
    context.loop_open();
    for (const IrInstruction& instruction : body) {
        context.emit(instruction);
    }
    context.go_to(context.tape.work1);
    context.clear();
    context.loop_close();
}

}  // namespace

void LoweringContext::emit_dispatch_loop() {
    copy_cell(tape.fn_id_cell, tape.dispatch_flag);
    go_to(tape.dispatch_flag);
    loop_open();
    for (const DispatchBlock& block : dispatch_blocks) {
        emit_if_fn_equals(*this, block.id, block.instructions);
    }
    copy_cell(tape.fn_id_cell, tape.dispatch_flag);
    go_to(tape.dispatch_flag);
    loop_close();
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
