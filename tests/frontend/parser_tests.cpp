/// @file parser_tests.cpp
/// Parser coverage for fun main, locals, and syntax errors.

#include "bflang/common/diagnostics.hpp"
#include "bflang/frontend/ast.hpp"
#include "bflang/frontend/lexer.hpp"
#include "bflang/frontend/parser.hpp"

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace {

[[nodiscard]] std::optional<bflang::Program> parse_ok(std::string_view source) {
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
    if (diagnostics.has_errors()) {
        return true;
    }
    bflang::Parser parser{tokens, diagnostics};
    const auto ast = parser.parse();
    return !ast.has_value() || diagnostics.has_errors();
}

[[nodiscard]] std::string read_file(const std::string& path) {
    std::ifstream file{path};
    REQUIRE(file);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

}  // namespace

TEST_CASE("parser accepts minimal main returning a literal",
          "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    42
end)");

    REQUIRE(ast->functions.size() == 1);
    const auto& function = ast->functions[0];
    CHECK(function.name == "main");
    CHECK(function.return_type == bflang::TypeName::Uint8);
    CHECK(function.result.kind == bflang::ExpressionKind::IntegerLiteral);
    CHECK(function.result.value == 42);
}

TEST_CASE("parser accepts optional semicolon after end", "[frontend][parser]") {
    const auto ast = parse_ok("fun main() -> uint8\n7\nend;");
    REQUIRE(ast->functions.size() == 1);
    CHECK(ast->functions[0].result.value == 7);
}

TEST_CASE("parser rejects missing end", "[frontend][parser]") {
    CHECK(parse_fails("fun main() -> uint8\n1"));
}

TEST_CASE("parser accepts integer literals up to 65535", "[frontend][parser]") {
    // The literal is untyped at parse time: 256 is a valid uint16 value even in
    // a uint8 function, where lowering then reports the range error.
    const auto ast = parse_ok("fun main() -> uint8\n65535\nend");
    CHECK(ast->functions[0].result.kind == bflang::ExpressionKind::IntegerLiteral);
    CHECK(ast->functions[0].result.value == 65535U);

    CHECK(parse_fails("fun main() -> uint8\n65536\nend"));
}

TEST_CASE("parser accepts void return type in header", "[frontend][parser]") {
    const auto ast = parse_ok("fun main() -> void\nend");
    CHECK(ast->functions[0].return_type == bflang::TypeName::Void);
}

TEST_CASE("parser accepts bool return type in header", "[frontend][parser]") {
    const auto ast = parse_ok("fun main() -> bool\n0\nend");
    CHECK(ast->functions[0].return_type == bflang::TypeName::Bool);
}

TEST_CASE("parser rejects missing opening paren", "[frontend][parser]") {
    CHECK(parse_fails("fun main) -> uint8\n1\nend"));
}

TEST_CASE("parser rejects missing arrow", "[frontend][parser]") {
    CHECK(parse_fails("fun main() uint8\n1\nend"));
}

TEST_CASE("parser rejects missing closing paren", "[frontend][parser]") {
    CHECK(parse_fails("fun main( -> uint8\n1\nend"));
}

TEST_CASE("parser rejects missing fun keyword", "[frontend][parser]") {
    CHECK(parse_fails("main() -> uint8\n1\nend"));
}

TEST_CASE("parser rejects trailing tokens after functions", "[frontend][parser]") {
    CHECK(parse_fails("fun main() -> uint8\n1\nend\n42"));
}

TEST_CASE("parser accepts multiple functions", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun add1(uint8 x) -> uint8
    x + 1
end
fun main() -> uint8
    add1(41)
end)");
    REQUIRE(ast->functions.size() == 2);
    CHECK(ast->functions[0].name == "add1");
    CHECK(ast->functions[0].parameters.size() == 1);
    CHECK(ast->functions[1].name == "main");
    CHECK(ast->functions[1].result.kind == bflang::ExpressionKind::Call);
}

