#include "fe5e_free_move.h"
#include "fe5e_camera.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ============================================================================
 * Helpers
 * ============================================================================ */

static float clampf_fm(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float dist2d(float ax, float az, float bx, float bz) {
    float dx = bx - ax;
    float dz = bz - az;
    return sqrtf(dx * dx + dz * dz);
}

int fe5e_euclidean_to_fe_range(float dist_units) {
    if (dist_units <= FE5E_MELEE_INTERACT_REACH) return 1;
    int r = (int)ceilf(dist_units - 0.35f);
    if (r < 2) r = 2;
    return r;
}

static float query_terrain_mult(Fe5eTerrainCostFn fn, void *ctx, float wx, float wz) {
    if (!fn) return 1.0f;
    int tx = (int)floorf(wx);
    int tz = (int)floorf(wz);
    float c = fn(ctx, tx, tz);
    if (c < 0.0f) return -1.0f;
    if (c < 0.5f) return 1.0f;
    return c;
}

/* Check if (wx, wz) is passable for the ghost (map bounds, class terrain, and hostile discs). */
static bool is_point_passable(
    float wx,
    float wz,
    float min_x,
    float min_z,
    float max_x,
    float max_z,
    Fe5eTerrainCostFn terrain_fn,
    void *terrain_ctx,
    uint32_t self_ptr,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles,
    float *out_terrain_mult
) {
    const float margin = 0.28f;
    if (wx < min_x + margin || wx > max_x - margin ||
        wz < min_z + margin || wz > max_z - margin) {
        return false;
    }

    /* Check center AND slight body clearance against impassable walls so sprites don't clip into walls */
    float center_cost = query_terrain_mult(terrain_fn, terrain_ctx, wx, wz);
    if (center_cost < 0.0f) return false;

    const float wall_r = 0.24f;
    static const float offs[4][2] = {
        {  1.0f,  0.0f },
        { -1.0f,  0.0f },
        {  0.0f,  1.0f },
        {  0.0f, -1.0f },
    };
    for (int i = 0; i < 4; ++i) {
        if (query_terrain_mult(terrain_fn, terrain_ctx,
                               wx + offs[i][0] * wall_r,
                               wz + offs[i][1] * wall_r) < 0.0f) {
            return false;
        }
    }

    /* Hostiles body-block passage; allies can be walked right through! */
    const float block_sq = FE5E_UNIT_MIN_SEP * FE5E_UNIT_MIN_SEP;
    for (int i = 0; i < num_obstacles; ++i) {
        if (!obstacles[i].is_hostile) continue;
        if (obstacles[i].unit_ptr == self_ptr) continue;
        float dx = wx - obstacles[i].wx;
        float dz = wz - obstacles[i].wz;
        if (dx * dx + dz * dz < block_sq) {
            return false;
        }
    }

    if (out_terrain_mult) *out_terrain_mult = center_cost;
    return true;
}

/* ============================================================================
 * Authoritative Continuous Unit Position Table
 * ============================================================================ */

void fe5e_fpos_reset(Fe5eFreePosTable *tbl) {
    if (!tbl) return;
    memset(tbl, 0, sizeof(*tbl));
}

Fe5eFreePosEntry *fe5e_fpos_find(Fe5eFreePosTable *tbl, uint32_t unit_ptr) {
    if (!tbl || unit_ptr == 0u) return NULL;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        if (tbl->entries[i].unit_ptr == unit_ptr) return &tbl->entries[i];
    }
    return NULL;
}

const Fe5eFreePosEntry *fe5e_fpos_find_const(const Fe5eFreePosTable *tbl, uint32_t unit_ptr) {
    if (!tbl || unit_ptr == 0u) return NULL;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        if (tbl->entries[i].unit_ptr == unit_ptr) return &tbl->entries[i];
    }
    return NULL;
}

void fe5e_fpos_set(Fe5eFreePosTable *tbl, uint32_t unit_ptr, float wx, float wz, int8_t tx, int8_t tz) {
    if (!tbl || unit_ptr == 0u) return;
    Fe5eFreePosEntry *e = fe5e_fpos_find(tbl, unit_ptr);
    if (!e) {
        if (tbl->count >= FE5E_MAX_FREE_UNITS) return;
        e = &tbl->entries[tbl->count++];
        memset(e, 0, sizeof(*e));
        e->unit_ptr = unit_ptr;
    }
    e->wx = wx;
    e->wz = wz;
    e->tile_x = tx;
    e->tile_z = tz;
}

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
) {
    if (!tbl || unit_ptr == 0u) return;
    fe5e_fpos_set(tbl, unit_ptr, dest_wx, dest_wz, dest_tx, dest_tz);
    Fe5eFreePosEntry *e = fe5e_fpos_find(tbl, unit_ptr);
    if (!e) return;
    e->has_pending_undo = true;
    e->prev_wx = start_wx;
    e->prev_wz = start_wz;
    e->prev_tx = start_tx;
    e->prev_tz = start_tz;
}

void fe5e_fpos_commit_pending(Fe5eFreePosTable *tbl, uint32_t unit_ptr) {
    Fe5eFreePosEntry *e = fe5e_fpos_find(tbl, unit_ptr);
    if (e) e->has_pending_undo = false;
}

bool fe5e_fpos_revert_pending(Fe5eFreePosTable *tbl, uint32_t unit_ptr, float *out_wx, float *out_wz) {
    Fe5eFreePosEntry *e = fe5e_fpos_find(tbl, unit_ptr);
    if (!e || !e->has_pending_undo) return false;
    e->wx = e->prev_wx;
    e->wz = e->prev_wz;
    e->tile_x = e->prev_tx;
    e->tile_z = e->prev_tz;
    e->has_pending_undo = false;
    if (out_wx) *out_wx = e->wx;
    if (out_wz) *out_wz = e->wz;
    return true;
}

void fe5e_fpos_copy(Fe5eFreePosTable *tbl, uint32_t src_unit_ptr, uint32_t dst_unit_ptr) {
    if (!tbl || src_unit_ptr == 0u || dst_unit_ptr == 0u || src_unit_ptr == dst_unit_ptr) return;
    const Fe5eFreePosEntry *src = fe5e_fpos_find_const(tbl, src_unit_ptr);
    if (!src) return;
    Fe5eFreePosEntry copy = *src;
    copy.unit_ptr = dst_unit_ptr;
    Fe5eFreePosEntry *dst = fe5e_fpos_find(tbl, dst_unit_ptr);
    if (!dst) {
        if (tbl->count >= FE5E_MAX_FREE_UNITS) return;
        dst = &tbl->entries[tbl->count++];
    }
    *dst = copy;
}

