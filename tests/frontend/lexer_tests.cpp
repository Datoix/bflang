/// @file lexer_tests.cpp
/// Lexer coverage for current frontend tokens and errors.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/lexer.hpp"
#include "bflang/frontend/token.hpp"

#include <catch2/catch_test_macros.hpp>

#include <vector>

namespace {

[[nodiscard]] std::vector<bflang::Token> lex(std::string_view source) {
    bflang::Diagnostics diagnostics;
    bflang::Lexer lexer{source, "test.bfl", diagnostics};
    auto tokens = lexer.tokenize();
    REQUIRE_FALSE(diagnostics.has_errors());
    return tokens;
}

[[nodiscard]] bool lex_has_errors(std::string_view source) {
    bflang::Diagnostics diagnostics;
    bflang::Lexer lexer{source, "test.bfl", diagnostics};
    (void)lexer.tokenize();
    return diagnostics.has_errors();
}

}  // namespace

TEST_CASE("lexer tokenizes minimal main program", "[frontend][lexer]") {
    constexpr std::string_view source = R"(fun main() -> uint8
    42
end)";

    const auto tokens = lex(source);
    REQUIRE(tokens.size() >= 9);
    CHECK(tokens[0].kind == bflang::TokenKind::KwFun);
    CHECK(tokens[1].kind == bflang::TokenKind::Ident);
    CHECK(tokens[1].text == "main");
    CHECK(tokens[2].kind == bflang::TokenKind::LParen);
    CHECK(tokens[3].kind == bflang::TokenKind::RParen);
    CHECK(tokens[4].kind == bflang::TokenKind::Arrow);
    CHECK(tokens[5].kind == bflang::TokenKind::KwUint8);
    CHECK(tokens[6].kind == bflang::TokenKind::IntegerLiteral);
    CHECK(tokens[6].text == "42");
    CHECK(tokens[7].kind == bflang::TokenKind::KwEnd);
    CHECK(tokens.back().kind == bflang::TokenKind::EndOfFile);
}

TEST_CASE("lexer skips line comments", "[frontend][lexer]") {
    const auto tokens = lex("// hi\nfun main() -> void\n0\nend");
    CHECK(tokens[0].kind == bflang::TokenKind::KwFun);
    CHECK(tokens[5].kind == bflang::TokenKind::KwVoid);
}

TEST_CASE("lexer accepts optional end semicolon as Semi token",
          "[frontend][lexer]") {
    const auto tokens = lex("fun main() -> uint8\n1\nend;");
    REQUIRE(tokens.size() >= 10);
    CHECK(tokens[7].kind == bflang::TokenKind::KwEnd);
    CHECK(tokens[8].kind == bflang::TokenKind::Semi);
}

TEST_CASE("lexer tokenizes bool keyword", "[frontend][lexer]") {
    const auto tokens = lex("fun main() -> bool\n0\nend");
    CHECK(tokens[5].kind == bflang::TokenKind::KwBool);
}

TEST_CASE("lexer reports unexpected character", "[frontend][lexer]") {
    CHECK(lex_has_errors("fun main() -> uint8\n@\nend"));
}

TEST_CASE("lexer tokenizes character literals", "[frontend][lexer]") {
    const auto tokens = lex("'A' '\\n' '\\t' '\\r' '\\\\' '\\'' '\\0'");
    CHECK(tokens[0].kind == bflang::TokenKind::CharLiteral);
    CHECK(tokens[0].text == "'A'");
    CHECK(tokens[1].kind == bflang::TokenKind::CharLiteral);
    CHECK(tokens[1].text == "'\\n'");
    CHECK(tokens[2].kind == bflang::TokenKind::CharLiteral);
    CHECK(tokens[2].text == "'\\t'");
    CHECK(tokens[3].kind == bflang::TokenKind::CharLiteral);
    CHECK(tokens[3].text == "'\\r'");
    CHECK(tokens[4].kind == bflang::TokenKind::CharLiteral);
    CHECK(tokens[4].text == "'\\\\'");
    CHECK(tokens[5].kind == bflang::TokenKind::CharLiteral);
    CHECK(tokens[5].text == "'\\''");
    CHECK(tokens[6].kind == bflang::TokenKind::CharLiteral);
    CHECK(tokens[6].text == "'\\0'");
    // Decoded by the lexer: the parser reads `char_value`, never the spelling.
    CHECK(tokens[0].char_value == static_cast<std::uint8_t>('A'));
    CHECK(tokens[1].char_value == static_cast<std::uint8_t>('\n'));
    CHECK(tokens[2].char_value == static_cast<std::uint8_t>('\t'));
    CHECK(tokens[3].char_value == static_cast<std::uint8_t>('\r'));
    CHECK(tokens[4].char_value == static_cast<std::uint8_t>('\\'));
    CHECK(tokens[5].char_value == static_cast<std::uint8_t>('\''));
    CHECK(tokens[6].char_value == 0);
}

