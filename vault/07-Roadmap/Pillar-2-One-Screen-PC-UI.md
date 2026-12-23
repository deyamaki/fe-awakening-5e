---
doc_type: roadmap
pillar: pillar-2-onescreen-ui
status: planned
updated: 2026-12-19
tags:
  - roadmap
  - pillar-2
  - ui
  - onescreen
---

# Pillar 2: One-Screen PC UI Overhaul

**Goal:** Eliminate the dual-screen 3DS presentation and make Fire Emblem: Awakening feel like a native single-screen PC tactical RPG (BG3-style unified screen with all combat, unit, AC/dice, and turn-order info cleanly visible).

## Mapped Touchpoints

See [[06-Code-Map/04-UI-Screens-and-RomFS]]:
- `BattleSideHUD` (`vt=0x0048ED18`), `BattleFakeScreen` (`vt=0x00490D40`)
- `DamageDrawer`, `CriticalDrawer`, `NoDamagePopup`, `NumberPopup`
- `MapMenuSmall`, `HelpItem*`, `GameDialog`, `GameMessage`
- `zakuro` already supports `--layout top --top-shape 16:9`.

## Phased Strategy

1. **Phase 2A — Telemetry Export & Single-Screen Launch:** Expose live unit/combat/forecast/initiative state from `src/ui/` (shared memory / UNIX socket) while running `zakuro --layout top`.
2. **Phase 2B — PC-Native Tactical HUD Overlay:** Render a crisp, high-DPI BG3-style HUD (bottom action bar, top initiative portrait bar, hover unit card with AC/HP/modifiers, live dice roll combat log) driven directly by our C hooks—avoiding 3DS 400x240 pixel constraints.
3. **Phase 2C — In-Engine Bottom-Screen Migration:** Relocate or suppress bottom-screen-only menus (unit inspection, inventory, shop/convoy, battle forecast) so the player never needs to toggle or glance at a second screen.
