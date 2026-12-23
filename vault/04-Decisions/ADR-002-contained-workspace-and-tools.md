---
doc_type: decision
pillar: core
status: accepted
updated: 2026-12-19
tags:
  - adr
  - toolchain
---

# ADR-002: Strictly Contained Workspace & Tools

## Context

Reverse-engineering tools (Ghidra, JDK, Python packages) and extracted 3DS ROM assets can quickly bloat system directories (`~/.config`, `~/.cache`, `/usr/local`) and pollute global Python environments.

## Decision

Keep all tools (`tools/ghidra_12.2_PUBLIC`, `tools/jdk25`, `.venv/`), extracted assets (`extracted/`), Ghidra projects and XDG state (`work/ghidra_proj`, `work/xdg_config`, `work/xdg_cache`), and outputs (`out/`) strictly inside `<repo-root>/`, with all large/generated directories excluded in `.gitignore`.

## Consequences

- **Positive:** Deleting or moving one folder cleans up everything; zero host config pollution; git repository stays lightweight and cleanly tracks code, scripts, and Obsidian documentation.
- **Negative:** Requires running tools via `Makefile` / `scripts/` wrappers rather than bare global commands.
