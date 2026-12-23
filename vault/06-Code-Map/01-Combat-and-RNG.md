---
doc_type: code-map
pillar: pillar-1-combat-5e
status: verified
updated: 2026-12-19
recomp_tus:
  - code067.c
  - code081.c
  - code086.c
  - code089.c
  - code092.c
  - code098.c
entrypoints:
  - f_002681E0
  - f_002687E0
  - f_002B49A4
  - f_002B4CF0
  - f_002B4DA4
  - f_002F1164
  - f_0030C53C
tags:
  - code-map
  - combat
  - rng
  - pillar-1
---

# Code Map: Combat, Battle Calculator & RNG

All addresses below were verified against `extracted/exefs/code.bin` (`00040000000A0500`, USA `CTR-P-AFEE`) via headless Ghidra decompilation (`work/decomp/battle_rng.c`, `work/decomp/battle_calc_candidates.c`, `work/decomp/battle_formulas.c`).

## 1. Random Number Generation (`Xorshift128` + LCG)

| Symbol | Address | Recomp TU | Verified Role |
| :--- | :--- | :--- | :--- |
| `f_0030F934` | `0x0030F934` | `code098.c` | `Random::InitAllBanks()` — seeds 5 Xorshift128 state banks (4 words each) from RTC using multiplier `1812433253` (`0x6C078965`) |
| `f_0030C53C` | `0x0030C53C` | `code098.c` | `Xorshift128::Next(uint32_t *state)` — returns 31-bit random value (`& 0x7FFFFFFF`) |
| `f_002F1164` | `0x002F1164` | `code092.c` | `Random::GetValue(rng_state, max)` — returns uniform integer in `[0, max - 1]` (160 callers; primary battle/growth/skill RNG) |
| `f_002D0EA8` | `0x002D0EA8` | `code086.c` | `Random::GetRange(rng_state, min, max)` — returns uniform integer in `[min, max]` |
| `f_0028585C` | `0x0028585C` | `code072.c` | Secondary 16-bit LCG (`state * 0x0019660D + 0x3C6EF35F >> 16`) |
| `f_00323DF8` | `0x00323DF8` | `code102.c` | `MT19937::Init(state)` — 624-word Mersenne Twister initializer |

## 2. Battle Stat & Formula Calculators (Forecast + Execution)

These three functions compute the core combat numbers shared by battle resolution and forecast display:

| Symbol | Address | Recomp TU | Verified Signature & Behavior |
| :--- | :--- | :--- | :--- |
| `f_002B49A4` | `0x002B49A4` | `code081.c` | `BattleCalc::GetDamage(BattleSide *atk, BattleSide *def, uint32_t *flags, uint32_t skill_id, int extra)` — computes `atk->attack - def->defense`, handles Luna/Ignis/Aegis/Pavise/damage-halving skills, clamps `>= 0` (or `>= 1` if flag `0x40` set). |
| `f_002B4CF0` | `0x002B4CF0` | `code081.c` | `BattleCalc::GetHit(BattleSide *atk, BattleSide *def)` — returns `clamp(atk->hit - def->avoid, 0, 100)`. **Primary Pillar 1 hook for 5e Battle Forecast Hit%!** |
| `f_002B4DA4` | `0x002B4DA4` | `code081.c` | `BattleCalc::GetCrit(BattleSide *atk, BattleSide *def)` — returns `clamp(atk->crit - def->dodge, 0, 100)`. Used during strike execution. |
| `f_003EEA6C` | `0x003EEA6C` | `code141.c` | `BattleInfo::FinalizeForecast(BattleInfo *info)` — populates `side+0x20` Damage, `side+0x24` Hit%, `side+0x28` Crit%, and **`side+0x2C` follow-up count (`SPD >= +5` check at `0x003EEC94`, setting `side+0x1C |= 0x40`)** for both Forecast UI and `BattleCalc`. |
| `f_002F3AC0` | `0x002F3AC0` | `code093.c` | `Unit::GetMaxHp(Unit *unit, bool include_bonus)` — computes effective Max HP (`PersonData+0x1C + JobData+0x18 + Unit+0x84 + bonuses`, clamped to cap); called by unit deployment, level-ups, healing, and UI. **Hooked for BG3-proportional HP pool scaling (`hp_scale_pct`).** |

