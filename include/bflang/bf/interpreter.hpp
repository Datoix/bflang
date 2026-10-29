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

#include "bflang/bf/tape.hpp"

#include <iosfwd>
#include <string_view>

namespace bflang {

/// Executes BF source, mutating an owned tape.
struct Interpreter {
    explicit Interpreter(Tape tape = Tape{});

    /// Compile and run `program`. Returns false on unbalanced brackets or
    /// pointer underflow (`<` past the left edge).
    [[nodiscard]] bool run(std::string_view program, std::istream& in,
                           std::ostream& out);

    /// Tape after the last successful or failed `run` (useful in tests).
    [[nodiscard]] const Tape& tape() const noexcept;

private:
    Tape tape_;
};

}  // namespace bflang
