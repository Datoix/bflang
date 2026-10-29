/// @file literal_main_tests.cpp
/// Compile fun main uint8 literal → BF → interpreter tape cell 0.

#include "bflang/bf/interpreter.hpp"
#include "bflang/common/diagnostics.hpp"
#include "bflang/compile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <sstream>
#include <string>
#include <string_view>

namespace {

[[nodiscard]] std::uint8_t run_main_literal(std::string_view source) {
    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(source, "test.bfl", diagnostics);
    REQUIRE(bf.has_value());
    REQUIRE_FALSE(diagnostics.has_errors());

    bflang::Interpreter interpreter;
    std::istringstream in;
    std::ostringstream out;
    REQUIRE(interpreter.run(*bf, in, out));
    REQUIRE(interpreter.tape().pointer() == 0);
    return interpreter.tape().cell();
}

[[nodiscard]] bool compile_fails(std::string_view source) {
    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(source, "test.bfl", diagnostics);
    return !bf.has_value() || diagnostics.has_errors();
}

}  // namespace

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

TEST_CASE("codegen runs while loop", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 i = 0;
    while i != 3
        i = i + 1;
    end
    i
end)") == 3);
}

TEST_CASE("codegen runs for loop", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    for mut uint8 i = 0; i != 4; i = i + 1
        n = n + 1;
    end
    n
end)") == 4);
}

TEST_CASE("codegen takes if then branch", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 x = 1;
    if x == 1
        x = 9;
    else
        x = 2;
    end
    x
end)") == 9);
}

TEST_CASE("codegen takes if else branch", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 x = 1;
    if x == 0
        x = 9;
    else
        x = 2;
    end
    x
end)") == 2);
}

TEST_CASE("codegen runs while with less-than and bool flag", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    mut bool ok = true;
    while ok
        if n < 3
            n = n + 1;
        else
            ok = false;
        end
    end
    n
end)") == 3);
}

TEST_CASE("codegen rejects assign to immutable bool", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    bool ok = true;
    ok = false;
    0
end)"));
}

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

TEST_CASE("codegen runs examples/minimal.bfl showcase", "[codegen]") {
    const std::string source = R"(fun main() -> uint8
    mut uint8 n = 0;
    uint8 base = 1;
    mut bool ok = true;
    while ok
        if n < 3
            n = n + base;
        else
            ok = false;
        end
    end
    if n == 3
        n = n + 10;
    else
        n = 0;
    end
    n
end)";
    CHECK(run_main_literal(source) == 13);
}
