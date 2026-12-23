---
doc_type: roadmap
pillar: pillar-1-combat-5e
status: in-progress
updated: 2026-12-19
tags:
  - roadmap
  - pillar-1
  - combat
  - 5e
---

# Pillar 1: Baldur's Gate 3 / D&D 5e Combat Rules (Sequential Slice Plan)

**Goal:** Convert Fire Emblem: Awakening's combat math into Baldur's Gate 3 / D&D 5e rules **one compartmentalized feature at a time**.

## How We Work Through Slices (The Loop)

Every slice below follows the exact same workflow so nothing spirals out of control:
1. **Isolate & Toggle:** Each slice gets its own independent hot-reload toggle in `work/debug_overrides.cfg` and GTK Studio Tab 2 (so you can turn just that slice ON/OFF live without restarting).
2. **Implement Only That Slice:** Minimal, clean code changes + unit tests (`./fe5e test`).
3. **Playtest in Playground:** Run `./fe5e playground`, pit units against each other, inspect the live BG3 roll breakdown log, and test edge cases (e.g. `Force d20`).
4. **Tune for Feel & Lock In:** Adjust formulas/curves/UI to taste, commit to git, then move to the next slice.

---

## Foundation Already Done

- [x] Pure C 5e rules engine implemented & unit-tested (`include/fe5e_rules.h`, `src/rules5e/fe5e_combat.c`, `tests/test_rules5e.c`).
- [x] Core combat functions mapped & decompiled in [[06-Code-Map/01-Combat-and-RNG]]:
  - `f_002B4CF0` (`BattleCalc::GetHit`)
  - `f_002B4DA4` (`BattleCalc::GetCrit`)
  - `f_002B49A4` (`BattleCalc::GetDamage`)
  - `f_002681E0` (`BattleCalc::ResolveStrikeSimple` — 2RN hit + 1RN crit)
  - `f_002687E0` (`BattleCalc::ResolveStrikeMain`)
  - `f_002F1164` (`Random::GetValue`) & `f_0030C53C` (`Xorshift128::Next`)
- [x] Instant 1-screen Playground + GTK Creative Mode + live JSONL combat log (`./fe5e playground`).

---

## Sequential Implementation Slices

### Slice 1.1 — Stat-to-5e-Modifier, Armor Class (AC) & Forecast Hit%/Crit% — **[DONE]**
**Implemented (`933710f`, `d9ebb93`, `38cdfc6`):**
- [x] Mapped `BattleInfo::FinalizeForecast` (`f_003EEA6C` — `side+0x24` Hit%, `side+0x28` Crit%), `ItemData` (`+0x1C/+0x20/+0x22/+0x30`), `JobData` (`+0x5A` type mask), and `TerrainData` (`+0x08` cover).
- [x] Wired authentic BG3 Class Armor Tiers (Heavy / Medium / Light / Robes / UnarmoredDef across all 83 classes) + Terrain Cover + Halfling Luck (`LCK >= 15`) + BG3 `+1/+2/+3` weapon enhancement + Effective/Slayer AC pierce (`-4 AC` vs Armored, `+2` Slayer Atk) + Killer `19–20` crit range.
- [x] Battle Forecast UI and `BattleCalc::GetHit` / `GetCrit` display exact live 5e Hit% & Crit% (`enable_5e_hit_forecast`).

---

### Slice 1.2 — Live `1d20` Attack Roll Execution (Replacing 2RN Hit & 1RN Crit) — **[DONE]**
**Implemented (`933710f`, `38cdfc6`, `a0d5174`):**
- [x] Hooked `ResolveStrikeSimple` (`f_002681E0`), `ResolveStrikeMain` (`f_002687E0`), `GetDamage` (`f_002B49A4`), and verified 2RN/1RN call sites in `Random::GetValue` (`f_002F1164`) to execute real `1d20 + AtkMod >= Effective AC` rolls (`enable_5e_attack_rolls`).
- [x] Enforced Nat 20 auto-crit, Nat 1 auto-miss, Halfling Luck Nat 1 reroll, Killer `19–20` crit, Heavy Armor metallic CLANG (`0`-dmg) deflection animation, `Force d20` testing, and BG3-style combat logs in Studio Tab 2.
- [x] Documented full gameplay rules & BG3 comparisons in [[08-Rules-Reference/01-Combat-AC-and-Dice]].

