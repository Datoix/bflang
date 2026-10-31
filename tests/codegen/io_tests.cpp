/// @file io_tests.cpp
/// Comparisons, print, character literals, and read.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace bflang_test;

TEST_CASE("codegen relational greater and less-equal", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    if 5 > 2
        n = 1;
    end
    if 2 <= 2
        n = n + 10;
    end
    n
end)") == 11);
}

TEST_CASE("codegen print writes stdout bytes", "[codegen]") {
    const auto result = run_program(R"(fun main() -> uint8
    print 'A';
    print '\n';
    0
end)");
    CHECK(result.cell0 == 0);
    CHECK(result.stdout_text == "A\n");
}

TEST_CASE("codegen uses character literals in add and compare", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    uint8 digit = '0' + 5;
    mut uint8 n = 0;
    if digit == '5'
        n = digit;
    end
    n
end)") == static_cast<std::uint8_t>('5'));
}

TEST_CASE("codegen read loads stdin into mut uint8", "[codegen]") {
    const auto result = run_program(R"(fun main() -> uint8
    mut uint8 x = 0;
    read x;
    x
end)",
                                    "Z");
    CHECK(result.cell0 == static_cast<std::uint8_t>('Z'));
}

TEST_CASE("codegen rejects read into immutable", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    uint8 x = 0;
    read x;
    x
end)"));
}
