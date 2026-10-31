#pragma once

/// @file codegen_harness.hpp
/// Codegen test helpers: compile `.bfl` source to Brainfuck, run it on the
/// interpreter, and inspect tape cell 0 / stdout.
///
/// Header-only and `inline`: every codegen test file includes it directly, so a
/// new test file needs no CMake plumbing beyond listing itself.

#include "bflang/bf/interpreter.hpp"
#include "bflang/common/diagnostics.hpp"
#include "bflang/compile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace bflang_test {

/// Tape cell 0 plus captured stdout after a run.
struct RunResult {
    std::uint8_t cell0 = 0;
    std::string stdout_text;
};

[[nodiscard]] inline std::string read_file(const std::string& path) {
    std::ifstream file{path};
    REQUIRE(file);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

[[nodiscard]] inline RunResult run_program(std::string_view source,
                                           std::string_view stdin_text = {},
                                           std::string_view filename =
                                               "test.bfl") {
    bflang::Diagnostics diagnostics;
    const auto bf = bflang::compile_to_brainfuck(source, filename, diagnostics);
    REQUIRE(bf.has_value());
    REQUIRE_FALSE(diagnostics.has_errors());

    bflang::Interpreter interpreter;
    std::istringstream in{std::string{stdin_text}};
    std::ostringstream out;
    REQUIRE(interpreter.run(*bf, in, out));
    REQUIRE(interpreter.tape().pointer() == 0);
    return RunResult{interpreter.tape().cell(), out.str()};
}

[[nodiscard]] inline RunResult run_source_file(const std::string& relative_path,
                                               std::string_view stdin_text = {}) {
    const std::string path = std::string{BFLANG_SOURCE_DIR} + "/" + relative_path;
    return run_program(read_file(path), stdin_text, relative_path);
}

[[nodiscard]] inline std::uint8_t run_main_literal(std::string_view source) {
    return run_program(source).cell0;
}

[[nodiscard]] inline bool compile_fails(std::string_view source) {
    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(source, "test.bfl", diagnostics);
    return !bf.has_value() || diagnostics.has_errors();
}

/// True if compilation failed and some diagnostic contains `needle`. Use this
/// instead of `compile_fails` when the *reason* matters: a program can fail for
/// an unrelated reason and still look like a pass.
[[nodiscard]] inline bool compile_fails_with(std::string_view source,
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

}  // namespace bflang_test
