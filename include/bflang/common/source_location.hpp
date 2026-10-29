#pragma once

/// @file source_location.hpp
/// Positions attached to tokens and diagnostics. Line/column are 1-based so
/// they match editor coordinates. `file` does not own storage — the caller
/// must keep the path string alive.

#include <cstddef>
#include <string_view>

namespace bflang {

/// Point in an input buffer (path + line + column).
struct SourceLocation {
    /// Path or display name; empty for anonymous / REPL buffers.
    std::string_view file{};

    /// 1-based line.
    std::size_t line = 1;

    /// 1-based column in UTF-8 code units (until we define a Unicode policy).
    std::size_t column = 1;
};

}  // namespace bflang
