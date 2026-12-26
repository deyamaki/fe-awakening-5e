# Fire Emblem: Awakening 5e — Complete Rules & Changes Guide

This document is the **complete, exhaustive reference** for every gameplay rule changed from vanilla **Fire Emblem: Awakening** into **D&D 5e / Baldur's Gate 3** mechanics in **FE: Awakening 5e**.

There are **no hidden mechanics or undocumented rules** — every formula, threshold, class tier, item tweak, AI behavior, and exception implemented in the codebase is listed below.

> **Using this guide with an LLM:** This file is self-contained. You can paste or attach `RULES_GUIDE.md` into ChatGPT, Claude, Gemini, or any local LLM and ask questions like *"How does Pair-Up work for a Cleric?"*, *"Why did my Archer have Disadvantage?"*, *"How does Forging work?"*, or *"What's the best way to deal with a 20 AC General?"* and it will have every exact rule and number.

---

## Quick Overview: Vanilla Awakening → Awakening 5e / BG3

| System | Vanilla FE: Awakening | **FE: Awakening 5e (Active)** |
| :--- | :--- | :--- |
| **Hit / Dodge** | 2RN (`Hit - Avo`), separate `Def`/`Res` | **`1d20 + Attack Bonus >= Target AC`** (Nat 20 = Auto-Hit + Crit, Nat 1 = Auto-Miss) |
| **Damage** | Flat `Atk - Def` (or `Mag - Res`), `3×` Crit | **Rolled Weapon Dice** (`1d8 + Mod`, etc.) with **no Def/Res subtraction**; Crits **double all rolled dice** |
| **Armor / Defense** | Separate `Avo` & `Def` stats | Single **Armor Class (AC)** from **5 BG3 Class Armor Tiers** + Terrain Cover (`+2/+4/+5`) |
| **Speed Doubling** | `SPD >= foe + 5` attacks twice | **Disabled** (Brave weapons still strike twice; Promoted classes get **2 Main Actions** instead!) |
| **Counterattacks** | Defender automatically counterattacks | **Disabled** (BG3 one-sided attacks; melee retaliation happens via **Opportunity Attacks**) |
| **Max HP** | Vanilla FE HP pools | **Scaled to 60%** (`hp_scale_pct = 60`) to match BG3/5e dice lethality |
| **Turn Order** | Player Phase → Enemy Phase → Ally Phase | **Individual Initiative Queue** (`1d4 + DEX`, Linked Turns, Roll-on-Aggro) |
| **Action Economy** | Move once → 1 action → turn ends | **1 Main Action** (**2** for Promoted/Master classes) + **1 Bonus Action** + **1 Reaction/Round** + **Split Movement** |
| **Movement & Range** | Rigid square tile grid | **Continuous Free Movement** in meters (`1 tile = 1.5m`), any-angle trails, Euclidean rings (`1.50u`/`3.50u`) |
| **Bows** | Range 2 only | **Range 1–3** (Longbow **1–4**); shooting while Threatened in melee imposes **Disadvantage** |
| **High-Tier Magic** | Hits `Res` like any other tome | **22 Tomes are DEX/WIS Saving Throws** (bypass AC, Half Damage on save, `0%` Crit) + **0.5×/2× Damage Affinities** |
| **Forging** | 8 pips (`+5 Mt / +25 Hit / +15 Crit`) | **Bounded 5e Forging:** `4` total pips (`3 Mt / 2 Hit-or-DC / 2 Crit`), **`3×` gold cost** |
| **Healing Potions** | Flat `10 / 20 / Full HP` (`3` uses each) | **BG3 Dice & Uses:** Vulnerary `2d4+2` (2 uses), Concoction `4d4+4` (1 use), Elixir `8d4+8` (1 use) |
| **Pair-Up** | Huge stats + % Dual Strike/Guard | Awakening stat buffs + **Class-Role 5e Passives** + **`1d20 >= DC` Dual Strike/Guard** + **50% Shared EXP** |
| **Skills & Auras** | Vanilla FE % procs & 4-tile adjacency | **7 Continuous Ring Auras** + **25 5e Combat Passive Skills** (all visible live on Forecast & Stat Sheet) |
| **Enemy AI** | Grid-based vanilla FE AI | **Continuous Euclidean AI** with **6 BG3 Personalities** (High Ground, Save Spells, Dash, Disengage, Kiting, OA avoidance) |
| **Camera** | Fixed north-facing isometric angle | **360° Free Tactical Camera** (Right Stick Yaw/Pitch, R+RY Zoom, R3 Reset) |

---

## 1. Core Stats, Modifiers, Proficiency & Scaling

### Stat → 5e Ability Modifier Curve
Awakening stats grow up to `50` instead of D&D's `20`, so every stat (`STR`, `MAG`, `SKL`, `SPD`, `DEF`, `RES`) converts to a bounded 5e modifier:
- **Stats `0–20`:** `mod = (stat - 6) / 3` *(integer truncation toward zero)*
  - `0–3` → `-2` to `-1` | `4–8` → `+0` | `9–11` → `+1` | `12–14` → `+2` | `15–17` → `+3` | `18–20` → `+4`
- **Stats `21–50`:** `mod = 4 + (stat - 20) / 5`
  - `25` → `+5` | `30` → `+6` | `35` → `+7` | `40` → `+8` | `50` → `+10`

### Proficiency Bonus (Bounded `+2` to `+4`)
| Unit Tier & Level | Proficiency Bonus |
| :--- | :---: |
| Unpromoted Lv `1–10` | **`+2`** |
| Unpromoted Lv `11–20` or Promoted Lv `1–10` | **`+3`** |
| Promoted Lv `11–20` | **`+4`** |