void fe5e_fpos_remove(Fe5eFreePosTable *tbl, uint32_t unit_ptr) {
    if (!tbl || unit_ptr == 0u) return;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        if (tbl->entries[i].unit_ptr == unit_ptr) {
            tbl->entries[i] = tbl->entries[tbl->count - 1u];
            tbl->count--;
            return;
        }
    }
}

void fe5e_fpos_sync_or_get(
    Fe5eFreePosTable *tbl,
    uint32_t unit_ptr,
    int8_t live_tx,
    int8_t live_tz,
    float *out_wx,
    float *out_wz
) {
    Fe5eFreePosEntry *e = fe5e_fpos_find(tbl, unit_ptr);
    if (e) {
        if (e->tile_x == live_tx && e->tile_z == live_tz) {
            if (out_wx) *out_wx = e->wx;
            if (out_wz) *out_wz = e->wz;
            return;
        }
        /* CRITICAL: Between OnConfirmTile (fe5e_fpos_begin_pending_move) and ProcMoveCommon
         * spawning (f_0026DC88), Unit+0x90/0x91 still holds (prev_tx, prev_tz) for 1 frame!
         * Return the start coordinates WITHOUT wiping the pending continuous destination! */
        if (e->has_pending_undo && e->prev_tx == live_tx && e->prev_tz == live_tz) {
            if (out_wx) *out_wx = e->prev_wx;
            if (out_wz) *out_wz = e->prev_wz;
            return;
        }
    }
    /* First time seen, or Awakening moved the integer tile externally -> sync to tile center */
    float cx = (float)live_tx + 0.5f;
    float cz = (float)live_tz + 0.5f;
    fe5e_fpos_set(tbl, unit_ptr, cx, cz, live_tx, live_tz);
    if (out_wx) *out_wx = cx;
    if (out_wz) *out_wz = cz;
}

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
) {
    float dx = vanilla_x - ((float)lead_tx + 0.5f);
    float dz = vanilla_z - ((float)lead_tz + 0.5f);
    float sx = lead_wx + dx;
    float sz = lead_wz + dz;

    if (max_x > min_x) {
        if (sx < min_x) sx = min_x;
        if (sx > max_x) sx = max_x;
    }
    if (max_z > min_z) {
        if (sz < min_z) sz = min_z;
        if (sz > max_z) sz = max_z;
    }

    if (cost_fn) {
        int lead_cx = (int)floorf(lead_wx);
        int lead_cz = (int)floorf(lead_wz);
        int tx = (int)floorf(sx);
        int tz = (int)floorf(sz);

        /* Only clamp away from impassable/cliff tiles when the lead's own cell is
         * walkable for this unit (preserves ±0.25 separation if a foot ally supports
         * an adjacent flier hovering over a cliff/water tile). */
        if (cost_fn(cost_ctx, tx, tz) < 0.0f && cost_fn(cost_ctx, lead_cx, lead_cz) >= 0.0f) {
            const float margin = 0.12f;
            if (tx < lead_cx && cost_fn(cost_ctx, tx, lead_cz) < 0.0f) {
                float safe_x = (float)lead_cx + margin;
                sx = (lead_wx < safe_x) ? lead_wx : safe_x;
            } else if (tx > lead_cx && cost_fn(cost_ctx, tx, lead_cz) < 0.0f) {
                float safe_x = (float)(lead_cx + 1) - margin;
                sx = (lead_wx > safe_x) ? lead_wx : safe_x;
            }

            if (tz < lead_cz && cost_fn(cost_ctx, lead_cx, tz) < 0.0f) {
                float safe_z = (float)lead_cz + margin;
                sz = (lead_wz < safe_z) ? lead_wz : safe_z;
            } else if (tz > lead_cz && cost_fn(cost_ctx, lead_cx, tz) < 0.0f) {
                float safe_z = (float)(lead_cz + 1) - margin;
                sz = (lead_wz > safe_z) ? lead_wz : safe_z;
            }

            /* Diagonal corner cliff guard: step back toward (lead_wx, lead_wz) if still impassable */
            if (cost_fn(cost_ctx, (int)floorf(sx), (int)floorf(sz)) < 0.0f) {
                static const float k_fracs[3] = { 0.5f, 0.25f, 0.0f };
                float cand_x = sx;
                float cand_z = sz;
                for (int i = 0; i < 3; ++i) {
                    float f = k_fracs[i];
                    float px = lead_wx + (cand_x - lead_wx) * f;
                    float pz = lead_wz + (cand_z - lead_wz) * f;
                    if (cost_fn(cost_ctx, (int)floorf(px), (int)floorf(pz)) >= 0.0f) {
                        sx = px;
                        sz = pz;
                        break;
                    }
                }
            }

            if (max_x > min_x) {
                if (sx < min_x) sx = min_x;
                if (sx > max_x) sx = max_x;
            }
            if (max_z > min_z) {
                if (sz < min_z) sz = min_z;
                if (sz > max_z) sz = max_z;
            }
        }
    }

    if (out_x) *out_x = sx;
    if (out_z) *out_z = sz;
}

/* ============================================================================
 * Steerable Ghost & Curved Trail Engine
 * ============================================================================ */

void fe5e_ghost_reset(Fe5eGhostState *g) {
    if (!g) return;
    memset(g, 0, sizeof(*g));
}

void fe5e_ghost_begin(
    Fe5eGhostState *g,
    uint32_t unit_ptr,
    float start_x,
    float start_z,
    float budget_units,
    float initial_facing_deg
) {
    if (!g) return;
    memset(g, 0, sizeof(*g));
    g->active       = true;
    g->unit_ptr     = unit_ptr;
    g->start_x      = start_x;
    g->start_z      = start_z;
    g->ghost_x      = start_x;
    g->ghost_z      = start_z;
    g->budget_units = (budget_units > 0.0f) ? budget_units : 0.0f;
    g->spent_units  = 0.0f;
    g->facing_deg   = fe5e_cam_wrap_deg(initial_facing_deg);
    g->num_pts      = 1;
    g->pts[0].x            = start_x;
    g->pts[0].z            = start_z;
    g->pts[0].cum_cost     = 0.0f;
    g->pts[0].cum_arc      = 0.0f;
    g->pts[0].terrain_mult = 1.0f;
}

