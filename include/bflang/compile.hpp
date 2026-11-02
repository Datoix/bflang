#pragma once

/// @file compile.hpp
/// Driver API: `.bfl` source → Brainfuck text (lex → parse → lower → emit).

#include "bflang/common/diagnostics.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace bflang {

/// Compilation switches.
struct CompileOptions {
    /// Emit out-of-range guards on every array access. Turn it off only when the
    /// source has already proven the index is in range: without the guard a bad
    /// index walks past the array and corrupts neighbouring cells.
    bool bounds_check = true;
};

/// Compile `.bfl` source to Brainfuck text.
/// @return nullopt if diagnostics recorded an error.
[[nodiscard]] std::optional<std::string> compile_to_brainfuck(
    std::string_view source, std::string_view filename,
    Diagnostics& diagnostics, CompileOptions options = {});

}  // namespace bflang