## 3. Battle Strike Resolution (2RN Hit + 1RN Crit)

| Symbol | Address | Recomp TU | Verified Role |
| :--- | :--- | :--- | :--- |
| `f_002681E0` | `0x002681E0` | `code067.c` | `BattleCalc::ResolveStrikeSimple(BattleCalc *calc, int side_idx)` — calls `GetDamage`, `GetHit`, `GetCrit`, then rolls **2RN** `((rn1 + rn2) >> 1) < hit`, **1RN** `rn3 < crit` (`damage * 3`), updates HP, handles Nosferatu drain (`flags & 0x200`), and appends a `BattleHit` record via `f_00269EC0`. |
| `f_002687E0` | `0x002687E0` | `code067.c` | `BattleCalc::ResolveStrikeMain(...)` — full main-attack resolver (skills, Dual Guard, Dual Strike, Lethality/Aether/Astra/Sol/Vengeance, 2RN Hit + 1RN Crit). |
| `f_00269EC0` | `0x00269EC0` | `code067.c` | `BattleCalc::PushHitRecord(BattleCalc *calc)` — allocates next battle timeline entry (`+0x04` hit type, `+0x05` actor side, `+0x24` outcome: `1`=Hit, `2`=Crit, `3`=Miss, `+0x28/+0x2C` damage delta, `+0x30/+0x34` heal delta). |
| `f_00269CB0` | `0x00269CB0` | `code067.c` | Weapon durability / use consumption helper on hit/swing. |

## 4. Verified Struct Layouts

### `BattleSide` (stride `0xBC` bytes; sides `0`=Atk, `1`=Def, `2`=AtkDual, `3`=DefDual)

| Offset | Type | Meaning |
| :--- | :--- | :--- |
| `+0x00` | `Unit *` | Pointer to underlying `Unit` instance |
| `+0x0C` | `ItemData *` | Equipped weapon/item data pointer (`0` if unarmed) |
| `+0x18` | `TerrainData *` | Occupied terrain pointer (defense/avoid bonuses) |
| `+0x1C` | `uint32_t` | Battle capability flags (`0x02` = magic/tome, `0x04` = cannot attack / staff, `0x200` = HP drain) |
| `+0x30` | `int32_t` | Computed Attack (`Atk`) |
| `+0x34` | `int32_t` | Computed Defense/Resistance (`Def`/`Res`) |
| `+0x38` | `int32_t` | Computed Hit (`Hit`) |
| `+0x3C` | `int32_t` | Computed Avoid (`Avo`) |
| `+0x40` | `int32_t` | Computed Crit (`Crit`) |
| `+0x44` | `int32_t` | Computed Crit Avoid / Dodge (`Ddg`) |
| `+0x8A..` | `uint8_t[]` | Active skill bitset (`byte[skill_id >> 3] & (1 << (skill_id & 7))`) |

### `Unit` (verified from `Unit::CreateFromPersonAndJob` at `f_002DD940`, `code089.c`)

| Offset | Type | Meaning |
| :--- | :--- | :--- |
| `+0x64` | `PersonData *` | Character static definition |
| `+0x68` | `JobData *` | Class static definition |
| `+0x74` | `void *` | Custom/Avatar data pointer (if applicable) |
| `+0x80` | `uint32_t` | Per-unit RNG seed |
| `+0x84..0x8B` | `int8_t[8]` | 8 base stats (HP, Str, Mag, Skl, Spd, Lck, Def, Res) |
| `+0x8D` | `uint8_t` | Unit level |
| `+0x8F` | `uint8_t` | Current HP |
| `+0x94` | `uint32_t` | Unit state flags |
| `+0xB4..0xBD` | `uint16_t[5]` | 5 equipped skill IDs |
| `+0xBE..0xC3` | `uint8_t[6]` | 6 weapon rank values |

