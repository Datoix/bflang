#pragma once

/// @file diagnostics.hpp
/// Shared diagnostic sink for every pipeline stage. The driver prints one
/// report and aborts compilation when `has_errors()` is true.

#include "bflang/common/source_location.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace bflang {

/// Effect on the compilation result.
enum class DiagnosticSeverity {
    /// Context only; does not fail the build.
    Note,
    /// Suspicious but still success unless policy upgrades it.
    Warning,
    /// Fails the build (`has_errors()` → true).
    Error,
};

/// One issue with optional source coordinates.
struct Diagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Error;

    /// Where it was found; default means “no location”.
    SourceLocation location{};

    /// Owned text so the diagnostic outlives the source buffer.
    std::string message;
};

/// Session-scoped list of diagnostics in emission order.
struct Diagnostics {
    /// Copy `message` into storage and append.
    void emit(DiagnosticSeverity severity, SourceLocation location,
              std::string_view message);

    /// True if any Error was recorded.
    [[nodiscard]] bool has_errors() const noexcept;

    [[nodiscard]] const std::vector<Diagnostic>& items() const noexcept;

private:
    std::vector<Diagnostic> items_;
};

}  // namespace bflang
