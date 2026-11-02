/// @file uint16_tests.cpp
/// Two-cell values: storage, carry/borrow arithmetic, comparisons, products,
/// quotients, decimal printing, calls.
///
/// `main` still returns `uint8`, so results are observed by comparing the
/// 16-bit value against a literal and copying a flag into the return cell.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace bflang_test;

namespace {

/// Compile `body` (a statement list for `main`) and run it; the body must leave
/// its outcome in `ok`, which becomes cell 0.
[[nodiscard]] std::uint8_t run_flag(std::string_view body) {
    std::string source = "fun main() -> uint8\nmut uint8 ok = 0;\n";
    source += body;
    source += "ok\nend\n";
    return run_program(source).cell0;
}

}  // namespace

TEST_CASE("uint16 adds with carry across the byte boundary", "[codegen][uint16]") {
    CHECK(run_flag(
              "mut uint16 a = 200;\n"
              "mut uint16 b = 200;\n"
              "if (a + b) == 400\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 wraps at 65536", "[codegen][uint16]") {
    CHECK(run_flag(
              "mut uint16 top = 65535;\n"
              "mut uint16 one = 1;\n"
              "if (top + one) == 0\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 subtracts with borrow", "[codegen][uint16]") {
    CHECK(run_flag(
              "mut uint16 a = 400;\n"
              "mut uint16 b = 200;\n"
              "if (a - b) == 200\n"
              "ok = 1;\n"
              "end\n") == 1);
    CHECK(run_flag(
              "mut uint16 zero = 0;\n"
              "mut uint16 one = 1;\n"
              "if (zero - one) == 65535\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 orders across the byte boundary", "[codegen][uint16]") {
    CHECK(run_flag(
              "mut uint16 low = 255;\n"
              "mut uint16 high = 256;\n"
              "if low < high\n"
              "ok = 1;\n"
              "end\n") == 1);
    CHECK(run_flag(
              "mut uint16 low = 255;\n"
              "mut uint16 high = 256;\n"
              "if high < low\n"
              "ok = 0;\n"
              "else\n"
              "ok = 1;\n"
              "end\n") == 1);
    CHECK(run_flag(
              "mut uint16 a = 300;\n"
              "mut uint16 b = 300;\n"
              "if a <= b\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 receives and returns through an inlined helper",
          "[codegen][uint16]") {
    CHECK(run_program(
              "fun plus(uint16 a, uint16 b) -> uint16\n"
              "a + b\n"
              "end\n"
              "fun main() -> uint8\n"
              "mut uint8 ok = 0;\n"
              "if plus(300, 400) == 700\n"
              "ok = 1;\n"
              "end\n"
              "ok\n"
              "end\n")
              .cell0 == 1);
}

TEST_CASE("uint16 crosses the stack path on a recursive callee",
          "[codegen][uint16]") {
    // Five levels of recursion, +200 each: 1000 needs both cells.
    CHECK(run_program(
              "fun bump(uint16 acc, uint8 n) -> uint16\n"
              "mut uint16 r = acc;\n"
              "if n == 0\n"
              "r = acc;\n"
              "else\n"
              "mut uint16 t = bump(acc + 200, n - 1);\n"
              "r = t;\n"
              "end\n"
              "r\n"
              "end\n"
              "fun main() -> uint8\n"
              "mut uint8 ok = 0;\n"
              "if bump(0, 5) == 1000\n"
              "ok = 1;\n"
              "end\n"
              "ok\n"
              "end\n")
              .cell0 == 1);
}

TEST_CASE("uint16 accumulates byte array elements", "[codegen][uint16]") {
    // The ternary-MAC shape: uint8 weights summed into a uint16 accumulator.
    CHECK(run_program(
              "fun main() -> uint8\n"
              "mut uint8[3] xs = [200, 200, 200];\n"
              "mut uint16 acc = 0;\n"
              "mut uint8 ok = 0;\n"
              "for mut uint8 i = 0; i < 3; i = i + 1\n"
              "acc = acc + xs[i];\n"
              "end\n"
              "if acc == 600\n"
              "ok = 1;\n"
              "end\n"
              "ok\n"
              "end\n")
              .cell0 == 1);
}

TEST_CASE("uint16 multiplies across the byte boundary", "[codegen][uint16]") {
    // 300 * 300 = 90000, which wraps to 24464: both cells carry the result.
    CHECK(run_flag(
              "mut uint16 a = 300;\n"
              "mut uint16 b = 300;\n"
              "if (a * b) == 24464\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 multiplies by a literal", "[codegen][uint16]") {
    CHECK(run_flag(
              "mut uint16 a = 123;\n"
              "if (a * 45) == 5535\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 multiply by zero and by one", "[codegen][uint16]") {
    CHECK(run_flag(
              "mut uint16 a = 300;\n"
              "if (a * 0) == 0\n"
              "ok = 1;\n"
              "end\n") == 1);
    CHECK(run_flag(
              "mut uint16 a = 300;\n"
              "if (a * 1) == 300\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 literal products and quotients fold", "[codegen][uint16]") {
    // Unfolded, 65535 * 2 would be 65535 runtime iterations of a pair add.
    CHECK(run_flag(
              "mut uint16 sum = 65535 * 2;\n"
              "if sum == 65534\n"
              "ok = 1;\n"
              "end\n") == 1);
    CHECK(run_flag(
              "mut uint16 q = 65535 / 10;\n"
              "if q == 6553\n"
              "ok = 1;\n"
              "end\n") == 1);
    CHECK(run_flag(
              "mut uint16 r = 65535 % 10;\n"
              "if r == 5\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 divides and takes remainders", "[codegen][uint16]") {
    CHECK(run_flag(
              "mut uint16 a = 1000;\n"
              "mut uint16 b = 7;\n"
              "if (a / b) == 142\n"
              "ok = 1;\n"
              "end\n") == 1);
    CHECK(run_flag(
              "mut uint16 a = 1000;\n"
              "mut uint16 b = 7;\n"
              "if (a % b) == 6\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 divides by ten", "[codegen][uint16]") {
    // The decimal-print path: repeated subtraction by 10 has to stay exact
    // through the byte boundary.
    CHECK(run_flag(
              "mut uint16 a = 4321;\n"
              "if (a / 10) == 432\n"
              "ok = 1;\n"
              "end\n") == 1);
    CHECK(run_flag(
              "mut uint16 a = 4321;\n"
              "if (a % 10) == 1\n"
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 division by a zero literal is rejected", "[codegen][uint16]") {
    CHECK(compile_fails_with(
        "fun main() -> uint8\nmut uint16 a = 5;\nmut uint16 b = a / 0;\nb\nend\n",
        "division by zero"));
}

TEST_CASE("byte products stay byte-sized", "[codegen][uint16]") {
    // Promotion happens only when an operand really holds a pair; otherwise a
    // `*` would cost two cells and up to 65k iterations for no reason.
    CHECK(run_flag(
              "mut uint8 a = 200;\n"
              "mut uint8 b = 200;\n"
              "if (a * b) == 64\n"  // 40000 mod 256
              "ok = 1;\n"
              "end\n") == 1);
}

TEST_CASE("uint16 prints in decimal", "[codegen][uint16]") {
    // A pair has no single byte to hand to output, so print peels off decimal
    // digits instead of emitting a raw byte.
    const auto result = run_program(
        "fun main() -> uint8\n"
        "mut uint16 big = 300 + 400;\n"
        "print big;\n"
        "print \"|\";\n"
        "0\n"
        "end\n");
    CHECK(result.stdout_text == "700|");
}

TEST_CASE("uint16 print suppresses leading zeros", "[codegen][uint16]") {
    const auto result = run_program(
        "fun main() -> uint8\n"
        "mut uint16 a = 0;\n"
        "mut uint16 b = 7;\n"
        "mut uint16 c = 42;\n"
        "mut uint16 d = 1000;\n"
        "print a;\n"
        "print \"|\";\n"
        "print b;\n"
        "print \"|\";\n"
        "print c;\n"
        "print \"|\";\n"
        "print d;\n"
        "0\n"
        "end\n");
    CHECK(result.stdout_text == "0|7|42|1000");
}

TEST_CASE("uint16 prints the largest value", "[codegen][uint16]") {
    const auto result = run_program(
        "fun main() -> uint8\n"
        "mut uint16 top = 65535;\n"
        "print top;\n"
        "0\n"
        "end\n");
    CHECK(result.stdout_text == "65535");
}

TEST_CASE("uint16 print leaves the printed value intact", "[codegen][uint16]") {
    // Printing copies the pair; a second print of the same variable has to
    // produce the same text and the value has to still compare equal.
    const auto result = run_program(
        "fun main() -> uint8\n"
        "mut uint16 value = 4096;\n"
        "print value;\n"
        "print \"|\";\n"
        "print value;\n"
        "mut uint8 ok = 0;\n"
        "if value == 4096\n"
        "ok = 1;\n"
        "end\n"
        "ok\n"
        "end\n");
    CHECK(result.stdout_text == "4096|4096");
    CHECK(result.cell0 == 1);
}

TEST_CASE("uint16 prints a computed product", "[codegen][uint16]") {
    // Exercises printing an expression rather than a variable, so the value
    // arrives in the print scratch pair already evaluated.
    const auto result = run_program(
        "fun main() -> uint8\n"
        "mut uint16 a = 123;\n"
        "mut uint16 b = 45;\n"
        "print (a * b);\n"
        "0\n"
        "end\n");
    CHECK(result.stdout_text == "5535");
}

TEST_CASE("uint16 rejects narrowing and unsupported storage",
          "[codegen][uint16]") {
    // Narrowing.
    CHECK(compile_fails_with(
        "fun main() -> uint8\n"
        "mut uint16 w = 300;\n"
        "mut uint8 b = w;\n"
        "b\n"
        "end\n",
        "cannot narrow uint16 to uint8"));
    // Literal too wide for a byte.
    CHECK(compile_fails_with("fun main() -> uint8\nmut uint8 b = 300;\nb\nend\n",
                             "out of range for uint8"));
    // Arrays stay byte-sized.
    CHECK(compile_fails_with("fun main() -> uint8\nmut uint16[4] a = [0, 0, 0, 0];\n0\nend\n",
                             "only uint8 arrays"));
    // read stays byte-oriented; print now accepts a pair (as decimal text).
    CHECK(compile_fails("fun main() -> uint8\nmut uint16 w = 1;\nread w;\n0\nend\n"));
    // for-init stays uint8.
    CHECK(compile_fails_with(
        "fun main() -> uint8\nmut uint16 k = 0;\nfor mut uint16 i = 0; k < 2; k = k + 1\nend\n0\nend\n",
        "for init must be uint8"));
}
