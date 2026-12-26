#ifndef FE5E_ACTIONS_H
#define FE5E_ACTIONS_H

#include <stdbool.h>
#include <stdint.h>

/* ============================================================================
 * Fire Emblem: Awakening 5e — BG3 Action, Bonus Action & Split Movement Engine
 *
 * Pure C rules module (zero dependency on recomp.h / Context*), 100% unit-testable.
 * ============================================================================ */

#define FE5E_MAX_ACTION_UNITS 128

/* Awakening MapMind + 0x07 command IDs (verified from f_0016040C & mapUnitCommand::*) */
#define FE5E_MIND_WAIT       0x01u
#define FE5E_MIND_TALK       0x02u
#define FE5E_MIND_ATTACK     0x03u
#define FE5E_MIND_STAFF      0x04u
#define FE5E_MIND_ITEM_USE   0x05u
#define FE5E_MIND_TRADE      0x06u
#define FE5E_MIND_VISIT_1    0x08u
#define FE5E_MIND_VISIT_2    0x09u
#define FE5E_MIND_DANCE      0x0Cu
#define FE5E_MIND_RALLY      0x0Du
#define FE5E_MIND_DOOR       0x0Eu
#define FE5E_MIND_CHEST      0x0Fu
#define FE5E_MIND_PAIR_UP    0x10u
#define FE5E_MIND_SWITCH     0x11u
#define FE5E_MIND_TRANSFER   0x12u
#define FE5E_MIND_SEPARATE   0x13u
#define FE5E_MIND_MOVE_WAIT  0x18u
#define FE5E_MIND_HELP       0xFDu /* Custom injected BG3 Help action (revive Downed ally -> 1 HP) */

/* Awakening Item ID for Physic (mapped to 5e Healing Word -> Bonus Action) */
#define FE5E_ITEM_PHYSIC     135u

/* Per-turn 1x Free sub-action bitmask (mirrors Awakening MapMind + 0x0F bits) */
#define FE5E_FREE_TRADED      0x02u /* Trade (mapUnitCommand::Trade & mapItemSubMenu::Trade) */
#define FE5E_FREE_CONVOY      0x04u /* Convoy (mapUnitCommand::Transporter) */
#define FE5E_FREE_TRANSFERRED 0x08u /* Transfer (mapUnitCommand::UnitedTrade) */
#define FE5E_FREE_ONCE_MASK   (FE5E_FREE_TRADED | FE5E_FREE_CONVOY | FE5E_FREE_TRANSFERRED)

typedef enum Fe5eActionCost {
    FE5E_COST_FREE     = 0, /* Talk, Switch, Transfer, Trade, Convoy, Equip, Discard */
    FE5E_COST_ACTION   = 1, /* Attack, Dance, Dash, Disengage, Pair Up, Non-Physic Staves */
    FE5E_COST_BONUS    = 2, /* Physic, Item Use (Potions/Tonics/Boosters/Seals), Rally, Door, Chest, Visit */
    FE5E_COST_END_TURN = 3, /* Wait (0x01/0x18), Separate (0x13 unless separate_is_bonus=true), unknown story actions */
} Fe5eActionCost;

typedef enum Fe5eCustomAction {
    FE5E_CUSTOM_NONE      = 0,
    FE5E_CUSTOM_DASH      = 1, /* Action: +max_mov bonus movement for this turn */
    FE5E_CUSTOM_DISENGAGE = 2, /* Action: immune to Opportunity Attacks for this turn */
    FE5E_CUSTOM_MENU_EXIT = 3, /* Free: B-button exit from MapUnitCommand after Trade/Convoy/Switch/Transfer/Equip */
    FE5E_CUSTOM_BG3_MOVE  = 4, /* Free: BG3 direct commit-on-move without opening Unit Command Menu */
    FE5E_CUSTOM_HELP      = 5, /* Action: BG3 Help — revive adjacent Downed ally to 1 HP (Bonus Action only) */
    FE5E_CUSTOM_THROW_AIM = 6, /* Transition: exit MapUnitCommand cleanly into Live 3D Throw Aiming */
} Fe5eCustomAction;

typedef enum Fe5ePairUpLeadCost {
    FE5E_PAIRUP_COST_HALF_MOV = 0, /* Lead pays 50% of max movement (keeps Bonus Action & Main Action) */
    FE5E_PAIRUP_COST_BONUS    = 1, /* Lead pays Bonus Action (keeps full movement & Main Action) */
} Fe5ePairUpLeadCost;

