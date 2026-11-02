#pragma once

/// @file interpreter.hpp
/// Fast Brainfuck runtime: source is compiled to RLE bytecode with O(1) bracket
/// jumps, then executed against a `Tape`.
///
/// Semantics:
/// - Cells are `uint8_t` and wrap on overflow/underflow.
/// - `>` grows the tape; `<` at cell 0 fails the run.
/// - `,` at EOF sets the current cell to 0.
/// - Non-command characters are ignored.
/// - Unbalanced `[]` fails before any execution.
///
/// Runs are counted in bytecode instructions, so a runaway program can be
/// stopped with `RunOptions::max_steps` instead of being indistinguishable from
/// a merely slow one.

#include "bflang/bf/tape.hpp"

#include <cstddef>
#include <iosfwd>
#include <string_view>

namespace bflang {

/// Why a run stopped.
enum class RunStop {
    Completed,        ///< Ran off the end of the program.
    BadProgram,       ///< Unbalanced brackets: nothing was executed.
    PointerUnderflow, ///< `<` at cell 0.
    StepLimit,        ///< `RunOptions::max_steps` reached.
};

/// Limits for `Interpreter::run`.
struct RunOptions {
    /// Stop after this many bytecode instructions; `0` means unlimited.
    std::size_t max_steps = 0;
};

/// Outcome of a run.
struct RunReport {
    RunStop stop = RunStop::Completed;
    /// Bytecode instructions executed. A run of `++++` is one step and the
    /// final `Halt` is not counted, so this is work done, not characters.
    std::size_t steps = 0;

    [[nodiscard]] bool ok() const noexcept {
        return stop == RunStop::Completed;
    }
};

/// Executes BF source, mutating an owned tape.
struct Interpreter {
    explicit Interpreter(Tape tape = Tape{});

    /// Compile and run `program`. Returns false on unbalanced brackets or
    /// pointer underflow (`<` past the left edge).
    [[nodiscard]] bool run(std::string_view program, std::istream& in,
                           std::ostream& out);

    /// As above, but reports why the run stopped and how many steps it took.
    [[nodiscard]] RunReport run(std::string_view program, std::istream& in,
                                std::ostream& out, RunOptions options);

    /// Tape after the last successful or failed `run` (useful in tests).
    [[nodiscard]] const Tape& tape() const noexcept;

private:
    Tape tape_;
};

}  // namespace bflang
