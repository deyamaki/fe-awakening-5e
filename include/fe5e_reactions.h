#ifndef FE5E_REACTIONS_H
#define FE5E_REACTIONS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FE5E_MAX_REACTION_UNITS  128
#define FE5E_MAX_OA_TRIGGERS     16
#define FE5E_MAX_PATH_WAYPOINTS  192 /* Must be >= FE5E_MAX_TRAIL_PTS (160) so long Dash trails never truncate! */
#define FE5E_MAX_GRID_MOVE_BYTES 64  /* Awakening's legacy MapMove/MapMind step-byte buffer bound */

/* Continuous world-space melee reach radii (1.0 world unit = 1 tile = 1.5 m):
 *   1.50f matches FE5E_MELEE_INTERACT_REACH (2.25 m) identically so there is zero edge gap
 *   between melee attack range, Opportunity Attack rings, and Threatened DIS! */
#define FE5E_REACH_MELEE_STD   1.50f
#define FE5E_REACH_MELEE_LONG  2.15f

typedef struct Fe5eVec2 {
    float x;
    float z;
} Fe5eVec2;

typedef struct Fe5eReactorCandidate {
    uint32_t unit_ptr;
    uint8_t  faction;          /* 0=Player, 1=Enemy, 2=Ally */
    float    wx;               /* Continuous world X */
    float    wz;               /* Continuous world Z */
    float    reach_radius;     /* 0.0f if ranged/unarmed, 1.45f standard melee, 2.15f reach */
    bool     has_reaction;     /* reactions_left > 0 */
    bool     is_combat_active; /* in Initiative or Player faction */
} Fe5eReactorCandidate;

typedef struct Fe5eOaTrigger {
    uint32_t reactor_ptr;
    float    exit_x;           /* Exact continuous world X where mover exited reach */
    float    exit_z;           /* Exact continuous world Z where mover exited reach */
    float    path_t;           /* Chronological parameter along polyline [0 .. num_segs] */
    int      exit_seg_idx;     /* Segment index i (from waypoints[i] -> waypoints[i+1]) */
} Fe5eOaTrigger;

typedef struct Fe5eThreatZone {
    uint32_t unit_ptr;
    float    wx;
    float    wy;
    float    wz;
    float    radius;
    bool     provoked_by_path; /* True if currently hovered move path exits this enemy's reach */
} Fe5eThreatZone;

typedef struct Fe5eReactionUnitState {
    uint32_t unit_ptr;
    uint8_t  reactions_left;   /* 1 per round (BG3 / 5e) */
} Fe5eReactionUnitState;

typedef struct Fe5eReactionTable {
    Fe5eReactionUnitState entries[FE5E_MAX_REACTION_UNITS];
    uint32_t              count;
} Fe5eReactionTable;

/* Pure-C state machine for sequential native Overworld Map-Battle Opportunity Attacks */
typedef struct Fe5eOaBattleSeq {
    bool          active;           /* Currently resolving 1+ OA MapBattles before mover's action */
    bool          in_oa_battle;     /* True while an OA MapBattle proc is live */
    uint32_t      mover_ptr;        /* Moving unit that provoked the OAs */
    uint32_t      proc_ptr;         /* MapSeqMind* proc owning this dispatch */
    uint8_t       saved_mind[64];   /* Full 64-byte snapshot of mover's original MapMind */
    float         dest_wx;          /* Mover's real continuous destination X */
    float         dest_wy;          /* Mover's real continuous destination Y */
    float         dest_wz;          /* Mover's real continuous destination Z */
    int8_t        dest_tx;          /* Mover's logical destination tile X (Unit+0x90) */
    int8_t        dest_tz;          /* Mover's logical destination tile Z (Unit+0x91) */
    uint32_t      saved_partner_ptr;/* Paired-Up backline partner of mover (if flags & 2 at OA start) */
    bool          has_fm_trail;     /* Captured Free Movement trail presence */
    float         fm_spent;         /* Captured exact continuous move cost */
    Fe5eVec2      fm_last_dir;      /* Final trail direction vector for unit facing */
    bool          has_fm_last_dir;
    uint32_t      cur_reactor;      /* Reactor executing the current OA MapBattle */
    uint8_t       cur_hp_before;    /* Mover HP right before current OA battle */
    Fe5eOaTrigger trigs[FE5E_MAX_OA_TRIGGERS];
    int           num_trigs;
    int           next_trig;
} Fe5eOaBattleSeq;