typedef struct Fe5eUnitActionState {
    uint32_t unit_ptr;
    uint8_t  actions_max;        /* 1 for Base classes, 2 for Master / Promoted classes */
    uint8_t  actions_left;       /* Starts at actions_max per turn */
    uint8_t  bonus_actions_left; /* Starts at 1 per turn */
    uint8_t  reactions_left;     /* Starts at 1 per round (prepared for Phase 2 Reactions) */
    int8_t   mov_spent;          /* Terrain-adjusted tiles moved so far this turn */
    float    mov_spent_f;        /* Continuous world units spent this turn (Pillar 3 Free Movement, 1.0u = 1.5m) */
    int8_t   mov_bonus;          /* Bonus movement gained this turn (e.g., +max_mov from Dash) */
    int8_t   max_mov;            /* Cached base Mov for remaining-movement calc & HUD */
    uint8_t  acted_this_turn;    /* Count of commands executed so far this turn (0 = fresh turn) */
    uint8_t  dashed;             /* 1 if unit already committed Dash this turn */
    uint8_t  dash_pending;       /* 1 if unit clicked Dash and is previewing doubled movement (cancelable on B!) */
    int8_t   dash_pending_bonus; /* Temporary mov_bonus added by pending Dash preview (reverted on cancel) */
    uint8_t  disengaged;         /* 1 if unit used Disengage this turn (no Opportunity Attacks) */
    uint8_t  ai_kited;           /* 1 if AI already took its post-attack Split Movement kite pass */
    uint8_t  used_free_mask;     /* Bitmask of 1x/turn free sub-actions used (Trade/Convoy/Transfer) */
    uint8_t  paired_this_turn;   /* 1 if a partner paired onto this unit this turn (locks Switch for this turn) */
    uint8_t  switch_bns_pending; /* 1 if Switch temporarily reserves 1 BNS (commits on Main Action, refunds on Switch-back/cancel) */
    uint32_t switch_orig_lead;   /* Original lead unit_ptr before pending Switch */
} Fe5eUnitActionState;

typedef struct Fe5eActionTable {
    uint32_t            count;
    Fe5eUnitActionState entries[FE5E_MAX_ACTION_UNITS];
} Fe5eActionTable;

/* Reset all per-unit action states (e.g. chapter / map start). */
void fe5e_actions_reset_all(Fe5eActionTable *t);

/* Begin or refresh a unit's turn with 1 Action (or max_actions for Master Classes), 1 Bonus Action, 1 Reaction, and 0 Mov spent. */
Fe5eUnitActionState *fe5e_actions_begin_turn(Fe5eActionTable *t, uint32_t unit_ptr, int8_t max_mov);
Fe5eUnitActionState *fe5e_actions_begin_turn_ex(Fe5eActionTable *t, uint32_t unit_ptr, int8_t max_mov, uint8_t max_actions);

/* Find an existing state for unit_ptr (NULL if not tracked yet). */
Fe5eUnitActionState *fe5e_actions_find(Fe5eActionTable *t, uint32_t unit_ptr);
const Fe5eUnitActionState *fe5e_actions_find_const(const Fe5eActionTable *t, uint32_t unit_ptr);

/* Find or lazily initialize a unit's turn state (1 or max_actions Actions, 1 Bonus, 1 Reaction, 0 Mov spent). */
Fe5eUnitActionState *fe5e_actions_get_or_init(Fe5eActionTable *t, uint32_t unit_ptr, int8_t max_mov);
Fe5eUnitActionState *fe5e_actions_get_or_init_ex(Fe5eActionTable *t, uint32_t unit_ptr, int8_t max_mov, uint8_t max_actions);

/* Transfer turn resources cleanly across Pair-Up Switch (old_lead -> new_lead, preserving spent Actions). */
void fe5e_actions_transfer_switch(Fe5eActionTable *t, uint32_t old_lead, uint32_t new_lead, int8_t new_max_mov);
void fe5e_actions_transfer_switch_ex(Fe5eActionTable *t, uint32_t old_lead, uint32_t new_lead, int8_t new_max_mov, uint8_t new_max_actions);

