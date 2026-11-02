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
    // A Brainfuck interpreter written in the language, interpreting an embedded
    // program (`+++++[>++++++++++<-]>.`). Bracket matching is a runtime scan, so
    // this exercises nested loops, dynamic indexing and byte output together.
    const auto result = run_source_file("examples/demo/bf_interp.bfl");
    CHECK(result.stdout_text == "2\n");
    CHECK(result.cell0 == 50);  // '2' — the interpreted program's result cell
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
