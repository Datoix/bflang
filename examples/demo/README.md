# Classic demos

Small programs that exercise the current language (loops, arrays, helpers, `print`).

## Build the compiler

From the repo root (once):

```bash
cmake -S . -B build
cmake --build build
```

Binaries: `build/src/bflangc` (compile `.bfl` → Brainfuck) and `build/src/bflangbf` (run `.bf`).

## Run a demo

```bash
./build/src/bflangc examples/demo/fibonacci.bfl > /tmp/fib.bf
./build/src/bflangbf /tmp/fib.bf

./build/src/bflangc examples/demo/bubble_sort.bfl > /tmp/bubble.bf
./build/src/bflangbf /tmp/bubble.bf

./build/src/bflangc examples/demo/sieve.bfl > /tmp/sieve.bf
./build/src/bflangbf /tmp/sieve.bf

./build/src/bflangc examples/demo/factorial.bfl > /tmp/fact.bf
./build/src/bflangbf /tmp/fact.bf
```

Stdout is the demo text. Tape cell 0 holds `main`'s result (often unused).

### The Brainfuck interpreter

`bf_interp.bfl` is a Brainfuck interpreter written in bflang. It reads its
program from stdin — paste it, press Enter — and then interprets it. Anything
after the newline is the interpreted program's own input, consumed by its `,`
commands.

```bash
./build/src/bflangc examples/demo/bf_interp.bfl > /tmp/interp.bf

# paste a program, press Enter:  +++++[>++++++++++<-]>.
./build/src/bflangbf --stats /tmp/interp.bf

# or from a shell, program first, then its input data
printf '+++++[>++++++++++<-]>.\n' | ./build/src/bflangbf /tmp/interp.bf
```

Program text is capped at 128 bytes, and an unmatched `[` stops at the end of
the program instead of wandering. A loop that never terminates needs
`--max-steps N`; `--stats` reports how much work a run did. Expect roughly a
millisecond per interpreted step, so a 106-byte Hello World takes ~18 s.

### Expected output

| Demo | Stdout (approx.) |
|------|------------------|
| `fibonacci.bfl` | `0 1 1 2 3 5 8 ` |
| `bubble_sort.bfl` | `1 2 3 5 7 9 ` |
| `sieve.bfl` | `2 3 5 7 11 13 17 19 23 29 ` |
| `factorial.bfl` | `120` |
