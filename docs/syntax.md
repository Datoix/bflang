# bflang syntax

This file tracks what the **compiler currently accepts**.

## Current program shape

See [`examples/minimal.bfl`](../examples/minimal.bfl) (living showcase).

```bfl
fun main() -> uint8
    mut uint8 n = 0;
    uint8 base = 1;
    mut bool ok = true;
    while ok
        if n < 3
            n = n + base;
        else
            ok = false;
        end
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
Condition   := Comparison | BoolPrimary
Comparison  := Primary ( "==" | "!=" | "<" | "<=" | ">" | ">=" ) Primary
Expression  := Primary { "+" Primary }
Primary     := Uint8Literal | BoolLiteral | Ident
BoolLiteral := "true" | "false"
```

- Entry for codegen must be `main() -> uint8`.
- Locals: `uint8` or `bool` (immutable by default; `mut` to assign). `for` init is `uint8` only.
- Ordering compares (`<`/`>`/`<=`/`>=`) require uint8 operands. Bool conditions use a bool primary or any comparison.
- Bool values are tape 0/1.
- No `then` keyword; each `if` / `while` / `for` closes with its own `end`.
- `//` line comments are skipped by the lexer.
- Optional `;` after function `end`.

### Not yet

`and`/`or`, other arithmetic, arrays, structs, modules, I/O.