bool fe5e_ghost_is_position_clear(
    const Fe5eGhostState *g,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles
) {
    if (!g || !g->active) return false;
    const float sep_sq = FE5E_UNIT_MIN_SEP * FE5E_UNIT_MIN_SEP;
    for (int i = 0; i < num_obstacles; ++i) {
        if (obstacles[i].unit_ptr == g->unit_ptr) continue;
        float dx = g->ghost_x - obstacles[i].wx;
        float dz = g->ghost_z - obstacles[i].wz;
        if (dx * dx + dz * dz < sep_sq) {
            return false;
        }
    }
    return true;
}

/*
 * Awakening-style Trail Backtrack-Rewind:
 *   1. If the player steers back toward the start point (within snap radius), rewind to 0!
 *   2. If the candidate point (nx, nz) approaches an earlier trail vertex pts[k] (k < num_pts - 1)
 *      closer than FE5E_BACKTRACK_SNAP_RADIUS AND strictly closer than the current tip was to pts[k],
 *      rewind/trim the trail cleanly to pts[k] + (nx, nz) and refund the undone movement cost!
 */
static bool try_backtrack_rewind(Fe5eGhostState *g, float nx, float nz, float terrain_mult) {
    if (g->num_pts < 2) return false;

    /* Check if stepping back onto the origin anchor (only when moving CLOSER to origin after leaving it!) */
    float d_orig = dist2d(nx, nz, g->start_x, g->start_z);
    float d_orig_old = dist2d(g->ghost_x, g->ghost_z, g->start_x, g->start_z);
    if (g->spent_units > 0.45f && d_orig < 0.22f && d_orig < d_orig_old) {
        g->num_pts = 1;
        g->ghost_x = g->start_x;
        g->ghost_z = g->start_z;
        g->spent_units = 0.0f;
        return true;
    }

    /* Check backtrack along the immediately preceding segment (reversing direction!) */
    int last = g->num_pts - 1;
    if (last >= 1) {
        float px = g->pts[last - 1].x;
        float pz = g->pts[last - 1].z;
        float seg_vx = g->ghost_x - px;
        float seg_vz = g->ghost_z - pz;
        float seg_len = sqrtf(seg_vx * seg_vx + seg_vz * seg_vz);
        float mv_vx = nx - g->ghost_x;
        float mv_vz = nz - g->ghost_z;
        float mv_len = sqrtf(mv_vx * mv_vx + mv_vz * mv_vz);
        if (seg_len > 1e-4f && mv_len > 1e-4f) {
            float cos_angle = (seg_vx * mv_vx + seg_vz * mv_vz) / (seg_len * mv_len);
            if (cos_angle < -0.68f) {
                /* Player is reversing straight back along the last segment -> shrink cleanly! */
                float new_dist_from_prev = dist2d(nx, nz, px, pz);
                if (new_dist_from_prev <= 0.05f || mv_len >= seg_len) {
                    /* Rewound all the way past pts[last - 1] */
                    g->num_pts = last;
                    g->ghost_x = g->pts[g->num_pts - 1].x;
                    g->ghost_z = g->pts[g->num_pts - 1].z;
                    g->spent_units = g->pts[g->num_pts - 1].cum_cost;
                    return true;
                } else {
                    /* Project smoothly back along the previous segment */
                    float t = clampf_fm((seg_len - mv_len) / seg_len, 0.0f, 1.0f);
                    float rx = px + seg_vx * t;
                    float rz = pz + seg_vz * t;
                    float rem_seg = dist2d(rx, rz, px, pz);
                    float mult = g->pts[last].terrain_mult;
                    if (mult < 0.5f) mult = terrain_mult;
                    g->pts[last].x        = rx;
                    g->pts[last].z        = rz;
                    g->pts[last].cum_arc  = g->pts[last - 1].cum_arc + rem_seg;
                    g->pts[last].cum_cost = g->pts[last - 1].cum_cost + rem_seg * mult;
                    g->ghost_x            = rx;
                    g->ghost_z            = rz;
                    g->spent_units        = g->pts[last].cum_cost;
                    return true;
                }
            }
        }
    }

    /* Loop-crossing trim: if ghost crosses back near any older vertex pts[k] (at least 3 steps back) */
    int best_k = -1;
    float best_d = FE5E_BACKTRACK_SNAP_RADIUS;
    for (int k = 0; k <= g->num_pts - 4; ++k) {
        float d_new = dist2d(nx, nz, g->pts[k].x, g->pts[k].z);
        float d_old = dist2d(g->ghost_x, g->ghost_z, g->pts[k].x, g->pts[k].z);
        if (d_new < best_d && d_new < d_old) {
            best_d = d_new;
            best_k = k;
        }
    }
    if (best_k >= 0) {
        g->num_pts = best_k + 1;
        g->ghost_x = g->pts[best_k].x;
        g->ghost_z = g->pts[best_k].z;
        g->spent_units = g->pts[best_k].cum_cost;
        return true;
    }

    return false;
}

