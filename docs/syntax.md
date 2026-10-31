# bflang syntax

This file tracks what the **compiler currently accepts**.

## Current program shape

See [`examples/minimal.bfl`](../examples/minimal.bfl) (living showcase).

```bfl
fun add1(uint8 x) -> uint8
    x + 1
end

fun bump(mut uint8[3] xs) -> void
    xs[0] = xs[0] + 1;
end

fun main() -> uint8
    mut uint8[3] digits = [1, 2, 3];
    mut uint8 acc = 0;
    bump(digits);
    for mut uint8 k = 0; k < 3; k = k + 1
        if k == 0
            continue;
        end
        acc = acc + digits[k];
        if k == 1
            break;
        end
    end
    acc = acc - 1;
    acc = add1(acc);
    acc = (acc * 4) / 2;
    print acc + '0';
    print '\n';
    acc
end
```

Compiles to Brainfuck that leaves the function result in tape cell 0. `print` writes one byte (BF `.`). Char literals are uint8 values. Fixed `uint8[N]` arrays are contiguous tape cells. Acyclic helpers are inlined; recursive functions use a bounded call stack (see [`ir.md`](ir.md)).

### Grammar (implemented)

```text
Program     := Function+
Function    := "fun" Ident "(" [ Param { "," Param } ] ")" "->" Type Statement* [ Expression ] "end" [ ";" ]
Param       := [ "mut" ] Type Ident
Type        := "uint8" [ "[" Uint8Literal "]" ] | "void" | "bool"
Statement   := Declaration | Assignment | If | While | For | Print | Read | Break | Continue | CallStmt
Declaration := [ "mut" ] Type Ident "=" Expression ";"
Assignment  := Ident [ "[" Expression "]" ] "=" Expression ";"
CallStmt    := Ident "(" [ Expression { "," Expression } ] ")" ";"
If          := "if" Condition Statement* [ "else" Statement* ] "end"
While       := "while" Condition Statement* "end"
For         := "for" Declaration Condition ";" AssignmentNoSemi Statement* "end"
Print       := "print" Expression ";"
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
```

- Entry for codegen must be `main() -> uint8` with no parameters.
- Locals: `uint8` or `bool` (immutable by default; `mut` to assign). `for` init is scalar `uint8` only.
- Arrays: `uint8[N]` only (`N` ≥ 1). Init with `[…]` of length `N`. Index with `a[i]`; assign `a[i] = …` requires `mut`.
- Index expressions are uint8. Constant index ≥ `N` is a compile error. Variable index requires `N` ≤ 256. Runtime OOB is undefined (BF wrap).
- Char literals are uint8 byte values (no separate `char` type yet).
- Escapes: `\n` `\t` `\r` `\\` `\'` `\0`.
- Arithmetic: `+`, `-`, `*`, `/`, `%`, unary `-` (uint8 wrap). At most one binary operator per expression; nest with `(…)`.
- Bitwise: `&`, `|`, `^`, unary `~` on uint8 (wrapping byte ops). `~` is ones' complement. Same single-operator / parentheses rule as arithmetic for binaries.
- Shifts: `<<`, `>>` on uint8 (logical). Count ≥ 8 yields 0. Same single-operator / parentheses rule.
- Literal divisor `0` in `/` or `%` is a compile error. Runtime divisor `0` is undefined.
- `and` / `or` are short-circuit, conditions only. At most one `and`/`or` per condition; nest with `(…)`.
- `not` inverts a bool condition atom (true↔false / 0↔1). Conditions only; binds tighter than `and`/`or` (`not a and b` → `(not a) and b`). Nest with `(…)`.
- `print` emits one stdout byte from the expression value (BF `.`).
- `read` stores one stdin byte into an existing `mut uint8` (BF `,`; EOF → 0).
- Multiple functions allowed. Array params are shared (`mut uint8[N]` to write elements). Acyclic calls are inlined; recursive functions use the call stack (array params not allowed on recursive functions). Scalar args are copied into the callee frame. Bind a recursive call to a local before using it in a larger expression.
- Void helpers omit a trailing result expression; void calls are statements only (`foo();`).
- Ordering compares require uint8 operands. Bool conditions use a bool primary, comparison, `not`, or `and`/`or`.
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

Compiler IR (AST → tape ops): see [`ir.md`](ir.md).

### Not yet

index width for `N` > 256 ergonomics, structs, modules, string literals, `char` type keyword.
