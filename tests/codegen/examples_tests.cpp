/// @file examples_tests.cpp
/// Runs the checked-in example programs.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace bflang_test;

TEST_CASE("codegen runs examples/minimal.bfl showcase", "[codegen]") {
    const auto result = run_source_file("examples/minimal.bfl", "");
    CHECK(result.cell0 == 4);
    CHECK(result.stdout_text == "4 done\n");
}

TEST_CASE("codegen runs examples/demo/bf_interp.bfl", "[codegen]") {
    // A Brainfuck interpreter written in the language. It reads its program from
    // stdin until a newline, so the test feeds it the way a user would paste it.
    const auto result =
        run_source_file("examples/demo/bf_interp.bfl", "+++.\n");
    REQUIRE(result.stdout_text.size() == 1);
    CHECK(result.stdout_text[0] == '\x03');
    CHECK(result.cell0 == 3);  // the cell under the interpreted pointer
}

TEST_CASE("interpreter demo hands stdin after the program to its input",
          "[codegen]") {
    // `,.` reads one byte (from the interpreted program's own `,`) and prints it.
    // Everything after the newline belongs to the program, not to the loader.
    const auto result =
        run_source_file("examples/demo/bf_interp.bfl", ",.\nZ");
    CHECK(result.stdout_text == "Z");
}

TEST_CASE("codegen runs examples/demo/fibonacci.bfl", "[codegen]") {
    const auto result = run_source_file("examples/demo/fibonacci.bfl");
    CHECK(result.cell0 == 8);
    CHECK(result.stdout_text == "0 1 1 2 3 5 8 \n");
}

TEST_CASE("codegen runs examples/demo/bubble_sort.bfl", "[codegen]") {
    const auto result = run_source_file("examples/demo/bubble_sort.bfl");
    CHECK(result.cell0 == 1);
    CHECK(result.stdout_text == "1 2 3 5 7 9 \n");
}

TEST_CASE("codegen runs examples/demo/sieve.bfl", "[codegen]") {
    const auto result = run_source_file("examples/demo/sieve.bfl");
    CHECK(result.cell0 == 10);
    CHECK(result.stdout_text == "2 3 5 7 11 13 17 19 23 29 \n");
}

TEST_CASE("codegen runs examples/demo/factorial.bfl", "[codegen]") {
    const auto result = run_source_file("examples/demo/factorial.bfl");
    CHECK(result.cell0 == 120);
    CHECK(result.stdout_text == "120\n");
}

// ----- local validation and frame sizing (see docs/ir.md) -------------------