static void append_trail_step(Fe5eGhostState *g, float nx, float nz, float step_len, float terrain_mult) {
    float step_cost = step_len * terrain_mult;
    g->ghost_x = nx;
    g->ghost_z = nz;
    g->spent_units += step_cost;

    if (g->num_pts <= 0) {
        g->num_pts = 1;
        g->pts[0].x = g->start_x;
        g->pts[0].z = g->start_z;
        g->pts[0].cum_cost = 0.0f;
        g->pts[0].cum_arc = 0.0f;
        g->pts[0].terrain_mult = 1.0f;
    }

    if (g->num_pts == 1) {
        g->pts[1].x = nx;
        g->pts[1].z = nz;
        g->pts[1].cum_arc = dist2d(g->pts[0].x, g->pts[0].z, nx, nz);
        g->pts[1].cum_cost = g->spent_units;
        g->pts[1].terrain_mult = terrain_mult;
        g->num_pts = 2;
        return;
    }

    int last = g->num_pts - 1;
    int prev = last - 1;
    float seg_len = dist2d(g->pts[prev].x, g->pts[prev].z, nx, nz);

    /* Commit a new trail knot once we've moved >= FE5E_TRAIL_SAMPLE_DIST from the previous knot */
    if (seg_len >= FE5E_TRAIL_SAMPLE_DIST && g->num_pts < FE5E_MAX_TRAIL_PTS) {
        g->pts[g->num_pts].x = nx;
        g->pts[g->num_pts].z = nz;
        g->pts[g->num_pts].cum_arc = g->pts[last].cum_arc + step_len;
        g->pts[g->num_pts].cum_cost = g->spent_units;
        g->pts[g->num_pts].terrain_mult = terrain_mult;
        g->num_pts++;
    } else {
        /* Extend live tip vertex smoothly */
        g->pts[last].x = nx;
        g->pts[last].z = nz;
        g->pts[last].cum_arc = g->pts[prev].cum_arc + seg_len;
        g->pts[last].cum_cost = g->spent_units;
        g->pts[last].terrain_mult = terrain_mult;
    }
}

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
) {
    if (!g || !g->active) return;

    dt_sec = clampf_fm(dt_sec, 1.0f / 240.0f, 1.0f / 15.0f);
    g->is_moving      = false;
    g->at_leash_limit = false;

    float mag = sqrtf(world_ix * world_ix + world_iz * world_iz);
    const float deadzone = 0.14f;
    if (mag <= deadzone) {
        g->overlap_blocked = !fe5e_ghost_is_position_clear(g, obstacles, num_obstacles);
        float cur_t = query_terrain_mult(terrain_fn, terrain_ctx, g->ghost_x, g->ghost_z);
        g->on_difficult_terrain = (cur_t >= 1.99f);
        return;
    }

    /* Smooth quadratic-linear stick response for fine precision + snappy full-tilt speed */
    float norm = clampf_fm((mag - deadzone) / (1.0f - deadzone), 0.0f, 1.0f);
    float shaped = norm * (0.42f + 0.58f * norm);
    float dir_x = world_ix / mag;
    float dir_z = world_iz / mag;

    /* Always turn the ghost sprite toward stick intent so steering feels alive immediately! */
    g->facing_deg = fe5e_cam_vel_to_world_deg(dir_x, dir_z);

    /* Responsive BG3/FE ghost speed: 6.2 world units/sec (~9.3 m/s) at full tilt */
    const float base_speed_ups = 6.2f;
    float total_move = shaped * base_speed_ups * dt_sec;

    /* Substep in <= 0.06u slices so collision & backtrack-rewind stay rock-solid */
    const float max_substep = 0.06f;
    int substeps = (int)ceilf(total_move / max_substep);
    if (substeps < 1) substeps = 1;
    if (substeps > 12) substeps = 12;
    float sub_len = total_move / (float)substeps;

    for (int s = 0; s < substeps; ++s) {
        float cand_x = g->ghost_x + dir_x * sub_len;
        float cand_z = g->ghost_z + dir_z * sub_len;
        float t_mult = 1.0f;

        bool passable = is_point_passable(
            cand_x, cand_z, min_x, min_z, max_x, max_z,
            terrain_fn, terrain_ctx, g->unit_ptr, obstacles, num_obstacles, &t_mult
        );

        /* Smooth wall & enemy sliding if direct diagonal is blocked */
        if (!passable) {
            float sx_x = g->ghost_x + dir_x * sub_len;
            float sx_z = g->ghost_z;
            float sz_x = g->ghost_x;
            float sz_z = g->ghost_z + dir_z * sub_len;
            float tx_mult = 1.0f, tz_mult = 1.0f;
            bool ok_x = (fabsf(dir_x) > 0.05f) && is_point_passable(
                sx_x, sx_z, min_x, min_z, max_x, max_z,
                terrain_fn, terrain_ctx, g->unit_ptr, obstacles, num_obstacles, &tx_mult
            );
            bool ok_z = (fabsf(dir_z) > 0.05f) && is_point_passable(
                sz_x, sz_z, min_x, min_z, max_x, max_z,
                terrain_fn, terrain_ctx, g->unit_ptr, obstacles, num_obstacles, &tz_mult
            );

            if (ok_x && (!ok_z || fabsf(dir_x) >= fabsf(dir_z))) {
                cand_x = sx_x; cand_z = sx_z; t_mult = tx_mult; passable = true;
            } else if (ok_z) {
                cand_x = sz_x; cand_z = sz_z; t_mult = tz_mult; passable = true;
            }
        }

        if (!passable) break;

        /* 1. Try Awakening-style backtrack-rewind first (works even at 0.0m hard leash!) */
        if (try_backtrack_rewind(g, cand_x, cand_z, t_mult)) {
            g->is_moving = true;
            continue;
        }

        /* 2. Hard leash budget enforcement */
        float rem_budget = g->budget_units - g->spent_units;
        if (rem_budget <= 1e-4f) {
            g->at_leash_limit = true;
            break;
        }

        float actual_len = dist2d(g->ghost_x, g->ghost_z, cand_x, cand_z);
        if (actual_len < 1e-5f) break;

        float step_cost = actual_len * t_mult;
        if (step_cost > rem_budget) {
            float scale = rem_budget / step_cost;
            cand_x = g->ghost_x + (cand_x - g->ghost_x) * scale;
            cand_z = g->ghost_z + (cand_z - g->ghost_z) * scale;
            actual_len *= scale;
            g->at_leash_limit = true;
            if (actual_len < 1e-5f) break;
        }

        /* Update facing from actual slid movement vector so sprite matches motion along walls */
        float mv_x = cand_x - g->ghost_x;
        float mv_z = cand_z - g->ghost_z;
        if (mv_x * mv_x + mv_z * mv_z > 1e-7f) {
            g->facing_deg = fe5e_cam_vel_to_world_deg(mv_x, mv_z);
        }

        append_trail_step(g, cand_x, cand_z, actual_len, t_mult);
        g->is_moving = true;

        if (g->at_leash_limit) break;
    }

    float cur_t = query_terrain_mult(terrain_fn, terrain_ctx, g->ghost_x, g->ghost_z);
    g->on_difficult_terrain = (cur_t >= 1.99f);
    g->overlap_blocked = !fe5e_ghost_is_position_clear(g, obstacles, num_obstacles);
}

float fe5e_ghost_total_arc_len(const Fe5eGhostState *g) {
    if (!g || g->num_pts < 2) return 0.0f;
    return g->pts[g->num_pts - 1].cum_arc;
}

float fe5e_ghost_remaining_units(const Fe5eGhostState *g) {
    if (!g) return 0.0f;
    float r = g->budget_units - g->spent_units;
    return (r > 0.0f) ? r : 0.0f;
}

