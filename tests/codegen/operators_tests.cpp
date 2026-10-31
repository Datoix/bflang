/// @file operators_tests.cpp
/// Arithmetic, bitwise, shifts, and boolean logic.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace bflang_test;

TEST_CASE("codegen subtraction and unary negate", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 x = 10 - 3;
    x = x + -1;
    x
end)") == 6);
}

TEST_CASE("codegen mul div mod wrap and results", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    6 * 7
end)") == 42);
    CHECK(run_main_literal(R"(fun main() -> uint8
    200 * 2
end)") == 144);
    CHECK(run_main_literal(R"(fun main() -> uint8
    20 / 3
end)") == 6);
    CHECK(run_main_literal(R"(fun main() -> uint8
    20 % 3
end)") == 2);
    CHECK(run_main_literal(R"(fun main() -> uint8
    (3 + 1) * 5
end)") == 20);
}

TEST_CASE("codegen rejects literal division by zero", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    1 / 0
end)"));
    CHECK(compile_fails(R"(fun main() -> uint8
    1 % 0
end)"));
}

TEST_CASE("codegen bitwise and or xor results", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    12 & 10
end)") == 8);
    CHECK(run_main_literal(R"(fun main() -> uint8
    12 | 10
end)") == 14);
    CHECK(run_main_literal(R"(fun main() -> uint8
    12 ^ 10
end)") == 6);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 a = 240;
    mut uint8 b = 15;
    (a & b) | (a ^ b)
end)") == 255);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 x = 7;
    x = x & 3;
    x = x | 8;
    x = x ^ 1;
    x
end)") == 10);
}

TEST_CASE("codegen bitwise complement results", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    ~0
end)") == 255);
    CHECK(run_main_literal(R"(fun main() -> uint8
    ~15
end)") == 240);
    CHECK(run_main_literal(R"(fun main() -> uint8
    ~~42
end)") == 42);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 x = 1;
    ~x
end)") == 254);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 x = 12;
    ~(x & 15)
end)") == 243);
}

TEST_CASE("codegen shift left and right results", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    1 << 3
end)") == 8);
    CHECK(run_main_literal(R"(fun main() -> uint8
    128 >> 1
end)") == 64);
    CHECK(run_main_literal(R"(fun main() -> uint8
    1 << 8
end)") == 0);
    CHECK(run_main_literal(R"(fun main() -> uint8
    255 >> 8
end)") == 0);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 x = 3;
    mut uint8 n = 2;
    (x << n) >> 1
end)") == 6);
}

TEST_CASE("codegen and or truth table", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    if true and true
        n = 1;
    end
    n
end)") == 1);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    if true and false
        n = 1;
    end
    n
end)") == 0);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    if false or true
        n = 1;
    end
    n
end)") == 1);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    if (false and true) or false
        n = 1;
    end
    n
end)") == 0);
}

TEST_CASE("codegen and or short-circuit skips call", "[codegen]") {
    CHECK(run_main_literal(R"(fun mark(mut uint8[1] xs) -> bool
    xs[0] = xs[0] + 1;
    false
end

fun main() -> uint8
    mut uint8[1] c = [0];
    if false and mark(c)
        c[0] = 9;
    end
    if true or mark(c)
        c[0] = c[0];
    end
    c[0]
end)") == 0);
}

TEST_CASE("codegen not inverts bool conditions", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    if not false
        n = 1;
    end
    n
end)") == 1);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    if not true
        n = 1;
    end
    n
end)") == 0);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    if not (true and false)
        n = 1;
    end
    n
end)") == 1);
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    if not false and true
        n = 1;
    end
    n
end)") == 1);
}
