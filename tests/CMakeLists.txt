include(Catch)

add_executable(bflang_tests
    smoke/compile_smoke.cpp
    bf/interpreter_tests.cpp
    frontend/lexer_tests.cpp
    frontend/parser_tests.cpp
    ir/ir_format_tests.cpp
    codegen/literal_main_tests.cpp
)

target_link_libraries(bflang_tests
    PRIVATE
        bflang
        Catch2::Catch2WithMain
)

target_compile_definitions(bflang_tests
    PRIVATE
        BFLANG_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)

bflang_enable_warnings(bflang_tests)

catch_discover_tests(bflang_tests)