bool fe5e_ghost_sample_at_arc(
    const Fe5eGhostState *g,
    float arc_dist,
    float *out_x,
    float *out_z,
    float *out_tx,
    float *out_tz
) {
    if (!g || g->num_pts <= 0) return false;
    if (g->num_pts == 1 || arc_dist <= 0.0f) {
        if (out_x) *out_x = g->pts[0].x;
        if (out_z) *out_z = g->pts[0].z;
        if (g->num_pts >= 2) {
            float dx = g->pts[1].x - g->pts[0].x;
            float dz = g->pts[1].z - g->pts[0].z;
            float l = sqrtf(dx * dx + dz * dz);
            if (l > 1e-5f) {
                if (out_tx) *out_tx = dx / l;
                if (out_tz) *out_tz = dz / l;
                return true;
            }
        }
        if (out_tx) *out_tx = 0.0f;
        if (out_tz) *out_tz = 1.0f;
        return true;
    }

    int last = g->num_pts - 1;
    if (arc_dist >= g->pts[last].cum_arc) {
        if (out_x) *out_x = g->pts[last].x;
        if (out_z) *out_z = g->pts[last].z;
        float dx = g->pts[last].x - g->pts[last - 1].x;
        float dz = g->pts[last].z - g->pts[last - 1].z;
        float l = sqrtf(dx * dx + dz * dz);
        if (l > 1e-5f) {
            if (out_tx) *out_tx = dx / l;
            if (out_tz) *out_tz = dz / l;
        } else {
            if (out_tx) *out_tx = 0.0f;
            if (out_tz) *out_tz = 1.0f;
        }
        return true;
    }

    for (int i = 0; i < last; ++i) {
        float a0 = g->pts[i].cum_arc;
        float a1 = g->pts[i + 1].cum_arc;
        if (arc_dist <= a1 || i == last - 1) {
            float span = a1 - a0;
            float t = (span > 1e-5f) ? clampf_fm((arc_dist - a0) / span, 0.0f, 1.0f) : 0.0f;
            float dx = g->pts[i + 1].x - g->pts[i].x;
            float dz = g->pts[i + 1].z - g->pts[i].z;
            if (out_x) *out_x = g->pts[i].x + dx * t;
            if (out_z) *out_z = g->pts[i].z + dz * t;
            float l = sqrtf(dx * dx + dz * dz);
            if (l > 1e-5f) {
                if (out_tx) *out_tx = dx / l;
                if (out_tz) *out_tz = dz / l;
            } else {
                if (out_tx) *out_tx = 0.0f;
                if (out_tz) *out_tz = 1.0f;
            }
            return true;
        }
    }
    return false;
}

void fe5e_ghost_ribbon_normal(
    const Fe5eGhostState *g,
    int pt_idx,
    float *out_nx,
    float *out_nz
) {
    float tx = 1.0f, tz = 0.0f;
    if (!g || g->num_pts < 2) {
        if (out_nx) *out_nx = 0.0f;
        if (out_nz) *out_nz = 1.0f;
        return;
    }

    int last = g->num_pts - 1;
    if (pt_idx <= 0) {
        tx = g->pts[1].x - g->pts[0].x;
        tz = g->pts[1].z - g->pts[0].z;
    } else if (pt_idx >= last) {
        tx = g->pts[last].x - g->pts[last - 1].x;
        tz = g->pts[last].z - g->pts[last - 1].z;
    } else {
        float ax = g->pts[pt_idx].x - g->pts[pt_idx - 1].x;
        float az = g->pts[pt_idx].z - g->pts[pt_idx - 1].z;
        float al = sqrtf(ax * ax + az * az);
        float bx = g->pts[pt_idx + 1].x - g->pts[pt_idx].x;
        float bz = g->pts[pt_idx + 1].z - g->pts[pt_idx].z;
        float bl = sqrtf(bx * bx + bz * bz);
        if (al > 1e-5f) { ax /= al; az /= al; }
        if (bl > 1e-5f) { bx /= bl; bz /= bl; }
        tx = ax + bx;
        tz = az + bz;
    }

    float l = sqrtf(tx * tx + tz * tz);
    if (l > 1e-5f) {
        tx /= l;
        tz /= l;
    } else {
        tx = 1.0f;
        tz = 0.0f;
    }
    /* Perpendicular left normal in XZ plane */
    if (out_nx) *out_nx = -tz;
    if (out_nz) *out_nz =  tx;
}

int fe5e_prep_find_deploy_slot(
    const Fe5ePrepTile *deploy_slots,
    int n_deploy_slots,
    int8_t tx,
    int8_t tz
) {
    if (!deploy_slots || n_deploy_slots <= 0) return -1;
    for (int i = 0; i < n_deploy_slots; ++i) {
        if (deploy_slots[i].tx == tx && deploy_slots[i].tz == tz) {
            return i;
        }
    }
    return -1;
}

int fe5e_prep_sync_locked_move(
    Fe5ePrepTile *deploy_slots,
    int n_deploy_slots,
    int8_t old_tx,
    int8_t old_tz,
    int8_t new_tx,
    int8_t new_tz
) {
    if (!deploy_slots || n_deploy_slots <= 0) return -1;
    if (old_tx == new_tx && old_tz == new_tz) return -1;
    int hit = fe5e_prep_find_deploy_slot(deploy_slots, n_deploy_slots, new_tx, new_tz);
    if (hit < 0) return -1;
    if (old_tx < 0 || old_tx >= 32 || old_tz < 0 || old_tz >= 32) return -1;
    if (fe5e_prep_find_deploy_slot(deploy_slots, n_deploy_slots, old_tx, old_tz) >= 0) {
        return -1;
    }
    deploy_slots[hit].tx = old_tx;
    deploy_slots[hit].tz = old_tz;
    return hit;
}

int fe5e_prep_repair_locked_conflicts(
    Fe5ePrepTile *deploy_slots,
    int n_deploy_slots,
    const Fe5ePrepTile *locked_tiles,
    int n_locked,
    const Fe5ePrepTile *zone_tiles,
    int n_zone_tiles
) {
    if (!deploy_slots || n_deploy_slots <= 0 || !locked_tiles || n_locked <= 0) return 0;
    if (!zone_tiles || n_zone_tiles <= 0) return 0;

    int repaired = 0;
    for (int i = 0; i < n_deploy_slots; ++i) {
        bool conflict = false;
        for (int l = 0; l < n_locked; ++l) {
            if (deploy_slots[i].tx == locked_tiles[l].tx &&
                deploy_slots[i].tz == locked_tiles[l].tz) {
                conflict = true;
                break;
            }
        }
        if (!conflict) continue;

        /* Find a zone tile not currently in deploy_slots and not occupied by any locked unit */
        for (int z = 0; z < n_zone_tiles; ++z) {
            int8_t zx = zone_tiles[z].tx;
            int8_t zz = zone_tiles[z].tz;
            if (zx < 0 || zx >= 32 || zz < 0 || zz >= 32) continue;
            if (fe5e_prep_find_deploy_slot(deploy_slots, n_deploy_slots, zx, zz) >= 0) continue;
            bool is_locked = false;
            for (int l = 0; l < n_locked; ++l) {
                if (locked_tiles[l].tx == zx && locked_tiles[l].tz == zz) {
                    is_locked = true;
                    break;
                }
            }
            if (!is_locked) {
                deploy_slots[i].tx = zx;
                deploy_slots[i].tz = zz;
                repaired++;
                break;
            }
        }
    }
    return repaired;
}

