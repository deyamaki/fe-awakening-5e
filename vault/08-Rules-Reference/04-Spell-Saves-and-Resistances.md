---
doc_type: rules-reference
pillar: pillar-1-combat
status: active
updated: 2026-12-19
tags:
  - rules-5e
  - bg3
  - spells
  - saving-throws
  - resistances
---

# 04 — Spell Saving Throws & Damage Type Affinities (Slice 1.8)

This document defines how **Fire Emblem: Awakening 5e** distinguishes **Spell Attack Rolls** from **BG3 / D&D 5e Saving Throw Spells** (Half Damage on Save) and applies **5e Damage Type Resistances (`0.5×`) & Vulnerabilities (`2×`)**.

**Live Toggle:** `enable_5e_saves` in `work/debug_overrides.cfg` / GTK Studio Tab 2 (default `1`).

---

## 1. Spell Attack Rolls vs Saving Throw Spells

Just like *Baldur's Gate 3* (*Fire Bolt* vs *Fireball*, *Eldritch Blast* vs *Sacred Flame*):

- **Spell Attack Rolls (`FE5E_SAVE_NONE`):** Roll `1d20 + Prof + MAG Mod + WpnEnh vs Target AC`. Can miss (`0` dmg) and can **Crit** (`2×` dice).
  - *Cantrip / Single-Target Tomes:* **Fire** (102), **Elfire** (103), **Thunder** (107), **Elthunder** (108), **Wind** (112), **Elwind** (113), **Flux** (119), **Nosferatu** (120), **Ruin** (121), **Waste** (122).
  - *Magic Melee Weapons:* **Levin Sword** (9), **Shockstick** (52), **Bolt Axe** (67).
- **Saving Throw Spells (`FE5E_SAVE_DEX` / `FE5E_SAVE_WIS`):** Completely **bypass Target AC**! Instead, the defender rolls **`1d20 + Save Mod`** against the caster's **Spell Save DC**:
  $$\text{Spell Save DC} = 8 + \text{Proficiency} + \text{MAG Mod} + \text{Weapon Enhancement } (+0..+3)$$
  - **Failed Save (`roll < DC`):** Target takes **full rolled damage**.
  - **Successful Save (`roll >= DC`):** Target takes **Half Damage** (`floor(dmg / 2)`, minimum `1`). Saving Throw spells **always connect** and **cannot Crit (`0%`)**.
  - **In-Game Forecast UI:**
    - **Hit%** displays the target's exact **Save Fail%** (probability of taking full damage) with a violet **`DEX`** or **`WIS`** badge.
    - **Crit%** is `0%`.
    - **Line 2** shows **`DEX DC## (1/2)`** or **`WIS DC## (1/2)`** in arcane violet.
    - **Weapon Help Text (`Mess::Get`)** automatically appends **`| DEX Save (Half)`** or **`| WIS Save (Half)`**.

### Save Spell Classification (22 Tomes)

| Save Type | Stat Used | Tomes (Item IDs) |
|---|---|---|
| **DEX Save** (`FE5E_SAVE_DEX`) | `SPD Mod` (+ Prof if proficient + Terrain Cover) | **Arcfire** (104), **Bolganone** (105), **Valflame** (106), **Arcthunder** (109), **Thoron** (110), **Mjölnir** (111), **Arcwind** (114), **Rexcalibur** (115), **Forseti** (116), **Excalibur** (117), **Dying Blaze** (126), **Micaiah's Pyre** (127), **Superior Jolt** (128), **Katarina's Bolt** (129), **Wilderwind** (130), **Celica's Gale** (131) |
| **WIS Save** (`FE5E_SAVE_WIS`) | `RES Mod` (+ Prof if proficient) | **Book of Naga** (118), **Goetia** (123), **Grima's Truth** (124), **Mire** (125), **Aversa's Night** (132), **Expiration** (151) |

### Class Save Proficiencies (`+Proficiency Bonus`)

Just like BG3/5e class saving throw proficiencies, naturally agile or magically warded classes add their Proficiency Bonus (`+2..+4`) to their signature save so endgame saves stay interactive:

