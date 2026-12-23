---
doc_type: decision
pillar: pillar-1-combat-5e
status: accepted
updated: 2026-12-19
tags:
  - adr
  - 5e-rules
  - testing
---

# ADR-003: Decouple Pure 5e Rules Engine From Emulator Hooks

## Context

Modifying lifted `3dsrecomp` C code directly inside `code*.c` mixes game-logic tuning with low-level ARM register/memory manipulation (`Context *ctx`, `mem_read32`), making rules hard to read, test, or evolve alongside future pillars.

## Decision

All 5e mechanics (`src/rules5e/`) are written as pure, self-contained C operating on typed structs (`Fe5eUnitSnapshot`, `Fe5eAttackResult`, `Fe5eDice`) with native unit tests (`tests/test_rules5e.c`). Hook files (`src/hooks/`) act solely as thin adapters reading guest structs from RAM, calling `src/rules5e/`, and writing results back to guest registers/RAM.

## Consequences

- **Positive:** Instant sub-second unit testing and statistical balance validation via `make test`; clean separation as Pillars 2–4 plug into the same `Fe5eUnitSnapshot` and combat event stream.
- **Negative:** Requires maintaining clean guest-memory reader helpers in `src/hooks/` as struct layouts are mapped.
