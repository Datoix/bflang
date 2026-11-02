# O(1)-code array indexing (design note)

Status: **design validated in raw Brainfuck; not yet implemented.**

## Problem

Each dynamic `a[i]` access is lowered as N unrolled blocks, one per array
cell (`eval_index` / `store_index`), because Brainfuck cannot jump to a
computed address. Cost is ~700 B × N *per access site*: an interpreter with
`prog[128]` and 17 access sites compiles to 854 KB.

Measured: N=4 → 3,069 B, N=8 → 5,543, N=16 → 10,578, N=32 → 22,739, N=128 →
117,698 per access site (after the countdown rework).

## Layout

Three cells per element, plus a permanent zero wall before the array:

```
cell 0        : wall (always 0), a fixed address
D_k = 2 + 3k  : data
C_k = 3 + 3k  : countdown, then breadcrumb (0 when idle)
X_k = 4 + 3k  : carry (value in transit, 0 when idle)
```

## The three fragments (verified)

Seed `C_0 = i`, then walk out — the count shrinks by one per element, so it
dies exactly on element i, leaving 1s behind:

```
[-[- >>>+ <<<] + >>>]
```

Copy `D_i` into `X_i` without destroying `D_i` (`C_i` is free and adjacent):

```
<[- >+ >+ < <] >[- <+ >] >
```

Walk home — the breadcrumb loop's test cell is the next breadcrumb, so no
counter is needed; it stops on the wall and clears the lanes:

```
<<<< [- >>>> [- <<<+ >>>] <<<<<<<]
```

## Spike results (hand-written BF, `bflangbf`)

Array of 4 elements valued 1..4, index i:

| i | loaded | breadcrumb sum | D_3 | total ops |
|---|---|---|---|---|
| 0 | 1 | 0 | 4 | 322 |
| 1 | 2 | 0 | 4 | 323 |
| 2 | 3 | 0 | 4 | 324 |
| 3 | 4 | 0 | 4 | 325 |

Terminates at both ends, lanes clean, data intact. The three fragments are
**~63 opcodes per access site, independent of N**.

## Implementation plan

1. **IR**: pointer-relative instructions (`RelMove`, `RelAdjust`, `RelClear`,
   `RelLoopOpen/Close`) plus `WalkBegin` / `WalkEnd`. `WalkEnd` re-establishes
   a statically known pointer position; the Brainfuck writer emits plain
   `> < + - [ ]`.
2. **Layout**: arrays become 3N cells (data, countdown, carry), lanes zeroed at
   declaration, frame sizing and the two local planners updated, array
   parameters keep the same stride so aliasing is unchanged.
3. **Access**: `eval_index` / `store_index` emit the walk; a constant index
   becomes `base + 3k` with no walk; a permanent stop flag after the last
   element preserves the out-of-bounds contract (read 0, store dropped).
4. **Tests/docs**: existing array tests unchanged; add `i = 0`, last element,
   N = 1, N = 300 (wide index), stores, array params; tighten
   `tests/codegen/size_tests.cpp` from N-proportional to flat; rewrite the
   array section of `ir.md`.

Expected: the Brainfuck interpreter in `examples/demo/bf_interp.bfl` drops from
854 KB to a few KB, which is what makes it fit a 16384-opcode device.
