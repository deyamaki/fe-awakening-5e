---
doc_type: runbook
pillar: core
status: active
updated: 2026-12-19
source_paths:
  - fe5e
  - Makefile
  - scripts/
tags:
  - runbook
  - workflow
---

# Developer Runbook

All tools (`ghidra_12.2_PUBLIC`, `jdk25`, `.venv`), `zakuro` config (`work/zakuro_config`), dev saves (`work/dev_data`), and JSONL telemetry logs (`work/logs/`) are strictly contained inside `<repo-root>/`.

## Quick Commands (`./fe5e`)

```bash
cd <repo-root>

# Launch unified 1-Screen Flat Creative Sandbox + High-Res GTK 4.0 Creative Mode & Character Creator (recommended!)
./fe5e playground
./fe5e playground --map sandbox   # default: CID_000 (92 units across P/E/A, flat plain, SFX only)
./fe5e playground --map arena     # or: premonition, prologue, ch1, ch2, arena, or 0..54

# Open the High-Res GTK 4.0 Creative Mode & Character Creator without auto-launching zakuro
./fe5e studio

# Skip intro/title -> open Intelligent Systems' built-in Developer Debug Title Menu
./fe5e devmenu

# Launch interactive terminal Dev Launcher & Live Debug Menu
./fe5e

# One-command normal play: auto-builds + windowed + Switch A/B swap + live combat trace
./fe5e play

# One-screen 16:9 PC layout preview (ZR peeks bottom screen)
./fe5e play --pc

# Open Live Debug Control Panel in a second terminal while the game is running
./fe5e debug

# Stream & filter structured JSONL combat/RNG trace in a second terminal
./fe5e trace
./fe5e trace COMBAT
./fe5e trace RNG

# Fast end-to-end verification (unit tests + build + 30-frame headless zakuro + JSONL check)
./fe5e smoke
```

## Reverse Engineering Commands

```bash
# Open interactive Ghidra GUI (contained XDG config/cache inside work/)
./fe5e ghidra

# Headless decompile specific ARM32 addresses to a C file
scripts/decompile.sh work/decomp/out.c 0x002681E0 0x002B4CF0

# Re-run static indexers (function->TU map, strings/xrefs, RTTI/vtables)
make index
.venv/bin/python scripts/scan_awakening_systems.py
.venv/bin/python scripts/extract_rtti_vtables.py
```

## Adding a New Function Hook

1. Identify target `f_XXXXXXXX` in Ghidra (`work/ghidra_proj/fe_awakening`) and verify its `codeNNN.c` TU in `work/recomp_function_index.json`.
2. Add an entry to `hooks.json` with `"symbol": "f_XXXXXXXX"`.
3. Implement `void f_XXXXXXXX(Context *ctx)` in `src/hooks/<subsystem>_hooks.c`:
   - Check `bool is_entry = (ctx->r[15] == 0x00XXXXXXu);` before reading arguments (guards against mid-function budget/SVC resumes).
   - Check `if (is_entry && ctx->exit == EXIT_NONE)` before inspecting return value `ctx->r[0]`.
   - Use `safe_read8`/`safe_read32` checking `ctx->read_pages` so debug tracing can never fault.
4. Run `./fe5e smoke` to verify compilation, linking, and runtime execution.
5. Document the verified address, struct offsets, and behavior in `vault/06-Code-Map/`.