/* ============================================================================
 * Obstacle- & Blocker-Aware Continuous Danger Field (0.50u Bounded Dijkstra + SDF)
 * Matches Continuous AI pathfinding physics (FE5E_UNIT_MIN_SEP = 0.72u, wall_r = 0.24u,
 * 8-way diagonal corner-cut guard, terrain costs, and real-time shadow substitution).
 * ============================================================================ */

#define FE5E_DANGER_INF 1e6f

static float dg_query_terrain(Fe5eTerrainCostFn fn, void *ctx, float wx, float wz) {
    if (!fn) return 1.0f;
    float c = fn(ctx, (int)floorf(wx), (int)floorf(wz));
    if (c < 0.0f) return -1.0f;
    if (c < 0.5f) return 1.0f;
    return c;
}

static bool dg_point_passable(
    const Fe5eDangerField *f,
    const Fe5eDangerEnemy *e,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles,
    float wx,
    float wz,
    float *out_cost
) {
    const float margin = 0.24f;
    if (wx < f->min_x + margin || wx > f->max_x - margin ||
        wz < f->min_z + margin || wz > f->max_z - margin) {
        return false;
    }

    float c = dg_query_terrain(e->cost_fn, e->cost_ctx, wx, wz);
    if (c < 0.0f) return false;

    /* Wall clearance matching Continuous AI (ai_point_passable) */
    static const float offs[4][2] = {
        {  0.24f,  0.0f  },
        { -0.24f,  0.0f  },
        {  0.0f,   0.24f },
        {  0.0f,  -0.24f },
    };
    for (int i = 0; i < 4; ++i) {
        if (dg_query_terrain(e->cost_fn, e->cost_ctx, wx + offs[i][0], wz + offs[i][1]) < 0.0f) {
            return false;
        }
    }

    /* Hostile units body-block passage; friendly enemies can be passed through */
    const float block_sq = FE5E_UNIT_MIN_SEP * FE5E_UNIT_MIN_SEP;
    for (int i = 0; i < num_obstacles; ++i) {
        if (!obstacles[i].is_hostile) continue;
        if (obstacles[i].unit_ptr == e->unit_ptr) continue;
        float dx = wx - obstacles[i].wx;
        float dz = wz - obstacles[i].wz;
        if (dx * dx + dz * dz < block_sq) {
            return false;
        }
    }

    if (out_cost) *out_cost = c;
    return true;
}

static bool dg_point_clear_to_stop(
    const Fe5eDangerEnemy *e,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles,
    float wx,
    float wz
) {
    float sdx = wx - e->wx;
    float sdz = wz - e->wz;
    if (sdx * sdx + sdz * sdz < 0.0004f) return true;

    const float sep_sq = FE5E_UNIT_MIN_SEP * FE5E_UNIT_MIN_SEP;
    for (int i = 0; i < num_obstacles; ++i) {
        if (obstacles[i].unit_ptr == e->unit_ptr) continue;
        float dx = wx - obstacles[i].wx;
        float dz = wz - obstacles[i].wz;
        if (dx * dx + dz * dz < sep_sq) {
            return false;
        }
    }
    return true;
}

static float dg_start_segment_cost(
    const Fe5eDangerField *f,
    const Fe5eDangerEnemy *e,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles,
    float gx,
    float gz
) {
    float dx = gx - e->wx;
    float dz = gz - e->wz;
    float len = sqrtf(dx * dx + dz * dz);
    if (len < 1e-4f) return 0.0f;

    int steps = (int)ceilf(len / 0.25f);
    if (steps < 1) steps = 1;
    if (steps > 8) steps = 8;

    float total = 0.0f;
    float seg = len / (float)steps;
    for (int s = 1; s <= steps; ++s) {
        float t = ((float)s - 0.5f) / (float)steps;
        float mx = e->wx + dx * t;
        float mz = e->wz + dz * t;
        float mc = 1.0f;
        if (!dg_point_passable(f, e, obstacles, num_obstacles, mx, mz, &mc)) {
            return -1.0f;
        }
        total += seg * mc;
    }
    return total;
}

static void dg_stamp_disc(
    float *sdf,
    const Fe5eDangerField *f,
    float px,
    float pz,
    float min_r,
    float max_r
) {
    if (max_r <= 0.01f) return;
    float pad = max_r + f->step;
    int gx0 = (int)floorf((px - pad - f->origin_x) / f->step);
    int gx1 = (int)ceilf ((px + pad - f->origin_x) / f->step);
    int gz0 = (int)floorf((pz - pad - f->origin_z) / f->step);
    int gz1 = (int)ceilf ((pz + pad - f->origin_z) / f->step);
    if (gx0 < 0) gx0 = 0;
    if (gz0 < 0) gz0 = 0;
    if (gx1 >= f->w) gx1 = f->w - 1;
    if (gz1 >= f->h) gz1 = f->h - 1;

    bool has_min = (min_r > 0.01f);
    for (int gz = gz0; gz <= gz1; ++gz) {
        float qz = f->origin_z + ((float)gz + 0.5f) * f->step;
        float dz = qz - pz;
        float dz2 = dz * dz;
        float *row = sdf + gz * f->w;
        for (int gx = gx0; gx <= gx1; ++gx) {
            float qx = f->origin_x + ((float)gx + 0.5f) * f->step;
            float dx = qx - px;
            float d  = sqrtf(dx * dx + dz2);
            float sd = has_min ? fmaxf(d - max_r, min_r - d) : (d - max_r);
            if (sd < row[gx]) {
                row[gx] = sd;
            }
        }
    }
}