TEST_CASE("parser accepts examples/minimal.bfl from disk", "[frontend][parser]") {
    const std::string source =
        read_file(std::string{BFLANG_SOURCE_DIR} + "/examples/minimal.bfl");
    const auto ast = parse_ok(source);
    REQUIRE(ast->functions.size() == 4);
    CHECK(ast->functions[0].name == "add1");
    CHECK(ast->functions[1].name == "bump");
    CHECK(ast->functions[2].name == "sum_to");
    CHECK(ast->functions.back().name == "main");
    CHECK(ast->functions.back().result.kind == bflang::ExpressionKind::Variable);
    CHECK(ast->functions.back().result.name == "acc");
}

TEST_CASE("parser accepts examples/demo programs from disk",
          "[frontend][parser]") {
    for (const char* relative : {
             "examples/demo/fibonacci.bfl",
             "examples/demo/bubble_sort.bfl",
             "examples/demo/sieve.bfl",
             "examples/demo/factorial.bfl",
         }) {
        const auto ast =
            parse_ok(read_file(std::string{BFLANG_SOURCE_DIR} + "/" + relative));
        REQUIRE(ast->functions.size() >= 1);
        CHECK(ast->functions.back().name == "main");
    }
}

TEST_CASE("parser accepts mut decl assign and add", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 x = 3;
    x = x + 1;
    x
end)");

    const auto& function = ast->functions[0];
    REQUIRE(function.statements.size() == 2);
    CHECK(function.statements[0].kind == bflang::StatementKind::Declaration);
    CHECK(function.statements[0].is_mutable);
    CHECK(function.statements[0].name == "x");
    CHECK(function.statements[1].kind == bflang::StatementKind::Assignment);
    CHECK(function.result.kind == bflang::ExpressionKind::Variable);
    CHECK(function.result.name == "x");
}

TEST_CASE("parser accepts subtraction and unary negate", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 x = 10 - 3;
    x = x + -1;
    x
end)");
    CHECK(ast->functions[0].statements[0].expression.kind ==
          bflang::ExpressionKind::Sub);
    CHECK(ast->functions[0].statements[1].expression.kind ==
          bflang::ExpressionKind::Add);
    CHECK(ast->functions[0].statements[1].expression.right->kind ==
          bflang::ExpressionKind::Negate);
}

TEST_CASE("parser accepts immutable decl", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    uint8 y = 2;
    y
end)");
    CHECK_FALSE(ast->functions[0].statements[0].is_mutable);
}

TEST_CASE("parser accepts if else while for", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 n = 0;
    for mut uint8 i = 0; i != 2; i = i + 1
        n = n + 1;
    end
    if n == 2
        n = n + 1;
    else
        n = 0;
    end
    while n != 5
        n = n + 1;
    end
    n
end)");
    REQUIRE(ast->functions[0].statements.size() == 4);
    CHECK(ast->functions[0].statements[1].kind == bflang::StatementKind::For);
    CHECK(ast->functions[0].statements[2].kind == bflang::StatementKind::If);
    CHECK(ast->functions[0].statements[3].kind == bflang::StatementKind::While);
}

TEST_CASE("parser rejects if without end", "[frontend][parser]") {
    CHECK(parse_fails(R"(fun main() -> uint8
    if 1 == 1
        mut uint8 x = 1;
    0
end)"));
}

TEST_CASE("parser accepts character literals", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    print 'A';
    print '\n';
    print '\t';
    print '\r';
    print '\\';
    print '\'';
    print '\0';
    0
end)");
    CHECK(ast->functions[0].statements[0].expression.kind ==
          bflang::ExpressionKind::CharLiteral);
    CHECK(ast->functions[0].statements[0].expression.value ==
          static_cast<std::uint8_t>('A'));
    CHECK(ast->functions[0].statements[1].expression.value ==
          static_cast<std::uint8_t>('\n'));
    CHECK(ast->functions[0].statements[2].expression.value ==
          static_cast<std::uint8_t>('\t'));
    CHECK(ast->functions[0].statements[3].expression.value ==
          static_cast<std::uint8_t>('\r'));
    CHECK(ast->functions[0].statements[4].expression.value ==
          static_cast<std::uint8_t>('\\'));
    CHECK(ast->functions[0].statements[5].expression.value ==
          static_cast<std::uint8_t>('\''));
    CHECK(ast->functions[0].statements[6].expression.value == 0);
}

TEST_CASE("parser rejects unknown character escape", "[frontend][parser]") {
    CHECK(parse_fails("fun main() -> uint8\nprint '\\q';\n0\nend"));
}

