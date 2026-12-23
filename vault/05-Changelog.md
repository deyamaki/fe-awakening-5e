---
doc_type: changelog
pillar: core
status: active
updated: 2026-12-23
tags:
  - changelog
---

# Changelog

## 2026-12-23 — Cross-Platform Setup (`setup.py` / `setup.bat`), Windows Camera/Build Support, `README.md`, `RULES_GUIDE.md` & `LICENSE` (The Unlicense)

- **Effective Weapon Rank Mastery Fix (`src/hooks/fe5e_combat_trace_hooks.c`, `src/hooks/fe5e_free_move_hooks.c`):** Fixed all 3 combat/forecast/stat-sheet/AI WEXP snapshot readers to sum `JobData + 0x54 + wtype` (class base WEXP) + `Unit + 0xBE + wtype` (earned bonus WEXP), matching native `Unit::GetWeaponExp` (`f_002D0B60`) so units with B/A-rank weapons always receive their exact Rank Mastery Hit/Damage bonuses instead of being under-ranked by class base WEXP.
- **Cross-Platform 360° Camera Gamepad Reader (`src/hooks/fe5e_camera_hooks.c`):** Guarded Linux `/dev/input/js*` code under `#ifdef __linux__`, added a dynamic Windows XInput (`xinput1_4.dll` / `xinput9_1_0.dll` / `xinput1_3.dll` via `LoadLibraryA`) right-stick/R-bumper/R3 reader under `#elif defined(_WIN32)` (with Y-axis sign normalized to Linux `ABS_RY`), and added a clean `#else` fallback so the mod compiles cleanly on Windows MinGW-w64 with zero extra linker flags.
- **Cross-Platform Build & Launcher (`scripts/build_mod.py`, `scripts/fe5e_launcher.py`, `src/core/fe5e_debug.c`, `fe5e`):**
  - Added parallel multi-core compilation (`ThreadPoolExecutor`, `-j/--jobs`) to `scripts/build_mod.py` (~6× faster cold first-time installs), Windows `.dll` build support (`out/fe_awakening_5e.dll`, omits `-fPIC`, links `-lpthread -lm`, quotes forward-slash response file entries, auto-detects `%LOCALAPPDATA%\3dsrecomp\00040000000A0500` / `%APPDATA%\3dsrecomp\00040000000A0500`, supports `FE5E_CC`).
  - Removed `make` dependency from `fe5e_launcher.py` (`cmd_test` / `cmd_build` invoke compiler / `build_mod.py` directly), guarded HD texture symlinking with `OSError`, added `python3` fallback in `fe5e` when `.venv` is absent, and flipped default `mute_bgm` to `0` so normal play and direct `zakuro` launches have full BGM enabled (while `./fe5e playground` stays SFX-only).
- **Local One-Step Setup (`setup.py`, `setup.bat`, `.gitignore`):** Added 100% local, zero-download stdlib setup scripts that auto-detect compiler, USA `3dsrecomp` cache, `zakuro`, and USA ROM, write `.fe5e.local.json`, run unit tests, build `out/fe_awakening_5e.{so,dll}`, and generate a double-clickable `Play-Awakening-5e.{sh,bat}` launcher (gitignored along with `*.dll`).
- **Release Docs (`README.md`, `RULES_GUIDE.md`, `LICENSE`):** Rewrote `README.md` with `Zelkin1/fe-awakening-recomp` integration, USA Rev 0 (`00040000000A0500`) vs. EUR coexistence callout, Quick Setup (`setup.py`/`setup.bat`) + DIY Manual Setup (Linux & Windows), and clean-room Legal notices; added `LICENSE` (The Unlicense / public domain); wrote exhaustive, code-verified `RULES_GUIDE.md` documenting every Vanilla Awakening → 5e/BG3 mechanic (zero hidden rules) for both human players and LLMs.

## 2026-12-22 — 25 5e Combat Passive Skills, Tooltips & Live Stat Sheet Auras

- **25 Awakening Combat Passive Skills Mapped to 5e (`include/fe5e_types.h`, `include/fe5e_rules.h`, `src/rules5e/fe5e_combat.c`, `tests/test_rules5e.c`):**
  - Added `fe5e_compute_passive_skills()` covering all 25 combat passive skills (zero new hooks needed; reads `Unit + 0xB4..0xBD`):
    - **Gamble (`26`):** `-2` Attack Roll, `+1d6` Damage (`+2d6` on Crit; Attack Roll weapons only).
    - **Weapon Faires (`48`–`52`):** `+2` Damage when wielding matching Sword/Lance/Axe/Bow/Tome.
    - **Weapon Breakers (`64`–`68`):** **Advantage** vs. foes wielding that weapon; foes wielding that weapon have **Disadvantage** vs. you (strict 5e Adv/Dis cancel).
    - **Hit Rate +20 (`9`) / Avoid +10 (`10`):** `+2` Attack Roll / `+1` AC.
    - **Outdoor / Indoor Fighter (`27`/`28`):** `+1` Attack Roll & `+1` AC on outdoor / indoor chapters (`fe5e_initiative_get_indoor_state()`).
    - **Prescience (`33`) / Patience (`34`):** `+1` Attack Roll & `+1` AC when initiating / defending.
    - **Underdog (`35`):** `+1` Attack Roll & `+1` AC against higher effective-level foes.
    - **Odd / Even Rhythm (`21`/`22`), Lucky Seven (`25`), Quick / Slow Burn (`23`/`24`):** Bounded `+1`/`+2` Attack Roll & AC scaling by live combat round (`fe5e_initiative_get_round()`).
    - **Zeal (`31`) / Wrath (`32`):** `Crit Range +1` (always / when HP ≤ 50%).
- **Full Dual-Screen Visibility (`src/hooks/fe5e_combat_trace_hooks.c`):**
  - **Top-Right Battle Forecast:** Streamlined Advantage/Disadvantage into a single concise line with its exact reason(s) (`Advantage (Effective)`, `Disadvantage (Threatened)`, `Advantage (Breaker)`, `Canceled (Effective / Threatened)` — removing duplicate modifier rows and `(2d20 keep high)`/`(keep low)` filler), plus `Skills: ...` (Hit / `+1d6` Gamble / `+N` Dmg / `Crit +N`) and `Enemy Skills: +X Target AC`.
  - **Bottom-Screen Unit Stat Sheet (Player & Enemy):** Live Ring Auras AND live Passive Skills now feed directly into `Atk`, `Bns`, `Crit`, and `AC` cells (with blue/red tinting) AND into their tap tooltips (`Skill`, `Aura`, `Rank`).
- **All 25 Skill Descriptions Updated (`src/hooks/fe5e_text_hooks.c`):** Replaced all 25 vanilla `MRSID_H_*` tooltips with concise, accurate 5e copy (using `Crit Range +1` wording).
- **Story-Locked Battle Prep Placement (`src/hooks/fe5e_free_move_hooks.c`):** Restored vanilla position-locking in `fm_prep_is_unit_locked()` (`Unit + 0x94 & 0x1000` units whose starting tile is outside `MapDeploy + 0x18`, such as **Chrom** in story chapters) and excluded locked leader tiles from the movable Battle Prep Deployment Zone so Chrom cannot be picked up or swapped around in story missions.

## 2026-12-22 — Pair-Up Action Toast, Additive Dash Fix, Single-Batch Camp Catch-Up & Speed Tooltip

- **Pair Up Main Action Toast Fix (`src/hooks/fe5e_action_hooks.c`):** Updated `emit_action_toast()` for `FE5E_MIND_PAIR_UP` from stale orange `"PAIR UP (BNS)"` to green `"PAIR UP (ACT)"` matching `FE5E_COST_ACTION` enforcement across `fe5e_actions_classify_mind()`, `f_001DC308`, and `f_00177ED4`.
- **Additive Dash & Free-Movement Double-Charge Fix (`src/hooks/fe5e_action_hooks.c`, `src/hooks/fe5e_combat_trace_hooks.c`, `tests/test_rules5e.c`):**
  - Fixed a movement double-charge bug in `f_00160034` where continuous Free Movement (`fm_cost`) was deducted on top of grid Manhattan `move_cost` during Dash/Disengage/Menu Exit/Actions. Movement is now deducted once (`grid_mc = has_fm_c ? 0 : move_cost`), so **Dash is cleanly additive** (`remaining + base_mov`): moving `2m` of `10m` then Dashing leaves `8m + 10m = 18m`, and moving a full `10m` (`0m` left) then Dashing grants a fresh `+10m` from that position.
  - Updated Dash command help text and bottom-screen `Mov` tooltip to describe additive `+base Move`.
- **Single-Screen Multi-Level Camp Catch-Up (`src/hooks/fe5e_combat_trace_hooks.c`):**
  - Pressing `[Y]` on a lagging unit now applies `(N - 1)` intermediate level-ups inside `f_003CE670` (`ExpProc::Init` post-hook, right after `proc+0x38` captures the starting snapshot), rolling Awakening's exact per-stat growth rates (`f_0027D230`) against stat caps (`f_002EDEF4` / `f_002C48F8`) for each intermediate level and granting EVERY class skill unlocked along the way (`f_002D0F14` -> `f_002D0DE8` active slot + `f_002D0DD0` permanent Skill Pool so zero skills are ever skipped). Awakening's single native `ExpProc` then finishes the final level and presents all gains in one combined Level-Up screen!
- **All 7 Base-Stat 5e Tooltips (`src/hooks/fe5e_combat_trace_hooks.c`, `src/hooks/fe5e_text_hooks.c`):** Expanded dedicated fixed tooltip slots to `0..15` (`16..63` item ring) and replaced all 7 vanilla stat descriptions (`Str`, `Mag`, `Skl`, `Spd`, `Lck`, `Def`, `Res`) with accurate, concise 5e/BG3 descriptions (removing outdated Speed doubling, Avoid, and raw physical/magic flat-reduction copy).
- **Skill Descriptions Updated from Spaces/Tiles to Meters (`src/hooks/fe5e_text_hooks.c`):** Added exact 5e meter-radius descriptions (`MRSID_H_*`) for all 7 Ring Aura skills (`Solidarity`/`Hex` `2.25m`, `Charm`/`Demoiselle`/`Anathema`/`Tantivy`/`Focus` `5.25m`) and Movement skills (`Movement +1` `+1.5m`, `Deliverer` `+3.0m`, `Rally Movement` `4.5m` / `+1.5m`), plus a dynamic `<N> tile(s)/space(s)` → `%.1fm` filter across all remaining skill tooltips (Rallies, Relief, Bond, etc.).

## 2026-12-22 — Bounded 5e Weapon Forging & Forge UI Overhaul (119 Active Hooks)

