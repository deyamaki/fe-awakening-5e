---
doc_type: design-plan
pillar: pillar-1-combat-5e
status: implemented
updated: 2026-12-25
tags:
  - design
  - bg3
  - downed
  - death-saves
  - help-action
---

# BG3 Downed State, Death Saving Throws & `Help` Revive — Implementation Reference

> **Status:** Planned / Reference Document (no code implemented yet). Designed specifically around our existing `fe-awakening-5e` architecture (`119` active hooks) so a future session can implement and playtest it cleanly with minimal reverse-engineering.

---

## 1. Gameplay Goal (BG3 Parity)

When a **Player** (or optionally green **Ally**) unit loses all HP:
1. **Enter Downed State (`0 HP`):** Instead of dying immediately, the unit falls **Downed** on the battlefield (stays in place, cannot act, cannot take Opportunity Attacks, cannot Dual Strike/Guard, and stops projecting Ring Auras).
2. **Coup-de-Grâce (1 Hit = Permanent Death):** If a Downed unit takes **any damage** from another hit, they **permanently die** (Awakening's native Classic permadeath / Casual retreat / Chrom & Robin Game Over fires normally).
3. **Death Saving Throws (Start of Downed Unit's Turn):**
   - Roll **`1d20`** automatically at the start of the Downed unit's initiative turn (with a floating HUD toast and 3D world-space pip feedback):
     - **`Nat 20`:** Immediately revives at **`1 HP`** (clears Downed, wakes up conscious).
     - **`10–19`:** **`+1 Success`** (`3 Successes` → **Stabilized**: stops rolling Death Saves, remains Downed at `0 HP` until Helped/Healed or chapter victory).
     - **`2–9`:** **`+1 Failure`**.
     - **`Nat 1`:** **`+2 Failures`**.
     - **`3 Failures`:** **Permanent Death** (same native death sequence as coup-de-grâce).
   - After rolling (unless revived by `Nat 20`), the initiative queue automatically advances to the next living unit.
4. **`Help` Action (Ally Revive):**
   - Any conscious ally with a **Main Action** available who is within melee reach (`<= 1.75u` continuous Euclidean distance) of a Downed ally gets a **`Help`** command in the Map Unit Command Menu (injected alongside `Dash` and `Disengage`).
   - Using `Help` spends the helper's **Main Action**, revives the ally to **`1 HP`**, clears Downed, and flags the revived unit as **`revived_bonus_only = true`** so on their turn they have **only their Bonus Action (+ Movement)** left (`Main Action` starts spent, matching BG3!).
   - Healing spells/staves (`Heal`, `Mend`, `Physic`, `Fortify`) targeting a Downed ally also revive them cleanly from `0 HP` (restoring the rolled heal amount and clearing Downed).
5. **Enemies:** Enemies die immediately at `0 HP` (standard 5e/BG3 behavior).

---

## 2. Core Architectural Insight: "1 HP Proxy + Downed Registry"

Letting Awakening's native `Unit+0x8F` hit `0` on the first lethal strike would immediately trigger Awakening's death sequence (`ActionDie`, Force 0 removal, actor deletion, Pair-Up unlink, and Chrom/Robin Game Over), making it brittle to keep the unit on the map for Death Saves, `Help`, Healing, and Coup-de-Grâce.

Instead, use a **1 HP Proxy** backed by a pure-C `Fe5eDownedRegistry`:

```mermaid
stateDiagram-v2
    [*] --> Upright
    Upright --> Downed : Lethal hit (Player/Ally)\nClamp calc HP to 1 HP proxy\nSet is_downed=true, ok=0, fail=0
    Downed --> Dead : Any damage while Downed (1 HP -> 0 HP)\nNative Awakening death + Game Over!
    Downed --> Downed : Turn start d20 10-19 (+1 OK)\nor d20 2-9 (+1 Fail) / Nat 1 (+2 Fail)
    Downed --> Stabilized : 3 Successes\n(No more rolls; still 0 HP)
    Downed --> Dead : 3 Failures\nSet HP=0 + native Unit death
    Stabilized --> Dead : Any damage while Stabilized (1 HP -> 0 HP)
    Downed --> Upright : Ally Help (1 HP, Bonus Action only)\nor Heal Staff or Nat 20 Death Save
    Stabilized --> Upright : Ally Help (1 HP, Bonus Action only)\nor Heal Staff or Chapter Clear
    Dead --> [*]
```

### Why the 1 HP Proxy Works So Cleanly
- **Zero Awakening pool corruption:** Downed units stay validly registered in Force 0 (`UnitPool`), so allies can walk up to them, target them with Healing staves or `Help`, and enemies can still target them for a coup-de-grâce.
- **100% Native Coup-de-Grâce & Permadeath:** When a Downed unit takes one more hit, our strike hook simply **does not clamp** — their `1 HP` drops to `0 HP`, and Awakening executes its own native death quote, Classic permadeath / Casual retreat, and Lord Game Over with zero custom death-cleanup bugs!
- **Display Illusion (`0 HP`):** Anywhere HP is displayed (bottom-screen status sheet, top-screen HUD, 3D world-space ring/pips), if `fe5e_downed_is_downed(unit_ptr)` is true, display **`0`** instead of `1` + show a pulsing red/gold **`DOWNED`** ground ring and **`O O O / X X X`** Death Save pips!

---

## 3. Module & File Architecture

### A. Pure C Rules Module (Zero Guest Dependencies — Unit-Testable)
- **`include/fe5e_downed.h`** `[NEW]`
- **`src/rules5e/fe5e_downed.c`** `[NEW]`
- **`Makefile` & `scripts/build_mod.py`** `[MODIFY]` (compile `src/rules5e/fe5e_downed.c` into both `test_rules5e` and `fe_awakening_5e.so`)

```c
#define FE5E_MAX_DOWNED_SLOTS 32
#define FE5E_HELP_REACH_UNITS 1.75f /* Continuous Euclidean reach (matches melee adjacency) */

typedef enum Fe5eDeathSaveOutcome {
    FE5E_DSAVE_NONE       = 0,
    FE5E_DSAVE_SUCCESS    = 1, /* 10..19 */
    FE5E_DSAVE_STABILIZED = 2, /* Reached 3 successes */
    FE5E_DSAVE_FAIL       = 3, /* 2..9 */
    FE5E_DSAVE_CRIT_FAIL  = 4, /* Nat 1 (+2 failures) */
    FE5E_DSAVE_DEAD       = 5, /* Reached >= 3 failures */
    FE5E_DSAVE_NAT20_UP   = 6  /* Nat 20 -> instant revive at 1 HP */
} Fe5eDeathSaveOutcome;

typedef struct Fe5eDownedEntry {
    uint32_t unit_ptr;
    bool     active;
    bool     stabilized;
    uint8_t  successes;        /* 0..3 */
    uint8_t  failures;         /* 0..3 */
} Fe5eDownedEntry;

typedef struct Fe5eDeathSaveResult {
    uint8_t              die;
    Fe5eDeathSaveOutcome outcome;
    uint8_t              successes;
    uint8_t              failures;
} Fe5eDeathSaveResult;
```

Core pure-C functions:
- `fe5e_downed_reset_map(void)` — called on map start & chapter clear.
- `fe5e_downed_is_downed(uint32_t unit_ptr)` / `fe5e_downed_get(uint32_t unit_ptr)`.
- `fe5e_downed_enter(uint32_t unit_ptr)` — registers unit as Downed (`ok=0, fail=0, stabilized=false`).
- `fe5e_downed_clear(uint32_t unit_ptr)` — called on `Help`, Heal, `Nat 20`, or actual death.
- `fe5e_downed_roll_save(Fe5eRng *rng, uint32_t unit_ptr, uint8_t forced_d20)` — resolves `1d20` Death Save cleanly (supports deterministic `forced_d20` for unit tests and Studio testing).

### B. Action Economy Integration (`include/fe5e_actions.h`, `src/turn_order/fe5e_actions.c`)
- Add `FE5E_MIND_HELP = 0xFDu` (alongside `FE5E_MIND_DASH = 0xFEu` and `FE5E_MIND_DISENGAGE = 0xFFu`) classified as `FE5E_COST_ACTION`.
- Add `bool revived_bonus_only;` to `Fe5eUnitActionState`:
  - Set `revived_bonus_only = true` when a unit is revived via `Help`.
  - Inside `fe5e_actions_on_turn_start(unit_ptr)`: if `revived_bonus_only` is true, set **`actions_left = 0`**, **`bonus_left = 1`**, full movement, and clear `revived_bonus_only = false`.
  - If the revived unit has NOT taken their turn yet in the current round (or if already in their turn), they immediately get **Bonus Action + Movement only** on their next conscious turn!
- Add `bool enable_5e_death_saves;` toggle to `Fe5eDebugConfig` (`src/core/fe5e_debug.c` + Studio Tab 2 hot-reload checkbox).

### C. Combat Interception (`src/hooks/fe5e_combat_trace_hooks.c`)
All combat damage ALREADY passes through our hooked `f_002681E0` (`ResolveStrikeSimple`) and `f_002687E0` (`ResolveStrikeMain`):
1. **Lethal Hit → Enter Downed (1 HP Proxy):**
   - Check defender faction (`Unit+0x00` or force index: Player `0`, optionally Ally `2` — **never Enemies**).
   - If `!fe5e_downed_is_downed(def_ptr)` and `hp_after <= 0` (computed damage >= `hp_before`):
     - Clamp final applied damage to `hp_before - 1` so `calc_hp` / `Unit+0x8F` lands on **`1 HP`**!
     - Call `fe5e_downed_enter(def_ptr)` and emit a clear HUD toast: `"<Name> is DOWNED! (Death Saves)"`.
     - If the newly Downed unit was **Paired Up**, either force-Separate the partner onto the nearest passable spot (preferred, so the partner can immediately `Help` them next turn) or lock Switch (see Open Decisions below).
2. **Coup-de-Grâce (Hit While Already Downed):**
   - If `fe5e_downed_is_downed(def_ptr)`:
     - **Advantage on incoming attacks:** In `resolve_matchup_mods()`, grant `advantage_sources++` against any Downed defender (authentic 5e/BG3 Unconscious rule!).
     - **Do NOT clamp damage:** Any hit (`dmg >= 1`) reduces the `1 HP` proxy to **`0 HP`**, clears `fe5e_downed_clear(def_ptr)`, and lets Awakening's native death/retreat/Game Over sequence execute cleanly!
3. **Healing a Downed Unit (`f_002B3510` / `f_002EC198`):**
   - When a healing staff (`Heal`, `Mend`, `Physic`, `Fortify`) targets a unit with `fe5e_downed_is_downed(target_ptr)`:
     - Adjust the effective heal by `-1` (so `1 HP` proxy + `(rolled - 1)` = exact `rolled` HP instead of `rolled + 1`!).
     - Call `fe5e_downed_clear(target_ptr)` and toast `"<Name> revived (+X HP)!"`.
4. **HP Display Override (`0 HP` while Downed):**
   - In bottom-screen status sheet (`f_001F1428` / `f_002E0818` HP draw) and top-screen HUD, if `fe5e_downed_is_downed(uptr)`, draw `0` instead of `1` and replace the green HP bar fill with a pulsing red/empty bar.
5. **Chapter Victory Auto-Stabilize (`f_00153EA8` — already hooked):**
   - On `ChapterSeq::OnChapterClear`, call `fe5e_downed_reset_map()` — every Downed unit is already safely at `1 HP` in Force 0, so they survive the chapter cleanly!

### D. Turn Start, Death Saving Throws, 3D Visuals & Auto-Advance (`src/hooks/fe5e_initiative_hooks.c`)
1. **Turn Start Hook (already manages individual-unit initiative turns!):**
   - When the active turn in `g_init_q` reaches a unit where `fe5e_downed_is_downed(active_u)` is true:
     - Do **not** grant normal player movement/menu control.
     - If `!entry->stabilized`:
       - Call `fe5e_downed_roll_save(&rng, active_u, forced_d20)`.
       - Show a prominent top-screen toast (e.g., `"Chrom Death Save: 14 (2/3 OK)"`, `"Chrom Death Save: 4 (1/3 FAIL)"`, `"Chrom NAT 1! (2/3 FAIL)"`, `"Chrom STABILIZED!"`, or `"Chrom NAT 20! Revived (1 HP)!"`).
       - If outcome == `FE5E_DSAVE_NAT20_UP`: keep their turn active (or grant Bonus Action only per design choice), `Unit+0x8F = 1`, allow normal control!
       - If outcome == `FE5E_DSAVE_DEAD`: trigger native unit death (`Unit+0x8F = 0` + native death handler — see Section 4 below).
     - If still Downed after the roll (or already Stabilized), pause briefly (~0.6–0.9s so the player reads the Death Save roll) and **auto-end their turn** so the initiative queue advances cleanly to the next unit!
2. **3D World-Space Downed Indicator (`draw_overworld_turn_numbers` / `draw_3d_oa_threat_circles`):**
   - Reuse our existing 3D ground-ring renderer (`f_002F50E4` -> `white_tex` quads) to draw a **pulsing crimson/gold Downed ring** under every Downed unit!
   - Project the unit's world position to 2D top-screen coords (same camera projection already used for floating initiative numbers) and draw compact `UI_S` pips: e.g. **`DOWN  O O .  X . .`** (green/gold successes, red failures) or **`STABLE`**!
3. **Disable Reactions / Auras / Duals While Downed:**
   - `fe5e_reactions_can_unit_react()`: return `false` if `fe5e_downed_is_downed(u)`.
   - `fe5e_compute_ring_auras()`: skip any unit where `fe5e_downed_is_downed(u)`.
   - Dual Strike / Dual Guard hooks (`f_0027244C`, `f_002B49A4`): skip Downed partners.

### E. `Help` Command Injection (`src/hooks/fe5e_action_hooks.c`)
Reuses our **exact proven `Dash` / `Disengage` menu injection pipeline** (0 new menu hooks needed!):
1. **`f_0030071C` (`Menu::InitItems`):** Allocate one more command slot (`g_help_item_obj`) right next to `g_dash_item_obj` / `g_disengage_item_obj` (using the `mapUnitCommand::Cheer` vtable trick).
2. **`f_001DBC34` (`Cheer::CheckUsability`):** For `g_help_item_obj`:
   - Scan Force 0 (and optionally Force 2) for any `u` with `fe5e_downed_is_downed(u)` within `<= 1.75u` Euclidean distance of the acting unit's `g_fpos`.
   - If found AND acting unit has `actions_left > 0` → return **Enabled** (`1`); if found & `actions_left == 0` → **Greyed/Disabled** (`2`); if no Downed ally in reach → **Hidden** (`3`)!
3. **`f_001DBCF0` (`Cheer::GetName`) & `f_001DBCD8` (`Cheer::GetHelp`):**
   - Name: `"Help"` (or `"Help <Name>"` if 1 ally in reach).
   - Help text: `"Revive a downed ally to 1 HP (Main Action). They wake with only a Bonus Action."`
4. **`f_001DBC68` (`Cheer::Decide`):**
   - Pick the nearest Downed ally within `<= 1.75u` (or if 2+ Downed allies are adjacent, open a quick target cycle or revive nearest — start with nearest for v1, upgrade to target selector if ever needed).
   - Call `fe5e_actions_spend_action(ctx, acting_unit)` (spends helper's Main Action).
   - Call `fe5e_downed_clear(target_ally)`, ensure `Unit+0x8F = 1`, set `target_action_state->revived_bonus_only = true` (and if the revived ally already had `actions_left` initialized for this round, zero `actions_left = 0` immediately!).
   - Play a positive heal/revive SFX + floating toast: `"<Helper> helped <Target> up (1 HP, Bonus Action only)!"`.
   - Keep the helper's remaining Bonus Action / Movement usable (exact same post-command flow as `Disengage`!).

### F. Free Movement & AI Behavior (`src/hooks/fe5e_free_move_hooks.c`)
- **Pass-through:** Allies can walk through a Downed ally's position without collision lock.
- **Downed Unit Selection / Targeting:**
  - Prevent manual player cursor from moving/commanding a Downed unit (`f_0016040C` / `MapSeqHuman`).
  - AI behavior (configurable):
    - **Default (Tactical / Fair):** Enemies prioritize upright threats if any are in range, and only strike a Downed unit if no upright threat is reachable (or if configured to BG3 Tactician "double-tap" mode).
    - Because the Downed unit is at `1 HP` in Force 0, Awakening's native AI already knows how to walk up and attack them!

---

## 4. Exact One-Time Reverse-Engineering Needed When Implementing

Almost every hook already exists! Only **2 small Awakening symbols** need to be verified in Ghidra before coding:
1. **Map-Phase Native Unit Death Trigger (for 3 Failed Death Saves):**
   - Find the function Awakening calls when a unit dies outside normal battle strike resolution (e.g., `MapBattle::End` / `Unit::Dead` / `ActionDie` caller — check xrefs to `ActionDie` vtable `work/rtti_vtables.json:33314` or `Unit+0x8F == 0` check inside `MapSeqBattle` / `MapSeq`).
   - *Fallback if complex:* Trigger a lightweight silent 1-damage self/environment kill or invoke the exact `Unit::Die` + `CheckGameOver` pair directly.
2. **All-Party-Downed (TPK) Game Over Check:**
   - Find Awakening's native `GameOver` trigger (xrefs to `gameMainMenu::GameOverMenu` at `work/rtti_vtables.json:67370`) so if every Player unit is simultaneously Downed (or if Chrom/Robin dies to 3 failed Death Saves), Game Over fires cleanly.

---

## 5. Open Design Decisions to Confirm Before Coding

> [!IMPORTANT]
> Confirm these 5 design choices when starting the implementation session:
> 1. **Pair-Up when Lead gets Downed:** Should the Pair-Up partner automatically **Separate** onto the nearest valid spot (so they can `Help` the Downed lead next turn), or stay attached? *(Recommended: auto-Separate!)*
> 2. **Lord (Chrom/Robin) Downed vs Game Over:** Should Chrom & Robin ALSO enter Downed/Death Saves (so allies can `Help` them up, only Game Over if they take a coup-de-grace or fail 3 Death Saves)? *(Recommended: **Yes** — that's the whole joy of BG3!)*
> 3. **All-Party-Downed (TPK):** Instant Game Over as soon as every living Player unit is Downed, or let Death Saves roll out in case someone hits a `Nat 20`? *(Recommended: Instant Game Over on TPK, or optional toggle.)*
> 4. **Green Allies (NPCs):** Should green Ally units also get Downed/Death Saves, or only blue Player units? *(Recommended: Blue Player units only for v1, optional for Allies.)*
> 5. **AI Double-Tap Aggression:** Should enemies prefer attacking upright threats first (fair) or aggressively finish off Downed units like BG3 Tactician/Honour Mode? *(Recommended: Prefer upright threats when in range, finish Downed units when they're the only target — configurable in Studio!)*

---

## 6. Verification Plan (When Implemented)

### Automated Unit Tests (`./fe5e test`)
Add a dedicated `tests/test_rules5e.c` section covering:
- `fe5e_downed_enter` / `is_downed` / `clear` lifecycle & map reset.
- Deterministic `fe5e_downed_roll_save` for `Nat 20` (instant revive), `10–19` (3x -> Stabilized), `2–9` (3x -> Dead), `Nat 1` (+2 failures, 2nd Nat 1 -> Dead).
- `revived_bonus_only` flag in `fe5e_actions`: confirms revived unit starts turn with `actions_left == 0`, `bonus_left == 1`, full movement, and clears flag afterward.
- `resolve_matchup_mods`: confirms incoming attacks vs Downed target receive Advantage.

### In-Game Playtest Checklist (`./fe5e build` + live map)
1. **Enter Downed:** Let an enemy deal lethal damage to a player unit → unit stays on map at displayed `0 HP`, red/gold pulsing Downed ring + `O O O / X X X` pips appear, toast confirms Downed.
2. **Death Saving Throws:** Advance to the Downed unit's turn → d20 rolls automatically, pips update, turn auto-advances. Test `Nat 1` (via `Force d20 = 1`), `Nat 20` (via `Force d20 = 20`), `3 OK` (Stabilized), and `3 Fail` (permanent death).
3. **`Help` Action:** Walk an ally within `1.75u` of the Downed unit → `Help` appears in command menu → using `Help` spends helper's Main Action, revives target at `1 HP`, and target's next turn shows `act` (spent) + `BNS` (available) + `MOV`!
4. **Coup-de-Grâce:** Let an enemy hit a Downed unit → 1 hit permanently kills them (native death quote, Classic permadeath / Casual retreat, Lord Game Over).
5. **Heal Staff & Chapter Clear:** Heal a Downed unit with Lissa's `Heal` (revives cleanly to rolled HP) and finish a map with a Downed unit (auto-stabilizes at `1 HP` and survives).