Key `Unit` helpers verified:
- `f_002EDEF4(unit, stat_idx, ...)` — `Unit::GetStat`
- `f_002C48F8(unit, stat_idx)` — `Unit::GetStatCap`
- `f_002F3AC0(unit, 3)` — `Unit::GetMaxHP`
- `f_002D0DE8(unit, skill_id)` — `Unit::AddSkill`

## 5. Battle Presentation RTTI Classes

| Class | Vtable | Key Methods |
| :--- | :--- | :--- |
| `MapSeqBattle` | `0x0048E4F0` | `f_0019A1D0` (`code028.c`), `f_00196A78` (`code027.c`), `f_00196FAC` (`code027.c`) |
| `BattleProc` | `0x0048CE98` | `f_001507E4`, `f_0014FFA8` (`code014.c`) |
| `ActionAttack` | `0x0048DF14` | `f_0018B4F0`, `f_0018B420` (`code025.c`) |
| `ActionSkill` | `0x0048D680` | `f_00168F28` (`code019.c`) |
| `ActionDualAttack` | `0x00490C38` | `f_001E78D8` (`code042.c`) |
| `ActionDualGuard` | `0x0049014C` | `f_001DCAB4` (`code040.c`) |

## 6. Post-Battle EXP, Weapon Proficiency & Chapter-Clear Catch-Up

| Symbol | Address | Recomp TU | Verified Role |
| :--- | :--- | :--- | :--- |
| `f_003CE670` | `0x003CE670` | `code135.c` | `ExpProc::Init` — clones Lead (`+0x30` -> `+0x38`) and Support/Partner (`+0x34` -> `+0x3C`) and clamps EXP gains (`+0x44` Lead, `+0x54` Partner) via `f_00277A54`. **Hooked for Pair-Up 50% Shared EXP (level-difference scaled).** |
| `f_003CDCD4` | `0x003CDCD4` | `code135.c` | `ExpProc::ApplyLeadWeaponExp` — adds `*(proc+0x50)` WEXP to Lead (`+0x30`) weapon type `*(int8_t*)(proc+0x4C)` via `FUN_002ceed8`. **Hooked for 5e WEXP pacing (E→D +2, D+ +1, Staves +2).** |
| `f_003CE188` | `0x003CE188` | `code135.c` | `ExpProc::ApplySupportWeaponExp` — adds `*(proc+0x5C)` WEXP to Support (`+0x34`) weapon type `*(int8_t*)(proc+0x58)` and shows Weapon Rank Up banner. **Hooked for 5e WEXP pacing.** |
| `f_00153EA8` | `0x00153EA8` | `code015.c` | `ChapterSeq::OnChapterClear` (Label 6 Victory) — merges surviving deployed units (`Force 0`) into the Player roster (`Force 3`) and logs the updated Camp Catch-Up training floor. |
| `f_00192728` | `0x00192728` | `code026.c` | `MenuItem::OnYButton` (default unused slot 15) — hooked for manual Camp Catch-Up training (`[Y]`) across `UnitSelectMenuItem` (`0x004A1AFC`), `PropertyMenuItem` (`0x004A1F00`), `StockMenuItemUnitItem` (`0x004A21E4`), and `UnitListSortieMenuItem` (`0x0049D1EC`) outside active battle. |
| `f_003D7D8C` | `0x003D7D8C` | `code137.c` | `Menu::Tick` — tracks active menu proc and chains native `ExpProc` (`f_002EAFA4`) Level-Up screens level-by-level until the unit reaches the Camp Catch-Up floor (`active_median - 2`), then syncs HP & refreshes `ProcPropertyMenu` (`f_002B11EC`). |
| `*0x004D0C18` | `0x004D0C18` | `.bss` | `WeaponLevelData*` — 5-byte rank thresholds (`[0]=A 90`, `[1]=B 60`, `[2]=C 35`, `[3]=D 15`, `[4]=E 1`); effective WEXP = `JobData+0x54[t] + Unit+0xBE[t]` (`f_002D0B60`). |
| `JobData + 0x00` | bit `0x08` | RomFS | `ID_上級職` Promoted Class flag (`internal_lv = Unit+0x8D + (promoted ? 20 : 0) + Unit+0xFC`). |
