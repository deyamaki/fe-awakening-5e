---
doc_type: context
pillar: core
status: active
updated: 2026-12-25
tags:
  - context
  - quickref
---

# FE: Awakening 5e — Fast Agent Context Sheet

Read **this file first** in a fresh workspace (~1.5k tokens) instead of scanning multi-thousand-line hook files or the full changelog. Use `grep -n` to jump directly to target functions.

## Current State (2026-12-25)
- **Repo:** `<repo-root>` (`fe-awakening-5e`, `main`), **134 active hooks** in `hooks.json`, **46 unit test suites** in `tests/test_rules5e.c`.
- **Commands:** `./fe5e test && ./fe5e build` (fast incremental build via SHA-256 cached patched TUs), `./scripts/decompile.sh work/decomp/out.c 0xADDR...` (headless Ghidra 12.2).
- **Implemented Pillars:**
  - **Pillar 1 (5e Combat):** `1d20 + mod vs AC`, Advantage/Disadvantage, weapon dice & properties (`data/weapons_5e.json` -> `fe5e_weapons_table.c`), forged weapon base-ID resolution (`IID_REFINE_*` via `MIID_H_*`), Bounded 5e Forging (`4` total pips, `3` Mt / `2` Hit-or-DC / `2` Crit, `3x` gold cost, live 5e Forge UI), **Padded `201`-WEXP Weapon Proficiency `+` Sub-Tiers** (`E / D / D+ / C / C+ / B / B+ / A / A+`, `f_001F27A8` `+` badges/notches, `f_002DD940`/`f_002CF66C` recruit starting-rank preservation, `+` rank-up toasts), **2× Support Pacing Nerf & Support Menu Visual Progress Bar** (`f_0020B678`, `f_002764DC`), **BG3 Downed State, Death Saving Throws & Unified `BNS+MOV` Revive** (`fe5e_downed.c`, `1 HP` proxy with true `0 HP` visual bars, `f_0019757C` auto-Separate & TPK Game Over, guaranteed Coup-de-Grâce, `Help` Main Action, 3D rings & pips, Tactical AI policy), Save Spells & 0.5x/2x damage affinities, BG3 Armor Tiers, 60% HP scaling, Halfling Luck (`LCK >= 20`), Pair-Up 5e passives & DC Dual Strike/Guard, BG3 High/Low Ground (`+2 / -2` ranged attack rolls), BG3 Healing Potions (`Vulnerary 2d4+2 [2 uses]`, `Concoction 4d4+4 [1 use]`, `Elixir 8d4+8 [1 use]`), Arc tomes (`20 uses`), Monster Claws (`wtype 8`) full support, Continuous Ring-Based Aura Skills (`Solidarity/Charm/Demoiselle/Hex/Anathema/Tantivy/Focus` + ring Dual-Strike support), 50% Pair-Up EXP Share, instant single-screen batch Camp Catch-Up EXP (`Y` button, per-level growths + intermediate skills preserved), Top-Right Forecast Breakdown, Top-Left Pair-Up Preview, and Bottom-Screen Stat Sheet (`Atk`/`Bns`/`Crit`/`AC` + max meters + live tooltips).
  - **Pillar 3 (Continuous Free Movement & 360° Camera):** Any-angle steerable ghost + string-pulled trails, Euclidean combat/staff/interaction/aura ranges (`1.50u` melee/adjacent ring = `2.25m`, `3.50u` aura ring), obstacle/terrain-aware `0.50u` Dijkstra Danger Zones, crowded-unit collision-free selection & Danger Zone / L-cycle / Top-Right Card swap (`f_0017697C`, `f_002DD704`, idle self-healing occupancy grid), Battle Prep free placement inside Deployment Zone + `Select Units` bijection guard (`f_002C44A8`), 360° camera + billboard facing, continuous Euclidean AI planner with **6 BG3 Personalities** (`Vanguard`, `Bulwark`, `Marksman`, `Arcanist`, `Skirmisher`, `Support` + Boss modifier), AI `Disengage`, post-attack Split Movement kiting, and Lethal-OA survival scaling.
  - **Pillar 4 (BG3 Turn Order, Actions, Throwing & Reactions):** Individual Initiative queue + roll-on-aggro, **BG3 Grouped Unit Command Menu** (`Action` / `Bonus` / `Free` / `Wait` + 2-layer stacked cascading `Fe5eSubMenu` + instant B-cancel restoration), **BG3 Item Throwing (`Action → Throw`)** (`fe5e_throw.c`, whole-bottle multi-use potion splash heal/revive, half-strength non-stacking splash Tonics via `f_002EDEF4`/`f_002F3AC0`, live 3D parabolic aiming/flight/splash), BG3 Action Economy (1 Action + 1 Bonus Action + Split Movement; **2 Main Actions for Promoted/Master-Class units**, both Player & AI; `Pair Up` = Main Action with `-50% Mov`/`BNS` submenu; cancelable `Dash` preview; `Disengage`; `Help`; 1x/turn Free Trade/Convoy/Transfer; Switch rules), Threatened `DIS` on ranged attacks, and **Native Overworld Map-Battle ("Animations Off") Opportunity Attacks** with Hit/Kill EXP & Level-Up (`f_002CB4E8` + `f_00199178`).
  - **Pillar 2 (One-Screen PC UI):** Planned (`src/ui/fe5e_onescreen.c` stub).

