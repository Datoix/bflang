#include "bflang/bf/tape.hpp"

namespace bflang {

Tape::Tape(std::size_t size) : cells_(size, 0) {}

std::uint8_t& Tape::cell() {
    return cells_.at(pointer_);
}

const std::uint8_t& Tape::cell() const {
    return cells_.at(pointer_);
}

std::size_t Tape::pointer() const noexcept {
    return pointer_;
}

std::size_t Tape::size() const noexcept {
    return cells_.size();
}

bool Tape::try_move_left() {
    if (pointer_ == 0) {
        return false;
    }
    --pointer_;
    return true;
}

void Tape::move_right() {
    ++pointer_;
    if (pointer_ >= cells_.size()) {
        cells_.resize(pointer_ + 1, 0);
    }
}

bool Tape::move_by(std::int32_t delta) {
    if (delta == 0) {
        return true;
    }
    if (delta > 0) {
        const auto steps = static_cast<std::size_t>(delta);
        pointer_ += steps;
        if (pointer_ >= cells_.size()) {
            cells_.resize(pointer_ + 1, 0);
        }
        return true;
    }

    const auto steps = static_cast<std::size_t>(-delta);
    if (steps > pointer_) {
        return false;
    }
    pointer_ -= steps;
    return true;
}

}  // namespace bflang
