/// @file literal_main_tests.cpp
/// Compile fun main uint8 literal → BF → interpreter tape cell 0.

#include "bflang/bf/interpreter.hpp"
#include "bflang/common/diagnostics.hpp"
#include "bflang/compile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <sstream>
#include <string>
#include <string_view>

namespace {

[[nodiscard]] std::uint8_t run_main_literal(std::string_view source) {
    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(source, "test.bfl", diagnostics);
    REQUIRE(bf.has_value());
    REQUIRE_FALSE(diagnostics.has_errors());

    bflang::Interpreter interpreter;
    std::istringstream in;
    std::ostringstream out;
    REQUIRE(interpreter.run(*bf, in, out));
    REQUIRE(interpreter.tape().pointer() == 0);
    return interpreter.tape().cell();
}

[[nodiscard]] bool compile_fails(std::string_view source) {
    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(source, "test.bfl", diagnostics);
    return !bf.has_value() || diagnostics.has_errors();
}

}  // namespace

TEST_CASE("codegen sets tape cell 0 to literal 42", "[codegen]") {
    CHECK(run_main_literal("fun main() -> uint8\n42\nend") == 42);
}

TEST_CASE("codegen sets tape cell 0 to literal 0", "[codegen]") {
    CHECK(run_main_literal("fun main() -> uint8\n0\nend") == 0);
}

TEST_CASE("codegen rejects void main", "[codegen]") {
    CHECK(compile_fails("fun main() -> void\n0\nend"));
}

TEST_CASE("codegen rejects non-main entry name", "[codegen]") {
    CHECK(compile_fails("fun foo() -> uint8\n1\nend"));
}
