/// @file ir.cpp
/// Lowering entry: plan tape layout, run LoweringContext, format IR dumps.

#include "bflang/ir/ir.hpp"
#include "bflang/ir/lowering.hpp"

#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace bflang {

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

    const auto recursive = find_recursive_functions(functions);
    for (const std::string& name : recursive) {
        const FunctionDefinition& function = *functions.at(name);
        for (const Parameter& parameter : function.parameters) {
            if (parameter.array_length > 0) {
                diagnostics.emit(
                    DiagnosticSeverity::Error, {},
                    "recursive functions cannot take array parameters");
                return std::nullopt;
            }
        }
    }

    std::unordered_map<std::string, LocalBinding> planned;
    std::size_t next_cell = 1;  // leave cell 0 for the result
    bool ok = true;
    collect_main_locals(main->statements, planned, next_cell, diagnostics, ok);
    if (!ok) {
        return std::nullopt;
    }

    const std::size_t frame_stride = max_frame_stride(functions, recursive);
    const std::size_t frame_base = next_cell;
    const std::size_t depth_cell = frame_base + frame_stride;
    const std::size_t fn_id_cell = depth_cell + 1;
    const std::size_t return_cell = fn_id_cell + 1;
    const std::size_t stack_base = return_cell + 1;
    const std::size_t scratch_base =
        stack_base + kMaxCallDepth * frame_stride;

    TapeLayout tape{};
    tape.result_cell = 0;
    tape.frame_base = frame_base;
    tape.frame_stride = frame_stride;
    tape.max_call_depth = kMaxCallDepth;
    tape.depth_cell = depth_cell;
    tape.fn_id_cell = fn_id_cell;
    tape.return_cell = return_cell;
    tape.stack_base = stack_base;
    tape.copy_temp = scratch_base;
    tape.work0 = scratch_base + 1;
    tape.work1 = scratch_base + 2;
    tape.work2 = scratch_base + 3;
    tape.arith_counter = scratch_base + 4;
    tape.arith_operand = scratch_base + 5;
    tape.division_latch = scratch_base + 6;
    tape.bit_acc = scratch_base + 7;
    tape.condition_cell = scratch_base + 8;
    tape.secondary_arm = scratch_base + 9;
    tape.zero_probe = scratch_base + 10;
    tape.break_flag = scratch_base + 11;
    tape.continue_flag = scratch_base + 12;
    tape.statement_gate = scratch_base + 13;
    tape.index_flag = scratch_base + 14;
    tape.dispatch_flag = scratch_base + 15;
    tape.arg_park_base = scratch_base + 16;

    LoweringContext lowering{diagnostics, program, std::move(functions)};
    lowering.locals = planned;
    lowering.recursive_functions = recursive;
    lowering.tape = tape;
    lowering.frame_ptr = frame_base;
    lowering.module.scratch_cell = tape.copy_temp;
    lowering.module.depth_cell = tape.depth_cell;
    lowering.module.fn_id_cell = tape.fn_id_cell;
    lowering.module.return_cell = tape.return_cell;
    lowering.module.active_frame_base = tape.frame_base;
    lowering.module.stack_base = tape.stack_base;
    lowering.module.frame_stride = tape.frame_stride;
    lowering.module.max_call_depth = tape.max_call_depth;

    if (!recursive.empty() && !lowering.lower_stack_functions()) {
        return std::nullopt;
    }
    // Recursive lowering clears `locals` for each stack body — restore main.
    lowering.locals = planned;
    lowering.frame_ptr = frame_base;
    lowering.inside_stack_function = false;
    lowering.block_sink = nullptr;

    if (!lowering.lower_statements(main->statements)) {
        return std::nullopt;
    }
    if (!lowering.eval_into(main->result, tape.result_cell)) {
        return std::nullopt;
    }
    lowering.go_to(tape.result_cell);
    if (diagnostics.has_errors()) {
        return std::nullopt;
    }
    return std::move(lowering.module);
}

std::string format_ir_module(const IrModule& module) {
    std::ostringstream out;
    for (const IrInstruction& instruction : module.instructions) {
        switch (instruction.kind) {
            case IrInstructionKind::GoToCell:
                out << "GoToCell " << instruction.source_cell << '\n';
                break;
            case IrInstructionKind::ClearCell:
                out << "ClearCell\n";
                break;
            case IrInstructionKind::AddImmediate:
                out << "AddImmediate "
                    << static_cast<unsigned>(instruction.immediate) << '\n';
                break;
            case IrInstructionKind::SubImmediate:
                out << "SubImmediate "
                    << static_cast<unsigned>(instruction.immediate) << '\n';
                break;
            case IrInstructionKind::CopyCell:
                out << "CopyCell " << instruction.source_cell << " -> "
                    << instruction.destination_cell << '\n';
                break;
            case IrInstructionKind::AddCell:
                out << "AddCell " << instruction.source_cell << " -> "
                    << instruction.destination_cell << '\n';
                break;
            case IrInstructionKind::LoopOpen:
                out << "LoopOpen\n";
                break;
            case IrInstructionKind::LoopClose:
                out << "LoopClose\n";
                break;
            case IrInstructionKind::OutputCell:
                out << "OutputCell " << instruction.source_cell << '\n';
                break;
            case IrInstructionKind::InputCell:
                out << "InputCell -> " << instruction.destination_cell << '\n';
                break;
        }
    }
    return out.str();
}

}  // namespace bflang
