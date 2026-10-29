/// @file interpreter_tests.cpp
/// Catch2 coverage for Tape growth/underflow and Interpreter semantics.

#include "bflang/bf/interpreter.hpp"
#include "bflang/bf/tape.hpp"

#include <catch2/catch_test_macros.hpp>

#include <sstream>
#include <string>

namespace {

[[nodiscard]] bool run_program(std::string_view program, std::string_view input,
                               std::string& output,
                               bflang::Interpreter& interpreter) {
    std::istringstream in{std::string{input}};
    std::ostringstream out;
    const bool ok = interpreter.run(program, in, out);
    output = out.str();
    return ok;
}

[[nodiscard]] std::string run_ok(std::string_view program,
                                 std::string_view input = {}) {
    bflang::Interpreter interpreter;
    std::string output;
    REQUIRE(run_program(program, input, output, interpreter));
    return output;
}

}  // namespace

TEST_CASE("empty and comment-only programs succeed", "[bf]") {
    CHECK(run_ok("").empty());
    CHECK(run_ok("hello world\nno commands").empty());
}

TEST_CASE("unbalanced brackets fail before execution", "[bf]") {
    bflang::Interpreter interpreter;
    std::string output;
    CHECK_FALSE(run_program("[", "", output, interpreter));
    CHECK_FALSE(run_program("]", "", output, interpreter));
    CHECK_FALSE(run_program("++[+", "", output, interpreter));
    CHECK(output.empty());
}

TEST_CASE("cell values wrap as uint8", "[bf]") {
    // 256 times '+' then '.' → 0
    CHECK(run_ok(std::string(256, '+') + ".") == std::string(1, '\0'));
    // One '-' from zero then '.' → 255
    CHECK(run_ok("-.") == std::string(1, '\xFF'));
}

TEST_CASE("tape grows on move right", "[bf]") {
    bflang::Tape tape{1};
    REQUIRE(tape.size() == 1);
    tape.move_right();
    REQUIRE(tape.size() == 2);
    REQUIRE(tape.pointer() == 1);
    tape.cell() = 42;
    CHECK(tape.cell() == 42);

    // Far right via BF, then print
    const std::string program = std::string(40'000, '>') + "+.";
    CHECK(run_ok(program) == std::string(1, '\x01'));
}

TEST_CASE("move left past zero fails the run", "[bf]") {
    bflang::Interpreter interpreter;
    std::string output;
    CHECK_FALSE(run_program("<", "", output, interpreter));
    CHECK_FALSE(run_program("+><<", "", output, interpreter));
}

TEST_CASE("loop moves a value to the next cell", "[bf]") {
    // cell0 = 3; [->+<] → cell0 = 0, cell1 = 3; then > . prints 3
    CHECK(run_ok("+++[->+<]>.") == std::string(1, '\x03'));
}

TEST_CASE("input echoes and EOF sets cell to zero", "[bf]") {
    CHECK(run_ok(",.,.", "AB") == "AB");

    // Read one byte, then EOF on second ',' → cell 0 → print NUL
    const std::string out = run_ok(",.,.", "Z");
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 'Z');
    CHECK(out[1] == '\0');
}

TEST_CASE("classic hello world", "[bf]") {
    // Well-known short Hello World (Wikipedia / common BF demos).
    constexpr std::string_view hello =
        "++++++++[>++++[>++>+++>+++>+<<<<-]>+>+>->>+[<]<-]>>.>---.+++++++.."
        "+++.>>.<-.<.+++.------.--------.>>+.>++.";
    CHECK(run_ok(hello) == "Hello World!\n");
}