---

### Slice 1.3 — Dice-Roll Damage Execution (Min–Max Range Instead of Flat `Atk - Def`) — **[DONE]**
**Implemented:**
- [x] Replaced static `Atk - Def` on live strikes (`f_002B49A4`) with rolled weapon dice + Primary Ability Mod + Weapon Enhancement (`+0/+1/+2/+3`) + Unit Weapon Rank Mastery (`C:+1, B:+2, A:+3`), with zero flat `Def` subtraction (`enable_5e_damage_rolls`).
- [x] Added authentic BG3 **Effective/Slayer Advantage (`2d20`) + `+2d6` Slayer Dice** (`+4d6` on Crit), keeping **`-4 AC` pierce** for Anti-Armor weapons.
- [x] Guarded Awakening's `3×` crit multiplier in `code067.c` (`0x00268340`, `0x00268DE0`) via `fe5e_skip_vanilla_crit_triple()` so BG3 double-dice crit damage lands to the exact HP integer while keeping Awakening's full Crit Cut-In animation.
- [x] Forecast UI displays expected average dice damage (`BattleSide + 0x20`) until Slice 1.4 adds `min-max` string rendering, while Studio Tab 2 shows the exact dice expression + `[min-max]` range live.

---

### Slice 1.4 — Battle Forecast Dice-Range Display (`Min–Max` / `1d8+3` In-Game UI) — **[DONE]**
**Implemented:**
- [x] Reverse-engineered Awakening's Top-Screen Battle Forecast (`f_001FD9B0` → `f_00416854`), Bottom-Screen Detailed Forecast (`f_0016D108`/`f_0016CEB0` → `f_002E169C`), and native UTF-16LE font draw primitives (`f_002E0818` number drawer, `f_00302408` right-aligned text, `f_002F0854` left-aligned text).
- [x] Hooked `f_001FD9B0`, `f_002E169C`, and `f_002E0818` (`enable_5e_forecast_ui`) to replace the static single `Dmg` integer with exact **`min-max` range** (e.g. `6-13` / `13-32`), draw **`ADV`/`DIS`** and Killer **`19+`** badges, and render a 3-line native-font 5e breakdown beneath each unit's card (**`1d12+8`**, **`+13 v AC20 ADV`**, **`-4AC W+2 R:A LK`**) that updates live as you cycle weapons!

---

### Slice 1.5 — Advantage, Disadvantage & 5e Pair-Up — **[DONE — Ready to Playtest]**
**Implemented (Part A — Weapon Triangle Flip-Flop & Effective Advantage):**
- [x] Unified `Fe5eMatchupModifiers` resolver (`fe5e_compute_matchup_modifiers`) enforcing strict 5e cancellation (`Adv + Dis = Normal / CXL`).
- [x] **Effective / Slayer Advantage (`EFF`)** wired through the unified resolver (`enable_5e_advantage`).
- [x] **Live Hot-Reload Weapon Triangle Flip-Flop (`weapon_triangle_mode` in Studio Tab 2):**
  - `0: OFF` — Neutral
  - `1: ADV / DIS` *(Default — User Preferred)* — Aggressive Weapon Triangle (`Sword > Axe > Lance > Sword` grants Advantage to winner & Disadvantage to loser, participating in strict 5e cancellation)
  - `2: +2 / -2 ATK` — BG3 High-Ground style flat `+2` / `-2` Attack Roll modifier (kept live for future tuning)
- [x] Live Forecast Hit%/Crit% sync on every frame + **`ADV` / `DIS` / `CXL`** Hit badges + Line 3 reason tags (`EFF`, `WT+`/`WT-`/`WT+2`/`WT-2`) & Studio combat log indicators.

