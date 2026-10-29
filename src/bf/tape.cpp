#include "bflang/bf/tape.hpp"

namespace bflang {

Tape::Tape(std::size_t size) : cells_(size, 0) {}

std::uint8_t& Tape::cell() {
    return cells_.at(pointer_);
}

const std::uint8_t& Tape::cell() const {
    return cells_.at(pointer_);
}

void Tape::move_left() {
    if (pointer_ > 0) {
        --pointer_;
    }
}

void Tape::move_right() {
    if (pointer_ + 1 < cells_.size()) {
        ++pointer_;
    }
}

}  // namespace bflang
