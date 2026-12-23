---
doc_type: decision
pillar: core
status: accepted
updated: 2026-12-19
tags:
  - adr
  - architecture
  - hooks
---

# ADR-001: Hook `3dsrecomp` C Translation Units Over `.ips` ARM Assembly

## Context

Traditional 3DS modding uses `.ips` binary patches and ARM32 assembly code caves (`code.bin` injection). For a total conversion spanning 5e combat rules, one-screen UI, free movement, and individual initiative turn order, raw ARM assembly caves are brittle, hard to maintain, and severely size-constrained.

## Decision

We build a native x86-64 shared library (`out/fe_awakening_5e.so`) by linking modular C code (`src/**/*.c`) against the cached `3dsrecomp` object files in `~/.cache/3dsrecomp/00040000000A0500` using a zero-mutation TU-override builder (`scripts/build_mod.py`) and launching via `zakuro --recompiled out/fe_awakening_5e.so`.

## Consequences

- **Positive:** Unlimited C code complexity, standard tooling (`gcc`, unit tests, structured logging, host IPC for external overlays), 100% interception of intra-TU + cross-TU + indirect calls, ~2s incremental rebuilds, vanilla `.so` untouched.
- **Negative:** Mod targets the PC `zakuro` + `3dsrecomp` build rather than original 3DS hardware (which aligns directly with the goal of turning Awakening into a proper PC game).
