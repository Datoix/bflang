# bflang

Custom programming language that compiles to Brainfuck, plus a Brainfuck interpreter.

This repository is currently a **scaffold**: CMake targets, module stubs, and a Catch2 smoke test. Language design and real codegen come later.

## Requirements

- CMake 3.20+
- A C++20 compiler (GCC / Clang / MSVC)
- Git (Catch2 is fetched on configure)

## Build

```bash
cmake -S . -B build
cmake --build build
```

Binaries land in `build/src/`:

- `bflangc` — compiler driver (stub)
- `bflangbf` — Brainfuck runner (stub)

## Test

```bash
ctest --test-dir build --output-on-failure
```

## Layout

| Path | Role |
|------|------|
| `include/bflang/` | Public headers |
| `src/` | Library implementation + CLI tools |
| `tests/` | Catch2 tests |
| `examples/` | Sample `.bfl` programs |
| `docs/syntax.md` | What the frontend currently accepts |

## Language

Minimal program (compiles to BF; value left in tape cell 0):

```bfl
fun main() -> uint8
    42
end
```

```bash
./build/src/bflangc examples/minimal.bfl
```

See [docs/syntax.md](docs/syntax.md).
