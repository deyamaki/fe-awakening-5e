#ifndef FE5E_FREE_MOVE_H
#define FE5E_FREE_MOVE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Fire Emblem: Awakening 5e — Pillar 3: Continuous Free Movement Engine
 *
 * Pure C geometry, steerable ghost trail, backtrack-rewind, hard-leash budget,
 * wall/enemy collision sliding, and authoritative continuous unit positions.
 * Zero dependency on recomp.h or Context* -> 100% unit-testable in `make test`.
 * ============================================================================ */

/* Scale: 1.0 world unit = 1 legacy FE tile = 1.5 meters (Mov 6 -> 9.0m BG3 standard!) */
#define FE5E_METERS_PER_UNIT        1.5f
#define FE5E_MELEE_INTERACT_REACH   1.50f /* 2.25m continuous Euclidean reach for Melee / Pair Up / Trade / Heal */
#define FE5E_UNIT_BODY_RADIUS       0.36f
#define FE5E_UNIT_MIN_SEP           (FE5E_UNIT_BODY_RADIUS * 2.0f) /* 0.72u center-to-center */
#define FE5E_MAX_FREE_UNITS         128
#define FE5E_MAX_TRAIL_PTS          160
#define FE5E_TRAIL_SAMPLE_DIST      0.14f
#define FE5E_BACKTRACK_SNAP_RADIUS  0.26f

/* Convert continuous Euclidean world distance to discrete FE weapon/staff range tier:
 *   <= 1.50u (2.25m) -> 1 (melee / adjacent: Swords/Lances/Axes, Pair Up, Trade, Talk, Dance, Heal)
 *   >  1.50u         -> ceil(dist - 0.35), clamped >= 2 (<=2.35u -> 2, <=3.35u -> 3, <=4.35u -> 4, ...) */
int fe5e_euclidean_to_fe_range(float dist_units);

/* Inverse continuous Euclidean boundaries matching fe5e_euclidean_to_fe_range() identically:
 *   range 1 -> max 1.50u (2.25m), range 2 -> max 2.35u (3.525m), range 3 -> max 3.35u (5.025m), ...
 * Shared by Player targeting, Continuous AI targeting/positioning, Danger Zones, and Aggro checks! */
static inline float fe5e_fe_range_to_max_euclidean(int fe_range) {
    if (fe_range <= 0) return 0.0f;
    if (fe_range == 1) return FE5E_MELEE_INTERACT_REACH;
    return (float)fe_range + 0.35f;
}

static inline float fe5e_fe_range_to_min_euclidean(int fe_min_range) {
    if (fe_min_range <= 1) return FE5E_UNIT_MIN_SEP;
    return fe5e_fe_range_to_max_euclidean(fe_min_range - 1) + 0.02f;
}

/* Terrain movement cost query callback:
 *   Returns < 0.0f if impassable for this unit's class,
 *   1.0f for normal terrain, >= 2.0f for difficult terrain (Forest/Sand/Mountain/etc.). */
typedef float (*Fe5eTerrainCostFn)(void *user_ctx, int tx, int tz);

typedef struct Fe5eMoveObstacle {
    uint32_t unit_ptr;
    float    wx;
    float    wz;
    bool     is_hostile; /* Hostiles block passage; allies can be passed through but not stopped on */
} Fe5eMoveObstacle;

typedef struct Fe5eTrailPoint {
    float x;
    float z;
    float cum_cost;     /* Cumulative movement budget spent up to this vertex (in world units) */
    float cum_arc;      /* Cumulative Euclidean arc length up to this vertex (in world units) */
    float terrain_mult; /* Terrain cost multiplier at this sample (1.0 normal, 2.0+ difficult) */
} Fe5eTrailPoint;

typedef struct Fe5eGhostState {
    bool           active;
    uint32_t       unit_ptr;
    float          start_x;
    float          start_z;
    float          ghost_x;
    float          ghost_z;
    float          budget_units;        /* Remaining movement pool in world units (1.0u = 1.5m) */
    float          spent_units;         /* Terrain-weighted movement spent along current trail */
    float          facing_deg;          /* Persistent world-space facing (0=S, 90=E, 180=N, 270=W) */
    bool           is_moving;           /* True if stick actively moved the ghost this frame */
    bool           on_difficult_terrain;/* True if ghost currently stands on cost >= 2.0 terrain */
    bool           at_leash_limit;      /* True if hard leash clamped motion this frame */
    bool           overlap_blocked;     /* True if ghost currently overlaps another unit's body disc */
    int            num_pts;
    Fe5eTrailPoint pts[FE5E_MAX_TRAIL_PTS];
} Fe5eGhostState;

typedef struct Fe5eFreePosEntry {
    uint32_t unit_ptr;
    float    wx;
    float    wz;
    int8_t   tile_x;
    int8_t   tile_z;
    bool     has_pending_undo;
    float    prev_wx;
    float    prev_wz;
    int8_t   prev_tx;
    int8_t   prev_tz;
} Fe5eFreePosEntry;