### Global Combat Pacing Rules
- **60% Max HP Scaling (`hp_scale_pct = 60`):** Base Max HP for all units (Player, Enemy, Ally, Boss) is scaled to **60%** of vanilla (`HP+5` skill / tonic bonuses are added cleanly after scaling) so combat pacing matches 5e weapon dice.
- **No Speed Doubling (`disable_spd_double = 1`):** Having `SPD >= foe + 5` no longer grants a free follow-up strike. **Brave weapons** (*Brave Sword/Lance/Axe/Bow, Celica's Gale, Waste*) still strike twice. Instead, high `SPD` powers **Initiative**, **Light/Medium/Robes AC**, **Finesse/Bow Attack & Damage**, and **DEX Saving Throws**.
- **No Automatic Counterattacks (`disable_counterattacks = 1`):** Attacks are one-sided like BG3 — defenders do not counterattack on the attacker's turn. Melee control is enforced via **Opportunity Attacks** and **Threatened Disadvantage** instead.

---

## 2. Combat: Attack Rolls, Armor Class, Advantage & Crits

### Attack Roll Formula
```text
d20 Roll + Attack Bonus >= Effective Target AC

Attack Bonus = Proficiency (+2 / +3 / +4)
             + Primary Ability Mod (STR, SPD for Bows/Finesse, or MAG for Magic)
             + Precision Bonus (SKL Mod / 3 -> +1 at SKL 15-29, +2 at 30-44, +3 at 45+)
             + Weapon Enhancement (+0 / +1 / +2 / +3)
             + Weapon Accuracy Bonus (+1 on El-tier & Arc-tier tomes)
             + Forged Hit Pips (+0..+2)
             + Weapon Rank Mastery Hit (+1 at A-Rank)
             + Pair-Up Partner Atk (+1 flat; Healer Bless rolls +1d4 separately!)
             + Ring Auras (Charm +1, Tantivy +1)
             + Passive Skills (Hit+20, Gamble -2, Rhythm/Burn/Fighter/Patience/Prescience/Underdog)
             + High / Low Ground (+2 / -2 on ranged attack rolls only)
             + Weapon Triangle (+2 / -2 ONLY if weapon_triangle_mode = 2)
```

### Critical Hits, Critical Misses & Halfling Luck
- **Natural 20 (or Expanded Crit Range `19–20`, `18–20`, floor `17–20`):** Automatic Hit + Critical Hit. **All rolled dice are doubled** (Weapon Dice + Slayer Dice + Pair-Up Dice + Gamble Dice). Flat bonuses are added once. Vanilla Awakening's `3×` crit multiplier is bypassed.
- **Natural 1:** Automatic Critical Miss regardless of Attack Bonus.
- **BG3 Halfling Luck (`LCK >= 20`):** Any unit with **`LCK >= 20`** automatically rerolls a Natural 1 **once** and must keep the new result. This raises the normal `95%` hit ceiling to **`99%`** (only a 1-in-400 double-1 misses) and is reflected accurately in the Battle Forecast.
- **Heavy Armor Deflection Visual:** When a non-Nat-1 attack misses a Heavy Armor defender, the game plays Awakening's metallic **`0`-damage CLANG ("No Damage!")** animation instead of a nimble sidestep. Nat 1s still whiff cleanly.

### Armor Class (AC) — 5 BG3 Class Armor Tiers
Every one of Awakening's 83 classes maps to a BG3 Armor Tier. Final AC is clamped to `[8..30]` after Cover, Pair-Up, Ring Auras, and Passive Skills:

| BG3 Armor Tier | Base AC Formula | SPD Penalty? | Classes |
| :--- | :--- | :---: | :--- |
| **Heavy Armor** | `DEF <= 20`: `14 + max(0, (DEF-8)/3)`<br>`DEF > 20`: `18 + (DEF-20)/5` | **No** | Knight, General, Paladin, Great Knight, Conqueror, Grima |
| **Medium Armor** | `min(17, 12 + max(0, (DEF-6)/4)) + clamp(SPD Mod, 0, +2)` | **No** *(Dex floored at 0, capped at +2)* | Lord, Great Lord, Tactician, Grandmaster, Cavalier, Dark Knight, Bow Knight, Fighter, Warrior, Mercenary, Hero, Pegasus/Falcon/Dark Flier, Wyvern/Griffon Rider, War Monk/Cleric, Soldier, Villager, Merchant, Revenant, Entombed, Dread Fighter, Bride |
| **Light Armor** | `(Promoted ? 12 : 11) + SPD Mod` | Yes | Myrmidon, Swordmaster, Thief, Assassin, Trickster, Archer, Sniper, Troubadour, Valkyrie, Dancer, Lodestar |
| **Robes / Unarmored** | `10 + SPD Mod` | Yes | Mage, Sage, Dark Mage, Sorcerer, Priest, Cleric |
| **Unarmored Defense** | `10 + max(0, SPD Mod) + max(0, DEF Mod)` | **No** | Barbarian, Berserker, Taguel, Manakete |

- **Terrain Cover Bonus (added to AC and DEX Saving Throws):**
  - Plain (`0` FE Def): **`+0`**
  - Forest / Pillar (`1` FE Def): **`+2`** *(Half Cover)*
  - Fort / Throne (`2–3` FE Def): **`+4` to `+5`** *(Three-Quarters Cover)*

### Advantage, Disadvantage & Strict 5e Cancellation
- **Advantage (`ADV`):** Roll **`2d20`**, keep the **higher** die.
- **Disadvantage (`DIS`):** Roll **`2d20`**, keep the **lower** die.
- **Strict Cancellation (`CXL`):** Any number of Advantage sources + any number of Disadvantage sources cancel out completely to a Normal `1d20` roll.
- **All Active Sources of Advantage / Disadvantage:**
  1. **Effective / Slayer Matchup (`ADV`):** Attacking a matching unit type (e.g., Bow/Wind vs Flier, Rapier/Hammer vs Armored, Falchion/Wyrmslayer vs Dragon, Beast Killer vs Mounted).
  2. **Weapon Triangle (`Sword > Axe > Lance > Sword`):**
     - Default (`weapon_triangle_mode = 1`): Winner gets **`ADV`**, loser gets **`DIS`** (participates in strict 5e cancellation).
     - Optional toggle (`weapon_triangle_mode = 2`): Flat **`+2` / `-2` Attack Roll** (does not cancel Adv/Dis).
     - Optional toggle (`weapon_triangle_mode = 0`): OFF.
  3. **Threatened Ranged Attack (`DIS`):** Making a ranged attack (Bow, Attack-Roll Tome, or Thrown weapon beyond melee reach) while standing within any active hostile's melee reach (`1.50u` / `2.25m`).
  4. **Weapon Breaker Skills (`ADV` / `DIS`):** Attacker having `<FoeWeapon>breaker` grants **`ADV`**; defender having `<AttackerWeapon>breaker` imposes **`DIS`**.

### BG3 High Ground & Low Ground
- Applies to **ranged attack rolls** (Bows, Attack-Roll Tomes, Thrown weapons at range). Does **not** apply to melee attacks or Saving Throw spells.
- Elevation threshold: **`>= 0.85` world units (`~1.28m`)** height difference between ground layers (stairs, cliffs, hills, walls).
  - **High Ground:** **`+2` Attack Roll**
  - **Low Ground:** **`-2` Attack Roll**

### Effective / Slayer & Anti-Armor Weapons
- **All Effective Matchups** (*Flier, Dragon, Beast/Mounted, Armored, Monster*):
  - Grant **Advantage** on the Attack Roll.
  - Add **`+3d6` Slayer Damage Dice** on Hit (doubled to **`+6d6`** on a Critical Hit!).
- **Anti-Armor Weapons** (*Armorslayer, Hammer, Heavy Spear, Rapier, Noble Rapier* vs Armored classes):
  - **Also pierce `-4 AC`** directly (clamped `>= 8`).

---

## 3. Weapons, Tomes, Potions, Mastery & Bounded Forging

All **202 items** are data-driven from [`data/weapons_5e.json`](data/weapons_5e.json) (hot-reloaded live while playing!). Every weapon's in-game help description (`Mess::Get`) displays its live 5e dice, properties, damage type, and save type automatically.

### Weapon Properties
| Property | Rule Effect | Examples |
| :--- | :--- | :--- |
| **Finesse** | Uses **`max(STR, SPD)`** for Attack Roll and Damage | Bronze/Iron Sword, Rapier, Killing Edge, Brave Sword, Sol Katti, Balmung, Beaststone/+ |
| **Ranged (DEX)** | Always uses **`SPD` (DEX)** for Attack Roll and Damage | All 20 Bows |
| **Magic** | Always uses **`MAG`** for Attack Roll and Damage | All Tomes + Levin Sword, Shockstick, Bolt Axe |
| **Heavy / Versatile / Light / Reach / Thrown** | Weapon die scale & range categories (`Thrown` = 1–2 range STR weapons) | Greataxes/Regalia (`1d12`/`2d6`), Lances (`1d10` Reach), Javelin/Hand Axe (`1d6` Thrown) |
| **Crit `19–20`** | Expanded Crit Range (`10%` Normal, `19%` Advantage) | Killer weapons, Mystletainn, Balmung, Mjölnir, Excalibur, Book of Naga, Missiletainn |
| **Crit `18–20`** | Super-Crit Range (`15%` Normal, `28%` Advantage) | **Sol Katti** (`1d8` Finesse), **Ruin** (`1d10` Necrotic) |
| **Brave** | Strikes twice per Attack Action | Brave Sword/Lance/Axe/Bow, Celica's Gale, Waste |
| **Drain** | Restores HP equal to half damage dealt (vanilla drain preserved) | Nosferatu, Sol (weapon), Aversa's Night |

### BG3 Bow Ranges (`enable_5e_bow_range = 1`)
- **Standard Bows:** Range **`1–3`** *(can fire at point-blank range 1, but being in melee reach triggers Threatened `DIS`!)*.
- **Longbow:** Range **`1–4`**.

### Weapon Dice Curves & El/Arc Tome Tuning
- **Swords:** `1d6` (Bronze) → `1d8` (Iron/Steel/Rapier/Killer/Falchion/Levin) → `1d10` (Silver/Parallel Falchion/Balmung) → `1d12` (Mystletainn) → `2d6` (Exalted Falchion/Ragnell/Mercurius/Tyrfing).
- **Lances:** `1d6` (Bronze/Javelin) → `1d8` (Iron/Spear/Shockstick) → `1d10` (Steel/Silver/Killer/Beast Killer/Blessed) → `1d12` (Luna) → `2d6` (Gradivus/Gungnir/Gáe Bolg).
- **Axes:** `1d6` (Hand/Short Axe) → `1d8` (Bronze/Iron/Tomahawk) → `1d10` (Hammer/Bolt Axe) → `1d12` (Steel/Silver/Killer/Vengeance) → `2d6` (Wolf Berg/Hauteclere/Helswath/Armads).
- **Bows:** `1d6` (Bronze) → `1d8` (Iron/Steel/Brave/Longbow/Blessed) → `1d10` (Silver/Killer/Astra) → `1d12` (Double Bow) → `2d6` (Parthia/Yewfelle/Nidhogg).
- **Tomes:**
  - **Fire (`Fire`):** Fire `1d8` → **Elfire `1d10` (`+1 Hit`)** → **Arcfire `2d6` (`+2 Hit / +1 Dmg`, `20 uses`)** → Bolganone/Valflame `2d8`.
  - **Thunder (`Lightning`):** Thunder `1d8` → **Elthunder `1d10` (`+1 Hit`)** → **Arcthunder `1d12` (`+2 Hit / +1 Dmg`, `20 uses`)** → Thoron/Mjölnir `2d8`.
  - **Wind (`Force`, Flier Slayer):** Wind `1d6` → **Elwind `1d8` (`+1 Hit`)** → **Arcwind `1d10` (`+2 Hit / +1 Dmg`, `20 uses`)** → Rexcalibur/Excalibur `2d6` → Forseti `2d8`.
  - **Dark (`Necrotic`):** Flux/Nosferatu `1d8` → Ruin `1d10` (`18–20`) → Waste/Mire `1d10` → Grima's Truth/Aversa's Night `2d6` → Goetia `2d8`.
  - **Divine (`Radiant`):** Book of Naga `2d8` (`19–20`).
- **Stones:** Beaststone `1d8` / Beaststone+ `1d10` (Finesse); Dragonstone `1d10` / Dragonstone+ `2d6` (STR, Force).

### Weapon Enhancement, Weapon Proficiency `+` Sub-Tiers & Padded `201`-WEXP Track
- **Weapon Tier Enhancement (added to Attack Roll, Spell Save DC, and Flat Damage):**
  - **Common (`+0`):** E/D-Rank (Bronze, Iron)
  - **Uncommon (`+1`):** C-Rank (Steel, Arc tomes)
  - **Rare (`+2`):** B-Rank (Silver)
  - **Very Rare / Legendary (`+3`):** A-Rank (Brave, Regalia) or high-might Prf weapons (`might >= 13`)
- **Weapon Proficiency `+` Sub-Tiers (`E → D → D+ → C → C+ → B → B+ → A → A+`, Padded `201` WEXP Track):**
  - Base letter ranks unlock **equipping** that weapon tier at **`+0` mastery**; mastering the `+` sub-tier (gold **`+`** badge on the Bottom-Screen rank pill + gold rank-up toast) unlocks **Tier-Matched Rank Mastery** (matching the equipped weapon's tier up to the unit's mastered `+` tier):

| Rank | WEXP Threshold | Unlocks | Rank Mastery Bonus (on `+` Sub-Tier) |
| :---: | :---: | :--- | :--- |
| **`E`** | `1–15` | Equip E-rank weapons | `+0` Hit / `+0` Dmg |
| **`D`** | `16–35` | Equip D-rank weapons | `+0` Hit / `+0` Dmg |
| **`D+`** | `36–55` | D-tier mastery | `+0` Hit / **`+1` Dmg** |
| **`C`** | `56–80` | Equip C-rank weapons | *(inherits `D+`)* |
| **`C+`** | `81–105` | C-tier mastery | `+0` Hit / **`+2` Dmg** |
| **`B`** | `106–135` | Equip B-rank weapons | *(inherits `C+`)* |
| **`B+`** | `136–165` | B-tier mastery | **`+1` Hit** / **`+2` Dmg** |
| **`A`** | `166–200` | Equip A-rank weapons | *(inherits `B+`)* |
| **`A+`** | `201` (MAX) | A-tier mastery | **`+1` Hit** / **`+3` Dmg** |

  - **Recruit Starting Ranks Preserved:** Every character's developer-intended starting weapon rank (`PersonData + 0x3E` / `JobData + 0x54`) is automatically remapped onto the padded `201`-WEXP scale when joining (e.g., Lon'qu still joins at **`C = 56` Swords** able to immediately wield his Killing Edge), and existing saves are auto-repaired up to each character's minimum starting rank.
  - **Weapon EXP (WEXP) Pacing:** Staves (`+2`, `+4` w/ Discipline) and E→D weapons (`+2`) stay at full vanilla gain; D+ combat WEXP is paced at `+1` (`+2` w/ Discipline).

