# IR lowering

Pipeline:

```text
source → lexer → AST → lower_to_ir → IrModule → Brainfuck codegen → .bf
```

**Lowering** turns the AST into a flat list of absolute tape-cell ops. One
mutable context per compile (`LoweringContext` in `include/bflang/ir/lowering.hpp`)
holds the variable table and the AST → IR logic, and drives the narrower types
described below. Expression and statement lowering live in `ir_expression` /
`ir_statement`, call binding in `ir_call`, layout planning in `ir_plan`, the
stack-call body walker in `ir_dispatch`, frame save/restore in `ir_frame`, and
the entry point in `ir.cpp`.

## Who owns what

| Type | Header | Responsibility |
|------|--------|----------------|
| `Emitter` | `ir/emitter.hpp` | The instruction stream — the only place tape ops are appended, and whether they land in the module or in the dispatch block being built. |
| `Frames` | `ir/frames.hpp` | Where the next frame starts (`frame_ptr`, `arg_park_cursor`) and which dispatch blocks exist. |
| `Scratch` | `ir/scratch.hpp` | Named compiler temporaries, assigned by one counter. |
| `TapeLayout` | `ir/tape_layout.hpp` | Where each region starts. |
| `LoweringContext` | `ir/lowering.hpp` | AST → IR proper: variables, expressions, statements, call binding. Frame *save/restore* stays here because it composes `is_zero_into` rather than bookkeeping frame positions. |

Keeping these separate is what stops a feature from reaching into unrelated
cells: a temporary has to be named in `Scratch`, and an instruction has to go
through `Emitter`.

## Tape layout

```text
[0: main result]
[main locals…]
[active frame window — stride cells]
[depth | fn_id | return_value]
[saved frames — max_call_depth × stride]
[scratch pool — Scratch, assigned upward from here]
```

`TapeLayout`:

| Cell | Role |
|------|------|
| `result_cell` (0) | `main`'s return value |
| locals | `uint8` / `bool` / array storage for `main` |
| active frame | scalar params/locals for the current stack callee (slot 0 = continuation id); also used when inlining acyclic helpers. A `uint16` takes two cells (`lo`, `hi`) |
| `depth_cell` | number of saved caller frames |
| `fn_id_cell` | dispatch selector (`0` = leave dispatch) |
| `return_cell` | parked non-void call result; `+ 1` is the high byte of a `uint16` |
| stack | saved active frames (`kMaxCallDepth` deep) |

`Scratch` — one cell each, contiguous from the pool base:

| Cell | Role |
|------|------|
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
| `u16_left_lo` / `u16_left_hi` | left operand of a `uint16` operation |
| `u16_right_lo` / `u16_right_hi` | right operand, and the widening temp |
| `u16_flag_a` / `_b` / `_c` | carry, borrow, and comparison flags |
| `index_value` | byte parked across a `name[i] = value` scan |
| `index_lo` / `index_hi` | 16-bit index countdown for the wide array scan |
| `arg_park_base` | base for scalar argument parking (`Frames::arg_park_cursor` offsets from it) |

Cell 0 is reserved so CopyCell/AddCell (which use `copy_temp`) never alias the
result when the scratch pool would otherwise start at 0.

## Array indexing

Two scans, chosen per access:

- **byte index over ≤ 256 cells** — the offset counts up through `work1`/`work2`
  and `dest` is written when the offset matches. Cheap, and what every existing
  program uses.
- **wider array or `uint16` index** — the index is copied into `index_lo`/
  `index_hi` and counted *down* across the array; the countdown hits zero at the
  requested offset. Correct for any `N`, but costs O(`N`) instructions per
  access, so a 300-cell buffer is ~1.9 MB of Brainfuck per store+load pair.

Nested indices are rejected: both scans own the index scratch cells.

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
