# bflang syntax

Full-language decisions live in the project plan. This file tracks what the
**compiler currently accepts**.

## Phase 1 (current) — minimal program

```bfl
fun main() -> uint8
    42
end
```

### Grammar (implemented)

```text
Program  := Function
Function := "fun" Ident "(" ")" "->" Type Block
Type     := "uint8" | "void" | "bool"
Block    := Expr "end" [ ";" ]
Expr     := Uint8Lit
```

- `main` is a normal identifier; entry-point checking comes later.
- Trailing expression is the function result (no `return` required yet).
- `//` line comments are skipped by the lexer.
- Optional `;` after `end`.

### Not yet

`mut`, statements, `if`/`while`, arrays, structs, modules, operators, I/O.
