# bflang syntax

This file tracks what the **compiler currently accepts**.

## Current program shape

See [`examples/minimal.bfl`](../examples/minimal.bfl) (living showcase).

```bfl
fun main() -> uint8
    mut uint8 n = 0;
    uint8 base = 1;
    for mut uint8 i = 0; i != 3; i = i + 1
        n = n + base;
    end
    if n == 3
        n = n + 10;
    else
        n = 0;
    end
    n
end
```

Compiles to Brainfuck that leaves the function result in tape cell 0 (`bflangc file.bfl`).

### Grammar (implemented)

```text
Program     := Function
Function    := "fun" Ident "(" ")" "->" Type Statement* Expression "end" [ ";" ]
Type        := "uint8" | "void" | "bool"
Statement   := Declaration | Assignment | If | While | For
Declaration := [ "mut" ] Type Ident "=" Expression ";"
Assignment  := Ident "=" Expression ";"
If          := "if" Condition Statement* [ "else" Statement* ] "end"
While       := "while" Condition Statement* "end"
For         := "for" Declaration Condition ";" AssignmentNoSemi Statement* "end"
Condition   := Primary ( "==" | "!=" ) Primary
Expression  := Primary { "+" Primary }
Primary     := Uint8Literal | Ident
```

- Entry for codegen must be `main() -> uint8`.
- Locals are `uint8` only; immutable by default, `mut` required to assign.
- `for` init is a full declaration (ends with `;`); step is an assignment without `;`.
- No `then` keyword; each `if` / `while` / `for` closes with its own `end`.
- `//` line comments are skipped by the lexer.
- Optional `;` after function `end`.

### Not yet

`<`/`>`/`<=`/`>=`, `and`/`or`, bool locals, arrays, structs, modules, I/O.
