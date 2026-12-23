---
doc_type: code-map
pillar: pillar-4-initiative-turn-order
status: hooked
updated: 2026-12-20
recomp_tus:
  - code015.c
  - code017.c
  - code021.c
  - code022.c
  - code028.c
  - code036.c
  - code047.c
  - code125.c
  - code131.c
  - code132.c
  - code137.c
entrypoints:
  - f_003124C4
  - f_003BC444
  - f_003BCC04
  - f_003BC0DC
  - f_0039802C
  - f_001C3850
  - f_001767D4
  - f_003DAF98
tags:
  - code-map
  - turn-order
  - proc
  - ai
  - pillar-4
---

# Code Map: Turn Order, Phases, AI & `Proc` Engine

Fire Emblem: Awakening (`quartz`) drives all chapter state machines through Intelligent Systems' **Proc** cooperative task engine. Pillar 4 (BG3 Individual & Linked Initiative Turn Order) hooks `MapSeq`, `MapStatus::AdvancePhase`, phase banners, terrain ticks, and `ProcMapRender::Draw`.

## Verified Map & Render Globals

| Global Address | Struct / Role | Key Offsets |
| :--- | :--- | :--- |
| `0x004D1104` | `UnitPool*` | Factions `0=Player, 1=Enemy, 2=Ally`, stride `0x0C`; `Unit + 0x0C` = next ptr; `Unit + 0x7C` = `MapActor*` (`+0x04/+0x08/+0x0C` = float32 world XYZ); `Unit + 0x94` flags (`0x01`=HAS_ACTED, `0x04`=Pair-Up back, `0x20`=stowed/hidden) |
| `0x004D1120` | `MapInfo*` | `+0x14` = `Camera*`, `+0x18` = `Cursor*` (`+0x04/+0x08/+0x14/+0x18` float tile coords, `+0x38 |= 0x02` dirty flag), `+0x52` = 32×32 occupancy grid |
| `0x004D1850` | `MapStatus*` | `+0x00..02` = `force_ctrl[3]` (`0=Human, 1=AI`), `+0x08` = `active_force`, `+0x0A` = uint16 `turn`, `+0x0C` = uint16 `max_turn` |
| `0x004D5658` | Top-Screen 2D Ortho Global | `*(*0x004D5658 + 0x08)` passed to `f_002F4F9C` (`Render::SetTarget`) |

## Hooked Pillar 4 Functions (`src/hooks/fe5e_initiative_hooks.c`)

| Symbol | Address | Recomp TU | Verified Role |
| :--- | :--- | :--- | :--- |
| `f_003BCC04` | `0x003BCC04` | `code131.c` | `MapSeq::PhaseBegin` — syncs `MapStatus+0x08`, masks non-active units with `HAS_ACTED (0x01)`, snaps cursor to active Player lead |
| `f_003BC0DC` | `0x003BC0DC` | `code131.c` | `MapSeq::DispatchPhase` — branches to `MapSeqHuman` vs `MapSeqAI`; enforces active group mask |
| `f_0039802C` | `0x0039802C` | `code125.c` | `MapStatus::AdvancePhase` — replaced Player→Enemy→Ally rotation with BG3 Initiative & Linked Turns; increments `turn` once per full Round |
| `f_003BC120` | `0x003BC120` | `code131.c` | `MapSeq::ShowPhaseBanner` — suppressed in BG3 Initiative mode to prevent 2s banner spam |
| `f_003BC758` | `0x003BC758` | `code131.c` | `MapSeq::ShowTurnBanner` — suppressed in BG3 Initiative mode |
| `f_003BC398` | `0x003BC398` | `code131.c` | `MapSeq::ProcTerrainHeal` — gated to fire once per full BG3 Round |
| `f_003BC6A8` | `0x003BC6A8` | `code131.c` | `MapSeq::ProcTerrainDamage` — gated to fire once per full BG3 Round |
| `f_003BC270` | `0x003BC270` | `code131.c` | `MapSeq::PanToTurnEvent` — gated per `(Round, Faction)` bitmask so turn-event camera pan runs at most once per Round |
| `f_003BCAC0` | `0x003BCAC0` | `code131.c` | `MapSeq::RunTurnEvent` (calls `f_002766BC` + `f_0027F504`) — gated per `(Round, Faction)` bitmask; resyncs Initiative immediately post-event |
| `f_002794E0` | `0x002794E0` | `code070.c` | `Event::TriggerByType(proc, ev_type, arg2, arg3)` — master Chapter Event / Story Dialogue / Reinforcement spawner (`ev_type` `7/8/9` = Chapter Opening/Prep/Start; **`12`**=`f_003ADBD4` Turn Start, **`13`**=`f_003ACD44` Turn End, **`14`**=`f_003B798C` Turn After-Banner, **`15`**=`f_003B78E4` MapSeq Phase, **`16`**=`f_003DB048` AI Phase; `17..25` = Village/Talk/Area/Battle/Action). Gated for `12..16` per `(Round, Faction)` first mini-phase serial so story dialogue, ally arrivals (Sully/Virion), and reinforcements never replay or duplicate |
| `f_001C3850` | `0x001C3850` | `code036.c` | `ProcMapRender::Draw` (vt `0x0048F51C + 0x10`) — projects every live map unit via `Camera::WorldToScreen` (`f_002F502C`, PICA200 negative NDC Z `[-1, 0]`) and draws color-coded overworld turn numbers + `RND #` + `ACT / BNS / MOV` HUD via Top-Screen 2D UI pass (`f_002F4FF0(1)`, `f_002F4FC8(0)`, `f_002F4F84(1,0)`, `f_002F0FF8(0.0f)`, `f_002F4F9C`) |
| `f_002F502C` | `0x002F502C` | `code093.c` | `Camera::WorldToScreen(camera, world_vec3_ptr)` — returns Top-Screen 2D `(sx, sy, sz)` in `vfp[0..2]` |