### Bounded 5e Weapon Forging
Vanilla forging (`8` pips / `+5 Mt / +25 Hit / +15 Crit`) is replaced with a bounded 5e forge system, reflected live in the Forge UI:

| Forge Stat | 5e Cap | Effect per Pip | Notes |
| :--- | :---: | :--- | :--- |
| **Total Pips** | **`4` pips** | — | Cannot max all 3 bars — forces build choices |
| **Gold Cost** | **`3×` vanilla** | `3×` gold per stage | Balances Awakening's abundant gold |
| **`Mt` (Damage)** | **`3` pips** | **`+1` flat damage** (max `+3`) | Applies to weapons and Save Spells |
| **`Hit` (Acc / DC)** | **`2` pips** | **`+1` Attack Roll** or **`+1` Save DC** (max `+2`) | Stacks with tier enhancement (`+0..+3`) |
| **`Crit` (Range)** | **`2` pips** | **`-1` Crit Threshold** (`+5%` Crit, max `-2`, floor **`17–20`**) | `0` pips on Save Spells; max `1` pip on `18–20` weapons (Sol Katti/Ruin) |

### BG3 Healing Staves & Potions
| Item | Action Cost | 5e Healing Formula | Uses | BG3 Equivalent |
| :--- | :---: | :---: | :---: | :--- |
| **Kneader** | Main Action | `1d4 + MAG Mod` | Vanilla | Minor Cure |
| **Heal** | Main Action | `1d8 + MAG Mod` | Vanilla | Cure Wounds |
| **Mend** | Main Action | `2d8 + MAG Mod` | Vanilla | Cure Wounds II |
| **Physic** | **Bonus Action** | `1d6 + MAG Mod` (Ranged) | Vanilla | **Healing Word** |
| **Recover** | Main Action | `3d8 + MAG Mod` | Vanilla | Cure Wounds III |
| **Fortify** | Main Action | `2d6 + MAG Mod` (AoE) | Vanilla | Mass Cure Wounds |
| **Goddess Staff** | Main Action | Full Party Heal | Vanilla | Divine Restore |
| **Vulnerary** | **Bonus Action** | **`2d4 + 2`** (`4–10 HP`) | **`2` uses** | Potion of Healing |
| **Concoction** | **Bonus Action** | **`4d4 + 4`** (`8–20 HP`) | **`1` use** | Potion of Greater Healing |
| **Elixir** | **Bonus Action** | **`8d4 + 8`** (`16–40 HP`) | **`1` use** | Potion of Superior Healing |

