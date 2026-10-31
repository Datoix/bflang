/// @file inlining_tests.cpp
/// Frame sizing and argument binding for inlined calls.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace bflang_test;

TEST_CASE("codegen rejects non-uint8 for init inside a helper", "[codegen]") {
    // `main` has always rejected this. The callee planner used to skip the
    // check, so the same declaration was accepted one frame deeper.
    CHECK(compile_fails_with(
        "fun helper(uint8 n) -> uint8\n"
        "for mut bool k = true; k == false; k = k\n"
        "end\n"
        "n\n"
        "end\n"
        "fun main() -> uint8\n"
        "helper(1)\n"
        "end\n",
        "for init must be uint8"));
}

TEST_CASE("codegen accepts uint8 for init inside a helper", "[codegen]") {
    CHECK(run_program(
              "fun count() -> uint8\n"
              "mut uint8 total = 0;\n"
              "for mut uint8 k = 0; k < 3; k = k + 1\n"
              "total = total + 1;\n"
              "end\n"
              "total\n"
              "end\n"
              "fun main() -> uint8\n"
              "count()\n"
              "end\n")
              .cell0 == 3);
}

TEST_CASE("codegen sizes frames along the widest inlined path", "[codegen]") {
    // f0..f7 each call the next one twice, so the reachable chains share
    // suffixes. The frame window must follow a single path (depth 8), not the
    // sum of all paths. f7(x7) = x7 with x7 = 1 gives 2^7 = 128.
    //
    // Each level uses a distinct parameter name on purpose: argument binding
    // currently shadows same-named parameters (see the [!shouldfail] case
    // below), and this test is about frame sizing, not that bug.
    std::string source;
    for (int level = 0; level < 7; ++level) {
        const std::string callee = "f" + std::to_string(level + 1);
        const std::string parameter = "x" + std::to_string(level);
        source += "fun f" + std::to_string(level) + "(uint8 " + parameter +
                  ") -> uint8\n";
        source += callee + "(" + parameter + ") + " + callee + "(" +
                  parameter + ")\n";
        source += "end\n";
    }
    source += "fun f7(uint8 x7) -> uint8\nx7\nend\n";
    source += "fun main() -> uint8\nf0(1)\nend\n";
    CHECK(run_program(source).cell0 == 128);
}

TEST_CASE("codegen sizes frames for a deep inlined chain", "[codegen]") {
    // 40 nested acyclic inlines, each adding 1. The frame window has to hold
    // every level at once, and the sizing walk must stay linear. Input 5 is
    // non-zero so an argument-binding mistake cannot hide behind 0 + depth.
    constexpr int kDepth = 40;
    std::string source;
    for (int level = 0; level < kDepth; ++level) {
        source += "fun g" + std::to_string(level) + "(uint8 p" +
                  std::to_string(level) + ") -> uint8\n";
        source += "g" + std::to_string(level + 1) + "(p" +
                  std::to_string(level) + ") + 1\n";
        source += "end\n";
    }
    source += "fun g40(uint8 p40) -> uint8\np40\nend\n";
    source += "fun main() -> uint8\ng0(5)\nend\n";
    CHECK(run_program(source).cell0 == 45);
}

TEST_CASE("codegen binds inline arguments before the callee shadows them",
          "[codegen]") {
    // Regression: `bind_call_argument` used to insert the parameter name into
    // `locals` before evaluating the argument, so an argument reusing that name
    // read the fresh callee slot (0). Recursive callees never hit this because
    // the stack path parks arguments first.
    CHECK(run_program(
              "fun f1(uint8 x) -> uint8\n"
              "x\n"
              "end\n"
              "fun main() -> uint8\n"
              "mut uint8 x = 5;\n"
              "mut uint8 r = f1(x);\n"
              "r\n"
              "end\n")
              .cell0 == 5);
}

TEST_CASE("codegen keeps an earlier parameter from shadowing a later argument",
          "[codegen]") {
    // `g`'s first parameter is also named `a`; the second argument must still
    // read the caller's `a`, not the slot that was just bound.
    CHECK(run_program(
              "fun g(uint8 a, uint8 b) -> uint8\n"
              "b\n"
              "end\n"
              "fun h(uint8 a) -> uint8\n"
              "g(1, a)\n"
              "end\n"
              "fun main() -> uint8\n"
              "mut uint8 r = h(5);\n"
              "r\n"
              "end\n")
              .cell0 == 5);
}

TEST_CASE("codegen parks nested call arguments above the outer window",
          "[codegen]") {
    // `p(p(4))`: the inner call is evaluated while the outer park cell is still
    // live, so its own park slot must sit above it.
    CHECK(run_program(
              "fun p(uint8 v) -> uint8\n"
              "v + 1\n"
              "end\n"
              "fun main() -> uint8\n"
              "mut uint8 r = p(p(4));\n"
              "r\n"
              "end\n")
              .cell0 == 6);
}
