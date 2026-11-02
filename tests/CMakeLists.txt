include(Catch)

add_executable(bflang_tests
    smoke/compile_smoke.cpp
    bf/interpreter_tests.cpp
    frontend/lexer_tests.cpp
    frontend/parser_tests.cpp
    diagnostics/location_tests.cpp
    ir/ir_format_tests.cpp
    codegen/basics_tests.cpp
    codegen/control_flow_tests.cpp
    codegen/io_tests.cpp
    codegen/arrays_tests.cpp
    codegen/operators_tests.cpp
    codegen/calls_tests.cpp
    codegen/examples_tests.cpp
    codegen/inlining_tests.cpp
    codegen/uint16_tests.cpp
    codegen/strings_tests.cpp
    codegen/size_tests.cpp
)

# `tests/support/*.hpp` is included as `"support/..."` from every test file.
target_include_directories(bflang_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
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