/* Upgrade a unit's max_actions mid-turn (e.g. using a Master Seal on the battlefield -> immediately grants +1 Action!). */
void fe5e_actions_sync_max_actions(Fe5eUnitActionState *s, uint8_t live_max_actions);

/* Remove a unit entry (e.g. dead/stowed/turn finished). */
void fe5e_actions_clear_unit(Fe5eActionTable *t, uint32_t unit_ptr);

/* Classify an Awakening MapMind command + optional staff/item ID into its 5e action cost. */
Fe5eActionCost fe5e_actions_classify_mind(uint8_t mind_id, uint16_t item_id, bool separate_is_bonus);

/* Classify a specific Staff item ID: Physic (135) -> BONUS, all other staves -> ACTION. */
Fe5eActionCost fe5e_actions_classify_staff(uint16_t item_id);

/* Check if a unit can currently pay a given action cost. */
bool fe5e_actions_can_pay(const Fe5eUnitActionState *s, Fe5eActionCost cost);

/* Compute remaining movement tiles for this turn (base_mov + mov_bonus - mov_spent, clamped >= 0). */
int8_t fe5e_actions_remaining_mov(const Fe5eUnitActionState *s, int8_t live_full_mov);

/* Continuous remaining movement in world units (1.0u = 1.5m) for Pillar 3 Free Movement. */
float fe5e_actions_remaining_mov_f(const Fe5eUnitActionState *s, int8_t live_full_mov);

/* Record continuous world-unit movement spent (syncs mov_spent_f and integer mov_spent). */
void fe5e_actions_spend_mov_f(Fe5eUnitActionState *s, float move_cost_units, int8_t live_full_mov);

/* Compute effective total movement pool for this turn (base_mov + mov_bonus). */
int8_t fe5e_actions_total_mov(const Fe5eUnitActionState *s, int8_t live_full_mov);

/* Effective Actions remaining (reserves 1 Action while a cancelable Dash preview is active). */
uint8_t fe5e_actions_effective_actions_left(const Fe5eUnitActionState *s);

/* Effective Bonus Actions remaining (reserves 1 Bonus Action while a Switch preview is pending). */
uint8_t fe5e_actions_effective_bonus_left(const Fe5eUnitActionState *s);

/* Check if Pair-Up Switch is currently usable (locked on initial Pair-Up turn; requires ACT & BNS unless switching back). */
bool fe5e_actions_can_switch(const Fe5eUnitActionState *s);

/* Permanently spend reserved Switch Bonus Action when committing any Main Action. */
bool fe5e_actions_commit_switch_bns(Fe5eUnitActionState *s);

/* 5e Mount-Up Pair Up lead cost checks & application (-50% Mov vs Bonus Action). */
bool fe5e_actions_lead_can_pay_pairup(
    const Fe5eUnitActionState *lead_st,
    int8_t lead_full_mov,
    Fe5ePairUpLeadCost mode,
    bool lead_already_done
);
Fe5ePairUpLeadCost fe5e_actions_apply_pairup_lead_cost(
    Fe5eUnitActionState *lead_st,
    int8_t lead_full_mov,
    Fe5ePairUpLeadCost preferred_mode,
    bool lead_already_done
);

/* Execute an immediate BG3 Dash (Action): spends 1 Action, adds +full_mov to mov_bonus, deducts move_cost. */
bool fe5e_actions_apply_dash(Fe5eUnitActionState *s, int8_t move_cost, int8_t full_mov);

/* Cancelable Player Dash lifecycle:
 *   1. begin_dash_preview : temporarily adds +full_mov without permanently spending Action yet
 *   2. cancel_dash_preview: reverts temporary +full_mov if player presses B back to idle (0 Actions spent!)
 *   3. commit_dash_preview: permanently spends 1 Action & sets dashed=1 once Dash movement confirms */
bool fe5e_actions_begin_dash_preview(Fe5eUnitActionState *s, int8_t move_cost, int8_t full_mov);
bool fe5e_actions_cancel_dash_preview(Fe5eUnitActionState *s);
bool fe5e_actions_commit_dash_preview(Fe5eUnitActionState *s);
int  fe5e_actions_cancel_all_pending_dashes(Fe5eActionTable *t);

/* Execute a BG3 Disengage (Action): spends 1 Action, marks disengaged=1, deducts move_cost. */
bool fe5e_actions_apply_disengage(Fe5eUnitActionState *s, int8_t move_cost, int8_t full_mov);

