---
doc_type: overview
pillar: core
status: active
updated: 2026-12-25
tags:
  - overview
  - index
  - fe-awakening-5e
---

# Fire Emblem: Awakening 5e — Knowledge Base

Welcome to the Obsidian database for **Fire Emblem: Awakening 5e**, a modular C total-conversion mod built on the `3dsrecomp` static recompilation of **Fire Emblem: Awakening (USA, `CTR-P-AFEE`, Title ID `00040000000A0500`)** running on `zakuro`.

> Open `fe-awakening-5e.base` in Obsidian for interactive database tables across all Code Maps, Mod Components, Roadmap Pillars, and Architecture Decision Records.

## Core Documentation

- [[09-Agent-Context]] — **Fast Agent Context Sheet:** Compact single-file reference (134 hooks, file map, verified Awakening struct offsets, hard invariants) for low-token fresh sessions
- [[10-Backlog-and-Tails]] — **Backlog & Playtest "Tails":** Tracked checklist of bugs, action-economy/balance decisions, weapon/spell tuning, and BG3-parity features from playtesting
- [[08-Rules-Reference/01-Combat-AC-and-Dice]] — **Player & Design Manual:** Complete breakdown of every implemented 5e gameplay rule, exact formulas, 83-class Armor Tiers, Halfling Luck, Slayer/Anti-Armor weapons, and BG3 side-by-side comparisons
- [[01-Architecture]] — Overall system architecture, hook pipeline, memory layout, and 4-pillar modularity
- [[03-Runbook]] — Commands for building, testing, headless smoke-testing, Ghidra decompilation, and launching
- [[05-Changelog]] — Project progress log

## Verified Code Map (`06-Code-Map/`)

| Map | Pillar | Key Verified Findings |
| :--- | :--- | :--- |
| [[06-Code-Map/01-Combat-and-RNG]] | Pillar 1 | `Xorshift128`, `Random::GetValue`, `BattleCalc::GetDamage/GetHit/GetCrit`, `BattleCalc::ResolveDualStrike` (literal 2RN!), `BattleSide` (`0xBC`), `Unit` struct offsets |
| [[06-Code-Map/02-Turn-Order-and-MapSeq]] | Pillar 4 | `ChapterSeq`, `MapSeq`, `MapSeqHuman`, `MapSeqAI`, `MapSeqBattle`, `MapSeqTargetSelect`, `Proc::Create` (`f_003124C4`) |
| [[06-Code-Map/03-Movement-Map-and-Camera]] | Pillar 3 | `MapSeqHuman` input/cursor, `ProcMove*`, `MapSeqWaitCamera/Cursor`, camera classes, `map::ProcTerrain*`, RomFS `map/` |
| [[06-Code-Map/04-UI-Screens-and-RomFS]] | Pillar 2 | `BattleSideHUD`, `BattleFakeScreen`, `DamageDrawer`, `CriticalDrawer`, `HelpItem*`, complete 7,368-file RomFS inventory |

## Mod Components (`02-Components/`)

- [[02-Components/launcher-and-telemetry]] — `./fe5e` launcher, live hot-reload debug menu, Switch Pro Controller A/B swap, and structured JSONL combat/RNG telemetry
- [[02-Components/toolchain-and-build]] — Self-contained `tools/`, `.venv/`, `scripts/build_mod.py`, `hooks.json`, `Makefile`
- [[02-Components/rules5e-engine]] — Pure C 5e rules engine (`src/rules5e/fe5e_combat.c`, `fe5e_downed.c`, `fe5e_throw.c`) + native unit tests (46 test suites)
- [[02-Components/hook-runtime]] — Runtime lifecycle, logging, and TU-rename hook bridge (`src/core/`, `src/hooks/`)

## Project Pillars & Roadmap (`07-Roadmap/`)

1. [[07-Roadmap/Pillar-1-5e-Combat-Rules]] — **Implemented:** `1d20 + mod vs AC`, Advantage/Disadvantage, weapon dice & properties, bounded 5e forging, Save Spells, 60% HP, Pair-Up 5e passives, 2× Support pacing & progress bars, High/Low Ground, Forecast & EXP overlays
2. [[07-Roadmap/BG3-Downed-and-Death-Saves-Design]] — **Implemented:** BG3 Downed state (`1 HP` proxy with true `0 HP` bars), Death Saving Throws, guaranteed Coup-de-Grâce, `Help` & unified `BNS+MOV` revive
3. [[07-Roadmap/Weapon-Proficiency-Plus-Tiers-Design]] — **Implemented:** Padded `201`-WEXP Weapon Proficiency `+` sub-tiers (`E → A+`), recruit rank preservation, `f_001F27A8` `+` badges & bar notches, and gold `+` rank-up toasts
4. [[07-Roadmap/Pillar-2-One-Screen-PC-UI]] — **Planned:** Unified single-screen PC HUD & layout
5. [[07-Roadmap/Pillar-3-Free-Movement]] — **Implemented:** Continuous BG3-style off-grid movement, 360° camera, Euclidean targeting & AI personalities (`Vanguard`/`Bulwark`/`Marksman`/`Arcanist`/`Skirmisher`/`Support`), Battle Prep free placement
6. [[07-Roadmap/Pillar-4-Initiative-Turn-Order]] — **Implemented:** Individual initiative queue, BG3 grouped command menu (`Action`/`Bonus`/`Free`/`Wait` + 2-layer cascading `Fe5eSubMenu`), BG3 Item Throwing (`Action → Throw` splash potions & half-strength tonics), BG3 Action Economy + Master-Class 2nd Action, Threatened `DIS`, Native Overworld Map-Battle Opportunity Attacks + Hit/Kill EXP

## Architecture Decisions (`04-Decisions/`)

- [[04-Decisions/ADR-001-recomp-c-hooks-over-ips]]
- [[04-Decisions/ADR-002-contained-workspace-and-tools]]
- [[04-Decisions/ADR-003-pure-c-5e-rules-separation]]
