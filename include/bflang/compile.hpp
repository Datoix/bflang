#pragma once

/// @file compile.hpp
/// Driver API: `.bfl` source → Brainfuck text (lex → parse → lower → emit).

#include "bflang/common/diagnostics.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace bflang {

/// Compile `.bfl` source to Brainfuck text.
/// @return nullopt if diagnostics recorded an error.
[[nodiscard]] std::optional<std::string> compile_to_brainfuck(
    std::string_view source, std::string_view filename,
    Diagnostics& diagnostics);

}  // namespace bflang
