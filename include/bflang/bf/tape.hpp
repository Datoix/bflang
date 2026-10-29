#pragma once

/// @file tape.hpp
/// Brainfuck memory: `uint8_t` cells (wrap on `+/-`) plus a movable pointer.
/// `>` past the end grows the tape; `<` at index 0 fails (caller treats as error).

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

    /// Current pointer index (for tests / debugging).
    [[nodiscard]] std::size_t pointer() const noexcept;

    /// Cell count (grows when moving right past the end).
    [[nodiscard]] std::size_t size() const noexcept;

    /// Move left one cell. @return false if already at index 0.
    [[nodiscard]] bool try_move_left();

    /// Move right one cell; append a zero cell if past the current end.
    void move_right();

    /// Apply a net pointer delta. Negative steps use try_move_left semantics
    /// (fail if they would go before 0). Positive steps grow as needed.
    [[nodiscard]] bool move_by(std::int32_t delta);

private:
    std::vector<std::uint8_t> cells_;
    std::size_t pointer_ = 0;
};

}  // namespace bflang
