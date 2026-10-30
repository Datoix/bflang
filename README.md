# bflang

Custom programming language that compiles to Brainfuck, plus a Brainfuck interpreter.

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

- `bflangc` — compile `.bfl` → Brainfuck on stdout
- `bflangbf` — run a `.bf` file (stdin/stdout)

## Run an example

```bash
./build/src/bflangc examples/minimal.bfl > /tmp/minimal.bf
./build/src/bflangbf /tmp/minimal.bf
```

Showcase prints ASCII digits `1`, `2`, `3` (each on its own line) while counting, then finishes with tape cell 0 = 13.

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
| `docs/syntax.md` | What the compiler currently accepts |
| `docs/ir.md` | AST → IR lowering / tape layout |

## Language

Living showcase (all current features): [`examples/minimal.bfl`](examples/minimal.bfl).

See [docs/syntax.md](docs/syntax.md).
