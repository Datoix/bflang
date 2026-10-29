#pragma once

/// @file tape.hpp
/// Brainfuck memory: byte cells + pointer. Pointer stops at the edges (no wrap
/// yet — wrap policy can change without touching callers of `cell()`).

#include <cstddef>
#include <cstdint>
#include <vector>

namespace bflang {

/// Mutable tape used by the interpreter.
struct Tape {
    /// Zero-filled cells; pointer starts at 0. Default size matches common BF.
    explicit Tape(std::size_t size = 30'000);

    [[nodiscard]] std::uint8_t& cell();
    [[nodiscard]] const std::uint8_t& cell() const;

    /// No-op at the left edge.
    void move_left();

    /// No-op at the right edge.
    void move_right();

private:
    std::vector<std::uint8_t> cells_;
    std::size_t pointer_ = 0;
};

}  // namespace bflang
