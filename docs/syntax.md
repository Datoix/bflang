# bflang syntax

This file tracks what the **compiler currently accepts**.

## Current program shape

```bfl
fun main() -> uint8
    42
end
```

Compiles to Brainfuck that leaves `42` in tape cell 0 (`bflangc file.bfl`).

### Grammar (implemented)

```text
Program  := Function
Function := "fun" Ident "(" ")" "->" Type Block
Type     := "uint8" | "void" | "bool"
Block    := Expr "end" [ ";" ]
Expr     := Uint8Lit
```

- Entry for codegen must be `main() -> uint8` with a uint8 literal body.
- `//` line comments are skipped by the lexer.
- Optional `;` after `end`.

### Not yet

`mut`, statements, `if`/`while`, arrays, structs, modules, operators, I/O.
