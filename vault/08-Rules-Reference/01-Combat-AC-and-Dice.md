---
doc_type: rules-reference
pillar: pillar-1-combat-5e
status: active
updated: 2026-12-19
tags:
  - rules-reference
  - bg3-comparison
  - combat
  - 5e
  - armor-class
  - dice
---

# Fire Emblem: Awakening 5e — Combat Rules & BG3 Comparison

This document is the **living gameplay manual** for **Fire Emblem: Awakening 5e**. It records every mechanic currently implemented in-game, the exact math behind it, and how it compares to **Baldur's Gate 3 (D&D 5e)** and **Vanilla Fire Emblem: Awakening**.

> **Live Implementation Status:**
> - **Implemented & Active:** Slices `1.1`, `1.2`, `1.3`, and `1.4` (BG3 Class Armor Tiers, Terrain Cover, Live Battle Forecast Hit%/Crit%/Dice-Range/Formula/ADV-DIS/Modifiers rendered natively on-screen, `1d20` Attack Rolls, Nat 20 / Nat 1, Halfling Luck, Heavy Armor Clang Deflection, BG3 `+1/+2/+3` Weapon Enhancement, Weapon Rank Mastery, Effective Advantage + `-4 AC` Anti-Armor + `+2d6` Slayer Dice, Killer `19–20` Crit Range, Rolled Weapon Dice Damage & BG3 Double-Dice Crits).
> - **Next Up:** Slice `1.5` (Full Advantage & Disadvantage Tactical Triggers — Weapon Triangle, Flanking/Pair-Up, Cover, Ranged-in-Melee).

---

## 1. Side-by-Side Overview: Awakening 5e vs. Baldur's Gate 3 vs. Vanilla FE

