/// @file size_tests.cpp
/// Guards on compiled Brainfuck size.
///
/// A dynamic array index compiles to a scan over the array, so code size is
/// linear in the array length — once per access site. That is a language limit
/// (Brainfuck has no data-dependent jump), but the *constant* is ours to keep
/// honest, and a superlinear term is always a bug: it used to come from
/// materialising each scan offset with `offset` literal `+` ops.

#include "bflang/compile.hpp"
#include "support/codegen_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

/// Compile `source` and return the Brainfuck length in bytes.
[[nodiscard]] std::size_t bf_size(std::string_view source) {
    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(source, "size.bfl", diagnostics);
    REQUIRE(bf.has_value());
    REQUIRE_FALSE(diagnostics.has_errors());
    return bf->size();
}

[[nodiscard]] std::string zero_array_decl(std::size_t length) {
    std::string source = "    mut uint8[" + std::to_string(length) + "] a = [";
    for (std::size_t index = 0; index < length; ++index) {
        if (index != 0) {
            source += ", ";
        }
        source += '0';
    }
    source += "];\n";
    return source;
}

/// One dynamic load through a byte index.
[[nodiscard]] std::string load_source(std::size_t length) {
    return "fun main() -> uint8\n" + zero_array_decl(length) +
           "    mut uint8 i = 1;\n"
           "    mut uint8 x = a[i];\n"
           "    print x;\n"
           "    0\n"
           "end\n";
}

/// One dynamic store through a byte index.
[[nodiscard]] std::string store_source(std::size_t length) {
    return "fun main() -> uint8\n" + zero_array_decl(length) +
           "    mut uint8 i = 1;\n"
           "    mut uint8 x = 7;\n"
           "    a[i] = x;\n"
           "    print x;\n"
           "    0\n"
           "end\n";
}

}  // namespace

TEST_CASE("dynamic index code size grows linearly, not quadratically",
          "[codegen][size]") {
    // Bytes per element over the second half of each range. A quadratic term
    // makes the later range cost noticeably more per element than the earlier
    // one; linear growth keeps the two roughly equal.
    const std::size_t small = bf_size(load_source(32));
    const std::size_t medium = bf_size(load_source(64));
    const std::size_t large = bf_size(load_source(128));
    REQUIRE(medium > small);
    REQUIRE(large > medium);

    const std::size_t early = (medium - small) / 32;
    const std::size_t late = (large - medium) / 64;
    INFO("bytes/element: 32->64 = " << early << ", 64->128 = " << late);
    CHECK(late * 2 <= early * 3);
}

TEST_CASE("dynamic index stays within its per-element budget",
          "[codegen][size]") {
    // Measured on master before the scan rework: ~1030 B/element for a load at
    // N = 128, and a store costs about twice a load. This ceiling is the
    // regression guard; the scan rework (array-local workbench cells, running
    // offset) targets <= 200 B/element, at which point this should drop.
    constexpr std::size_t kMaxBytesPerLoadElement = 1300;
    constexpr std::size_t kFixedOverhead = 4096;
    constexpr std::size_t kLength = 128;

    const std::size_t load = bf_size(load_source(kLength));
    const std::size_t store = bf_size(store_source(kLength));
    INFO("load = " << load << ", store = " << store);
    CHECK(load <= kLength * kMaxBytesPerLoadElement + kFixedOverhead);
    CHECK(store <= kLength * kMaxBytesPerLoadElement * 2 + kFixedOverhead);
}
