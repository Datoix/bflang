# bflang syntax

This file tracks what the **compiler currently accepts**.

## Current program shape

See [`examples/minimal.bfl`](../examples/minimal.bfl) (living showcase).

```bfl
fun add1(uint8 x) -> uint8
    x + 1
end

fun main() -> uint8
    mut uint8 n = 0;
    uint8 base = 1;
    while n < 10
        n = n + base;
        print n + '0';
        print '\n';
        if n == 3
            break;
        end
    end
    if n == 3
        n = add1(n);
        n = n + 9;
        n = n - 0;
    else
        n = 0;
    end
    n
end
```

Compiles to Brainfuck that leaves the function result in tape cell 0. `print` writes one byte (BF `.`). Char literals are uint8 values. Non-`main` functions are inlined (no recursion).

### Grammar (implemented)

```text
Program     := Function+
Function    := "fun" Ident "(" [ Param { "," Param } ] ")" "->" Type Statement* [ Expression ] "end" [ ";" ]
Param       := [ "mut" ] Type Ident
Type        := "uint8" | "void" | "bool"
Statement   := Declaration | Assignment | If | While | For | Print | Read | Break | CallStmt
Declaration := [ "mut" ] Type Ident "=" Expression ";"
Assignment  := Ident "=" Expression ";"
CallStmt    := Ident "(" [ Expression { "," Expression } ] ")" ";"
If          := "if" Condition Statement* [ "else" Statement* ] "end"
While       := "while" Condition Statement* "end"
For         := "for" Declaration Condition ";" AssignmentNoSemi Statement* "end"
Print       := "print" Expression ";"
Read        := "read" Ident ";"
Break       := "break" ";"
Condition   := Comparison | BoolPrimary
Comparison  := Primary ( "==" | "!=" | "<" | "<=" | ">" | ">=" ) Primary
Expression  := Primary { ( "+" | "-" ) Primary }
Primary     := Uint8Literal | CharLiteral | BoolLiteral | Ident [ "(" [ Args ] ")" ] | "-" Primary
BoolLiteral := "true" | "false"
CharLiteral := "'" CharBody "'"
CharBody    := plain char | "\" ( "n" | "t" | "r" | "\" | "'" | "0" )
```

- Entry for codegen must be `main() -> uint8` with no parameters.
- Locals: `uint8` or `bool` (immutable by default; `mut` to assign). `for` init is `uint8` only.
- Char literals are uint8 byte values (no separate `char` type yet).
- Escapes: `\n` `\t` `\r` `\\` `\'` `\0`.
- Arithmetic: `+`, binary `-`, unary `-` (uint8 wrap).
- `print` emits one stdout byte from the expression value (BF `.`).
- `read` stores one stdin byte into an existing `mut uint8` (BF `,`; EOF → 0).
- Multiple functions allowed. Calls are inlined; recursion is rejected. Scalar args are copied into the callee frame.
- Void helpers omit a trailing result expression; void calls are statements only (`foo();`).
- Ordering compares require uint8 operands. Bool conditions use a bool primary or any comparison.
- `break;` exits the nearest `while` / `for`.
- No `then` keyword; each `if` / `while` / `for` closes with its own `end`.
- `//` line comments are skipped by the lexer.

### Run

```bash
cmake --build build
./build/src/bflangc examples/minimal.bfl > /tmp/minimal.bf
./build/src/bflangbf /tmp/minimal.bf
```

### Not yet

`and`/`or`, `*`/`/`/`%`, bitwise ops, `continue`, arrays, structs, modules, string literals, `char` type keyword, recursion / call stack.