## Source File Map (Grep First, Never Read Whole Hook Files)
| Area | Pure-C Logic (unit-tested) | Guest Hook Adapters (`recomp.h`) |
| :--- | :--- | :--- |
| Combat / 5e Rules | `src/rules5e/fe5e_combat.c`, `fe5e_weapons_table.c`, `fe5e_downed.c`, `fe5e_throw.c` | `src/hooks/fe5e_combat_trace_hooks.c`, `fe5e_text_hooks.c` |
| Actions & Menus | `src/turn_order/fe5e_actions.c` | `src/hooks/fe5e_action_hooks.c`, `fe5e_submenu.c` |
| Initiative & HUD | `src/turn_order/fe5e_initiative.c` | `src/hooks/fe5e_initiative_hooks.c` (1.9k lines) |
| Reactions / OAs | `src/turn_order/fe5e_reactions.c` | `src/hooks/fe5e_reaction_hooks.c` (850 lines) |
| Free Move & Prep | `src/movement/fe5e_free_move.c` | `src/hooks/fe5e_free_move_hooks.c` (5.6k lines) |
| Continuous BG3 AI | `src/movement/fe5e_ai_free_move.c` (1.6k lines) | `fe5e_free_move_hooks.c` (`fe5e_free_move_plan_ai_turn`) |
| 360° Camera | `src/camera/fe5e_camera.c` | `src/hooks/fe5e_camera_hooks.c` (620 lines) |
| Config / Studio | `src/core/fe5e_debug.c`, `fe5e_log.c` | `scripts/fe5e_studio.py`, `scripts/fe5e_launcher.py`, `src/hooks/fe5e_unit_bridge.c` |