*(Existing saves have potion & Arc-tome stacks automatically clamped to their new max uses.)*

---

## 4. Spell Saving Throws & Damage Resistances / Vulnerabilities

### Spell Attack Rolls vs. Saving Throw Spells
- **Spell Attack Rolls** (*Fire, Elfire, Thunder, Elthunder, Wind, Elwind, Flux, Nosferatu, Ruin, Waste, Levin Sword, Shockstick, Bolt Axe*): Roll `1d20 + Attack Bonus vs Target AC`. Can miss (`0` dmg) and can **Crit**.
- **Saving Throw Spells (22 High-Tier Tomes):** Completely **bypass Target AC**! The defender rolls **`1d20 + Save Mod`** vs the caster's **Spell Save DC**:
  ```text
  Spell Save DC = 8 + Proficiency + MAG Mod + Weapon Enhancement (+0..+3) + Forge Hit (+0..+2)
  ```
  - **Failed Save (`roll < DC`):** Full rolled damage.
  - **Successful Save (`roll >= DC`):** **Half damage** (`floor(dmg / 2)`, minimum `1`). Save Spells always connect and **cannot Crit (`0%`)**.
  - **DEX Save Tomes (`SPD Mod` + Prof if proficient + Terrain Cover):** *Arcfire, Bolganone, Valflame, Arcthunder, Thoron, Mjölnir, Arcwind, Rexcalibur, Forseti, Excalibur, Dying Blaze, Micaiah's Pyre, Superior Jolt, Katarina's Bolt, Wilderwind, Celica's Gale.*
  - **WIS Save Tomes (`RES Mod` + Prof if proficient):** *Book of Naga, Goetia, Grima's Truth, Mire, Aversa's Night, Expiration.*
