# Details

Date : 2026-10-31 18:45:47

Directory /home/datoix/DEV/projects/bflang

Total : 68 files,  6963 codes, 442 comments, 1057 blanks, all 8462 lines

[Summary](results.md) / Details / [Diff Summary](diff.md) / [Diff Details](diff-details.md)

## Files
| filename | language | code | comment | blank | total |
| :--- | :--- | ---: | ---: | ---: | ---: |
| [.cline/skills/bflang-cpp/SKILL.md](/.cline/skills/bflang-cpp/SKILL.md) | Skill | 99 | 0 | 31 | 130 |
| [.cline/skills/pull-requests/SKILL.md](/.cline/skills/pull-requests/SKILL.md) | Skill | 23 | 0 | 10 | 33 |
| [.cursor/skills/bflang-cpp/SKILL.md](/.cursor/skills/bflang-cpp/SKILL.md) | Skill | 99 | 0 | 31 | 130 |
| [.cursor/skills/pull-requests/SKILL.md](/.cursor/skills/pull-requests/SKILL.md) | Skill | 23 | 0 | 10 | 33 |
| [.github/workflows/ci.yml](/.github/workflows/ci.yml) | YAML | 16 | 0 | 6 | 22 |
| [CMakeLists.txt](/CMakeLists.txt) | CMake | 22 | 0 | 6 | 28 |
| [README.md](/README.md) | Markdown | 36 | 0 | 18 | 54 |
| [build/\_deps/catch2-src/meson.build](/build/_deps/catch2-src/meson.build) | Meson | 11 | 5 | 4 | 20 |
| [build/\_deps/catch2-src/src/catch2/meson.build](/build/_deps/catch2-src/src/catch2/meson.build) | Meson | 358 | 13 | 22 | 393 |
| [build/\_deps/catch2-src/tests/meson.build](/build/_deps/catch2-src/tests/meson.build) | Meson | 64 | 9 | 5 | 78 |
| [cmake/CompilerWarnings.cmake](/cmake/CompilerWarnings.cmake) | CMake | 9 | 0 | 1 | 10 |
| [docs/ir.md](/docs/ir.md) | Markdown | 90 | 0 | 22 | 112 |
| [docs/syntax.md](/docs/syntax.md) | Markdown | 68 | 0 | 13 | 81 |
| [examples/demo/README.md](/examples/demo/README.md) | Markdown | 28 | 0 | 14 | 42 |
| [include/bflang/bf/interpreter.hpp](/include/bflang/bf/interpreter.hpp) | C++ | 14 | 14 | 10 | 38 |
| [include/bflang/bf/tape.hpp](/include/bflang/bf/tape.hpp) | C++ | 19 | 11 | 13 | 43 |
| [include/bflang/codegen/brainfuck.hpp](/include/bflang/codegen/brainfuck.hpp) | C++ | 6 | 3 | 7 | 16 |
| [include/bflang/common/diagnostics.hpp](/include/bflang/common/diagnostics.hpp) | C++ | 25 | 13 | 14 | 52 |
| [include/bflang/common/source\_location.hpp](/include/bflang/common/source_location.hpp) | C++ | 10 | 8 | 8 | 26 |
| [include/bflang/compile.hpp](/include/bflang/compile.hpp) | C++ | 10 | 4 | 7 | 21 |
| [include/bflang/frontend/ast.hpp](/include/bflang/frontend/ast.hpp) | C++ | 99 | 17 | 20 | 136 |
| [include/bflang/frontend/lexer.hpp](/include/bflang/frontend/lexer.hpp) | C++ | 32 | 6 | 11 | 49 |
| [include/bflang/frontend/parser.hpp](/include/bflang/frontend/parser.hpp) | C++ | 66 | 12 | 12 | 90 |
| [include/bflang/frontend/token.hpp](/include/bflang/frontend/token.hpp) | C++ | 62 | 4 | 11 | 77 |
| [include/bflang/ir/emitter.hpp](/include/bflang/ir/emitter.hpp) | C++ | 24 | 14 | 8 | 46 |
| [include/bflang/ir/frames.hpp](/include/bflang/ir/frames.hpp) | C++ | 31 | 21 | 10 | 62 |
| [include/bflang/ir/ir.hpp](/include/bflang/ir/ir.hpp) | C++ | 43 | 27 | 13 | 83 |
| [include/bflang/ir/lowering.hpp](/include/bflang/ir/lowering.hpp) | C++ | 159 | 30 | 27 | 216 |
| [include/bflang/ir/scratch.hpp](/include/bflang/ir/scratch.hpp) | C++ | 24 | 16 | 7 | 47 |
| [include/bflang/ir/tape\_layout.hpp](/include/bflang/ir/tape_layout.hpp) | C++ | 15 | 7 | 8 | 30 |
| [include/bflang/version.hpp](/include/bflang/version.hpp) | C++ | 4 | 4 | 5 | 13 |
| [src/CMakeLists.txt](/src/CMakeLists.txt) | CMake | 32 | 0 | 6 | 38 |
| [src/bf/interpreter.cpp](/src/bf/interpreter.cpp) | C++ | 193 | 15 | 27 | 235 |
| [src/bf/tape.cpp](/src/bf/tape.cpp) | C++ | 48 | 0 | 12 | 60 |
| [src/codegen/brainfuck.cpp](/src/codegen/brainfuck.cpp) | C++ | 108 | 5 | 13 | 126 |
| [src/common/diagnostics.cpp](/src/common/diagnostics.cpp) | C++ | 21 | 0 | 7 | 28 |
| [src/compile.cpp](/src/compile.cpp) | C++ | 26 | 2 | 9 | 37 |
| [src/frontend/lexer.cpp](/src/frontend/lexer.cpp) | C++ | 305 | 13 | 31 | 349 |
| [src/frontend/parser.cpp](/src/frontend/parser.cpp) | C++ | 862 | 12 | 78 | 952 |
| [src/ir/emit.cpp](/src/ir/emit.cpp) | C++ | 60 | 2 | 16 | 78 |
| [src/ir/frames.cpp](/src/ir/frames.cpp) | C++ | 27 | 2 | 9 | 38 |
| [src/ir/ir.cpp](/src/ir/ir.cpp) | C++ | 155 | 3 | 15 | 173 |
| [src/ir/ir\_call.cpp](/src/ir/ir_call.cpp) | C++ | 288 | 22 | 30 | 340 |
| [src/ir/ir\_dispatch.cpp](/src/ir/ir_dispatch.cpp) | C++ | 109 | 2 | 15 | 126 |
| [src/ir/ir\_emit.cpp](/src/ir/ir_emit.cpp) | C++ | 141 | 3 | 21 | 165 |
| [src/ir/ir\_expression.cpp](/src/ir/ir_expression.cpp) | C++ | 602 | 20 | 47 | 669 |
| [src/ir/ir\_frame.cpp](/src/ir/ir_frame.cpp) | C++ | 54 | 5 | 9 | 68 |
| [src/ir/ir\_plan.cpp](/src/ir/ir_plan.cpp) | C++ | 231 | 8 | 17 | 256 |
| [src/ir/ir\_statement.cpp](/src/ir/ir_statement.cpp) | C++ | 339 | 11 | 39 | 389 |
| [src/ir/scratch.cpp](/src/ir/scratch.cpp) | C++ | 23 | 2 | 5 | 30 |
| [src/tools/bflangbf/main.cpp](/src/tools/bflangbf/main.cpp) | C++ | 49 | 2 | 12 | 63 |
| [src/tools/bflangc/main.cpp](/src/tools/bflangc/main.cpp) | C++ | 54 | 4 | 13 | 71 |
| [tests/CMakeLists.txt](/tests/CMakeLists.txt) | CMake | 33 | 0 | 7 | 40 |
| [tests/bf/interpreter\_tests.cpp](/tests/bf/interpreter_tests.cpp) | C++ | 72 | 8 | 18 | 98 |
| [tests/codegen/arrays\_tests.cpp](/tests/codegen/arrays_tests.cpp) | C++ | 24 | 2 | 6 | 32 |
| [tests/codegen/basics\_tests.cpp](/tests/codegen/basics_tests.cpp) | C++ | 42 | 2 | 12 | 56 |
| [tests/codegen/calls\_tests.cpp](/tests/codegen/calls_tests.cpp) | C++ | 195 | 2 | 23 | 220 |
| [tests/codegen/control\_flow\_tests.cpp](/tests/codegen/control_flow_tests.cpp) | C++ | 126 | 2 | 16 | 144 |
| [tests/codegen/examples\_tests.cpp](/tests/codegen/examples_tests.cpp) | C++ | 28 | 3 | 10 | 41 |
| [tests/codegen/inlining\_tests.cpp](/tests/codegen/inlining_tests.cpp) | C++ | 98 | 22 | 11 | 131 |
| [tests/codegen/io\_tests.cpp](/tests/codegen/io_tests.cpp) | C++ | 50 | 2 | 9 | 61 |
| [tests/codegen/operators\_tests.cpp](/tests/codegen/operators_tests.cpp) | C++ | 172 | 2 | 14 | 188 |
| [tests/diagnostics/location\_tests.cpp](/tests/diagnostics/location_tests.cpp) | C++ | 48 | 4 | 12 | 64 |
| [tests/frontend/lexer\_tests.cpp](/tests/frontend/lexer_tests.cpp) | C++ | 146 | 3 | 23 | 172 |
| [tests/frontend/parser\_tests.cpp](/tests/frontend/parser_tests.cpp) | C++ | 477 | 2 | 51 | 530 |
| [tests/ir/ir\_format\_tests.cpp](/tests/ir/ir_format_tests.cpp) | C++ | 62 | 5 | 10 | 77 |
| [tests/smoke/compile\_smoke.cpp](/tests/smoke/compile_smoke.cpp) | C++ | 7 | 2 | 5 | 14 |
| [tests/support/codegen\_harness.hpp](/tests/support/codegen_harness.hpp) | C++ | 67 | 10 | 15 | 92 |

[Summary](results.md) / Details / [Diff Summary](diff.md) / [Diff Details](diff-details.md)