**Implemented (Part B — Support-Scaled Class-Role 5e Pair-Up & `1d20` Dual Strike/Guard):**
- [x] Full rules & tuning reference documented in [[08-Rules-Reference/02-Pair-Up-and-Duals]].
- [x] Mapped `Unit + 0x70` (Pair-Up partner), `Unit + 0x94` (`0x02 = PAIRED_UP_LEAD`, `0x04 = PAIRED_UP_BACK`), `JobData + 0x38` (Pair-Up stat bonuses), `f_002DE238` (`Unit::GetSupportLevel`), `f_003EEEE0` (`BattleInfo::CalcDualRates`), and `f_003EFED0` (`LR 0x003F04CC` Dual Guard / `LR 0x003F0A64` Dual Strike).
- [x] Feeds Awakening's native support-scaled Pair-Up stat bonuses into 5e Ability Modifiers & AC, adds 6 support-scaled Class-Role 5e passives (Healer `Bless +1d4`, Heavy `Shield Wall +2 AC / -1 dmg`, Vanguard `+1d4/+1d6 Dmg`, Striker `19–20 Crit`, Arcane `Arcane Dip`, Feral `Rage Echo`), and replaces Dual Strike/Guard % rolls with transparent **`1d20 >= DC`** Support Checks.
- [x] Added Studio Tab 2 hot-reload toggle (`enable_5e_pairup`) and **`Pair-Up Support:` override (`AUTO / None / C / B / A / S`)** for instant Playground tuning.

**Deferred to Pillar 3 (Free Movement — User-Requested):**
- [ ] **Physical Flanking Advantage** (separate units positioned around an enemy — strictly distinct from Pair-Up) and **Threatened (Ranged-in-Melee Disadvantage)** once Free Movement lands.

**Toggles:** `enable_5e_advantage`, `weapon_triangle_mode` (`0/1/2`), `enable_5e_pairup`, `force_support_rank` (`0..5`)

---

### Slice 1.6 — Data-Driven Weapon & Spell Dice Balance Table (202 Items) — **[DONE]**
**Implemented:**
- [x] Generated human-editable **`data/weapons_5e.json`** (all 202 items) + compiled C defaults (`src/rules5e/fe5e_weapons_table.c`) via `scripts/generate_weapons_5e.py`, with automatic live hot-reload on file save!
- [x] Wired authentic BG3/5e weapon properties into `src/rules5e/fe5e_combat.c`: **Finesse** (`max(STR, SPD)` on Rapiers, Killing Edge, Myrmidon blades, Bronze/Iron Sword, Beaststones), **Ranged DEX** (`SPD` on all 20 Bows), **Magic Weapons** (`MAG` on Levin Sword, Shockstick, Bolt Axe & Tomes), **Heavy** (`1d12`/`2d6` Greataxes & Regalia), **Thrown**, **Light**, **Versatile**, **Reach**, **Crit `19–20` & `18–20`** (*Sol Katti*, *Ruin*), and **9 5e Damage Types** (`Slashing`, `Piercing`, `Bludgeoning`, `Fire`, `Lightning`, `Cold`, `Force`, `Radiant`, `Necrotic`).
- [x] Added Forecast Line 3 **`DEX`** indicator, dynamic **`18+`/`19+`** Crit badge, Studio Tab 2 toggle (`enable_5e_weapon_table`), Damage Type logging, unit tests, and full balancing reference in [[08-Rules-Reference/03-Weapons-and-Properties]].

**Toggle:** `enable_5e_weapon_table`

---

### Slice 1.7 — In-Game Weapon & Item Text Descriptions (`Mess::Get` / `f_00300A10`) — **[DONE]**
**Implemented:**
- [x] Hooked `Mess::Get` (`f_00300A10` in `src/hooks/fe5e_text_hooks.c`, 26 active hooks) matching all 138 combat weapon `MIID_H_*` help keys directly from `GameData.bin.lz`.
- [x] Dynamically formats 1–2 line UTF-16LE 5e weapon descriptions from the live `data/weapons_5e.json` table (e.g., `1d8 Piercing | Finesse\nAnti-Armor (-4AC, +3d6, ADV)`), stored in a permanent 8KB guest heap ring buffer (`f_0031521C`), so editing `weapons_5e.json` updates in-game menus immediately!
- [x] Added live hot-reload toggle `enable_5e_item_text` in Studio Tab 2 + unit tests.

**Toggle:** `enable_5e_item_text`

---

