include(Catch)

add_executable(bflang_tests
    smoke/compile_smoke.cpp
)

target_link_libraries(bflang_tests
    PRIVATE
        bflang
        Catch2::Catch2WithMain
)

bflang_enable_warnings(bflang_tests)

catch_discover_tests(bflang_tests)
