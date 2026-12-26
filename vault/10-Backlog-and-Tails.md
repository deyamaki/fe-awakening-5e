---
doc_type: backlog
pillar: core
status: active
updated: 2026-12-25
tags:
  - backlog
  - tails
  - bugs
  - balance
  - design
---

# Backlog & Playtest "Tails"

Running checklist of bugs, quirks, balance questions, and BG3-parity features noticed during playtesting that need to be addressed, investigated, or decided.

---

## Bugs & Glitches

- [x] **Bottom-screen tooltip lockout after menu/submenu navigation:** Fixed per-frame `HelpManager` wipe in `fm_repair_occupancy_grid_if_needed()` (matched `f_002F712C`'s `0x22004` exclusion mask, checked fog-safe `MapInfo+0x452`, and skipped redundant `f_002EB31C` when `MapPanel` already shows the same unit), added explicit yield-safe `SetPass(3)` + full-screen scissor guard on `f_002DF200` (`HelpManager::Draw`), and replaced `f_002E1A48` with proper `MapMenuSmall`/`MapItemSubMenu` initialization (`f_002FFC28` + exact `f_002E7C68` fields) in `fe5e_submenu_open()`. *(2026-12-25)*
- [ ] **Battle forecast 1-frame static number flash:** After selecting a move/attack, the battle forecast still briefly flashes a static vanilla/old number on the last frame right before transitioning into battle.
- [ ] **Delinked / adjacent linked-attack unit return edge case:** When pair-attacking with delinked (adjacent) units, it can still happen that the unit that moves into position to attack with another unit does not get moved back to where they originally were. *(Investigate whether a remaining non-OA case—e.g., `f_00197318` / `f_002CBC3C` or `g_fpos` overwrite—leaves an adjacent support unit displaced.)*
- [ ] **Close-range magic Disadvantage timing:** Figure out when you have Disadvantage or not with magic up close—currently seems to only activate once the ring is activated / inconsistently triggers.
- [x] **Healing item calculation & uses:** Fixed broken `f_002EBEF4` `ItemData*` offset (`*(proc + 0x30)` instead of `ctx->r[1]`) so map potions actually roll 5e dice instead of vanilla flat `10 HP`; tuned to BG3 dice & uses: Vulnerary (`2d4+2`, 2 uses), Concoction (`4d4+4`, 1 use), Elixir (`8d4+8`, 1 use). *(2026-12-22)*
- [x] **Pair-Up -> Switch extra-action exploit:** Resolved via 5e Mount-Up Pair Up rules (`f_001DC39C` cascading submenu choosing `-50% Move` or `Bonus Action` for Lead, initiator spends `ACT`), initial Pair-Up `Switch` lock (`paired_this_turn`), pending Switch `BNS` reservation (`switch_bns_pending`), `B`-cancel `g_switch_undo` restore, and low→high Mov transfer clamping. *(2026-12-24)*
- [x] **Crowded-unit selection, wrong enemy danger range & Top-Right card desync:** Fixed `downed_auto_separate_partner()` dropping separated partners onto mid-attack enemies' logical tiles (`fe5e_free_move_find_safe_drop_spot()`), added yield-safe `FmCursorGridSwap` across `f_00177C50` (unit select), `f_0017697C` (#126 enemy danger toggle), and `f_001C3850` (Top-Right Quick-Info Card), hooked `f_002DD704` (#127 `L`-button cycler) -> `f_003F2A3C`, upgraded logical tile search (`fm_pick_free_logical_tile` radius `1..6` + `UnitPool` checks), and added idle self-healing `fm_repair_occupancy_grid_if_needed()` so even already-collided bookmark saves recover automatically. *(2026-12-25)*

---

## Action Economy, Movement & Controls

- [x] **Make Pair Up a Main Action:** Changed `FE5E_MIND_PAIR_UP` to `FE5E_COST_ACTION` (`fe5e_actions_classify_mind`, `f_001DC308`, `f_00177ED4`). *(2026-12-22)*
  - **Open design checks (deferred for playtest feel):**
    - Switch transferring `Dash` (`Dash -> Pair Up -> Switch`)—intentionally left active for now; revisit after playtesting.
- [x] **Cancelable Additive Dash (commit on movement, not click):** Clicking `Dash` enters additive `+base Move` preview (`remaining + base`, working even at `0m` left after fixing `f_00160034` Free-Movement double-charge) without spending the Action until movement is confirmed; pressing `B` refunds cleanly. *(2026-12-22)*
- [x] **Single-screen multi-level Camp Catch-Up (`[Y]`):** Replaced level-by-level `ExpProc` chaining with single-batch multi-level roll-up inside `f_003CE670` (`f_0027D230` exact growths per level + `f_002D0F14`/`f_002D0DE8`/`f_002D0DD0` intermediate class skill learning so zero skills are skipped). *(2026-12-22)*
- [ ] **Dash & depleting movement resource model:** Clarify and solidify how `Dash` interacts with movement as a continuously depleting pool (split movement before/after Dash, undo/cancel, remaining movement display).
- [x] **Move without pressing Wait / new way to access menu:** Promoted BG3 Direct Commit-on-Move ("inching" on `A`, zero forced Wait popup) + `[Y]` Unit Command Menu (`f_00177040` / `f_00177850` / `f_001DB820` + Idle cursor visibility guard) to a permanent default feature (`bg3_direct_move = 1`). *(2026-12-24)*
- [x] **Free-placement `Separate` circle *(playtest verify)*:** Replaced discrete 4-cardinal `Separate` tile snapping with a continuous `1.50u` (`2.25m`) cyan placement circle (`f_001FF178` hook #123 + `f_002DD5D4` `mode == 0x13`), live partner ghost preview (`f_003D0E7C`), partner-specific terrain/wall/LOS & body-disc collision checks, smooth direct continuous glide + `g_fpos` commit (`f_0038F680` / `f_002F729C` / `f_002CB3F0`), and fixed the render-pass `!draw_target_rings` reset that snapped the reticle back to the upper-right default every frame. *(2026-12-24 — re-verify stick steering & confirm in-game!)*

---

## Combat, Weapons & Balance

- [ ] **HP scaling & AI damage retuning:** Retune AI to match actual 5e damage output, and decide final HP scaling curve: static `60%` HP reduction vs. flat `-8 HP` vs. a hybrid early/mid/late-game scaling curve.
- [ ] **Threatened ranged Disadvantage rule check:** If you are Threatened in melee as a ranged user and attack a *different* enemy, you currently get Disadvantage (strict 5e/BG3 RAW)—decide whether to keep it that way or relax it for non-threatening targets.
- [x] **El-tier & Arc-tier spell tuning:** Kept boosted El-tier dice (`Elfire 1d10`, `Elthunder 1d10`, `Elwind 1d8`), added **`+1` Hit** to El-tier tomes (`+1` Hit total) and **`+2` Hit / `+1` Dmg** to Arc-tier tomes (`Arcfire`/`Arcthunder`/`Arcwind`, capped to **20 uses**). *(2026-12-22)*
- [x] **Weapon Proficiency `+` sub-tiers (`E / D / D+ / C / C+ / B / B+ / A / A+` — Padded 201-WEXP Track):** Implemented 9-tier Tier-Matched 5e Proficiency on a genuinely padded **`201`-WEXP** track (`E=1, D=16, D+=36, C=56, C+=81, B=106, B+=136, A=166, A+=201`, patching live `WeaponLevelData`, `ItemData+0x1C`, and `JobData+0x54`; base letter unlocks equipping at `+0` mastery; `+` unlocks `D+:+1 Dmg`, `C+:+2 Dmg`, `B+:+1 Hit/+2 Dmg`, `A+:+1 Hit/+3 Dmg`), raised WEXP cap to `201` via `f_003CDCD4` (`0x002CEED8`), overlaid gold `+` badges + 50% bar notches + `A -> A+` bar via `f_001F27A8` (#125), updated Forecast/tooltips (current tier only), and added gold `+` rank-up toasts. *(2026-12-25)*
- [x] **Healing item use nerfs:** Vulnerary -> 2 uses (`2d4+2`), Concoction -> 1 use (`4d4+4`), Elixir -> 1 use (`8d4+8`), with live inventory clamping for existing saves. *(2026-12-22)*
- [x] **Bounded 5e Weapon Forging & Forge UI (hooks #114–#119):** Nerfed forging to `4` total pips (`Mt` max `3` = `+1..+3` Dmg, `Hit` max `2` = `+1..+2` Hit or Save DC, `Crit` max `2` = `-1..-2` Crit Range floored at `17–20`, `0` on Save Spells) and **`3x` gold cost per stage** (`f_0026BCE0`), wired forged deltas into all 5e combat rolls/tooltips/forecast, and updated the Forge menu to display live 5e dice/bonus/Crit% and capped pip bars. *(2026-12-22 — tune `FE5E_FORGE_MAX_*_PIPS` / `FE5E_FORGE_COST_MULT` in `include/fe5e_types.h` if needed after playtesting!)*

---

## Skills, Auras & Supports

- [x] **Ring-based "adjacent ally" skills (e.g. Solidarity):** Upgraded both 5e combat (`fe5e_compute_ring_auras()` for Solidarity/Charm/Demoiselle/Hex/Anathema/Tantivy/Focus on `1.50u`/`3.50u` rings) and vanilla Awakening triggers (`f_0027244C` Dual-Strike partner ring & `f_002AECCC` BattleAura Euclidean ring distance). *(2026-12-22)*
- [x] **25 5e Combat Passive Skills + Tooltips + Live Dual-Screen Reflection:** Implemented 5e bounded rules (`fe5e_compute_passive_skills()`), exact `MRSID_H_*` tooltips, Top-Right Battle Forecast breakdown (`Breaker`, `Skills:`, `Enemy Skills:`), and live Bottom-Screen Unit Stat Sheet reflection (including live Ring Auras for Player & Enemy) for Gamble (`-2` Hit / `+1d6` Dmg), Weapon Faires (`+2` Dmg), Weapon Breakers (`Adv`/`Dis`), Hit+20, Avoid+10, Outdoor/Indoor Fighter, Patience/Prescience, Underdog, Odd/Even Rhythm, Quick/Slow Burn, Lucky Seven, Zeal, and Wrath. *(2026-12-22)*
- [x] **Harder Support gain + Support EXP progress bar (hooks #128 `f_0020B678` & #129 `f_002764DC`):** Doubled all Partner Support rank point requirements in live RAM (`PersonData+0x88` via `fe5e_double_support_threshold()`, exact 2.0× points per rank), halved end-of-map heart increments for hardcoded Family supports (`f_002764DC`), and added a visual Support EXP progress bar beneath the `C / B / A / S` badges on every recruited row in the Support Menu (`f_0020B678`: rose-pink progress, bright gold READY, sky-cyan MAX). *(2026-12-25)*

---

## BG3 Parity Features to Design & Implement

- [x] **Death Saving Throws & Downed revive:** Implemented full BG3 Downed state (`1 HP` proxy + `fe5e_downed.c` registry, crimson `0` HP display, Blue Players including Chrom/Robin), automatic turn-start `1d20` Death Saves (`Nat 20` revive, `3 OK` Stabilized, `Nat 1` = +2 Fail, `3 Fail` permanent death via `f_002F5338`), Advantage + native Coup-de-Grâce on Downed hits, Pair-Up auto-Separate + instant TPK Game Over (`f_0019757C` #124 + `f_00397D64`), injected `Help` Main Action (`<= 1.75u` reach, revives at `1 HP` with `revived_bonus_only`), Heal Staff proxy-adjusted revive, pulsing 3D Downed rings + world-space `UI_S` `OOO/XXX`/`STABLE` pips, and Tactical/Fair default AI targeting (`downed_ai_mode`). *(2026-12-25)*
- [x] **BG3 Grouped Unit Command Menu (`Action` / `Bonus` / `Free` / `Wait`) + 2-layer stacked cascading submenus + instant B-cancel restoration:** Grouped all commands by BG3 action cost with auto-grayed categories, true 2-layer stacked `Fe5eSubMenu`, instant zero-flash B-cancel return to last chosen submenu item, and Main Menu return on Inventory/Trade/Convoy exit. *(2026-12-25)*
- [x] **BG3 Item Throwing (`Action → Throw` — Potions & Half-Strength Splash Tonics):** Whole-bottle potion throwing scaling dice by remaining uses `N` (`1.65u` splash heal + BG3 Downed revive), half-strength non-stacking splash Tonics (`+2 Max HP` / `+1` stat via `f_002EDEF4` / `f_002F3AC0`), STR-scaled range (`4.0u–7.5u`), and live 3D parabolic aiming, flight orb, & expanding splash burst. *(2026-12-25)*
- [ ] **Jump & Shove (+ Unit Weight / Weapon Throwing v2?):** Consider implementing `Jump`, `Shove`, and weapon throwing (or a Weight stat affecting push/throw distance and knockback).
- [ ] **Thief Sneak Attack / Flanking (behind-attack Advantage):** Decide whether Thieves/Assassins get 5e **Sneak Attack** bonus dice and/or Advantage when attacking from behind/flanking.

---

## Visuals & Tactical Feedback

- [x] **Overworld HUD cleanup (pass 1 — Action strip):** Removed the top-left `RND # | YOUR TURN` header colliding with the terrain pill, switched the `ACT / BNS / RCT / MOV` strip (and `OA RISK!` warning) to Awakening's smaller `UI_S` font (`Font::SetStyle(3)`), fixed `RCT`/`MOV` spacing via native `f_00302408` width measurement, and right-aligned it in the bottom-right corner of the top screen. *(2026-12-22)*
- [x] **Full Battle Forecast cleanup (pass 2 — Top-Right Roll Breakdown & Stat Sheet cleanup):** Removed the unused right-side Enemy forecast profile in Full View (`f_001FD9B0` / `f_00416854`, hooks #109–#113), fixed the 1-frame target-switch pop-in (removed fragile `g_in_top_fc` gate in favor of pure LR gating), replaced the clipped bottom-left abbreviations with a clean, shadowed, grouped plain-English 5e Roll Breakdown in `UI_S` starting from the top-right corner, and removed the overlapping bottom-screen `5e:` Pair-Up tag under `Avo`. *(2026-12-22)*
- [x] **Pair-Up Preview cleanup (pass 3 — Top-Left `UI_S`):** Moved `f_001FE5B8` 5e Pair-Up preview text to the open top-left corner in shadowed `UI_S` (`Font::SetStyle(3)`) with separate rows (`[Role Rank]`, `Dmg`, `Hit`, `AC` with conditional `->`, `DS/DG`), eliminating collision with the bottom-right Action HUD. *(2026-12-22)*
- [x] **Bottom-Screen Unit Stat Sheet cleanup (pass 4 — Labels, Fit, Meters & Live Tooltips):** Relabeled `Hit` -> `Bns` and `Avo` -> `AC`, fixed `1d10`/`1d12`/`DC14` clipping via `UI_S` auto-fit, replaced grid Mov integer under the boot icon with exact max meters (`7.5m`, `10.5m`), and fixed stale/clobbered `Atk`/`Bns`/`Crit`/`AC`/`Mov` tap tooltips using dedicated live-refreshed guest buffer slots (`0..4`) for both Player and Enemy units. *(2026-12-22)*
- [ ] **Broader UI polish & concise open-source text pass (both screens):** Continue cleaning up HUD copy, labels, and layout across top and bottom screens so all mod text is concise, self-explanatory, and release-ready.
- [ ] **OA indicator arrow instead of circle:** Replace/augment the red OA circle with a directional arrow/arc following the player's shadow to clearly indicate which enemy will strike them if they move along that path.
- [ ] **Cleaner Danger Zones + Target Lines:** Polish the new obstacle-wrapping Danger Zone visuals to look cleaner/crisper, and consider adding BG3/Three-Houses-style **enemy target lines** showing who active enemies intend to threaten/attack.

---

## Open-Source GitHub Release Checklist (Pre-Publish)

- [x] **Portability pass (~8 hardcoded `/home/<user>/...` paths):** Replaced all hardcoded user paths in `scripts/build_mod.py`, `scripts/fe5e_launcher.py`, `src/core/fe5e_debug.c`, `scripts/extract_rom.py`, `scripts/make_elf.py`, `scripts/map_codebase.py`, `scripts/run_mod.sh`, and `vault/` with `Path.home()`, relative paths, env vars (`FE5E_ROM`, `FE5E_ZAKURO`, `FE5E_RECOMP_DIR`, `FE5E_VANILLA_SO`, `FE5E_HD_TEXTURES`, `FE5E_WEAPONS_JSON`), and optional gitignored `.fe5e.local.json`; hardened `.gitignore` against `.3ds`/`.cia`/`.so`/`.elf`/`.sav`/`codeXXX.c`. *(2026-12-22)*
- [x] **Git history audit:** Verified entire git history contains zero ROMs, RomFS/ExeFS dumps, `.so`/`.elf` binaries, saves, or `codeXXX.c` chunks (100% clean-room source-only history; added permanent copyright & portability invariants to `vault/09-Agent-Context.md`). *(2026-12-22)*
- [x] **`README.md` + `LICENSE` (The Unlicense) + cross-platform installer (`setup.py` / `setup.bat`):** Added installation-focused `README.md` referencing `Zelkin1/fe-awakening-recomp`, USA Rev 0 (`00040000000A0500`) vs. EUR coexistence note, Quick Setup (`setup.py` / `setup.bat` + double-click launcher) and DIY Manual Setup for Linux & Windows, clean-room Legal notices, `LICENSE` (The Unlicense / public domain), Windows `.dll` build support, and `#ifdef` XInput camera controls. *(2026-12-23)*
- [x] **`RULES_GUIDE.md` (Vanilla Awakening → 5e/BG3 player & LLM guide):** Wrote exhaustive, code-verified `RULES_GUIDE.md` at repo root (linked from `README.md`) covering every implemented mechanic, formula, class tier, item/forge/potion/tome rule, aura, passive skill, initiative/action/OA rule, free movement, EXP rule, AI personality, and HUD glossary with zero hidden mechanics. *(2026-12-23)*
- [ ] **EUR (`000400000009F100`) address-table port (optional/future):** Map the 119 hooked symbols and global offsets from USA Rev 0 (`00040000000A0500`) to EUR (`000400000009F100`) so users with an existing EUR `fe-awakening-recomp` cache don't need to recompile a USA dump.
- [x] **Template cleanup:** Removed stray `um-rarecandy` and personal path references in `vault/_templates/component.md` and `vault/_templates/decision-adr.md`. *(2026-12-22)*
