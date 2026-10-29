#include "bflang/common/diagnostics.hpp"

#include <algorithm>
#include <utility>

namespace bflang {

void Diagnostics::emit(DiagnosticSeverity severity, SourceLocation location,
                       std::string_view message) {
    Diagnostic diagnostic;
    diagnostic.severity = severity;
    diagnostic.location = location;
    diagnostic.message = std::string{message};
    items_.push_back(std::move(diagnostic));
}

bool Diagnostics::has_errors() const noexcept {
    return std::ranges::any_of(items_, [](const Diagnostic& item) {
        return item.severity == DiagnosticSeverity::Error;
    });
}

const std::vector<Diagnostic>& Diagnostics::items() const noexcept {
    return items_;
}

}  // namespace bflang
