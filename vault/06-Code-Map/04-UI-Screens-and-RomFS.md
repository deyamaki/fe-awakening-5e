---
doc_type: code-map
pillar: pillar-2-onescreen-ui
status: mapped
updated: 2026-12-19
recomp_tus:
  - code021.c
  - code022.c
  - code026.c
  - code027.c
  - code035.c
  - code037.c
  - code042.c
  - code089.c
entrypoints:
  - f_001BF380
  - f_001E7FB0
  - f_00190240
  - f_001CC3B0
  - f_00196590
tags:
  - code-map
  - ui
  - romfs
  - onescreen
  - pillar-2
---

# Code Map: UI, Dual-Screen Rendering & RomFS Inventory

Mapped UI classes and RomFS assets relevant to **Pillar 2 (One-Screen PC Gameplay)** and Battle Forecast / Status display updates.

## Key UI & HUD RTTI Classes

| Class | Vtable | Key Methods | Recomp TU | Role |
| :--- | :--- | :--- | :--- | :--- |
| `BattleSideHUD` | `0x0048ED18` | `f_001BFAA0`, `f_001BF380` | `code035.c` | Battle HP/stat HUD panels during combat animations |
| `BattleFakeScreen` | `0x00490D40` | `f_001E80B8`, `f_001E7FB0` | `code042.c` | Screen transition / battle frame buffer overlay |
| `DamageDrawer` | `0x0048E038` | `f_00190570`, `f_00190240` | `code026.c` | Floating combat damage numbers |
| `CriticalDrawer` | `0x0048F8A0` | `f_001CC608`, `f_001CC3B0` | `code037.c` | Critical hit banner / effect drawer |
| `NoDamagePopup` | `0x0048F348` | `f_001C2608`, `f_001C2484` | `code035.c` | "NO DAMAGE" / miss popup |
| `NumberPopup` | `0x0048DDA0` | `f_0017B01C`, `f_0017ACB4` | `code022.c` | Generic floating map number popup |
| `MapMenuSmall` | `0x0048E3D4` | `f_00196590` | `code027.c` | Tactical map unit command menu |
| `GameMessage` | `0x0048D858` | `f_00172888`, `f_001727B0` | `code021.c` | Localized message loader (`m/E/*.bin.lz`) |
| `GameDialog` | `0x0048D0C8` | `f_002E25A0` | `code089.c` | Modal dialogs |
| `HelpItemHP/Param/Skill/Move/WeaponLv` | `0x0048D1E8`..`0x00490F74` | `code017.c`, `code027.c`, `code035.c`, `code043.c` | — | Bottom-screen stat inspection tooltips (key targets to port onto top screen / PC HUD!) |

## Complete RomFS Directory Inventory (`extracted/romfs/`, 7,368 files, 1,058.8 MiB)

| Directory | Files | Contents & Modding Relevance |
| :--- | ---: | :--- |
| `data/` | 276 | `GameData.bin.lz` (units, classes, items, skills), `AIData.bin.lz`, `BossData.bin.lz`, `dispos/`, `person/`, `terrain/` |
| `params.bin.lz` | 1 | Global game tuning parameters |
| `m/E/` | 852 | English text/message archives (`*.bin.lz`) — labels for `Hit`, `Avoid`, `Crit`, weapon/skill descriptions |
| `ui/` | 48 | UI texture packages (`btl_btns.ctpk.lz`, `attackfirst_dual_E.ctpk.lz`, `ui/resident/`) |
| `systems/` | 4 | System icons (`40x40.ctpk`, `48x48.ctpk`, `icon_E.ctpk.lz`) |
| `telop/` | 125 | Phase & event banners (`Tlp_AllyPhase_E.r.lz`, etc.) |
| `fonts/` | 6 | Game bitmap fonts (`System.bfnt.lz`, `UI_L.bfnt.lz`, `Debug.bfnt.lz`) |
| `map/` | 2,386 | Map models, `height/`, `terrain/`, `data/`, `cursorTop/Bottom.bcres.lz` |
| `scripts/` | 110 | Chapter event scripts (`*.cmb`) |
| `b/`, `be/`, `bev/`, `bls/`, `bs/` | 2,079 | 3D battle models, effects, events, landscapes, cameras |
| `face/` | 954 | Character portraits (`*.arc`) |
| `sound/`, `movie/` | 189 | Audio (`14Iron_sound_US_EN.bcsar`) & cutscenes (`*.moflex`) |

## Notes for Pillar 2 (One-Screen PC Gameplay)

`zakuro` already supports `--layout top` and `--top-shape 16:9` (with widescreen code). To turn Awakening into a true single-screen PC game rather than a 3DS dual-screen emulator:
1. **Option A (Native Game UI Migration):** Redirect Awakening's bottom-screen draw calls (unit status bar, battle forecast, terrain box, action menu) into the top screen's 2D render pass / projection matrix with scaled HUD anchors.
2. **Option B (Hybrid PC Overlay + `--layout top`):** Run `zakuro --layout top --top-shape 16:9` for a crisp 16:9 battlefield, suppress redundant bottom-screen UI clutter, and render a rich, crisp PC-native BG3-style HUD (hotbar, initiative tracker, dice roll log, AC/HP/spell slots, unit inspector) fed live via shared memory / IPC directly from our C hooks inside `fe_awakening_5e.so`!
3. Both options benefit from the exact same C hook data layer in `src/ui/`, so we can prototype with Option B (zero 3DS font/resolution limits) and selectively migrate in-engine menus as needed.