- **Class Save Proficiencies (`+Proficiency Bonus`):**
  - **DEX Save Proficient:** All Light Armor classes + Pegasus/Falcon/Dark Flier + Griffon Rider + Bow Knight.
  - **WIS Save Proficient:** All Robes/Unarmored casters + Healers (Troubadour/Valkyrie/War Monk/Cleric) + Pegasus/Falcon/Dark Flier + Grandmaster + Dark Knight.
  - **Heavy Armored Tanks (*Knight, General, Great Knight, Conqueror*):** Proficient in neither — Save Spells are the primary counter to high-AC plate!

### Damage Type Vulnerabilities (`2×`) & Resistances (`0.5×`)
Applied before Save-for-Half halving (minimum `1` damage on a hit). If a unit is both Vulnerable and Resistant to the same damage type, they cancel to `1×`:

| Target Archetype / Class | Vulnerable (`2×` Dmg) | Resistant (`0.5×` Dmg) |
| :--- | :--- | :--- |
| **Armored** (Knight, General, Great Knight, Conqueror) | **Lightning** *(Thoron, Arcthunder, Levin Sword, Bolt Axe, Shockstick)* | **Force** *(Wind tomes, Dragonstones)* |
| **Monsters / Risen** & **Dark Casters** (Dark Mage, Sorcerer) | **Radiant** *(Falchions, Book of Naga, Blessed weapons)* | **Necrotic** *(Dark magic)* |
| **Dragons** (Manakete, Wyvern, Grima) | *(Dragon Slayer `+3d6`)* | **Fire** |
| **Pegasus / Falcon / Dark Flier** | *(Flier Slayer `+3d6`)* | **Fire**, **Lightning** |
| **Holy Casters** (Priest, Cleric, Troubadour, Valkyrie, War Monk/Cleric, Sage) | — | **Radiant**, **Necrotic** |
| **Barbarian / Berserker** | — | **Bludgeoning** *(Hammer, Log, Ladle)* |

---

## 5. Pair-Up, Duals, Continuous Ring Auras & 25 Passive Skills

### Pair-Up Stat Buffs & 6 Class-Role 5e Passives (Pair-Up Exclusive)
- Awakening's native Pair-Up stat boosts feed directly into the lead unit's 5e Ability Modifiers, Attack Bonus, and AC.
- While physically **Paired Up** (never for standing adjacent), the lead unit also gains a **Support-Scaled Class-Role 5e Passive**:

| Partner Role | Classes | **No Support** | **C / B Support** | **A / S Support** |
| :--- | :--- | :--- | :--- | :--- |
| **Healer** | Troubadour, Priest, Cleric, Valkyrie, War Monk/Cleric, Dancer | `+1` Attack Roll | **`+1d4` Attack Roll** *(Bless)* | **`+1d4` Atk & `+1` AC** |
| **Heavy Armor** | Knight, Paladin, Great Knight, General, Conqueror, Grima | `+1` AC | **`+2` AC** *(Shield Wall)* | **`+2` AC & `-1` dmg taken** *(also `-1` Guard DC)* |
| **Vanguard** | Lord, Merc, Hero, Cav, Fighter, Warrior, Fliers, Bow/Dark Knight, Villager, DLC | `+1` Damage | **`+1d4` Damage** *(doubles on Crit)* | **`+1d6` Damage** *(doubles on Crit)* |
| **Striker** | Myrmidon, Swordmaster, Thief, Assassin, Trickster, Archer, Sniper, Lodestar | `+1` Attack Roll | **Crit Range `19–20`** | **Crit `19–20` & `+1` Atk** |
| **Arcane** | Mage, Dark Mage, Sage, Sorcerer | `+1` Damage | **`+1d4` Damage** *(doubles on Crit)* | **`+1d4` Dmg & `+1` Atk** |
| **Feral** | Barbarian, Berserker, Taguel, Manakete | `+2` Damage | **`+3` Damage** | **`+4` Damage** |

### Dual Strike & Dual Guard (`1d20 >= DC`)
- Adjacent (unpaired) allies within **`1.50u` (`2.25m`)** can still trigger Dual Strike at `+2` harder DC, but **Dual Guard is exclusive to Paired-Up units**.
- Dual Strikes execute a real 5e `1d20` Attack Roll + Rolled Weapon Dice.

| Support Rank | Paired Dual Strike | Adjacent Dual Strike *(≤1.50u)* | Paired Dual Guard *(Heavy Partner)* | Adjacent Dual Guard |
| :---: | :---: | :---: | :---: | :---: |
| **None** | **DC 17** (`20%`) | **DC 19** (`10%`) | **DC 20** (`5%`) / *(DC 19 `10%`)* | **`0%`** |
| **C** | **DC 15** (`30%`) | **DC 17** (`20%`) | **DC 19** (`10%`) / *(DC 18 `15%`)* | **`0%`** |
| **B** | **DC 13** (`40%`) | **DC 15** (`30%`) | **DC 18** (`15%`) / *(DC 17 `20%`)* | **`0%`** |
| **A** | **DC 11** (`50%`) | **DC 13** (`40%`) | **DC 17** (`20%`) / *(DC 16 `25%`)* | **`0%`** |
| **S** | **DC 9** (`60%`) | **DC 11** (`50%`) | **DC 16** (`25%`) / *(DC 15 `30%`)* | **`0%`** |

### 7 Continuous Ring-Based Aura Skills
All adjacency and 3-tile aura skills use **continuous Euclidean rings** instead of 4 cardinal grid tiles (max `+2` crit range bonus from auras):

