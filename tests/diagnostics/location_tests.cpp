/// @file location_tests.cpp
/// Semantic errors must name a position, not just a message. Before this,
/// lowering reported with an empty `SourceLocation`, so "unknown variable"
/// arrived with no file or line.

#include "bflang/common/diagnostics.hpp"
#include "bflang/compile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string_view>

namespace {

[[nodiscard]] bflang::Diagnostics compile_expect_error(std::string_view source) {
    bflang::Diagnostics diagnostics;
    const auto bf = bflang::compile_to_brainfuck(source, "loc.bfl", diagnostics);
    REQUIRE_FALSE(bf.has_value());
    REQUIRE(diagnostics.has_errors());
    return diagnostics;
}

[[nodiscard]] const bflang::Diagnostic* first_error(
    const bflang::Diagnostics& diagnostics) {
    for (const bflang::Diagnostic& item : diagnostics.items()) {
        if (item.severity == bflang::DiagnosticSeverity::Error) {
            return &item;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("lowering errors carry the offending line", "[diagnostics]") {
    const auto diagnostics = compile_expect_error(
        "fun main() -> uint8\n"   // 1
        "mut uint8 x = 0;\n"      // 2
        "x = missing;\n"          // 3  <- unknown variable
        "x\n"                     // 4
        "end\n");                 // 5

    const bflang::Diagnostic* error = first_error(diagnostics);
    REQUIRE(error != nullptr);
    CHECK(error->location.file == "loc.bfl");
    CHECK(error->location.line == 3);
}

TEST_CASE("errors inside an inlined helper point into the helper",
          "[diagnostics]") {
    const auto diagnostics = compile_expect_error(
        "fun helper(uint8 n) -> uint8\n"  // 1
        "mut uint8[2] xs = [1, 2];\n"     // 2
        "xs[5]\n"                         // 3  <- constant index out of bounds
        "end\n"                           // 4
        "fun main() -> uint8\n"           // 5
        "helper(1)\n"                     // 6
        "end\n");                         // 7

    const bflang::Diagnostic* error = first_error(diagnostics);
    REQUIRE(error != nullptr);
    CHECK(error->location.line == 3);
}
