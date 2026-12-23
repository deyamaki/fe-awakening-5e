---
doc_type: rules-reference
pillar: pillar-1-combat-5e
status: active
updated: 2026-12-19
tags:
  - rules-reference
  - weapons
  - finesse
  - dice
  - 5e
  - bg3
---

# Weapons, Dice, Properties & Damage Types (Slice 1.6)

> **Source of Truth (Hot-Reloadable!):** Every one of Fire Emblem: Awakening's **202 items** is defined in `data/weapons_5e.json` (compiled defaults in `src/rules5e/fe5e_weapons_table.c`, regenerated via `scripts/generate_weapons_5e.py`).
> **Live Editing:** Save any edit to `data/weapons_5e.json` while the game is running and the mod hot-reloads it within 50ms — no rebuild or restart needed! Toggle the entire table ON/OFF live via **Studio Tab 2 → `Slice 1.6: Per-Weapon 5e Dice, Finesse/DEX & Damage Types`** (`enable_5e_weapon_table`).

---

## 1. Weapon Properties & Ability Scaling (BG3 / 5e Rules)

| Property | Flag | Gameplay Effect | Awakening Examples |
| :--- | :--- | :--- | :--- |
| **Finesse** | `finesse` | Automatically uses **`max(STR, SPD)`** for both **Attack Roll** and **Damage** (displays **`DEX`** tag on Forecast Line 3 when `SPD > STR`!). | Rapier, Noble Rapier, Killing Edge, Bronze/Iron Sword, Brave Sword, Missiletainn, Amatsu, Balmung, Sol Katti, Eirika's Blade, Leif's Blade, Beaststone, Beaststone+ |
| **Ranged (DEX)** | `ranged_dex` | Always uses **`SPD` (Dex)** for both **Attack Roll** and **Damage**, matching 5e/BG3 Bows. | **All 20 Bows** (Bronze/Iron/Steel/Silver/Brave/Killer/Longbow/Parthia/Yewfelle/Nidhogg/Double Bow) |
| **Magic** | `magic` | Uses **`MAG`** for Attack Roll & Damage, even on melee weapons. | All Tomes + **Levin Sword** (Lightning), **Shockstick** (Lightning), **Bolt Axe** (Lightning) |
| **Heavy** | `heavy` | Pure **`STR`** scaling with oversized dice (`1d12` / `2d6`). Tracked for future Great Weapon Master feats. | Steel/Silver/Brave/Killer Axe, Hammer, Wolf Berg, Hauteclere, Helswath, Armads, Ragnell, Tyrfing, Mercurius, Gradivus, Gungnir, Gáe Bolg |
| **Light** | `light` | Nimble weapons (`1d4`–`1d6`). | Bronze Sword/Lance/Bow, Brave Sword, Hand Axe, Wind/Elwind, Joke weapons |
| **Versatile** | `versatile` | Balanced martial weapons (`1d8`–`1d10` STR). | Steel/Silver Sword, Armorslayer, Wyrmslayer, Falchions, Iron Lance, Iron Axe |
| **Reach** | `reach` | Polearms & lances (`1d10`–`2d6`). | Steel/Silver/Brave/Killer Lance, Beast Killer, Blessed Lance, Gradivus |
| **Thrown** | `thrown` | Range 1–2 thrown STR weapons (`1d6`–`1d8`). | Javelin, Short Spear, Spear, Hand Axe, Short Axe, Tomahawk, Volant Axe, Orsin's Hatchet |
| **Crit `19–20`** | `crit: 19` | Crits on natural **19 or 20** (`10%` Normal / `19%` Advantage; amber **`19+`** badge). | Killing Edge, Killer Lance, Killer Axe, Killer Bow, Mystletainn, Balmung, Mjölnir, Excalibur, Book of Naga, Katarina's Bolt, Leif's Blade, Missiletainn |
| **Crit `18–20`** | `crit: 18` | Legendary super-crit (**`15%`** Normal / **`28%`** Advantage; amber **`18+`** badge!). | **Sol Katti** (`1d8` Finesse) and **Ruin** (`1d10` Necrotic) |
| **Brave / Drain** | `brave`, `drain` | Metadata tags preserving native multi-strike (Brave) & life-steal (Nosferatu, Sol, Aversa's Night) for Slice 1.7 text. | Brave weapons, Celica's Gale, Waste, Nosferatu, Sol, Aversa's Night |

---

## 2. Weapon Family Dice Curves (All 7 Families)

*(All dice still stack with **Primary Ability Mod**, **BG3 Weapon Enhancement `+0/+1/+2/+3`**, **Rank Mastery `C:+1 / B:+2 / A:+3`**, **Slayer `+2d6`**, and **Pair-Up passives**!)*

### Swords (`item_id 1–34`)
- **Light / Finesse:** Bronze Sword (`1d6` Slashing, Finesse/Light), Iron Sword (`1d8` Finesse), Rapier / Noble Rapier (`1d8` Piercing, Finesse, Anti-Armor), Killing Edge (`1d8` Finesse, `19–20`), Sol Katti (`1d8` Finesse, **`18–20`**), Balmung (`1d10` Finesse, `19–20`).
- **Martial / Versatile:** Steel Sword (`1d8`), Silver Sword (`1d10`), Armorslayer (`1d8` Piercing), Wyrmslayer (`1d8`), Falchion (`1d8` Radiant), Parallel Falchion (`1d10` Radiant).
- **Heavy / Regalia:** Mystletainn (`1d12`, `19–20`), Exalted Falchion (`2d6` Radiant), Mercurius / Ragnell (`2d6` Slashing), Tyrfing (`2d6` Radiant).
- **Magic:** Levin Sword (`1d8` **Lightning**, MAG).

### Lances (`item_id 35–57`)
- **Thrown:** Javelin / Short Spear (`1d6` Piercing, Thrown), Spear (`1d8` Thrown).
- **Polearms:** Bronze Lance (`1d6`), Iron Lance (`1d8`), Steel / Silver / Killer (`19–20`) / Beast Killer / Blessed (`Radiant`) (`1d10` Reach).
- **Heavy / Regalia:** Luna (`1d12`), Gradivus / Gungnir / Gáe Bolg (`2d6` Heavy Reach).
- **Magic:** Shockstick (`1d8` **Lightning**, MAG).

### Axes (`item_id 58–81`)
- **Thrown:** Hand Axe / Short Axe / Volant Axe / Orsin's Hatchet (`1d6` Thrown), Tomahawk (`1d8` Thrown).
- **Battleaxes / Hammers:** Bronze / Iron Axe (`1d8`), Hammer (`1d10` **Bludgeoning**, Heavy, Anti-Armor).
- **Greataxes / Regalia:** Steel / Silver / Killer (`19–20`) / Vengeance (`1d12` Heavy), Wolf Berg / Hauteclere / Helswath (`2d6` Heavy), Armads (`2d6` **Lightning**, Heavy).
- **Magic:** Bolt Axe (`1d10` **Lightning**, MAG).

### Bows (`item_id 82–101` — All `SPD` / DEX Scaling!)
- Bronze Bow (`1d6` Piercing, Light), Iron / Steel / Brave / Blessed (`Radiant`) / Longbow (`1d8`), Silver / Killer (`19–20`) / Astra (`1d10`), Double Bow (`1d12` Heavy), Parthia (`2d6` **Fire**), Yewfelle / Nidhogg (`2d6` Piercing).

### Tomes (`item_id 102–132` — All `MAG` Scaling)
- **Fire (`Fire`):** Fire (`1d8`), Elfire (`1d10`), Arcfire (`2d6`), Bolganone / Valflame (`2d8`).
- **Thunder (`Lightning`):** Thunder (`1d8`), Elthunder (`1d10`), Arcthunder (`1d12`), Thoron / Mjölnir (`2d8`, Mjölnir `19–20`).
- **Wind (`Force`, Flier Slayer):** Wind (`1d6`), Elwind (`1d8`), Arcwind (`1d10`), Rexcalibur / Excalibur (`2d6`, Excalibur `19–20`), Forseti (`2d8`).
- **Divine (`Radiant`):** Book of Naga (`2d8` **Radiant**, `19–20`).
- **Dark (`Necrotic`):** Flux / Nosferatu (`1d8`), Ruin (`1d10`, **`18–20`**), Waste / Mire (`1d10`), Grima's Truth / Aversa's Night (`2d6`), Goetia (`2d8`).

### Stones & Joke Weapons
- **Dragonstone (`1d10` Force)** / **Dragonstone+ (`2d6` Force)** (STR).
- **Beaststone (`1d8` Slashing, Finesse)** / **Beaststone+ (`1d10` Slashing, Finesse)** (uses `max(STR, SPD)`!).
- **Joke Weapons** (Tree Branch, Log, Ladle, Slack Bow): `1d4`.

---

## 3. Bounded 5e Weapon Forging (Nerfed for 5e Bounded Accuracy)

Because gold is plentiful in *Fire Emblem: Awakening* and vanilla's 8-point (`+5 Mt / +25 Hit / +15 Crit`) forging would shatter 5e bounded accuracy, forging is capped and mapped directly to 5e dice/roll modifiers (constants live in `include/fe5e_types.h`: `FE5E_FORGE_MAX_*_PIPS`):

| Forge Stat | Vanilla Cap | 5e Cap | Effect per Pip | Forge Screen Display | Notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Total Points** | `8` pips | **`4` pips** | — | Right `>` arrow hides at `4` total | Forces real build trade-offs (cannot max all 3 bars) |
| **Gold Cost** | `1x` | **`3x`** | `3x` vanilla gold cost per stage (`FE5E_FORGE_COST_MULT`) | Live `3x` cost in UI & deduction | Counters Awakening's abundant gold (e.g., `780G` → `2,340G`) |
| **`Mt` (Damage)** | `5` pips (`+5`) | **`3` pips** | **`+1` flat damage** (max `+3`) | Live weapon dice + enchant + forge (e.g. `1d8` → `1d8+1` → `1d8+3`) | Applies identically to weapons and Save Spells |
| **`Hit` (Accuracy / DC)** | `5` pips (`+25`) | **`2` pips** | **`+1` Attack Roll** (or **`+1` Save DC**) (max `+2`) | Live weapon Hit bonus (`+0` → `+1` → `+2`) or `DC+X` for Save Spells | Stacks with weapon tier enchant (`+0..+3`), keeping d20 rolls bounded |
| **`Crit` (Crit Range)** | `5` pips (`+15`) | **`2` pips** | **`-1` Crit Threshold** (`+5%` Crit, max `-2`, floor **`17–20`**) | Exact Crit% (`5%` → `10%` → `15%`; Killer: `10%` → `15%` → `20%`) | `0` pips (`0%`) on Save Spells; `1` pip max on `18–20` weapons (Sol Katti/Ruin) so there are zero dead pips |

- **Legacy saves:** Any weapon forged past the new caps before this change still loads safely in the Forge UI and is clamped to `+3 Dmg / +2 Hit / -2 Crit` in 5e combat math.
- **How to rebalance later:** Edit `FE5E_FORGE_MAX_MT_PIPS`, `FE5E_FORGE_MAX_HIT_PIPS`, `FE5E_FORGE_MAX_CRIT_PIPS`, and `FE5E_FORGE_MAX_TOTAL_PIPS` in `include/fe5e_types.h` and rebuild (`./fe5e test && ./fe5e build`).

---

## 4. How to Tune & Balance Any Weapon Later

1. Open `data/weapons_5e.json` in any editor.
2. Change `dice_count`, `dice_sides`, `damage_type`, `crit_threshold`, or `props` for any weapon and save — the running Playground picks it up automatically!
3. If you want your changes baked into the compiled C defaults too, edit `SPECIAL_OVERRIDES` in `scripts/generate_weapons_5e.py` and re-run `python3 scripts/generate_weapons_5e.py && ./fe5e build`.
4. **In-Game Weapon Help Text (Slice 1.7 — Live!):** `f_00300A10` (`Mess::Get`) automatically formats every weapon's in-game description directly from `data/weapons_5e.json` (toggleable via Studio Tab 2 → `enable_5e_item_text`).