TEST_CASE("parser rejects multi-character literal", "[frontend][parser]") {
    CHECK(parse_fails("fun main() -> uint8\nprint 'ab';\n0\nend"));
}

TEST_CASE("parser accepts print and read", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 x = 0;
    read x;
    print x + 48;
    x
end)");
    REQUIRE(ast->functions[0].statements.size() == 3);
    CHECK(ast->functions[0].statements[1].kind == bflang::StatementKind::Read);
    CHECK(ast->functions[0].statements[2].kind == bflang::StatementKind::Print);
}

TEST_CASE("parser accepts break in while", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 n = 0;
    while n < 10
        n = n + 1;
        break;
    end
    n
end)");
    CHECK(ast->functions[0].statements[1].then_body.back().kind ==
          bflang::StatementKind::Break);
}

TEST_CASE("parser accepts continue in while", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 n = 0;
    while n < 10
        n = n + 1;
        continue;
    end
    n
end)");
    CHECK(ast->functions[0].statements[1].then_body.back().kind ==
          bflang::StatementKind::Continue);
}

TEST_CASE("parser accepts continue in for", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 acc = 0;
    for mut uint8 k = 0; k < 3; k = k + 1
        continue;
        acc = acc + 1;
    end
    acc
end)");
    CHECK(ast->functions[0].statements[1].then_body.front().kind ==
          bflang::StatementKind::Continue);
}

TEST_CASE("parser accepts array decl index and break", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8[2] a = [1, 2];
    a[0] = a[1] - 1;
    while true
        break;
    end
    a[0]
end)");
    CHECK(ast->functions[0].statements[0].array_length == 2);
    CHECK(ast->functions[0].statements[1].is_indexed);
    CHECK(ast->functions[0].statements[2].then_body[0].kind ==
          bflang::StatementKind::Break);
    CHECK(ast->functions[0].result.kind == bflang::ExpressionKind::Index);
}

TEST_CASE("parser rejects empty array literal", "[frontend][parser]") {
    CHECK(parse_fails(R"(fun main() -> uint8
    mut uint8[1] a = [];
    a[0]
end)"));
}

TEST_CASE("parser rejects array return type", "[frontend][parser]") {
    CHECK(parse_fails(R"(fun bad() -> uint8[2]
    [1, 2]
end
fun main() -> uint8
    0
end)"));
}

TEST_CASE("parser accepts void call statement", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun beep() -> void
end
fun main() -> uint8
    beep();
    0
end)");
    CHECK(ast->functions[1].statements[0].kind ==
          bflang::StatementKind::ExpressionStatement);
    CHECK(ast->functions[1].statements[0].expression.kind ==
          bflang::ExpressionKind::Call);
}

TEST_CASE("parser accepts bool local and relational condition",
          "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut bool ok = true;
    mut uint8 n = 0;
    while ok
        if n < 3
            n = n + 1;
        else
            ok = false;
        end
    end
    n
end)");
    REQUIRE(ast->functions[0].statements.size() == 3);
    CHECK(ast->functions[0].statements[0].type == bflang::TypeName::Bool);
    CHECK(ast->functions[0].statements[0].expression.kind ==
          bflang::ExpressionKind::BoolLiteral);
    CHECK(ast->functions[0].statements[0].expression.bool_value);
    CHECK(ast->functions[0].statements[2].condition.kind ==
          bflang::ExpressionKind::Variable);
}

TEST_CASE("parser accepts mul div mod and parenthesized nesting",
          "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 x = 3 * 4;
    x = (x + 1) * 2;
    x = x / 5;
    x = x % 3;
    x
end)");
    CHECK(ast->functions[0].statements[0].expression.kind ==
          bflang::ExpressionKind::Mul);
    CHECK(ast->functions[0].statements[1].expression.kind ==
          bflang::ExpressionKind::Mul);
    CHECK(ast->functions[0].statements[2].expression.kind ==
          bflang::ExpressionKind::Div);
    CHECK(ast->functions[0].statements[3].expression.kind ==
          bflang::ExpressionKind::Mod);
}

