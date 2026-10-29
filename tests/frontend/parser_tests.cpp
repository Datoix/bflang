/// @file parser_tests.cpp
/// Phase-1 parser: `fun main() -> uint8` + trailing literal + `end`.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/ast.hpp"
#include "bflang/frontend/lexer.hpp"
#include "bflang/frontend/parser.hpp"

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string_view>

namespace {

[[nodiscard]] std::optional<bflang::Ast> parse_ok(std::string_view source) {
    bflang::Diagnostics diagnostics;
    bflang::Lexer lexer{source, "test.bfl", diagnostics};
    const auto tokens = lexer.tokenize();
    REQUIRE_FALSE(diagnostics.has_errors());

    bflang::Parser parser{tokens, diagnostics};
    auto ast = parser.parse();
    REQUIRE(ast.has_value());
    REQUIRE_FALSE(diagnostics.has_errors());
    return ast;
}

[[nodiscard]] bool parse_fails(std::string_view source) {
    bflang::Diagnostics diagnostics;
    bflang::Lexer lexer{source, "test.bfl", diagnostics};
    const auto tokens = lexer.tokenize();
    bflang::Parser parser{tokens, diagnostics};
    const auto ast = parser.parse();
    return !ast.has_value() || diagnostics.has_errors();
}

}  // namespace

TEST_CASE("parser accepts minimal main returning a literal",
          "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    42
end)");

    REQUIRE(ast->functions.size() == 1);
    const auto& fn = ast->functions[0];
    CHECK(fn.name == "main");
    CHECK(fn.return_type == bflang::TypeAst::Uint8);
    CHECK(fn.body.kind == bflang::ExprKind::Uint8Lit);
    CHECK(fn.body.uint8_value == 42);
}

TEST_CASE("parser accepts optional semicolon after end", "[frontend][parser]") {
    const auto ast = parse_ok("fun main() -> uint8\n7\nend;");
    REQUIRE(ast->functions.size() == 1);
    CHECK(ast->functions[0].body.uint8_value == 7);
}

TEST_CASE("parser rejects missing end", "[frontend][parser]") {
    CHECK(parse_fails("fun main() -> uint8\n1"));
}

TEST_CASE("parser rejects uint8 literal above 255", "[frontend][parser]") {
    CHECK(parse_fails("fun main() -> uint8\n256\nend"));
}

TEST_CASE("parser accepts void return type in header", "[frontend][parser]") {
    // Body is still a uint8 literal in Phase 1; type-check comes later.
    const auto ast = parse_ok("fun main() -> void\n0\nend");
    CHECK(ast->functions[0].return_type == bflang::TypeAst::Void);
}
