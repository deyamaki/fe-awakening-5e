#ifndef FE5E_AI_FREE_MOVE_H
#define FE5E_AI_FREE_MOVE_H

#include "fe5e_free_move.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Fire Emblem: Awakening 5e — Pillar 3 Slice 3.3: Continuous Euclidean AI Engine
 *
 * Pure-C continuous navigation (sub-cell weighted Dijkstra + any-angle string-
 * pulling), exact Euclidean weapon-range vantage selection, BG3 Threatened &
 * Opportunity Attack awareness, and continuous pursuit / Dash pathing.
 *
 * Zero dependency on recomp.h or Context* -> 100% unit-testable in `./fe5e test`.
 * ============================================================================ */

#define FE5E_AI_MAX_WEAPONS   5
#define FE5E_AI_MAX_TARGETS   64
#define FE5E_AI_RANGE_EPS     0.03f /* Keeps planned attack distance strictly inside fe5e_euclidean_to_fe_range() */

/* Optional ground-layer elevation query callback (for BG3 High/Low Ground +2/-2 vantage search). */
typedef float (*Fe5eHeightQueryFn)(void *user_ctx, float wx, float wz);

/* BG3-style Tactical AI Personalities (auto-classified from class & loadout) */
typedef enum Fe5eAiPersonality {
    FE5E_AI_PERS_BALANCED   = 0, /* Legacy/neutral baseline when personalities disabled */
    FE5E_AI_PERS_VANGUARD   = 1, /* Fighter/Merc/Cav/Hero/Paladin: stands & fights, pins ranged units */
    FE5E_AI_PERS_BULWARK    = 2, /* Knight/General/Great Knight: frontline anchor, loves cover, never flees */
    FE5E_AI_PERS_MARKSMAN   = 3, /* Archer/Sniper/Bow Knight: hunts High Ground, Disengages & kites out of melee */
    FE5E_AI_PERS_ARCANIST   = 4, /* Mage/Dark Mage/Sage/Sorcerer: High Ground, Save Spells vs Armor, Disengages & kites */
    FE5E_AI_PERS_SKIRMISHER = 5, /* Myrmidon/Thief/Assassin/Fliers: OA-smart flanker, dives squishies, hit-and-run */
    FE5E_AI_PERS_SUPPORT    = 6  /* Cleric/Priest/Troubadour/Dancer: extreme safety, Disengages & stays behind allies */
} Fe5eAiPersonality;

typedef struct Fe5eAiPersonalityWeights {
    float threatened_penalty;  /* Penalty for firing a ranged attack while Threatened (DIS) */
    float oa_penalty;          /* Penalty per provoked Opportunity Attack along movement path */
    float high_ground_bonus;   /* Bonus for firing a ranged attack from High Ground (+2) */
    float low_ground_penalty;  /* Penalty for firing a ranged attack from Low Ground (-2) */
    float standoff_bonus;      /* Preference for clean non-adjacent ranged stand-off */
    float pin_ranged_bonus;    /* Bonus for ending in melee reach of a hostile Archer/Mage/Healer */
    float terrain_cover_bonus; /* Bonus for ending on defensive/difficult terrain (Forest/Fort/Mountain) */
    float armor_breaker_bonus; /* Bonus for using a Save Spell against an armored target (AC >= 14) */
    float squishy_target_bonus;/* Bonus for targeting ranged/caster/healer backliners */
    float low_ac_bias;         /* Bonus per point of AC below 14 */
    float wounded_bonus;       /* Bonus for focusing already-wounded targets (HP <= 50%) */
    float move_cost_penalty;   /* Tie-breaker per world unit moved */
    float disengage_urgency;   /* 0.0=never Disengage, 0.55=low-HP emergency, 0.90..1.15=proactive escape */
    bool  kite_after_attack;   /* True if unit uses leftover Split Movement to safely reposition after attacking */
} Fe5eAiPersonalityWeights;

const char *fe5e_ai_personality_name(Fe5eAiPersonality p);
Fe5eAiPersonalityWeights fe5e_ai_personality_weights(Fe5eAiPersonality p, bool is_boss);
Fe5eAiPersonality fe5e_ai_classify_personality(
    uint8_t job_idx,
    bool has_bow,
    bool has_tome,
    bool has_melee,
    bool has_staff
);

typedef struct Fe5eAiWeapon {
    int     slot;          /* Inventory slot 0..4 */
    uint8_t weapon_type;   /* 0=Sword, 1=Lance, 2=Axe, 3=Bow, 4=Tome, 5=Stone */
    int     min_range;     /* Discrete FE min range (1, 2, ...) */
    int     max_range;     /* Discrete FE max range (1, 2, 3, 4, ...) */
    bool    is_ranged;     /* True for Bows, Tomes, or thrown 1-2 weapons (Hand Axe / Javelin) */
    bool    is_save_spell; /* True for C-rank+ Saving Throw spells (ignore AC & High Ground) */
    int     power_hint;    /* Fallback offensive rating if per-target weapon_score isn't supplied */
} Fe5eAiWeapon;

