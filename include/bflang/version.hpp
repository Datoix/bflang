#pragma once

/// @file version.hpp
/// Toolchain version shared by `bflangc`, `bflangbf`, and tests. Keep aligned
/// with CMake `project(... VERSION ...)`.

namespace bflang {

/// Semantic version string for the whole toolchain.
inline constexpr const char* version_string = "0.1.0";

}  // namespace bflang