| Skill | Ring Radius | Target | 5e Effect |
| :--- | :---: | :--- | :--- |
| **Solidarity** | **`1.50u` (`2.25m`)** | Adjacent allies | **`+1` AC, `Crit Range +1`** |
| **Hex** | **`1.50u` (`2.25m`)** | Adjacent enemies | **`-2` AC** to foes |
| **Charm** | **`3.50u` (`5.25m`)** | Allies in ring | **`+1` Attack Roll, `+1` AC** |
| **Demoiselle** | **`3.50u` (`5.25m`)** | Allies in ring | **`+1` AC** |
| **Anathema** | **`3.50u` (`5.25m`)** | Enemies in ring | **`-1` AC** to foes |
| **Tantivy** | **`3.50u` (`5.25m`)** | Self *(if NO allies in ring)* | **`+1` Attack Roll, `+1` AC** |
| **Focus** | **`3.50u` (`5.25m`)** | Self *(if NO allies in ring)* | **`Crit Range +1`** |

### All 25 5e Combat Passive Skills
All 25 skills have updated in-game tooltips and reflect live on both the Battle Forecast and the Bottom-Screen Stat Sheet (Player & Enemy):

| Skill(s) | 5e Effect |
| :--- | :--- |
| **Gamble** | **`-2` Attack Roll, `+1d6` Damage** *(doubled to `+2d6` on Crit; Attack Roll weapons only)* |
| **Sword / Lance / Axe / Bow / Tomefaire** (5 skills) | **`+2` Flat Damage** when wielding matching weapon type |
| **Sword / Lance / Axe / Bow / Tomebreaker** (5 skills) | **Advantage** vs foes wielding that weapon; foes wielding that weapon suffer **Disadvantage** vs you |
| **Hit Rate +20** | **`+2` Attack Roll** |
| **Avoid +10** | **`+1` AC** |
| **Outdoor / Indoor Fighter** (2 skills) | **`+1` Attack Roll, `+1` AC** on outdoor / indoor chapters |
| **Prescience** / **Patience** (2 skills) | **`+1` Attack Roll, `+1` AC** when initiating / when defending |
| **Underdog** | **`+1` Attack Roll, `+1` AC** when lower effective level than foe |
| **Odd Rhythm** / **Even Rhythm** (2 skills) | **`+1` Attack Roll, `+1` AC** on odd / even combat rounds |
| **Quick Burn** | **`+2` Atk/AC** on Rounds `1–4`, **`+1` Atk/AC** on Rounds `5–8` |
| **Slow Burn** | **`+1` Atk/AC** on Rounds `5–8`, **`+2` Atk/AC** on Rounds `9+` |
| **Lucky Seven** | **`+2` Attack Roll, `+2` AC** during Rounds `1–7` |
| **Zeal** | **`Crit Range +1`** *(always)* |
| **Wrath** | **`Crit Range +1`** when **`HP <= 50%`** |

*(Global floor: total Crit Range from weapon + forge + Pair-Up + auras + passives is capped at `17–20`.)*

---

## 6. Initiative Turn Order, BG3 Action Economy & Opportunity Attacks

### Individual Initiative Queue
- **Roll Formula:** Default is BG3's **`1d4 + SPD Mod`** (`initiative_die_mode = 0`; toggleable to tabletop 5e **`1d20 + SPD Mod`**). Turn order numbers appear directly over units on the map.
- **Linked Turns (`initiative_linked_turns = 1`):** Consecutive same-faction allies in the initiative queue share a **Linked Turn** and can act/weave turns together in any order (just like BG3!).
- **Roll-on-Aggro (`initiative_aggro_only = 1`):** Dormant enemies stay out of the initiative queue until alerted (entering proximity/combat), keeping turn order clean on large maps.
- **Mid-Round Slot Rule:** Newly spawned reinforcements or newly aggroed enemies roll initiative immediately; if their score would have already passed in the current round, they wait until next round (while Player reinforcements get fair immediate placement).
- **Chapter 5 Round-1 Opening Priority:** In Chapter 5 (`CID_005`), **Ricken** and **Maribelle** are guaranteed to act first on **Round 1 only**, and dormant corner Wyvern aggro probing is deferred until they finish moving so they aren't unfairly sniped before you can react. On Round 2+, they sort normally by Initiative.

