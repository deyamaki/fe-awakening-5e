---
doc_type: component
pillar: core
status: active
updated: 2026-12-19
source_paths:
  - include/fe5e_hooks.h
  - src/core/fe5e_init.c
  - src/hooks/fe5e_boot_hook.c
  - src/ui/fe5e_onescreen.c
  - src/movement/fe5e_free_move.c
  - src/turn_order/fe5e_initiative.c
entrypoints:
  - f_00100000
  - fe5e_init
  - fe5e_log
tags:
  - component
  - hooks
  - runtime
---

# Hook Runtime & Pillar Lifecycle

- `src/hooks/fe5e_boot_hook.c` hooks `f_00100000` (CRT0 entry) via `hooks.json`, invokes `fe5e_init()`, and delegates to `__orig_f_00100000(ctx)`.
- `src/core/fe5e_init.c` initializes all active pillars controlled by feature flags in `include/fe5e_config.h` and provides `fe5e_log(subsystem, fmt, ...)`.
- Future pillar stubs (`src/ui/`, `src/movement/`, `src/turn_order/`) are wired into `fe5e_init()` so each subsystem can be developed, toggled, and tested independently.

## Active Hooks (`hooks.json`)

| Symbol | TU | Handler Source | Purpose |
| :--- | :--- | :--- | :--- |
| `f_00100000` | `code000.c` | `src/hooks/fe5e_boot_hook.c` | Runtime initialization, structured logger & debug config startup |
| `f_002B4CF0` | `code081.c` | `src/hooks/fe5e_combat_trace_hooks.c` | `BattleCalc::GetHit` — vanilla Hit/Avoid + Shadow 5e Attack Bonus vs AC |
| `f_002B4DA4` | `code081.c` | `src/hooks/fe5e_combat_trace_hooks.c` | `BattleCalc::GetCrit` — vanilla Crit/Dodge + Shadow 5e Crit% |
| `f_002B49A4` | `code081.c` | `src/hooks/fe5e_combat_trace_hooks.c` | `BattleCalc::GetDamage` — vanilla Atk-Def + Shadow 5e weapon dice |
| `f_002681E0` | `code067.c` | `src/hooks/fe5e_combat_trace_hooks.c` | `BattleCalc::ResolveStrikeSimple` — strike entry/exit, HP deltas, combat RNG scope |
| `f_002687E0` | `code067.c` | `src/hooks/fe5e_combat_trace_hooks.c` | `BattleCalc::ResolveStrikeMain` — full attack entry/exit, HP deltas, combat RNG scope |
| `f_002F1164` | `code092.c` | `src/hooks/fe5e_combat_trace_hooks.c` | `Random::GetValue` — live combat RNG rolls (2RN hit pair, 1RN crit, skill procs) |
| `f_003DCB54` | `code138.c` | `src/hooks/fe5e_playground_hooks.c` | `MainSeq` Label 1 — skips intro movie, runs `f_003CFC2C` (playground) or `f_00164BA0` (IS Dev Menu) |
| `f_001925F4` | `code026.c` | `src/hooks/fe5e_playground_hooks.c` | `MainSeq` Label 2 — warps straight into flat playground chapter via `f_001641C0` (`debugTitle::ChapterItem::Decide`) |
| `f_00175E24` | `code021.c` | `src/hooks/fe5e_unit_bridge.c` | `MapSeqHuman` tick — discovers `PersonData[0]`/`JobData[0]`, initializes flat 1v1 sandbox, executes 50 Hz Creative Mode commands (`MOVE`, `CURSOR`, `DELETE`, `HEAL`, `FLATTEN`, `RESET1V1`, `APPLY`), enforces live BGM mute, and exports exact effective stats to `work/live_units.json` |
| `f_002E8898` | `code091.c` | `src/hooks/fe5e_playground_hooks.c` | `WorldMap::FindNodeForChapter` — bypasses WorldMap once during Playground boot so all chapters route straight to `ChapterSeq` |
| `f_00153A90` | `code015.c` | `src/hooks/fe5e_playground_hooks.c` | `ChapterSeq::Create` — activates auto-`START` dialogue skip until Player Phase opens |
| `f_0015318C` | `code015.c` | `src/hooks/fe5e_playground_hooks.c` | `ChapterSeq::InitMapUnits` — flattens 32×32 terrain grid to uniform Plain (`0x01`) |
| `f_00153504` | `code015.c` | `src/hooks/fe5e_playground_hooks.c` | `ChapterSeq::ShouldSkipBattlePrep` — bypasses Battle Prep / Sortie menu in Playground mode |
| `f_00153628` | `code015.c` | `src/hooks/fe5e_playground_hooks.c` | `ChapterSeq::StartMapSeq` — traces transition straight into Player Phase `MapSeq` |
| `f_003CFA78` | `code135.c` | `src/hooks/fe5e_playground_hooks.c` | `GameUserData::SetSkipState` — hook point for chapter skip-state control |
| `f_00315C2C` | `code100.c` | `src/hooks/fe5e_playground_hooks.c` | Main loop tick — auto-pulses `START`/`A` to skip opening dialogue while preserving `Dispos` unit spawns until Player Phase starts |
| `f_002D997C` | `code088.c` | `src/hooks/fe5e_playground_hooks.c` | `LookupSoundPlayer` — tracks BGM channels (muted) and all 6 SFX/SysSE channels (kept at `1.0f` for cursor & menu clicks) |
| `f_002EEE3C` | `code092.c` | `src/hooks/fe5e_playground_hooks.c` | `Sound::SetBGMVolume` — forces BGM channels to `0.0f` when `mute_bgm=1` while keeping 100% of Sound Effects audible |
