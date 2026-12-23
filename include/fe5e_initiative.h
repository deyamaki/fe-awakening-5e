#ifndef FE5E_INITIATIVE_H
#define FE5E_INITIATIVE_H

#include "fe5e_rules.h"
#include <stdbool.h>
#include <stdint.h>

#define FE5E_MAX_INIT_UNITS 128

typedef struct Fe5eInitUnitInput {
    uint32_t unit_ptr;
    uint32_t partner_ptr;     /* Pair-Up back partner (Unit + 0x70 when Unit + 0x94 & 0x02), else 0 */
    uint8_t  faction;         /* 0=Player, 1=Enemy, 2=Ally */
    uint8_t  dex_stat;        /* FE SPD */
    uint8_t  round1_priority; /* Round-1-only opening priority (>0 acts before everyone on Round 1 only) */
} Fe5eInitUnitInput;

typedef struct Fe5eInitEntry {
    uint32_t unit_ptr;
    uint32_t partner_ptr;     /* Last-seen Pair-Up back partner (tracks Switch & Separate continuity) */
    uint8_t  faction;
    uint8_t  dex_stat;
    int8_t   dex_mod;
    uint8_t  die_roll;
    int16_t  score;
    uint8_t  round1_priority; /* Active on Round 1 only; cleared & re-sorted on Round 2+ */
    uint8_t  acted;           /* 1 = already finished its turn this round */
    uint8_t  in_active_group; /* 1 = currently taking its turn (solo or linked) */
    uint8_t  display_rank;    /* 1..N upcoming order (1 = up now; 0 = acted this round) */
} Fe5eInitEntry;

typedef struct Fe5eInitQueue {
    bool          initialized;
    uint32_t      round;
    uint8_t       die_sides;       /* 4 = BG3 1d4 + DEX (default), 20 = Tabletop 5e 1d20 + DEX */
    uint8_t       active_faction;  /* 0=Player, 1=Enemy, 2=Ally */
    bool          has_active_ref;  /* True once a group has been selected in the current round */
    Fe5eInitEntry last_active_ref; /* Reference entry for mid-round BG3 Slot Rule comparison */
    uint32_t      count;
    Fe5eInitEntry entries[FE5E_MAX_INIT_UNITS];
} Fe5eInitQueue;

void fe5e_init_reset(Fe5eInitQueue *q, uint8_t die_sides);

/*
 * Synchronize the initiative queue with the currently combat-active map units.
 * Prunes dead/stowed units, updates factions/DEX, rolls initiative for newly spawned
 * or newly aggroed units (applying the 5e/BG3 mid-round Slot Rule for Enemy/Ally
 * arrivals and Player Fairness for Player reinforcements), and keeps the queue sorted.
 * Returns the number of newly joined units (optionally copied into out_joined).
 */
uint32_t fe5e_init_sync_units_ex(
    Fe5eInitQueue *q,
    Fe5eRng *rng,
    const Fe5eInitUnitInput *live_units,
    uint32_t live_count,
    Fe5eInitEntry *out_joined,
    uint32_t max_out_joined
);

void fe5e_init_sync_units(
    Fe5eInitQueue *q,
    Fe5eRng *rng,
    const Fe5eInitUnitInput *live_units,
    uint32_t live_count
);

/* Mark the currently active unit(s) as having finished their turn this round. */
void fe5e_init_finish_active_group(Fe5eInitQueue *q);

/*
 * Select the next un-acted unit (and any consecutive same-faction allies if linked_turns=true).
 * If all units have acted, increments round, resets acted flags, sets *out_new_round=true,
 * and selects the first group of the new round.
 * Returns number of active units selected (0 if queue is empty).
 */
uint32_t fe5e_init_select_next_group(
    Fe5eInitQueue *q,
    bool linked_turns,
    bool *out_new_round
);

/* Lookup a unit's entry in the queue (NULL if not present). */
const Fe5eInitEntry *fe5e_init_find(const Fe5eInitQueue *q, uint32_t unit_ptr);

/* Return the first unit_ptr in the active group (0 if none). */
uint32_t fe5e_init_active_lead_unit(const Fe5eInitQueue *q);

/* Check if a unit_ptr is currently in the active group. */
bool fe5e_init_is_unit_active(const Fe5eInitQueue *q, uint32_t unit_ptr);

/* Per-chapter Round-1 opening priority lookup (e.g. Ch 5 Ricken & Maribelle act first on Round 1 only). */
uint8_t fe5e_init_chapter_round1_priority(const char *chapter_cid, const char *person_pid);

/* Returns true if the given chapter has any Round-1 opening priority rules configured. */
bool fe5e_init_chapter_has_round1_priority(const char *chapter_cid);

/*
 * Returns true when dormant AI_AC_AttackRange / BandRange proximity probing should be deferred
 * so Round-1 opening-priority units (e.g. Ch 5 Ricken at (15,10) inside Right Corner Wyvern's
 * 8-tile Band 0xE9 range) do not prematurely wake dormant corner Wyverns & Boss before the
 * player has had their opening turn to move them to safety.
 * - advancing_active_group=false: mid-turn / pre-init check (defers while any Round-1 prio unit is un-acted)
 * - advancing_active_group=true : end-of-turn advance (runs probe once the last Round-1 prio unit finishes)
 */
bool fe5e_init_should_defer_aggro_probe(
    const Fe5eInitQueue *q,
    const char *chapter_cid,
    bool advancing_active_group
);

/* Recompute 1..N upcoming display_rank badges for every entry. */
void fe5e_init_recompute_ranks(Fe5eInitQueue *q);

#endif /* FE5E_INITIATIVE_H */