## Verified Awakening Struct Offsets (USA `CTR-P-AFEE`)
- **Globals:** `0x004D1120` = `MapInfo*` (`+0x04` `MapMove*`, `+0x0C` `MapMind*`, `+0x14` `MapCursor*`, `+0x20` `MapRender*`, `+0x4E..0x51` playable `min_x/z, max_x/z`, `+0x52` occupancy grid `32x32`); `0x004D1104` = `UnitPool*` (factions `0/1/2` stride `0x0C`); `0x004D0C20` = `JobData` table (stride `0x80`).
- **`Unit` (`0x110`):** `+0x0C` next, `+0x35` AI phase, `+0x38..0x3B` AI ac/mi/at/mv, `+0x64` `PersonData*`, `+0x68` `JobData*` (`+0x00 & 0x08` = promoted), `+0x6C` `Force*` (`+0x08` faction), `+0x70` Pair-Up partner, `+0x7C` `MapActor*` (`+0x04/+0x08/+0x0C` float world `x,y,z`), `+0x8C` slot_id, `+0x8D` level, `+0x8F` HP, `+0x90/+0x91` tile `x,z`, `+0x94` flags (`0x01` `HAS_ACTED`, `0x02` `PAIRED_UP`, `0x04` hidden/benched, `0x08` dead, `0x20` unspawned, `0x40` defeated, `0x1000` locked deploy, `0x80000/0x100000` Galeforce), `+0xA0` items (`5 x 4B`).
- **`MapMind`:** `+0x00` unit slot_id, `+0x02/+0x03` start `x,z`, `+0x05/+0x06` dest `x,z`, `+0x07` `mind_id` (`1`=Wait, `3`=Attack, `4`=Staff, `5`=Item, `0x10`=PairUp, `0x11`=Switch), `+0x08` item/wpn slot, `+0x09` target slot_id, `+0x0A/+0x0B` target `x,z`, `+0x12` step bytes.
- **`BattleInfo` (`0x184`):** Side 0 at `+0x00`, Side 1 at `+0xBC` (`+0x00` `Unit*`, `+0x1C` flags [`0x08` `CANNOT_COUNTER`, `0x100` Brave], `+0x24` Hit%, `+0x28` Crit%, `+0x2C` strike count, `+0x4C` partner `Unit*`, `+0x54` Dual Strike%, `+0x58` Dual Guard%); `+0x178` combat distance, `+0x180` battle flags (`0x80` staff, `0x100` `NO_COUNTERATTACK`).
- **`MapBattle` Proc (`f_00199178` / `f_002CB4E8`):** `+0x2C` `BattleInfo*`, `+0x30` `BattleCalc*`, `+0x38` flags (`0x01` Overworld "Animations Off", `0x10` skip anims, `0x2000` boss speech).
- **`Proc` VM (`FUN_00314974`):** `+0x04` `script_start`, `+0x08` `script_pc` (`0x14`-byte opcode stride; after `CALL`/`CALL_METHOD` returns, VM advances `*(proc+0x08) += 0x14`), `+0x14` parent, `+0x18` child, `+0x24` flags (`0x02` blocking), `+0x27` `block_count`.

## Hard Invariants (Never Break)
1. **Strictly contained workspace:** NEVER modify `~/.cache/3dsrecomp/00040000000A0500` or global `~/.config`.
2. **`3dsrecomp` Yield / SVC Safety:** Non-leaf hooks MUST store pre-hook state in `static` variables and check `ctx->exit == EXIT_NONE` before post-hook work. Never invoke SVC/RomFS/heavy procs via `call_guest()` — use direct tail-calls (`ctx->r[15] = addr; fn(ctx); return;`) or native Proc dispatch.
3. **Pure-C first + regression tests:** Keep new rules/math in pure C (`src/rules5e/`, `src/movement/`, `src/turn_order/`), add unit tests to `tests/test_rules5e.c`, verify `./fe5e test && ./fe5e build` with 0 warnings, and log changes in `vault/05-Changelog.md`.
4. **Latest gameplay logs:** `work/logs/latest.jsonl` (only the 5 newest sessions are retained in `work/logs/`).
5. **Open-Source, Copyright & Portability Hygiene (CRITICAL for GitHub):**
   - **Zero copyrighted material:** NEVER commit or paste Nintendo / Intelligent Systems ROMs (`.3ds`/`.cia`/`.cci`), RomFS/ExeFS assets, decompiled or recompiled `codeXXX.c` chunks, compiled `out/fe_awakening_5e.so`, `.elf`, or save files. All tracked code in `src/`, `include/`, `scripts/`, `data/`, and `tests/` MUST remain clean-room original mod code/data referencing only symbol addresses, struct offsets, and runtime hooks.
   - **Zero hardcoded user paths:** NEVER hardcode `/home/<user>/...` in any code, script, or vault doc. Always use `ROOT`, `Path.home()`, relative paths, env vars (`FE5E_ROM`, `FE5E_ZAKURO`, `FE5E_RECOMP_DIR`, `FE5E_VANILLA_SO`, `FE5E_HD_TEXTURES`, `FE5E_WEAPONS_JSON`), or the gitignored `.fe5e.local.json`.
   - **Clean-room attribution:** Keep Zakuro / `3dsrecomp` integration strictly as build-time patching against the user's own local `3dsrecomp` cache (`FE5E_RECOMP_DIR`), never vendoring `3dsrecomp` output into the repo.
