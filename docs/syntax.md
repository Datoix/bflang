# bflang syntax

This file tracks what the **compiler currently accepts**.

## Current program shape

```bfl
fun main() -> uint8
    mut uint8 x = 3;
    x = x + 1;
    x
end
```

Compiles to Brainfuck that leaves the function result in tape cell 0 (`bflangc file.bfl`).

### Grammar (implemented)

```text
Program   := Function
Function  := "fun" Ident "(" ")" "->" Type Statement* Expression "end" [ ";" ]
Type      := "uint8" | "void" | "bool"
Statement := Declaration | Assignment
Declaration := [ "mut" ] Type Ident "=" Expression ";"
Assignment  := Ident "=" Expression ";"
Expression  := Primary { "+" Primary }
Primary     := Uint8Literal | Ident
```

- Entry for codegen must be `main() -> uint8`.
- Locals are `uint8` only for now; immutable by default, `mut` required to assign.
- Addition is left-associative; nested `+` chains beyond simple shapes may be rejected by lowering.
- `//` line comments are skipped by the lexer.
- Optional `;` after `end`.

### Not yet

`if`/`while`, arrays, structs, modules, other operators, I/O.
