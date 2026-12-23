---
doc_type: roadmap
pillar: pillar-4-initiative-turn-order
status: in_progress
updated: 2026-12-20
tags:
  - roadmap
  - pillar-4
  - initiative
  - turn-order
---

# Pillar 4: BG3 Initiative Turn Order & Counterattack Removal

**Goal:** Replace Fire Emblem's alternating **Player Phase / Enemy Phase / Ally Phase** with **Baldur's Gate 3 Initiative** (`1d4 + DEX Mod`, with a hot-reload flip-flop to tabletop 5e `1d20 + DEX Mod`), **BG3 Linked / Shared Turns**, **global counterattack removal**, and **live overworld turn-order numbers** drawn next to every unit on the map.

## Verified & Hooked Touchpoints

See [[06-Code-Map/02-Turn-Order-and-MapSeq]]:
- `f_003BCC04` (`MapSeq::PhaseBegin`) — lazily initializes Initiative queue, sets `MapStatus + 0x08` (`active_force`), masks non-active units (`Unit + 0x94 |= 0x01`), snaps cursor to active Player lead.
- `f_003BC0DC` (`MapSeq::DispatchPhase`) — keeps `active_force` and `HAS_ACTED` mask locked in sync right before `MapSeqHuman` / `MapSeqAI` dispatch.
- `f_0039802C` (`MapStatus::AdvancePhase`) — advances BG3 Initiative queue, selects the next active unit (or Linked Turn group), and increments `MapStatus + 0x0A` (chapter Turn Counter) once per full BG3 Round (respecting `MapStatus + 0x0C` turn limits).
- `f_003BC120` & `f_003BC758` (`ShowPhaseBanner` / `ShowTurnBanner`) — suppresses 2-second phase/turn banner spam between individual turns.
- `f_003BC398` & `f_003BC6A8` (`ProcTerrainHeal` / `ProcTerrainDamage`) — runs terrain heal/hazard once per full BG3 Round.
- `f_001C3850` (`ProcMapRender::Draw`) — projects every live map unit via `Camera::WorldToScreen` (`f_002F502C`) and renders color-coded overworld turn numbers (`1*`/`2*` gold for active Linked Turn, sky-blue Player, coral-red Enemy, mint-green Ally, `-` acted) + top-left `RND # | YOUR TURN/ENEMY/ALLY` badge.
- `f_003EEA6C` (`BattleCalc::CalcStats`) — sets `BattleSide 1` (`info + 0xBC + 0x1C`) bit `0x04` (`cannot attack`) when `disable_counterattacks = 1`, cleanly removing automatic counterattacks in both Battle Forecast (`--`) and live combat while leaving room for future counter/reaction skills.

## Status Breakdown

1. **Phase 4A — BG3 Initiative Queue Engine (`include/fe5e_initiative.h`, `src/turn_order/fe5e_initiative.c`):** **DONE**
   - Authentic BG3 `1d4 + DEX Mod` (default) & tabletop 5e `1d20 + DEX Mod` (Studio dropdown).
   - Deterministic tie-breakers: `Initiative Score -> Raw SPD -> Faction (Player > Ally > Enemy) -> Unit*`.
   - **BG3 Roll-on-Aggro (`initiative_aggro_only = 1`):** Dormant enemies (`Unit + 0x35 == 0`, `AI_AC_AttackRange` / `BandRange` / `Area` / `Turn` / stationary bosses out of range) stay out of Initiative until awakened (probed natively via `f_00272990` / `f_00271628` after every action & round advance), keeping Linked Turns clean and popping **`JOINED!`** / **`JOIN (NEXT)`** toasts on aggro.
   - **5e / BG3 Mid-Round Slot Rule:** Enemy/Ally reinforcements & awakened packs rolling higher than the active turn wait until the top of next Round (`acted = 1`), while lower rolls slot into the current Round (`acted = 0`); Player reinforcements always enter with `acted = 0` so they can immediately reposition/Dash on arrival.
2. **Phase 4B — Single-Unit & Linked-Turn Activation (`src/hooks/fe5e_initiative_hooks.c`):** **DONE**
   - Adjacent same-faction units in the Initiative queue share a **BG3 Linked Turn** (toggleable via `initiative_linked_turns`).
   - Automatic counterattacks disabled globally (`disable_counterattacks = 1`) in `fe5e_combat_trace_hooks.c`.
3. **Phase 4C — Round Counter, Banner Suppression & Terrain Sync:** **DONE**
   - Chapter Turn Counter, turn-limit checks, and terrain heal/damage fire once per full BG3 Round.
   - Phase banner spam suppressed seamlessly.
4. **Phase 4D — Overworld Turn Numbers (`ProcMapRender::Draw`, `f_001C3850`):** **DONE (Visual Placeholder until Pillar 2 UI Overhaul)**
   - Live 3D→2D projected turn-order numbers drawn right next to every unit on the overworld map so identical Risen enemies are immediately distinguishable, plus live **`ACT` | `BNS` | `MOV X/Y`** top-left HUD strip and `#+` partial-turn markers.
   - Will feed directly into Pillar 2's full top-of-screen BG3 Initiative portrait ribbon once all gameplay pillars are done.
5. **Phase 4E — BG3 Action, Bonus Action, Split Movement, Dash, Disengage & AI Actions (`src/turn_order/fe5e_actions.c`, `src/hooks/fe5e_action_hooks.c`):** **DONE**
   - `1 Action` (`Attack`, `Dance`, `Dash`, `Disengage`, non-Physic `Staff`), `1 Bonus Action` (`Physic`, `Item -> Use`, `Rally`, `Chest`, `Door`, `Visit`, `Pair Up`), `Free` (`Switch`, `Transfer`, `Trade`, `Convoy`, `Talk`, `Item -> Equip/Discard`), `Ends Turn` (`Wait`, `Separate` with experimental Bonus toggle).
   - Native menu injection (`f_0030071C` + `Cheer` vtable) for **`Dash`** (`+max_mov` doubled movement) and **`Disengage`** (`SAFE` movement immune to Opportunity Attacks), plus **BG3 Enemy/Ally AI Dash** (`2× Mov` sprint without attacking) & **Bonus-Action Potions**.
   - Terrain-adjusted Split Movement (`f_002E65DC`), BG3 Keep-Active default (`actions_manual_end_turn = 1`), and grayed-out (`return 2`) command/submenu gating across all usability checks + quick-click tile guard (`f_00177ED4`).
6. **Phase 4F — 5e Reactions (`1 Reaction / Round`: Opportunity Attacks + Reactive Counter/Riposte/Shield Skills):** **NEXT** *(Shove & Jump deferred to Pillar 3 Free Movement)*
