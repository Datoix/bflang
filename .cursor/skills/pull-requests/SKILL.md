---
name: pull-requests
description: >-
  Draft minimal GitHub PR titles and bodies. Use when suggesting a PR
  message, writing a PR description, or creating a PR with gh pr create.
---

# Pull requests

Write what the diff cannot: why now, and any real risk. Skip restatement.

## Format

Title: `type(scope): summary` (same as `bflang-cpp` commit messages)

Body: 1–3 sentences, no headings.

```
feat(soc): integrate Brainfuck SoC on Tang Nano 9K

Replace blink with the BF SoC; prints A once over UART.
User button re-arms POR to restart without reprogramming.
```

## Rules

- Do not narrate the diff or restate obvious repo facts
- No Summary/Changes/Test plan headings, checkboxes, or squash/merge notes
- Verification only if asked or non-obvious — one line, not a checklist
- Prefer `feat/…` for feature branches; `merge/…` when combining several features for one PR
- Do not push or open the PR until the user asks; draft the message in chat first
- If called sloppy: shorten; do not add structure