typedef struct Fe5eFreePosTable {
    uint32_t         count;
    Fe5eFreePosEntry entries[FE5E_MAX_FREE_UNITS];
} Fe5eFreePosTable;

/* ---- Unit Conversion Helpers ---- */
static inline float fe5e_units_to_meters(float units) {
    return units * FE5E_METERS_PER_UNIT;
}

static inline float fe5e_meters_to_units(float meters) {
    return meters / FE5E_METERS_PER_UNIT;
}

/* ---- Authoritative Continuous Unit Position Table ---- */
void fe5e_fpos_reset(Fe5eFreePosTable *tbl);
Fe5eFreePosEntry *fe5e_fpos_find(Fe5eFreePosTable *tbl, uint32_t unit_ptr);
const Fe5eFreePosEntry *fe5e_fpos_find_const(const Fe5eFreePosTable *tbl, uint32_t unit_ptr);
void fe5e_fpos_set(Fe5eFreePosTable *tbl, uint32_t unit_ptr, float wx, float wz, int8_t tx, int8_t tz);
void fe5e_fpos_begin_pending_move(
    Fe5eFreePosTable *tbl,
    uint32_t unit_ptr,
    float start_wx,
    float start_wz,
    int8_t start_tx,
    int8_t start_tz,
    float dest_wx,
    float dest_wz,
    int8_t dest_tx,
    int8_t dest_tz
);
void fe5e_fpos_commit_pending(Fe5eFreePosTable *tbl, uint32_t unit_ptr);
bool fe5e_fpos_revert_pending(Fe5eFreePosTable *tbl, uint32_t unit_ptr, float *out_wx, float *out_wz);
void fe5e_fpos_copy(Fe5eFreePosTable *tbl, uint32_t src_unit_ptr, uint32_t dst_unit_ptr);
void fe5e_fpos_remove(Fe5eFreePosTable *tbl, uint32_t unit_ptr);

/* Look up continuous position, automatically resyncing to (live_tx+0.5, live_tz+0.5)
 * if Awakening externally moved the unit's integer tile (spawn/warp/separate/event). */
void fe5e_fpos_sync_or_get(
    Fe5eFreePosTable *tbl,
    uint32_t unit_ptr,
    int8_t live_tx,
    int8_t live_tz,
    float *out_wx,
    float *out_wz
);

/* Translate vanilla Overworld MapBattle dual-partner staging coordinates
 * (computed around integer tile center (lead_tx+0.5, lead_tz+0.5) ± 0.25 by
 * f_00197A3C / f_00198138) to center around the side lead's authoritative
 * continuous world position (lead_wx, lead_wz), clamping to playable bounds
 * and away from impassable/cliff tiles (cost_fn < 0) so supporting units never
 * clip into cliffs during linked-attack animations. */
void fe5e_compute_dual_stage_pos(
    float vanilla_x,
    float vanilla_z,
    int8_t lead_tx,
    int8_t lead_tz,
    float lead_wx,
    float lead_wz,
    float min_x,
    float min_z,
    float max_x,
    float max_z,
    Fe5eTerrainCostFn cost_fn,
    void *cost_ctx,
    float *out_x,
    float *out_z
);

/* ---- Steerable Ghost & Curved Trail Engine ---- */
void fe5e_ghost_reset(Fe5eGhostState *g);

void fe5e_ghost_begin(
    Fe5eGhostState *g,
    uint32_t unit_ptr,
    float start_x,
    float start_z,
    float budget_units,
    float initial_facing_deg
);

/*
 * Advance the steerable ghost by one frame using camera-rotated world-space analog input
 * (world_ix, world_iz) in [-1, +1]. Handles deadzone, smooth speed curve, sub-stepping,
 * wall/enemy collision sliding, Awakening-style trail backtrack-rewind, difficult terrain
 * 2x cost, and hard-leash clamping at remaining budget.
 */
void fe5e_ghost_step(
    Fe5eGhostState *g,
    float world_ix,
    float world_iz,
    float dt_sec,
    float min_x,
    float min_z,
    float max_x,
    float max_z,
    Fe5eTerrainCostFn terrain_fn,
    void *terrain_ctx,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles
);

/* Check whether the ghost's current position is clear of all other living units' body discs. */
bool fe5e_ghost_is_position_clear(
    const Fe5eGhostState *g,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles
);

/* Total Euclidean arc length of the recorded smooth trail (in world units). */
float fe5e_ghost_total_arc_len(const Fe5eGhostState *g);

/* Remaining movement budget in world units (clamped >= 0.0f). */
float fe5e_ghost_remaining_units(const Fe5eGhostState *g);

/* Sample smooth position (out_x, out_z) and unit tangent (out_tx, out_tz) at arc_dist along trail. */
bool fe5e_ghost_sample_at_arc(
    const Fe5eGhostState *g,
    float arc_dist,
    float *out_x,
    float *out_z,
    float *out_tx,
    float *out_tz
);

