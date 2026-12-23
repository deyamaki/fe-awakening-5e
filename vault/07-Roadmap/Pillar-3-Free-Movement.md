---
doc_type: roadmap
pillar: pillar-3-free-movement
status: in_progress
updated: 2026-12-21
tags:
  - roadmap
  - pillar-3
  - movement
  - bg3
---

# Pillar 3: Continuous Free Movement (Non-Grid)

**Goal:** Replace Fire Emblem's rigid tile-grid movement with a hybrid **Fire Emblem × Baldur's Gate 3** continuous off-grid movement system (`1.0` world unit = `1.5 m`, e.g., `Mov 6 = 9.0 m` BG3 standard): steerable translucent ghost sprite with glowing curved FE cyan ribbon arrow, live terrain boosts & 3D OA threat circles, continuous Split Movement, radial weapon/spell ranges, and continuous tactical positioning for both Player and AI.

## Mapped & Hooked Touchpoints

See [[06-Code-Map/03-Movement-Map-and-Camera]]:
- `f_00177850` (`MapSeqHuman::TickMove`) — Steerable analog ghost + curved trail + live bottom-screen Terrain Boost updates (`0x002DD294`) + camera follow (`0x002CC4A8`)
- `f_002DC7F4` / `f_00177C50` / `f_003F2A3C` — Gridless circular cursor, continuous Euclidean proximity hover/selection, and continuous L-button jumps
- `f_003F4914` (`MapArrow::Draw`) — 3D Max-Range Ring + glowing curved Fire Emblem cyan ribbon + circular ghost foot ring + native translucent ghost sprite (`f_003D0E7C` / `f_003DD6EC`)
- `f_003F1808` / `f_003F2AC4` / `f_003F7738` — Hide square tile brackets, floating glove, floor grid shader (`GameConfig + 0x0C = 0`), and outer border lines
- `f_0038F680` (`ProcMoveCommon::Tick`) — Smooth continuous `MapActor` (and Paired-Up partner) locomotion along exact recorded curved trails for both Player and AI
- `f_002F729C` / `f_002CB3F0` — Preserve authoritative continuous `(wx, wy, wz)` world coordinates while syncing legacy `Unit+0x90/0x91`
- `f_002DD5D4` / `f_003EEA6C` — Continuous Euclidean targeting (`MapTarget::Build`) and combat distance (`BattleInfo + 0x178`)
- `f_003C5414` / `f_0021E404` / `f_001608E0` — Pure-C Continuous Euclidean AI navigation, targeting, vantage selection, BG3 Dash, and sub-tile smooth locomotion (`fe5e_ai_free_move.c`)
- Direct heightmap (`*MapInfo + 0x185C`) and per-class terrain movement cost table (`0x004D0C00` / `0x004D0C08`).

## Incremental Slices

1. **Slice 3.1 — Steerable Ghost, Glowing FE Curved Arrow, Gridless Cursor, Continuous Walk & Meters:** **DONE**
   - Direct camera-relative analog ghost steering, Awakening-style trail backtrack-rewind, hard-leash budget in meters (`1.5 m/unit`), per-class wall collision & difficult terrain (`2×`), hostile body-blocking & ally pass-through, unified blobbed Danger Zone, 3D max-range ring + curved shimmering ribbon + circular cursor/foot ring + shadow-actor ghost sprite, live OA threat circle integration, continuous Split Movement & Dash (`mov_spent_f`), and smooth curved `MapActor` locomotion.
2. **Slice 3.2 — Continuous Radial Weapon / Tome / Staff Ranges & Proximity Interactions:** **IN PROGRESS (Core Euclidean Targeting & Target Rings Done)**
   - Continuous Euclidean `MapTarget::Build` (`f_002DD5D4`) & `BattleInfo + 0x178` (`f_003EEA6C`) for Attack, Staff, Pair Up, Trade, Talk, Dance, Transfer, plus 3D pulsing target rings.
   - Remaining: proximity Chests/Doors/Villages/Seize & continuous ft/m weapon/spell range display.
3. **Slice 3.3 — Continuous Euclidean AI Movement & Positioning (`include/fe5e_ai_free_move.h`, `src/movement/fe5e_ai_free_move.c`):** **DONE (Ready for In-Game Playtest)**
   - Sub-cell (`0.50u`) weighted Dijkstra + any-angle string-pulling, exact Euclidean weapon-range vantage selection, 5e tactical scoring, BG3 Threatened & Opportunity Attack avoidance, unit-disc separation, single-pass continuous BG3 AI Dash, and unified Danger Zone / Aggro Euclidean reach.
4. **Slice 3.4 — BG3 Shove, Jump & High Ground:** **PLANNED**
   - Bonus-action Shove (knockback physics + contested roll), Jump (parabolic arc over obstacles/gaps), and optional High Ground ranged elevation modifiers.