typedef struct Fe5eAiTarget {
    uint32_t unit_ptr;
    float    wx;
    float    wz;
    float    wy;                  /* Ground-layer elevation at target's position */
    int      hp;
    int      max_hp;
    int      ac;                  /* Effective 5e AC (0 if unknown) */
    int      oa_avg_dmg;          /* Estimated average melee OA damage from this target (for lethal-OA avoidance) */
    float    melee_threat_radius; /* > 0 if hostile threatens melee OAs / BG3 Threatened */
    bool     has_reaction;        /* True if hostile still has its Reaction this round */
    bool     is_ranged_or_caster; /* True if target uses Bow, Tome, or Staff (prime pin/dive target!) */
    bool     is_downed;           /* True if target is in BG3 Downed state (0 HP proxy) */
    /* Per-weapon expected tactical score (e.g. expected 5e damage + kill bonus) for slots 0..4.
     * Negative values mean this weapon cannot target this unit. */
    float    weapon_score[FE5E_AI_MAX_WEAPONS];
} Fe5eAiTarget;

typedef struct Fe5eAiUnitContext {
    uint32_t               unit_ptr;
    uint8_t                faction;
    Fe5eAiPersonality      personality;
    bool                   is_boss;
    bool                   is_disengaged;             /* True if unit already used Disengage this turn */
    bool                   allow_disengage;           /* True if BG3 AI Disengage is available (actions_left > 0) */
    int                    actions_left;              /* Remaining Main Actions this turn (1 or 2 for Master Class) */
    bool                   kite_only_pass;            /* True on post-attack Split Movement reposition pass */
    int                    downed_ai_mode;            /* 0=Tactical/Fair, 1=Ruthless, 2=Merciful */
    float                  start_wx;
    float                  start_wz;
    float                  mov_budget;                /* Continuous world units (0.0f for immobile bosses) */
    bool                   allow_dash;                /* True if BG3 2x Mov Dash is enabled */
    bool                   allow_move_without_attack; /* False for tethered AttackRange sentries */
    int                    hp;
    int                    max_hp;
    float                  min_x;
    float                  min_z;
    float                  max_x;
    float                  max_z;
    int                    num_weapons;
    Fe5eAiWeapon           weapons[FE5E_AI_MAX_WEAPONS];
    int                    num_targets;
    Fe5eAiTarget           targets[FE5E_AI_MAX_TARGETS];
    int                    num_obstacles;
    const Fe5eMoveObstacle *obstacles;
    Fe5eTerrainCostFn      terrain_fn;
    void                   *terrain_ctx;
    Fe5eHeightQueryFn      height_fn;                 /* Optional ground-layer height sampler for High/Low Ground */
    void                   *height_ctx;
} Fe5eAiUnitContext;

typedef enum Fe5eAiPlanKind {
    FE5E_AI_PLAN_NONE      = 0,
    FE5E_AI_PLAN_ATTACK    = 1,
    FE5E_AI_PLAN_MOVE      = 2,
    FE5E_AI_PLAN_DISENGAGE = 3, /* BG3 Disengage (Action) -> escape melee with 0 OA! */
    FE5E_AI_PLAN_KITE      = 4  /* Post-attack Split Movement reposition (0 OA!) */
} Fe5eAiPlanKind;

typedef struct Fe5eAiPlan {
    Fe5eAiPlanKind kind;
    uint32_t       target_ptr;
    int            weapon_slot;
    bool           used_dash;
    bool           used_disengage;
    bool           used_kite;
    float          dest_wx;
    float          dest_wz;
    float          attack_euclid_dist;
    int            attack_eff_range;
    Fe5eGhostState trail;
} Fe5eAiPlan;

/*
 * Plan an AI unit's turn completely in continuous Euclidean space:
 *   1. Evaluates all live hostiles & equippable weapons using exact Euclidean ranges
 *      (fe5e_fe_range_to_min_euclidean .. fe5e_fe_range_to_max_euclidean).
 *   2. Finds optimal continuous vantage points via sub-cell weighted Dijkstra +
 *      any-angle string-pulling, respecting terrain costs, walls, hostile blocking,
 *      BG3 Threatened Disadvantage, and Opportunity Attack avoidance.
 *   3. If no target is attackable within mov_budget and allow_move_without_attack is
 *      set, plans a smooth continuous pursuit (or 2x BG3 Dash) toward the nearest target.
 */
bool fe5e_ai_plan_continuous_turn(const Fe5eAiUnitContext *u, Fe5eAiPlan *out_plan);

/*
 * Build a smooth any-angle string-pulled continuous trail from (start_wx, start_wz)
 * toward (goal_wx, goal_wz), clamped to mov_budget and clear of walls/units.
 * Used both internally and to smooth special AI missions (Healers, Thieves, Rally, Escape).
 */
bool fe5e_ai_build_continuous_path(
    uint32_t unit_ptr,
    float start_wx,
    float start_wz,
    float goal_wx,
    float goal_wz,
    float mov_budget,
    float stop_distance_from_goal,
    float min_x,
    float min_z,
    float max_x,
    float max_z,
    Fe5eTerrainCostFn terrain_fn,
    void *terrain_ctx,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles,
    Fe5eGhostState *out_trail
);

#ifdef __cplusplus
}
#endif

#endif /* FE5E_AI_FREE_MOVE_H */