/* Compute the miter-clamped left-normal (out_nx, out_nz) for ribbon vertex i along trail. */
void fe5e_ghost_ribbon_normal(
    const Fe5eGhostState *g,
    int pt_idx,
    float *out_nx,
    float *out_nz
);

/* ---- Battle Prep Deploy-Slot Bijection Helpers ---- */
typedef struct Fe5ePrepTile {
    int8_t tx;
    int8_t tz;
} Fe5ePrepTile;

/* Find (tx, tz) inside deploy_slots[0..n_deploy_slots-1]; returns index or -1. */
int fe5e_prep_find_deploy_slot(
    const Fe5ePrepTile *deploy_slots,
    int n_deploy_slots,
    int8_t tx,
    int8_t tz
);

/* Maintain Awakening's MapDeploy slot bijection whenever a locked-slot unit
 * (Unit+0x94 & 0x1000, e.g. Chrom) moves from (old_tx, old_tz) to (new_tx, new_tz).
 * If (new_tx, new_tz) matches deploy_slots[k], replaces deploy_slots[k] with
 * (old_tx, old_tz) so Select Units (f_002C44A8) never runs out of free slots and
 * never leaves a newly deployed unit stranded at (-1, -1) (which also corrupts
 * MapInfo+0x51 max_z in f_002F712C!). Returns updated slot index or -1. */
int fe5e_prep_sync_locked_move(
    Fe5ePrepTile *deploy_slots,
    int n_deploy_slots,
    int8_t old_tx,
    int8_t old_tz,
    int8_t new_tx,
    int8_t new_tz
);

/* Repair any conflict where a locked-slot unit (0x1000) currently occupies one of
 * deploy_slots[0..n_deploy_slots-1], swapping it with an unused tile from
 * zone_tiles[0..n_zone_tiles-1] that is disjoint from deploy_slots and locked_tiles.
 * Returns number of repaired slots. */
int fe5e_prep_repair_locked_conflicts(
    Fe5ePrepTile *deploy_slots,
    int n_deploy_slots,
    const Fe5ePrepTile *locked_tiles,
    int n_locked,
    const Fe5ePrepTile *zone_tiles,
    int n_zone_tiles
);

/* ---- Obstacle- & Blocker-Aware Continuous Danger Field (0.50u SDF) ---- */
#define FE5E_DANGER_STEP  0.50f
#define FE5E_DANGER_MAX_W 64
#define FE5E_DANGER_MAX_H 64
#define FE5E_DANGER_MAX_N (FE5E_DANGER_MAX_W * FE5E_DANGER_MAX_H)

typedef struct Fe5eDangerField {
    float origin_x;
    float origin_z;
    float min_x;
    float min_z;
    float max_x;
    float max_z;
    float step;
    int   w;
    int   h;
    float atk_sdf[FE5E_DANGER_MAX_N];  /* <= 0 means an enemy can deal damage at cell center */
    float move_sdf[FE5E_DANGER_MAX_N]; /* <= 0 means an enemy can physically walk/stand here */
} Fe5eDangerField;

typedef struct Fe5eDangerEnemy {
    uint32_t          unit_ptr;
    float             wx;
    float             wz;
    float             mov;       /* Movement budget in world units (0 for immobile bosses/guards) */
    float             min_reach; /* 0.0f if melee-capable, else min Euclidean range (e.g. bow) */
    float             max_reach; /* Max Euclidean attack range (e.g. 1.50 melee, 2.50 2-rng, 3.50 bow) */
    Fe5eTerrainCostFn cost_fn;   /* Enemy's move-type terrain cost callback (NULL = uniform 1.0) */
    void             *cost_ctx;
} Fe5eDangerEnemy;

/* Initialize danger field covering playable map [min_x, max_x] x [min_z, max_z] at 0.50u resolution. */
void fe5e_danger_field_init(
    Fe5eDangerField *f,
    float min_x,
    float min_z,
    float max_x,
    float max_z
);

/*
 * Accumulate one enemy's terrain-, wall-, and unit-blocker-aware movement & attack danger SDF
 * into field `f` (taking min against existing SDF values so multiple enemies merge smoothly).
 * - `obstacles`: all live units on the map (`is_hostile=true` for Player/Ally units that block
 *   this enemy's passage — using the moving shadow's live position for the active ghost! —
 *   and `is_hostile=false` for friendly enemies that can be passed through but not stood on).
 * - `want_move_sdf`: when true, also populates `move_sdf` for isolated movement-reach rendering.
 */
void fe5e_danger_field_add_enemy(
    Fe5eDangerField *f,
    const Fe5eDangerEnemy *enemy,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles,
    bool want_move_sdf
);

/* Bilinearly sample attack / movement SDF at continuous world (wx, wz) (<= 0 means inside zone). */
float fe5e_danger_field_sample_atk(const Fe5eDangerField *f, float wx, float wz);
float fe5e_danger_field_sample_move(const Fe5eDangerField *f, float wx, float wz);

#ifdef __cplusplus
}
#endif

#endif /* FE5E_FREE_MOVE_H */
