---
doc_type: rules-reference
pillar: pillar-1-combat-5e
status: active
updated: 2026-12-19
tags:
  - rules-reference
  - pair-up
  - dual-strike
  - dual-guard
  - 5e
  - bg3
---

# Pair-Up, Dual Strike & Dual Guard (5e / BG3 Translation)

> **Design Goal:** Keep Fire Emblem: Awakening's signature **Pair-Up DNA** (support-scaled stat buffs + Dual Strike / Dual Guard) while translating it into a **meaningful BG3 / D&D 5e tactical trade-off** — **no free permanent Advantage** (which would invalidate positioning and Flanking). Pairing up takes your partner **off the map** (losing their own Action, movement, heals, and future physical Flanking presence) in exchange for **class-role 5e passives + stat boosts + `1d20` Dual Strike/Guard checks** that grow stronger as Support Rank climbs.

*(Hot-reload toggle in GTK Studio Tab 2: `enable_5e_pairup = 1`, plus `force_support_rank` (`0=AUTO, 1=None, 2=C, 3=B, 4=A, 5=S`) for instant Playground tuning.)*

---

## 1. Awakening Stat Buffs (Fed Into 5e AC & Attack Modifiers)

When a unit is the **Lead of a Pair-Up** (`Unit + 0x94 & 0x02 != 0` and `Unit + 0x70 == partner_unit`):
- Awakening's exact native Pair-Up stat bonus formula (verified in `f_002B2C8C`) is applied to `STR, MAG, SKL, SPD, LCK, DEF, RES`:
  $$\text{Stat Bonus}[i] = \text{PartnerStatTier} + \text{PartnerJobPairBonus}[i] + \begin{cases} \lfloor(\text{SupportRank} + 1)/2\rfloor & \text{if } \text{JobBonus}[i] \ne 0 \\ 0 & \text{otherwise} \end{cases}$$
  - `PartnerStatTier`: `0` (`<10`), `+1` (`10–19`), `+2` (`20–29`), `+3` (`30+`).
  - `PartnerJobPairBonus`: read directly from `JobData + 0x38 + i`.
  - Support Rank bonus: `None = +0`, `C/B = +1`, `A/S = +2`.
- These boosted stats automatically feed into the lead unit's **5e Ability Modifiers, Attack Bonus, and Armor Class** (e.g., pairing a Knight raises DEF → higher Heavy/Medium AC; pairing a Myrmidon raises SPD → higher Light/Robes AC).

---

## 2. Support-Scaled Class-Role 5e Passives (Strict Pair-Up Only)

> **Strict Separation from Physical Placement:** These passives activate **ONLY** when the partner is physically Paired Up inside the lead unit (`Unit + 0x70` + `Unit + 0x94 & 0x02`), **never** merely for standing adjacent on a neighbor tile. (Physical Flanking will be added separately once Free Movement is implemented.)

| Partner Role | Awakening Classes (`JobData` Index) | **None** *(Unbonded)* | **C / B Support** | **A / S Support** | Tactical Trade-Off / BG3 Parallel |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Healer** | Troubadour (51), Priest (52), Cleric (53), Valkyrie (58), War Monk (59), War Cleric (60), Dancer (67) | `+1` Attack Roll | **`+1d4` Attack Roll** *(BG3 Bless)* | **`+1d4` Atk & `+1` AC** *(Bless + Shield of Faith)* | Healer is off the map and **cannot heal** anyone while paired! |
| **Heavy Armor** | Knight (10–11), Paladin (12–13), Great Knight (14–15), General (16–17), Conqueror (76), Grima (78) | `+1` AC *(Protection)* | **`+2` AC** *(Shield Wall)* | **`+2` AC & `-1` dmg taken** *(Heavy Armor Master)* | Lose a separate frontline wall; also grants **`-1` Dual Guard DC (+5%)**! |
| **Vanguard (Medium)** | Lord, Great Lord, Tactician, Grandmaster, Cavalier, Fighter, Warrior, Merc, Hero, Pegasus/Falcon/Dark Flier, Wyvern/Griffon, Bow/Dark Knight, Villager, Dread Fighter, Bride | `+1` Damage | **`+1d4` Damage** *(Coordinated Strike)* | **`+1d6` Damage** *(Battle Master)* | Sacrifice a second frontline attacker's full turn. |
| **Striker (Light)** | Archer (22–23), Sniper (30–31), Myrmidon (32–33), Thief (34–35), Swordmaster (36–37), Assassin (38–39), Trickster (40–41), Lodestar (77) | `+1` Attack Roll *(Spotter)* | **Crit Range `19–20`** *(Spot Weakness)* | **Crit `19–20` & `+1` Atk** *(Keen Precision)* | Sacrifice a fast flanker or ranged sniper's actions. |
| **Arcane Caster** | Mage (54–55), Dark Mage (56–57), Sage (61–62), Sorcerer (65–66) | `+1` Damage | **`+1d4` Damage** *(Arcane Dip)* | **`+1d4` Dmg & `+1` Atk** *(Elemental Blade)* | Caster cannot cast spells or target low-RES enemies separately. |
| **Feral** | Barbarian (18), Berserker (24), Manakete (68), Taguel (69–70) | `+2` Damage *(Rage Echo)* | **`+3` Damage** *(Brutal Partner)* | **`+4` Damage** *(Savage Fury)* | Lose your high-damage bruiser's own attacks. |

### How Bless (`+1d4`) & Partner Damage Dice Work
- **BG3 Bless (`+1d4` Attack Roll):**
  - **Live Combat:** Rolls an actual **`1d4`** (`1..4`) and adds it directly to `total_roll = chosen_d20 + attack_bonus + bless_roll` (logged in Studio Tab 2 as `✨Bless+d4(3)`). Does **not** prevent Nat 1 fumbles and does **not** interfere with Advantage/Disadvantage cancellation.
  - **Battle Forecast Hit%:** Computed as the exact mathematical average of Hit% across all four outcomes `b ∈ {1, 2, 3, 4}` (`fe5e_calc_hit_chance_pct_bless`), and Line 2 shows **`+X+d4 v AC##`**.
