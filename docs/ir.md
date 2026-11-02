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
| `u16_loop_gate` | latch for the `uint16` mul/div repeat loops (re-armed inside the body) |
| `u16_scratch_lo` / `_hi` | disposable pair copy (div comparison) |
| `u16_work_a_lo` / `_hi` | multiplicand, or divisor snapshot for div |
| `u16_work_b_lo` / `_hi` | mul countdown, or div remainder |
| `print_digits_base` … `+ 4` | the five decimal digits of a `uint16` print, 10000s place first |
| `print_started` | set once a significant digit has been emitted |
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

## `uint16` arithmetic

Add/subtract work per byte and recover carry/borrow by comparing the byte before
and after (bflang byte arithmetic wraps at 256). Multiply and divide are *value*
loops, not bit loops, so they cost runtime rather than code size:

- **multiply** — `dest = 0`, then repeat the right operand's times: `dest += left`.
- **divide** — move the dividend into `u16_work_b`, zero the quotient, then while
  `u16_work_b >= divisor`: `u16_work_b -= divisor`, `dest += 1`.

A repeat loop needs a latch it can re-arm inside its own body, which a plain
`LoopOpen`/`LoopClose` on the loop cell cannot do — hence `u16_loop_gate`: the
body clears it, does the work, then recomputes it from the counter. Both operands
are snapshotted into `u16_work_a`/`u16_work_b` before the loop so that a
destination which aliases an operand (nesting can produce `dest == source`) still
works. A zero divisor is caught when literal, and otherwise leaves the latch
clear: quotient 0, remainder unchanged, rather than an endless loop.

Cost is O(value) per operation, so a mul by 65535 is 65535 pair adds at runtime.
When both operands are literals the whole expression folds to a `SetImmediate`
pair, which is the only reason a `65535 * 2` in a source file is usable.

## Printing a `uint16`

A pair has no single byte to hand to output, so `print x;` on a `uint16` writes
decimal text. Digits are counted one place at a time — how many 10000s fit, then
1000s, and so on into `print_digits_base` — which is at most 9 pair subtractions
per digit, so ~24 for the whole value.

Extracting digits by dividing by ten and reversing would be the obvious route,
and it is what this started as, but the top digit alone costs `value / 10` loop
iterations of a body that is already thousands of BF ops: printing 65535 took
over 7,000 iterations and ran for seconds. Per-place counting keeps it instant.

Emission walks the digits most significant first and suppresses leading zeros
until `print_started` latches; a value of zero never latches, so it falls through
to a final literal `0`. The value being printed is copied into `u16_left` first,
so `print x;` leaves `x` intact.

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