### Slice 1.8 — Spell Saving Throws, Damage Types & Resistance / Vulnerability — **[DONE]**
**Implemented:**
- [x] Distinguished **Spell Attack Rolls** (`Fire`, `Elfire`, `Thunder`, `Elthunder`, `Wind`, `Elwind`, `Flux`, `Nosferatu`, `Ruin`, `Waste`, `Levin Sword`, `Shockstick`, `Bolt Axe`) from **22 Saving Throw Spells** (`16 DEX Save` elemental blasts/bolts/gales + `6 WIS Save` divine/dark curses) in `src/rules5e/fe5e_combat.c`.
- [x] Implemented BG3-authentic **Spell Save DC** (`8 + Prof + MAG Mod + WpnEnh`), class-proficient **DEX (`SPD`) & WIS (`RES`) Save Modifiers** (plus Terrain Cover on DEX Saves), and **Half Damage on Successful Save** (`0%` Crit, always connects).
- [x] Added **5e Damage Type Resistances (`0.5×`) & Vulnerabilities (`2×`)** across Armored (Lightning `2×` VULN / Force `0.5×` RES), Monsters & Dark Casters (Radiant `2×` VULN / Necrotic `0.5×` RES), Dragons (Fire `0.5×` RES), Pegasus Fliers (Fire/Lightning `0.5×` RES), Holy Casters (Radiant/Necrotic `0.5×` RES), and Barbarians (Bludgeoning `0.5×` RES).
- [x] Updated Battle Forecast UI (`DEX`/`WIS` violet Hit badge, `DEX DC## (1/2)` Line 2, `VULN`/`RES` Line 3 tags + crimson/blue damage range tint), `Mess::Get` item help text (`| DEX/WIS Save (Half)`), Studio Tab 2 toggle (`enable_5e_saves`) & telemetry formatting, unit tests, and [[08-Rules-Reference/04-Spell-Saves-and-Resistances]].

**Toggle:** `enable_5e_saves`

---

### Slice 1.9 — BG3-Proportional HP Pools & Speed-Double Removal — **[DONE]**
**Implemented:**
- [x] Hooked **`f_002F3AC0` (`Unit::GetMaxHp`, `code093.c`, 27 active hooks)** to scale Max HP pools to BG3 proportions (`hp_scale_pct = 60` default → Ch. 1–2 Brigands `24 HP → 14 HP`, Chrom `20 HP → 12 HP`, Endgame `80 HP → 48 HP`) and auto-clamp live `Unit + 0x8F` (Current HP) on loaded saves / hot-reload without mutating permanent `Unit + 0x84` growth deltas.
- [x] Disabled Awakening's **`SPD >= +5` Follow-Up doubling** inside **`f_003EEA6C`** (`side+0x2C = 1`, clearing `side+0x1C & 0x40`, preserving Brave weapons) via `disable_spd_double = 1`, cleanly paving the way for BG3 Action / Bonus Action & promoted Extra Attack choice in Pillar 4!
- [x] Added live hot-reload **`Max HP Scale (%)`** spinbox (`25–100%`) and **`Disable SPD >= +5 Double Attacks`** toggle in Studio Tab 2 + unit tests.

**Toggles:** `hp_scale_pct` (`60` default, `100` = vanilla), `disable_spd_double` (`1` default)
**Next Playtest Check:** Test Ch. 1–2 pacing with 60% HP & no speed-doubling; decide afterward whether early-game stat modifier floor (`fe5e_stat_to_mod` at stats `4..8`) still needs a small bump.

---

### Slice 1.10 — BG3 / 5e Healing Staves & Potions (`f_002B3510`) — **[DONE]**
**Implemented:**
- [x] Hooked **`f_002B3510` (`Unit::GetHealPower`, `code081.c`, 29 active hooks)** covering both **Healing Staves** (*Heal `1d8+MAG`*, *Mend `2d8+MAG`*, *Physic `1d6+MAG`*, *Recover `3d8+MAG`*, *Fortify `2d6+MAG`*, *Kneader `1d4+MAG`*, *Goddess Staff Full*) and **Potions** (*Vulnerary `2d4+2`*, *Concoction `4d4+4`*, *Elixir Full*).
- [x] Added live `Mess::Get` (`MIID_H_*`) 5e healing dice descriptions for all 10 healing items, Studio Tab 2 `enable_5e_healing` toggle + `💚 [5E HEAL]` roll telemetry, and unit tests.

**Toggle:** `enable_5e_healing`
