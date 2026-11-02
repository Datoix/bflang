#include "bflang/bf/interpreter.hpp"

#include <cstdint>
#include <istream>
#include <ostream>
#include <utility>
#include <vector>

namespace bflang {
namespace {

/// One bytecode op. `Add`/`Move` collapse runs of `+-` / `><` so the execute
/// loop does far fewer iterations than character-by-character interpretation.
enum class Opcode : std::uint8_t {
    AdjustCell,      // arg = net +/− count (wraps as uint8 at runtime)
    AdjustPointer,   // arg = net >/< count
    WriteOutput,     // '.'
    ReadInput,       // ','
    JumpIfZero,      // '[' — arg = index of matching JumpIfNonZero
    JumpIfNonZero,   // ']' — arg = index of matching JumpIfZero
    Halt,
};

struct Instruction {
    Opcode opcode = Opcode::Halt;
    /// Adjust*: signed delta. Jump*: absolute index of the partner instruction.
    std::int32_t operand = 0;
};

/// Builds bytecode while scanning source. Pending cell/pointer deltas are held
/// until a different kind of command appears, then emitted as one instruction
/// (run-length encoding).
struct BytecodeBuilder {
    std::vector<Instruction> instructions;
    /// Indices of `[` JumpIfZero ops waiting for a matching `]`.
    std::vector<std::size_t> unclosed_brackets;
    std::int32_t pending_cell_delta = 0;
    std::int32_t pending_pointer_delta = 0;

    void emit_pending_cell_delta() {
        if (pending_cell_delta == 0) {
            return;
        }
        instructions.push_back(
            Instruction{Opcode::AdjustCell, pending_cell_delta});
        pending_cell_delta = 0;
    }

    void emit_pending_pointer_delta() {
        if (pending_pointer_delta == 0) {
            return;
        }
        instructions.push_back(
            Instruction{Opcode::AdjustPointer, pending_pointer_delta});
        pending_pointer_delta = 0;
    }

    /// Emit both pending deltas — needed before I/O, brackets, or end of input.
    void emit_all_pending() {
        emit_pending_cell_delta();
        emit_pending_pointer_delta();
    }

    void on_plus() {
        emit_pending_pointer_delta();
        ++pending_cell_delta;
    }

    void on_minus() {
        emit_pending_pointer_delta();
        --pending_cell_delta;
    }

    void on_right() {
        emit_pending_cell_delta();
        ++pending_pointer_delta;
    }

    void on_left() {
        emit_pending_cell_delta();
        --pending_pointer_delta;
    }

    void on_output() {
        emit_all_pending();
        instructions.push_back(Instruction{Opcode::WriteOutput, 0});
    }

    void on_input() {
        emit_all_pending();
        instructions.push_back(Instruction{Opcode::ReadInput, 0});
    }

    void on_open_bracket() {
        emit_all_pending();
        unclosed_brackets.push_back(instructions.size());
        instructions.push_back(Instruction{Opcode::JumpIfZero, 0});
    }

    /// @return false on a `]` with no matching `[`.
    [[nodiscard]] bool on_close_bracket() {
        emit_all_pending();
        if (unclosed_brackets.empty()) {
            return false;
        }
        const std::size_t open_index = unclosed_brackets.back();
        unclosed_brackets.pop_back();
        const auto close_index =
            static_cast<std::int32_t>(instructions.size());
        instructions[open_index].operand = close_index;
        instructions.push_back(Instruction{
            Opcode::JumpIfNonZero, static_cast<std::int32_t>(open_index)});
        return true;
    }

    /// @return false if any `[` was left unclosed.
    [[nodiscard]] bool finish() {
        emit_all_pending();
        if (!unclosed_brackets.empty()) {
            return false;
        }
        instructions.push_back(Instruction{Opcode::Halt, 0});
        return true;
    }
};

/// @return empty vector if brackets are unbalanced.
[[nodiscard]] std::vector<Instruction> compile(std::string_view program) {
    BytecodeBuilder builder;
    builder.instructions.reserve(program.size() / 2 + 8);

    for (const char command : program) {
        switch (command) {
            case '+':
                builder.on_plus();
                break;
            case '-':
                builder.on_minus();
                break;
            case '>':
                builder.on_right();
                break;
            case '<':
                builder.on_left();
                break;
            case '.':
                builder.on_output();
                break;
            case ',':
                builder.on_input();
                break;
            case '[':
                builder.on_open_bracket();
                break;
            case ']':
                if (!builder.on_close_bracket()) {
                    return {};
                }
                break;
            default:
                break;
        }
    }

    if (!builder.finish()) {
        return {};
    }
    return std::move(builder.instructions);
}

/// Run compiled bytecode, counting instructions so a runaway program can be
/// stopped. `Halt` is not counted: it is the absence of work, not a step.
[[nodiscard]] RunReport execute(const std::vector<Instruction>& bytecode,
                                Tape& tape, std::istream& in, std::ostream& out,
                                RunOptions options) {
    // Portable dispatch. On GCC/Clang, “computed goto” (label addresses) can
    // beat a switch by avoiding a shared jump-table bottleneck; token-threading
    // via function pointers is usually similar or slower. RLE already removes
    // most of the work, so switch is the right default.
    std::size_t ip = 0;
    std::size_t steps = 0;
    for (;;) {
        const Instruction& instruction = bytecode[ip];
        if (instruction.opcode == Opcode::Halt) {
            return RunReport{RunStop::Completed, steps};
        }
        if (options.max_steps != 0 && steps >= options.max_steps) {
            return RunReport{RunStop::StepLimit, steps};
        }
        ++steps;
        switch (instruction.opcode) {
            case Opcode::AdjustCell:
                tape.cell() = static_cast<std::uint8_t>(
                    static_cast<std::uint8_t>(tape.cell()) +
                    instruction.operand);
                ++ip;
                break;
            case Opcode::AdjustPointer:
                if (!tape.move_by(instruction.operand)) {
                    return RunReport{RunStop::PointerUnderflow, steps};
                }
                ++ip;
                break;
            case Opcode::WriteOutput:
                out.put(static_cast<char>(tape.cell()));
                ++ip;
                break;
            case Opcode::ReadInput: {
                const int byte = in.get();
                tape.cell() = (byte == std::char_traits<char>::eof())
                                   ? std::uint8_t{0}
                                   : static_cast<std::uint8_t>(byte);
                ++ip;
                break;
            }
            case Opcode::JumpIfZero:
                ip = (tape.cell() == 0)
                         ? static_cast<std::size_t>(instruction.operand) + 1
                         : ip + 1;
                break;
            case Opcode::JumpIfNonZero:
                ip = (tape.cell() != 0)
                         ? static_cast<std::size_t>(instruction.operand) + 1
                         : ip + 1;
                break;
            case Opcode::Halt:
                // Handled above, before the step counter.
                return RunReport{RunStop::Completed, steps};
        }
    }
}

}  // namespace

Interpreter::Interpreter(Tape tape) : tape_(std::move(tape)) {}

const Tape& Interpreter::tape() const noexcept {
    return tape_;
}

bool Interpreter::run(std::string_view program, std::istream& in,
                      std::ostream& out) {
    return run(program, in, out, RunOptions{}).ok();
}

RunReport Interpreter::run(std::string_view program, std::istream& in,
                           std::ostream& out, RunOptions options) {
    const std::vector<Instruction> bytecode = compile(program);
    if (bytecode.empty()) {
        return RunReport{RunStop::BadProgram, 0};
    }
    return execute(bytecode, tape_, in, out, options);
}

}  // namespace bflang