/* Mark 1x/turn Free sub-actions (Trade/Convoy/Transfer) as spent for this unit's turn. */
void fe5e_actions_mark_free_used(Fe5eUnitActionState *s, uint8_t mask);

/* Check if a 1x/turn Free sub-action bit has already been used this turn. */
bool fe5e_actions_has_used_free(const Fe5eUnitActionState *s, uint8_t bit);

/*
 * Smart BG3 AI Dash heuristic (evaluated UP FRONT before the unit walks):
 *   - Must be healthy (hp * 2 > max_hp) and armed (has_attack_weapon).
 *   - Melee (wpn_max_range <= 1): Dashes when nearest hostile is in [full_mov + 2, 2*full_mov + 2]
 *     (closes directly into melee engagement without causing far backliners to dogpile Turn 1).
 *   - Ranged (wpn_max_range >= 2): Dashes only when far outside shooting staging range
 *     [full_mov + wpn_max_range + 4, 2*full_mov + wpn_max_range + 2], preserving archer/mage spacing.
 */
bool fe5e_ai_should_dash(
    int8_t full_mov,
    int    nearest_hostile_dist,
    int    wpn_max_range,
    int    hp,
    int    max_hp,
    bool   has_attack_weapon
);

/*
 * Decide BG3 AI follow-up turn continuation (Enemy/Ally AI):
 *   - Consumable Item Use (0x05) or Physic Staff with bonus_actions_left > 0 and actions_left > 0 -> Bonus Action, keeps Action!
 *   - AI Dash (was_ai_dash): spends 1 Action & adds +full_mov; Master Classes (actions_max == 2) still have 1 Action left to Attack!
 *   - Attack / Action Staff: spends 1 Action; Master Classes with actions_left > 0 keep active to Double or Move+Hit again!
 *   - Wait / Move-only or safety cap (>= 4 actions/turn): ends turn cleanly with zero loops.
 */
bool fe5e_actions_ai_consume(
    Fe5eUnitActionState *s,
    uint8_t mind_id,
    int8_t move_cost,
    int8_t full_mov,
    bool *out_triggered_bonus_item
);
bool fe5e_actions_ai_consume_ex(
    Fe5eUnitActionState *s,
    uint8_t mind_id,
    uint16_t item_id,
    bool was_ai_dash,
    int8_t move_cost,
    float fm_move_cost,
    int8_t full_mov,
    bool *out_triggered_bonus_item,
    bool *out_triggered_extra_action
);
bool fe5e_actions_ai_consume_v2(
    Fe5eUnitActionState *s,
    uint8_t mind_id,
    uint16_t item_id,
    bool was_ai_dash,
    bool was_ai_disengage,
    bool was_ai_kite,
    bool allow_post_attack_kite,
    int8_t move_cost,
    float fm_move_cost,
    int8_t full_mov,
    bool *out_triggered_bonus_item,
    bool *out_triggered_extra_action,
    bool *out_triggered_kite
);

/*
 * Consume an action/bonus action and movement spent on a committed MapSeqMind command.
 *
 * Returns true if the unit's turn should now END (set HAS_ACTED = 1),
 * or false if the unit should remain ACTIVE on the map to spend its remaining
 * Action, Bonus Action, or Split Movement.
 */
bool fe5e_actions_consume(
    Fe5eUnitActionState *s,
    Fe5eActionCost cost,
    int8_t move_cost,
    int8_t full_mov,
    bool has_usable_bonus,
    bool manual_end_turn
);

/* Apply BG3 Help (Main Action): spends 1 Action (commits pending Switch BNS) and keeps unit active. */
bool fe5e_actions_apply_help(Fe5eUnitActionState *s, int8_t move_cost, int8_t full_mov);

/* Apply BG3 revived-by-Help penalty on turn start: Main Action(s) start spent (0), Bonus Action = 1, full Mov. */
void fe5e_actions_apply_revived_bonus_only(Fe5eUnitActionState *s);

/* Human-readable cost label for logs/telemetry. */
const char *fe5e_action_cost_name(Fe5eActionCost cost);

/* Human-readable MapMind command name for logs/telemetry. */
const char *fe5e_mind_name(uint8_t mind_id, uint16_t item_id);

#endif /* FE5E_ACTIONS_H */
