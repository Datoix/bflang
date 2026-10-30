---
name: pull-requests
description: >-
  Draft minimal GitHub PR titles and bodies for bflang. Use when suggesting a
  PR message, writing a PR description, or creating a PR with gh pr create.
---

# Pull requests

Write what the diff cannot: why now, and any real risk. Skip restatement.

## Format

Title: `type(scope): summary` — same conventions as commit subjects in
[`bflang-cpp`](../bflang-cpp/SKILL.md) (spoken clarity, required scope).

Body: 1–3 sentences, no headings.

```
feat(lang): add not, continue, and bitwise and/or/xor

Ship the three backlog operators/control forms so conditions and loops match
docs/syntax Not yet. Runtime divisor-zero and OOB index stay undefined.
```

## Rules

- Do not narrate the diff or restate obvious repo facts
- No Summary/Changes/Test plan headings, checkboxes, or squash/merge notes
- Verification only if asked or non-obvious — one line, not a checklist
- Prefer branch names `feat/…` (not `feature/…`)
- Do not push or open the PR until the user asks; draft the message in chat first
- If called sloppy: shorten; do not add structure
