add_library(bflang
    common/diagnostics.cpp
    frontend/lexer.cpp
    frontend/parser.cpp
    ir/ir.cpp
    ir/emit.cpp
    ir/scratch.cpp
    ir/frames.cpp
    ir/ir_emit.cpp
    ir/ir_uint16.cpp
    ir/ir_expression.cpp
    ir/ir_statement.cpp
    ir/ir_call.cpp
    ir/ir_plan.cpp
    ir/ir_frame.cpp
    ir/ir_dispatch.cpp
    codegen/brainfuck.cpp
    compile.cpp
    bf/interpreter.cpp
    bf/tape.cpp
)

add_library(bflang::bflang ALIAS bflang)

target_include_directories(bflang
    PUBLIC
        "${PROJECT_SOURCE_DIR}/include"
)

bflang_enable_warnings(bflang)

add_executable(bflangc tools/bflangc/main.cpp)
target_link_libraries(bflangc PRIVATE bflang)
bflang_enable_warnings(bflangc)

add_executable(bflangbf tools/bflangbf/main.cpp)
target_link_libraries(bflangbf PRIVATE bflang)
bflang_enable_warnings(bflangbf)
