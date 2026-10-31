#pragma once

/// @file tape_layout.hpp
/// Where the pieces of a lowered program live on the tape.
///
/// Only layout facts: the result cell, the active frame window, the small
/// dispatch cells, and the saved-frame stack. Compiler temporaries are a
/// separate concern (`scratch.hpp`); locals live inside the frame window.

#include "bflang/ir/ir.hpp"

#include <cstddef>

namespace bflang {

/// Absolute tape cells the lowering works against.
struct TapeLayout {
    std::size_t result_cell = 0;  ///< Main return value (always 0).
    std::size_t frame_base = 0;   ///< Active frame window (non-main locals).

    std::size_t depth_cell = 0;      ///< Number of saved caller frames.
    std::size_t fn_id_cell = 0;      ///< Dispatch selector (0 = leave dispatch).
    std::size_t return_cell = 0;     ///< Parked non-void call result.
    std::size_t stack_base = 0;      ///< Saved active frames.
    std::size_t frame_stride = 0;    ///< Cells per frame.
    std::size_t max_call_depth = kMaxCallDepth;
};

}  // namespace bflang
