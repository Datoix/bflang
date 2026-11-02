# bflang syntax

This file tracks what the **compiler currently accepts**.

## Current program shape

[`examples/minimal.bfl`](../examples/minimal.bfl) is the living showcase: it
demonstrates every feature the compiler currently accepts, and it grows with
each language slice. There is deliberately no copy of it here — the embedded
sample that used to live in this spot drifted out of date.

Compiles to Brainfuck that leaves the function result in tape cell 0. `print` writes one byte (BF `.`). Char literals are uint8 values. Fixed `uint8[N]` arrays are contiguous tape cells. Acyclic helpers are inlined; recursive functions use a bounded call stack (see [`ir.md`](ir.md)).

### Grammar (implemented)

```text
Program     := Function+
Function    := "fun" Ident "(" [ Param { "," Param } ] ")" "->" Type Statement* [ Expression ] "end" [ ";" ]
Param       := [ "mut" ] Type Ident
Type        := "uint8" [ "[" Uint8Literal "]" ] | "uint16" | "void" | "bool"
Statement   := Declaration | Assignment | If | While | For | Print | Read | Break | Continue | CallStmt
Declaration := [ "mut" ] Type Ident "=" Expression ";"
Assignment  := Ident [ "[" Expression "]" ] "=" Expression ";"
CallStmt    := Ident "(" [ Expression { "," Expression } ] ")" ";"
If          := "if" Condition Statement* [ "else" Statement* ] "end"
While       := "while" Condition Statement* "end"
For         := "for" Declaration Condition ";" AssignmentNoSemi Statement* "end"
Print       := "print" ( Expression | StringLiteral ) ";"
Read        := "read" Ident ";"
Break       := "break" ";"
Continue    := "continue" ";"
Condition   := BoolAtom [ ( "and" | "or" ) BoolAtom ]
BoolAtom    := "not" BoolAtom | Comparison | BoolPrimary | "(" Condition ")"
Comparison  := Primary ( "==" | "!=" | "<" | "<=" | ">" | ">=" ) Primary
Expression  := Unary [ ( "+" | "-" | "*" | "/" | "%" | "&" | "|" | "^" | "<<" | ">>" ) Unary ]
Unary       := "-" Unary | "~" Unary | Primary
Primary     := Uint8Literal | CharLiteral | BoolLiteral | ArrayLiteral
             | Ident [ "[" Expression "]" | "(" [ Args ] ")" ]
             | "(" Expression ")"
ArrayLiteral := "[" Expression { "," Expression } "]"
BoolLiteral := "true" | "false"
CharLiteral := "'" CharBody "'"
CharBody    := plain char | "\" ( "n" | "t" | "r" | "\" | "'" | "0" )
StringLiteral := '"' { plain char | "\\" ( "n" | "t" | "r" | "\\" | "'" | '"' | "0" ) } '"'
```

- Entry for codegen must be `main() -> uint8` with no parameters.
- Locals: `uint8`, `uint16`, or `bool` (immutable by default; `mut` to assign). `for` init is scalar `uint8` only.
- `uint16` values occupy two little-endian tape cells (`lo`, then `hi`). Supported: `+`, `-`, `*`, `/`, `%`, and comparisons; operands widen implicitly from `uint8`, so a byte array can accumulate into a `uint16`. `*` and `/` are repeated addition/subtraction, so runtime cost is O(value) and code size is constant; literal-only operands fold at compile time. No `uint16[N]`, no bitwise or shifts.
- No silent narrowing: assigning a `uint16` to a `uint8` is a compile error, and an integer literal above 255 is a compile error in a `uint8` context.
- Integer literals parse as `0..65535` and are untyped until used: they take the destination's type, so `mut uint16 w = 300; w = w + 200;` keeps 500.
- Arrays: `uint8[N]` only (`N` ≥ 1). Init with `[…]` of length `N`. Index with `a[i]`; assign `a[i] = …` requires `mut`.
- Index expressions are `uint8` or `uint16`. Constant index ≥ `N` is a compile error. A byte index over an array of ≤ 255 cells is a fixed-size *walk* (see [`ir.md`](ir.md)), so code size does not grow with `N`; wider arrays and `uint16` indices use a 16-bit countdown, which still costs O(`N`) instructions per access. Each element occupies **3 tape cells** (data, countdown, carry) plus a wall and a guard cell per array. Nested indexing (`a[b[i]]`) is not supported. Runtime OOB reads 0 and drops the store.
- Char literals are uint8 byte values (no separate `char` type yet).
- Escapes (chars and strings): `\n` `\t` `\r` `\\` `\'` `\"` `\0`.
- Arithmetic: `+`, `-`, `*`, `/`, `%`, unary `-` (uint8 wrap). At most one binary operator per expression; nest with `(…)`.
- Bitwise: `&`, `|`, `^`, unary `~` on uint8 (wrapping byte ops). `~` is ones' complement. Same single-operator / parentheses rule as arithmetic for binaries.
- Shifts: `<<`, `>>` on uint8 (logical). Count ≥ 8 yields 0. Same single-operator / parentheses rule.
- Literal divisor `0` in `/` or `%` is a compile error. Runtime divisor `0` is undefined.
- `and` / `or` are short-circuit, conditions only. At most one `and`/`or` per condition; nest with `(…)`.
- `not` inverts a bool condition atom (true↔false / 0↔1). Conditions only; binds tighter than `and`/`or` (`not a and b` → `(not a) and b`). Nest with `(…)`.
- `print` emits one stdout byte from an expression, or a whole string literal (each byte written inline — no string type, no loop). Strings are only valid as a `print` operand. Printing a `uint16` writes its decimal digits (no raw bytes).
- `read` stores one stdin byte into an existing `mut uint8` (BF `,`; EOF → 0).
- Multiple functions allowed. Array params are shared (`mut uint8[N]` to write elements). Acyclic calls are inlined; recursive functions use the call stack (array params not allowed on recursive functions). Scalar args are copied into the callee frame. Bind a recursive call to a local before using it in a larger expression.
- Void helpers omit a trailing result expression; void calls are statements only (`foo();`).
- Ordering compares require matching operand types (`uint8` or `uint16`; a byte widens in a `uint16` compare). Bool conditions use a bool primary, comparison, `not`, or `and`/`or`.
- `break;` exits the nearest `while` / `for`.
- `continue;` skips to the next iteration of the nearest `while` / `for` (for: runs the step assignment, then rechecks the condition).
- No `then` keyword; each `if` / `while` / `for` closes with its own `end`.
- `//` line comments are skipped by the lexer.

### Run

```bash
cmake --build build
./build/src/bflangc examples/minimal.bfl > /tmp/minimal.bf
./build/src/bflangbf /tmp/minimal.bf
```

`bflangc --no-bounds-check` omits the out-of-range guard on every array access.
Use it only when the source has already bounded every index: without the guard a
bad index walks past the array and corrupts neighbouring cells.

`bflangbf` options: `--max-steps N` stops a runaway program after `N`
bytecode instructions (a run of `++++` counts once), and `--stats` reports the
step count on stderr so stdout stays the program's own output. Both exist
because a slow program and a spinning one look identical otherwise.

Compiler IR (AST → tape ops): see [`ir.md`](ir.md).

### Not yet

`uint16` arrays / bitwise and shifts on `uint16`, structs, modules, `char` type keyword, nested array indices.
