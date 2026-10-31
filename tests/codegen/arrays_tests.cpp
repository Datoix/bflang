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
