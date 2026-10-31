# IR lowering

Pipeline:

```text
source → lexer → AST → lower_to_ir → IrModule → Brainfuck codegen → .bf
```

**Lowering** turns the AST into a flat list of absolute tape-cell ops. There is
one mutable context per compile (`LoweringContext` in `include/bflang/ir/lowering.hpp`):
shared tape layout, locals, and instruction stream. Methods live in several
`.cpp` files (`ir_emit`, `ir_expression`, `ir_statement`, `ir_call`, `ir_plan`,
`ir_frame`, `ir_dispatch`, entry in `ir.cpp`) but remain one type—because they
all need the same scratches and `emit`.

## Tape layout

```text
[0: main result]
[main locals…]
[active frame window — stride cells]
[depth | fn_id | return_value]
[saved frames — max_call_depth × stride]
[scratch pool: copy_temp | work0–2 | arith_* | flags | arg_park…]
```

| Cell | Role |
|------|------|
| `result_cell` (0) | `main`'s return value |
| locals | `uint8` / `bool` / array storage for `main` |
| active frame | scalar params/locals for the current stack callee (slot 0 = continuation id); also used when inlining acyclic helpers |
| `depth_cell` | number of saved caller frames |
| `fn_id_cell` | dispatch selector (`0` = leave dispatch) |
| `return_cell` | parked non-void call result |
| stack | saved active frames (`kMaxCallDepth` deep) |
| `copy_temp` | temporary for CopyCell/AddCell expanders only |
| `work0`…`work2` | general expression temps |
| `arith_counter` / `arith_operand` | mul/div working cells; bitwise left/right copies |
| `division_latch` | outer latch for div/mod; bitwise weight `1 << bit` |
| `bit_acc` | bitwise `&` `|` `^` accumulator |
| `condition_cell` | if/while/for condition (0/1) |
| `secondary_arm` | else arm, short-circuit arm, compare internals |
| `zero_probe` | disposable copy for zero-tests |
| `break_flag` | set by `break;` |
| `continue_flag` | set by `continue;` |
| `statement_gate` | skips remaining loop-body stmts after break/continue |
| `index_flag` | match flag for variable array indexing |
| `dispatch_flag` | dispatch loop latch / parked continuation |
| `arg_park_base` | scalar args while saving the active frame |

Cell 0 is reserved so CopyCell/AddCell (which use `copy_temp`) never alias the
result when the scratch pool would otherwise start at 0.

## Calls

- **Acyclic** helpers are still **inlined** into the caller (including array params).
- Functions on a **call-graph cycle** use a bounded **stack + `fn_id` dispatch**:
  each recursive function is lowered once into dispatch blocks; call sites save
  the active frame, bump `depth`, set the continuation id and `fn_id`, then the
  outer dispatch loop resumes. `kMaxCallDepth` is 32.
- Inside recursive bodies, `if` / `while` / `for` branch by allocating more
  dispatch blocks (not by wrapping arms in BF loops) so a recursive call does
  not split across a `[` / `]`.
- Recursive call **results** must be bound to a local (`mut uint8 t = fact(n - 1);`)
  before use in a larger expression. Recursive functions cannot take array params.

## Control flow → Brainfuck loops

Brainfuck has no `if`—only `while (cell) { … }` on the current cell.

- **`if`** (non-recursive code): evaluate condition into `condition_cell`; run
  then-body while it is nonzero (clearing it to exit); `secondary_arm` remembers
  whether to run else.
- **`while` / `for`**: same idea on `condition_cell`; `break_flag` forces the
  condition clear on the next recheck. `continue_flag` skips the rest of the
  body (`statement_gate`) then still runs the for-step (if any) and re-evals
  the condition without exiting.
- **`and` / `or`**: short-circuit by gating the right-hand eval on
  `secondary_arm` after testing the left-hand value.

## Debugging

```cpp
auto module = lower_to_ir(*ast, diagnostics);
std::cout << format_ir_module(*module);
```

Prints one op per line (`GoToCell 3`, `AddImmediate 5`, `CopyCell 2 -> 4`, …).
Use this before staring at generated Brainfuck.
