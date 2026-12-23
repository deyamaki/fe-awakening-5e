---
doc_type: component
pillar: core
status: active
updated: 2026-12-19
source_paths:
  - Makefile
  - hooks.json
  - scripts/extract_rom.py
  - scripts/make_elf.py
  - scripts/build_mod.py
  - scripts/run_mod.sh
  - scripts/map_codebase.py
  - scripts/scan_awakening_systems.py
  - scripts/extract_rtti_vtables.py
entrypoints:
  - scripts/build_mod.py
  - Makefile
tags:
  - component
  - toolchain
  - build
---

# Toolchain & Build Pipeline

## Contained Local Tools (`tools/` & `.venv/`)

All reverse-engineering and build tools are strictly isolated inside `<repo-root>/` (zero global installs, zero `~/.config` pollution):

- `tools/ghidra_12.2_PUBLIC/` — Ghidra 12.2 (with `XDG_CONFIG_HOME` & `XDG_CACHE_HOME` redirected to `work/xdg_*`)
- `tools/jdk25/` — OpenJDK 25 LTS for Ghidra
- `.venv/` — Python 3.14 virtualenv with `capstone`
- `backup/00040000000A0500.so.orig` — Untouched backup of vanilla recompiled library

## Zero-Mutation TU-Override Linker (`scripts/build_mod.py`)

- Reads `hooks.json` and scans `~/.cache/3dsrecomp/00040000000A0500/code*.c` (read-only).
- Copies only TUs defining hooked symbols into `work/build/patched/`, renaming `void <sym>(Context *ctx) {` to `void __orig_<sym>(Context *ctx) {`.
- SHA-256 caches patched `.o` files so editing `src/**/*.c` takes **~2 seconds** to rebuild `out/fe_awakening_5e.so` (83.27 MiB).
- Verified with `make smoke`: loads cleanly under `zakuro --recompiled out/fe_awakening_5e.so`, runs 30 frames in 69.47 ms with `0.00%` interpreter fallback.