TEST_CASE("lexer rejects empty character literal", "[frontend][lexer]") {
    CHECK(lex_has_errors("''"));
}

TEST_CASE("lexer rejects unterminated character literal", "[frontend][lexer]") {
    CHECK(lex_has_errors("'A"));
    CHECK(lex_has_errors("'\\n"));
}

TEST_CASE("lexer rejects multi-character literal body", "[frontend][lexer]") {
    CHECK(lex_has_errors("'ab'"));
}

TEST_CASE("lexer tokenizes control flow and comparisons", "[frontend][lexer]") {
    const auto tokens = lex(
        "if while for else break continue == != < <= > >= true false print read [ ] , -");
    CHECK(tokens[0].kind == bflang::TokenKind::KwIf);
    CHECK(tokens[1].kind == bflang::TokenKind::KwWhile);
    CHECK(tokens[2].kind == bflang::TokenKind::KwFor);
    CHECK(tokens[3].kind == bflang::TokenKind::KwElse);
    CHECK(tokens[4].kind == bflang::TokenKind::KwBreak);
    CHECK(tokens[5].kind == bflang::TokenKind::KwContinue);
    CHECK(tokens[6].kind == bflang::TokenKind::EqualEqual);
    CHECK(tokens[7].kind == bflang::TokenKind::BangEqual);
    CHECK(tokens[8].kind == bflang::TokenKind::Less);
    CHECK(tokens[9].kind == bflang::TokenKind::LessEqual);
    CHECK(tokens[10].kind == bflang::TokenKind::Greater);
    CHECK(tokens[11].kind == bflang::TokenKind::GreaterEqual);
    CHECK(tokens[12].kind == bflang::TokenKind::KwTrue);
    CHECK(tokens[13].kind == bflang::TokenKind::KwFalse);
    CHECK(tokens[14].kind == bflang::TokenKind::KwPrint);
    CHECK(tokens[15].kind == bflang::TokenKind::KwRead);
    CHECK(tokens[16].kind == bflang::TokenKind::LBracket);
    CHECK(tokens[17].kind == bflang::TokenKind::RBracket);
    CHECK(tokens[18].kind == bflang::TokenKind::Comma);
    CHECK(tokens[19].kind == bflang::TokenKind::Minus);
}

TEST_CASE("lexer tokenizes minus and arrow", "[frontend][lexer]") {
    const auto tokens = lex("-> - +");
    CHECK(tokens[0].kind == bflang::TokenKind::Arrow);
    CHECK(tokens[1].kind == bflang::TokenKind::Minus);
    CHECK(tokens[2].kind == bflang::TokenKind::Plus);
}

TEST_CASE("lexer tokenizes and or not and arithmetic ops", "[frontend][lexer]") {
    const auto tokens = lex("and or not * / %");
    CHECK(tokens[0].kind == bflang::TokenKind::KwAnd);
    CHECK(tokens[1].kind == bflang::TokenKind::KwOr);
    CHECK(tokens[2].kind == bflang::TokenKind::KwNot);
    CHECK(tokens[3].kind == bflang::TokenKind::Star);
    CHECK(tokens[4].kind == bflang::TokenKind::Slash);
    CHECK(tokens[5].kind == bflang::TokenKind::Percent);
}

TEST_CASE("lexer tokenizes bitwise ops", "[frontend][lexer]") {
    const auto tokens = lex("& | ^ ~");
    CHECK(tokens[0].kind == bflang::TokenKind::Ampersand);
    CHECK(tokens[1].kind == bflang::TokenKind::Pipe);
    CHECK(tokens[2].kind == bflang::TokenKind::Caret);
    CHECK(tokens[3].kind == bflang::TokenKind::Tilde);
}

TEST_CASE("lexer tokenizes shift ops", "[frontend][lexer]") {
    const auto tokens = lex("<< >> <= >= < >");
    CHECK(tokens[0].kind == bflang::TokenKind::LessLess);
    CHECK(tokens[1].kind == bflang::TokenKind::GreaterGreater);
    CHECK(tokens[2].kind == bflang::TokenKind::LessEqual);
    CHECK(tokens[3].kind == bflang::TokenKind::GreaterEqual);
    CHECK(tokens[4].kind == bflang::TokenKind::Less);
    CHECK(tokens[5].kind == bflang::TokenKind::Greater);
}