void fe5e_oa_seq_reset(Fe5eOaBattleSeq *seq);
bool fe5e_oa_seq_start(
    Fe5eOaBattleSeq *seq,
    uint32_t mover_ptr,
    uint32_t proc_ptr,
    const Fe5eOaTrigger *trigs,
    int num_trigs
);
bool fe5e_oa_seq_next_trigger(
    Fe5eOaBattleSeq *seq,
    uint8_t mover_cur_hp,
    Fe5eOaTrigger *out_trig
);

/* Reaction resource economy (1 Reaction per Round, refreshes on unit's own turn / new round) */
void fe5e_reactions_reset_all(Fe5eReactionTable *tbl);
void fe5e_reactions_refresh_all(Fe5eReactionTable *tbl);
void fe5e_reactions_refresh_unit(Fe5eReactionTable *tbl, uint32_t unit_ptr);
void fe5e_reactions_clear_unit(Fe5eReactionTable *tbl, uint32_t unit_ptr);
bool fe5e_reactions_has(const Fe5eReactionTable *tbl, uint32_t unit_ptr);
bool fe5e_reactions_spend(Fe5eReactionTable *tbl, uint32_t unit_ptr);

/* Weapon melee threat reach (pure 5e/BG3 rule: melee weapons only, no Bows/Tomes/Staves) */
float fe5e_reactions_weapon_reach(uint8_t weapon_type, int min_range, int max_range);

/* Faction hostility helper (Player 0 & Ally 2 are hostile to Enemy 1 and vice versa) */
bool fe5e_reactions_are_hostile(uint8_t fac_a, uint8_t fac_b);

/*
 * Decode Awakening's MapMind directional path bytes (bit 0=-X, 1=+X, 2=+Z, 3=-Z, 0x80=END)
 * into a continuous world-space waypoint polyline [(x+0.5, z+0.5), ...].
 * Replaced directly by free-movement polylines in Pillar 3 with zero API change!
 */
int fe5e_reactions_decode_mind_path(
    int start_x,
    int start_z,
    const uint8_t *dir_bytes,
    int max_bytes,
    Fe5eVec2 *out_pts,
    int max_pts
);

/*
 * Pure continuous world-space Opportunity Attack detector:
 * Scans a continuous movement polyline waypoints[0..num_waypoints-1] against all
 * reactor candidates and returns every hostile whose melee reach circle was exited
 * (ordered chronologically by path_t). Returns 0 immediately if mover_disengaged is true.
 */
int fe5e_reactions_find_oa_triggers(
    const Fe5eVec2 *waypoints,
    int num_waypoints,
    uint8_t mover_faction,
    bool mover_disengaged,
    const Fe5eReactorCandidate *candidates,
    int num_candidates,
    Fe5eOaTrigger *out_triggers,
    int max_triggers
);

/*
 * Pure BG3 / 5e PHB Threatened check (continuous world-space):
 * Returns true if any active hostile with melee reach (reach_radius > 0) threatens
 * the unit at (unit_wx, unit_wz). Does NOT require an unused Reaction.
 */
bool fe5e_reactions_is_unit_threatened(
    float unit_wx,
    float unit_wz,
    uint8_t unit_faction,
    const Fe5eReactorCandidate *candidates,
    int num_candidates
);

/*
 * Pure BG3 / 5e PHB ranged-attack check:
 * Returns true for Bows (3), Tomes (4, spell attack rolls), or thrown weapons attacking beyond melee reach.
 */
bool fe5e_reactions_is_ranged_attack(
    uint8_t weapon_type,
    float atk_wx,
    float atk_wz,
    float def_wx,
    float def_wz
);

#ifdef __cplusplus
}
#endif

#endif /* FE5E_REACTIONS_H */
