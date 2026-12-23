---
doc_type: architecture
pillar: core
status: active
updated: 2026-12-19
source_paths:
  - include/
  - src/
  - hooks.json
  - scripts/build_mod.py
tags:
  - architecture
  - 3dsrecomp
  - zakuro
---

# System Architecture

## High-Level Pipeline

```mermaid
flowchart LR
    ROM["Decrypted 3DS ROM<br/>CTR-P-AFEE"] --> EXT["scripts/extract_rom.py"]
    EXT --> CODE["extracted/exefs/code.bin<br/>+ exheader.bin"]
    EXT --> ROMFS["extracted/romfs/<br/>7,368 files"]
    CODE --> ELF["scripts/make_elf.py<br/>+ 18,190 recomp symbols"]
    ELF --> GHIDRA["Contained Ghidra 12.2<br/>work/ghidra_proj/"]

    CACHE["~/.cache/3dsrecomp/00040000000A0500<br/>(read-only, 163 .o files)"] --> BUILD["scripts/build_mod.py"]
    HOOKS["hooks.json + src/**/*.c"] --> BUILD
    BUILD --> SO["out/fe_awakening_5e.so<br/>(83.27 MiB)"]
    SO --> ZAK["zakuro --recompiled"]
    ROM --> ZAK
```

## Target Binary Memory Layout (`quartz` / `00040000000A0500`)

Verified from `extracted/exheader.bin` (`work/rom_manifest.json`):

| Section | Virtual Address | Allocated Size | Actual Size | Purpose |
| :--- | :--- | :--- | :--- | :--- |
| `.text` | `0x00100000` | `0x35A000` (858 pages) | `0x359B88` | ARM32 + Thumb executable code (18,190 recompiled functions across `code000.c`–`code161.c`) |
| `.rodata` | `0x0045A000` | `0x05C000` (92 pages) | `0x05BA88` | Read-only constants, ASCII strings, **1,063 C++ RTTI typeinfos & 969 vtables** |
| `.data` | `0x004B6000` | `0x032000` (50 pages) | `0x0314E8` | Initialized globals, Proc tables |
| `.bss` | `0x004E8000` | `0x03BD24` | `0x03BD24` | Uninitialized globals (game singletons, RNG banks, active Proc pointers) |

## Hook Injection Architecture (Zero-Mutation TU Override)

Because `3dsrecomp` compiles `code000.o`–`code161.o` with `-fvisibility=hidden`, intra-TU calls inside the same `codeNNN.o` are bound at compile time and bypass `ld --wrap`. To guarantee **100% call interception** (intra-TU, cross-TU, and indirect calls through `entries.o`):

1. All hooked symbols are declared in `hooks.json`.
2. `scripts/build_mod.py` locates the defining `codeNNN.c` in `~/.cache/3dsrecomp/00040000000A0500` (never modifying the cache).
3. It copies only the affected `codeNNN.c` into `work/build/patched/`, renames `void f_XXXXXXXX(Context *ctx) {` to `void __orig_f_XXXXXXXX(Context *ctx) {` while leaving **all call sites** pointing to `f_XXXXXXXX`, and caches the compiled `.o` by SHA-256.
4. Our hook file in `src/hooks/` defines `void f_XXXXXXXX(Context *ctx)`, which can inspect/mutate guest registers (`ctx->r[0..15]`) and guest RAM (`mem_read*`/`mem_write*` via `recomp.h`), run pure C 5e logic, and optionally delegate to `__orig_f_XXXXXXXX(ctx)`.
5. `build_mod.py` links all unmodified cached `.o` files + patched `.o` files + `src/**/*.o` into `out/fe_awakening_5e.so`.

## Modular C Subsystem Boundaries

To support future total-conversion pillars without tangling code:

- `include/fe5e_config.h` — Master feature flags for all 4 pillars and core balance constants.
- `include/fe5e_types.h` — Shared structs (`Fe5eUnitSnapshot`, `Fe5eAttackResult`, `Fe5eMoveState`, `Fe5eInitiativeEntry`).
- `src/rules5e/` — **Pure C 5e rules engine** with zero dependency on `recomp.h` or `Context*`, enabling instant native unit testing (`make test`).
- `src/core/` — Runtime lifecycle (`fe5e_init`) and structured subsystem logging (`fe5e_log`).
- `src/hooks/` — Thin adapter functions translating between guest ARM32 ABI/RAM and our clean C modules.
- `src/ui/`, `src/movement/`, `src/turn_order/` — Dedicated modules for Pillars 2, 3, and 4.

## Related Notes

- [[02-Components/toolchain-and-build]]
- [[04-Decisions/ADR-001-recomp-c-hooks-over-ips]]
- [[04-Decisions/ADR-003-pure-c-5e-rules-separation]]
