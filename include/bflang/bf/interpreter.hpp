#pragma once

/// @file interpreter.hpp
/// Runs Brainfuck against a `Tape`. Streams are injected so tests can fake I/O;
/// used by `bflangbf` and compile→run tests.

#include "bflang/bf/tape.hpp"

#include <iosfwd>
#include <string_view>

namespace bflang {

/// Executes BF source, mutating an owned tape.
struct Interpreter {
    explicit Interpreter(Tape tape = Tape{});

    /// Ignore non-command characters. Return false on unbalanced `[]` or a
    /// runtime policy failure. Stub: always true, no execution yet.
    [[nodiscard]] bool run(std::string_view program, std::istream& in,
                           std::ostream& out);

private:
    Tape tape_;
};

}  // namespace bflang