- **Partner Damage Dice (`+1d4` / `+1d6`):**
  - Included in the `min-max` Forecast damage range and Line 1 dice expression (e.g. `1d8+1d4+4`), and **doubles on Critical Hits** just like weapon and Slayer dice!
- **Heavy Armor Master (`-1` Damage Taken):**
  - Applied when the **defender** has an A/S-rank Heavy Armor partner, reducing incoming rolled damage by `1` (minimum `1` damage on a hit).

---

## 3. Dual Strike & Dual Guard (`1d20` Support DC Checks)

Instead of Awakening's opaque percentage formulas, **Dual Strike** and **Dual Guard** resolve as transparent **`1d20 >= DC`** Support Checks (intercepted directly in `f_003EEEE0` for UI display and `f_002F1164` inside `f_003EFED0` for live combat), with a crisp tactical split between **Paired Up** vs **Adjacent (Separate)** units:

- **Paired Up:** Full stat boosts + Class-Role 5e passive + full Dual Strike + **exclusive Dual Guard**.
- **Adjacent (Not Paired Up):** **NO** stat boosts, **NO** Class-Role 5e passives, **NO Dual Guard (`0%`)**, and **harder Dual Strike (`+2` DC / `-10%`)** — positioning still rewards an opportunity Dual Strike without stepping on Pair-Up's defensive identity.

| Support Rank | **Paired Dual Strike** | **Adjacent Dual Strike** *(+2 DC)* | **Paired Dual Guard** *(Pair-Up Exclusive!)* | **Adjacent Dual Guard** |
| :---: | :---: | :---: | :---: | :---: |
| **None** (`0`) | **DC 17** (`20%`) | **DC 19** (`10%`) | **DC 20** (`5%` / Heavy DC 19 `10%`) | **`0%`** *(Disabled)* |
| **C** (`1`) | **DC 15** (`30%`) | **DC 17** (`20%`) | **DC 19** (`10%` / Heavy DC 18 `15%`) | **`0%`** *(Disabled)* |
| **B** (`2`) | **DC 13** (`40%`) | **DC 15** (`30%`) | **DC 18** (`15%` / Heavy DC 17 `20%`) | **`0%`** *(Disabled)* |
| **A** (`3`) | **DC 11** (`50%`) | **DC 13** (`40%`) | **DC 17** (`20%` / Heavy DC 16 `25%`) | **`0%`** *(Disabled)* |
| **S** (`4`) | **DC 9** (`60%`) | **DC 11** (`50%`) | **DC 16** (`25%` / Heavy DC 15 `30%`) | **`0%`** *(Disabled)* |

- When **Dual Strike** passes its `1d20 >= DC` check, Awakening triggers the partner's native Dual Strike attack animation, which resolves through our full **5e `1d20` Attack Roll + Rolled Weapon Dice** (`f_002681E0`).
- When **Dual Guard** passes its `1d20 >= DC` check, Awakening plays the partner's native Dual Guard deflect animation and negates the incoming strike completely.
- Every Dual Strike and Dual Guard `1d20` roll is logged live in **GTK Studio Tab 2** (`⚔️ [5E DUAL STRIKE]` / `🛡️ [5E DUAL GUARD]`).

---

## 4. In-Game Forecast UI Tags & Tuning Knobs

- **Line 1 (Dice Formula):** Appends `+1d4` / `+1d6` when Vanguard/Arcane partner dice are active.
- **Line 2 (Attack vs AC):** Shows `+X+d4 v AC##` when Healer Bless is active.
- **Line 3 (Compact Pair-Up Aura Tag):**
  - `PU:BLS` (Healer Bless), `PU:+1AC` / `PU:+2AC` (Heavy Shield Wall), `PU:19+` (Striker Spot Weakness), `PU:+d4` / `PU:+d6` (Vanguard/Arcane bonus die), `PU:+2D..+4D` (Feral), `PU:+1A` / `PU:+1D` (unbonded starter buffs).
- **Verified Engine Hooks & Guest Memory Offsets (for future tuning):**
  - `Unit + 0x70`: Pair-Up partner `Unit*` pointer.
  - `Unit + 0x94`: Bit `0x01` = `HAS_ACTED`, Bit `0x02` = `PAIRED_UP_LEAD`, Bit `0x04` = `PAIRED_UP_BACK`, Bit `0x20` = `HIDDEN/STOWED`.
  - `JobData + 0x38..+0x3F`: Native Class Pair-Up stat bonus array (`int8_t[8]`).
  - `f_002DE238(u1, u2)`: `Unit::GetSupportLevel` → returns `0=None, 1=C, 2=B, 3=A, 4=S`.
  - `f_003EEEE0` (`code141.c`): `BattleInfo::CalcDualRates` — writes `BattleSide + 0x54` (Dual Strike %) and `+0x58` (Dual Guard %).
  - `f_003EFED0` (`code141.c`): `BattleCalc::ResolveRound` — calls `f_002F1164` at `LR 0x003F04CC` (Dual Guard) and `LR 0x003F0A64` (Dual Strike).
- **Where to Adjust Numbers Later:**
  - Role passives & Dual DCs: `fe5e_partner_role()` & `fe5e_compute_pairup_bonus_raw()` in `src/rules5e/fe5e_combat.c`.
  - Live testing without grinding supports: **Studio Tab 2 → `Pair-Up Support:` dropdown** (`0: AUTO` .. `5: Force S Support`).