## Hooked Action Economy & Menu Functions (`src/hooks/fe5e_action_hooks.c`)

| Symbol | Address | Recomp TU | Verified Role |
| :--- | :--- | :--- | :--- |
| `f_0016040C` | `0x0016040C` | `code017.c` | `MapSeqMind::Dispatch` — switches on `MapMind + 0x07` (`mind_id`: `0x01/0x18`=Wait, `0x02`=Talk, `0x03`=Attack, `0x04`=Staff, `0x05`=Item Use, `0x08/0x09`=Visit, `0x0C`=Dance, `0x0D`=Rally, `0x0E`=Door, `0x0F`=Chest, `0x10`=Pair Up, `0x13`=Separate); snapshots `unit`, `mind_id`, `item_id` (`MapMind+0x08` slot), and terrain move cost from `(*MapInfo)+0x80C` before execution |
| `f_00160034` | `0x00160034` | `code017.c` | `MapSeqMind::FinishAction` — central post-action `HAS_ACTED (0x01)` setter; borrows Galeforce flags (`0x80000`/`0x100000`, immediately restored) to keep units active with zero gray-sprite flash while Action/Bonus/Mov remain |
| `f_002E65DC` | `0x002E65DC` | `code090.c` | `MapRange::CalcUnitRange(range, unit, mov_ovr, p4, [sp]=flags2)` — overrides `mov_ovr` with remaining Split Movement and clears `0x10000` (red Attack) / `0x20000` (green Staff) overlays when Action/Bonus are spent |
| `f_00177040` | `0x00177040` | `code021.c` | `MapSeqHuman::TickIdle` — immediately invokes `MapSeqHuman::SelectUnitAtCursor` (`f_00177C50` -> `Proc::GotoLabel(1)`) on the first idle tick after `Dash` commits so the unit jumps straight into its doubled blue Move grid |
| `f_00177ED4` | `0x00177ED4` | `code022.c` | `MapSeqHuman::OnConfirmTile` — guards direct-click quick-Attack/Dance/Pair-Up/Staff shortcuts (`MapMove+0x88`) when required resource is spent |
| `f_001DC1D4` / `f_001DBD0C` | `0x001DC1D4` / `0x001DBD0C` | `code040.c` | `mapUnitCommand::Attack` / `Dance` `CheckUsability` — return `2` (grayed out) when Action is spent |
| `f_001DB8F4` / `f_0018714C` | `0x001DB8F4` / `0x0018714C` | `code040.c` / `code024.c` | `mapUnitCommand::Rod` & `mapItemMenu::Rod` `CheckUsability` — per-staff gating (`Physic` `135` = Bonus Action; all other staves = Action) |
| `f_001DA1C0` | `0x001DA1C0` | `code040.c` | `mapItemSubMenu::Use::CheckUsability` — gates `Item -> Use` on Bonus Action while leaving `Equip`, `Sort`, and `Discard` Free |
| `f_001DBC34` / `f_001DB2FC` / `f_001DB9B4` / `f_001DBFFC` / `f_001DC308` | `code040.c` | `code040.c` | `Cheer` (Rally + injected Dash/Disengage), `TreasureBox` (Chest), `Door`, `Visit`, `United` (Pair Up) `CheckUsability` — return `2` (grayed out) when Action/Bonus is spent |
| `f_001DBCF0` / `f_001DBCD8` / `f_001DBC68` | `0x001DBCF0`..`0x001DBC68` | `code040.c` | `mapUnitCommand::Cheer` `GetName`/`GetHelp`/`Decide` — serves live UTF-16LE `"Dash"` / `"Disengage"` strings & tooltips and routes `Decide` through `Fixed::Decide` (`f_001DBE10`) |
| `f_0030071C` | `0x0030071C` | `code095.c` | `Menu::InitItems` — injects `Dash` and `Disengage` command objects into `mapUnitCommand::MapUnitCommand` (`vt 0x0049FE60`) right before `Wait` (`Fixed`, `vt 0x004A02C4`) |
| `f_001DB6D0` / `f_001DB77C` | `0x001DB6D0` / `0x001DB77C` | `code040.c` | `mapUnitCommand::UnitedChange` `CheckUsability`/`Decide` — Free Switch before Action (transfers pair Action/Bonus/Mov state cleanly), locked (`return 2`) after spending Action to prevent attack-then-hide-behind-tank cheese |
| `f_001DB8AC` / `f_001DB820` | `0x001DB8AC` / `0x001DB820` | `code040.c` | `MapUnitCommandItem::Cancel` & `MapUnitCommand::OnCancel` — lets players press **B** to exit the command menu after `Trade`/`Convoy`/`Switch`/`Transfer`/`Equip` (`MapMind+0x0F != 0`) as `FE5E_COST_FREE`, committing movement walked so far and returning to the map with remaining Split Mov/ACT/BNS |
| `f_001DBEB4` / `f_001DA8F4` / `f_001DAF88` / `f_001DB458` | `0x001DBEB4`..`0x001DB458` | `code040.c` | `Trade`, `mapItemSubMenu::Trade`, `Transporter` (Convoy), `UnitedTrade` (Transfer) `CheckUsability` — grays out (`return 2`) each Free sub-action after 1 use per unit/pair per turn (preserved across Split Movement B-exits & Pair-Up Switches) |
| `f_003C5414` | `0x003C5414` | `code133.c` | `AIThink::Execute` — evaluates smart BG3 AI Dash heuristic up front and re-plans a single smooth `2× Mov` Wait sprint (zero pause!) |
| `f_002CD408` | `0x002CD408` | `code086.c` | `Unit::GetMov` — temporarily grants `2× Mov` while `AIThink::Execute` & `f_0021E404` plan/path an up-front AI Dash |

