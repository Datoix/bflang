/// @file calls_tests.cpp
/// Inlined helpers, recursion, and call diagnostics.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace bflang_test;

TEST_CASE("codegen inlines helper function call", "[codegen]") {
    CHECK(run_main_literal(R"(fun add1(uint8 x) -> uint8
    x + 1
end
fun main() -> uint8
    add1(41)
end)") == 42);
}

TEST_CASE("codegen mut array parameter is shared", "[codegen]") {
    CHECK(run_main_literal(R"(fun bump(mut uint8[2] xs) -> void
    xs[0] = xs[0] + 5;
end
fun main() -> uint8
    mut uint8[2] a = [1, 2];
    bump(a);
    a[0]
end)") == 6);
}

TEST_CASE("codegen void call statement", "[codegen]") {
    const auto result = run_program(R"(fun beep() -> void
    print 'x';
end
fun main() -> uint8
    beep();
    7
end)");
    CHECK(result.cell0 == 7);
    CHECK(result.stdout_text == "x");
}

TEST_CASE("codegen factorial recursion", "[codegen]") {
    CHECK(run_main_literal(R"(fun fact(uint8 n) -> uint8
    mut uint8 r = 1;
    if n == 0
        r = 1;
    else
        mut uint8 t = fact(n - 1);
        r = t * n;
    end
    r
end
fun main() -> uint8
    fact(5)
end)") == 120);
}

TEST_CASE("codegen mutual recursion", "[codegen]") {
    CHECK(run_main_literal(R"(fun even(uint8 n) -> uint8
    mut uint8 r = 0;
    if n == 0
        r = 1;
    else
        r = odd(n - 1);
    end
    r
end
fun odd(uint8 n) -> uint8
    mut uint8 r = 0;
    if n == 0
        r = 0;
    else
        r = even(n - 1);
    end
    r
end
fun main() -> uint8
    even(4)
end)") == 1);
}

TEST_CASE("codegen fibonacci recursion", "[codegen]") {
    CHECK(run_main_literal(R"(fun fib(uint8 n) -> uint8
    mut uint8 r = 0;
    if n == 0
        r = 0;
    else
        if n == 1
            r = 1;
        else
            mut uint8 a = fib(n - 1);
            mut uint8 b = fib(n - 2);
            r = a + b;
        end
    end
    r
end
fun main() -> uint8
    fib(7)
end)") == 13);
}

TEST_CASE("codegen loads array with variable index", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8[3] a = [10, 20, 30];
    mut uint8 i = 1;
    a[i]
end)") == 20);
}

TEST_CASE("codegen nested break exits nearest loop", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    mut uint8 outer = 0;
    while outer < 2
        mut uint8 inner = 0;
        while inner < 10
            inner = inner + 1;
            if inner == 2
                break;
            end
        end
        n = n + inner;
        outer = outer + 1;
    end
    n
end)") == 4);
}

TEST_CASE("codegen inlines multi-arg call", "[codegen]") {
    CHECK(run_main_literal(R"(fun add(uint8 a, uint8 b) -> uint8
    a + b
end
fun main() -> uint8
    add(3, 4)
end)") == 7);
}

TEST_CASE("codegen rejects const array index out of bounds", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    mut uint8[3] a = [1, 2, 3];
    a[3]
end)"));
}

TEST_CASE("codegen rejects array literal length mismatch", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    mut uint8[2] a = [1, 2, 3];
    a[0]
end)"));
}

TEST_CASE("codegen rejects store into immutable array element", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    uint8[2] a = [1, 2];
    a[0] = 9;
    a[0]
end)"));
}

TEST_CASE("codegen rejects assign to whole array", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    mut uint8[2] a = [1, 2];
    a = [3, 4];
    a[0]
end)"));
}

TEST_CASE("codegen rejects immutable array as mut param", "[codegen]") {
    CHECK(compile_fails(R"(fun bump(mut uint8[2] xs) -> void
    xs[0] = 1;
end
fun main() -> uint8
    uint8[2] a = [1, 2];
    bump(a);
    a[0]
end)"));
}

TEST_CASE("codegen rejects wrong call arity", "[codegen]") {
    CHECK(compile_fails(R"(fun add1(uint8 x) -> uint8
    x + 1
end
fun main() -> uint8
    add1(1, 2)
end)"));
}

TEST_CASE("codegen rejects unknown function", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    missing(1)
end)"));
}

TEST_CASE("codegen rejects void call as value", "[codegen]") {
    CHECK(compile_fails(R"(fun beep() -> void
end
fun main() -> uint8
    beep()
end)"));
}

TEST_CASE("codegen rejects main with parameters", "[codegen]") {
    CHECK(compile_fails(R"(fun main(uint8 x) -> uint8
    x
end)"));
}

TEST_CASE("codegen rejects duplicate function name", "[codegen]") {
    CHECK(compile_fails(R"(fun dup() -> uint8
    1
end
fun dup() -> uint8
    2
end
fun main() -> uint8
    0
end)"));
}
