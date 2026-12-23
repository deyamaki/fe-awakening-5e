---
doc_type: code-map
pillar: pillar-3-free-movement
status: hooked
updated: 2026-12-20
recomp_tus:
  - code021.c
  - code022.c
  - code036.c
  - code040.c
  - code043.c
  - code071.c
  - code085.c
  - code088.c
  - code093.c
  - code123.c
  - code125.c
  - code135.c
  - code138.c
  - code141.c
  - code142.c
entrypoints:
  - f_002DC7F4
  - f_00177C50
  - f_003F2A3C
  - f_002DACB8
  - f_002DD5D4
  - f_00177850
  - f_003F4914
  - f_003F1808
  - f_003F2AC4
  - f_0038F680
  - f_002F729C
  - f_002CB3F0
  - f_003F7738
  - f_003CE914
  - f_003DD6EC
tags:
  - code-map
  - movement
  - map
  - camera
  - pillar-3
---

# Code Map: Map Rendering, Movement, Cursor & Camera

Mapped and hooked subsystems for **360° Free Tactical Camera** and **Pillar 3 (BG3 × Fire Emblem Continuous Free Movement)**.

## Hooked Pillar 3 Free Movement Functions (`src/hooks/fe5e_free_move_hooks.c`)

| Symbol | Address | Recomp TU | Verified Role |
| :--- | :--- | :--- | :--- |
| `f_002DC7F4` | `0x002DC7F4` | `code088.c` | `MapCursor::Tick` — detaches idle map cursor from tile-grid snapping (`f_003F232C`/`f_003F2760`) into smooth camera-relative continuous analog & D-Pad steering, directly driving `f_002CC4A8` camera tracking |
| `f_00177C50` | `0x00177C50` | `code022.c` | `MapSeqHuman::SelectUnitAtCursor` — resolves unit clicks by continuous Euclidean proximity (`r <= 0.52u`) against `Fe5eFreePosTable` instead of integer tile lookup |
| `f_003F2A3C` | `0x003F2A3C` | `code141.c` | `MapCursor::JumpToTile` — redirects `L`-button unit cycling and system cursor jumps to each unit's authoritative continuous `(wx, wz)` |
| `f_002DACB8` | `0x002DACB8` | `code088.c` | `MapMove::CheckAmbushCollision` — bypasses legacy grid L-path enemy-ambush trap (`mind_id=0x18` forced End Turn) for already-validated curved Free Movement trails |
| `f_002DD5D4` | `0x002DD5D4` | `code088.c` | `MapTarget::Build` — replaces Manhattan tile adjacency/range with true continuous Euclidean world-space targeting (`<= 1.50u` melee/interact, `ceil(d - 0.35)` ranged) for Attack, Staff, Pair Up, Trade, Talk, Dance, and Transfer |
| `f_00177850` | `0x00177850` | `code022.c` | `MapSeqHuman::TickMove` — drives steerable off-grid analog ghost, smooth camera follow (`0x002CC4A8`), live bottom-screen Terrain Boost updates (`0x002DD294`), and clean A/B confirm/cancel |
| `f_003F4914` | `0x003F4914` | `code142.c` | `MapArrow::Draw` — draws 3D Max-Range Ring, glowing curved Fire Emblem cyan ribbon + arrowhead, and circular ghost foot ring (ghost sprite draws via `f_003D0E7C` shadow actor) |
| `f_003F1808` | `0x003F1808` | `code141.c` | `MapCursor::DrawBrackets` — always hides blue square tile brackets in Free Movement mode (replaced by 3D Circular Cursor; persistent static restore guard across yields) |
| `f_003F2AC4` | `0x003F2AC4` | `code141.c` | `MapCursor::DrawGlove` — always hides floating white cursor glove in Free Movement mode |
| `f_0038F680` | `0x0038F680` | `code123.c` | `ProcMoveCommon::Tick` — walks the real `MapActor` (and Paired-Up partner) smoothly along the exact recorded curved ghost trail with 8-way camera-relative walk animations (`f_00282144`) |
| `f_002F729C` | `0x002F729C` | `code093.c` | `MapActor::SyncPosFromUnit` — preserves authoritative continuous `(wx, wy, wz)` world coordinates in `Fe5eFreePosTable` across menus/combat/turns (auto-reverting on B-cancel and resyncing on external warps/events) |
| `f_002CB3F0` | `0x002CB3F0` | `code085.c` | `MapActor::CalcWorldPos` — root world-pos calculator called by `f_002C225C` (`ProcMoveCommon::End`) & `f_002F729C`; returns continuous `(wx, wy, wz)` in `vfp[0..2]` while preserving Pair-Up Lead/Backline visual offsets so units never snap back to grid centers |
| `f_003F7738` | `0x003F7738` | `code142.c` | `MapGrid::Draw` — hides Awakening's outer map-border grid lines (paired with `*(GameConfig + 0x0C) = 0x00` controlling `f_003F3F44` interior 3D floor grid shader alpha) |

