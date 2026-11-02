/// @file arrays_tests.cpp
/// Fixed uint8[N] arrays and indexing.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace bflang_test;

TEST_CASE("codegen array index load and store", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8[3] a = [10, 20, 30];
    a[1] = 7;
    a[0] + a[1]
end)") == 17);
}

TEST_CASE("codegen variable index store swaps elements", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8[4] a = [3, 1, 4, 2];
    mut uint8 j = 0;
    mut uint8 j1 = 1;
    mut uint8 left = 0;
    mut uint8 right = 0;
    left = a[j];
    right = a[j1];
    a[j] = right;
    a[j1] = left;
    a[0]
end)") == 1);
}

namespace {

/// Source text for a zero-filled `uint8[N]` initialiser.
[[nodiscard]] std::string zero_array_literal(std::size_t length) {
    std::string text = "[";
    for (std::size_t index = 0; index < length; ++index) {
        if (index != 0) {
            text += ", ";
        }
        text += "0";
    }
    text += "]";
    return text;
}

}  // namespace

TEST_CASE("codegen indexes past 255 with a uint16 index", "[codegen]") {
    // 300 cells: too wide for the byte scan, so this exercises the 16-bit
    // countdown path end to end (store and load at offset 299).
    std::string source = "fun main() -> uint8\n";
    source += "mut uint8[300] wide = " + zero_array_literal(300) + ";\n";
    source += "mut uint16 big = 299;\n";
    source += "wide[big] = 7;\n";
    source += "wide[big]\n";
    source += "end\n";
    CHECK(run_program(source).cell0 == 7);
}

TEST_CASE("codegen keeps the byte scan for a byte index", "[codegen]") {
    // Same wide array, but a uint8 index: the cheap scan covers offsets 0..255.
    std::string source = "fun main() -> uint8\n";
    source += "mut uint8[300] wide = " + zero_array_literal(300) + ";\n";
    source += "mut uint8 mid = 200;\n";
    source += "wide[mid] = 9;\n";
    source += "wide[mid]\n";
    source += "end\n";
    CHECK(run_program(source).cell0 == 9);
}

TEST_CASE("codegen rejects a nested array index", "[codegen]") {
    CHECK(compile_fails_with(
        "fun main() -> uint8\n"
        "mut uint8[4] a = [1, 0, 0, 0];\n"
        "a[a[0]]\n"
        "end\n",
        "nested array index is not supported"));
}

TEST_CASE("codegen rejects a constant index past a wide array", "[codegen]") {
    std::string source = "fun main() -> uint8\n";
    source += "mut uint8[300] wide = " + zero_array_literal(300) + ";\n";
    source += "wide[300]\n";
    source += "end\n";
    CHECK(compile_fails_with(source, "array index out of bounds"));
}


TEST_CASE("read fills one array element", "[codegen][arrays]") {
    const auto result = bflang_test::run_program(
        "fun main() -> uint8\n"
        "    mut uint8[3] a = [1, 2, 3];\n"
        "    read a[1];\n"
        "    print a[1];\n"
        "    a[1]\n"
        "end\n",
        "Z");
    CHECK(result.stdout_text == "Z");
    CHECK(result.cell0 == static_cast<std::uint8_t>('Z'));
}

TEST_CASE("read into a slot leaves the other elements alone",
          "[codegen][arrays]") {
    const auto result = bflang_test::run_program(
        "fun main() -> uint8\n"
        "    mut uint8[3] a = [1, 2, 3];\n"
        "    read a[2];\n"
        "    print a[0];\n"
        "    print a[1];\n"
        "    print a[2];\n"
        "    0\n"
        "end\n",
        "Q");
    REQUIRE(result.stdout_text.size() == 3);
    CHECK(result.stdout_text[0] == '\x01');
    CHECK(result.stdout_text[1] == '\x02');
    CHECK(result.stdout_text[2] == 'Q');
}

TEST_CASE("read into a slot rejects bad targets", "[codegen][arrays]") {
    CHECK(bflang_test::compile_fails_with(
        "fun main() -> uint8\n"
        "    mut uint8 x = 0;\n"
        "    read x[0];\n"
        "    0\n"
        "end\n",
        "index requires an array"));
    CHECK(bflang_test::compile_fails_with(
        "fun main() -> uint8\n"
        "    mut uint8[3] a = [0, 0, 0];\n"
        "    read a[3];\n"
        "    0\n"
        "end\n",
        "array index out of bounds"));
}



TEST_CASE("walk handles the first and last element", "[codegen][arrays]") {
    // Both ends of the walk: index 0 needs no steps, the last element needs the
    // full countdown.
    CHECK(bflang_test::run_main_literal(
              "fun main() -> uint8\n"
              "    mut uint8[3] a = [7, 8, 9];\n"
              "    mut uint8 i = 0;\n"
              "    a[i]\n"
              "end\n") == 7);
    CHECK(bflang_test::run_main_literal(
              "fun main() -> uint8\n"
              "    mut uint8[3] a = [7, 8, 9];\n"
              "    mut uint8 i = 2;\n"
              "    a[i]\n"
              "end\n") == 9);
}

TEST_CASE("walk works on a one-element array", "[codegen][arrays]") {
    const auto result = bflang_test::run_program(
        "fun main() -> uint8\n"
        "    mut uint8[1] a = [5];\n"
        "    mut uint8 i = 0;\n"
        "    a[i] = 6;\n"
        "    print a[i];\n"
        "    a[i]\n"
        "end\n");
    CHECK(result.stdout_text == std::string(1, '\x06'));
    CHECK(result.cell0 == 6);
}

TEST_CASE("walk leaves lanes clean for repeated accesses", "[codegen][arrays]") {
    // Ten accesses in a row on the same element: a stale countdown or carry
    // would show up as a wrong sum long before the tenth.
    const auto result = bflang_test::run_program(
        "fun main() -> uint8\n"
        "    mut uint8[4] a = [1, 2, 3, 4];\n"
        "    mut uint8 i = 2;\n"
        "    mut uint16 sum = 0;\n"
        "    for mut uint8 k = 0; k < 10; k = k + 1\n"
        "        sum = sum + a[i];\n"
        "    end\n"
        "    print sum;\n"
        "    0\n"
        "end\n");
    // 10 x 3 = 30, printed as two decimal digits by the uint16 printer.
    CHECK(result.stdout_text == "30");
}

TEST_CASE("out-of-range access reads 0 and drops the store",
          "[codegen][arrays]") {
    const auto result = bflang_test::run_program(
        "fun main() -> uint8\n"
        "    mut uint8[3] a = [1, 2, 3];\n"
        "    mut uint8 i = 9;\n"
        "    a[i] = 42;\n"
        "    print a[0];\n"
        "    print a[2];\n"
        "    print a[i];\n"
        "    a[i]\n"
        "end\n");
    REQUIRE(result.stdout_text.size() == 3);
    CHECK(result.stdout_text[0] == '\x01');
    CHECK(result.stdout_text[1] == '\x03');
    CHECK(result.stdout_text[2] == '\x00');  // OOB read yields 0
    CHECK(result.cell0 == 0);
}