void fe5e_danger_field_init(
    Fe5eDangerField *f,
    float min_x,
    float min_z,
    float max_x,
    float max_z
) {
    if (!f) return;
    if (max_x < min_x + 1.0f) max_x = min_x + 1.0f;
    if (max_z < min_z + 1.0f) max_z = min_z + 1.0f;

    f->min_x    = min_x;
    f->min_z    = min_z;
    f->max_x    = max_x;
    f->max_z    = max_z;
    f->origin_x = min_x;
    f->origin_z = min_z;
    f->step     = FE5E_DANGER_STEP;

    int w = (int)ceilf((max_x - min_x) / f->step);
    int h = (int)ceilf((max_z - min_z) / f->step);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w > FE5E_DANGER_MAX_W) w = FE5E_DANGER_MAX_W;
    if (h > FE5E_DANGER_MAX_H) h = FE5E_DANGER_MAX_H;
    f->w = w;
    f->h = h;

    int total = w * h;
    for (int i = 0; i < total; ++i) {
        f->atk_sdf[i]  = 100.0f;
        f->move_sdf[i] = 100.0f;
    }
}

void fe5e_danger_field_add_enemy(
    Fe5eDangerField *f,
    const Fe5eDangerEnemy *enemy,
    const Fe5eMoveObstacle *obstacles,
    int num_obstacles,
    bool want_move_sdf
) {
    if (!f || !enemy || f->w <= 0 || f->h <= 0) return;
    if (enemy->max_reach <= 0.01f && !want_move_sdf) return;

    /* Always project from enemy's own live starting spot (handles immobile bosses & trapped units!) */
    if (enemy->max_reach > 0.01f) {
        dg_stamp_disc(f->atk_sdf, f, enemy->wx, enemy->wz, enemy->min_reach, enemy->max_reach);
    }
    if (want_move_sdf) {
        dg_stamp_disc(f->move_sdf, f, enemy->wx, enemy->wz, 0.0f, FE5E_UNIT_BODY_RADIUS);
    }

    float mov = enemy->mov;
    if (mov <= 0.05f) return;

    /* Bounded local Dijkstra window covering [wx - mov - 1, wx + mov + 1] */
    float pad = mov + 1.0f;
    int x0 = (int)floorf((enemy->wx - pad - f->origin_x) / f->step);
    int x1 = (int)ceilf ((enemy->wx + pad - f->origin_x) / f->step);
    int z0 = (int)floorf((enemy->wz - pad - f->origin_z) / f->step);
    int z1 = (int)ceilf ((enemy->wz + pad - f->origin_z) / f->step);
    if (x0 < 0) x0 = 0;
    if (z0 < 0) z0 = 0;
    if (x1 >= f->w) x1 = f->w - 1;
    if (z1 >= f->h) z1 = f->h - 1;

    int lw = x1 - x0 + 1;
    int lh = z1 - z0 + 1;
    if (lw <= 0 || lh <= 0) return;
    int ltotal = lw * lh;
    if (ltotal > FE5E_DANGER_MAX_N) return;

    static uint8_t s_pass[FE5E_DANGER_MAX_N];
    static uint8_t s_valid_stand[FE5E_DANGER_MAX_N];
    static float   s_tcost[FE5E_DANGER_MAX_N];
    static float   s_dist[FE5E_DANGER_MAX_N];
    static int16_t s_heap[FE5E_DANGER_MAX_N];
    static int16_t s_hpos[FE5E_DANGER_MAX_N];

    for (int lz = 0; lz < lh; ++lz) {
        float wz = f->origin_z + ((float)(z0 + lz) + 0.5f) * f->step;
        for (int lx = 0; lx < lw; ++lx) {
            float wx = f->origin_x + ((float)(x0 + lx) + 0.5f) * f->step;
            int li = lz * lw + lx;
            float mc = 1.0f;
            bool ok = dg_point_passable(f, enemy, obstacles, num_obstacles, wx, wz, &mc);
            s_pass[li]        = ok ? 1u : 0u;
            s_valid_stand[li] = 0u;
            s_tcost[li]       = ok ? mc : -1.0f;
            s_dist[li]        = FE5E_DANGER_INF;
            s_hpos[li]        = -1;
        }
    }

    int heap_sz = 0;
    float cutoff = mov + 0.02f;

    /* Helper macro for min-heap push / decrease-key */
    #define DG_HEAP_PUSH_OR_DEC(node_idx, new_d) do { \
        int _n = (node_idx); \
        float _nd = (new_d); \
        s_dist[_n] = _nd; \
        int _p = (int)s_hpos[_n]; \
        if (_p < 0) { \
            _p = heap_sz++; \
            s_heap[_p] = (int16_t)_n; \
            s_hpos[_n] = (int16_t)_p; \
        } \
        while (_p > 0) { \
            int _par = (_p - 1) >> 1; \
            int _pn  = (int)s_heap[_par]; \
            if (s_dist[_pn] <= _nd) break; \
            s_heap[_p] = (int16_t)_pn; \
            s_hpos[_pn] = (int16_t)_p; \
            _p = _par; \
        } \
        s_heap[_p] = (int16_t)_n; \
        s_hpos[_n] = (int16_t)_p; \
    } while (0)

    /* Connect continuous enemy start (wx, wz) to nearby passable local nodes */
    int scx = (int)floorf((enemy->wx - f->origin_x) / f->step) - x0;
    int scz = (int)floorf((enemy->wz - f->origin_z) / f->step) - z0;
    for (int dz = -2; dz <= 2; ++dz) {
        for (int dx = -2; dx <= 2; ++dx) {
            int lx = scx + dx;
            int lz = scz + dz;
            if (lx < 0 || lx >= lw || lz < 0 || lz >= lh) continue;
            int li = lz * lw + lx;
            if (!s_pass[li]) continue;
            float wx = f->origin_x + ((float)(x0 + lx) + 0.5f) * f->step;
            float wz = f->origin_z + ((float)(z0 + lz) + 0.5f) * f->step;
            float ddx = wx - enemy->wx;
            float ddz = wz - enemy->wz;
            if (ddx * ddx + ddz * ddz > 1.15f * 1.15f) continue;
            float sc = dg_start_segment_cost(f, enemy, obstacles, num_obstacles, wx, wz);
            if (sc >= 0.0f && sc <= cutoff && sc < s_dist[li]) {
                DG_HEAP_PUSH_OR_DEC(li, sc);
            }
        }
    }

    static const int8_t dirs[8][2] = {
        {  1,  0 }, { -1,  0 }, {  0,  1 }, {  0, -1 },
        {  1,  1 }, {  1, -1 }, { -1,  1 }, { -1, -1 }
    };
    static const float dlen[8] = {
        0.50f, 0.50f, 0.50f, 0.50f,
        0.70710678f, 0.70710678f, 0.70710678f, 0.70710678f
    };

    while (heap_sz > 0) {
        int u = (int)s_heap[0];
        s_hpos[u] = -1;
        heap_sz--;
        if (heap_sz > 0) {
            int last = (int)s_heap[heap_sz];
            float ld = s_dist[last];
            int p = 0;
            for (;;) {
                int l = (p << 1) + 1;
                if (l >= heap_sz) break;
                int r = l + 1;
                int best = (r < heap_sz && s_dist[s_heap[r]] < s_dist[s_heap[l]]) ? r : l;
                int bn = (int)s_heap[best];
                if (ld <= s_dist[bn]) break;
                s_heap[p] = (int16_t)bn;
                s_hpos[bn] = (int16_t)p;
                p = best;
            }
            s_heap[p] = (int16_t)last;
            s_hpos[last] = (int16_t)p;
        }

        float du = s_dist[u];
        if (du > cutoff) break;

        int ux = u % lw;
        int uz = u / lw;
        float cu = s_tcost[u];

        for (int k = 0; k < 8; ++k) {
            int vx = ux + dirs[k][0];
            int vz = uz + dirs[k][1];
            if (vx < 0 || vx >= lw || vz < 0 || vz >= lh) continue;
            int v = vz * lw + vx;
            if (!s_pass[v]) continue;

            /* Prevent diagonal corner-cutting through tight walls/blockers */
            if (k >= 4) {
                if (!s_pass[uz * lw + vx] || !s_pass[vz * lw + ux]) continue;
            }

            float step_cost = 0.5f * (cu + s_tcost[v]) * dlen[k];
            float nd = du + step_cost;
            if (nd <= cutoff && nd < s_dist[v]) {
                DG_HEAP_PUSH_OR_DEC(v, nd);
            }
        }
    }

    #undef DG_HEAP_PUSH_OR_DEC

    /* Classify reachable valid standing points (clear of friendly enemies too!) */
    for (int lz = 0; lz < lh; ++lz) {
        float wz = f->origin_z + ((float)(z0 + lz) + 0.5f) * f->step;
        for (int lx = 0; lx < lw; ++lx) {
            int li = lz * lw + lx;
            if (s_dist[li] > cutoff) continue;
            float wx = f->origin_x + ((float)(x0 + lx) + 0.5f) * f->step;
            if (dg_point_clear_to_stop(enemy, obstacles, num_obstacles, wx, wz)) {
                s_valid_stand[li] = 1u;
            }
        }
    }

    /* Exact SDF stamping with perimeter optimization for min_reach == 0:
     * Interior standing nodes (all 4 cardinal neighbors valid) only mark their own cell;
     * perimeter standing nodes stamp the full outer reach disc (100% exact, ~8x faster!).
     * When min_reach > 0 (e.g. 2-range-only bow), stamp all valid standing nodes so inner
     * dead-zones are resolved with 100% accuracy. */
    bool has_min = (enemy->min_reach > 0.01f);
    for (int lz = 0; lz < lh; ++lz) {
        int gz = z0 + lz;
        float wz = f->origin_z + ((float)gz + 0.5f) * f->step;
        for (int lx = 0; lx < lw; ++lx) {
            int li = lz * lw + lx;
            if (!s_valid_stand[li]) continue;

            int gx = x0 + lx;
            int gi = gz * f->w + gx;
            float wx = f->origin_x + ((float)gx + 0.5f) * f->step;

            bool is_interior = (lx > 0 && lx + 1 < lw && lz > 0 && lz + 1 < lh &&
                                s_valid_stand[li - 1] && s_valid_stand[li + 1] &&
                                s_valid_stand[li - lw] && s_valid_stand[li + lw]);

            if (enemy->max_reach > 0.01f) {
                if (is_interior && !has_min) {
                    if (-enemy->max_reach < f->atk_sdf[gi]) {
                        f->atk_sdf[gi] = -enemy->max_reach;
                    }
                } else {
                    dg_stamp_disc(f->atk_sdf, f, wx, wz, enemy->min_reach, enemy->max_reach);
                }
            }

            if (want_move_sdf) {
                if (is_interior) {
                    if (-FE5E_UNIT_BODY_RADIUS < f->move_sdf[gi]) {
                        f->move_sdf[gi] = -FE5E_UNIT_BODY_RADIUS;
                    }
                } else {
                    dg_stamp_disc(f->move_sdf, f, wx, wz, 0.0f, FE5E_UNIT_BODY_RADIUS);
                }
            }
        }
    }
}

