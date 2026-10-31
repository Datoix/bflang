---
name: bflang-cpp
description: >-
  Always-on coding and git conventions for the bflang C++20 project (language →
  Brainfuck compiler and interpreter). Apply on every change in this repository:
  source, headers, CMake, tests, docs, examples, commits, style, structure, or
  comments. Single source of truth (no separate .cursor/rules).
---

# bflang C++ conventions

Apply these conventions on every change in this repository. This skill replaces
project `.cursor/rules`; do not reintroduce a parallel alwaysApply rule file.

## Language and quality

- Use **modern C++20** only (`std::string_view`, `std::span`, `[[nodiscard]]`,
  `constexpr`, `enum class`, ranges where clear). No C-style APIs for new code.
- Prefer clarity and teachability over micro-optimizations.
- Prefer **small functions with one clear job (SRP)**. If a function grows past
  short orchestration, extract helpers (e.g. bitwise:
  `take_lowest_bit_and_halve` / `combine_bitwise_bits` / thin `eval_*`). Do not
  ship new mega-functions.
- Prefer the **`struct` keyword** for user-defined types (aesthetics). Use
  `private:` when encapsulation is needed; do not introduce new `class`
  types unless required by an external API.
- Keep headers under `include/bflang/`, implementations under `src/`, tools under
  `src/tools/`, tests under `tests/`.

## Naming

Prefer names that **read well when spoken**. Established jargon is fine:
`IR`, `AST`, `BF`, `Kw…`, `LParen` / `RParen`. Expand cryptic truncations that
do not stand alone in conversation — e.g. `Op` → `Instruction`, `Stmt` →
`Statement`, `Expr` → `Expression`, `Imm` → `Immediate`, `a`/`b` →
`source_cell` / `destination_cell`. Do **not** expand every short form; if you
would say “IR module” or “keyword fun”, `IrModule` / `KwFun` is enough.

## Comments

- Comment every **important** piece: module role, types, enums, non-obvious
  members, parameters, and invariants.
- Be **extensive where it teaches** (pipeline role, ownership, lifetime,
  failure modes) — never pad with empty words or restate the identifier.
- Skip comments that only echo the code (`// increment i`, `// return result`).

## Formatting

- Indent with **4 spaces** everywhere (C++, CMake, config). No tabs.
- Follow `.editorconfig` and `.vscode/settings.json` (`editor.tabSize: 4`).

## Testing

- Tests are **required** for new behavior: happy path and important error paths.
- Unit / integration tests use **Catch2** only (`Catch2::Catch2WithMain`).
- Prefer focused `TEST_CASE` names; keep smoke tests under `tests/smoke/`.
- Frontend tests live under `tests/frontend/`; BF runtime under `tests/bf/`.

## Commit messages

**Confirm before committing.** Never run `git commit` until the user has
explicitly approved the proposed split and subject lines in this chat. When
asked to commit, show the planned commit(s) (files + messages) and wait for
confirmation; do not commit “while you’re at it.”

Use [Conventional Commits](https://www.conventionalcommits.org/)-style subjects:

```text
type(scope): short summary
```

- **type** (required): `feat`, `fix`, `docs`, `test`, `refactor`, `perf`, `build`,
  `ci`, `chore`, `style`
- **scope** (required for this repo): short area, e.g. `bf`, `frontend`, `ir`,
  `codegen`, `cmake`, `skills`, `cursor`
- **summary**: imperative, lowercase, no trailing period; state **what was added/changed**
  only — minimal, concrete. Same spoken-clarity rule as **Naming**: no cryptic
  truncations (`paren` → `parentheses`, `ops` only when unambiguous, etc.).

**No slop.** Do not write essay bodies, marketing tone, or meta labels such as
`Phase 1`, `MVP`, `for now`, `smallest program`, `so that…`, or filler why-stories.
Prefer a single subject line. Body only if needed to list concrete files/APIs.

**Split when it matters.** On “commit”, use a few commits if the diff mixes concerns —
especially **feat/fix/test code** vs **docs(skills)/docs(syntax)**. Do not put
skill or syntax-doc-only edits inside a `feat` commit. Do not over-split (avoid a
commit per file); 2–3 logical commits is usually enough.

Examples:

```text
feat(bf): add bytecode Brainfuck interpreter
fix(bf): reject pointer move past left edge
test(bf): cover Hello World and EOF input
docs(skills): add commit message conventions
feat(frontend): add lexer and parser for fun main
build(cmake): fetch Catch2 v3.5.4
chore(gitignore): ignore FetchContent _deps
```

Do not use free-form subjects like `update stuff` or `Init`. Subject ≤ ~72 chars.

## Pull requests

Draft titles/bodies with [`pull-requests`](../pull-requests/SKILL.md). Prefer
`feat/…` for single features and `merge/…` when combining several. Do not push
or `gh pr create` until the user asks.

## Build targets

- Library: `bflang`
- Compiler CLI: `bflangc`
- Brainfuck runner CLI: `bflangbf`
- Tests: `bflang_tests`

## Pipeline reminder

```text
source (.bfl) → lexer → parser/AST → IR → Brainfuck codegen → .bf
                                              ↓
                                    bflangbf interpreter
```

Language surface currently implemented: see [`docs/syntax.md`](../../../docs/syntax.md).
Do not invent syntax beyond that doc unless the user asks.

**Living example.** [`examples/minimal.bfl`](../../../examples/minimal.bfl) must demonstrate
every feature the compiler currently accepts. Grow it with each language slice; keep
[`docs/syntax.md`](../../../docs/syntax.md) in sync.