TEST_CASE("parser accepts bitwise and or xor", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 x = 12 & 10;
    x = x | 1;
    x = (x ^ 3) & 15;
    x
end)");
    CHECK(ast->functions[0].statements[0].expression.kind ==
          bflang::ExpressionKind::BitAnd);
    CHECK(ast->functions[0].statements[1].expression.kind ==
          bflang::ExpressionKind::BitOr);
    CHECK(ast->functions[0].statements[2].expression.kind ==
          bflang::ExpressionKind::BitAnd);
    CHECK(ast->functions[0].statements[2].expression.left->kind ==
          bflang::ExpressionKind::BitXor);
}

TEST_CASE("parser accepts bitwise complement", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 x = ~0;
    x = ~~x;
    x = ~(x & 15);
    x
end)");
    CHECK(ast->functions[0].statements[0].expression.kind ==
          bflang::ExpressionKind::BitNot);
    CHECK(ast->functions[0].statements[1].expression.kind ==
          bflang::ExpressionKind::BitNot);
    CHECK(ast->functions[0].statements[1].expression.right->kind ==
          bflang::ExpressionKind::BitNot);
    CHECK(ast->functions[0].statements[2].expression.kind ==
          bflang::ExpressionKind::BitNot);
    CHECK(ast->functions[0].statements[2].expression.right->kind ==
          bflang::ExpressionKind::BitAnd);
}

TEST_CASE("parser accepts shifts with parentheses nesting",
          "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut uint8 x = 1 << 3;
    x = x >> 1;
    x = (x << 2) >> 1;
    x
end)");
    CHECK(ast->functions[0].statements[0].expression.kind ==
          bflang::ExpressionKind::ShiftLeft);
    CHECK(ast->functions[0].statements[1].expression.kind ==
          bflang::ExpressionKind::ShiftRight);
    CHECK(ast->functions[0].statements[2].expression.kind ==
          bflang::ExpressionKind::ShiftRight);
    CHECK(ast->functions[0].statements[2].expression.left->kind ==
          bflang::ExpressionKind::ShiftLeft);
}

TEST_CASE("parser accepts and or with parentheses", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut bool a = true;
    mut bool b = false;
    mut uint8 n = 0;
    if a and b
        n = 1;
    end
    if (a and b) or a
        n = 2;
    end
    n
end)");
    CHECK(ast->functions[0].statements[3].condition.kind ==
          bflang::ExpressionKind::And);
    CHECK(ast->functions[0].statements[4].condition.kind ==
          bflang::ExpressionKind::Or);
}

TEST_CASE("parser accepts not with parentheses nesting", "[frontend][parser]") {
    const auto ast = parse_ok(R"(fun main() -> uint8
    mut bool a = true;
    mut bool b = false;
    mut uint8 n = 0;
    if not a
        n = 1;
    end
    if not (a and b)
        n = 2;
    end
    if not a and b
        n = 3;
    end
    n
end)");
    CHECK(ast->functions[0].statements[3].condition.kind ==
          bflang::ExpressionKind::Not);
    CHECK(ast->functions[0].statements[4].condition.kind ==
          bflang::ExpressionKind::Not);
    CHECK(ast->functions[0].statements[5].condition.kind ==
          bflang::ExpressionKind::And);
    CHECK(ast->functions[0].statements[5].condition.left->kind ==
          bflang::ExpressionKind::Not);
}

TEST_CASE("parser rejects chained operators without parentheses",
          "[frontend][parser]") {
    CHECK(parse_fails(R"(fun main() -> uint8
    1 + 2 + 3
end)"));
    CHECK(parse_fails(R"(fun main() -> uint8
    1 + 2 * 3
end)"));
    CHECK(parse_fails(R"(fun main() -> uint8
    1 & 2 | 3
end)"));
    CHECK(parse_fails(R"(fun main() -> uint8
    1 << 2 >> 1
end)"));
    CHECK(parse_fails(R"(fun main() -> uint8
    mut bool a = true;
    mut bool b = false;
    if a and b or a
        a = false;
    end
    0
end)"));
}

TEST_CASE("parser rejects not outside a condition", "[frontend][parser]") {
    CHECK(parse_fails(R"(fun main() -> uint8
    mut bool a = not true;
    0
end)"));
    CHECK(parse_fails(R"(fun main() -> uint8
    if not end
    0
end)"));
}