### BG3 Grouped Unit Command Menu, Action Economy & Split Movement
Every unit starts each turn with:
- **Main Actions (`ACT`):** **`1`** for Base (unpromoted) classes; **`2` Main Actions for Promoted / Master Classes** *(applies to BOTH Player and AI! Using a Master Seal mid-turn immediately grants your 2nd Action!)*.
- **Bonus Action (`BNS`):** **`1`** per turn.
- **Reaction (`RCT`):** **`1`** per round (refreshes at the start of the unit's turn / new round).
- **Split Movement (`MOV`):** Move partway (pressing `A` commits continuous movement directly without forcing a Wait popup!), press **`[Y]`** to open the grouped Unit Command Menu, act, and spend your remaining meters afterward.

The Unit Command Menu is organized into **BG3 Action Economy categories** with stacked cascading submenus (`Action` / `Bonus` / `Free` / `Wait`; categories automatically gray out when their resource is spent, and pressing `B` from Target/Weapon Select returns cleanly to the exact submenu item chosen):

| Menu Category | Commands |
| :--- | :--- |
| **`Action` (`ACT`)** | `Attack`, all Staves **except Physic**, **`Help`** *(revive Downed ally)*, **`Throw`** *(splash Potion/Tonic)*, `Dance`, `Pair Up` *(Lead pays `-50% Mov` or `BNS`)*, `Dash`, `Disengage` |
| **`Bonus` (`BNS`)** | `Item` *(when carrying consumables: Potions/Tonics/Boosters/Seals)*, `Physic` *(Healing Word)*, `Rally`, `Door`, `Chest`, `Visit`, `[Separate if bonus]` |
| **`Free`** | `Talk`, `Switch` *(locked on initial Pair-Up turn; reserves `BNS` when switching before acting)*, `Item` *(Equip/Discard)*, plus **1×/turn each** of `Trade`, `Convoy`, and `Transfer` |
| **`Wait`** | End unit's turn (plus `Separate` if `separate_is_bonus_action = 0`) |

- **BG3 Item Throwing (`Action → Throw` — Main Action):**
  - Available whenever a unit carries a Healing Potion (**Vulnerary**, **Concoction**, **Elixir**) or Stat Tonic (**HP / Str / Mag / Skl / Spd / Lck / Def / Res Tonic**).
  - Opens a cascading item picker and transitions into **Live 3D Parabolic Aiming** (STR-scaled range **`4.0u–7.5u`** / `6.0m–11.25m`, **`1.65u`** / `~2.5m` splash radius, live ally highlight rings & HUD preview; press `A` to throw, `B` to return cleanly to `Action → Throw` with zero Action/item spent).
  - **Whole-Bottle Healing Potions:** Throws the **entire bottle** (consuming all `N` remaining uses in the slot) and scales the healing dice by `N` — e.g., a 2-use **Vulnerary** rolls **`4d4 + 4`** (`8–20 HP`, matching a Concoction), 1-use rolls **`2d4 + 2`**, **Concoction** rolls **`N × (4d4 + 4)`**, and **Elixir** rolls **`N × (8d4 + 8)`**. Splashes all friendly units inside the radius and **revives BG3 Downed allies** with `BNS + MOV` ready immediately!
  - **Half-Strength Splash Tonics:** Thrown Stat Tonics splash all conscious allies in the `1.65u` radius at **half strength** (non-stacking per stat/map so group-buffing can't be abused): **`+2 Max HP`** (+2 current HP) for **HP Tonic**, and **`+1`** for **Str / Mag / Skl / Spd / Lck / Def / Res Tonics** for the rest of the map.
- **BG3 Downed State, Death Saving Throws & `Help` Revive (`enable_5e_death_saves = 1`):**
  - When a Player unit (including Chrom/Robin) drops to `0 HP`, they fall **Downed** (visually `0 HP`, pulsing crimson ground ring, Pair-Up partner auto-Separates, instant Game Over only on full-party TPK).
  - At the start of each of their turns while Downed, they roll an automatic **`1d20` Death Saving Throw**: `10–19` = `+1` Success (`3` = **Stabilized**), `2–9` = `+1` Failure (`3` = permanent death), **`Nat 20`** = instant revive at `1 HP`, **`Nat 1`** = `+2` Failures.
  - Attacks targeting an already-Downed unit are guaranteed **Coup-de-Grâce** auto-Crits (bypassing AC/deflection/saves) and inflict Death Save Failures.
  - **Revive Rules (Unified BG3 Economy):** Reviving a Downed ally via **`Action → Help`** (within `2.0u` / `3.0m`), a **Healing Staff / Fortify**, a **Thrown Healing Potion**, or a **`Nat 20` Death Save** wakes them immediately in the active group with **Bonus Action + full Movement (`ACT = 0, BNS = 1`)** so they can reposition and drink a potion right away.
- **Cancelable Additive `Dash`:** Selecting `Dash` enters a preview adding **`+base Mov`** on top of your remaining meters (even if you have `0m` left!). Your Action is **not spent** until you confirm movement — pressing **`B`** cancels cleanly with a full refund.
- **`Disengage`:** Spends `1` Main Action to become **immune to Opportunity Attacks** for the rest of the turn.

### Reactions, Opportunity Attacks & Threatened
- **Melee Threat Reach:** Any combat-active unit holding a melee weapon threatens a **`1.50u` (`2.25m`)** circle (Bows, Tomes, and Staves do not threaten melee OAs).
- **Opportunity Attacks (OAs):** Moving **out of** a hostile's melee reach ring without `Disengage` (when that hostile still has its `1`/Round Reaction) triggers a **native Overworld Map-Battle Opportunity Attack** at the exact exit point!
  - Provoked paths show a red threat ring + **`OA RISK!`** warning in the HUD before you confirm.
  - OAs use full 5e `1d20` + weapon dice rules and award real **Hit/Kill EXP & Level-Ups**.
  - Multiple OAs along one path resolve sequentially in chronological order (stopping if the mover falls to `0 HP`).
- **Threatened (`DIS` on Ranged Attacks):** Attempting a ranged attack while inside any active hostile's melee reach (`1.50u`) imposes **Disadvantage** — even if that hostile has already spent its Reaction!

---

## 7. Continuous Free Movement, Danger Zones, Battle Prep & 360° Camera

- **Meters Scale:** **`1.0` world unit = `1` legacy tile = `1.5m`** (`Mov 5 = 7.5m`, `Mov 6 = 9.0m`, `Mov 7 = 10.5m`, `Mov 8 = 12.0m`).
- **Continuous Euclidean Ranges** *(shared identically by Player targeting, AI planning, Danger Zones, and Aggro)*:
  - **Range 1 (Melee / Pair Up / Trade / Talk / Dance / Heal):** `<= 1.50u` (**`2.25m`**)
  - **Range 2 (Javelin / Hand Axe / Tomes):** `<= 2.35u` (**`3.53m`**)
  - **Range 3 (Standard Bows):** `<= 3.35u` (**`5.03m`**)
  - **Range 4 (Longbow):** `<= 4.35u` (**`6.53m`**)
- **Steerable Ghost & Curved Trail:** Steer freely in any angle with the analog stick (camera-relative!), backtrack along your trail to refund meters, slide smoothly along walls/hostiles, pass through allies (body radius `0.36u`, min stop separation `0.72u`), and pay `2×` movement cost through difficult terrain (Forest/Sand/Mountain).
- **Obstacle- & Blocker-Aware Danger Zones:** Rendered from a `0.50u` weighted Dijkstra field that wraps accurately around walls, terrain costs, and blocking units — **updating dynamically as you move your ghost** so you can physically body-block chokepoints and see the enemy threat zone shrink live!
- **Battle Prep Free Placement:** Place and move deployable units freely anywhere inside the Deployment Zone (story-locked leaders such as Chrom remain locked where required by chapter scripts).
- **360° Free Tactical Camera:**
  - **Right Stick:** Rotate Yaw (360°) & Pitch.
  - **Hold `R` + Right Stick Y:** Smooth Zoom in/out.
  - **Tap `R3`:** Reset to Awakening's default camera angle.

---

## 8. Progression & EXP Systems

- **50% Pair-Up Shared EXP (`enable_pairup_exp_share = 1`):** Whenever a Paired-Up lead unit earns combat EXP, the backline partner automatically receives **50% shared EXP** (min `1`), smoothly scaled down if the partner is higher internal level than the lead:
  - Partner `<=` Lead level: **50%**
  - `+1..+2` levels higher: **40%**
  - `+3..+4` levels higher: **30%**
  - `+5..+7` levels higher: **20%**
  - `+8..+11` levels higher: **10%**
  - `+12+` levels higher *(e.g. Frederick behind Chrom)*: **5%** (min `+1 EXP`)
- **2× Support Progression Pacing & Support Menu Progress Bar:**
  - All Partner Support rank point thresholds are **doubled** (e.g., Normal `3/7/12/18` → **`5/12/21/32`**, preserving Awakening's `+1` conversation step), and end-of-map Family (Parent-Child / Sibling) support heart gains are halved to match.
  - Every recruited row in the **Support Menu** displays a native visual **Support EXP progress bar** beneath the `C / B / A / S` badges (**rose-pink** while building, **bright gold** when the next conversation is READY, **sky-cyan** when MAXED).
- **Camp Catch-Up EXP (`[Y]` Button in Battle Prep / Camp, `enable_camp_catchup_exp = 1`):**
  - Computes your **Active Main Squad Median Level** (using your top 4–8 active units and filtering out early Jagen outliers like Frederick so neither a huge bench nor an early Paladin skews the target).
  - Pressing **`Y`** lets underleveled units catch up toward **`(Active Median - 2)`** in a **single instant batch screen**, preserving exact per-level stat growths and **automatically learning every intermediate class skill** (zero skipped skills; never auto-promotes past Lv 20).

---

## 9. Continuous BG3 Tactical AI (6 Personalities)

Enemy and Ally AI units plan turns in **continuous Euclidean space** (sub-cell Dijkstra + any-angle string-pulling) and are automatically assigned one of **6 BG3 Personalities** based on their class and loadout:

| Personality | Typical Classes | Tactical Behavior |
| :--- | :--- | :--- |
| **Vanguard** | Fighter, Merc, Cav, Hero, Paladin | Stands and fights, dives to **pin ranged/caster enemies** in melee reach, avoids reckless OAs |
| **Bulwark** | Knight, General, Great Knight | Frontline anchor, strongly prefers **Terrain Cover** (`+2/+4 AC`), never flees |
| **Marksman** | Archer, Sniper, Bow Knight | Hunts **High Ground (`+2`)**, maintains standoff range, uses **`Disengage`** to escape melee, **kites** with leftover Split Movement |
| **Arcanist** | Mage, Dark Mage, Sage, Sorcerer | Hunts **High Ground**, prioritizes **Save Spells vs High-AC Armor**, **`Disengages`** and **kites** out of melee |
| **Skirmisher** | Myrmidon, Thief, Assassin, Fliers | OA-smart flanker, targets **low-AC / squishy backliners & wounded foes**, hit-and-run kiting |
| **Support** | Cleric, Priest, Troubadour, Dancer | Extreme safety priority, stays behind allies, proactively **`Disengages`** from melee threats |
| **Boss Modifier** | Chapter Bosses | Overlays higher resolve & lethal-OA awareness onto their base personality |

- **AI Action Economy Usage:** AI units use **BG3 `Dash`** (`2×` Mov when healthy and closing distance), **Bonus-Action Potions & `Physic`** before attacking, **2 Main Actions** when Promoted/Master-Class (e.g., Dash + Attack or Double Attack), **`Disengage`** to escape lethal melee traps, and **Lethal-OA Survival Scaling** (avoiding paths whose Opportunity Attacks could kill them).

---

## 10. HUD Glossary & Live Customization

### On-Screen HUD Legend
- **Bottom-Right Action Strip (Top Screen):** `ACT` (Main Actions left) | `BNS` (Bonus Action) | `RCT` (Reaction) | `MOV` (remaining meters, e.g. `9.0m`), plus **`OA RISK!`** in red when your current move path provokes an Opportunity Attack.
- **Top-Right Battle Forecast Breakdown:** Grouped plain-English 5e roll breakdown showing exact **Dice Formula** (`1d10+3d6+7`), **Attack vs AC** (or **`DEX/WIS DC## (1/2)`** for Save Spells), single-line **Advantage / Disadvantage / Canceled** reason (`Effective`, `Threatened`, `Breaker`, `WT`), **Weapon/Rank/Forge/Elevation/Pair-Up/Aura/Skill** bonuses, and **`VULN 2×` / `RES 0.5×`** tags.
- **Top-Left Pair-Up Preview:** Displays `[Role Rank]`, `Dmg`, `Hit`, `AC` (with `->` preview), and `DS/DG` Dual Strike/Guard odds before committing Pair Up.
- **Bottom-Screen Unit Stat Sheet (Player & Enemy):**
  - **`Atk`**: Live dice expression (e.g. `1d8+4`, `1d10+3`)
  - **`Bns`**: Total 5e Attack Bonus (or `DC##` for Save Spells)
  - **`Crit`**: Exact 5e Crit%
  - **`AC`**: Total 5e Armor Class (including Terrain Cover, Pair-Up, live Ring Auras & Passive Skills)
  - **Boot Icon**: Exact max movement in meters (e.g. `7.5m`, `10.5m`)
  - **Tap Tooltips:** Tapping `Atk`, `Bns`, `Crit`, `AC`, or `Mov` on any Player or Enemy unit shows a live breakdown of every active modifier!

### Live Tuning & Feature Toggles
- **Per-Weapon Editing (Hot-Reload):** Edit [`data/weapons_5e.json`](data/weapons_5e.json) while the game is running to customize any of the 202 items' dice, properties, crit range, or damage type.
- **Live Feature Toggles (`./fe5e debug` / `work/debug_overrides.cfg`):** Hot-reload toggles include `weapon_triangle_mode` (`0=OFF, 1=ADV/DIS, 2=±2`), `initiative_die_mode` (`0=1d4 BG3, 1=1d20 5e`), `hp_scale_pct` (`60` default, `100` vanilla), `disable_counterattacks`, `disable_spd_double`, `separate_is_bonus_action`, `enable_5e_bow_range`, and individual pillar toggles.
