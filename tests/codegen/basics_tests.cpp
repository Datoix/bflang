/// @file basics_tests.cpp
/// Entry-point rules, literals, and scalar locals.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace bflang_test;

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

TEST_CASE("codegen runs mut local assign and add", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 x = 3;
    x = x + 1;
    x
end)") == 4);
}

TEST_CASE("codegen runs immutable local as result", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    uint8 y = 7;
    y
end)") == 7);
}

TEST_CASE("codegen rejects assign to immutable local", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    uint8 y = 1;
    y = 2;
    y
end)"));
}

TEST_CASE("codegen adds two locals", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    uint8 a = 10;
    uint8 b = 5;
    a + b
end)") == 15);
}
