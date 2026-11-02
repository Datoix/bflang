/// @file strings_tests.cpp
/// String literals: decoded by the lexer, printed one byte at a time.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace bflang_test;

TEST_CASE("codegen prints a string literal", "[codegen]") {
    const auto result = run_program(
        "fun main() -> uint8\n"
        "print \"hi\\n\";\n"
        "0\n"
        "end\n");
    CHECK(result.stdout_text == "hi\n");
}

TEST_CASE("codegen prints every string escape", "[codegen]") {
    const auto result = run_program(
        "fun main() -> uint8\n"
        "print \"\\t\\\\\\'\\\"\\0\";\n"
        "0\n"
        "end\n");
    CHECK(result.stdout_text == std::string{"\t\\'\"\0", 5});
}

TEST_CASE("codegen prints an empty string", "[codegen]") {
    const auto result =
        run_program("fun main() -> uint8\nprint \"\";\n0\nend\n");
    CHECK(result.stdout_text.empty());
}

TEST_CASE("codegen prints a string from inside a loop", "[codegen]") {
    const auto result = run_program(
        "fun main() -> uint8\n"
        "mut uint8 i = 0;\n"
        "while i < 2\n"
        "print \"ab\";\n"
        "i = i + 1;\n"
        "end\n"
        "0\n"
        "end\n");
    CHECK(result.stdout_text == "abab");
}

TEST_CASE("codegen rejects a string outside print", "[codegen]") {
    CHECK(compile_fails_with(
        "fun main() -> uint8\n"
        "mut uint8 x = \"a\" + 1;\n"
        "x\n"
        "end\n",
        "string literal is only valid in print"));
}

TEST_CASE("lexer rejects an unterminated string", "[codegen]") {
    CHECK(compile_fails("fun main() -> uint8\nprint \"abc;\n0\nend\n"));
}
