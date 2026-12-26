#ifndef FE5E_DOWNED_H
#define FE5E_DOWNED_H

#include "fe5e_rules.h"
#include <stdbool.h>
#include <stdint.h>

/* ============================================================================
 * Fire Emblem: Awakening 5e — BG3 Downed State, Death Saving Throws & Help
 *
 * Pure C rules module (zero dependency on recomp.h / Context*), 100% unit-testable.
 *
 * Architecture ("1 HP Proxy + Downed Registry"):
 *   - When an upright Blue Player unit takes lethal damage (dmg >= hp_before),
 *     we clamp damage to (hp_before - 1) so Unit+0x8F stays at 1 HP in Force 0
 *     and register the unit as Downed (displayed as 0 HP on HUD/stat sheets).
 *   - Any subsequent hit while Downed is NOT clamped (1 HP -> 0 HP), triggering
 *     Awakening's 100% native permadeath / Casual retreat / Lord Game Over!
 *   - Start of a Downed unit's turn rolls 1d20 Death Save:
 *       Nat 20:  Revives immediately at 1 HP (conscious).
 *       10..19:  +1 Success (3 Successes -> Stabilized, stops rolling).
 *       2..9:    +1 Failure.
 *       Nat 1:   +2 Failures.
 *       >=3 Fail: Permanent death.
 *   - Ally Help action (Main Action, <= 1.75u reach) revives a Downed ally at
 *     1 HP and flags them as revived_bonus_only (Bonus Action + Movement only
 *     on their next conscious turn, matching BG3!).
 * ============================================================================ */

#define FE5E_MAX_DOWNED_SLOTS 32
#define FE5E_HELP_REACH_UNITS 2.00f /* Continuous Euclidean reach (3.0m — comfortable in crowded melee) */

/* AI targeting policies for Downed player units */
#define FE5E_DOWNED_AI_TACTICAL  0  /* Default: prefer upright threats; only coup-de-grace if none reachable */
#define FE5E_DOWNED_AI_RUTHLESS  1  /* BG3 Tactician: prioritize finishing off Downed units */
#define FE5E_DOWNED_AI_MERCIFUL  2  /* Never target Downed units */

typedef enum Fe5eDeathSaveOutcome {
    FE5E_DSAVE_NONE       = 0,
    FE5E_DSAVE_SUCCESS    = 1, /* 10..19 */
    FE5E_DSAVE_STABILIZED = 2, /* Reached 3 successes */
    FE5E_DSAVE_FAIL       = 3, /* 2..9 */
    FE5E_DSAVE_CRIT_FAIL  = 4, /* Nat 1 (+2 failures, still < 3) */
    FE5E_DSAVE_DEAD       = 5, /* Reached >= 3 failures */
    FE5E_DSAVE_NAT20_UP   = 6  /* Nat 20 -> instant revive at 1 HP */
} Fe5eDeathSaveOutcome;

typedef struct Fe5eDownedEntry {
    uint32_t unit_ptr;
    bool     active;
    bool     stabilized;
    uint8_t  successes;        /* 0..3 */
    uint8_t  failures;         /* 0..3 */
    uint32_t last_roll_round;  /* Last initiative round a save was rolled (prevents duplicate rolls) */
} Fe5eDownedEntry;

typedef struct Fe5eDeathSaveResult {
    uint8_t              die;
    Fe5eDeathSaveOutcome outcome;
    uint8_t              successes;
    uint8_t              failures;
} Fe5eDeathSaveResult;

/* Clear all Downed & revived-pending records (called on map start & chapter victory). */
void fe5e_downed_reset_map(void);

/* Query whether unit_ptr is currently Downed (active == true, including Stabilized). */
bool fe5e_downed_is_downed(uint32_t unit_ptr);

/* Query whether unit_ptr is currently Downed AND Stabilized (3 successes). */
bool fe5e_downed_is_stabilized(uint32_t unit_ptr);

/* Retrieve read-only Downed record (NULL if not currently Downed). */
const Fe5eDownedEntry *fe5e_downed_get(uint32_t unit_ptr);

/* Return count of currently Downed units. */
uint32_t fe5e_downed_count(void);

/* Enter Downed state for unit_ptr (ok=0, fail=0, stabilized=false). Returns false if already downed or full. */
bool fe5e_downed_enter(uint32_t unit_ptr);

/* Exit Downed state (on Help, Heal, Nat 20, or permanent death). */
bool fe5e_downed_clear(uint32_t unit_ptr);

/* Returns true if unit_ptr is Downed, not Stabilized, and has not rolled a Death Save in `round` yet. */
bool fe5e_downed_needs_save_this_round(uint32_t unit_ptr, uint32_t round);

/*
 * Roll a 1d20 Death Saving Throw for unit_ptr in `round`.
 * If forced_d20 is in [1..20], uses forced_d20 deterministically; otherwise rolls rng 1..20.
 * Automatically clears Downed on Nat 20 (revive) or >= 3 Failures (dead).
 */
Fe5eDeathSaveResult fe5e_downed_roll_save(
    Fe5eRng *rng,
    uint32_t unit_ptr,
    uint8_t  forced_d20,
    uint32_t round
);

/*
 * Persistent revived_bonus_only flag (survives round-boundary action table resets!):
 *   - Marked when an ally revives unit_ptr via `Help`.
 *   - Consumed once when unit_ptr starts its next conscious turn (sets actions_left = 0, bonus = 1).
 */
void fe5e_downed_mark_revived_bonus_only(uint32_t unit_ptr);
bool fe5e_downed_has_revived_bonus_only(uint32_t unit_ptr);
bool fe5e_downed_consume_revived_bonus_only(uint32_t unit_ptr);

/*
 * Determine whether lethal damage to a defender should be clamped to the 1 HP proxy:
 *   - Only Blue Player units (defender_faction == 0).
 *   - Only when enabled and defender is NOT already Downed (already Downed -> Coup-de-Grace!).
 *   - When true, writes *out_clamped_dmg = hp_before - 1 (so HP lands on 1 HP proxy).
 */
bool fe5e_downed_should_clamp_lethal(
    bool     enabled,
    uint8_t  defender_faction,
    uint32_t defender_unit_ptr,
    int32_t  hp_before,
    int32_t  dmg,
    int32_t *out_clamped_dmg
);

/*
 * Adjust a healing staff / heal roll targeting a Downed unit sitting on the 1 HP proxy:
 * Because proxy HP=1 represents 0 HP, adds (rolled_heal - 1) so final HP == rolled_heal (min 1).
 * For upright units, returns rolled_heal unchanged.
 */
int32_t fe5e_downed_adjust_heal_amount(uint32_t unit_ptr, int32_t rolled_heal);

/*
 * Check Total Party Kill (TPK): returns true if living_count > 0 and EVERY living
 * Blue Player unit in living_player_units[0..living_count-1] is currently Downed.
 */
bool fe5e_downed_check_tpk(const uint32_t *living_player_units, uint32_t living_count);

#endif /* FE5E_DOWNED_H */
