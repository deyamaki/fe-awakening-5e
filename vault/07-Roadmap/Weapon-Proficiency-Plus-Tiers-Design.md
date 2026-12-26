---
doc_type: design-plan
pillar: pillar-1-combat-5e
status: implemented
updated: 2026-12-25
tags:
  - design
  - weapons
  - proficiency
  - weapon-ranks
  - 5e
---

# Weapon Proficiency `+` Sub-Tiers (`E / E+ / D / D+ / C / C+ / B / B+ / A / A+`) — Implementation Reference

> **Status:** Planned / Reference Document (no code implemented yet). Designed around our existing `fe-awakening-5e` architecture (`119` active hooks) so a future session can implement and playtest it cleanly.

---

## 1. Gameplay Goal

Split Awakening's 5 weapon ranks into **10 clear mastery tiers** (`E → E+ → D → D+ → C → C+ → B → B+ → A → A+`) with a clean two-step progression loop:
1. **Base Letter (`E`, `D`, `C`, `B`, `A`):** Unlocks **equipping** weapons of that tier (preserves Awakening's native equip checks 100%).
2. **`+` Sub-Tier (`E+`, `D+`, `C+`, `B+`, `A+`):** Represents true **5e Proficiency / Mastery** with that tier, granting the **Proficiency Roll Bonus** (Attack Roll / Damage bonus) once the unit crosses the midpoint of that rank's WEXP bar!

This gives weapon training steady, meaningful milestones without inflating 5e bounded accuracy on every single letter jump, and pairs naturally with our existing WEXP pacing hooks (`f_003CDCD4` / `f_003CE188`).

---

## 2. Exact WEXP Thresholds & Effective WEXP Formula

Awakening stores weapon experience per unit as:
- **Effective WEXP** = `JobData + 0x54 + wtype` (class base WEXP) + `Unit + 0xBE + wtype` (unit earned WEXP), evaluated natively by `f_002D0B60`.
  - *(Important fix during implementation: update `read_battle_side()` and `build_unit_status_snapshot()` in `src/hooks/fe5e_combat_trace_hooks.c` to read `JobData+0x54[wtype] + Unit+0xBE[wtype]` instead of `Unit+0xBE[wtype]` alone so units with class base WEXP like Frederick always match their displayed rank!)*
- Awakening's native `WeaponLevelData*` (`*0x004D0C18`) base letter thresholds are **`1` (`E`), `16` (`D`), `36` (`C`), `61` (`B`), `91` (`A`)**.

### Proposed 10-Tier Progression Table (Bounded 5e Accuracy)

| Sub-Tier | Effective WEXP | Unlocks / Effect | Proposed Roll Bonus *(Tunable)* |
| :--- | :---: | :--- | :--- |
| **`E`** | `1–7` | Equips E-rank weapons (Bronze / Basic) | `+0 Hit, +0 Dmg` |
| **`E+`** | `8–15` | E-rank Mastery | **`+1 Dmg`** *(or `+1 Hit` — see Open Decisions)* |
| **`D`** | `16–25` | Unlocks D-rank weapons (Iron / El-tomes) | *(carries `E+` bonus)* |
| **`D+`** | `26–35` | D-rank Mastery | **`+1 Hit, +1 Dmg`** *(or `+0 Hit, +1 Dmg`)* |
| **`C`** | `36–47` | Unlocks C-rank weapons (Steel / Killer / Arc) | *(carries `D+` bonus)* |
| **`C+`** | `48–60` | C-rank Mastery | **`+1 Hit, +2 Dmg`** |
| **`B`** | `61–75` | Unlocks B-rank weapons (Silver / High Tomes) | *(carries `C+` bonus)* |
| **`B+`** | `76–90` | B-rank Mastery | **`+1 Hit, +2 Dmg`** *(or `+2 Hit, +2 Dmg`)* |
| **`A`** | `91–104` | Unlocks A-rank / Regalia weapons | *(carries `B+` bonus)* |
| **`A+`** | `105+` | A-rank Grandmastery | **`+2 Hit, +3 Dmg`** *(or `+1 Hit, +3 Dmg`)* |

> [!NOTE]
> **Alternative "Per-Weapon-Tier Proficiency" Model (Strict 5e Feel):**
> Instead of flat scaling bonuses across all weapons, hitting the **`+` sub-tier of the weapon's own rank** (`unit_wexp >= plus_threshold(weapon_wexp)`) grants a clean **`+1` Proficiency Bonus** (or full proficiency bonus when proficient, vs reduced when newly unlocked at the base letter!). See Section 5 Open Decisions so you can choose between **Cumulative Mastery Scaling** vs **Tier-Matched Proficiency Bonus**.

```mermaid
flowchart LR
    E["E (1-7)\nEquip E"] --> EP["E+ (8-15)\nMastery Bonus"]
    EP --> D["D (16-25)\nEquip D"]
    D --> DP["D+ (26-35)\nMastery Bonus"]
    DP --> C["C (36-47)\nEquip C"]
    C --> CP["C+ (48-60)\nMastery Bonus"]
    CP --> B["B (61-75)\nEquip B"]
    B --> BP["B+ (76-90)\nMastery Bonus"]
    BP --> A["A (91-104)\nEquip A"]
    A --> AP["A+ (105+)\nGrandmastery"]
```

---

## 3. Module & File Architecture

### A. Pure C Rules Engine (`include/fe5e_types.h`, `include/fe5e_rules.h`, `src/rules5e/fe5e_combat.c`)
1. Define clean enum & helpers in `include/fe5e_types.h` / `include/fe5e_rules.h`:
   ```c
   typedef enum Fe5eWeaponRankTier {
       FE5E_WRANK_NONE = 0,
       FE5E_WRANK_E,  FE5E_WRANK_E_PLUS,
       FE5E_WRANK_D,  FE5E_WRANK_D_PLUS,
       FE5E_WRANK_C,  FE5E_WRANK_C_PLUS,
       FE5E_WRANK_B,  FE5E_WRANK_B_PLUS,
       FE5E_WRANK_A,  FE5E_WRANK_A_PLUS
   } Fe5eWeaponRankTier;

   Fe5eWeaponRankTier fe5e_wexp_to_rank_tier(uint8_t effective_wexp);
   const char        *fe5e_rank_tier_label(Fe5eWeaponRankTier tier); /* "-", "E", "E+", ..., "A+" */
   bool               fe5e_rank_tier_is_plus(Fe5eWeaponRankTier tier);
   ```
2. Update `fe5e_rank_atk_bonus(uint8_t unit_wexp)` and `fe5e_rank_dmg_bonus(uint8_t unit_wexp)` (or tier-matched `fe5e_rank_atk_bonus_ex(unit_wexp, weapon_wexp)`) to evaluate directly off `fe5e_wexp_to_rank_tier()`.
3. Update `fe5e_scale_weapon_exp()` if needed so `A -> A+` (`91 -> 105`) continues gaining `+1 WEXP` per combat rather than capping early at `91`!

### B. Combat, Forecast & Tooltip Integration (`src/hooks/fe5e_combat_trace_hooks.c`)
1. **Effective WEXP fix:** In both `read_battle_side()` and `build_unit_status_snapshot()`, compute:
   `unit_weapon_wexp = clamp((job_base_wexp > 0) ? (job_base_wexp + unit_bonus_wexp) : 0, 0, 255)`.
2. **Top-Right Battle Forecast Breakdown (`draw_top_forecast_5e_panel`):**
   - Replace `wexp_to_rank_char()` with `fe5e_rank_tier_label(fe5e_wexp_to_rank_tier(fc->unit_wexp))` so it renders **`Rank D+ Bonus: +1 Hit +1 Dmg`** / **`Rank C+ Bonus: ...`** instead of single letters.
3. **Bottom-Screen `Atk` & `Bns` Tap Tooltips (`fe5e_format_status_tooltip_slot`):**
   - Display `, Rank D+ (+1)` (or `, C+ Mastery +1`) cleanly when the `+` bonus is active.
4. **WEXP Rank-Up Toast (`f_003CDCD4` / `f_003CE188` — already hooked!):**
   - Compare `before_tier = fe5e_wexp_to_rank_tier(total_wexp)` vs `after_tier = fe5e_wexp_to_rank_tier(total_wexp + scaled)`.
   - Whenever a unit crosses into a **`+` sub-tier** (`!is_plus(before) && is_plus(after)`), fire a bright gold overworld/post-battle toast: **`"SWORD RANK D+! (+1 Bonus)"`** (since Awakening only plays its native Rank-Up banner on base letters `D/C/B/A`, our toast gives instant celebratory feedback on `+` milestones too!).

### C. Bottom-Screen Weapon Rank `+` Badge & Halfway Marker (`hooks.json` + `src/hooks/fe5e_combat_trace_hooks.c`)
1. **Hook `f_001F27A8(status_proc, x, y, wtype)`** (verified in `f_001F1428` — draws each of the unit's 3 bottom-screen weapon rank pills at `(bx + 3 + i*0x1F, by + 0xD4)`!):
   - After `__orig_f_001F27A8(ctx)` draws the weapon icon, letter (`E/D/C/B/A`), and progress bar:
   - Compute `tier = fe5e_wexp_to_rank_tier(effective_wexp)` for `(g_status_unit_ptr, wtype)`.
   - If `fe5e_rank_tier_is_plus(tier)`: draw a crisp gold/cream **`+`** right beside the rank letter in `UI_S` (`Font::SetStyle(3)`)!
   - Optionally draw a tiny 1px midpoint notch on the WEXP progress bar so the player can visually see how close they are to the `+` sub-tier!
2. **Optional Units List / Battle Prep Rank Columns:** Check if `f_001F27A8` is shared with Units List / Inventory status panels; if another helper draws weapon rank letters there, hook that one helper too so `+` appears consistently everywhere.

---

## 4. Exact One-Time Reverse-Engineering Needed When Implementing

Only **2 tiny functions** need a 10-second Ghidra check before coding:
1. **`f_001F27A8` (Bottom-Screen Weapon Rank Pill Drawer):** Confirm exact `x`/`y` of the rank letter (`E/D/C/B/A`) and progress bar inside the `31px`-wide pill so our `+` glyph and midpoint notch align pixel-for-pixel.
2. **`FUN_002ceed8` (called by `f_003CDCD4` / `f_003CE188` to add WEXP):** Check whether Awakening caps `Unit+0xBE[wtype]` at `91` (`A`-rank). If it clamps at `91`, either raise the cap to `105` for `A+` inside `f_003CDCD4`/`f_003CE188`, or let `A` itself (or `91`) be the cap and use `E+ / D+ / C+ / B+` + `A`!

---

## 5. Open Design Decisions to Confirm Before Coding

> [!IMPORTANT]
> Confirm these 3 design choices when starting the implementation session:
> 1. **Bonus Model — Cumulative Mastery vs Tier-Matched Proficiency?**
>    - **Option A (Cumulative Mastery):** Each `+` tier increases your global weapon mastery bonus (`E+`, `D+`, `C+`, `B+`, `A+` scaling up to `+1..+2 Hit` and `+1..+3 Dmg`).
>    - **Option B (Tier-Matched Proficiency — strict 5e):** Every weapon tier (`D`, `C`, `B`, `A`) is unlocked at the base letter, and you only get your **Proficiency / Mastery bonus** when using a weapon whose tier you've reached `+` in (e.g., equipping a Steel Sword at `C` works with `+0` mastery bonus; hitting `C+` grants the `+1/+2` mastery bonus with Steel/C-rank weapons!).
> 2. **Exact Numbers on `+` Tiers:** Should `+` tiers grant **Hit only**, **Damage only**, or **Hit + Damage** (e.g. `E+: +1 Dmg`, `D+: +1 Hit / +1 Dmg`, `C+: +1 Hit / +2 Dmg`, `B+: +2 Hit / +2 Dmg`, `A+: +2 Hit / +3 Dmg` — or tighter bounded `+1 Hit` max)?
> 3. **Does `A+` exist (`105 WEXP`), or does progression cap at `A` (`91 WEXP`, with `E / E+ / D / D+ / C / C+ / B / B+ / A`)?**

---

## 6. Verification Plan (When Implemented)

### Automated Tests (`./fe5e test`)
- Add unit tests in `tests/test_rules5e.c` verifying all 10 WEXP boundaries (`0, 1, 7, 8, 15, 16, 25, 26, 35, 36, 47, 48, 60, 61, 75, 76, 90, 91, 104, 105`), label strings (`"-", "E", "E+", ..., "A+"`), and exact `fe5e_rank_atk_bonus` / `fe5e_rank_dmg_bonus` outputs.

### In-Game Playtest (`./fe5e build`)
1. Inspect units across multiple ranks on the bottom screen (e.g., `E`, `E+`, `D`, `D+`, `C`, `B` Frederick) — confirm crisp `+` badges align cleanly beside the rank letters and effective WEXP includes class base WEXP (`JobData+0x54`).
2. Attack in combat to cross a `+` threshold — verify the gold `+` Rank-Up toast fires and both Top-Right Forecast (`Rank D+ Bonus: ...`) and Bottom-Screen tooltips immediately reflect the new bonus.
3. Verify base-letter equip unlocks (`D` unlocks Iron, `C` unlocks Steel, `B` unlocks Silver) remain 100% intact.