## Verified Terrain, Heightmap & Camera Internals

- **3D Heightmap (`*MapInfo + 0x185C`):** `32×32` array of `0x24`-byte cells (`[NW, NE, SW, SE]` float32 corners at `+0x00` air / `+0x10` ground when `+0x21 == 0`), sampled directly via bilinear interpolation (matching `f_00281E9C`).
- **Per-Class Terrain Costs (`*MapInfo + 0x854` + `0x004D0C00` + `0x004D0C08`):** `tid = *(*MapInfo + 0x854 + (tx | tz << 5))`, `row = *(0x004D0C00) + tid * 0x1C` (`+0x10 & 0x10` = void/impassable), `cat_idx = (*(row+0x08) - *(0x004D0C08)) >> 2`, `cost = *(int8_t*)(*(0x004D0C0C) + 4 + cat_idx + stride * *(JobData+0x50))` (matching `f_002ECB44`).
- **360° Free Tactical Camera (`src/hooks/fe5e_camera_hooks.c`):** `f_003CE914` (`Camera::UpdateMatrices`), `f_003F232C`/`f_003F2760` (`MapCursor::MoveAnalog/MoveDPad`), `f_00282144` (`SetFacingFromVelocity`), `f_003D0E7C` + `f_003DD6EC` (non-mutating camera-relative directional sprites), `f_0014A94C` (camera-forward depth sort).

## Map, Movement & Terrain RTTI Classes

| Class | Vtable | Key Methods | Recomp TU | Role |
| :--- | :--- | :--- | :--- | :--- |
| `MapSeqHuman` | `0x0048DAC4` | `f_001767D4`, `f_00175E24`, `f_001793E0` | `code021.c`, `code022.c` | Cursor movement, range highlight rendering (reads float world coords `*(float*)(node + 4/8/12)`!), unit selection |
| `ProcMapRender` | `0x0048F51C` | `f_001C38A0`, `f_001C3850` | `code036.c` | 3D tactical map renderer |
| `ProcMapDispos` | `0x0048F4E4` | `f_001C35A8` | `code035.c` | Chapter unit spawn / placement processor |
| `ProcMoveCommon` | `0x00460548` | `f_0038FDFC` | `code123.c` | Unit movement interpolation base |
| `ProcMoveJump` | `0x0046059C` | `f_0038F100`, `f_0038EFB4` | `code123.c` | Unit jump/elevation movement |
| `ProcMoveAlpha` | `0x004605D4` | `f_0038F648`, `f_0038F59C` | `code123.c` | Movement fade/warp transition |
| `ProcMoveSmoke` | `0x0048F570` | `f_001C416C`, `f_001C3D24` | `code036.c` | Footstep dust/smoke effect |
| `MapSeqWaitCursor` | `0x00491314` | `f_001EBD28`, `f_001EBD04` | `code043.c` | Waits for cursor pan completion |
| `MapSeqWaitCamera` | `0x004912F8` | `f_001EBCF4`, `f_001EBC98` | `code043.c` | Waits for camera pan completion |
| `map::ProcTerrainDamage` | `0x004A8A58` | `f_00397954` | `code125.c` | Terrain hazard damage |
| `map::ProcTerrainHeal` | `0x004A8A30` | `f_0039780C` | `code125.c` | Fort/terrain healing |
| `mapUnitCommand::Attack` | `0x004A0468` | `f_001DC1D4`, `f_001DB8D4` | `code040.c` | Unit action menu Attack command |

## Camera Classes (Useful for PC / BG3 Tactical Camera)

- `ManipCamera` (`vt=0x0048DA8C`, `f_00175E10`, `code021.c`) — interactive tactical map camera
- `FirstPersonCamera` (`vt=0x00491904`, `f_001F8344`, `code045.c`) — close-up map camera
- `ViewerCamera` (`vt=0x0048EC24`, `f_001A0424`, `code029.c`) — free viewer camera
- `CameraButtonProc` (`vt=0x00490D5C`, `f_001E8550`, `code042.c`) — camera angle toggle handler

## RomFS Map Data (`extracted/romfs/map/`)

- **2,386 files** across `map/data/`, `map/height/`, `map/terrain/`, `map/object/`, `map/mini/`
- Also `extracted/romfs/data/terrain/` and `extracted/romfs/data/dispos/` (unit spawn positions)
- Crucially, `MapSeqHuman` (`f_00175E24`) already renders unit world positions as **3D floats** (`x, y, z`) sampled against `map/height/`! That means our future Pillar 3 `Fe5eMoveState` can store continuous `(pos_x, pos_z)` in host-side memory, project onto `map/height/` for elevation, query `map/terrain/` by `(floor(x), floor(z))` for impassable walls/cover AC, and check Euclidean distances for movement speed (e.g., 30 ft = 6 tiles) and weapon range!