| Mechanic | Vanilla FE: Awakening | Baldur's Gate 3 (D&D 5e) | **FE: Awakening 5e (Implemented)** |
| :--- | :--- | :--- | :--- |
| **Hit Roll** | 2RN (`(rn1+rn2)/2 < Hit - Avo`) | `1d20 + Prof + Mod + Wpn >= AC` | **Exact BG3:** `1d20 + Prof + Mod + Skl/2 + Wpn + Slayer >= Effective AC` |
| **Nat 20** | Separate Crit roll (`rn3 < Crit`) | Auto-Hit + Critical Hit (double dice) | **Exact BG3:** Automatic Hit + Critical Hit (plays FE crit cut-in) |
| **Nat 1** | Can still hit at 100% Hit | Automatic Critical Miss | **Exact BG3:** Automatic Critical Miss (unless saved by Halfling Luck) |
| **Armor Class (AC)** | None (separate `Avo` & flat `Def`) | Single universal AC from Class/Armor + Dex + Cover | **Exact BG3:** Single AC from Class Armor Tier (Heavy / Medium / Light / Robes / UnarmoredDef) + Terrain Cover |
| **Heavy Armor Miss Visual** | Sidestep dodge on miss | Attack clangs off plate armor | **Custom Polish:** Non-Nat-1 misses vs Heavy Armor play FE's metallic **`0`-damage CLANG ("No Damage!")** animation; Nat 1s still whiff |
| **Luck (`LCK`)** | Adds minor Hit/Avo/Dodge | *Halfling Luck* rerolls Nat 1s once | **BG3 Halfling Luck:** Units with **`LCK >= 20`** automatically reroll any Nat 1 once (must keep new roll); forecast reflects exact odds (up to 99%) |
| **Weapon Tiers** | Higher Might/lower Hit | `+1` / `+2` / `+3` Enhancement to Hit & Damage | **Exact BG3:** Steel (`+1`), Silver (`+2`), A-Rank/Legendary (`+3`) add directly to Attack Rolls |
| **Killer Weapons** | `+30` Crit% | Expanded Crit Range (`19–20`) | **Exact BG3:** Native FE Crit `>= 25` (*Killing Edge, Killer Lance/Axe/Bow, Ruin*) crits on **`19–20`** (`10%` normal / `19%` Advantage) |
| **Anti-Armor Weapons** | `3×` Weapon Might vs Armored | Piercing / bludgeoning cracks armor + slayer dice | **Exact BG3:** *Armorslayer, Hammer, Heavy Spear, Rapier* grant **Advantage (`2d20`) + `-4 AC` pierce + `+2d6` Slayer Dice** (`+4d6` on Crit) vs Armored |
| **Slayer Weapons** | `3×` Weapon Might vs Type | Slayer weapons (*Dragon Slayer*) add bonus accuracy & dice | **Exact BG3:** *Wyrmslayer, Falchion, Beast Killer, Bows/Wind vs Fliers* grant **Advantage (`2d20`) + `+2d6` Slayer Dice** (`+4d6` on Crit) vs matching types |
| **Weapon Rank Mastery** | Minor passive Atk/Hit | Fighting Styles / Weapon Mastery | **BG3-Adapted:** Character's personal rank (`Unit+0xBE..+0xC3`) grants **C:** `+1 Dmg`, **B:** `+1 Atk / +2 Dmg`, **A:** `+2 Atk / +3 Dmg` |
| **Advantage / Disadvantage** | None | `max(2d20)` / `min(2d20)`, strict cancellation | **Live** for Effective/Slayer weapons + debug override (more tactical triggers in Slice 1.5) |
| **Damage Rolls** | Flat `Atk - Def`, `3×` on Crit | Rolled weapon dice (`1d8 + Mod`), double dice on Crit | **Exact BG3:** Rolled `weapon_dice + Mod + WpnEnch + RankDmg (+2d6 Slayer)` with **no Def subtraction**; **Crit doubles all rolled dice** (Awakening's `3×` bypassed) |
| **Magic Defense** | Flat `Res` subtraction | Single AC for Spell Attacks; **Saving Throws** bypass AC | *Planned in Slice 1.8 (`RES` = Magic/Wis Save Mod)* |

---

## 2. Core Math: Stats, Modifiers & Proficiency

Because Fire Emblem: Awakening stats scale from `0` up to `50` (while BG3 ability scores cap around `20–24`), Awakening 5e uses a **bounded-accuracy modifier curve** (`fe5e_stat_to_mod` in `src/rules5e/fe5e_combat.c`):

- **Stats `0–20`:** `mod = (stat - 6) / 3` (integer truncation toward zero)
  - `0–3` → `-2` to `-1` | `4–8` → `+0` | `9–11` → `+1` | `12–14` → `+2` | `15–17` → `+3` | `18–20` → `+4`
- **Stats `21–50`:** `mod = 4 + (stat - 20) / 5`
  - `25` → `+5` | `30` → `+6` | `35` → `+7` | `40` → `+8` | `50` → `+10`

### Proficiency Bonus (`fe5e_proficiency_bonus`)
Tuned to **BG3's Level 1–12 Bounded Accuracy curve (`+2` → `+4`)** so equal-level promoted fights stay in the tactical `55–75%` Normal / `40–56%` Disadvantage sweet spot while overleveled builds still crush lower-tier foes:

| Unit Tier & Level | Proficiency Bonus |
| :---: | :---: |
| Unpromoted Lv `1–10` | **`+2`** |
| Unpromoted Lv `11–20` / Promoted Lv `1–10` | **`+3`** |
| Promoted Lv `11–20` | **`+4`** |

### Attack Bonus Formula
```text
Attack Bonus = Proficiency Bonus (+2 / +3 / +4)
             + Primary Mod (STR, SPD/DEX for Bows & Finesse, or MAG for magic)
             + (SKL Mod / 3)           [+1 at SKL 15-29, +2 at SKL 30-44, +3 at SKL 45+]
             + Weapon Enhancement      (+0 / +1 / +2 / +3)
             + Weapon Rank Mastery Hit (+0 E/D/C/B, +1 A)
             + Pair-Up Partner Atk     (+1 if applicable; Healer Bless rolls +1d4 separately)
```

### Damage Roll Formula (Slice 1.3)
```text
Static Damage Bonus = Primary Mod (STR or MAG)
                    + Weapon Enhancement (+0 / +1 / +2 / +3)
                    + Weapon Rank Mastery Dmg (+0 E/D, +1 C, +2 B, +3 A)

Normal Hit  = roll(Weapon Dice) + Static Bonus (+ 3d6 if Effective/Slayer)   [min 1]
Critical    = roll(2 × Weapon Dice) + Static Bonus (+ 6d6 if Effective)      [min 1]
```
*(No flat `Def`/`Res` subtraction — armor is handled by AC, matching BG3/5e!)*

#### Base Weapon Dice Mapping (Starter Table — Customizable Per-Weapon in Slice 1.6)
| FE Weapon Might | 5e Base Dice | Crit Dice |
| :---: | :---: | :---: |
| `<= 4` | `1d4` | `2d4` |
| `5–6` | `1d6` | `2d6` |
| `7–9` | `1d8` | `2d8` |
| `10–12` | `1d10` | `2d10` |
| `13–15` | `1d12` | `2d12` |
| `16+` | `2d8` | `4d8` |

---

## 3. Armor Class (AC) & BG3 Class Armor Tiers

Just like BG3, **Armor Class is a single universal defense score** representing whether an incoming attack gets past armor or evasion to deal damage. Because Fire Emblem has no separate armor equipment slot, **every one of Awakening's 83 `JobData` classes is mapped to its authentic BG3 Armor Tier**:

### Tier Formulas (Clamped `[8..30]` after Cover)

| BG3 Armor Tier | Formula | Speed Penalty? | Example AC Progression |
| :--- | :--- | :---: | :--- |
| **Heavy Armor** | `DEF <= 20`: `14 + max(0, (DEF - 8) / 3)`<br>`DEF > 20`: `18 + (DEF - 20) / 5` | **No** (ignores slow SPD!) | `DEF 8`→**14** (Ring), `DEF 14`→**16** (Chain), `DEF 20`→**18** (Plate), `DEF 25`→**19**, `DEF 30`→**20**, `DEF 50`→**24** |
| **Medium Armor** | `min(17, 12 + max(0, (DEF - 6) / 4)) + clamp(SPD Mod, 0, +2)` | **No** (Dex floored at 0, capped at `+2`) | Lv1 Lord (`DEF 7, SPD 8`)→**12**; Mid Hero (`DEF 14, SPD 15`)→**16**; Late Great Lord (`DEF 22, SPD 20`)→**18** |
| **Light Armor** | `(Promoted ? 12 : 11) + SPD Mod` | Yes (uses full Dex) | Lv1 Thief (`SPD 11`)→**12**; Promoted Assassin (`SPD 20`)→**16**; Endgame Swordmaster (`SPD 35`)→**19** |
| **Robes / Unarmored** | `10 + SPD Mod` | Yes (uses full Dex) | Base Mage (`SPD 8`)→**10**; Fast Sage (`SPD 20`)→**14** |
| **Unarmored Defense** | `10 + max(0, SPD Mod) + max(0, DEF Mod)` | **No** (BG3 Barbarian!) | Early Barbarian (`SPD 12, DEF 8`)→**12**; Mid Berserker (`SPD 18, DEF 12`)→**16**; High-stat Berserker/Manakete scales with both |

### Terrain Cover Bonus (BG3 / 5e Cover Rules)
Read live from `BattleSide->TerrainData`:
- **Plain (`0` FE Def):** `+0 AC`
- **Forest / Pillar (`1` FE Def):** **`+2 AC`** (*5e Half Cover*)
- **Fort / Throne (`2–3` FE Def):** **`+4` to `+5 AC`** (*5e Three-Quarters Cover*)

### Complete Class-to-Tier Roster (All 83 `JobData` Entries)
- **Heavy (10 entries / 6 classes):** Knight, General, Paladin, Great Knight, Conqueror, Grima.
- **Medium (40 entries / 24 real + 4 special):** Lord, Great Lord, Tactician, Grandmaster, Cavalier, Dark Knight, Bow Knight, Fighter, Warrior, Mercenary, Hero, Pegasus Knight, Falcon Knight, Dark Flier, Wyvern Rider, Wyvern Lord, Griffon Rider, War Monk, War Cleric, Soldier, Villager, Merchant, Revenant, Entombed (+ Mirage, Dread Fighter DLC slot `#80`, Bride DLC slot `#81`, Dummy).
- **Light (18 entries / 11 classes):** Myrmidon, Swordmaster, Thief, Assassin, Trickster, Archer, Sniper, Troubadour, Valkyrie, Dancer, Lodestar.
- **Robes (10 entries / 6 classes):** Mage, Sage, Dark Mage, Sorcerer, Priest, Cleric.
- **Unarmored Defense (5 entries / 4 classes):** Barbarian, Berserker, Taguel, Manakete.

---

## 4. Weapon Enhancement, Killer Crits & Effective / Slayer Rules

All weapon flags are read directly from Awakening's live `ItemData*` (`BattleSide + 0x0C`) and `JobData*` (`Unit + 0x68`) tables with **zero hardcoding**:

### Weapon Enhancement Bonus (`ItemData + 0x1C` WEXP & `+ 0x20` Might)
- **Common (`+0`):** Bronze / Iron (`wexp <= 16` and `might < 13`)
- **Uncommon (`+1`):** Steel / C-Rank (`wexp >= 36`)
- **Rare (`+2`):** Silver / B-Rank (`wexp >= 61`)
- **Very Rare / Legendary (`+3`):** Brave / A-Rank (`wexp >= 91`) or high-might Prf weapons (`might >= 13`, e.g. *Exalted Falchion, Ragnell, Gradivus, Parthia, Helswath*)

### Expanded Critical Range (`ItemData + 0x22`)
- Any weapon with native FE Crit **`>= 25`** (*Killing Edge, Killer Lance, Killer Axe, Killer Bow, Ruin, Sol Katti*) expands the critical hit range from **`20`** to **`19–20`** (`10%` Normal, `19%` Advantage), matching BG3's *Champion / Knife of the Undermountain King* mechanic.

### Effective / Slayer Weapons (`ItemData + 0x30` & `JobData + 0x5A`)
Awakening's exact effectiveness bitmasks: `0x01` Flier, `0x02` Dragon, `0x04` Beast/Mounted, `0x10` Armored, `0x20` Monster/Fell Dragon.
- **All Effective Matchups** (*Armorslayer, Hammer, Heavy Spear, Rapier, Wyrmslayer, Falchion, Beast Killer, Bows/Wind vs Fliers*):
  - Grant **Advantage (`2d20`, take highest)** on the Attack Roll (doubles Crit odds & slashes Nat 1 fumbles; cancels cleanly against Disadvantage per 5e rules).
  - Add **`+3d6` Slayer Damage Dice** on Hit (echoing FE's iconic `3×` effectiveness punch, doubled to **`+6d6`** on a Critical Hit!).
- **Anti-Armor Bonus (`0x10` — *Armorslayer, Hammer, Heavy Spear, Rapier* vs *Knight, General, Great Knight*):**
  - **ALSO pierces `-4 AC`** directly (clamped `>= 8`), turning e.g. an **AC 24 General** into **AC 20 with Advantage**!

### Unit Weapon Rank Mastery (`Unit + 0xBE..+0xC3`)
| Character Weapon Rank | Attack Bonus | Damage Bonus | BG3 Equivalent |
| :---: | :---: | :---: | :--- |
| **E** (`1–15`) / **D** (`16–35`) | `+0` | `+0` | Basic Proficiency |
| **C** (`36–60`) | `+0` | **`+1`** | Fighting Style |
| **B** (`61–90`) | `+0` | **`+2`** | Weapon Mastery |
| **A** (`91`) | **`+1`** | **`+3`** | Grandmaster / Expertise |

---

## 5. Luck (`LCK`) — BG3 Halfling Luck

- **Threshold:** Any unit with **`LCK >= 20`** gains **Halfling Luck**.
- **Combat Effect:** Whenever an attack die lands on a **Nat 1**, it is automatically rerolled **once** (`1d20`). The unit must use the new roll (a double-1 still fumbles).
- **Forecast Math:** The Battle Forecast displays the exact lucky probability (`p_die = 21 * successes / 400`, raising the normal `95%` hit ceiling to **`99%`** because only a `1-in-400` double-1 misses!).

---

## 6. Heavy Armor Deflection Animation

- When a non-Nat-1 attack fails to meet a **Heavy Armor** defender's Effective AC (and no offensive proc skill is active):
  - Instead of playing Awakening's nimble sidestep dodge animation, the hook routes the strike through Awakening's `Hit (0 damage)` path so the game plays the **metallic CLANG / "No Damage!" deflect animation & SFX**.
  - **Nat 1 Critical Misses** still play the normal **MISS** whiff animation!

---

## 7. Advantage, Disadvantage & Weapon Triangle Flip-Flop (Slice 1.5)

- **Core 5e Rule:**
  - **Advantage (`ADV`):** Roll **`2d20`**, keep the **higher** die (nearly doubles Crit chance and cuts Nat 1 fumbles to `0.25%`).
  - **Disadvantage (`DIS`):** Roll **`2d20`**, keep the **lower** die.
  - **Independent Per Side:** Each side's roll mode is evaluated independently (e.g. Sword attacking Axe gets `ADV`; Axe counterattacking Sword gets `DIS`).
  - **Strict 5e Cancellation (`CXL`):** Any Advantage + any Disadvantage cancel out completely to a Normal `1d20` roll (never double-stacks).
- **Active Automatic Triggers (`enable_5e_advantage`):**
  - **Effective / Slayer Matchups (`EFF`):** Always grant **Advantage** (e.g., Rapier/Hammer vs Armored, Bow vs Flier).
  - **Weapon Triangle (`Sword > Axe > Lance > Sword`) — Live Hot-Reload Flip-Flop (`weapon_triangle_mode` in Studio Tab 2):**
    - **`0: OFF`** — Neutral (no Weapon Triangle bonus).
    - **`1: ADV / DIS` (Aggressive, default)** — Winner gains **Advantage** (`WT+`), loser suffers **Disadvantage** (`WT-`). Participates in strict 5e cancellation (e.g., Rapier vs Armored Lance = `EFF` + `WT-` → **`CXL`** Normal roll, while still keeping `-4 AC` pierce and `+2d6` Slayer dice!).
    - **`2: +2 / -2 ATK` (BG3 High-Ground Style)** — Winner gains **`+2`** (`WT+2`) and loser takes **`-2`** (`WT-2`) to the Attack Roll without cancelling Advantage/Disadvantage.
- **Pair-Up (Slice 1.5b):** Strictly distinct from Flanking — Pair-Up grants support-scaled Awakening stat boosts, class-role 5e passives (e.g., Healer `Bless +1d4`, Heavy `Shield Wall +2 AC`, Striker `19–20 Crit`), and transparent `1d20` Dual Strike/Guard checks without giving free Advantage. See full tables & tuning reference in [[08-Rules-Reference/02-Pair-Up-and-Duals]].
- **Deferred to Pillar 3 (Free Movement):** Physical Flanking (separate units positioned around an enemy) and Threatened / Ranged-in-Melee.

---

## 8. In-Game Battle Forecast Display (Slice 1.4 & 1.5)

Awakening's native top-screen (`f_001FD9B0` / `f_00416854`) and bottom-screen (`f_002E169C`) Battle Forecasts are hooked via `f_002E0818` and `f_002E23B8` using Awakening's own UTF-16LE font primitives (`f_00302408` string width measurement + `f_002F0854` native text renderer), updating live every frame as you swap weapons or flip Studio toggles:

- **Atk Row (`y=148`):** Shows exact **`min-max` damage range** (e.g. `1-15`, `8-19`, or bold crimson **`13-32`** when Slayer `+2d6` is active) with symmetric hyphen spacing instead of FE's single static integer; the **`×2` / `×4`** follow-up badge is shifted outside the parchment card border (`f_002E23B8` hook) like a clean external flag so it never clips into the damage range.
- **Hit Row (`y=164`):** Shows exact 5e Hit% plus a green **`ADV`**, red **`DIS`**, or amber **`CXL`** (cancelled) badge next to `%`.
- **Crit Row (`y=180`):** Shows exact 5e Crit% plus an amber **`19+`** badge when wielding a Killer weapon.
- **5e Breakdown Lines Below Each Card (`y=197 / 210 / 223`):**
  1. **Dice Formula:** e.g., **`1d12+7`** or **`1d10+2d6+10`** (updates live when switching weapons!).
  2. **Attack Roll vs AC:** e.g., **`+13 v AC20 ADV`** (green for Advantage, red for Disadvantage, amber **`CXL`** when cancelled).
  3. **Active Bonus & Reason Tags:** Compact tags — **`EFF`** (Effective/Slayer), **`WT+`/`WT-`/`WT+2`/`WT-2`** (Weapon Triangle), **`-4AC`** (Armor Pierce), **`W+1`/`W+2`/`W+3`** (Weapon Enhancement), **`R:C`/`R:B`/`R:A`** (Weapon Rank Mastery), **`LK`** (Halfling Luck).

---

## 9. Hot-Reload Debug Toggles

All Pillar 1 rules can be toggled live in **GTK Studio Tab 2** (`work/debug_overrides.cfg`) without restarting:
- `enable_5e_hit_forecast` (`0/1`) — Drives top-screen Battle Forecast Hit% & Crit% via `f_003EEA6C` & live `f_001FD9B0` sync.
- `enable_5e_attack_rolls` (`0/1`) — Drives live combat via `1d20 + Mod vs AC` (intercepting verified 2RN/1RN call sites in `f_002681E0` & `f_002687E0`).
- `enable_5e_damage_rolls` (`0/1`) — Drives live combat damage via rolled BG3 weapon dice + `+2d6` Slayer dice + Weapon Rank Mastery (doubling dice on Crit and bypassing Awakening's `3×` crit triple).
- `enable_5e_forecast_ui` (`0/1`) — Renders native `min-max` damage range, `1dX+Y` dice formula, `ADV`/`DIS`/`CXL` badges, AC, and active modifiers directly on Awakening's Battle Forecast.
- `enable_5e_advantage` (`0/1`) — Enables automatic 5e Advantage/Disadvantage triggers (Effective/Slayer + Weapon Triangle).
- `weapon_triangle_mode` (`0=OFF, 1=ADV/DIS, 2=±2 ATK`) — Live hot-reload flip-flop comparing Aggressive Weapon Triangle (`ADV`/`DIS` with cancellation) vs BG3 High-Ground style (`+2`/`-2` Attack Roll).
- `force_roll_mode` (`0=AUTO, 1=NORMAL, 2=ADVANTAGE, 3=DISADVANTAGE`) — Force Advantage/Disadvantage for playtesting.
- `force_d20` (`0=Random, 1..20`) — Deterministic die override for testing Nat 1, Halfling Luck, Nat 20, Killer 19, and exact AC ties.