- **Bounded 5e Forging Rules (`include/fe5e_types.h`, `include/fe5e_rules.h`, `src/rules5e/fe5e_combat.c`):**
  - Nerfed Awakening's 8-point (`+5/+5/+5`) forging to preserve 5e bounded accuracy (all knobs centralized as `FE5E_FORGE_MAX_*_PIPS` and `FE5E_FORGE_COST_MULT` in `include/fe5e_types.h`):
    - **Gold Cost:** **`3x`** vanilla gold cost per stage (`f_0026BCE0`, hook #119 — e.g. `780G` → `2,340G`, applied uniformly to display, gold check, confirmation prompt, and deduction).
    - **Total Cap:** **`4` pips** across `Mt + Hit + Crit` (down from `8`).
    - **`Mt`:** max **`3` pips** (`+1` flat damage per pip, max `+3 Dmg`).
    - **`Hit`:** max **`2` pips** (`+1` Attack Roll per pip, or `+1` Spell Save DC on Save Spells, max `+2`).
    - **`Crit`:** max **`2` pips** (`-1` Crit Threshold per pip, global floor `17–20`; `0` pips on Save Spells, `1` pip on `18–20` weapons).
  - Wired `forge_mt_pips`, `forge_hit_pips`, and `forge_crit_pips` into `fe5e_compute_damage_profile`, `fe5e_compute_attack_bonus`, `fe5e_compute_spell_save_dc`, `fe5e_effective_crit_threshold`, Top-Right Forecast (`Forge: +X Dmg, +Y Hit, -Z Crit`), and Bottom-Screen `Atk`/`Bns` tap tooltips.
  - Added `populate_snapshot_weapon_from_item_ptr()` comparing forged `IID_REFINE_*` `ItemData` entries against their base weapon entry so forge deltas are extracted accurately and base weapon enchant/crit checks never double-count forged stats.
- **Live 5e Forge Menu UI (`src/hooks/fe5e_combat_trace_hooks.c`, `hooks.json` #114–#118):**
  - Hooked `f_0026B890` (`EditParam::Draw`), `f_003E10F0` (`EditPower::GetMaxPips`), `f_003E0708` (`EditHit::GetMaxPips`), `f_003DFE20` (`EditCritical::GetMaxPips`), and `f_003E0E80` (`EditParam::OnTick`), plus `LR_FORGE_VAL_BASE`/`LR_FORGE_VAL_MOD` in `f_002E0818` and `LR_FORGE_ARROW_R` in `f_002E23B8`.
  - Forge screen now draws the exact capped pip bars (`3 / 2 / 2`, hides right `>` arrow at `4` total pips) and displays live 5e weapon dice (`1d8` → `1d8+3`), attack bonus (`+0` → `+2`, or `DC+X` for Save Spells), and Crit% (`5%` → `15%`, `0%` for Save Spells).
- **Tests & Docs:** Added forging unit tests in `tests/test_rules5e.c` and documented full rules + balance knobs in `vault/08-Rules-Reference/03-Weapons-and-Properties.md`.

## 2026-12-22 — Top-Screen Battle Forecast Cleanup & Descriptive Top-Right 5e Roll Breakdown (113 Active Hooks)

- **Removed Unused Right-Side Enemy Forecast Profile (`src/hooks/fe5e_combat_trace_hooks.c`, `hooks.json` #109–#113):**
  - Added 5 tiny LR-gated suppression hooks (`f_002E12C4` right portrait, `f_002DFD98` right name & pair-up name pills, `f_0041670C` right weapon bar while keeping player Weapon Triangle arrow, `f_002B7948` right HP, `f_002E0778` right `-` dashes) plus right-side suppression inside `f_002E23B8` (card/weapon-bar sprites) and `f_002E0818` during Top-Screen Full Battle Forecast (`f_001FD9B0`).
  - Removed transient `g_in_top_fc` gating from `should_hide_top_fc_enemy_side()` (since every suppression hook is already strictly gated by exact return addresses inside `f_001FD9B0` / `f_00416854`), fixing the 1-frame right-side enemy card pop-in when switching targets (caused by `3dsrecomp` `RETURN_TO` indirect calls clearing `g_in_top_fc` mid-function with `EXIT_NONE`).
- **Removed Cluttered Bottom-Screen `5e:` Pair-Up Tag (`src/hooks/fe5e_combat_trace_hooks.c`):** Removed the blue `5e:...` text rendered below `Avo` on the bottom-screen Unit Stat Sheet (`LR_STATUS_AVO`) that overlapped the first weapon row, since Pair-Up bonuses now appear cleanly in the top-right forecast breakdown.
- **Top-Left `UI_S` Pair-Up Preview (`src/hooks/fe5e_combat_trace_hooks.c`):**
  - Updated `f_001FE5B8` (Pair-Up Preview) to use Awakening's small UI font (`Font::SetStyle(3)` = `UI_S`, saving/restoring the active style via `f_002F1008`) with 1px dark drop-shadows, moved cleanly to the open top-left corner (`x = 6`, `y = 8`) with separate rows for `[Role Rank] <eff>`, `Dmg`, `Hit`, `AC` (showing `before -> after` only when a stat changes), and `DS X%  DG Y%`, and hardened `f_001FE5B8` post-hook with yield/return-LR safety.
- **Descriptive Top-Right 5e Roll Breakdown (`src/hooks/fe5e_combat_trace_hooks.c`):**
  - Replaced the clipped bottom-left cryptic 3-line summary (`1d10+6 / +8 v AC13 / WT+ W+2 R:B`) with a clean, shadowed, right-aligned breakdown in Awakening's small UI font (`Font::SetStyle(3)` = `UI_S`, matching the bottom-right Action HUD) starting at the top-right corner (`x_right = 394.0f`, `y = 8.0f`), organized into logical groups:
    1. **Roll / Save:** `Roll: 1d20 +8 vs AC 13` (or `DEX/WIS Save DC ...` + `Target Save Mod`), plus `Advantage (2d20 keep high)` / `Disadvantage (keep low)` / `Adv / Disadv Canceled`.
    2. **Damage & Crit:** `Damage: 1d10+6`, `Weakness: 2x Damage` / `Resistant: 1/2 Damage`, `Crit Range: 19-20 (2x Dice)`.
    3. **Active Modifiers:** Plain-English rows for Weapon Triangle, Effective/Slayer, Armor Pierce, High/Low Ground, Threatened, Weapon Bonus (`wpn_ench` + `wpn_acc`), Weapon Rank Bonus, combined Pair-Up passives, Ring Auras (combined `Aura:` Hit + Crit Range bonuses for Solidarity/Charm/Tantivy/Focus + stacking auras, `Aura Debuff:` for Hex/Anathema, `Enemy Aura:`), Enemy Guard, Finesse, and Halfling Luck.
  - Eliminates Pair-Up card clipping completely while leaving the center battlefield and bottom-right Action HUD unobstructed; also removed the redundant orange `19+` badge next to `Crit%` on the left forecast card (since `Crit Range: 19-20 (2x Dice)` is already shown in the top-right breakdown).

- **Bottom-Screen Unit Stat Sheet Overhaul (`src/hooks/fe5e_combat_trace_hooks.c`, `src/hooks/fe5e_text_hooks.c`):**
  - **Fixed forged weapon 5e profile resolution (`resolve_weapon_id_from_item_ptr`):** Forged weapons live in `IID_REFINE_*` slots (`item_id >= 198`, e.g., `202` for Chrom's forged Rapier), which previously missed `g_fe5e_weapon_defaults[198]` and fell back to generic `1d6 Slashing`. Both `read_unit_snapshot()` and `build_unit_status_snapshot()` now resolve any unmapped `ItemData*` via its preserved `MIID_H_*` help-key pointer (`ItemData+0x10` -> `fe5e_find_weapon_by_hkey()`) so forged weapons keep their exact 5e dice, damage type, Finesse/Crit properties, and Save Spell type in both UI and live combat.
  - **Fixed stale / cross-contaminated tooltips & concise AC breakdown:** Reserved 5 dedicated permanent guest UTF-16LE slots (`0..4`: `Atk`, `Bns`, `Crit`, `AC`, `Mov`) completely separate from the 56-slot weapon/potion ring buffer (`8..63`) so `MIID_H_*` lookups can never clobber `f_002B7890` hotspot pointers, and live-refresh slots `0..4` in-place synchronously inside `LR_STATUS_AVO`. Updated the `AC` tooltip to show the exact additive AC formula (`Base 12, DEF +1, SPD +2`, plus `, Pair +N` when active) instead of redundant raw DEF/SPD values.
  - **Flicker-free, pixel-aligned `Hit` -> `Bns` and `Avo` -> `AC` relabeling:** Moved the dark-brown (`#442B10`) cover rects and `System`-font (`Style 0`) `Bns`/`AC` labels from the yield-sensitive `f_001F1428` post-hook into the synchronous entry path of `f_002E0818` (`LR_STATUS_AVO`, which executes on 100% of frames for armed & unarmed Player/Ally/Enemy units), and tuned exact coordinates (`bx + 191.5`, `cx = bx + 206.5`, `by + 21.0` / `by + 57.0`) to align pixel-for-pixel with `Atk` and `Crit`.
  - **Fixed double-digit dice clipping (`1d10`/`1d12`/`DC14`):** `LR_STATUS_ATK`, `LR_STATUS_HIT`, and `LR_STATUS_CRIT` auto-switch to `UI_S` (`Font::SetStyle(3)`) whenever the string exceeds the 27px cream cell width.
  - **Max Meter Movement under Boot Icon:** Hooked `LR_STATUS_MOV` (`0x001F19D8`) inside `f_002B7948` to display exact max meters (`7.5m`, `10.5m`, etc.) in `UI_S` centered under the boot icon (preserving native boosted-Mov color tint), plus a live `Movement` tap tooltip in Slot 4.
- **Halfling Luck Threshold Tuned (`include/fe5e_types.h`, `src/hooks/fe5e_combat_trace_hooks.c`, `tests/test_rules5e.c`):** Bumped `FE5E_LUCKY_THRESHOLD` from `LCK >= 15` to `LCK >= 20` and wired the Crit tooltip to format `FE5E_LUCKY_THRESHOLD` dynamically.

## 2026-12-22 — Overworld Action HUD Cleanup (Bottom-Right `UI_S`)

- **Removed Top-Left Round/Turn Header (`src/hooks/fe5e_initiative_hooks.c`):** Removed the `RND %u | YOUR TURN / ENEMY / ALLY` banner from `draw_overworld_turn_numbers()` so it no longer clutters or collides with Awakening's top-left terrain box.
- **Smaller, Right-Aligned Bottom-Right Action HUD (`src/hooks/fe5e_initiative_hooks.c`):**
  - Switched the Action / Bonus Action / Reaction / Movement strip (and its companion `OA RISK! (Disengage)` warning) to Awakening's native small UI font (`Font::SetStyle(3)` = `UI_S`, `6×10px` vs `UI_M`'s `8×12px`).
  - Added `measure_map_label()` wrapping native `f_00302408` (`Font::MeasureWidth`) to measure each token's exact pixel width with uniform `6px` spacing (fixing the `RCT`/`MOV` overlap) and flush-right alignment at `x_right = 394.0f` on the bottom-right of the 400×240 top screen (`y = 224.0f`, with `OA RISK! (Disengage)` right above at `y = 211.0f`), then restoring `Font::SetStyle(2)` (`UI_M`) for world-space badges and toasts.

## 2026-12-22 — Open-Source Hygiene, Portability & Copyright Audit

- **Git History & Copyright Audit:** Confirmed the entire repository and git history contain **zero** ROMs (`.3ds`/`.cia`/`.cci`), RomFS/ExeFS dumps, compiled `.so`/`.elf` binaries, save files, or `3dsrecomp` `codeXXX.c` chunks—all tracked files are clean-room original mod code, rules tables, scripts, and docs.
- **Hardened `.gitignore`:** Added explicit ignore rules for `*.3ds`, `*.cia`, `*.cci`, `*.cxi`, `*.sav`, `*.elf`, `*.so`, `code[0-9][0-9][0-9].c`, and `.fe5e.local.json`.
- **Portability Pass (Zero Hardcoded User Paths):** Replaced hardcoded `/home/<user>/...` paths in `src/core/fe5e_debug.c`, `scripts/build_mod.py`, `scripts/fe5e_launcher.py`, `scripts/run_mod.sh`, `scripts/extract_rom.py`, `scripts/make_elf.py`, `scripts/map_codebase.py`, and `vault/` with `Path.home()`, relative paths, env vars (`FE5E_ROM`, `FE5E_ZAKURO`, `FE5E_RECOMP_DIR`, `FE5E_VANILLA_SO`, `FE5E_HD_TEXTURES`, `FE5E_WEAPONS_JSON`), and optional gitignored `.fe5e.local.json`.
- **Template Cleanup & Future-Chat Guardrails:** Removed stray `um-rarecandy` template metadata in `vault/_templates/component.md` and `vault/_templates/decision-adr.md`, and added permanent **Open-Source, Copyright & Portability** invariants (#5) to `vault/09-Agent-Context.md`.

## 2026-12-22 — Tier 1 Gameplay Fixes: Pair Up = Main Action, Cancelable Dash, BG3 Healing Potions & Arc Durability, & Ring-Based Aura Skills (108 Active Hooks)

- **`Pair Up` Changed to Main Action (`include/fe5e_actions.h`, `src/turn_order/fe5e_actions.c`, `src/hooks/fe5e_action_hooks.c`):**
  - Reclassified `FE5E_MIND_PAIR_UP` from `FE5E_COST_BONUS` to `FE5E_COST_ACTION` in `fe5e_actions_classify_mind()`, `f_001DC308` (`United::CheckUsability`), and `f_00177ED4` (direct-click quick-confirm gate), so pairing up consumes your Main Action (preventing spend-both-actions -> Pair Up abuses while leaving `Dash -> Pair Up -> Switch` transfer behavior intact for future balance tuning).
- **Cancelable `Dash` Preview (`include/fe5e_actions.h`, `src/turn_order/fe5e_actions.c`, `src/hooks/fe5e_action_hooks.c`):**
  - Added `dash_pending` / `dash_pending_bonus` state and pure-C helpers (`fe5e_actions_effective_actions_left`, `fe5e_actions_begin_dash_preview`, `fe5e_actions_cancel_dash_preview`, `fe5e_actions_commit_dash_preview`, `fe5e_actions_cancel_all_pending_dashes`).
  - Clicking `Dash` now enters movement preview with doubled movement without permanently spending the Action; pressing `B` back to idle (or confirming 0-distance) cancels `dash_pending` with 0 Actions spent, while confirming actual Dash movement commits the Action and marks `dashed = 1`.
- **BG3 Healing Potions, Map Potion Calc Fix & Arc Tome Durability (`include/fe5e_rules.h`, `src/rules5e/fe5e_combat.c`, `src/hooks/fe5e_combat_trace_hooks.c`):**
  - **Fixed broken map potion healing:** `f_002EBEF4` (`MapSeqItem::ApplyHealPotion`) takes only `proc_ptr` in `r0` (`Unit*` at `proc+0x2C`, `ItemData*` at `proc+0x30`); the old hook mistakenly read `item_ptr` from `ctx->r[1]`, causing map Vulneraries to always fall back to vanilla flat `10 HP`. Now reads `*(proc + 0x30)` and uses yield-safe `static` pre-hook state on both `f_002EBEF4` and `f_002EC198`.
  - **BG3 potion dice & uses:** Vulnerary (`152`) -> **`2d4 + 2`** (`4–10 HP`, **2 uses**), Concoction (`153`) -> **`4d4 + 4`** (`8–20 HP`, **1 use**), Elixir (`154`) -> **`8d4 + 8`** (`16–40 HP`, **1 use**, changed from Full Heal), with updated item help text.
  - **Arc-tier durability & El/Arc-tier tome accuracy (`fe5e_get_item_max_uses_override`, `fe5e_weapon_acc_bonus`):** Capped `Arcfire (104)`, `Arcthunder (109)`, and `Arcwind (114)` to **20 uses** (patching live `ItemData + 0x1F` and clamping existing inventories on loaded saves), and added **`+1` Hit** for **El-tier tomes** (`Elfire`/`Elthunder`/`Elwind`: total `+1` Hit) and **`+1` extra Hit** on top of C-rank `+1` enchant for **Arc-tier tomes** (`Arcfire`/`Arcthunder`/`Arcwind`: total `+2` Hit / `+1` Dmg), reflected in combat rolls, forecasts, stat sheets, and weapon tooltips.
- **Continuous World-Space Ring-Based Aura & Adjacent-Ally Skills (`include/fe5e_types.h`, `include/fe5e_rules.h`, `src/rules5e/fe5e_combat.c`, `src/hooks/fe5e_combat_trace_hooks.c`, `src/hooks/fe5e_free_move_hooks.c`, `hooks.json` #107–#108):**
  - Added pure-C `fe5e_compute_ring_auras()` and `aura_atk_mod` / `aura_ac_mod` / `aura_crit_bonus` on `Fe5eUnitSnapshot`, evaluating **Solidarity (`37`)** (`<= 1.50u` -> `-1` crit threshold, `+1 AC`), **Hex (`39`)** (`<= 1.50u` -> `-2 AC`), **Charm (`36`)** (`<= 3.50u` -> `+1 Atk, +1 AC`), **Demoiselle (`38`)** (`<= 3.50u` -> `+1 AC`), **Anathema (`40`)** (`<= 3.50u` -> `-1 AC`), **Tantivy (`29`)** (solo `> 3.50u` -> `+1 Atk, +1 AC`), and **Focus (`30`)** (solo `> 3.50u` -> `-1` crit threshold) off continuous Euclidean rings (including Pair-Up backline partners and live ghost preview positions).
  - Fixed `f_002B4CD8` (`GetDmg`, Step 1 of `ResolveStrike`) to also call `apply_bg3_positional_mods()` before executing the 1d20 strike roll, ensuring live strikes always receive ring auras, Threatened DIS, and Elevation mods consistently with forecasts.
  - **Hook #107 (`f_0027244C`, `Map::FindAdjacentSupportPartner`):** Replaced 4-cardinal tile adjacency with continuous `<= 1.50u` Euclidean ring scanning across `UnitPool` so Dual Strike/Guard/Support triggers on diagonals and free-movement rings.
  - **Hook #108 (`f_002AECCC`, `BattleAura::EvalNearbyUnit`):** Converted vanilla Manhattan aura distances (`r2 > 0`) to `fe5e_euclidean_to_fe_range(euclid)` (early-returning when `> 3`), upgrading native skill triggers (Solidarity/Hex/Charm/Demoiselle/Anathema/Tantivy/Focus) to continuous world-space rings.
- **Unit Tests:** Updated Elixir/Pair Up assertions and added **Test 37** in `tests/test_rules5e.c` (all **37/37** unit tests passing, 0 compiler warnings).

## 2026-12-21 — Overworld Dual/Linked-Attack Continuous Staging & Paired-Up OA Mountain-Clip / Loop Fixes (106 Active Hooks)

- **Fixed Swapped `fe5e_fpos_set()` Arguments & Pair-Up Offsets in `fe5e_free_move_set_visual_world_pos()` (`src/hooks/fe5e_free_move_hooks.c`):**
  - Fixed a critical argument-order bug (`fe5e_fpos_set(&g_fpos, unit_ptr, tx, tz, wx, wz)` -> `wx, wz, tx, tz`) for both the mover and its Pair-Up partner. Previously, restoring a unit after an Opportunity Attack corrupted `g_fpos` to the NW integer tile corner `(tx.00, tz.00)` (e.g. Robin degraded from `[11.74, 15.50]` to `[11.00, 15.00]`, causing `MapBattle`'s return glide after Sully+Robin's linked attack to snap Robin onto the cliff wall), and placing a distant OA mover wiped `g_fpos` back to its destination tile center (`[11.50, 19.50]`).
  - Kept `fe5e_free_move_set_visual_world_pos()` 100% leaf-safe while directly applying Awakening's exact `±0.25u` Lead/Backline Pair-Up visual offsets + terrain height (`sample_map_height`) when `Unit+0x94 & 0x02` is set.
- **Overworld Dual/Linked-Attack Continuous Staging & Cliff Avoidance (`f_002CBC3C` hook #105, `include/fe5e_free_move.h`, `src/movement/fe5e_free_move.c`, `src/hooks/fe5e_free_move_hooks.c`):**
  - Added pure-C `fe5e_compute_dual_stage_pos()` and a leaf-safe, caller-LR-gated pre-hook on `MapBattle::GlideActorToPos` (`f_002CBC3C`, strictly matching `f_00197A3C` and `f_00198138` return addresses so attacker melee lunge `f_00196CD8` and return `f_00199A18` are untouched).
  - Re-centers dual/pair-up battle staging around the side lead's authoritative continuous `g_fpos` instead of integer `(lead_tx + 0.5, lead_tz + 0.5)`, clamping support offsets away from adjacent impassable/cliff tiles (`cost < 0`) while preserving separation when supporting fliers over cliffs.
- **Fixed Paired-Up OA Diagonal Mountain Clipping, Apparent OA Loop, Lethal Partner Desync & Bogus Melee Elevation (`f_00198138` hook #106, `include/fe5e_reactions.h`, `src/hooks/fe5e_reaction_hooks.c`, `src/hooks/fe5e_combat_trace_hooks.c`):**
  - Root-caused Maribelle's Dash escape in `work/logs/session_20261221_141236.jsonl`: Maribelle+Ricken provoked 3 distinct melee enemies' OAs, and on each OA vanilla `MapSeqBattle::SpreadPairUpStance` (`f_00198138`) bypassed `MapActor::CalcWorldPos`, read logical `Unit+0x90/+0x91 = [11, 19]` directly, and marched them straight through the mountain via `f_002CBC3C` at `3.52 tiles/sec`—then the next OA teleported them back to the enemy pack and repeated the mountain march until lethal KO.
  - Hooked `f_00198138` to early-return during active OA MapBattles (`fe5e_reactions_is_oa_battle_active()`), which also leaves `bp+0x38` bit `0x100` clear so post-battle `f_00197A3C` cleanly no-ops while reactor melee lunge & return stay intact at the OA exit point.
  - Added `dest_tx`, `dest_tz`, and `saved_partner_ptr` to `Fe5eOaBattleSeq` so if a Paired-Up mover dies during an OA, the surviving unpaired partner's `g_fpos` and `MapActor` cleanly restore to its live destination/tile instead of staying stuck at the temporary OA exit.
  - Guarded `f_003EEA6C` (`euclid_battle_dist`) and `apply_bg3_positional_mods()` against active OA battles so melee OAs never compute bogus ranged distances, Threatened DIS, or `+2/-2` High/Low Ground modifiers.
- **Per-Chapter Round-1 Opening Priority (`include/fe5e_initiative.h`, `src/turn_order/fe5e_initiative.c`, `src/hooks/fe5e_initiative_hooks.c`):**
  - Added an extensible pure-C per-chapter Round-1 priority rule table (`fe5e_init_chapter_round1_priority(chapter_cid, person_pid)`) and `round1_priority` field on `Fe5eInitUnitInput` / `Fe5eInitEntry`, reading the live chapter CID from `(*GameUserData + 0x0C)->cid` (`+0x00`) and each Player unit's `PersonData + 0x08` PID string.
  - Configured **Chapter 5 (`CID_005`: The Exalt and the King)** so **Ricken (`PID_リヒト`)** and **Maribelle (`PID_マリアベル`)** act first in their own isolated opening group on **Round 1 ONLY** before any enemy or other unit acts (letting the player Pair Up, heal, or protect them immediately), then automatically clears `round1_priority` and re-sorts everyone into true rolled Initiative order starting on **Round 2+**.
  - **Deferred Turn-1 Dormant Aggro Probing (`fe5e_init_chapter_has_round1_priority`, `fe5e_init_should_defer_aggro_probe`, `probe_dormant_ai_units`):** Root-caused why Chapter 5's Boss Orton `(8, 1)` and both corner Wyvern Riders `(2, 4)` & `(14, 4)` were entering Turn 1 Initiative despite having vanilla `AI_AC_AttackRange`: `ensure_initiative_initialized()` ran `probe_dormant_ai_units()` before Ricken moved off his spawn tile `(15, 10)` (`7` tiles from Right Corner Wyvern `(14, 4)`'s `8`-tile range), waking Band `0xE9` prematurely even when the player immediately paired & moved them out of range to `(11, 12)`. Dormant proximity probing now defers until the Round-1 opening-priority group finishes its turn, keeping Boss Orton and both corner Wyverns dormant until a player actually ends turn in their range or damages them (while the 2 middle `AI_AC_Everytime` Wyverns & Turn 5 reinforcements act normally).
- **Real-Time Obstacle-, Terrain-, & Shadow-Blocker-Aware Continuous Danger Zones (`include/fe5e_free_move.h`, `src/movement/fe5e_free_move.c`, `src/hooks/fe5e_free_move_hooks.c`):**
  - Replaced naive Euclidean danger circles with a pure-C `0.50u` bounded 8-way Dijkstra + SDF Danger Field (`Fe5eDangerField`, `fe5e_danger_field_init`, `fe5e_danger_field_add_enemy`) matching Continuous AI movement physics (`FE5E_UNIT_MIN_SEP = 0.72u`, `wall_r = 0.24u` clearance, diagonal corner-cut guard, Awakening per-move-type terrain costs including 2x forests & flier mountain/water traversal, friendly-enemy pass-through without stacking, and exact `[min_reach, max_reach]` weapon ranges including 2-range-only bow dead-zones and stationary bosses/guards).
  - **Real-Time Live Shadow Blocking:** Substitutes the active steerable ghost's live position (`g_ghost.ghost_x, g_ghost.ghost_z`) — and carried Battle Prep unit's live cursor position — into the hostile blocker set with an FNV-1a dirty-fingerprint cache (`0.03u` sensitivity), so plugging a chokepoint with your shadow morphs and shrinks the danger zone behind you in real time at 60 FPS!
  - **Smooth Marching-Squares Fill + Isoline Contour Renderer (`draw_danger_field_sdf`):** Replaces analytical circle arcs with saddle-resolved Marching-Squares fill (flat-span row coalescing + 2,200-quad pool guard) and smooth outward-oriented isoline contour ribbons for both Global Danger (`X`, purple-magenta) and Marked/Hovered Enemy isolation (`A`/hover, amber movement-reach contour + crimson attack-reach fill & contour).
- **Audio UX (`scripts/fe5e_launcher.py`, `src/hooks/fe5e_playground_hooks.c`):** Restored BGM music automatically for `./fe5e play` (including one-shot `VolumeBGM = 0xFF` restore on boot/chapter entry for previously muted saves) while keeping `./fe5e playground` SFX-only.
- **Infinite Auto-Save Archive & Sandbox Loader (`scripts/fe5e_launcher.py` -> `./fe5e saves`):** Added a lightweight background watcher during `./fe5e play` that automatically archives every in-game save (`Chapter0..2`, `Map0..1`) into `work/saves/<timestamp>_<CID>_<slot>/` with lossless `slot.bin`, `meta.json` (auto-decoded chapter ID/name), and `units.json` (live map roster snapshot when saved on a map), deduplicated by SHA-256. Added `./fe5e saves [list|backup|load|play|sandbox]` so any chapter save can be swapped into a slot (with auto-backup safety) or opened straight in Playground.
- **Tests:** Added Tests 32–36 in `tests/test_rules5e.c` (36 passing tests total) covering `fe5e_fpos_set` OA exit/restore round-trips, `fe5e_compute_dual_stage_pos` continuous staging + cliff/corner-cliff/flier cases, Maribelle's 3-reactor Dash OA chain + reaction spending + lethal-KO partner reset, melee elevation guards, Chapter 5 Round-1 opening priority, deferred Turn-1 aggro probing, and obstacle-/terrain-/chokepoint-shadow-blocking continuous danger fields.

## 2026-12-21 — Native Overworld Map-Battle Opportunity Attacks (+ Hit/Kill EXP), AI Lethal-OA Survival Scaling & Kite Double-Attack Fix (104 Active Hooks)

- **Native Overworld Map-Battle ("Animations Off") Opportunity Attack Clash + Hit/Kill EXP (`f_002CB4E8` hook #104, `f_0016040C`, `f_003EEA6C`, `f_003EEEE0`, `include/fe5e_reactions.h`, `src/turn_order/fe5e_reactions.c`, `src/hooks/fe5e_reaction_hooks.c`, `src/hooks/fe5e_action_hooks.c`, `src/hooks/fe5e_combat_trace_hooks.c`):**
  - Replaced silent/instant Opportunity Attack HP subtraction with Awakening's **real Overworld Map-Battle ("Animations Off") sequence** (`MapBattle::Create` `f_00199178` + `MapBattle::Init` `f_002CB4E8`):
    - **`f_002CB4E8` (`MapBattle::Init`):** Forces Overworld Map-Battle mode (`flags |= 0x01`) regardless of the player's global animation setting and suppresses boss pre-battle speech (`flags &= ~0x2000`), delivering native camera pan, floating **Map HP Bars**, actor lunge, weapon swing SFX, Hit/Crit sparks (`命中`/`必殺`) or Miss, camera shake, red sprite flinch, floating 3D damage numbers, smooth 24-frame HP bar drain, clean death fade + defeat quote + Pair-Up unpair + grid cleanup (`Unit::Kill`), AND **100% native Hit EXP vs. Kill EXP + Pair-Up 50% EXP Share + Weapon EXP + Level-Up screen** (`ExpProc` `f_001987C8` / `f_002EAFA4`)!
    - **`f_003EEA6C` & `f_003EEEE0`:** Enforces authentic 5e single-strike OA rules during OA battles — melee range `1`, strictly `1` strike by Side 0 (no Brave double, no Dual Strike), `0` strikes / `CANNOT_COUNTER` on Side 1, while keeping full 5e 1d20 attack rolls, damage dice, and Pair-Up passive / 50% EXP Share intact.
    - **Yield-safe Proc VM sequencer (`Fe5eOaBattleSeq` + `fe5e_reactions_dispatch_oa_step`):** In `MapSeqMind::Dispatch` (`f_0016040C`), temporarily places the mover's visual `MapActor` & `g_fpos` at the OA exit point (without mutating logical `Unit + 0x90/+0x91` or `MapInfo + 0x52`), rewinds `MapSeqMind` Proc `script_pc` (`proc + 0x08`) by `-0x14` bytes, and directly tail-calls `f_00199178(ctx)` (100% `3dsrecomp` `EXIT_BUDGET`/`EXIT_SVC` yield-safe). On completion, chains any additional OAs along the path, cancels the mover's planned action cleanly if killed, or restores `MapMind` and continuous destination if the mover survived.
- **AI Lethal-OA Survival Scaling (`include/fe5e_ai_free_move.h`, `src/movement/fe5e_ai_free_move.c`, `src/hooks/fe5e_free_move_hooks.c`):**
  - Added `oa_avg_dmg` per target (computed from the reactor's live 5e `fe5e_compute_damage_profile().avg_dmg` against the moving AI unit) and summed expected OA damage across provoked reactors in `count_path_oa_provocations()`.
  - Critically wounded AI units (`hp <= oa_exp_dmg`) now incur a heavy `-140` suicide-OA penalty and clear `best_attack_is_kill` (preventing a `2 HP` Myrmidon from suiciding through Chrom's OA), while healthy Skirmishers (`hp > oa_exp_dmg`) can still risk a non-lethal OA (with `-22` partial chunk scaling when `oa_exp_dmg * 2 >= hp`) to confirm a kill on a low-HP backliner.
- **Fixed Base-Class AI `AI -> Kite` Double-Attack Bug (`src/hooks/fe5e_free_move_hooks.c`, `src/hooks/fe5e_action_hooks.c`):**
  - Root-caused the double-attack in `work/logs/session_20261221_134325.jsonl` where a base-class Myrmidon (`actions_max = 1`) attacked Chrom twice in one turn: after Attack #1, `AI -> Kite` kept `HAS_ACTED = 0`, its kite pass found no 0-OA kite spot (`FE5E_AI_PLAN_NONE`), and clearing `mind + 0x07 = 0` + `fe5e_actions_clear_unit_state(u)` skipped `f_00160034` without setting `HAS_ACTED = 1`, allowing `MapSeqAI` to grant a fresh full turn after the next enemy acted.
  - Applied a 3-layer fix: (1) set `HAS_ACTED` (`Unit + 0x94 |= 0x01`) whenever `fe5e_free_move_plan_ai_turn` returns `FE5E_AI_PLAN_NONE` on a `kite_only_pass` or `ai_followup` pass; (2) suppress `fe5e_free_move_unit_wants_post_attack_kite` immediately when not Disengaged and already inside an active melee reactor's OA ring; (3) hard-guard `f_003C5414` so any AI unit with `actions_left == 0` outside an explicit kite pass immediately marks `HAS_ACTED = 1` and ends its turn.
- **Tests:** Added Test 31 in `tests/test_rules5e.c` verifying lethal-OA avoidance vs. healthy Skirmisher OA risk-taking and `Fe5eOaBattleSeq` multi-trigger / lethal-abort state transitions.

## 2026-12-21 — BG3 Tactical AI Personalities, AI Disengage, Post-Attack Kiting & OA Boundary Fix (103 Active Hooks)

- **BG3 Tactical AI Personalities (`enable_ai_personalities = 1`, `include/fe5e_ai_free_move.h`, `src/movement/fe5e_ai_free_move.c`):**
  - Auto-classifies every Enemy & Ally AI unit into one of **6 BG3 tactical archetypes** (`fe5e_ai_classify_personality`) directly from Awakening's 83 `JobData` classes and live loadout, plus a **Boss / Commander** discipline modifier:
    - **`Vanguard`** *(Fighter, Barbarian, Mercenary, Hero, Berserker, Cavalier, Paladin, Taguel, Manakete)*: Stands and fights, actively closes into player Archers/Mages/Healers for a **Melee Pinning bonus (`+10`)** to lock them with Threatened `DIS` + OA threat.
    - **`Bulwark`** *(Knight, General, Great Knight, Conqueror, Grima)*: Anchors choke points & cover terrain (`+5.0` Forts/Forests), locks down exposed backliners, and never retreats from melee.
    - **`Marksman`** *(Archer, Sniper, Bow Knight)*: Strongly avoids Threatened `DIS` (`-28`), actively climbs for **per-vantage BG3 High Ground (`+2`, `+12` score)** while avoiding Low Ground (`-9`), targets soft/wounded units, proactively uses **AI `Disengage`**, and **kites with leftover Split Movement** after firing.
    - **`Arcanist`** *(Mage, Dark Mage, Sage, Sorcerer, Dark Knight, Valkyrie)*: Hunts **High Ground (`+10`)**, gets an **Armor-Breaker bonus (`+9`)** for melting high-AC (`>= 14`) Knights/Generals with C-rank+ Save Spells, uses **AI `Disengage`** when pinned, and repositions with leftover Split Movement.
    - **`Skirmisher`** *(Myrmidon, Swordmaster, Thief, Assassin, Trickster, Pegasus/Falcon/Dark Flier, Wyvern/Griffon)*: High OA-ring avoidance (`-30`), hunts squishy backliners (`+8.5`) & finishers (`+12` kill bonus), uses **Disengage** when critically wounded (`<= 45% HP`), and performs **0-OA hit-and-run** with leftover Split Movement.
    - **`Support`** *(Cleric, Priest, Troubadour, Dancer)*: Extreme melee-ring avoidance (`-30` Threatened, `-32` OA), proactive **Disengage**, and stays safely tucked back.
- **BG3 AI `Disengage` & Post-Attack Split Movement Kiting (`fe5e_actions_ai_consume_v2`, `fe5e_action_hooks.c`, `fe5e_free_move_hooks.c`, `fe5e_reaction_hooks.c`):**
  - **AI `Disengage` (`FE5E_AI_PLAN_DISENGAGE`):** When a Marksman/Arcanist/Support (or critically hurt Skirmisher) starts pinned inside an active player OA ring without a clean shot or kill, it spends 1 Action on **`DISENGAGE`** (cyan overworld toast, genuine OA immunity via `fe5e_reactions_on_mind_dispatch_ex` now checking `fe5e_actions_is_disengaged()` for all factions) to escape cleanly. Promoted **Master-Class** ranged units (`actions_left == 2`) choose a safe vantage still in weapon reach and immediately chain **`Disengage` → `2ND ACTION!` clean shot**!
  - **Post-Attack Split Movement Kite (`FE5E_AI_PLAN_KITE`):** After attacking with `>= 1.25u` remaining Split Movement, Marksmen/Arcanists/Skirmishers/Supports take a single 0-OA **`REPOSITION`** step out of melee threat or onto High Ground/cover (guarded by `ai_kited` so it never loops).
  - Enabled Beaststone/Dragonstone (`wtype 6/7`) weapon collection in `fe5e_free_move_plan_ai_turn`, added `"personality"` to `"ai_free_move_plan"` JSONL logs, and added the `enable_ai_personalities` hot-reload toggle in `src/core/fe5e_debug.c` and Studio Tab 2 (`scripts/fe5e_studio.py`).
- **Continuous OA Polyline Dead-Band Fix (`src/turn_order/fe5e_reactions.c`):**
  - Fixed a subtle boundary crack in `fe5e_reactions_find_oa_triggers()` where a densely sampled `0.14u` free-movement trail vertex landing inside the `[r, r + 0.02]` epsilon band could exit a melee ring without firing an Opportunity Attack; persistent `was_inside` tracking across the full polyline now guarantees 100% consistent OA triggers for both players and AI.
- **Tests:** Added Test 30 in `tests/test_rules5e.c` covering class auto-classification, High Ground climbing, Marksman Disengage vs. Vanguard Stand & Fight, Master-Class `Disengage → 2nd Action`, Vanguard Pinning, Arcanist Armor-Breaker, and Post-Attack Split Movement Kiting.

## 2026-12-21 — Battle Prep Select Units Swap & Map Bounds Corruption Fix (103 Active Hooks)

- **Fixed Battle Prep Swap + `Select Units` Stranded Unit & Camera/Cursor Lock (`f_001784C4`, `f_002C44A8`, +1 hook -> 103 active hooks):**
  - **Root Cause (verified via Ghidra decompilation of `f_002C44A8` `MapSortie::ApplySelection` and `f_002F712C` `MapGrid::Rebuild`):**
    1. Awakening stores selectable deployment slots at `MapDeploy + 0x18[0..cnt-1]` (disjoint from locked `0x1000` units such as Chrom, who have their own starting tile counted separately in `f_003FC044`). When our free-placement `f_001784C4` hook allowed swapping a selectable unit (e.g. Sumia) with Chrom, Chrom moved onto a `MapDeploy + 0x18` slot while Sumia moved onto Chrom's non-`MapDeploy` tile.
    2. Returning to **Select Units** to un-deploy Sumia and re-deploy Vaike freed Chrom's non-`MapDeploy` tile while leaving all `cnt` `MapDeploy + 0x18` slots occupied. `f_002C44A8` found zero free deploy slots and left Vaike at `(-1, -1)` (`0xFF, 0xFF`) in the top-left corner of the map.
    3. `f_002C44A8` then called `f_002F712C(MapInfo + 0x52)`, which computed `(int8_t)-1 | ((int8_t)-1 << 5) = -1` and wrote Vaike's `slot_id` (`~9`) out-of-bounds into **`MapInfo + 0x51` (`max_z`)**, overwriting the chapter's bottom playable map boundary (`21 -> 9`), snapping Awakening's camera (`f_00267F60`) into the top half, and trapping our cursor (`f_002DC7F4`) above `z = 9`.
  - **Fix:**
    - Added pure-C deploy-slot bijection helpers `fe5e_prep_find_deploy_slot()`, `fe5e_prep_sync_locked_move()`, and `fe5e_prep_repair_locked_conflicts()` in `include/fe5e_free_move.h` & `src/movement/fe5e_free_move.c`.
    - Updated `f_001784C4` (`src/hooks/fe5e_free_move_hooks.c`) so swapping or free-moving a `0x1000` locked unit (e.g. Chrom) onto a `MapDeploy + 0x18` slot swaps that slot coordinate to the locked unit's vacated tile, preserving 100% free movement for Chrom & all allies while keeping `MapDeploy + 0x18` strictly disjoint from locked units; snapshotted initial chapter Deployment Zone tiles (`g_prep_zone_snap`) so the glowing zone footprint never shrinks; kept `fm_prep_find_logical_tile` inside Deployment Zone tiles first; and marked the minimap dirty immediately on swap/place.
    - Added yield-safe hook `f_002C44A8` (`MapSortie::ApplySelection`, registered in `hooks.json`): pre-repairs any locked-unit slot conflict before vanilla slot assignment, guards & restores `MapInfo + 0x4E..0x51` playable bounds, clears stale `g_fpos` for benched Force 3 units, rescues any stranded Force 0 unit as a belt-and-suspenders fallback, and gently separates newly deployed units if their tile center overlaps a free-placed ally.
    - Added Test 29 in `tests/test_rules5e.c` reproducing the exact Chapter 5 Sumia↔Chrom swap + Sumia→Vaike `Select Units` flow.

## 2026-12-21 — Master / Promoted Class 2nd Main Action (Player & AI, 102 Active Hooks)

- **Promoted / Master-Class 2nd Main Action (`enable_promoted_extra_action = 1`):**
  - Any unit in a Master / Promoted class (`JobData + 0x00` bit `0x08` `ID_上級職` or `fe5e_job_is_promoted()`) now begins each turn with **`2 Main Actions`** (`actions_max = 2`, `actions_left = 2`) alongside `1 Bonus Action`, `1 Reaction`, and full Split Movement.
  - **Player Master Classes** (e.g., Frederick, or any unit promoted via Master Seal) can Attack twice (returning doubling!), Attack → Move → Attack a second target, Dash → Attack, Heal → Attack, or Attack → Disengage.
  - **Mid-Battle Master Seal Promotion (`fe5e_actions_sync_max_actions`):** Using a Master Seal on the battlefield immediately upgrades `actions_max` from `1 -> 2` and grants the `+1` extra Action on that same turn.
  - **Exploit-Free Pair-Up `Switch` (`fe5e_actions_transfer_switch_ex`):** Preserves exact `actions_spent` across Master ↔ Base class Switches (so switching from a Master Class who spent 1 Action to a Base Class yields `0` Actions left, and switching back restores the Master Class's remaining 2nd Action).
  - **Overworld HUD (`fe5e_initiative_hooks.c`):** Top-left resource strip shows **`ACT2`** / **`ACT1`** / **`act0`** for Master-Class units (bright emerald-gold at `2/2`, green at `1/2`, dim gray at `0/2`).
  - **Multi-Action Enemy & Ally AI (`fe5e_actions_ai_consume_ex`, `fe5e_action_hooks.c`, `fe5e_free_move_hooks.c`):**
    - Generalized `fe5e_actions_on_phase_begin(ctx, faction)` across all 3 factions (`0/1/2`) so Enemy & Ally Master-Class units start every turn with `2 Actions`.
    - Master-Class AI units spend 1 Action per Attack / Staff / Dash and remain active (`HAS_ACTED = 0`, floating gold **`"2ND ACTION!"`** toast) while retaining their exact remaining Split Movement (`fe5e_actions_get_remaining_mov_f` + `f_002CD408` clamp during `g_in_ai_think`), allowing promoted enemies/bosses to **double a target**, **hit → move → hit another target**, or **Dash → Attack** cleanly with a 4-step safety cap and zero Wait loops.
  - Added 6 unit test scenarios in `tests/test_rules5e.c` and a hot-reload toggle in Studio Tab 2 (`scripts/fe5e_studio.py`).

## 2026-12-21 — BG3 High/Low Ground (`+2 / -2` Ranged) & OA/Threatened Consistency Fixes (102 Active Hooks)

- **BG3 High Ground (`+2`) / Low Ground (`-2`) on Ranged Attack Rolls (`enable_5e_high_ground = 1`):**
  - Added `fe5e_compute_elevation_mod()` (`include/fe5e_rules.h`, `src/rules5e/fe5e_combat.c`) with threshold `FE5E_HIGH_GROUND_THRESHOLD = 0.85u` (`~1.28m`, ignoring organic flat-ground ripples while triggering cleanly on Awakening's stairs, hills, ledges, and `2.0u` fortress walls).
  - Samples the **walkable ground terrain layer** (`fe5e_free_move_sample_ground_y` -> `sample_map_height(..., use_ground_layer=true)`), keeping flying units 100% BG3-authentic: fliers do **not** get a free permanent `+2` over flat plains, only when perched on actual elevated terrain/cliffs/walls.
  - Applies exclusively to **ranged attack rolls** (Bows, Spell Attack Tomes, and thrown Javelins/Hand Axes beyond `1.50u` melee reach) — never to melee swings or Saving Throw spells.
  - Wired through `BattleCalc::GetHit`, `FinalizeForecast`, live 1d20 strike execution, Battle Forecast Line 3 tags (`HI+2` / `LO-2` + new `THRT` tag so Threatened Disadvantage is always explicit on the forecast card), continuous AI scoring (`fe5e_free_move_hooks.c`), JSONL telemetry (`"elev_mod"`), and Studio Tab 2 toggle & log formatting (`scripts/fe5e_studio.py`).
- **OA & Threatened Consistency Fixes (`fe5e_reactions.h`, `fe5e_reaction_hooks.c`, `fe5e_free_move_hooks.c`):**
  - Unified `FE5E_REACH_MELEE_STD` to **`1.50f`** (exact match with `FE5E_MELEE_INTERACT_REACH = 1.50f`), removing the `0.05u` edge gap between melee attack reach and OA/Threatened rings.
  - Updated `fe5e_reactions_is_unit_currently_threatened` and `fe5e_reactions_is_attack_threatened` (`include_dormant = true`) so walking right up to a dormant/un-aggro'd melee hostile still properly imposes Threatened `DIS` on ranged attacks, while keeping dormant enemies' OA rings hidden until they join Initiative.
  - Fixed AI OA-avoidance weapon type check in `fm_unit_melee_threat_radius` (`wtype == 5` Staff -> `wtype == 6 || wtype == 7` Beaststone/Dragonstone with `min_r == 1`).
  - Added unit tests in `tests/test_rules5e.c` covering unified `1.50u` reach and High/Low Ground `+2 / -2 / 0` attack resolution.

## 2026-12-21 — 360° Free Tactical Camera Sprite Anchoring Fix (102 Active Hooks)

- **Eliminated Sprite & HP Bar Displacement Under 360° Yaw Rotation & Pitch Tilt (`f_003F0E48`, +1 hook -> 102 active hooks):**
  - Root-caused via Ghidra decompilation of `f_003D0E7C` (`MapActor::Draw`), `f_003F4914` (`MapArrow::Draw`), `f_003F0E48` (`MapCamera::UpdateSpriteParams`), and `f_0041EF4C` (static init of `0x00505D00`): Awakening adds a hardcoded world-space `Vec3(0.0, 0.0, +0.375)` (`0x00505D00` / `0x004604B4`) plus `cam + 0x438..0x440 = (0, lerp(+0.25, -0.0625), 0)` to every actor's 3D position before projecting to screen space. While that fixed `+0.375` world `+Z` offset shifts feet slightly screen-down at default `yaw = 0°, pitch = -50°`, rotating the camera 360° orbited every sprite + HP bar in a `0.75u`-diameter circle away from its ground reticle, and pitching low (`-18°..-45°`) floated sprites behind their reticles (`+0.25 / tan(|pitch|)`).
  - Added pure-C `fe5e_cam_compute_sprite_offset()` (`include/fe5e_camera.h`, `src/camera/fe5e_camera.c`), computing a camera-aligned offset `Delta = 0.12 * Bh + 0.25 * V` along the live camera's horizontal-back vector `Bh` and view ray `V = -cam_fwd` (subtracting `0.375f` from `cam+0x440` to cancel the hardcoded world `+Z`), guaranteeing **0.00u sideways drift** across all 360° yaw, **constant floor-contact foot anchoring** across all pitch angles (`-18°..-80°`), and positive vertical terrain clearance so sprites never clip underground.
  - Hooked `f_003F0E48` (`MapCamera::UpdateSpriteParams`, yield-safe) and synchronized post-`f_003CE914` in `src/hooks/fe5e_camera_hooks.c`, keeping all live units, ghost/prep preview sprites, HP bars, and overhead support icons tightly aligned to their ground reticles at every camera rotation and pitch angle.
  - Added 40-angle yaw × pitch + degenerate top-down mathematical invariant tests in `tests/test_rules5e.c`.

## 2026-12-21 — Gridless Battle Prep Deployment Zone, Healer Rings, Live Target Indicators & OA KO Polish (101 Active Hooks)

- **Gridless Battle Prep Formation Placement (`f_001784C4`, +1 hook -> 101 active hooks):**
  - Enabled the gridless Free Circular Cursor and suppressed floor grid / square brackets / white glove / blue deployment squares (`MapRender + 0x08`) during pre-battle Formation placement (`*(MapSeqState + 0x3C) == 3`).
  - Replaced individual blue deployment tiles with ONE smooth, unified glowing cyan-blue **Deployment Zone** (`draw_prep_deployment_zone`, rounded-tile SDF union via terrain-height-aware Marching Squares covering the exact area of the chapter's deployment tiles with zero interior seams).
  - Hooked `f_001784C4` (`MapSeqHuman::OnConfirmPrep`) so players can pick up any deployed unit (with a live translucent marching preview sprite + Movement/Attack/Heal reach rings following the cursor), cleanly swap with another unit, or drop them freely anywhere inside the Deployment Zone while enforcing `0.72u` unit body separation, passable terrain, and clean `MapInfo + 0x52` / `g_fpos` persistence into Turn 1.
- **Healer Staff / Healing Range Rings (`fm_unit_staff_range_euclid` in `src/hooks/fe5e_free_move_hooks.c`):**
  - Added dynamic emerald-green **Healing / Staff Range Rings** via `f_002E6C94` (`1.50u` for Heal/Mend/Recover, `Mag/2` Euclidean for Physic/Rescue/Fortify), respecting 5e Action Economy (`actions_left` for standard staves, `bonus_actions_left` for Bonus-Action Physic), across Idle Hover (`rem_mov + staff_r`), Ghost Move Mode (outer max healing reach + live standing healing ring), and Stationary Unit Command / Staff Target Select.
- **Live In-Range Target Indicators While Moving & Standing (`draw_in_range_target_indicators`):**
  - While steering the Ghost (and while stationary in the Unit Command Menu), every enemy currently inside continuous weapon range lights up with a pulsing **crimson lock ring + 4 glowing cardinal reticle ticks**, and every wounded ally inside healing staff range lights up with a pulsing **emerald-green lock ring + 4 cardinal cross ticks**—matching `MapTarget::Build` 100% so you know the exact instant a target is in reach without guessing.
- **Opportunity Attack Hit VFX, World-Space KO Toasts & Clean Lethal Cleanup (`fe5e_reaction_hooks.c`, `fe5e_initiative_hooks.c`):**
  - Verified from `session_20261221_010956.jsonl` line 1381 that Sully's instant disappearance was a lethal Knight OA (`d20=19+7=26 vs AC 14`, `14/14 dmg`, `HP 14 -> 0`) whose damage toast vanished on the exact same frame `f_002F5338` freed `Sully->actor`.
  - Upgraded `Fe5eActionToast` with world-space fallback snapshots (`fe5e_hud_push_world_toast`, 2.4s duration) so **`"OA KO! -X HP"`** / **`"OA CRIT KO -X!"`** remains prominently floating right over the impact spot even when lethal; added native 3D map hit/crit impact VFX (`f_002EB5F0` `"命中"` / `"必殺"`); and fixed lethal OA cleanup to unpair any backline Pair-Up partner (`f_002EB77C`) and clear `MapInfo + 0x52 / +0x452` cleanly with zero ghost tiles.

## 2026-12-21 — Continuous Targeting Reticles & Player Max / Standing Attack Range Rings (100 Active Hooks)

- **Pinned Enemy & Player Targeting Reticles Directly Under Targeted Units (`f_003F2A3C`, `fe5e_free_move_post_map_render`, `snap_cursor_to_unit`):**
  - Updated `f_003F2A3C` (`MapCursor::JumpToTile`) to resolve the targeted unit from active `MapTarget` entries first, then primary (`MapInfo + 0x52`) and mirror (`MapInfo + 0x452`) grids, and snap to its live continuous `(wx, wz)` position (`fm_get_live_unit_pos`, including live walking `MapActor` coordinates).
  - Suppressed the player's idle circular cursor (`draw_circle_cursor`) during active `MapSeqTargetSelect` and Enemy/Ally AI phases (and stopped `snap_cursor_to_unit` in `fe5e_initiative_hooks.c` from enabling `cursor + 0x38 |= 0x02` for AI units), eliminating stray tile-snapped cursor circles.
  - Added continuous target-selection matching in `draw_target_rings` (matching cursor target `(cursor + 0x14/0x18)` so Left/Right target cycling highlights the exact targeted unit) and added a pulsing **Enemy/Ally AI Active Target Reticle** locked directly under the targeted unit's continuous feet whenever an enemy targets a unit for an Attack or Staff.
- **Player Max Attack Reach & Standing Attack Range Rings (`f_003F4914`, `fe5e_free_move_post_map_render`):**
  - Added `fm_unit_attack_range_euclid()` using the exact same `fe5e_fe_range_to_max_euclidean()` / `fe5e_fe_range_to_min_euclidean()` bounds as `MapTarget::Build` and `BattleInfo + 0x178` (automatically respecting spent Actions via `fe5e_actions_get_hud_state()` and drawing an inner minimum-range ring for Bow-only units).
  - **Idle Hover:** Hovering a Player/Ally unit now shows both its cyan Movement Ring (`rem_mov`) and outer crimson **Max Attack Reach Ring** (`rem_mov + max_atk_r`), or its **Standing Attack Range Ring** if stationary (`rem_mov <= 0.25u`) with Action left.
  - **Move Mode (`f_003F4914`):** Shows the outer crimson **Max Attack Reach Ring** (`budget + max_atk_r`) around the anchor PLUS a live **Standing Attack Range Ring** centered on the Ghost's current position as you steer or stand still.
  - **Stationary & Ready to Attack (Unit Command Menu & Attack Target Select):** Keeps a crisp pulsing **Standing Attack Range Ring** centered directly on where your character is standing (updating live if you `Switch` Pair-Up leads in the menu!) so it's immediately obvious who you can reach and hit.

## 2026-12-21 — Free Movement Bug Fixes: Stationary OA, Pair-Up Switch Grid Snap & Bottom-Screen Portraits (100 Active Hooks)

- **Fixed Phantom Opportunity Attack When Waiting In-Place (`fe5e_free_move_prepare_confirm`, `f_0016040C`):**
  - Pinpointed why pressing `Wait` without moving while standing inside an enemy's melee reach (e.g., Robin at continuous `(4.27, 10.01)` on logical tile `(4, 9)`) provoked an Opportunity Attack: `fe5e_free_move_prepare_confirm` computed `pref_tx = floor(4.27) = 4, pref_tz = floor(10.01) = 10` even with `arc_len == 0.00`, writing a phantom 1-tile South step into `MapMove`, and `f_0016040C` fell through from `has_fm_trail && fm_npts >= 2` to the legacy tile-grid OA fallback `fe5e_reactions_on_mind_dispatch`.
  - Fixed `fe5e_free_move_prepare_confirm` to preserve `(start_tx, start_tz)` with zero dummy steps whenever `arc_len <= 0.05u`, and updated `f_0016040C` so a Free Movement dispatch (`has_fm_trail == true`) with `< 2` waypoints never falls back to the legacy tile-grid OA decoder.
- **Fixed Pair-Up `Switch` Snapping Units Back to the Integer Tile Grid (`fe5e_fpos_copy`, `fe5e_free_move_on_pair_switch`, `f_001DB77C`, `f_002F729C`, `f_0016040C`):**
  - Pinpointed why switching lead between Chrom and Frederick snapped the pair to the integer grid center: `f_0015F368` swaps lead/partner and calls `f_002F729C(new_lead->actor, 1)` -> `f_002CB3F0`, where `g_fpos[new_lead]` still held the partner's stale pre-Pair-Up tile, causing `fe5e_fpos_sync_or_get` to reset both units to `(tx + 0.5, tz + 0.5)` (and the redundant post-hook overwrite in `f_002F729C` also stripped `f_002CB3F0`'s `±0.25u` Pair-Up partner offsets).
  - Added `fe5e_fpos_copy()` and `fe5e_free_move_on_pair_switch()` to mirror continuous `(wx, wz)`, logical `(tile_x, tile_z)`, and pending undo state across both Pair-Up partners on move confirmation, dispatch, `f_001DB77C` (`UnitedChange::Decide`, now also yield-safe via persistent `g_switch_post`), and `f_002F729C` pre-hook, while removing the redundant `f_002F729C` post-hook position overwrite.
- **Fixed Frozen Bottom-Screen Unit Portraits (`f_00177040`, `f_00177850`, `f_001608E0`):**
  - Decompiled `f_002EB31C` (`MapHUD::ShowUnitCard`) -> `f_001F42A8` -> `f_002EF970` (`FaceSprite::LoadFromUnit`) and traced the root cause: `f_001F42A8` writes `hud->unit = new_unit` first, then reads `face/<name>.bclim.lz` from RomFS via `svcSendSyncRequest` (`EXIT_SVC`). Calling `f_002EB31C` inside `fm_call_guest()` swallowed `ctx->exit = EXIT_SVC`, aborting the RomFS portrait load mid-flight while leaving `hud->unit` updated so portraits froze on the first loaded unit (e.g., Robin).
  - Converted all `f_002EB31C`, `f_00177ED4`, `f_002DBC98`, `f_002DC4F4`, and `f_002EAB40` invocations in `f_00177040`, `f_00177850`, and `f_001608E0` into native yield-safe tail-calls directly on `ctx` so RomFS portrait/UI/voice `EXIT_SVC` yields complete seamlessly.
- **Regression Tests (`tests/test_rules5e.c` Section 28):** Added unit tests covering `fe5e_fpos_copy()` across Pair-Up `Switch` (including pending undo state) and stationary single-point OA safety.

## 2026-12-21 — Pillar 3 Slice 3.3: Pure Continuous Euclidean AI Navigation, Targeting & Positioning (100 Active Hooks)

- **Pure-C Continuous Euclidean AI Engine (`include/fe5e_ai_free_move.h`, `src/movement/fe5e_ai_free_move.c`):**
  - Replaced legacy grid/Manhattan enemy & ally AI movement and attack decisions with a genuine continuous-space tactical AI engine operating in the exact same Euclidean coordinate system as the player (`fe5e_fe_range_to_min_euclidean` / `fe5e_fe_range_to_max_euclidean` inverse-matched to `fe5e_euclidean_to_fe_range`).
  - **Sub-Cell Weighted Dijkstra + Any-Angle String-Pulling (`0.50u` nav mesh):** Navigates smoothly around walls, cliffs, rivers, difficult `2×` terrain, and hostile `0.72u` body-blocking discs with straight diagonal & curved corner-cutting trails (zero 90° tile zig-zags).
  - **Exact Euclidean Attack Vantage Selection & 5e Tactical Scoring:** Evaluates every live hostile and equippable weapon against continuous `[r_min, r_max]` annuli (e.g., `<= 1.47u` melee, `<= 2.32u` Hand Axe / Tome, `<= 3.32u` Bow), scores matchups with real 5e hit%/damage/kill priority, avoids **BG3 Threatened Disadvantage** for ranged attacks (naturally stepping outside `1.45u` melee reach to throw Hand Axes, cast Tomes, or shoot Bows), and avoids provoking **Opportunity Attacks** along the path.
  - **Continuous Pursuit, Smart BG3 Dash & Smooth Mission Paths:** When no target is within true Euclidean reach (e.g., Sully standing `7.46u` from a `5.0 + 2.35 = 7.35u` Hand Axe Fighter), smoothly advances or executes a single-pass continuous `2×` BG3 Dash straight toward the target instead of committing a broken 0-strike attack; also smooths special AI missions (Healers, Thieves, Rally, Escape) with continuous string-pulled paths.
- **Full AI Hook Pipeline (`f_003C5414`, `f_0021E404`, `f_001608E0`, `f_0016040C`, +2 hooks -> 100 active hooks):**
  - **`f_003C5414` (`AIThink::Execute`, now yield-safe via persistent `g_ai_think_ptr`):** Delegates Combat/Pursuit/Stationary-Boss/Tethered-Sentry turns to `fe5e_free_move_plan_ai_turn()` while preserving native chapter `AI_AC_*` triggers and special missions.
  - **`f_0021E404` (`MapSeqAI::BuildMovePath`) & `f_001608E0` (`MapSeqMind::MoveActor`):** Hand off clean minimal step lists without legacy BFS or L-path ambush traps (`mind_id = 0x18`) and animate even sub-tile same-cell continuous AI repositions smoothly through `ProcMoveCommon::Tick` (`f_0038F680`).
  - **`f_0016040C` (`MapSeqMind::Dispatch`):** Commits continuous world positions, updates continuous target-facing vectors, and evaluates **BG3 Opportunity Attacks** along exact continuous AI polylines for ALL factions (Player, Enemy, and Ally).
- **Unified Euclidean Combat Distance, Danger Zones & Aggro Checks (`f_003EEA6C`, `fe5e_free_move_hooks.c`, `fe5e_initiative_hooks.c`, `fe5e_action_hooks.c`):**
  - Fixed `f_003EEA6C` to skip abstract AI combat simulations (`bflags & 0x04` from `f_002E6628`) while applying true continuous Euclidean `BattleInfo + 0x178` uniformly to **both Player and AI** real map combats.
  - Updated 3D Unified Danger Zone radii (`mov + fe5e_fe_range_to_max_euclidean(max_rng)`), Roll-on-Aggro stationary/sentry reach checks (`init_has_hostile_within_reach`), and Bonus-Action Physic checks to the exact same Euclidean metric, with full unit test coverage in `tests/test_rules5e.c`.

## 2026-12-20 — Euclidean Combat Distance (`BattleInfo + 0x178`) & Rock-Solid Overworld UI Rendering (98 Active Hooks)

- **Fixed Off-Grid Euclidean Combat Range & Zero-Strike Glitch (`f_003EEA6C` in `src/hooks/fe5e_combat_trace_hooks.c`):**
  - Pinpointed why attacks allowed by Euclidean `MapTarget::Build` (e.g., Robin using `1–2` Wind at `2.22u` Euclidean / Manhattan `3`, or diagonal melee at `1.41u` / Manhattan `2`) showed `- / - / -` in Battle Forecast and executed **0 strikes** in combat: `f_003EECE4` wrote integer Manhattan distance into `*(int32_t *)(BattleInfo + 0x178)`, which `f_003EEA6C` (`BattleInfo::FinalizeForecast`) checked against `[weapon_min_range, weapon_max_range]`, zeroing `BattleSide + 0x2C` (`strike_count`).
  - Updated `f_003EEA6C` (now yield-safe with persistent `static uint32_t g_eea6c_info_ptr`) to recompute `BattleInfo + 0x178` at entry using the exact same `fe5e_euclidean_to_fe_range()` and `fe5e_free_move_get_unit_world_pos()` as `MapTarget::Build`, ensuring Battle Forecast, Battle Resolution (`BattleCalc`), Counter checks, and AI combat evaluation all agree 100% on continuous Euclidean range.
- **Eliminated Overworld UI Text Flickering Permanently (`f_002F501C` / `f_002F4F4C` / `f_002F4FB0`):**
  - Decompiled `f_002F501C` (`FUN_002d9b08`), `f_002F4F4C` (`CommitBatch`), `f_002D9A8C` (`AllocDynamicVerts`), and `f_002F4FB0` (`SetLayer`), uncovering **three compounding render bugs**:
    1. **`f_002F501C` is `Render::BeginNewBatch`, NOT `FlushBatch`!** Calling `f_002F501C()` right before `f_002F4E70()` (`PopState`) at the end of `draw_3d_oa_threat_circles`, `f_003F4914` (`MapArrow::Draw`), and `fe5e_free_move_post_map_render` allocated an uncommitted, uninitialized ghost batch at `batches[count - 1]`. The very next `f_002F4F4C()` (inside `draw_overworld_turn_numbers`) carved vertices from that uninitialized ghost batch, giving overworld HUD text zero/garbage vertex capacity and causing flickering/missing text. Removed all 3 spurious pre-`PopState` calls.
    2. **Missing Topmost 2D UI Layer in `draw_overworld_turn_numbers`:** Added `f_002F4FB0(0xFFFFFFFFu)` (`SetLayer(0xFFFF)`) and matched Awakening's exact `f_003F5FA0` sequence (`PushState -> Font::Begin -> Font::SetStyle -> BeginNewBatch -> SetPass(1) -> SetLayer(0xFFFF) -> ... -> CommitBatch` and `Font::End -> PopState`).
    3. **16,384-Vertex (`0x4000`) Dynamic Pool Budget Protection:** Upgraded `draw_unified_danger_blob()` (`STEP = 0.70f`, `MAX_G = 48`, `SEGS = 44`) with **terrain-height-aware horizontal run-length coalescing** for full-inside (`m == 15`) cells, slashing Danger Zone fill vertices by **~8–10×** so global Danger Zone + OA circles + cursor + overworld fonts never exhaust Awakening's `0x4000` per-frame vertex pool.

## 2026-12-20 — Euclidean Targeting, Target-Square Removal, Ambush End-Turn Fix & HUD Yield Restoration (98 Active Hooks)

- **Restored Overworld Turn Numbers, HUD & Floating Toasts (`f_001C3850` in `src/hooks/fe5e_initiative_hooks.c`):**
  - Replaced stack-local `bool is_entry` in `f_001C3850` (`ProcMapRender::Draw`) with persistent `static bool g_map_render_in_progress` so `draw_overworld_turn_numbers` (Turn Order badges, `RND # | YOUR TURN`, `ACT / BNS / RCT / MOV`, `OA!` warnings, and floating `OPP. ATTACK! / OA -X HP` toasts) no longer gets skipped whenever `__orig_f_001C3850` yields on `EXIT_BUDGET` / `EXIT_SVC`.
  - Updated `pick_hud_action_unit()` to query `fe5e_free_move_get_hovered_unit()` first so hovering off-grid units immediately updates the Action HUD strip.
- **Eliminated Forced End-Turn (`mind_id = 0x18`) Collision Trap (`f_002DACB8`, +1 hook):**
  - Pinpointed the exact cause of clicking near/between enemies dumping a unit straight into End Turn (`mind_id = 24`): `f_00177ED4` calls `f_002DACB8` -> `f_003D9B10` to walk our dummy L-shaped `MapMove` step list and tripped on enemies sitting on an intermediate grid corner tile even when our curved trail walked cleanly around them.
  - Hooked `f_002DACB8` (`MapMove::CheckAmbushCollision`) to return `0` for armed, already-validated Free Movement trails, and checked both occupancy grids (`MapInfo + 0x52` and `+0x452`) in `fe5e_free_move_prepare_confirm`.
- **True Continuous Euclidean Targeting (`f_002DD5D4` `MapTarget::Build`, +1 hook -> 98 active hooks):**
  - Added pure C range mapper `fe5e_euclidean_to_fe_range()` (`<= 1.50u` / `2.25m` -> range `1` for melee & adjacent interactions, `ceil(d - 0.35)` for ranged weapons & staves) with full unit tests in `tests/test_rules5e.c`.
  - Hooked `f_002DD5D4` (`MapTarget::Build`) to evaluate **Attack (`0x03`), Staff (`0x04/0x1B/0x1C`), Pair Up (`0x10`), Trade (`0x06`), Talk (`0x02`), Dance (`0x0C`), and Transfer (`0x12`)** using true continuous Euclidean distance against `Fe5eFreePosTable` — units standing diagonally within melee reach (`<= 1.50u`) now immediately get `Attack`, `Pair Up`, `Trade`, `Heal`, etc.!
- **Eliminated Remaining Green/Red Square Target Tiles (`MapRender + 0x0C` + 3D Target Rings):**
  - Suppressed `MapRender + 0x0C` (`puVar4[3]`) continuously in Free Movement mode (outside Battle Prep), removing the green Pair-Up/Trade/Heal squares and red Attack squares completely, and rendered clean pulsing **3D glowing target circles** directly under active `MapTarget` units (crimson for Attack, emerald-green for ally interactions, cyan for Separate).
  - Filtered `actor_pos_snap_detected` telemetry to ignore actively walking units (`actor+0x24 & 2`).

## 2026-12-20 — Root Grid Detachment: Gridless Free Circular Cursor, True Floor Grid Removal & Off-Grid Snap Fix (96 Active Hooks)

- **Root Floor Grid Removal (`GameConfig + 0x0C` via `f_003F3F44` + `f_003F7738`):**
  - Disassembled `f_003F7954` (`MapGrid::Build`) and `f_003F3F44` (`MapModel::UpdateMaterials`) to find the exact source of the black interior floor grid lines: Awakening renders the floor grid as a dedicated 3D terrain shader material layer (`param_1+8 & 2`) whose alpha is updated every frame from `*(uint8_t *)(*0x004D5E0C + 0x0C)` (`GameConfig->GridOpacity`), while `f_003F7738` only draws the outer map border.
  - Enforced `*(GameConfig + 0x0C) = 0x00` whenever `enable_free_movement` is active (saving & restoring original opacity if toggled off, and fixed `fe5e_playground_hooks.c` which had forced `0xFF`), completely removing both interior floor grid lines and outer border grid lines on every map.
- **True Gridless Free-Roaming Circular Cursor (`f_002DC7F4`, `f_00177C50`, `f_003F2A3C`, +3 hooks -> 96 active hooks):**
  - **`f_002DC7F4` (`MapCursor::Tick`):** Replaced Awakening's tile-snapping `f_003F232C`/`f_003F2760` + bracket-snapping update with smooth, camera-relative continuous analog & D-Pad cursor motion (`~7.0 u/s`, `12.2 u/s` fast-move, zero snapping on stick release), clamped smoothly to playable map bounds and directly driving `f_002CC4A8` camera follow.
  - **`f_003F1808` & `f_003F2AC4` (`DrawBrackets` / `DrawGlove`):** Always hide the 4 square blue corner brackets and floating white glove in Free Movement mode (outside Battle Prep), replacing them with a responsive **3D terrain-hugging Circular Cursor + center reticle pip** (warm ivory-gold on ground, glowing cyan over ready allies, silver-blue over acted allies, crimson over enemies).
  - **Continuous Proximity Idle Hover & Selection (`f_00177040` + `f_00177C50` + `f_003F2A3C`):** Hovering and pressing `A` now resolve units by Euclidean proximity (`r <= 0.52u`) against authoritative continuous coordinates in `Fe5eFreePosTable`. Suppressed Awakening's square blue/red hover grid (`MapRender + 0x0C`) for **all** hovered allies and enemies, replacing it with clean 3D circular movement/attack range previews; `L`-button cycling and turn-start cursor snaps now land on each unit's exact continuous `(wx, wz)`.
- **Root Fix for Post-Walk Character Grid Snapping (`fe5e_fpos_sync_or_get`):**
  - Pinpointed the exact bug causing characters to snap back to tile centers after walking: on the frame between `OnConfirmTile` (`fe5e_fpos_begin_pending_move`) and `f_0026DC88` (`ProcMoveCommon` updating `Unit+0x90/0x91`), per-frame Danger Zone / OA queries called `fe5e_fpos_sync_or_get(unit, prev_tx, prev_tz)` which saw `e->tile_x != prev_tx` and overwrote `g_fpos[unit]` back to `(prev_tx+0.5, prev_tz+0.5)`—causing `f_002CB3F0` after walking to snap to `(dest_tx+0.5, dest_tz+0.5)`!
  - Fixed `fe5e_fpos_sync_or_get()` to return `(prev_wx, prev_wz)` without clobbering pending moves (covered by a new regression test in `tests/test_rules5e.c`), and added lightweight `calcpos_after_walk` / `actor_pos_snap_detected` JSON telemetry to verify zero snapping in-game.

## 2026-12-20 — Pillar 3 Slice 3.1 Polish: Gridless Map (`f_003F7738`), Unified Blobbed Danger Zone, Shadow-Actor Ghost & Off-Grid Persistence (93 Active Hooks)

- **Clean Floor Grid Removal (`f_003F7738` `MapGrid::Draw`, +1 hook -> 93 active hooks):**
  - Replaced the misidentified `*0x004D5670 + 0x12` byte (which actually disabled Layer 5 unit sprites) with a clean, non-mutating hook on `f_003F7738` (`MapGrid::Draw`) that cleanly hides Awakening's square floor grid & map-border lines whenever `enable_free_movement` is enabled—restoring all map characters and immediately activating our `f_003D0E7C` shadow-actor animated Ghost sprite.
- **Unified "Blobbed" Off-Grid Danger Zone (`draw_unified_danger_blob` + `*(MapInfo + 0xBA5C) & 1`):**
  - Reads Awakening's authoritative Danger Zone (`X`) toggle bit directly at `*(MapInfo + 0xBA5C) & 1` (verified in `f_002DC4F4`) so the unified Danger Zone stays visible even after clicking a player unit to move.
  - Merges all active enemy threat discs (`R = mov + max_weapon_range`, or `max_weapon_range` only for `SID_移動禁止` immobile bosses) into **one single uniform translucent purple-magenta Danger Blob** using clipped Marching-Squares SDF fill (zero double-blending) framed by an analytical circle-arc union outer perimeter (zero overlapping interior rings).
  - Clicking an enemy (`A` -> `Unit+0x94 & 0x8000`) or hovering an enemy in idle browse isolates that specific enemy with a crisp crimson outer attack-reach circle and subtle amber inner movement circle.
- **Shadow-Actor Animated Translucent Ghost (`f_003D0E7C` -> `fe5e_free_move_on_actor_drawn`):**
  - Draws the translucent (`alpha = 0xB0`) cardinal-walking Ghost sprite directly through Awakening's native `MapActor::Draw` (`__orig_f_003D0E7C`) pipeline at continuous `(ghost_x, gy, ghost_z)` with moving flag `0x02` (cleanly hiding duplicate HP bars/icons).
- **True Off-Grid Walk/Persistence & Map-Bound Clamping (`f_002CB3F0` + `f_002F729C` + `draw_3d_ground_ring`):**
  - Fixed the pre-walk pending-revert race with a `!g_walk.walk_finished` guard so confirmed curved walks complete smoothly and stay planted off-grid across menus/combat/turns (preserving Pair-Up offsets and Command Menu B-cancel undo).
  - Clamped 3D ground rings cleanly to playable map bounds (`MapInfo + 0x4E..+0x51`) with height-delta clamping so range rings never spike into out-of-bounds border pits.
- **Silky Non-Clipping Curved Fire Emblem Ribbon (`draw_3d_curved_fe_ribbon`):**
  - Added 3 passes of Laplacian centerline smoothing, curvature-clamped + forward-monotonic edges, 3 adjacent zero-overlap feathered glow + shimmering core strips, a start anchor disc, and arrowhead termination kissing the ghost's circular foot rim.

## 2026-12-20 — Pillar 3 Slice 3.1: Steerable Ghost + Glowing Curved FE Ribbon + Off-Grid Movement in Meters (91 Active Hooks)

- **Pure C Continuous Free Movement Engine (`include/fe5e_free_move.h`, `src/movement/fe5e_free_move.c`):**
  - Built an authoritative off-grid unit position table (`Fe5eFreePosTable`) with pending-move B-cancel undo and automatic external tile-move resync (warp/event/spawn).
  - Implemented the **Steerable Ghost + Curved Trail Engine** (`Fe5eGhostState`) in meters (`1.0` world unit = `1.5 m`, so `Mov 5 = 7.5m`, `Mov 6 = 9.0m` BG3 standard, `Mov 8 = 12.0m`): camera-relative analog steering, sub-stepped wall/enemy collision sliding (`0.72u` hostile body-blocking, free ally pass-through with confirm non-overlap check), real per-class terrain movement costs (`f_002ECB44` / `0x004D0C08`), **Awakening-style trail backtrack-rewind** (reversing over your trail cleanly trims it and refunds meters), and **hard leash** budget clamping.
- **Fire Emblem × BG3 In-Game Movement Hooks & 3D Visuals (`src/hooks/fe5e_free_move_hooks.c`, +6 hooks -> 91 active hooks):**
  - **`f_00177850` (`MapSeqHuman::TickMove`):** Replaces rigid tile-snapping movement preview with smooth off-grid analog ghost steering, live bottom-screen Terrain Boost updates (`0x002DD294`), smooth camera follow (`0x002CC4A8`), and clean suppression of the rigid blue tile grid.
  - **`f_003F4914` (`MapArrow::Draw`):** Renders all 4 terrain-hugging 3D visuals directly in Awakening's 3D world pass: (1) subtle translucent blue **Maximum-Range Ring** around the anchored unit, (2) **Glowing Curved Fire Emblem Cyan Arrow Ribbon + Arrowhead** with scrolling shimmer (tinting amber on `2×` difficult terrain and crimson-orange on OA-provoking trails), (3) pulsing **Circular Foot Ring** under the ghost (amber at `0.0m MAX` leash, red if overlapping a unit), and (4) Awakening's authentic **translucent marching Ghost sprite** (`alpha = 0xC4`) oriented in camera-relative 8-way/cardinal directions.
  - **`f_003F1808` & `f_003F2AC4` (`MapCursor::DrawBrackets` / `DrawGlove`):** Cleanly hide the square blue tile brackets and floating white glove while steering the ghost (restored immediately in idle map browse).
  - **`f_0038F680` (`ProcMoveCommon::Tick`) & `f_002F729C` (`MapActor::SyncPosFromUnit`):** Smoothly walk the real `MapActor` (and Paired-Up partner) along the exact recorded curved ghost trail with 8-way camera-relative walk animations, preserving off-grid `(wx, wy, wz)` across menus, combat, and turns while keeping `Unit+0x90/0x91` synced for legacy forts/chests/events.
- **Full Split Movement, OA & HUD Integration (`fe5e_actions.c`, `fe5e_action_hooks.c`, `fe5e_reaction_hooks.c`, `fe5e_initiative_hooks.c`):**
  - Added continuous `float mov_spent_f` Split Movement tracking (works seamlessly with Dash, Disengage, Attack -> remaining meters, and Pair-Up Switch).
  - Wired the live curved ghost trail directly into **3D red OA Threat Circles**, **`OA!` warning tags**, and committed Opportunity Attack resolution (`fe5e_reactions_on_mind_dispatch_ex`).
  - Updated top-left Action HUD to **`MOV X.X/Y.Ym`** (live-updating while steering) plus a crisp floating distance tag (`4.2m`, `4.2m 2x`, `0.0m MAX`, `BLOCKED`) above the ghost.
  - Added live toggle `enable_free_movement` (default `1`) in `Fe5eDebugConfig`, `scripts/fe5e_launcher.py`, and `scripts/fe5e_studio.py`, plus full unit tests in `tests/test_rules5e.c`.

## 2026-12-20 — BG3 World-Space Reactions & Opportunity Attacks + R3 Reset & Clean Sprite Facing (85 Active Hooks)

- **BG3 Reactions (1/Round) & Grid-Independent Opportunity Attacks (`include/fe5e_reactions.h`, `src/turn_order/fe5e_reactions.c`, `src/hooks/fe5e_reaction_hooks.c`):**
  - Built a pure continuous world-space polyline-circle exit detector (`fe5e_reactions_find_oa_triggers`) using 1.45-unit melee threat radii (`Sword`, `Lance`, `Axe`, `Stone` with `min_range == 1`; Bows/Tomes/Staves never provoke OAs), ready for Pillar 3 Free Movement with zero rewrite.
  - **1 Reaction Per Round (`RCT`):** Added a magenta **`RCT`** indicator right next to `ACT / BNS / MOV` in the top-left Action Economy HUD (`f_001C3850`); refreshes automatically on each unit's turn / new round.
  - **Live Movement Preview Warning:** While hovering a move path (blue arrow active), every enemy whose melee reach the path exits pulses a red **`OA!`** warning tag above their sprite along with an **`OA RISK! (Disengage)`** HUD banner.
  - **3D Ground-Hugging OA Threat Circles (`f_001C3850` / `f_002DE5CC`):** While moving a unit (before Disengaging), renders a 3D translucent red ground circle with a crisp solid red outline ring (`r = 1.45`u) around nearby active melee enemies directly in Awakening's 3D world pass—conforming naturally to the 360° free camera and pulsing brighter crimson-orange whenever your hovered move path would provoke that enemy.
  - **Pure BG3 Threatened Status (Ranged Disadvantage in Melee):** Any unit inside an active melee hostile's reach (`1.45`u) gets **`THRT`** on the HUD and suffers **Disadvantage** on ranged attack rolls (Bows, Tome spell attacks, and thrown Javelins/Hand Axes beyond melee reach; Saving Throw spells remain unaffected per BG3/5e PHB, and Advantage + Threatened cancel cleanly to Normal).
  - **BG3 Bow Range Rebalance (`enable_5e_bow_range = 1`, `fe5e_sync_bow_ranges`):** Patches live `ItemData` (`+0x23`/`+0x24`) so all standard Bows shoot **`1–3` range** and long-range Bows (Longbow, Double Bow, Towering Bow) shoot **`1–4` range**—letting Archers shoot point-blank with BG3 **Threatened Disadvantage** instead of being artificially locked out, while stepping out to 2–3 tiles for clean shots (Tomes kept at `1–2` until Pillar 3 continuous ft/m ranges & Spell Slots). Also fixed `max_range` reads (`+0x24`) in aggro/AI Dash range checks.
  - **Auto-Triggered 5e Opportunity Attacks (`f_0016040C` `MapSeqMind::Dispatch`):** Moving out of an active hostile's melee reach without **Disengage** resolves a full 5e attack roll (`fe5e_resolve_attack_with_mods`), faces the reactor toward the fleeing mover, applies HP damage with floating 3D-tracked **`OPP. ATTACK!`** / **`OA -X HP`** / **`OA CRIT`** / **`OA MISS!`** toasts, logs `"opportunity_attack"` JSON telemetry, and halts/defeats the mover at the exact exit point if dropped to 0 HP.
  - Added live toggle `enable_5e_reactions` (default `1`) in `Fe5eDebugConfig`, `scripts/fe5e_launcher.py`, and `scripts/fe5e_studio.py`, plus full unit tests in `tests/test_rules5e.c`.
- **Camera Polish — Instant R3 Reset & Non-Mutating Sprite Facing (`src/hooks/fe5e_camera_hooks.c`, +1 hook `f_003DD6EC` -> 85 active hooks):**
  - **R3 Click Instant Reset:** Pressing **`R3`** (`BTN_THUMBR`) immediately resets camera Yaw (`0°`), Pitch, and Zoom back to Awakening's canonical default view (`cam+0x420` / `cam+0x410`), leaving continuous Zoom cleanly on Hold **`R` Bumper (`BTN_TR`) + Right Stick Y**.
  - **Eliminated Stuck Unit Facing on Camera Orbit/Pitch:** Replaced guest `MapActor` RAM mutation in `f_003D0E7C` with a register-only leaf hook on **`f_003DD6EC`** (`UnitSprite::GetAnimFrame`), overriding `anim_id` (`r2`) and `frame` (`r3`) non-destructively so guest RAM is never corrupted across `EXIT_BUDGET` / GPU yields and units always display their true persistent world facing direction from any camera angle.

## 2026-12-20 — 360° Free Tactical Camera & Persistent Directional Unit Sprites (84 Active Hooks)

- **360° Free Tactical Camera (`include/fe5e_camera.h`, `src/camera/fe5e_camera.c`, `src/hooks/fe5e_camera_hooks.c`, +6 hooks -> 84 active hooks):**
  - **Smooth 360° Orbit, Pitch & Zoom (`f_003CE914` `Camera::UpdateMatrices`):** Hooks Awakening's native spherical orbit camera (`MapInfo+0x14`) with direct non-blocking Linux gamepad support (`/dev/input/js0..js3`, dynamic `JSIOCGAXMAP`/`JSIOCGBTNMAP` for Switch Pro, Xbox, DualSense, 8BitDo):
    - **Right Stick X / Y:** Smooth critically-damped **360° Yaw** orbit and **Pitch** tilt (`-80°` tactical overhead to `-18°` low-angle view).
    - **Hold `R` Bumper (`BTN_TR`) or `R3` + Right Stick Y:** Continuous smooth **Zoom In / Out** (`6.5` close-up to `32.0` wide strategic overview), with automatic near/far clip adjustment and sync with Awakening's native zoom button.
    - **Tap `R3` (Right Stick Click):** Smoothly re-centers back to default North orientation, pitch, and zoom.
  - **Camera-Relative Cursor Controls (`f_003F232C` `MapCursor::MoveAnalog`, `f_003F2760` `MapCursor::MoveDPad`):** Rotates Left Stick analog vectors by exact camera yaw and snaps D-Pad cardinal bits to the nearest 90° camera quadrant so pushing Up always moves forward into the screen.
  - **Persistent Unit World Facing & Camera-Relative 4-Way/8-Way Sprites (`f_00282144`, `f_003D0E7C`, `f_0014A94C`):**
    - Records every unit's persistent world facing direction from movement velocity (`f_00282144`) and action targets (`f_0016040C`)—laying the foundation for future flanking mechanics.
    - Translates idle (`0/2/3/5`), selected, and 8-way walking (`2..9`) map unit sprites into camera-relative orientation `(world_facing - cam_yaw)` during `MapActor::Draw` (`f_003D0E7C`) while keeping billboard alignment automatic.
    - Replaced Awakening's fixed world-Z sprite sort comparator (`f_0014A94C`) with true camera-forward depth sorting so foreground units always render cleanly in front of background units at all 360° angles.
  - Added live toggle `enable_free_camera` (default `1`) in `Fe5eDebugConfig`, `scripts/fe5e_launcher.py`, and `scripts/fe5e_studio.py`, plus full camera/input/facing unit tests in `tests/test_rules5e.c`.

## 2026-12-20 — Stationary Boss `SID_移動禁止` Initiative Exclusion & Default 5x HD Rendering

- **Battle Prep / Chapter-Transition Stale Initiative Cleanup (`src/hooks/fe5e_initiative_hooks.c`, `fe5e_playground_hooks.c`, `fe5e_combat_trace_hooks.c`):**
  - Wiped Initiative queue, action states, and toasts cleanly on `ChapterSeq::OnChapterClear` (`f_00153EA8`), `ChapterSeq::CheckSkipBattlePrep` (`f_00153504`), and whenever `ProcMapRender::Draw` (`f_001C3850`) detects Battle Prep mode (`MapSeqState+0x3C == 3`), and gated the Action HUD strip until combat Initiative has initialized—preventing previous-map Initiative rolls from appearing during Battle Prep or pre-battle cutscenes.
- **Dash Auto-Move & `f_00160034` Budget-Yield Persistence (`src/hooks/fe5e_action_hooks.c`):**
  - Fixed a `3dsrecomp` timeslice-yield bug in `f_00160034` (`MapSeqMind::FinishAction`): when Awakening's internal `MapGrid::RebuildDangerArea` (`f_002F712C`) exhausted `ctx->budget` on larger maps (e.g., Chapter 3), stack-local post-hook state was lost across the `EXIT_BUDGET` yield, skipping `g_dash_reselect_unit`, Galeforce-flag cleanup (`0x00180000`), `action_economy` logging, and post-action aggro checks.
  - Moved `f_00160034`'s post-hook state into persistent `static Fe5eFinishPostState g_finish_post` so Dash reliably transitions straight into Move mode, clears temporary Galeforce bits, logs, and triggers aggro checks even across multi-timeslice resumes.
- **Stationary Boss Aggro Exclusion (`src/hooks/fe5e_initiative_hooks.c`):**
  - Found the exact Awakening engine mechanism behind stationary bosses (e.g., Ch 3 **Raimi**, Ch 8 **Chalard**, Ch 9 **Campari/Gangrel**, Ch 10 **Mustafa**): their `Dispos` AI scripts are tagged `AI_AC_Everytime + AI_MV_NearestEnemy`, while `Dispos+0x10` bit `0x1000` sets **`SID_移動禁止`** (GameData bit 6 = `0x40` in `Unit+0x00 | PersonData+0x00 | JobData+0x00`, checked by `f_002EF8C0` in `f_002CABA0`) to pin their movement to `0`.
  - Updated `is_unit_combat_active()` and `probe_dormant_ai_units()` to detect `is_unit_no_move()` (`attr_lo & 0x40u`) alongside `AI_MV_Null`, keeping all `SID_移動禁止` bosses & sentries out of Initiative until a hostile enters their weapon attack range or damages them.
- **Default 5x Vulkan Resolution & HD Texture Pack (`scripts/fe5e_launcher.py`):**
  - Set Zakuro defaults to `resolution = 5`, `anisotropy = 16`, and `texture_packs = true`, symlinking the local Awakening HD texture pack (2,621 PNGs) into `work/dev_data/mods/00040000000A0500/textures`.

## 2026-12-20 — Manual Camp Catch-Up Level-Up (`[Y]` in Prep/Inventory/Units, 78 Active Hooks)

- **Manual BG3-Style Camp Catch-Up (`f_00192728` `MenuItem::OnYButton` & `f_003D7D8C` `Menu::Tick`, +2 hooks -> 78 active hooks):**
  - Replaced silent post-chapter auto-leveling with **manual on-demand Camp Training** outside of battle (in **Battle Prep -> Pick Units**, **Battle Prep / World Map -> Inventory**, and **Units List** — strictly blocked during active combat / in-battle Convoy).
  - Computes a live, save-safe, monotonic **Camp Catch-Up Floor** (`fe5e_calc_camp_train_floor`): excludes early promoted Jagen outliers like Frederick (`iLv 21`), takes the active main-squad top slice (`top min(8, max(4, (n+1)/2))`), and sets `floor = active_median - 2` (never auto-promoting past Lv 20/30).
  - **Live Stat Sheet Prompt:** Hovering any lagging unit outside of battle displays a crisp gold **`[Y]LvUp->X`** badge on their Bottom-Screen Unit Stat Sheet (`LR_STATUS_AVO`).
  - **Chained Native `ExpProc` Level-Ups:** Pressing **`Y`** chains Awakening's authentic native `ExpProc` (`f_002EAFA4`) level-by-level until the unit reaches the floor — rolling real stat growth odds per level, animating the EXP bar and `+1` green stat popups with character portraits & voice quotes, and popping native Skill Learned / 6th-skill swap prompts!

## 2026-12-20 — Pair-Up 50% Shared EXP & Chapter-Clear Camp Catch-Up (76 Active Hooks)

- **Pair-Up 50% Shared EXP (`enable_pairup_exp_share = 1`, `f_003CE670` `ExpProc::Init`, +1 hook):**
  - Paired-Up backline Player partners automatically earn **`50%`** of the Lead's combat/staff EXP (`fe5e_calc_pairup_shared_exp`), taking `max(native_dual_strike_exp, shared_exp)` so Dual Strikes never double-dip, and leaving adjacent non-paired allies untouched.
  - Smooth downward scaling when the partner's internal level (`displayed_lv + (promoted ? 20 : 0) + cumulative_lv`) exceeds the Lead's (`80%` at +1..2, `60%` at +3..4, `40%` at +5..7, `20%` at +8..11, `10%` at +12+) so early promoted units like Frederick (`iLv 21`) only get `+1 EXP` sitting behind Chrom rather than power-leveling.
  - Uses Awakening's native `ExpProc` dual-unit flow so **both EXP bars** and **Partner Level-Up / Skill Learned screens** render natively with zero custom UI hacks.
- **Chapter-Clear Camp Catch-Up (`enable_camp_catchup_exp = 1`, `f_00153EA8` `ChapterSeq::OnChapterClear`, +1 hook -> 76 active hooks):**
  - On chapter victory (Label 6 only), computes the surviving deployed squad's **median internal level** (`fe5e_calc_squad_median_level`, automatically filtering out early promoted Jagen outliers like Frederick `iLv 21` even on 2–3 unit maps while counting promoted units normally once the squad promotes) and sets a soft floor at **`Median - 2`**.
  - Any living Player roster unit (deployed or benched) below `Median - 2` gains up to **`+100 EXP`** (max 1 level per chapter, never overshooting `Median - 2` or auto-promoting past Lv 20/30), rolling authentic person+class stat growths (`f_0027D230`/`f_002EDEF4`/`f_002C48F8` + 2-retry pity) and unlocking class level-up skills (`f_002D0F14`).
- **Studio Controls & Telemetry:** Added live toggles in Tab 2 and `🤝 [PAIR EXP]` / `🏕️ [CAMP EXP]` entries in `scripts/fe5e_studio.py`.

## 2026-12-20 — 5e Weapon Proficiency Pacing (74 Active Hooks)

- **Balanced Combat WEXP (`f_003CDCD4` & `f_003CE188`, +2 hooks -> 74 active hooks):**
  - Hooked `ExpProc::ApplyLeadWeaponExp` (`f_003CDCD4`) and `ExpProc::ApplySupportWeaponExp` (`f_003CE188`, Dual Strikes) via `fe5e_scale_weapon_exp()` (`src/rules5e/fe5e_combat.c`):
    - **Weapons at E-rank (`WEXP < 15`, E → D):** Keep full **`+2`** (`+4` with Discipline) to avoid E-rank hell on new weapons/reclasses.
    - **Weapons at D-rank and above (`WEXP >= 15`, D → C → B → A):** Scaled to **`+1`** (`+2` with Discipline), matching Awakening's chapter/shop progression across multi-engagement 5e combat.
    - **Staves (Healers, type `5`):** Always keep full **`+2`** (`+4` with Discipline) at all ranks so healers stay viable.
    - Arms Scrolls, Barracks, and Event Tiles bypass `ExpProc` and remain untouched.

## 2026-12-20 — Dash Immediately Enters Move State (72 Active Hooks)

- **Seamless Dash-to-Move UX (`f_00177040` `MapSeqHuman::TickIdle`, +1 hook -> 72 active hooks):**
  - Selecting **`Dash`** from the Unit Command Menu now sets a one-shot `g_dash_reselect_unit` handoff in `f_00160034` (`MapSeqMind::FinishAction`).
  - On the very first `MapSeqHuman::TickIdle` (`f_00177040`) frame after `Dash` commits, the hook invokes Awakening's native `MapSeqHuman::SelectUnitAtCursor` (`f_00177C50` -> `Proc::GotoLabel(1)`), immediately opening the unit's newly doubled blue movement range without needing an extra click on the unit.
  - Pressing **B** cancels cleanly back to the idle map cursor at the post-Dash tile without rewinding Dash, and guards ensure it never fires if the unit has `0` remaining movement, left the map, or the phase is ending.

## 2026-12-20 — BG3 Roll-Initiative-on-Aggro & 5e Mid-Round Reinforcement Slot Rule (71 Active Hooks)

- **BG3 Roll-Initiative-on-Aggro (`initiative_aggro_only = 1` default, native `f_00272990` / `f_00271628` probing):**
  - Dormant / un-triggered enemies (`Unit + 0x35 == 0` with conditional `AI_AC_*` triggers like `AI_AC_AttackRange`, `AI_AC_BandRange`, `AI_AC_Area`, `AI_AC_Turn`, `AI_AC_Attacked`), **stationary throne/gate bosses (`AI_MV_Null` + `AI_MI_Null`, even when tagged `AI_AC_Everytime` like Ch 3 Raimi)**, and tethered `AI_MV_AttackRange` sentries stay **excluded from the Initiative queue** until a hostile enters their range or damages them—keeping your whole party's BG3 Linked Turns intact until combat actually starts.
  - Evaluates Awakening's own native `AI_AC_*` slot evaluator (`f_00272990(ai_think, 0)`) right after every action (`f_00160034`), on phase advance (`f_0039802C`, including `AI_AC_Turn` checks right after Turn counter increment on `new_round`), and on turn events (`f_003BCAC0` / `f_003BC0DC`). When a dormant enemy or pack wakes up (by range, damage, area, flag, or turn), it immediately rolls Initiative and pops a floating 3D **`JOINED!`** / **`JOIN (NEXT)`** overworld toast + `initiative_join` Studio log entry.
- **5e / BG3 Mid-Round Reinforcement & Aggro Slot Rule (`fe5e_init_sync_units_ex`):**
  - **Enemy / Ally reinforcements & newly aggroed packs:** Roll `1d4 + DEX` (or `1d20 + DEX`) immediately on arrival/aggro. If their roll is **higher** than the current active turn (missed their window this round), they enter with `acted = 1` (acting at the top of the **next** Round—eliminating unfair high-DEX instant ambush snipes); if their roll is **lower/after** the current turn, they slot into **this** Round (`acted = 0`) with visible turn numbers so you can react.
  - **Player Fairness:** Newly arrived Player reinforcements (e.g., Sully, Virion, Miriel) always enter with `acted = 0` so you can immediately move or Dash them to safety on arrival (while Separated partners from already-acted Pair Leads still preserve `acted = 1`).
- **Studio Toggle & Telemetry:** Added `initiative_aggro_only` checkbox in Tab 2 and live `⚔️ [INIT JOIN]` log formatting in `scripts/fe5e_studio.py`.

## 2026-12-20 — 1×/Turn Limit for Free Trade, Convoy & Transfer (71 Active Hooks)

- **Once-Per-Turn Free Sub-Action Cap (`f_001DBEB4`, `f_001DA8F4`, `f_001DAF88`, `f_001DB458`, +4 hooks -> 71 active hooks):**
  - Added `used_free_mask` (`0x02`=Trade, `0x04`=Convoy, `0x08`=Transfer) to `Fe5eUnitActionState`, captured from `MapMind + 0x0F` in `MapSeqMind::Dispatch`, `FinishAction`, and `UnitedChange::Decide`.
  - Hooked `mapUnitCommand::Trade`, `mapItemSubMenu::Trade`, `mapUnitCommand::Transporter` (Convoy), and `mapUnitCommand::UnitedTrade` (Transfer) `CheckUsability` to gray out (`return 2`) once used this turn—matching vanilla Fire Emblem's 1×/turn cap across Split Movement B-button exits and Pair-Up Switches (cannot Trade → B-exit → Trade again, or Trade → Switch → Trade again).
  - Cleanly resets on each unit's next turn / Round (and Dance refresh).

## 2026-12-20 — BG3 B-Button Menu Exit After Trade / Convoy / Switch / Transfer (67 Active Hooks)

- **Free-Action Menu Exit (`f_001DB8AC`, `f_001DB820`, +2 hooks -> 67 active hooks):**
  - In vanilla Awakening, once a unit executes an in-menu free action (`Trade`, `Convoy`, `Switch`, `Transfer`, `Equip`), `MapMind + 0x0F` becomes non-zero and `MapUnitCommandItem::Cancel` (`f_001DB8AC`) returns `0x400` (buzzer), trapping the player in the command menu until they Attack/Item/Wait.
  - Hooked `f_001DB8AC` and `f_001DB820` (`MapUnitCommand::OnCancel`) so pressing **B** after any committed Free sub-action exits cleanly via `FE5E_CUSTOM_MENU_EXIT` (`FE5E_COST_FREE`): commits the unit's current tile and movement walked so far, preserves all remaining Split Movement, Action, and Bonus Action, snaps the cursor back onto the unit, and emits a subtle `TRADE (FREE)` / `CONVOY (FREE)` / `TRANSFER (FREE)` toast.
  - Pressing **B** *before* committing (`MapMind + 0x0F == 0`) still rewinds movement normally, and explicitly choosing **`Wait`** still ends the unit's turn immediately.

## 2026-12-20 — Fix: Chapter 2 Enemy Turn Skipped / GPU-Watched FCRAM Write Guard (65 Active Hooks)

- **Root Cause Found in Live Logs (`latest.jsonl` `seq 16..18` + `live_units.json`):**
  - After Frederick (`0x153D0550`) Paired Up onto Robin (`0x153D0330`) in Chapter 2, `f_0039802C` (`AdvancePhase`) selected `ENEMY (0x153D1210)` and `apply_active_group_mask` un-masked that enemy (`0x100`), **yet `MapStatus + 0x08` stayed `0` (`PLAYER`)**, causing `f_003BC0DC` (`DispatchPhase`) to enter `MapSeqHuman` instead of `MapSeqAI` (so enemies stood still while the player could press "End Turn" to skip the enemy's turn).
  - **Exact Technical Cause:** Zakuro/3dsrecomp clears `ctx->write_pages[p]` to `NULL` on GPU-cached FCRAM/Linear RAM pages so CPU writes trap through `ctx->host->write*` to invalidate the PICA200 texture/buffer cache. All 6 mod hook files guarded writes with `ctx->write_pages[p] != NULL`, which **silently dropped `wr8(ctx, ms + 0x08u, 1)`** whenever `MapStatus` landed on a GPU-watched FCRAM page (such as after Chapter 2's Pair-Up tutorial UI allocation)!
- **Fix Applied Across All 6 Hook Modules (`fe5e_initiative_hooks.c`, `fe5e_action_hooks.c`, `fe5e_combat_trace_hooks.c`, `fe5e_playground_hooks.c`, `fe5e_unit_bridge.c`, `fe5e_text_hooks.c`):**
  - Updated every `*_writable()` guard to allow mapped readable RAM pages at `addr >= 0x004B6000` (`.data`/`.bss`/Heap/Stack/FCRAM, strictly excluding read-only `.text`/`.rodata`) when `ctx->host != NULL`, letting `mem_write8/16/32` safely route through `ctx->host->write*` even when `write_pages[p]` is `NULL`.
  - Mirrored vanilla `MapStatus + 0x09` sync and added a `MapStatus + 0x08` write-verification check in `f_0039802C`.
  - Verified Pair-Up absorption into a non-active ally with a new unit test in `tests/test_rules5e.c` (Frederick Pairs Up onto Robin → Enemy acts next → Robin still gets her own normal turn later in Round 1).

## 2026-12-20 — Pillar 4c: BG3 Dash, Disengage & Enemy AI Dash / Bonus-Action Potions (62 Active Hooks)

- **Native Unit Command Menu Injection (`f_0030071C`, `f_001DBCF0`, `f_001DBCD8`, `f_001DBC68`, 4 new hooks -> 62 active hooks):**
  - Injects authentic BG3 **`Dash`** (*Action*: doubles movement speed `+max_mov` for this turn) and **`Disengage`** (*Action*: sets `disengaged = 1` so movement won't provoke Opportunity Attacks) directly into Awakening's native `mapUnitCommand::MapUnitCommand` right before **`Wait`**, with native UTF-16LE names, help tooltips, grayed-out state once Action is spent, and smooth path walk + immediate active return via `Fixed::Decide` (`f_001DBE10`).
  - Top-Screen HUD now renders live **`MOV X/Y DASH`** (bright cyan) or **`MOV X/Y SAFE`** badges right alongside `ACT` / `BNS`.
- **BG3 Enemy & Ally AI Actions (`enable_ai_bg3_actions = 1`, `f_003C5414` + `f_002CD408`, 64 active hooks):**
  - **Up-Front Smart Single-Pass AI Dash:** Hooked `f_003C5414` (`AIThink::Execute`) and `f_002CD408` (`Unit::GetMov`) so enemies decide whether to Dash **before walking** (eliminating stop-and-go pauses) using `fe5e_ai_should_dash()` (healthy melee enemies at mid-range `[Mov+2..2*Mov+2]` sprint `2× Mov` in ONE smooth continuous move without attacking; ranged Archers/Mages only Dash if far outside shooting staging `[Mov+Rng+4..2*Mov+Rng+2]`; wounded enemies, far backliners, unarmed units, and stationary bosses move normally).
  - **AI Bonus-Action Potions:** Enemies/Allies that drink a Vulnerary/Concoction (`mind_id = 0x05`) spend their Bonus Action and keep their Action to follow up with an Attack or Dash on the same turn.
- **Post-Action Switch Lock (`f_001DB6D0`, 65 active hooks):**
  - `Switch` (`UnitedChange`) remains **Free** before committing your Action (so players can freely compare who should lead), and becomes **grayed out (`return 2`)** once your Action is spent—preventing "attack with squishy lead → free Switch to tank lead" cheese.
- **Floating 3D Overworld Action Indicators (`f_001C3850`):**
  - Renders live 3D-tracked floating labels (`DASH!`, `DISENGAGE`, `ITEM (BNS)`, `PHYSIC (BNS)`, `RALLY (BNS)`, `PAIR UP (BNS)`, `CHEST/DOOR/VISIT (BNS)`, `TALK (FREE)`) right above both Player and Enemy units as they act, plus a compact top-right last-action pill (`ENEMY: DASH!`, `ACT: ITEM (BNS)`).
- **Playtest Refinements & Fixes (`50ae71a`, `cb3c4b4`):**
  - Defaulted `actions_manual_end_turn = 1` (BG3 Keep-Active while any Action, Bonus Action, or Movement remains; auto-ends once all three hit `0`) with automatic cursor snap back onto the still-active unit.
  - Added 3-layer Round/Turn reset (`FinishAction` clear + `AdvancePhase` `new_round` wipe + `DispatchPhase` player-turn begin) so Round 2+ turns always reset to fresh `ACT=1, BNS=1, MOV=full`.

## 2026-12-20 — Pillar 4b: BG3 Action, Bonus Action & Split Movement Economy (58 Active Hooks)

- **Pure-C Action Economy Engine (`include/fe5e_actions.h`, `src/turn_order/fe5e_actions.c`):**
  - Tracks per-unit `1 Action`, `1 Bonus Action`, `1 Reaction` (reserved for Phase 2), and terrain-adjusted **Split Movement** (`mov_spent / max_mov`) per turn, with seamless Pair-Up **Switch** resource transfer and Dance refresh support.
  - **Command Cost Classification:**
    - **Action:** `Attack`, `Dance`, non-Physic `Staff` (*Heal, Mend, Recover, Fortify, Rescue, Ward, Hammerne, Goddess, Kneader*).
    - **Bonus Action:** `Physic` (*5e Healing Word*, Item ID `135`), `Item -> Use` (Potions, Tonics, Stat Boosters, Seals), `Rally` (`Cheer`), `Chest`, `Door`, `Visit`, and `Pair Up`.
    - **Free:** `Switch` (`UnitedChange`, preserves spent Action/Bonus/Mov across lead swap), `Transfer`, `Trade`, `Convoy`, `Talk`, and `Item -> Equip / Sort / Discard`.
    - **Ends Turn:** `Wait` (`Fixed`), and `Separate` (ends both units' turns per FE cost, with an experimental Studio toggle `separate_is_bonus_action` to test Bonus Action separation).
- **MapSeqMind, Split Movement & Command Menu Hooks (`src/hooks/fe5e_action_hooks.c`, 15 new hooks -> 58 active hooks):**
  - Hooked `f_0016040C` (`MapSeqMind::Dispatch`) to snapshot unit, `mind_id`, `item_id`, and exact terrain move cost before execution (immune to broken staves/consumed potions).
  - Hooked `f_00160034` (`MapSeqMind::FinishAction`) to consume Action/Bonus/Mov and borrow Awakening's native Galeforce branch (`0x80000`/`0x100000`, immediately restored) so units stay active with zero gray-sprite flash while resources remain, plus **Smart Auto-End** (auto-ends when Action=0, Mov=0, and no usable Bonus Action exists—or optional BG3 Manual End Turn).
  - Hooked `f_002E65DC` (`MapRange::CalcUnitRange`) for genuine **Split Movement** (`remaining_mov` override) and hiding misleading red Attack / green Staff tiles once Action/Bonus are spent.
  - Hooked `f_00177ED4` (`MapSeqHuman::OnConfirmTile`) to block quick-click Attack/Dance/Pair-Up/Staff bypasses when the required resource is spent.
  - Hooked all 10 unit command & submenu usability gates (`f_001DC1D4` Attack, `f_001DBD0C` Dance, `f_001DB8F4` Staff, `f_0018714C` per-slot Staff list, `f_001DA1C0` Item Use, `f_001DBC34` Rally, `f_001DB2FC` Chest, `f_001DB9B4` Door, `f_001DBFFC` Visit, `f_001DC308` Pair Up) to **gray out (`return 2`)** unavailable commands, plus `f_001DB77C` (`UnitedChange::Decide`) for Switch state transfer.
- **Top-Screen HUD, Studio & Tests:**
  - Added live color-coded **`ACT` | `BNS` | `MOV X/Y`** indicator strip directly beneath `RND # | YOUR TURN` in `f_001C3850` (`ProcMapRender::Draw`) and amber `#+` overworld badges for partially-acted units in Linked Turns.
  - Added 3 hot-reload Studio Tab 2 toggles (`enable_5e_actions`, `actions_manual_end_turn`, `separate_is_bonus_action`), `🟢 [5E ACTION]` / `🟠 [5E BONUS]` / `🆓 [5E FREE]` log formatting, and comprehensive Action Economy unit tests in `tests/test_rules5e.c`.

## 2026-12-20 — Pillar 4: BG3 Individual & Linked Initiative Turn Order, Counterattack Removal & Overworld Turn Numbers

- **BG3 Initiative Engine (`include/fe5e_initiative.h`, `src/turn_order/fe5e_initiative.c`):**
  - Authentic **BG3 `1d4 + DEX (SPD) Mod`** initiative rolled at chapter start (plus hot-reload Studio flip-flop to tabletop 5e **`1d20 + DEX Mod`**).
  - **BG3 Linked / Shared Turns:** Adjacent same-faction units in the Initiative order act together in one shared turn (toggleable via `initiative_linked_turns`).
  - Deterministic tie-breakers (`Score -> Raw SPD -> Player > Ally > Enemy`), automatic dead/stowed/Pair-Up-back pruning, fresh rolls for reinforcements & Creative Mode spawns, and **1-Turn-Per-Pair-Per-Round** Pair-Up continuity (transferring queue slot & `acted` state across **Switch** and marking newly **Separated** units `acted=1` for the current Round so Switch→Wait never grants a second move).
- **MapSeq & Phase Loop Hooks (`src/hooks/fe5e_initiative_hooks.c`, 10 new hooks -> 40 active hooks):**
  - Hooked `f_003BCC04` (`MapSeq::PhaseBegin`), `f_003BC0DC` (`MapSeq::DispatchPhase`), `f_0039802C` (`MapStatus::AdvancePhase`), `f_003BC120`/`f_003BC758` (phase/turn banner suppression), `f_003BC398`/`f_003BC6A8` (once-per-Round terrain heal/hazard), and `f_003BC270`/`f_003BCAC0` (once-per-`(Round, Faction)` Turn Event & Reinforcement guard so arriving allies like Virion/Sully and enemy reinforcements never duplicate).
  - Increments Awakening's chapter Turn Counter once per full BG3 Round and respects chapter turn limits (`MapStatus + 0x0C`).
- **Global Automatic Counterattack Removal (`disable_counterattacks = 1`, `src/hooks/fe5e_combat_trace_hooks.c`):**
  - Sets Awakening's native `NO_COUNTERATTACK` battle flag (`info + 0x180 |= 0x100`) and `CANNOT_COUNTER` side flag (`info + 0xBC + 0x1C |= 0x08`) + guarantees `Side 1 times = 0` (`info + 0xBC + 0x2C = 0`) in `f_003EEA6C` so automatic counterattacks never execute, animate, or consume weapon durability (preserving Dual Strike/Guard and leaving room for future counter/reaction skills).
- **Overworld Turn Order Numbers (`f_001C3850` `ProcMapRender::Draw` + `f_002F502C` `Camera::WorldToScreen`):**
  - Projects every live unit's 3D `MapActor` position to 2D Top-Screen pixels and draws color-coded turn badges right next to each unit (`1*`/`2*` gold for active Linked Turn, sky-blue Player, coral-red Enemy, mint-green Ally, `-` gray for acted) plus a compact top-left `RND # | YOUR TURN/ENEMY/ALLY` label so identical Risen enemies are immediately distinguishable on the map.
- **Bug Fixes Verified from Live Ch. 1 Playtest:**
  - **Falchion / Radiant `2× VULN` on Risen:** Fixed live RAM offset for Risen Army ID from `PersonData + 0x3C` to **`PersonData + 0x44 == 9`** (`+0x08` RAM header offset), so Falchion & Book of Naga now trigger `2× VULN` (`2–16` base, crimson `VULN` tag) on all Ch. 1/2/Skirmish Risen.
  - **Consumable Potion Dice Rolls (`f_002EBEF4` & `f_002EC198` in `code091.c`, 43 active hooks):** Hooked `MapSeqItem::ApplyHealPotion` (`f_002EBEF4`) and `Unit::ApplyItemEffect` (`f_002EC198`) so Vulneraries (`2d4+2`, `4–10 HP`) and Concoctions (`4d4+4`, `8–20 HP`) roll live 5e dice instead of reading flat `10`/`20` from `ItemData + 0x28`, updating the green popup, HP bar, unit HP, and Studio `💚 [5E HEAL]` log.
- **Studio, Launcher & Tests:** Added 5 Pillar 4 hot-reload controls in Studio Tab 2, `🎲 [INIT]` turn-order log formatting, Creative Mode live Initiative resync in `fe5e_unit_bridge.c`, and comprehensive Pillar 4 unit tests in `tests/test_rules5e.c`.

## 2026-12-19 — Live 5e Pair-Up Preview (`f_001FE5B8`), Character Sheet 5e Stats & `Mess::Find` Item Descriptions

- **Live 5e Pair-Up Preview (`f_001FE5B8` in `code047.c`, 30 active hooks):** When selecting **Pair Up** and hovering an ally *before* committing, renders 2 crisp lines right under the Pair-Up stat box showing the exact **5e Partner Role & Passive** (`5e [Healer C]: +1d4 Bless`, `5e [Heavy None]: +1 AC`, `5e [Vanguard B]: +1d4 Dmg`), the lead unit's **before→after 5e AC** (`AC 14->16`), and exact **Dual Strike / Dual Guard %** (`DS 30% DG 10%`).
- **Full 5e Unit Character Sheet (`f_001F1428`):** Displays clean base dice in **`Atk`** (`1d8`), live **`+Atk` / `DC##`** in **`Hit`**, exact **`Crit%`** in **`Crit`**, and live **5e AC** in **`Avo`** — plus tapping any of the four pops open Awakening's native tooltip with the full live 5e breakdown!
- **`Mess::Find` (`f_00303060`) Item Help Hook:** Switched from `f_00300A10` to `f_00303060` so direct `ItemData::GetHelp` (`f_002B3F04`) calls display live 5e weapon & healing descriptions when clicking items.

## 2026-12-19 — Pillar 1 Slice 1.10 Complete: BG3 / 5e Healing Staves & Potions (`f_002B3510`)

- **5e Healing Dice Rolls (`enable_5e_healing`, `f_002B3510` in `code081.c`, 29 active hooks):**
  - Hooked `Unit::GetHealPower` (`f_002B3510`), which drives **both** Healing Staves and Consumable Potions:
    - **Heal (`133`):** `1d8 + MAG Mod` (*Cure Wounds*) | **Mend (`134`):** `2d8 + MAG Mod` | **Physic (`135`):** `1d6 + MAG Mod` (*Healing Word*) | **Recover (`136`):** `3d8 + MAG Mod` | **Fortify (`137`):** `2d6 + MAG Mod` AoE (*Mass Cure Wounds*) | **Kneader (`142`):** `1d4 + MAG Mod` | **Goddess Staff (`138`):** Full Heal.
    - **Vulnerary (`152`):** `2d4 + 2` (*BG3 Potion of Healing*, `4–10 HP`) | **Concoction (`153`):** `4d4 + 4` (*Greater Healing*, `8–20 HP`) | **Elixir (`154`):** Full Heal.
  - Forecast & AI callers receive expected average; live Staff casts and Potion uses roll live 5e dice and log `💚 [5E HEAL]` in Studio Tab 2.
- **In-Game Descriptions & Tests:** Added `Mess::Get` (`MIID_H_*`) 5e healing dice descriptions for all 10 healing staves/potions, Studio Tab 2 `Slice 1.10` toggle, and unit tests.

## 2026-12-19 — UI Dice Display Polish: Bottom-Screen Forecast & Unit Stat Sheet `Atk` Dice Rolls + Forecast Teardown Fix

- **Bottom-Screen Battle Forecast (`f_002E169C`, `LR 0x002E1750`):** Now displays the exact 5e weapon dice expression (`1d8+2`, `1d8`, `1d8+3d6+2`, `1d8+1d4+2`) for **both** Player and Enemy (with crimson/slate-blue `VULN`/`RES` tinting) instead of a plain range or static integer.
- **Bottom-Screen Unit Stat Sheet `Atk` (`f_001F1428` in `code044.c`, `LR 0x001F1A48`, 28 active hooks):** Hooked `f_001F1428` to capture the inspected `Unit*` and resolve its equipped weapon (`ItemData` via `0x002F55AC` stride `0x38`, plus live Pair-Up boosts), rendering the equipped weapon's live 5e dice roll (`1d8+2`) directly in the **`Atk`** stat slot instead of a static integer.
- **Fixed Last-Frame Static Number Flash Before Combat:** Preserved the last valid `g_top_fc` / `g_bot_fc` entries across closing/teardown frames when Awakening clears `BattleInfo` (`proc+0x350`) right as you confirm combat, eliminating the 1-frame flash of the static integer.

## 2026-12-19 — Pillar 1 Slice 1.9 Complete: BG3-Proportional HP Pools (`60%`) & Speed-Double Removal (`SPD >= +5`)

- **BG3-Proportional Max HP Scaling (`hp_scale_pct = 60`, `f_002F3AC0` in `code093.c`, 27 active hooks):**
  - Hooked `Unit::GetMaxHp` (`f_002F3AC0`) to scale Max HP pools to `60%` of Awakening values by default (`20 HP → 12 HP`, `24 HP → 14 HP`, `80 HP → 48 HP`), clamping live `Unit + 0x8F` (Current HP) cleanly without altering permanent `Unit + 0x84` save data.
  - Snaps early-game battles down from 4–5 rounds to snappy 1–2 round BG3/FE exchanges and restores normal WEXP / Support / Chip XP progression speed.
- **Disabled `SPD >= +5` Follow-Up Doubling (`disable_spd_double = 1`, `f_003EEA6C`):**
  - Located Awakening's sole `SPD >= +5` follow-up calculation (`0x003EEC94` in `f_003EEA6C`) writing `BattleSide + 0x2C` (`times = 2`) and `BattleSide + 0x1C |= 0x40`.
  - Forces single attacks (`times = 1`, clears `0x40`) while keeping **Brave** weapons intact, preparing cleanly for BG3 Actions / Bonus Actions & Extra Attack choice in Pillar 4.
- **Studio & Tests:** Added hot-reload **`Max HP Scale (%)`** spinbox (`25–100%`) and **`Disable SPD >= +5 Double Attacks`** checkbox in Studio Tab 2 + Slice 1.9 unit tests.

## 2026-12-19 — Pillar 1 Slice 1.8 Complete: Spell Saving Throws (`DEX`/`WIS` Half-on-Save) & 5e Damage Type Resistances/Vulnerabilities

- **Spell Saving Throws (`enable_5e_saves`, `src/rules5e/fe5e_combat.c`, `src/hooks/fe5e_combat_trace_hooks.c`):**
  - Separated single-target Spell Attack Rolls (`Fire`, `Thunder`, `Wind`, `Flux`, `Nosferatu`, `Ruin`, `Waste`, Magic Melee) from **22 Saving Throw Spells**: **16 DEX Saves** (*Arcfire, Bolganone, Valflame, Arcthunder, Thoron, Mjölnir, Arcwind, Rexcalibur, Forseti, Excalibur*, etc.) and **6 WIS Saves** (*Book of Naga, Goetia, Grima's Truth, Mire, Aversa's Night, Expiration*).
  - Targets roll `1d20 + Save Mod` (with class Save Proficiencies + Terrain Cover on DEX) vs `Spell Save DC = 8 + Prof + MAG Mod + WpnEnh`, taking **Full Damage on Fail** and **Half Damage on Save** (always connects, `0%` Crit).
- **5e Damage Type Resistances (`0.5×`) & Vulnerabilities (`2×`):**
  - **Armored:** `2×` Vulnerable to **Lightning**, `0.5×` Resistant to **Force**.
  - **Monsters / Risen & Dark Casters:** `2×` Vulnerable to **Radiant**, `0.5×` Resistant to **Necrotic**.
  - **Dragons:** `0.5×` Resistant to **Fire**. **Pegasus Fliers:** `0.5×` Resistant to **Fire & Lightning**.
  - **Holy Casters:** `0.5×` Resistant to **Radiant & Necrotic**. **Barbarians/Berserkers:** `0.5×` Resistant to **Bludgeoning**.
- **UI, Weapon Descriptions, Studio & Docs:**
  - Top Forecast shows violet **`DEX`/`WIS`** badge, **`DEX DC## (1/2)`** Line 2, crimson/blue damage range tint + **`VULN`/`RES`** Line 3 tags, and `Mess::Get` item help automatically appends **`| DEX/WIS Save (Half)`**.
  - Added Studio Tab 2 `enable_5e_saves` toggle, `✨ [DEX/WIS SAVE]` + `🔥VULN 2×` / `🛡️RES 0.5×` log formatting, unit tests, and full reference at [[08-Rules-Reference/04-Spell-Saves-and-Resistances]].

## 2026-12-19 — Pillar 1 Slice 1.7 Complete: Dynamic In-Game 5e Weapon Descriptions (`Mess::Get`) + BG3 Bounded Accuracy & `+3d6` Slayer Retune

- **Dynamic In-Game Weapon Descriptions (`enable_5e_item_text`, `src/hooks/fe5e_text_hooks.c`, `hooks.json`):**
  - Hooked `f_00300A10` (`Mess::Get`, 26 active hooks) across all 138 combat weapon `MIID_H_*` help keys extracted from `GameData.bin.lz`.
  - Dynamically renders live UTF-16LE 5e weapon descriptions (dice, damage type, `+1/+2/+3` enhancement, `Finesse`/`DEX`/`MAG`/`Heavy`/`Thrown`, `Crit 19-20`/`18-20`, `Anti-Armor (-4AC, +3d6, ADV)`, `Slayer`, `Twin-Strike`, `Drains HP`) straight from `data/weapons_5e.json` into a guest heap ring buffer (`f_0031521C`).
- **Playtest Balance Retunes (`4fe3c81`, `2f80ad5`):**
  - Retuned Attack Bonus to BG3 Bounded Accuracy (`+2..+4` Proficiency, `SKL/3`, Rank A `+1` hit while keeping full Rank C/B/A `+1/+2/+3` damage).
  - Upgraded Effective/Slayer weapons from `+2d6` to **`+3d6` Slayer Dice** (`+6d6` on Crit) for authentic FE `3×` punch.

## 2026-12-19 — Pillar 1 Slice 1.6 Complete: Data-Driven 202-Item 5e Weapon Table (`data/weapons_5e.json`), Finesse/DEX Scaling & Damage Types

- **Editable 202-Item 5e Weapon Table (`data/weapons_5e.json`, `scripts/generate_weapons_5e.py`, `src/rules5e/fe5e_weapons_table.c`):**
  - Replaced generic might-only dice buckets with authentic BG3/5e per-weapon dice (`1d4`–`2d8`), property flags, expanded crit ranges, and 5e Damage Types across all 202 Awakening items.
  - Supports **live hot-reload** directly from `data/weapons_5e.json` on save (plus Studio Tab 2 toggle `enable_5e_weapon_table`).
- **Unique 5e Weapon Properties (`src/rules5e/fe5e_combat.c`):**
  - **Finesse** (*Rapiers, Killing Edge, Myrmidon/Katana blades, Bronze/Iron Sword, Beaststones*): Uses `max(STR, SPD)` for Attack & Damage.
  - **Ranged DEX** (*All 20 Bows*): Scales off `SPD` (Dex) instead of `STR`.
  - **Magic Melee** (*Levin Sword, Shockstick, Bolt Axe*): Scales off `MAG` with **Lightning** damage.
  - **Heavy** (*Steel/Silver/Killer/Regalia Axes, Hammers, Greatswords*): Pure `STR` with `1d12` / `2d6` dice.
  - **Crit `18–20` (`18+` badge!)** on *Sol Katti* & *Ruin*, **`19–20`** on Killer weapons & keen regalia (*Mystletainn, Balmung, Mjölnir, Excalibur, Book of Naga*).
  - **9 5e Damage Types** (`Slashing`, `Piercing`, `Bludgeoning`, `Fire`, `Lightning`, `Cold`, `Force`, `Radiant`, `Necrotic`) logged in Studio Tab 2 and ready for Slice 1.7 & 1.8.
- **UI, Tests & Obsidian Reference:** Added Forecast Line 3 **`DEX`** indicator, dynamic **`18+`/`19+`** badge, full Slice 1.6 unit tests, and complete balancing reference at [[08-Rules-Reference/03-Weapons-and-Properties]].

## 2026-12-19 — Pillar 1 Slice 1.5 (Part B) Complete: Support-Scaled Class-Role 5e Pair-Up & `1d20` Dual Strike / Dual Guard

- **Mapped Awakening's Pair-Up, Support Rank & Dual Engines:**
  - Verified `Unit + 0x70` (Pair-Up partner pointer), `Unit + 0x94` (`0x01 = HAS_ACTED`, `0x02 = PAIRED_UP_LEAD`, `0x04 = PAIRED_UP_BACK`), `JobData + 0x38` (native Class Pair-Up stat bonus array), `f_002DE238` (`Unit::GetSupportLevel` → `0=None..4=S`), `f_003EEEE0` (`BattleInfo::CalcDualRates`), and `f_003EFED0` (`LR 0x003F04CC` Dual Guard & `LR 0x003F0A64` Dual Strike).
  - Also fixed `fe5e_unit_bridge.c` `HEAL` command to clear bit `0x01` (`HAS_ACTED`) instead of bit `0x02` (`PAIRED_UP_LEAD`) so healing never disturbs Pair-Up state.
- **Support-Scaled Class-Role 5e Pair-Up (`enable_5e_pairup`, `src/rules5e/fe5e_combat.c`, `hooks.json`):**
  - Preserves Awakening's Pair-Up stat boosts (feeding directly into 5e Attack Modifiers & AC) with **no free permanent Advantage** (keeping physical Flanking cleanly separate for Pillar 3).
  - Adds 6 support-scaled Class-Role 5e passives (`None / C-B / A-S`): **Healer** (`+1` → **`+1d4` BG3 Bless** → `+1d4 & +1 AC`), **Heavy** (`+1 AC` → **`+2 AC` Shield Wall** → `+2 AC & -1 dmg taken` + `-1` Dual Guard DC), **Vanguard** (`+1 Dmg` → **`+1d4` / `+1d6` Dmg**), **Striker** (`+1 Atk` → **`19–20` Crit** → `19–20 & +1 Atk`), **Arcane** (`+1 Dmg` → **`+1d4` Dmg** → `+1d4 Dmg & +1 Atk`), **Feral** (`+2 / +3 / +4 Dmg`).
  - Replaces Dual Strike (`20/30/40/50/60%`, DC `17/15/13/11/9`) and Dual Guard (`5/10/15/20/25%`, DC `20/19/18/17/16`, `-1` DC Heavy) with real **`1d20 >= DC`** Support Checks logged live in Studio Tab 2.
- **Forecast UI, Studio Controls & Complete Vault Docs:**
  - Added exact averaged `+1d4` Bless Hit% math, `+1d4`/`+1d6` Line 1 dice display, `+X+d4 v AC##` Line 2 display, and `PU:BLS`/`PU:+2AC`/`PU:19+`/`PU:+d4` Line 3 tags.
  - Added Studio Tab 2 `Slice 1.5b` toggle + **`Pair-Up Support:` override (`AUTO / None / C / B / A / S`)** for instant tuning.
  - Created full tuning & rules reference at [[08-Rules-Reference/02-Pair-Up-and-Duals]].

## 2026-12-19 — Pillar 1 Slice 1.5 (Part A): Advantage/Disadvantage Resolver & Live Weapon Triangle Flip-Flop (`ADV/DIS` vs `±2 ATK`)

- **Unified Matchup Resolver (`Fe5eMatchupModifiers` in `include/fe5e_types.h`, `src/rules5e/fe5e_combat.c`):**
  - Implemented `fe5e_weapon_triangle_dir` (`Sword > Axe > Lance > Sword`, guarding unarmed units with `0xFF`) and `fe5e_compute_matchup_modifiers` enforcing strict D&D 5e / BG3 cancellation (`Adv + Dis = Normal / CXL`).
  - Wired **Effective / Slayer Advantage (`EFF`)** and a **live hot-reload Weapon Triangle flip-flop (`weapon_triangle_mode`)** into all forecast hooks (`f_003EEA6C`, `f_001FD9B0`, `f_002E0818`, `f_002B4CF0`, `f_002B4DA4`) and live `1d20` strike rolls (`fe5e_resolve_attack_with_mods`):
    - `0: OFF` — Neutral
    - `1: ADV / DIS` (Aggressive) — WT win grants Advantage (`WT+`), WT loss grants Disadvantage (`WT-`), participating in strict 5e cancellation (`CXL`)
    - `2: +2 / -2 ATK` (BG3 High-Ground Style) — WT win grants `+2` (`WT+2`), WT loss takes `-2` (`WT-2`) to the Attack Roll without cancelling Advantage/Disadvantage
- **Real-Time Forecast Sync & Reason Tags:**
  - `f_001FD9B0` + `f_002E0818` live-sync Hit% and Crit% on every frame so flipping `Weapon Triangle` in GTK Studio Tab 2 immediately updates the Battle Forecast on screen without even moving the cursor.
  - Added amber **`CXL`** Hit/Line 2 badges when Advantage and Disadvantage cancel out, plus Line 3 reason tags (`EFF`, `WT+`/`WT-`/`WT+2`/`WT-2`) and matching Studio Tab 2 log icons.
  - Also added Creative Mode per-slot **`⚔ EQP` / `Equip`** toggle (`Unit+0xA3` bit `0x10`), fixed forecast flickering on `EXIT_BUDGET` yields, fixed symmetric `1-15` hyphen kerning (`draw_native_range`), and moved the `×2` / `×4` sprite outside the card border (`f_002E23B8`).
- **Deferred (User-Requested):** Flanking / Pair-Up Advantage (Part B after WT feel-test) and Threatened / Ranged-in-Melee (deferred to Pillar 3 Free Movement).

## 2026-12-19 — Pillar 1 Slice 1.4 Complete: Native In-Game Battle Forecast Dice Range, Formula (`1d12+8`), `ADV`/`DIS` & Modifiers

- **Reverse-Engineered Awakening's Native Battle Forecast Renderers & Font Primitives:**
  - `f_001FD9B0` (`code046.c`) → `f_00416854` (`code148.c`): Top-Screen Battle Forecast card (`BattleSide 0` at `proc+0x350`, `BattleSide 1` at `proc+0x40C`, rows at `y = 148/164/180`).
  - `f_002E169C` (`code089.c`): Bottom-Screen Detailed Battle Forecast DMG drawer.
  - `f_002E0818` (`code089.c`): Native integer drawer calling `f_00302408` (right-aligned UTF-16LE draw) alongside `f_002F0854` (left-aligned UTF-16LE draw) with `s0=x, s1=y, s2=0.0f`.
- **In-Game 5e Forecast UI (`enable_5e_forecast_ui`, `hooks.json`, `src/hooks/fe5e_combat_trace_hooks.c`):**
  - Replaces the single static DMG integer on both Top-Screen and Bottom-Screen Battle Forecasts with exact **`min-max` ranges** (e.g., `6-13`, gold `13-32` for Slayer weapons).
  - Draws green **`ADV`** / red **`DIS`** badges next to `HIT%` and gold **`19+`** next to `CRIT%` for Killer weapons.
  - Draws a 3-line native-font 5e breakdown beneath each unit's forecast card (`1d12+8` / `1d10+2d6+10`, `+13 v AC20 ADV`, and active modifiers `-4AC W+2 R:A LK`) that updates dynamically every frame as you swap weapons!
- **Updated Studio & Obsidian Docs:** Added `Slice 1.4` live hot-reload toggle in Studio Tab 2 and documented all new hooks & UI elements in [[08-Rules-Reference/01-Combat-AC-and-Dice]] and [[07-Roadmap/Pillar-1-5e-Combat-Rules]].

## 2026-12-19 — Pillar 1 Slice 1.3 Complete: Rolled Weapon Dice Damage, BG3 Double-Dice Crits, Effective Advantage + `2d6` Slayer Dice & Weapon Rank Mastery

- **Rolled Weapon Dice Damage (`enable_5e_damage_rolls`):**
  - Replaced Awakening's static `Atk - Def` damage during live combat (`f_002B49A4`) with authentic rolled 5e weapon dice (`1d4`..`2d8`) + Primary Mod (`STR`/`MAG`) + BG3 Weapon Enhancement (`+0/+1/+2/+3`) + Unit Weapon Rank Mastery, with no flat `Def`/`Res` subtraction.
  - Guarded Awakening's `3×` crit multiplier instructions in `code067.c` (`0x00268340` & `0x00268DE0`) via `fe5e_skip_vanilla_crit_triple()` (`scripts/build_mod.py`) so Critical Hits roll **double dice** (including Slayer dice!) to the exact HP integer while still playing Awakening's full Crit Cut-In animation.
- **Authentic BG3 Effective/Slayer Overhaul:**
  - All effective matchups (`(ItemData+0x30 & JobData+0x5A) != 0` — Armorslayer, Hammer, Heavy Spear, Rapier, Wyrmslayer, Falchion, Beast Killer, Bows/Wind vs Fliers) now grant **Advantage (`2d20`)** on the Attack Roll + **`+2d6` Slayer Dice** (`+4d6` on Crit), and Anti-Armor weapons keep **`-4 AC` pierce**!
- **Character Weapon Rank Mastery (`Unit + 0xBE..+0xC3`):**
  - **C:** `+1` Dmg | **B:** `+1` Atk, `+2` Dmg | **A:** `+2` Atk, `+3` Dmg — making personal weapon proficiency matter alongside weapon quality.
- **Updated Studio & Obsidian Docs:** Added `Slice 1.3` hot-reload toggle + live rolled dice & `[min-max]` range display in Studio Tab 2, and updated [[08-Rules-Reference/01-Combat-AC-and-Dice]] & [[07-Roadmap/Pillar-1-5e-Combat-Rules]].

## 2026-12-19 — Pillar 1 Slices 1.1 & 1.2 Complete: BG3 Armor Class, Live `1d20` Rolls, Halfling Luck, Heavy Clang & Slayer Weapons

- **Slices 1.1 & 1.2 Live (`src/rules5e/fe5e_combat.c`, `src/hooks/fe5e_combat_trace_hooks.c`, `hooks.json`):**
  - Replaced Awakening's 2RN Hit + 1RN Crit execution (`f_002681E0`, `f_002687E0`, `f_002F1164`) with authentic **`1d20 + Attack Bonus >= Target AC`** rolls, Nat 20 auto-crit, and Nat 1 auto-miss (preserving all native animations, HP sync, durability, Dual Guard, and skill procs).
  - Hooked **`f_003EEA6C` (`BattleInfo::FinalizeForecast`)** — discovered Awakening's compiler inlined `Hit = atk->hit - def->avo` (`side+0x24`) and `Crit = atk->crit - def->ddg` (`side+0x28`) here for the top-screen Battle Forecast UI! Top-screen Hit% & Crit% now display exact 5e odds live.
  - Added independent hot-reload toggles (`enable_5e_hit_forecast`, `enable_5e_attack_rolls`) in `debug_overrides.cfg` and GTK Studio Tab 2 with BG3-style roll breakdown logs.
- **Authentic BG3 Class Armor Tiers (All 83 `JobData` Classes) & Terrain Cover:**
  - Mapped all 83 classes to **Heavy** (`14–24`, ignores slow SPD), **Medium** (`12–17 + clamp(Dex, 0, +2)`), **Light** (`11/12 + full Dex`), **Robes** (`10 + full Dex`), and **Unarmored Defense** (`10 + Dex + Con(DEF)`), plus live Terrain Cover (`+2` Forest, `+4..+5` Fort/Throne).
- **Halfling Luck (`LCK >= 15`):** Units with `LCK >= 15` automatically reroll Nat 1 attack rolls once (matching BG3 Halfling Luck), reflected in both live rolls and exact Battle Forecast percentages (up to `99%`).
- **Heavy Armor Clang Deflection Animation:** Non-Nat-1 misses against Heavy Armor units route through `Hit (0 dmg)` in `f_002B49A4` so Awakening plays its metallic **CLANG / "No Damage!"** armor-deflect animation instead of a dodge sidestep.
- **BG3 Weapon Enhancement (`+0/+1/+2/+3`), Killer `19–20` Crits & Effective/Slayer Weapons:**
  - Verified live `ItemData` offsets (`+0x1C` WEXP tier, `+0x20` Might, `+0x22` Crit, `+0x30` Effectiveness bitmask) and `JobData` (`+0x5A` Target Type bitmask).
  - Steel (`+1`), Silver (`+2`), A-Rank/Legendary (`+3`) add directly to Attack Rolls; Killer weapons (`crit >= 25`) expand crit range to **`19–20`**; Anti-Armor weapons (*Armorslayer, Hammer, Heavy Spear, Rapier*) **pierce `-4 AC`** vs Armored; Slayer weapons (*Wyrmslayer, Falchion, Beast Killer, Bows/Wind*) gain **`+2` Slayer Attack Bonus** vs matching target types.
- **Creative Mode Weapon Proficiency Editor (`src/hooks/fe5e_unit_bridge.c`, `scripts/fe5e_studio.py`):**
  - Added live read/write for all 6 weapon ranks (`Unit + 0xBE..+0xC3`: Sword, Lance, Axe, Bow, Tome, Staff, ranks `— / E / D / C / B / A`), defaulting spawns to Rank A (`91`) so high-tier weapons can be equipped immediately.
- **Obsidian Rules Reference Created:** Added [[08-Rules-Reference/01-Combat-AC-and-Dice]] documenting all implemented gameplay changes and side-by-side BG3 comparisons.

## 2026-12-19 — High-Res GTK 4.0 Creative Mode & Character Creator + Real Portraits + 1-Screen Sandbox

- **Removed barebones 320×240 3DS pixel-block overlay** (`fe5e_creative_mode.c`, `f_002D8820`) so Awakening's 1-screen PC game window (`--layout top --top-shape 16:9`) renders Top-Screen `Fight`/`Wait` menus, 3D cursor square, crisp 100%-opacity grid, and native bottom screen (if peeked) with zero interference.
- **Extracted 52 real 128×128 Awakening Character Portraits (`scripts/extract_portraits.py` -> `work/portraits/*.png`):** Pure-Python 3DS LZ11 + CTPK + ETC1A4 decoder extracting crisp RGBA PNG portraits straight from `extracted/romfs/face/*_fc_通常.arc`.
- **Upgraded Live C Runtime Bridge (`src/hooks/fe5e_unit_bridge.c`):**
  - Auto-discovers `PersonData[0]` (`0x153985A8`, stride `0x238`) and `JobData[0]` (`0x15372B08`, stride `0x80`) live in guest RAM, enabling real-time character/portrait (`unit+0x64`) and class (`unit+0x68`) swapping!
  - Computes **exact effective stats** (`JobData+0x18 + PersonData+0x1C + Unit+0x84`) for both live readout and integer-accurate stat allocation deltas!
  - Polls `work/unit_commands.txt` at **50 Hz (~20ms)** for smooth real-time `MOVE` (drag-and-drop), `CURSOR`, `DELETE`, `HEAL`, `FLATTEN`, `RESET1V1`, and full `APPLY` (with custom per-slot item durability!).
- **Built Full High-Res GTK 4.0 Creative Mode & Character Creator (`scripts/fe5e_studio.py`) + Unified `./fe5e playground` Launch:**
  - `./fe5e playground` now launches **1-screen PC `zakuro`** + the **GTK 4.0 Creative Mode & Character Creator** side-by-side in one command.
  - Features an interactive high-res **Click-and-Drag Tactical Map Canvas** (drag units live on the 3D map, click tile to spawn, right-click to delete, save/load full custom squad layouts) paired with a full **Searchable Character Creator** (real Awakening portraits, searchable pickers across all 57 characters, 83 classes, 202 weapons/items with custom durability, and 103 skills/moves, direct stat sliders + spinners, live 5e AC/Atk/Spell DC preview, vanilla & 5e archetype presets, Start From Scratch, and Save/Load custom character presets).

## 2026-12-19 — Fix UI/Cursor/Grid Visibility, Cursor Click SFX & Crisp Pixel Labels in Creative Mode

- **Fixed Top-Screen UI (Fight/Wait), 3D Tile Cursor & Grid Visibility (`src/hooks/fe5e_playground_hooks.c`, `hooks.json`):**
  - Fixed `fe5e_flatten_map_terrain` to write strictly to the verified inline 32×32 terrain grids at `MapInfo + 0x854` / `+0xC54` (dimensions at `+0x1054` / `+0x1058`), instead of `*(MapInfo + 0x00)`.
  - Removed the `f_003DA81C` / `f_003DA6C0` skips that were suppressing 3D scene camera/layer updates, and set `GameConfig + 0x0C = 0xFF` (100% Grid Opacity) + `MapRenderFlags` (`+0x10..+0x17 = 0`) + `MapCursor->flags |= 0x02` so the ground, crisp grid lines, 3D tile cursor square, move/attack range overlays, and Fight/Wait menus are 100% visible.
- **Restored Cursor-Move & Menu Clicking SFX (`PLAYER_SYS1`):**
  - Explicitly kept `GameConfig + 0x0E` (`VolumeSE`), `+0x0F` (`VolumeSysSE` = `PLAYER_SYS1` cursor/menu clicks), and `+0x10` (`VolumeVoice`) at `0xFF`, and tracked all 6 SFX channels (`vol=1.0f`) separately from the 3 muted BGM channels (`0.0f`).
- **Crisp Built-in 4×5 Pixel Font Labels & Single-Batch Rendering (`src/hooks/fe5e_creative_mode.c`):**
  - Removed `f_0026BE58` (`DrawDebugText`, which reset the screen state and exhausted Awakening's 2D render command pool) and rendered the entire Bottom-Screen Creative Mode UI (including a built-in 4×5 pixel bitmap font) in **1 single quad batch per frame**.
  - Added clear labels on every button (`HIDE/PLAY`, `DRAG`, `ADD`, `DEL`, `TEAM`, presets, `HP+5/HP-5/ATK+2/DEF+2/SPD+2/HEAL`, `FLAT PLAIN`, `RESET 1V1`, `SFX ONLY`, and **`CREATIVE MENU`** when minimized) plus a live yellow highlight showing the active 3D cursor tile on the bottom grid.

## 2026-12-19 — In-Game Mouse Creative Mode, Flat Empty Plane, SFX-Only Audio & Streamlined Studio

- **Instant Straight-to-Player-Phase Sandbox (`src/hooks/fe5e_playground_hooks.c`):**
  - Defaulted `./fe5e playground` to `CID_000` (`sandbox`, Chapter index 0 — Intelligent Systems' built-in 92-unit test chapter with 14 Players, 39 Enemies, 39 Allies).
  - Bypasses intro movies, title screen, WorldMap (`f_002E8898`), opening dialogue (`f_00315C2C`), and Battle Prep (`f_00153504`) to land directly in **Player Phase (`f_00175E24`) in <1 second**!
  - Automatically flattens the 32×32 terrain grid to uniform walkable Plain (`0x01`), hides cluttered 3D scenery/props (`f_003DA81C`, `f_003DA6C0`) for a clean flat tactical grid plane (hot-toggleable via `flat_empty_map`), and clears map clutter to a 1v1 starter (`(7,9)` vs `(7,6)`) with **90 stowed units** ready for instant Creative Mode spawning.
- **SFX Only, Zero Music (`f_002D997C` + `f_002EEE3C`):**
  - Tracks ONLY the 4 BGM player channels (`PLAYER_STRM1`, `PLAYER_FF1`, `PLAYER_BGMFADE1`, `PLAYER_BGM_DL1`) and forces their volume to `0.0f` when `mute_bgm=1` (hot-toggleable in-game or from Studio), keeping 100% of Sound Effects at full volume.
- **In-Game Mouse-Driven Creative Mode (`src/hooks/fe5e_creative_mode.c`, `f_002D8820`):**
  - Renders an interactive tactical grid + toolbar directly on the 3DS bottom screen (`320x240`, mapped 1:1 to PC mouse clicks & drags in `zakuro`, working seamlessly alongside the Switch Pro Controller!).
  - Supports live **Click-and-Drag unit placement** (`DRAG`, updates 3D actor world coords, map tile, occupancy grid, and 3D camera cursor in real time), **Add/Spawn** (`ADD` with Team selector & 7 quick archetype presets), **Delete/Remove** (`DEL` with last-unit Rout guard), quick stat tweaks (`HP+/-5`, `ATK+2`, `DEF+2`, `SPD+2`, `HEAL`), `FLAT PLAIN`, `RESET 1v1`, live `SFX ONLY / BGM` toggle, and `[PLAY]` / `[CREATIVE]` (or `L+R+Select`) switching.
- **Streamlined GTK 4.0 Studio (`scripts/fe5e_studio.py`):**
  - Removed the redundant external Unit Creator & Spawner tab now that unit spawning/dragging/editing lives directly inside the game.
  - Focused Studio on 3 tabs: **Sandbox & Live Debug** (with live toggles for `SFX Only`, `In-Game Creative Mode`, `Flat Empty Plane`, and In-Game mouse cheat sheet), **Live Map Units** (with Active-on-Map vs Stowed-Pool filter), and **Live Combat & RNG Log**.

## 2026-12-19 — Instant Playground Warp, IS Dev Menu & Mouse-Clickable GTK 4.0 Debug Studio

- Added 2-step syscall-safe pure-tail-call boot warp (`src/hooks/fe5e_playground_hooks.c` on `f_003DCB54` + `f_001925F4`) utilizing Awakening's built-in `debugTitle::ChapterItem::Decide` (`f_001641C0`) and `debugTitle::Create` (`f_00164BA0`):
  - `./fe5e playground` skips all intros/movies/title screens and boots directly into **Chapter 4: Arena Ferox (`CID_004`)** (flat, symmetrical, obstacle-free combat arena with a full debug party and diverse enemy squad — verified 180 frames headless, `0.00%` interpreter fallback) or any map preset (`--map ch1|ch2|prologue|premonition|<idx>`).
  - `./fe5e devmenu` skips intros and opens Intelligent Systems' built-in Developer Debug Title Menu (verified 180 frames headless).
- Extracted complete English game catalog (`scripts/extract_game_catalog.py` -> `work/game_catalog.json`): **55 chapters, 57 characters/portraits, 83 classes, 202 weapons/items, 103 skills**.
- Added live map unit bridge (`src/hooks/fe5e_unit_bridge.c` on `f_00175E24`) exporting `work/live_units.json` and hot-applying unit stat/HP/level/position/weapon/skill edits & map deployments from `work/unit_commands.txt` with automatic 32x32 map occupancy grid sync (`*0x004D1120 + 0x52`).
- Built native mouse-clickable **GTK 4.0 Debug Studio & Unit Creator** (`scripts/fe5e_studio.py`, `./fe5e studio`) that operates cleanly alongside your Switch Pro Controller with searchable default templates, from-scratch unit builder, live 5e AC/Attack preview card, custom preset save/load, live map unit inspector, and live JSONL combat/RNG log viewer.

## 2026-12-19 — Dev Launcher, Live Debug Menu, Battle Telemetry & Switch Controller Support

- Added structured dual-output telemetry system (`include/fe5e_log.h`, `src/core/fe5e_log.c`) with ANSI-colorized, timestamped, depth-indented console logs + JSONL trace files (`work/logs/latest.jsonl`).
- Added live-reloadable runtime debug config (`include/fe5e_debug.h`, `src/core/fe5e_debug.c`, `work/debug_overrides.cfg`) polled safely at runtime without restarting the game.
- Hooked 6 core battle & RNG functions (`src/hooks/fe5e_combat_trace_hooks.c`): `BattleCalc::GetHit`, `GetCrit`, `GetDamage`, `ResolveStrikeSimple`, `ResolveStrikeMain`, and `Random::GetValue`, logging live vanilla combat values side-by-side with **Shadow 5e** Attack Bonus vs AC & weapon dice.
- Added one-command dev launcher & live Debug Control Menu (`./fe5e` / `scripts/fe5e_launcher.py`) supporting `./fe5e play`, `./fe5e play --pc`, `./fe5e debug`, `./fe5e trace`, and `./fe5e smoke`.
- Enabled native `zakuro` Nintendo Switch Pro Controller support with **A/B swap (`a = "East"`, `b = "South"`)** in a self-contained `work/zakuro_config/zakuro/settings.toml` (toggleable in `./fe5e`).

## 2026-12-19 — Foundation & Initial Code Map (`v0.1.0-foundation`)

- Created self-contained repository and local git repo (`fe-awakening-5e`).
- Contained all tools locally in `tools/` (`ghidra_12.2_PUBLIC`, `jdk25`) and `.venv/` (`capstone`), plus backed up vanilla `00040000000A0500.so`.
- Extracted `Fire Emblem - Awakening-Usa-Decrypted.3ds`: ExHeader, ExeFS (decompressed `code.bin`, `0x3E8000` bytes), and complete RomFS (7,368 files across 43 directories).
- Built `work/fe_awakening.elf` with 18,190 `3dsrecomp` function symbols and imported/analyzed it in `work/ghidra_proj/fe_awakening`.
- Built modular C foundation (`include/`, `src/core`, `src/rules5e`, `src/hooks`, pillar stubs for `ui`, `movement`, `turn_order`), native 5e unit tests (`ALL FE5E RULES TESTS PASSED`), and zero-mutation TU-override builder (`scripts/build_mod.py`).
- Verified end-to-end boot hook (`f_00100000`) live under `zakuro --recompiled out/fe_awakening_5e.so --headless 30` (30 frames in 69.47 ms, 0.00% interpreter fallback).
- Recovered **1,063 C++ RTTI classes (969 vtables)** and verified core combat/RNG functions (`Xorshift128`, `Random::GetValue`, `BattleCalc::GetDamage/GetHit/GetCrit`, `BattleCalc::ResolveDualStrike` 2RN roll, `BattleSide` `0xBC` layout, `Unit` struct layout).
- Created Obsidian vault (`vault/` + `fe-awakening-5e.base`) documenting architecture, verified code maps, ADRs, and 4-pillar roadmaps.
