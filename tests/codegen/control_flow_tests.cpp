/// @file control_flow_tests.cpp
/// if / while / for, break, and continue.

#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace bflang_test;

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

TEST_CASE("codegen break exits while early", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    while n < 10
        n = n + 1;
        if n == 3
            break;
        end
    end
    n
end)") == 3);
}

TEST_CASE("codegen break exits for early", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 acc = 0;
    for mut uint8 k = 0; k < 5; k = k + 1
        acc = acc + 1;
        if k == 1
            break;
        end
    end
    acc
end)") == 2);
}

TEST_CASE("codegen rejects break outside loop", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    break;
    0
end)"));
}

TEST_CASE("codegen continue skips rest of while body", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 n = 0;
    mut uint8 acc = 0;
    while n < 5
        n = n + 1;
        if n == 3
            continue;
        end
        acc = acc + 1;
    end
    acc
end)") == 4);
}

TEST_CASE("codegen continue runs for step then rechecks", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 acc = 0;
    for mut uint8 k = 0; k < 5; k = k + 1
        if k == 2
            continue;
        end
        acc = acc + 1;
    end
    acc
end)") == 4);
}

TEST_CASE("codegen rejects continue outside loop", "[codegen]") {
    CHECK(compile_fails(R"(fun main() -> uint8
    continue;
    0
end)"));
}
