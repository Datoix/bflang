/// @file literal_main_tests.cpp
/// Compile fun main uint8 literal → BF → interpreter tape cell 0.

#include "bflang/bf/interpreter.hpp"
#include "bflang/common/diagnostics.hpp"
#include "bflang/compile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace {

struct RunResult {
    std::uint8_t cell0 = 0;
    std::string stdout_text;
};

[[nodiscard]] std::string read_file(const std::string& path) {
    std::ifstream file{path};
    REQUIRE(file);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

[[nodiscard]] RunResult run_program(std::string_view source,
                                    std::string_view stdin_text = {},
                                    std::string_view filename = "test.bfl") {
    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(source, filename, diagnostics);
    REQUIRE(bf.has_value());
    REQUIRE_FALSE(diagnostics.has_errors());

    bflang::Interpreter interpreter;
    std::istringstream in{std::string{stdin_text}};
    std::ostringstream out;
    REQUIRE(interpreter.run(*bf, in, out));
    REQUIRE(interpreter.tape().pointer() == 0);
    return RunResult{interpreter.tape().cell(), out.str()};
}

[[nodiscard]] RunResult run_source_file(const std::string& relative_path,
                                        std::string_view stdin_text = {}) {
    const std::string path =
        std::string{BFLANG_SOURCE_DIR} + "/" + relative_path;
    return run_program(read_file(path), stdin_text, relative_path);
}

[[nodiscard]] std::uint8_t run_main_literal(std::string_view source) {
    return run_program(source).cell0;
}

[[nodiscard]] bool compile_fails(std::string_view source) {
    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(source, "test.bfl", diagnostics);
    return !bf.has_value() || diagnostics.has_errors();
}

/// True if compilation failed and some diagnostic contains `needle`. Use this
/// instead of `compile_fails` when the *reason* matters: a program can fail for
/// an unrelated reason and still look like a pass.
[[nodiscard]] bool compile_fails_with(std::string_view source,
                                      std::string_view needle) {
    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(source, "test.bfl", diagnostics);
    if (bf.has_value() && !diagnostics.has_errors()) {
        return false;
    }
    for (const bflang::Diagnostic& diagnostic : diagnostics.items()) {
        if (diagnostic.message.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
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

TEST_CASE("codegen subtraction and unary negate", "[codegen]") {
    CHECK(run_main_literal(R"(fun main() -> uint8
    mut uint8 x = 10 - 3;
    x = x + -1;
    x
end)") == 6);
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

TEST_CASE("codegen runs examples/minimal.bfl showcase", "[codegen]") {
    const auto result = run_source_file("examples/minimal.bfl", "");
    CHECK(result.cell0 == 4);
    CHECK(result.stdout_text == "4\n");
}

TEST_CASE("codegen runs examples/demo/fibonacci.bfl", "[codegen]") {
    const auto result = run_source_file("examples/demo/fibonacci.bfl");
    CHECK(result.cell0 == 8);
    CHECK(result.stdout_text == "0 1 1 2 3 5 8 \n");
}

TEST_CASE("codegen runs examples/demo/bubble_sort.bfl", "[codegen]") {
    const auto result = run_source_file("examples/demo/bubble_sort.bfl");
    CHECK(result.cell0 == 1);
    CHECK(result.stdout_text == "1 2 3 5 7 9 \n");
}

TEST_CASE("codegen runs examples/demo/sieve.bfl", "[codegen]") {
    const auto result = run_source_file("examples/demo/sieve.bfl");
    CHECK(result.cell0 == 10);
    CHECK(result.stdout_text == "2 3 5 7 11 13 17 19 23 29 \n");
}

TEST_CASE("codegen runs examples/demo/factorial.bfl", "[codegen]") {
    const auto result = run_source_file("examples/demo/factorial.bfl");
    CHECK(result.cell0 == 120);
    CHECK(result.stdout_text == "120\n");
}

// ----- local validation and frame sizing (see docs/ir.md) -------------------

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

