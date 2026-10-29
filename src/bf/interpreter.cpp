#include "bflang/bf/interpreter.hpp"

#include <utility>

namespace bflang {

Interpreter::Interpreter(Tape tape) : tape_(std::move(tape)) {}

bool Interpreter::run(std::string_view program, std::istream& in,
                      std::ostream& out) {
    // Stub: later precompute `[]` jumps, then step commands against tape_/I/O.
    (void)program;
    (void)in;
    (void)out;
    (void)tape_;
    return true;
}

}  // namespace bflang
