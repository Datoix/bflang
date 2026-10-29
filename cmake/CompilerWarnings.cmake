function(bflang_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        # C++20 designated initializers omit trailing fields on purpose.
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic
                               -Wno-missing-field-initializers)
    endif()
endfunction()