static float dg_sample_grid(const Fe5eDangerField *f, const float *grid, float wx, float wz) {
    if (!f || !grid || f->w <= 0 || f->h <= 0) return 100.0f;
    float fx = (wx - f->origin_x) / f->step - 0.5f;
    float fz = (wz - f->origin_z) / f->step - 0.5f;
    int ix0 = (int)floorf(fx);
    int iz0 = (int)floorf(fz);
    float tx = fx - (float)ix0;
    float tz = fz - (float)iz0;
    int ix1 = ix0 + 1;
    int iz1 = iz0 + 1;
    if (ix0 < 0) { ix0 = 0; tx = 0.0f; }
    if (iz0 < 0) { iz0 = 0; tz = 0.0f; }
    if (ix0 >= f->w) { ix0 = f->w - 1; tx = 0.0f; }
    if (iz0 >= f->h) { iz0 = f->h - 1; tz = 0.0f; }
    if (ix1 < 0) ix1 = 0;
    if (iz1 < 0) iz1 = 0;
    if (ix1 >= f->w) ix1 = f->w - 1;
    if (iz1 >= f->h) iz1 = f->h - 1;

    float v00 = grid[iz0 * f->w + ix0];
    float v10 = grid[iz0 * f->w + ix1];
    float v01 = grid[iz1 * f->w + ix0];
    float v11 = grid[iz1 * f->w + ix1];
    float vx0 = v00 + (v10 - v00) * tx;
    float vx1 = v01 + (v11 - v01) * tx;
    return vx0 + (vx1 - vx0) * tz;
}

float fe5e_danger_field_sample_atk(const Fe5eDangerField *f, float wx, float wz) {
    return dg_sample_grid(f, f ? f->atk_sdf : NULL, wx, wz);
}

float fe5e_danger_field_sample_move(const Fe5eDangerField *f, float wx, float wz) {
    return dg_sample_grid(f, f ? f->move_sdf : NULL, wx, wz);
}