- **DEX Save Proficient:** All **Light Armor** classes (*Archer, Sniper, Myrmidon, Swordmaster, Thief, Assassin, Trickster, Troubadour, Valkyrie, Dancer, Lodestar*), **Pegasus / Falcon / Dark Flier**, **Griffon Rider**, and **Bow Knight**. (Plus **Terrain Cover** `+2..+5` adds to DEX Saves per 5e PHB!)
- **WIS Save Proficient:** All **Unarmored Casters** (*Priest, Cleric, Mage, Dark Mage, Sage, Sorcerer*), **Healers** (*Troubadour, Valkyrie, War Monk/Cleric*), **Pegasus / Falcon / Dark Flier**, **Grandmaster**, and **Dark Knight**.
- **Armored Heavy Tanks (*Knight, General, Great Knight, Conqueror*):** Proficient in neither DEX nor WIS — making high-tier Save Spells the authentic BG3 counter to 22-AC plate armor!

---

## 2. 5e Damage Type Resistances (`0.5×`) & Vulnerabilities (`2×`)

Applied to both the **Battle Forecast Damage Range** (tinted **crimson** on `VULN` and **slate-blue** on `RES`, with Line 3 **`VULN`** / **`RES`** tags) and live rolled damage (before Save-for-Half halving). Per 5e rules, if a unit simultaneously has Resistance and Vulnerability to the same type, they cancel to `1×` (`Normal`).

| Target Archetype / Class | Vulnerable (`2×` Damage) | Resistant (`0.5×` Damage) | BG3 / Awakening Flavor |
|---|---|---|---|
| **Armored** (`unit_type_mask & 0x10`: Knight, General, Great Knight, Conqueror) | **Lightning** (`Thoron`, `Arcthunder`, `Levin Sword`, `Bolt Axe`, `Shockstick`) | **Force** (`Wind`, `Elwind`, `Arcwind`, `Rexcalibur`) | Conductive metal plate takes `2×` shock (BG3 Wet/Metal counterplay) while shrugging off raw wind impact |
| **Monsters / Risen** (`unit_type_mask & 0x20`) & **Dark Casters** (*Dark Mage, Sorcerer*) | **Radiant** (`Book of Naga`, `Falchion`, `Exalted Falchion`) | **Necrotic** (`Flux`, `Nosferatu`, `Ruin`, `Goetia`, `Aversa's Night`) | Undead & dark cultists burn under divine light and resist dark magic |
| **Dragons** (`unit_type_mask & 0x02`: *Manakete, Wyvern, Grima*) | — *(handled by Dragon Slayer `+3d6`)* | **Fire** (`Fire`, `Elfire`, `Arcfire`, `Bolganone`, `Valflame`) | Draconic scales resist fire |
| **Pegasus / Falcon / Dark Flier** (`class_id 42, 43, 44`) | — *(handled by Flier Slayer `+3d6`)* | **Fire**, **Lightning** | Awakening's iconic magic-warded Pegasus Knights |
| **Holy Casters** (*Troubadour, Priest, Cleric, Valkyrie, War Monk/Cleric, Sage*) | — | **Radiant**, **Necrotic** | Divine ward against light and shadow curses |
| **Barbarian / Berserker** (`class_id 18, 24`) | — | **Bludgeoning** (`Hammer`, `Log`, `Ladle`, etc.) | BG3 Barbarian Rage blunt toughness |

---

## 3. Code Locations & Verification

- **Core Rules:** `src/rules5e/fe5e_combat.c` (`fe5e_weapon_save_type`, `fe5e_compute_spell_save_dc`, `fe5e_compute_save_mod`, `fe5e_calc_save_fail_pct`, `fe5e_damage_affinity`, `fe5e_compute_damage_profile`, `fe5e_roll_damage_profile`, `fe5e_resolve_attack_with_mods`, `fe5e_format_weapon_description`).
- **Hooks & Forecast UI:** `src/hooks/fe5e_combat_trace_hooks.c` (`f_002B4CF0`, `f_002B4DA4`, `f_003EEA6C`, `populate_forecast_side_ui`, `draw_top_forecast_5e_panel`, `f_002E0818`, `execute_strike_5e_roll`).
- **Studio Telemetry:** `scripts/fe5e_studio.py` Tab 2 (`✨ [DEX/WIS SAVE]`, `🔥VULN 2×`, `🛡️RES 0.5×`).
- **Unit Tests:** `tests/test_rules5e.c` (Slice 1.8 assertions covering DC math, DEX/WIS proficiency, exact Half Damage on Save, all 6 resistance/vulnerability archetypes, `Mess::Get` help text, and toggle OFF).
