/// @file compile_smoke.cpp
/// @brief Minimal Catch2 check that headers link and the version string exists.

#include "bflang/version.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstring>

TEST_CASE("project links and version is set", "[smoke]") {
    REQUIRE(bflang::version_string != nullptr);
    REQUIRE(std::strlen(bflang::version_string) > 0);
}