## Core `Proc` Runtime & Sequences (Verified RTTI + Vtables)

| Class / Symbol | Address / Vtable | Recomp TU | Role |
| :--- | :--- | :--- | :--- |
| `Proc::Create` | `f_003124C4` | `code099.c` | Spawns every sequence (`MapSeq`, `MapSeqHuman`, `MapSeqAI`, etc.) |
| `ChapterSeq` | `vt 0x0048CF0C` | `code015.c` | Top-level chapter lifecycle (`f_00153628` `MapSeq::Create` resets Initiative per map) |
| `MapSeq` | `vt 0x0049391C` | `code131.c` | Master phase loop |
| `MapSeqHuman` | `vt 0x0048DAC4` | `code021.c` | Player-controlled turn sequence (`f_00175E24` hosts Creative Mode unit bridge + live Initiative resync) |
| `MapSeqAI` | `vt 0x00493D94` | `code137.c` | Enemy/Ally AI turn sequence (automatically runs ONLY un-acted units in the active Initiative group!) |
| `MapSeqBattle` | `vt 0x0048E4F0` | `code028.c` | Executes battle sequences |
| `MapSeqTargetSelect` | `vt 0x00492210` | `code047.c` | Target selection + Battle Forecast + Pair-Up Preview |
| `MapSeqMind` | `vt 0x0048D420` | `code017.c` | Dispatches chosen unit action (Attack, Staff, Item, Wait, Pair-Up, Door, etc.) |
| `mapSystemMenu::TurnEnd` | `vt 0x0049DBE4` | `code037.c` | Manual "End Turn" command |
