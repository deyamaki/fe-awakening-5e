#include "fe5e_ai_free_move.h"
#include "fe5e_actions.h"
#include "fe5e_camera.h"
#include "fe5e_reactions.h"
#include "fe5e_rules.h"

#include <math.h>
#include <string.h>

/* ============================================================================
 * BG3-Style Tactical AI Personalities & Weight Profiles
 * ============================================================================ */

const char *fe5e_ai_personality_name(Fe5eAiPersonality p) {
    switch (p) {
    case FE5E_AI_PERS_VANGUARD:   return "Vanguard";
    case FE5E_AI_PERS_BULWARK:    return "Bulwark";
    case FE5E_AI_PERS_MARKSMAN:   return "Marksman";
    case FE5E_AI_PERS_ARCANIST:   return "Arcanist";
    case FE5E_AI_PERS_SKIRMISHER: return "Skirmisher";
    case FE5E_AI_PERS_SUPPORT:    return "Support";
    default:                      return "Balanced";
    }
}

Fe5eAiPersonalityWeights fe5e_ai_personality_weights(Fe5eAiPersonality p, bool is_boss) {
    Fe5eAiPersonalityWeights w;
    memset(&w, 0, sizeof(w));

    switch (p) {
    case FE5E_AI_PERS_VANGUARD:
        w.threatened_penalty   = 14.0f;
        w.oa_penalty           = 18.0f;
        w.high_ground_bonus    =  4.0f;
        w.low_ground_penalty   =  3.0f;
        w.standoff_bonus       =  1.0f;
        w.pin_ranged_bonus     = 10.0f; /* Actively closes into player Archers/Mages to impose Threatened + OA */
        w.terrain_cover_bonus  =  1.2f;
        w.armor_breaker_bonus  =  0.0f;
        w.squishy_target_bonus =  3.0f;
        w.low_ac_bias          =  0.4f;
        w.wounded_bonus        =  4.0f;
        w.move_cost_penalty    =  0.10f;
        w.disengage_urgency    =  0.0f; /* Stands and fights! */
        w.kite_after_attack    = false;
        break;

    case FE5E_AI_PERS_BULWARK:
        w.threatened_penalty   = 12.0f;
        w.oa_penalty           = 24.0f;
        w.high_ground_bonus    =  3.0f;
        w.low_ground_penalty   =  2.0f;
        w.standoff_bonus       =  0.5f;
        w.pin_ranged_bonus     =  8.0f; /* Anchors frontline & locks down enemy backliners */
        w.terrain_cover_bonus  =  5.0f; /* Loves Forts/Forests */
        w.armor_breaker_bonus  =  0.0f;
        w.squishy_target_bonus =  2.0f;
        w.low_ac_bias          =  0.2f;
        w.wounded_bonus        =  3.0f;
        w.move_cost_penalty    =  0.30f; /* Holds firm line rather than over-chasing */
        w.disengage_urgency    =  0.0f;  /* Never retreats from melee */
        w.kite_after_attack    = false;
        break;

    case FE5E_AI_PERS_MARKSMAN:
        w.threatened_penalty   = 28.0f; /* Strongly hates firing with Threatened DIS */
        w.oa_penalty           = 28.0f;
        w.high_ground_bonus    = 12.0f; /* Actively climbs for BG3 +2 High Ground! */
        w.low_ground_penalty   =  9.0f; /* Avoids -2 Low Ground shots */
        w.standoff_bonus       =  4.5f;
        w.pin_ranged_bonus     =  0.0f;
        w.terrain_cover_bonus  =  2.0f;
        w.armor_breaker_bonus  =  0.0f;
        w.squishy_target_bonus =  4.5f;
        w.low_ac_bias          =  1.4f; /* Prefers soft targets over heavy armor */
        w.wounded_bonus        =  6.0f;
        w.move_cost_penalty    =  0.08f;
        w.disengage_urgency    =  1.00f; /* Proactively Disengages out of melee rings! */
        w.kite_after_attack    = true;   /* Uses remaining Split Movement to back off cleanly */
        break;

    case FE5E_AI_PERS_ARCANIST:
        w.threatened_penalty   = 26.0f;
        w.oa_penalty           = 28.0f;
        w.high_ground_bonus    = 10.0f;
        w.low_ground_penalty   =  7.0f;
        w.standoff_bonus       =  4.0f;
        w.pin_ranged_bonus     =  0.0f;
        w.terrain_cover_bonus  =  2.2f;
        w.armor_breaker_bonus  =  9.0f; /* Loves melting Knights/Generals with Save Spells! */
        w.squishy_target_bonus =  3.0f;
        w.low_ac_bias          =  0.5f;
        w.wounded_bonus        =  5.0f;
        w.move_cost_penalty    =  0.08f;
        w.disengage_urgency    =  0.90f;
        w.kite_after_attack    = true;
        break;

    case FE5E_AI_PERS_SKIRMISHER:
        w.threatened_penalty   = 18.0f;
        w.oa_penalty           = 30.0f; /* Routes smoothly around OA rings */
        w.high_ground_bonus    =  6.0f;
        w.low_ground_penalty   =  4.0f;
        w.standoff_bonus       =  2.0f;
        w.pin_ranged_bonus     =  7.0f; /* Dives & pins backline Archers/Mages/Healers */
        w.terrain_cover_bonus  =  2.5f;
        w.armor_breaker_bonus  =  4.0f;
        w.squishy_target_bonus =  8.5f; /* Prime backline hunter */
        w.low_ac_bias          =  1.2f;
        w.wounded_bonus        =  7.5f; /* Opportunistic finisher */
        w.move_cost_penalty    =  0.06f;
        w.disengage_urgency    =  0.55f; /* Disengages only when badly hurt */
        w.kite_after_attack    = true;   /* Hit-and-run if leaving provokes 0 OA */
        break;

    case FE5E_AI_PERS_SUPPORT:
        w.threatened_penalty   = 30.0f;
        w.oa_penalty           = 32.0f;
        w.high_ground_bonus    =  5.0f;
        w.low_ground_penalty   =  4.0f;
        w.standoff_bonus       =  5.0f;
        w.pin_ranged_bonus     =  0.0f;
        w.terrain_cover_bonus  =  3.0f;
        w.armor_breaker_bonus  =  0.0f;
        w.squishy_target_bonus =  0.0f;
        w.low_ac_bias          =  0.3f;
        w.wounded_bonus        =  2.0f;
        w.move_cost_penalty    =  0.10f;
        w.disengage_urgency    =  1.15f;
        w.kite_after_attack    = true;
        break;

    case FE5E_AI_PERS_BALANCED:
    default:
        w.threatened_penalty   = 18.0f;
        w.oa_penalty           = 22.0f;
        w.high_ground_bonus    =  0.0f;
        w.low_ground_penalty   =  0.0f;
        w.standoff_bonus       =  1.5f;
        w.pin_ranged_bonus     =  0.0f;
        w.terrain_cover_bonus  =  0.6f;
        w.armor_breaker_bonus  =  0.0f;
        w.squishy_target_bonus =  0.0f;
        w.low_ac_bias          =  0.0f;
        w.wounded_bonus        =  0.0f;
        w.move_cost_penalty    =  0.12f;
        w.disengage_urgency    =  0.0f;
        w.kite_after_attack    = false;
        break;
    }

    /* Boss / Commander discipline: bolder under pressure, never timidly runs off a post */
    if (is_boss && p != FE5E_AI_PERS_BALANCED) {
        w.oa_penalty *= 0.85f;
        if (w.disengage_urgency > 0.0f && w.disengage_urgency < 0.80f) {
            w.disengage_urgency = 0.0f; /* Melee/skirmisher bosses don't flee */
        }
    }
    return w;
}

Fe5eAiPersonality fe5e_ai_classify_personality(
    uint8_t job_idx,
    bool has_bow,
    bool has_tome,
    bool has_melee,
    bool has_staff
) {
    /* 1. Explicit class archetypes across Awakening's 83 JobData entries */
    switch (job_idx) {
    /* Heavy Bulwarks */
    case 10: case 11: /* Knight */
    case 14: case 15: /* Great Knight */
    case 16: case 17: /* General */
    case 76:          /* Conqueror (Walhart) */
    case 78:          /* Grima */
        return FE5E_AI_PERS_BULWARK;

    /* Dedicated Marksmen */
    case 22: case 23: /* Archer */
    case 28: case 29: /* Bow Knight */
    case 30: case 31: /* Sniper */
        return has_bow ? FE5E_AI_PERS_MARKSMAN : FE5E_AI_PERS_SKIRMISHER;

    /* Dedicated Arcanists */
    case 54: case 55: /* Mage */
    case 56: case 57: /* Dark Mage */
    case 58:          /* Valkyrie */
    case 61: case 62: /* Sage */
    case 63: case 64: /* Dark Knight */
    case 65: case 66: /* Sorcerer */
        return has_tome ? FE5E_AI_PERS_ARCANIST : FE5E_AI_PERS_SUPPORT;

    /* Dedicated Support / Healers */
    case 51:          /* Troubadour */
    case 52: case 53: /* Priest / Cleric */
    case 67:          /* Dancer */
        return FE5E_AI_PERS_SUPPORT;

    /* Agile Skirmishers & Fliers */
    case 32: case 33: /* Myrmidon */
    case 34: case 35: /* Thief */
    case 36: case 37: /* Swordmaster */
    case 38: case 39: /* Assassin */
    case 40: case 41: /* Trickster */
    case 42:          /* Pegasus Knight */
    case 43:          /* Falcon Knight */
    case 44:          /* Dark Flier */
    case 45: case 46: /* Wyvern Rider */
    case 47: case 48: /* Wyvern Lord */
    case 49: case 50: /* Griffon Rider */
        if (job_idx == 44 && has_tome && !has_melee) return FE5E_AI_PERS_ARCANIST;
        return FE5E_AI_PERS_SKIRMISHER;

    /* Tactician / Grandmaster: Arcanist if packing Tomes, else Vanguard */
    case 4: case 5: case 6: case 7:
        return has_tome ? FE5E_AI_PERS_ARCANIST : FE5E_AI_PERS_VANGUARD;

    default:
        break;
    }

    /* 2. Loadout fallback for hybrid / DLC / generic classes */
    if (has_bow && !has_melee && !has_tome)   return FE5E_AI_PERS_MARKSMAN;
    if (has_tome && !has_melee)               return FE5E_AI_PERS_ARCANIST;
    if (has_staff && !has_melee && !has_bow && !has_tome) return FE5E_AI_PERS_SUPPORT;
    return FE5E_AI_PERS_VANGUARD;
}

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ============================================================================
 * Sub-Cell Weighted Navigation Grid (0.50u resolution, static scratch buffers)
 * ============================================================================ */

#define FE5E_NAV_STEP      0.50f
#define FE5E_NAV_MAX_W     64
#define FE5E_NAV_MAX_H     64
#define FE5E_NAV_MAX_NODES (FE5E_NAV_MAX_W * FE5E_NAV_MAX_H)
#define FE5E_NAV_INF       1e9f
#define FE5E_NAV_MAX_RAW   256

static float   g_nav_dist[FE5E_NAV_MAX_NODES];
static int16_t g_nav_prev[FE5E_NAV_MAX_NODES];
static uint8_t g_nav_pass[FE5E_NAV_MAX_NODES];
static float   g_nav_tcost[FE5E_NAV_MAX_NODES];
static int16_t g_heap_node[FE5E_NAV_MAX_NODES];
static int16_t g_heap_pos[FE5E_NAV_MAX_NODES];

typedef struct Fe5eNavGrid {
    float origin_x;
    float origin_z;
    int   w;
    int   h;
    float min_x;
    float min_z;
    float max_x;
    float max_z;
    float start_wx;
    float start_wz;
    uint32_t unit_ptr;
    Fe5eTerrainCostFn terrain_fn;
    void *terrain_ctx;
    const Fe5eMoveObstacle *obstacles;
    int num_obstacles;
} Fe5eNavGrid;

static float ai_clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float ai_dist2d(float ax, float az, float bx, float bz) {
    float dx = bx - ax;
    float dz = bz - az;
    return sqrtf(dx * dx + dz * dz);
}

static float ai_query_terrain(Fe5eTerrainCostFn fn, void *ctx, float wx, float wz) {
    if (!fn) return 1.0f;
    int tx = (int)floorf(wx);
    int tz = (int)floorf(wz);
    float c = fn(ctx, tx, tz);
    if (c < 0.0f) return -1.0f;
    if (c < 0.5f) return 1.0f;
    return c;
}

static bool ai_point_passable(
    const Fe5eNavGrid *nav,
    float wx,
    float wz,
    bool relaxed_start_margin,
    float *out_mult
) {
    const float margin = relaxed_start_margin ? 0.08f : 0.28f;
    if (wx < nav->min_x + margin || wx > nav->max_x - margin ||
        wz < nav->min_z + margin || wz > nav->max_z - margin) {
        return false;
    }

    float center_cost = ai_query_terrain(nav->terrain_fn, nav->terrain_ctx, wx, wz);
    if (center_cost < 0.0f) return false;

    if (!relaxed_start_margin) {
        const float wall_r = 0.24f;
        static const float offs[4][2] = {
            {  1.0f,  0.0f },
            { -1.0f,  0.0f },
            {  0.0f,  1.0f },
            {  0.0f, -1.0f },
        };
        for (int i = 0; i < 4; ++i) {
            if (ai_query_terrain(nav->terrain_fn, nav->terrain_ctx,
                                 wx + offs[i][0] * wall_r,
                                 wz + offs[i][1] * wall_r) < 0.0f) {
                return false;
            }
        }
    }

    /* Hostiles body-block passage; allies can be passed through cleanly */
    const float block_sq = FE5E_UNIT_MIN_SEP * FE5E_UNIT_MIN_SEP;
    for (int i = 0; i < nav->num_obstacles; ++i) {
        if (!nav->obstacles[i].is_hostile) continue;
        if (nav->obstacles[i].unit_ptr == nav->unit_ptr) continue;
        float dx = wx - nav->obstacles[i].wx;
        float dz = wz - nav->obstacles[i].wz;
        if (dx * dx + dz * dz < block_sq) {
            return false;
        }
    }

    if (out_mult) *out_mult = center_cost;
    return true;
}

static bool ai_point_clear_to_stop(const Fe5eNavGrid *nav, float wx, float wz) {
    /* Standing still at our own starting coordinates is always valid! */
    if (ai_dist2d(wx, wz, nav->start_wx, nav->start_wz) < 0.02f) {
        return true;
    }
    if (!ai_point_passable(nav, wx, wz, false, NULL)) {
        return false;
    }
    const float sep_sq = FE5E_UNIT_MIN_SEP * FE5E_UNIT_MIN_SEP;
    for (int i = 0; i < nav->num_obstacles; ++i) {
        if (nav->obstacles[i].unit_ptr == nav->unit_ptr) continue;
        float dx = wx - nav->obstacles[i].wx;
        float dz = wz - nav->obstacles[i].wz;
        if (dx * dx + dz * dz < sep_sq) {
            return false;
        }
    }
    return true;
}

/*
 * Continuous raycast & terrain-weighted traversal cost along straight segment (ax,az) -> (bx,bz).
 * Returns < 0.0f if blocked by a wall, map edge, or hostile body disc.
 */
static float ai_segment_cost(const Fe5eNavGrid *nav, float ax, float az, float bx, float bz) {
    float len = ai_dist2d(ax, az, bx, bz);
    if (len < 1e-5f) return 0.0f;

    int steps = (int)ceilf(len / 0.10f);
    if (steps < 1) steps = 1;
    if (steps > 320) steps = 320;
    float sub_len = len / (float)steps;

    float total_cost = 0.0f;
    for (int s = 1; s <= steps; ++s) {
        float t = (float)s / (float)steps;
        float px = ax + (bx - ax) * t;
        float pz = az + (bz - az) * t;
        bool near_start = (ai_dist2d(px, pz, nav->start_wx, nav->start_wz) < 0.28f);
        float mult = 1.0f;
        if (!ai_point_passable(nav, px, pz, near_start, &mult)) {
            return -1.0f;
        }
        total_cost += sub_len * mult;
    }
    return total_cost;
}

static inline void nav_node_world(const Fe5eNavGrid *nav, int idx, float *out_x, float *out_z) {
    int ix = idx % nav->w;
    int iz = idx / nav->w;
    *out_x = nav->origin_x + ((float)ix + 0.5f) * FE5E_NAV_STEP;
    *out_z = nav->origin_z + ((float)iz + 0.5f) * FE5E_NAV_STEP;
}

/* ---- Binary Min-Heap Helpers ---- */
static void heap_swap(int a, int b) {
    int16_t na = g_heap_node[a];
    int16_t nb = g_heap_node[b];
    g_heap_node[a] = nb;
    g_heap_node[b] = na;
    g_heap_pos[nb] = (int16_t)a;
    g_heap_pos[na] = (int16_t)b;
}

static void heap_sift_up(int pos) {
    while (pos > 0) {
        int parent = (pos - 1) >> 1;
        if (g_nav_dist[g_heap_node[pos]] < g_nav_dist[g_heap_node[parent]]) {
            heap_swap(pos, parent);
            pos = parent;
        } else {
            break;
        }
    }
}

static void heap_sift_down(int pos, int size) {
    while (true) {
        int l = (pos << 1) + 1;
        int r = l + 1;
        int smallest = pos;
        if (l < size && g_nav_dist[g_heap_node[l]] < g_nav_dist[g_heap_node[smallest]]) {
            smallest = l;
        }
        if (r < size && g_nav_dist[g_heap_node[r]] < g_nav_dist[g_heap_node[smallest]]) {
            smallest = r;
        }
        if (smallest != pos) {
            heap_swap(pos, smallest);
            pos = smallest;
        } else {
            break;
        }
    }
}

static void heap_push_or_decrease(int node, float dist, int *heap_size) {
    g_nav_dist[node] = dist;
    int pos = (int)g_heap_pos[node];
    if (pos < 0) {
        pos = (*heap_size)++;
        g_heap_node[pos] = (int16_t)node;
        g_heap_pos[node] = (int16_t)pos;
    }
    heap_sift_up(pos);
}

static int heap_pop(int *heap_size) {
    int top = (int)g_heap_node[0];
    g_heap_pos[top] = -1;
    (*heap_size)--;
    if (*heap_size > 0) {
        g_heap_node[0] = g_heap_node[*heap_size];
        g_heap_pos[g_heap_node[0]] = 0;
        heap_sift_down(0, *heap_size);
    }
    return top;
}

static void nav_build_dijkstra(Fe5eNavGrid *nav, float max_cost_cutoff) {
    float span_x = nav->max_x - nav->min_x;
    float span_z = nav->max_z - nav->min_z;
    nav->origin_x = nav->min_x;
    nav->origin_z = nav->min_z;
    nav->w = (int)ceilf(span_x / FE5E_NAV_STEP);
    nav->h = (int)ceilf(span_z / FE5E_NAV_STEP);
    if (nav->w < 1) nav->w = 1;
    if (nav->h < 1) nav->h = 1;
    if (nav->w > FE5E_NAV_MAX_W) nav->w = FE5E_NAV_MAX_W;
    if (nav->h > FE5E_NAV_MAX_H) nav->h = FE5E_NAV_MAX_H;

    int total = nav->w * nav->h;
    for (int i = 0; i < total; ++i) {
        float wx, wz;
        nav_node_world(nav, i, &wx, &wz);
        float mc = 1.0f;
        bool ok = ai_point_passable(nav, wx, wz, false, &mc);
        g_nav_pass[i]  = ok ? 1u : 0u;
        g_nav_tcost[i] = ok ? mc : -1.0f;
        g_nav_dist[i]  = FE5E_NAV_INF;
        g_nav_prev[i]  = -1;
        g_heap_pos[i]  = -1;
    }

    int heap_size = 0;

    /* Connect continuous (start_wx, start_wz) directly to nearby passable nav nodes */
    int sx_i = (int)floorf((nav->start_wx - nav->origin_x) / FE5E_NAV_STEP);
    int sz_i = (int)floorf((nav->start_wz - nav->origin_z) / FE5E_NAV_STEP);
    for (int dz = -2; dz <= 2; ++dz) {
        for (int dx = -2; dx <= 2; ++dx) {
            int nx = sx_i + dx;
            int nz = sz_i + dz;
            if (nx < 0 || nx >= nav->w || nz < 0 || nz >= nav->h) continue;
            int idx = nz * nav->w + nx;
            if (!g_nav_pass[idx]) continue;
            float wx, wz;
            nav_node_world(nav, idx, &wx, &wz);
            if (ai_dist2d(nav->start_wx, nav->start_wz, wx, wz) > 1.15f) continue;
            float sc = ai_segment_cost(nav, nav->start_wx, nav->start_wz, wx, wz);
            if (sc >= 0.0f && sc < g_nav_dist[idx] && sc <= max_cost_cutoff) {
                g_nav_prev[idx] = -2; /* -2 = connected directly to continuous start */
                heap_push_or_decrease(idx, sc, &heap_size);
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

    while (heap_size > 0) {
        int u = heap_pop(&heap_size);
        float du = g_nav_dist[u];
        if (du > max_cost_cutoff) break;

        int ux = u % nav->w;
        int uz = u / nav->w;
        float cu = g_nav_tcost[u];

        for (int k = 0; k < 8; ++k) {
            int vx = ux + dirs[k][0];
            int vz = uz + dirs[k][1];
            if (vx < 0 || vx >= nav->w || vz < 0 || vz >= nav->h) continue;
            int v = vz * nav->w + vx;
            if (!g_nav_pass[v]) continue;

            /* Prevent diagonal corner-cutting through tight walls */
            if (k >= 4) {
                int c1 = uz * nav->w + vx;
                int c2 = vz * nav->w + ux;
                if (!g_nav_pass[c1] || !g_nav_pass[c2]) continue;
            }

            float step_cost = dlen[k] * 0.5f * (cu + g_nav_tcost[v]);
            float nd = du + step_cost;
            if (nd < g_nav_dist[v] && nd <= max_cost_cutoff) {
                g_nav_prev[v] = (int16_t)u;
                heap_push_or_decrease(v, nd, &heap_size);
            }
        }
    }
}

/* Estimate continuous nav cost to arbitrary point (gx, gz) via best nearby Dijkstra node */
static float nav_query_best_node(const Fe5eNavGrid *nav, float gx, float gz, int *out_best_node) {
    int gx_i = (int)floorf((gx - nav->origin_x) / FE5E_NAV_STEP);
    int gz_i = (int)floorf((gz - nav->origin_z) / FE5E_NAV_STEP);
    float best = FE5E_NAV_INF;
    int best_idx = -1;

    for (int dz = -2; dz <= 2; ++dz) {
        for (int dx = -2; dx <= 2; ++dx) {
            int nx = gx_i + dx;
            int nz = gz_i + dz;
            if (nx < 0 || nx >= nav->w || nz < 0 || nz >= nav->h) continue;
            int idx = nz * nav->w + nx;
            if (g_nav_dist[idx] >= FE5E_NAV_INF * 0.5f) continue;
            float wx, wz;
            nav_node_world(nav, idx, &wx, &wz);
            float d_rem = ai_dist2d(wx, wz, gx, gz);
            if (d_rem > 1.20f) continue;
            if (g_nav_dist[idx] + d_rem >= best) continue;
            float sc = ai_segment_cost(nav, wx, wz, gx, gz);
            if (sc >= 0.0f && g_nav_dist[idx] + sc < best) {
                best = g_nav_dist[idx] + sc;
                best_idx = idx;
            }
        }
    }
    if (out_best_node) *out_best_node = best_idx;
    return best;
}

/*
 * Pack a string-pulled waypoint polyline into a densely sampled Fe5eGhostState trail,
 * optionally truncating at exact cumulative terrain cost <= budget_units.
 */
static bool pack_waypoints_into_trail(
    const Fe5eNavGrid *nav,
    const float *wx_arr,
    const float *wz_arr,
    int n_wp,
    float budget_units,
    Fe5eGhostState *out_trail
) {
    if (!out_trail || n_wp <= 0) return false;

    float init_face = 0.0f;
    if (n_wp >= 2) {
        init_face = fe5e_cam_vel_to_world_deg(wx_arr[1] - wx_arr[0], wz_arr[1] - wz_arr[0]);
    }
    fe5e_ghost_begin(out_trail, nav->unit_ptr, wx_arr[0], wz_arr[0], budget_units, init_face);

    float cum_cost = 0.0f;
    float cum_arc  = 0.0f;
    float prev_x   = wx_arr[0];
    float prev_z   = wz_arr[0];

    for (int i = 1; i < n_wp; ++i) {
        float seg_x0 = wx_arr[i - 1];
        float seg_z0 = wz_arr[i - 1];
        float seg_x1 = wx_arr[i];
        float seg_z1 = wz_arr[i];
        float seg_len = ai_dist2d(seg_x0, seg_z0, seg_x1, seg_z1);
        if (seg_len < 1e-5f) continue;

        /* Sample every ~0.18u so curves, terrain changes, and OA checks are smooth & exact */
        int sub = (int)ceilf(seg_len / 0.18f);
        if (sub < 1) sub = 1;
        if (sub > 64) sub = 64;
        float sub_len = seg_len / (float)sub;

        bool hit_budget = false;
        for (int s = 1; s <= sub; ++s) {
            float t  = (float)s / (float)sub;
            float px = seg_x0 + (seg_x1 - seg_x0) * t;
            float pz = seg_z0 + (seg_z1 - seg_z0) * t;
            float mult = ai_query_terrain(nav->terrain_fn, nav->terrain_ctx, px, pz);
            if (mult < 0.0f) mult = 1.0f;

            float step_cost = sub_len * mult;
            if (cum_cost + step_cost > budget_units) {
                float rem = budget_units - cum_cost;
                if (rem > 1e-4f) {
                    float frac = rem / step_cost;
                    px = prev_x + (px - prev_x) * frac;
                    pz = prev_z + (pz - prev_z) * frac;
                    float act_len = ai_dist2d(prev_x, prev_z, px, pz);
                    cum_arc  += act_len;
                    cum_cost  = budget_units;
                    prev_x = px;
                    prev_z = pz;
                    if (out_trail->num_pts < FE5E_MAX_TRAIL_PTS) {
                        int idx = out_trail->num_pts++;
                        out_trail->pts[idx].x            = px;
                        out_trail->pts[idx].z            = pz;
                        out_trail->pts[idx].cum_arc      = cum_arc;
                        out_trail->pts[idx].cum_cost     = cum_cost;
                        out_trail->pts[idx].terrain_mult = mult;
                    } else {
                        int idx = FE5E_MAX_TRAIL_PTS - 1;
                        out_trail->pts[idx].x            = px;
                        out_trail->pts[idx].z            = pz;
                        out_trail->pts[idx].cum_arc      = cum_arc;
                        out_trail->pts[idx].cum_cost     = cum_cost;
                        out_trail->pts[idx].terrain_mult = mult;
                    }
                }
                hit_budget = true;
                break;
            }

            cum_arc  += sub_len;
            cum_cost += step_cost;
            prev_x = px;
            prev_z = pz;

            if (out_trail->num_pts < FE5E_MAX_TRAIL_PTS) {
                int idx = out_trail->num_pts++;
                out_trail->pts[idx].x            = px;
                out_trail->pts[idx].z            = pz;
                out_trail->pts[idx].cum_arc      = cum_arc;
                out_trail->pts[idx].cum_cost     = cum_cost;
                out_trail->pts[idx].terrain_mult = mult;
            } else {
                int idx = FE5E_MAX_TRAIL_PTS - 1;
                out_trail->pts[idx].x            = px;
                out_trail->pts[idx].z            = pz;
                out_trail->pts[idx].cum_arc      = cum_arc;
                out_trail->pts[idx].cum_cost     = cum_cost;
                out_trail->pts[idx].terrain_mult = mult;
            }
        }
        if (hit_budget) break;
    }

    int last = out_trail->num_pts - 1;
    out_trail->ghost_x     = out_trail->pts[last].x;
    out_trail->ghost_z     = out_trail->pts[last].z;
    out_trail->spent_units = out_trail->pts[last].cum_cost;
    if (last >= 1) {
        float dx = out_trail->pts[last].x - out_trail->pts[last - 1].x;
        float dz = out_trail->pts[last].z - out_trail->pts[last - 1].z;
        if (dx * dx + dz * dz > 1e-6f) {
            out_trail->facing_deg = fe5e_cam_vel_to_world_deg(dx, dz);
        }
    }
    return true;
}

/*
 * Build a smooth any-angle string-pulled trail from (start_wx, start_wz) to (goal_wx, goal_wz)
 * using the precomputed Dijkstra nav grid.
 * If allow_truncate is false, returns false if exact cost exceeds budget_units.
 */
static bool nav_reconstruct_smooth_trail(
    const Fe5eNavGrid *nav,
    float goal_wx,
    float goal_wz,
    float budget_units,
    bool allow_truncate,
    Fe5eGhostState *out_trail
) {
    /* Fast path: staying right at start */
    if (ai_dist2d(nav->start_wx, nav->start_wz, goal_wx, goal_wz) < 0.03f) {
        float wx[1] = { nav->start_wx };
        float wz[1] = { nav->start_wz };
        return pack_waypoints_into_trail(nav, wx, wz, 1, budget_units, out_trail);
    }

    /* Fast path: clean unobstructed direct line with no cheaper detour */
    float direct_cost = ai_segment_cost(nav, nav->start_wx, nav->start_wz, goal_wx, goal_wz);
    int best_node = -1;
    float nav_est = nav_query_best_node(nav, goal_wx, goal_wz, &best_node);

    if (direct_cost >= 0.0f && (best_node < 0 || direct_cost <= nav_est + 0.15f)) {
        if (!allow_truncate && direct_cost > budget_units + 1e-3f) {
            return false;
        }
        float wx[2] = { nav->start_wx, goal_wx };
        float wz[2] = { nav->start_wz, goal_wz };
        return pack_waypoints_into_trail(nav, wx, wz, 2, budget_units, out_trail);
    }

    if (best_node < 0) return false;
    if (!allow_truncate && nav_est > budget_units + 0.35f) {
        /* Even after string-pulling, unlikely to shrink > 0.35u over budget */
        return false;
    }

    /* Trace raw Dijkstra path backwards into reversed stack */
    static float rev_x[FE5E_NAV_MAX_RAW];
    static float rev_z[FE5E_NAV_MAX_RAW];
    int rev_n = 0;
    rev_x[rev_n] = goal_wx;
    rev_z[rev_n] = goal_wz;
    rev_n++;

    int cur = best_node;
    int guard = 0;
    while (cur >= 0 && rev_n < FE5E_NAV_MAX_RAW - 1 && guard++ < FE5E_NAV_MAX_RAW) {
        float wx, wz;
        nav_node_world(nav, cur, &wx, &wz);
        rev_x[rev_n] = wx;
        rev_z[rev_n] = wz;
        rev_n++;
        cur = (int)g_nav_prev[cur];
    }
    rev_x[rev_n] = nav->start_wx;
    rev_z[rev_n] = nav->start_wz;
    rev_n++;

    /* Reverse to start -> goal */
    static float raw_x[FE5E_NAV_MAX_RAW];
    static float raw_z[FE5E_NAV_MAX_RAW];
    static float raw_cum[FE5E_NAV_MAX_RAW];
    for (int i = 0; i < rev_n; ++i) {
        raw_x[i] = rev_x[rev_n - 1 - i];
        raw_z[i] = rev_z[rev_n - 1 - i];
    }
    raw_cum[0] = 0.0f;
    for (int i = 1; i < rev_n; ++i) {
        float c = ai_segment_cost(nav, raw_x[i - 1], raw_z[i - 1], raw_x[i], raw_z[i]);
        if (c < 0.0f) c = ai_dist2d(raw_x[i - 1], raw_z[i - 1], raw_x[i], raw_z[i]);
        raw_cum[i] = raw_cum[i - 1] + c;
    }

    /* Any-Angle String-Pulling: replace multi-step zig-zags with direct shortcuts
     * whenever the straight line is passable and no costlier than the raw detour! */
    static float pull_x[FE5E_NAV_MAX_RAW];
    static float pull_z[FE5E_NAV_MAX_RAW];
    int pull_n = 0;
    int anchor = 0;
    pull_x[pull_n] = raw_x[0];
    pull_z[pull_n] = raw_z[0];
    pull_n++;

    while (anchor < rev_n - 1 && pull_n < FE5E_NAV_MAX_RAW) {
        int next_idx = anchor + 1;
        for (int probe = rev_n - 1; probe > anchor + 1; --probe) {
            float sc = ai_segment_cost(nav, raw_x[anchor], raw_z[anchor], raw_x[probe], raw_z[probe]);
            if (sc >= 0.0f && sc <= (raw_cum[probe] - raw_cum[anchor]) + 0.08f) {
                next_idx = probe;
                break;
            }
        }
        anchor = next_idx;
        pull_x[pull_n] = raw_x[anchor];
        pull_z[pull_n] = raw_z[anchor];
        pull_n++;
    }

    if (!allow_truncate) {
        float exact_cost = 0.0f;
        for (int i = 1; i < pull_n; ++i) {
            float sc = ai_segment_cost(nav, pull_x[i - 1], pull_z[i - 1], pull_x[i], pull_z[i]);
            if (sc < 0.0f) return false;
            exact_cost += sc;
        }
        if (exact_cost > budget_units + 1e-3f) return false;
    }

    return pack_waypoints_into_trail(nav, pull_x, pull_z, pull_n, budget_units, out_trail);
}

/* If the trail tip overlaps an ally's body disc, back up slightly along the trail until clear */
static void trim_trail_tip_until_clear(const Fe5eNavGrid *nav, Fe5eGhostState *trail) {
    if (!trail || trail->num_pts <= 1) return;
    while (trail->num_pts > 1 && !ai_point_clear_to_stop(nav, trail->ghost_x, trail->ghost_z)) {
        trail->num_pts--;
        int last = trail->num_pts - 1;
        trail->ghost_x     = trail->pts[last].x;
        trail->ghost_z     = trail->pts[last].z;
        trail->spent_units = trail->pts[last].cum_cost;
    }
}

/* ============================================================================
 * Public Standalone Continuous Path Builder (Healers / Thieves / Rally / Escape)
 * ============================================================================ */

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
) {
    if (!out_trail) return false;
    if (mov_budget < 0.0f) mov_budget = 0.0f;

    Fe5eNavGrid nav;
    memset(&nav, 0, sizeof(nav));
    nav.min_x         = min_x;
    nav.min_z         = min_z;
    nav.max_x         = max_x;
    nav.max_z         = max_z;
    nav.start_wx      = start_wx;
    nav.start_wz      = start_wz;
    nav.unit_ptr      = unit_ptr;
    nav.terrain_fn    = terrain_fn;
    nav.terrain_ctx   = terrain_ctx;
    nav.obstacles     = obstacles;
    nav.num_obstacles = num_obstacles;

    /* Adjust goal point back by stop_distance_from_goal if requested */
    float adj_gx = goal_wx;
    float adj_gz = goal_wz;
    if (stop_distance_from_goal > 0.01f) {
        float dx = start_wx - goal_wx;
        float dz = start_wz - goal_wz;
        float d  = sqrtf(dx * dx + dz * dz);
        if (d > stop_distance_from_goal) {
            adj_gx = goal_wx + (dx / d) * stop_distance_from_goal;
            adj_gz = goal_wz + (dz / d) * stop_distance_from_goal;
        }
    }

    nav_build_dijkstra(&nav, 64.0f);

    if (!nav_reconstruct_smooth_trail(&nav, adj_gx, adj_gz, mov_budget, true, out_trail)) {
        /* Fallback: walk toward whichever reachable nav node gets closest to goal */
        int best_idx = -1;
        float best_d = 1e9f;
        int total = nav.w * nav.h;
        for (int i = 0; i < total; ++i) {
            if (g_nav_dist[i] >= FE5E_NAV_INF * 0.5f) continue;
            float wx, wz;
            nav_node_world(&nav, i, &wx, &wz);
            float dg = ai_dist2d(wx, wz, adj_gx, adj_gz);
            if (dg < best_d) {
                best_d = dg;
                best_idx = i;
            }
        }
        if (best_idx < 0) {
            fe5e_ghost_begin(out_trail, unit_ptr, start_wx, start_wz, mov_budget, 0.0f);
            return false;
        }
        float bx, bz;
        nav_node_world(&nav, best_idx, &bx, &bz);
        if (!nav_reconstruct_smooth_trail(&nav, bx, bz, mov_budget, true, out_trail)) {
            fe5e_ghost_begin(out_trail, unit_ptr, start_wx, start_wz, mov_budget, 0.0f);
            return false;
        }
    }

    trim_trail_tip_until_clear(&nav, out_trail);
    return true;
}

/* ============================================================================
 * Public Continuous Euclidean AI Turn Planner (Attack / Pursuit / Dash)
 * ============================================================================ */

static int count_path_oa_provocations(
    const Fe5eAiUnitContext *u,
    const Fe5eGhostState *trail,
    const Fe5eReactorCandidate *reactors,
    const int *reactor_avg_dmg,
    int num_reactors,
    int *out_total_oa_dmg
) {
    if (out_total_oa_dmg) *out_total_oa_dmg = 0;
    if (!trail || trail->num_pts < 2 || num_reactors <= 0) return 0;
    Fe5eVec2 pts[FE5E_MAX_PATH_WAYPOINTS];
    int n = trail->num_pts;
    if (n > FE5E_MAX_PATH_WAYPOINTS) n = FE5E_MAX_PATH_WAYPOINTS;
    for (int i = 0; i < n; ++i) {
        pts[i].x = trail->pts[i].x;
        pts[i].z = trail->pts[i].z;
    }
    Fe5eOaTrigger trigs[FE5E_MAX_OA_TRIGGERS];
    int n_oa = fe5e_reactions_find_oa_triggers(
        pts, n, u->faction, u->is_disengaged, reactors, num_reactors, trigs, FE5E_MAX_OA_TRIGGERS
    );
    if (out_total_oa_dmg && reactor_avg_dmg && n_oa > 0) {
        int tot = 0;
        for (int ti = 0; ti < n_oa; ++ti) {
            for (int ri = 0; ri < num_reactors; ++ri) {
                if (reactors[ri].unit_ptr == trigs[ti].reactor_ptr) {
                    tot += (reactor_avg_dmg[ri] > 0) ? reactor_avg_dmg[ri] : 0;
                    break;
                }
            }
        }
        *out_total_oa_dmg = tot;
    }
    return n_oa;
}

static bool is_point_threatened_by_melee(
    float wx,
    float wz,
    const Fe5eAiUnitContext *u
) {
    for (int i = 0; i < u->num_targets; ++i) {
        float r = u->targets[i].melee_threat_radius;
        if (r <= 0.0f) continue;
        float dx = wx - u->targets[i].wx;
        float dz = wz - u->targets[i].wz;
        if (dx * dx + dz * dz <= r * r) {
            return true;
        }
    }
    return false;
}

static bool is_point_threatened_by_oa_reactor(
    float wx,
    float wz,
    const Fe5eReactorCandidate *reactors,
    int num_reactors
) {
    for (int i = 0; i < num_reactors; ++i) {
        float r = reactors[i].reach_radius;
        if (r <= 0.0f || !reactors[i].has_reaction) continue;
        float dx = wx - reactors[i].wx;
        float dz = wz - reactors[i].wz;
        if (dx * dx + dz * dz <= r * r) {
            return true;
        }
    }
    return false;
}

static bool unit_has_melee_weapon(const Fe5eAiUnitContext *u) {
    for (int i = 0; i < u->num_weapons; ++i) {
        const Fe5eAiWeapon *w = &u->weapons[i];
        if (w->min_range <= 1 && w->weapon_type != 3u && w->weapon_type != 4u) {
            return true;
        }
    }
    return false;
}

static int count_pinned_ranged_targets(float wx, float wz, const Fe5eAiUnitContext *u) {
    int cnt = 0;
    const float r2 = FE5E_REACH_MELEE_STD * FE5E_REACH_MELEE_STD;
    for (int i = 0; i < u->num_targets; ++i) {
        if (!u->targets[i].is_ranged_or_caster) continue;
        float dx = wx - u->targets[i].wx;
        float dz = wz - u->targets[i].wz;
        if (dx * dx + dz * dz <= r2) {
            cnt++;
        }
    }
    return cnt;
}

static bool spot_can_ranged_attack_any_target(float wx, float wz, const Fe5eAiUnitContext *u) {
    for (int wi = 0; wi < u->num_weapons; ++wi) {
        const Fe5eAiWeapon *w = &u->weapons[wi];
        if (!w->is_ranged || w->max_range < 2) continue;
        float r_min = fe5e_fe_range_to_min_euclidean(w->min_range);
        float r_max = fe5e_fe_range_to_max_euclidean(w->max_range) - FE5E_AI_RANGE_EPS;
        for (int ti = 0; ti < u->num_targets; ++ti) {
            if (u->targets[ti].weapon_score[w->slot] < 0.0f) continue;
            float d = ai_dist2d(wx, wz, u->targets[ti].wx, u->targets[ti].wz);
            if (d >= r_min && d <= r_max) return true;
        }
    }
    return false;
}

/* Score safety + elevation + cover of a retreat/kite destination (wx, wz). */
static float score_safe_reposition_spot(
    float wx,
    float wz,
    const Fe5eAiUnitContext *u,
    const Fe5eAiPersonalityWeights *pw,
    bool prefer_keep_shot_range
) {
    float sc = 0.0f;
    float min_hostile_d = 1e6f;
    float min_melee_d   = 1e6f;
    int   nearest_ti    = -1;

    for (int i = 0; i < u->num_targets; ++i) {
        float d = ai_dist2d(wx, wz, u->targets[i].wx, u->targets[i].wz);
        if (d < min_hostile_d) {
            min_hostile_d = d;
            nearest_ti    = i;
        }
        if (u->targets[i].melee_threat_radius > 0.0f && d < min_melee_d) {
            min_melee_d = d;
        }
    }

    if (is_point_threatened_by_melee(wx, wz, u)) {
        sc -= 30.0f;
    } else if (min_melee_d < 2.35f) {
        /* Still just outside melee, penalize hugging too close for ranged/support */
        sc -= (2.35f - min_melee_d) * 9.0f;
    }

    /* Sweet-spot stand-off distance: safe from next-turn casual step-in without running off-map */
    float desired_d = (u->personality == FE5E_AI_PERS_SKIRMISHER) ? 3.0f : 3.8f;
    if (min_hostile_d < desired_d) {
        sc += min_hostile_d * 4.0f;
    } else {
        sc += desired_d * 4.0f - (min_hostile_d - desired_d) * 0.65f;
    }

    /* For Master-Class Disengage -> 2nd Action Attack, strongly prefer keeping a target in ranged reach! */
    if (prefer_keep_shot_range && spot_can_ranged_attack_any_target(wx, wz, u)) {
        sc += 24.0f;
    }

    /* Elevation bonus (BG3 High Ground for next shot / defensive perch!) */
    if (u->height_fn && nearest_ti >= 0) {
        float sy = u->height_fn(u->height_ctx, wx, wz);
        int8_t em = fe5e_compute_elevation_mod(sy, u->targets[nearest_ti].wy, true);
        if (em > 0) sc += (pw->high_ground_bonus > 0.0f ? pw->high_ground_bonus * 0.65f : 5.0f);
        else if (em < 0) sc -= 3.5f;
    }

    /* Cover terrain (Forest / Fort / Mountain) */
    float tmult = ai_query_terrain(u->terrain_fn, u->terrain_ctx, wx, wz);
    if (tmult >= 1.99f) {
        sc += (pw->terrain_cover_bonus > 0.0f ? pw->terrain_cover_bonus : 2.0f);
    }
    return sc;
}

/* Plan a safe Disengage escape or Post-Attack Split Movement kite trail. */
static bool plan_safe_reposition_move(
    const Fe5eAiUnitContext *u,
    const Fe5eNavGrid *nav,
    const Fe5eAiPersonalityWeights *pw,
    const Fe5eReactorCandidate *reactors,
    int num_reactors,
    float mov,
    bool is_disengage_move,
    bool prefer_keep_shot_range,
    float min_gain_over_start,
    Fe5eGhostState *out_trail,
    float *out_score
) {
    if (mov < 1.0f || !out_trail) return false;

    float start_sc = score_safe_reposition_spot(u->start_wx, u->start_wz, u, pw, prefer_keep_shot_range);
    float best_sc  = start_sc + min_gain_over_start;
    bool  found    = false;
    Fe5eGhostState best_trail;
    memset(&best_trail, 0, sizeof(best_trail));

    int total = nav->w * nav->h;
    for (int i = 0; i < total; ++i) {
        if (g_nav_dist[i] > mov + 0.15f) continue;
        float nx, nz;
        nav_node_world(nav, i, &nx, &nz);
        if (ai_dist2d(u->start_wx, u->start_wz, nx, nz) < 0.75f) continue;
        if (!ai_point_clear_to_stop(nav, nx, nz)) continue;

        /* Must actually leave melee threat when Disengaging */
        if (is_disengage_move && is_point_threatened_by_melee(nx, nz, u)) continue;

        float sc = score_safe_reposition_spot(nx, nz, u, pw, prefer_keep_shot_range) - g_nav_dist[i] * 0.25f;
        if (sc <= best_sc) continue;

        Fe5eGhostState cand;
        if (!nav_reconstruct_smooth_trail(nav, nx, nz, mov, false, &cand)) continue;
        if (ai_dist2d(u->start_wx, u->start_wz, cand.ghost_x, cand.ghost_z) < 0.70f) continue;
        if (!ai_point_clear_to_stop(nav, cand.ghost_x, cand.ghost_z)) continue;
        if (is_disengage_move && is_point_threatened_by_melee(cand.ghost_x, cand.ghost_z, u)) continue;

        /* Post-attack Kite MUST provoke 0 OAs (unless unit is already Disengaged);
         * Disengage itself grants OA immunity so any path out of melee is safe! */
        if (!is_disengage_move) {
            int n_oa = count_path_oa_provocations(u, &cand, reactors, NULL, num_reactors, NULL);
            if (n_oa > 0) continue;
        }

        float fsc = score_safe_reposition_spot(cand.ghost_x, cand.ghost_z, u, pw, prefer_keep_shot_range)
                  - cand.spent_units * 0.25f;
        if (fsc > best_sc) {
            best_sc    = fsc;
            best_trail = cand;
            found      = true;
        }
    }

    if (found) {
        *out_trail = best_trail;
        if (out_score) *out_score = best_sc;
    }
    return found;
}

bool fe5e_ai_plan_continuous_turn(const Fe5eAiUnitContext *u, Fe5eAiPlan *out_plan) {
    if (!u || !out_plan) return false;
    memset(out_plan, 0, sizeof(*out_plan));
    out_plan->kind        = FE5E_AI_PLAN_NONE;
    out_plan->weapon_slot = -1;

    if (u->num_targets <= 0) return false;

    float mov = (u->mov_budget > 0.0f) ? u->mov_budget : 0.0f;
    Fe5eAiPersonalityWeights pw = fe5e_ai_personality_weights(u->personality, u->is_boss);

    Fe5eNavGrid nav;
    memset(&nav, 0, sizeof(nav));
    nav.min_x         = u->min_x;
    nav.min_z         = u->min_z;
    nav.max_x         = u->max_x;
    nav.max_z         = u->max_z;
    nav.start_wx      = u->start_wx;
    nav.start_wz      = u->start_wz;
    nav.unit_ptr      = u->unit_ptr;
    nav.terrain_fn    = u->terrain_fn;
    nav.terrain_ctx   = u->terrain_ctx;
    nav.obstacles     = u->obstacles;
    nav.num_obstacles = u->num_obstacles;

    /* Full-map weighted Dijkstra once for Attack vantage search, Disengage, Kite, & Pursuit/Dash */
    nav_build_dijkstra(&nav, 64.0f);

    /* Build hostile OA reactor list + estimated OA damage once for path OA-avoidance scoring */
    Fe5eReactorCandidate reactors[FE5E_AI_MAX_TARGETS];
    int reactor_avg_dmg[FE5E_AI_MAX_TARGETS];
    int num_reactors = 0;
    for (int i = 0; i < u->num_targets && num_reactors < FE5E_AI_MAX_TARGETS; ++i) {
        if (u->targets[i].melee_threat_radius > 0.0f && u->targets[i].has_reaction) {
            reactors[num_reactors].unit_ptr         = u->targets[i].unit_ptr;
            reactors[num_reactors].faction          = (u->faction == 1u) ? 0u : 1u;
            reactors[num_reactors].wx               = u->targets[i].wx;
            reactors[num_reactors].wz               = u->targets[i].wz;
            reactors[num_reactors].reach_radius     = u->targets[i].melee_threat_radius;
            reactors[num_reactors].has_reaction     = true;
            reactors[num_reactors].is_combat_active = true;
            reactor_avg_dmg[num_reactors]           = u->targets[i].oa_avg_dmg;
            num_reactors++;
        }
    }

    /* ========================================================================
     * Dedicated Post-Attack Split Movement Pass (BG3 Kiting / Hit-and-Run!)
     * ======================================================================== */
    if (u->kite_only_pass) {
        if (!pw.kite_after_attack || mov < 1.25f) return false;
        Fe5eGhostState kite_trail;
        if (plan_safe_reposition_move(u, &nav, &pw, reactors, num_reactors, mov, false, false, 4.5f, &kite_trail, NULL)) {
            out_plan->kind        = FE5E_AI_PLAN_KITE;
            out_plan->used_kite   = true;
            out_plan->dest_wx     = kite_trail.ghost_x;
            out_plan->dest_wz     = kite_trail.ghost_z;
            out_plan->trail       = kite_trail;
            return true;
        }
        return false;
    }

    /* ========================================================================
     * Phase 1: Evaluate ALL (Target, Weapon, Continuous Vantage Point) triples
     *          in exact Euclidean world space with BG3 Personality Weights!
     * ======================================================================== */
    bool  found_attack          = false;
    bool  best_attack_is_clean  = false;
    bool  best_attack_is_kill   = false;
    float best_score            = -1e9f;
    Fe5eAiPlan best_plan;
    memset(&best_plan, 0, sizeof(best_plan));
    bool has_melee = unit_has_melee_weapon(u);

    for (int ti = 0; ti < u->num_targets; ++ti) {
        const Fe5eAiTarget *t = &u->targets[ti];
        if (t->is_downed && u->downed_ai_mode == 2) continue; /* Merciful AI: never targets Downed units */
        float straight_to_t = ai_dist2d(u->start_wx, u->start_wz, t->wx, t->wz);

        for (int wi = 0; wi < u->num_weapons; ++wi) {
            const Fe5eAiWeapon *w = &u->weapons[wi];
            if (w->slot < 0 || w->slot >= FE5E_AI_MAX_WEAPONS) continue;
            float base_score = t->weapon_score[w->slot];
            if (base_score < 0.0f) continue; /* Weapon explicitly cannot target this unit */
            if (base_score < 0.01f) {
                base_score = (float)((w->power_hint > 0) ? w->power_hint : 5);
            }

            /* Apply personality target-priority modifiers */
            bool likely_kill = (base_score >= 60.0f);
            float target_bias = 0.0f;
            if (w->is_save_spell && t->ac >= 14) {
                target_bias += pw.armor_breaker_bonus;
            }
            if (t->is_ranged_or_caster) {
                target_bias += pw.squishy_target_bonus;
            }
            if (t->ac > 0 && t->ac < 14 && !w->is_save_spell) {
                target_bias += (float)(14 - t->ac) * pw.low_ac_bias;
            }
            if (t->is_downed) {
                if (u->downed_ai_mode == 0) {
                    /* Tactical/Fair: strongly prefer any reachable upright threat; finish Downed only if alone */
                    target_bias -= 220.0f;
                } else if (u->downed_ai_mode == 1) {
                    /* BG3 Tactician / Ruthless: prioritize finishing off Downed units */
                    target_bias += 45.0f;
                }
            } else {
                if (t->max_hp > 0 && t->hp * 2 <= t->max_hp) {
                    target_bias += pw.wounded_bonus;
                }
                if (likely_kill && u->personality == FE5E_AI_PERS_SKIRMISHER) {
                    target_bias += 12.0f;
                }
            }

            float r_min = fe5e_fe_range_to_min_euclidean(w->min_range);
            float r_max = fe5e_fe_range_to_max_euclidean(w->max_range) - FE5E_AI_RANGE_EPS;
            if (r_max < r_min) continue;

            /* Fast geometric reject: impossible to reach within mov + r_max even on flat open ground */
            if (straight_to_t > mov + r_max + 0.10f) continue;

            /* Collect continuous candidate vantage points (cx, cz) in [r_min, r_max] around (t->wx, t->wz) */
            float cand_x[96];
            float cand_z[96];
            int n_cand = 0;

            /* Candidate 0: Stay right where we are (0 movement!) */
            if (straight_to_t >= r_min && straight_to_t <= r_max) {
                cand_x[n_cand] = u->start_wx;
                cand_z[n_cand] = u->start_wz;
                n_cand++;
            }

            if (mov > 0.05f) {
                float r_pref = (w->max_range >= 2) ? (r_max - 0.14f) : ai_clampf(1.05f, r_min + 0.05f, r_max - 0.05f);
                if (r_pref < r_min) r_pref = r_min;

                /* Direct ray from target toward start at r_pref and r_max - 0.02 (tight outer rim!) */
                if (straight_to_t > 1e-4f) {
                    float ux = (u->start_wx - t->wx) / straight_to_t;
                    float uz = (u->start_wz - t->wz) / straight_to_t;
                    const float ray_radii[3] = {
                        r_pref,
                        r_max - 0.02f,
                        ai_clampf(straight_to_t - mov, r_min, r_max - 0.02f)
                    };
                    for (int ri = 0; ri < 3 && n_cand < 96; ++ri) {
                        float rr = ray_radii[ri];
                        if (rr < r_min || rr > r_max) continue;
                        cand_x[n_cand] = t->wx + ux * rr;
                        cand_z[n_cand] = t->wz + uz * rr;
                        n_cand++;
                    }
                }

                /* 16-angle continuous ring around target at preferred stand-off radius */
                const float TWO_PI = 6.283185307f;
                for (int k = 0; k < 16 && n_cand < 96; ++k) {
                    float ang = TWO_PI * ((float)k / 16.0f);
                    cand_x[n_cand] = t->wx + cosf(ang) * r_pref;
                    cand_z[n_cand] = t->wz + sinf(ang) * r_pref;
                    n_cand++;
                }

                /* For 1-2 / 1-3 weapons, also sample an inner melee-ring backup if outer ring is walled off */
                if (w->max_range >= 2 && w->min_range <= 1) {
                    float r_inner = ai_clampf(1.15f, r_min + 0.05f, r_max - 0.05f);
                    for (int k = 0; k < 8 && n_cand < 96; ++k) {
                        float ang = TWO_PI * ((float)k / 8.0f);
                        cand_x[n_cand] = t->wx + cosf(ang) * r_inner;
                        cand_z[n_cand] = t->wz + sinf(ang) * r_inner;
                        n_cand++;
                    }
                }

                /* Also include reachable Dijkstra nav nodes inside the exact [r_min, r_max] annulus
                 * (handles narrow corridors, bridges, forts, hills/high-ground perches, and pillars!) */
                int ix0 = (int)floorf((t->wx - r_max - nav.origin_x) / FE5E_NAV_STEP);
                int ix1 = (int)ceilf ((t->wx + r_max - nav.origin_x) / FE5E_NAV_STEP);
                int iz0 = (int)floorf((t->wz - r_max - nav.origin_z) / FE5E_NAV_STEP);
                int iz1 = (int)ceilf ((t->wz + r_max - nav.origin_z) / FE5E_NAV_STEP);
                if (ix0 < 0) ix0 = 0;
                if (ix1 >= nav.w) ix1 = nav.w - 1;
                if (iz0 < 0) iz0 = 0;
                if (iz1 >= nav.h) iz1 = nav.h - 1;

                /* Prioritized pass for elevated High Ground nav nodes first when ranged & height_fn set */
                if (u->height_fn && w->is_ranged && !w->is_save_spell && pw.high_ground_bonus > 0.0f) {
                    for (int iz = iz0; iz <= iz1 && n_cand < 80; ++iz) {
                        for (int ix = ix0; ix <= ix1 && n_cand < 80; ++ix) {
                            int idx = iz * nav.w + ix;
                            if (g_nav_dist[idx] > mov + 0.25f) continue;
                            float nx, nz;
                            nav_node_world(&nav, idx, &nx, &nz);
                            float dt = ai_dist2d(nx, nz, t->wx, t->wz);
                            if (dt < r_min || dt > r_max) continue;
                            float ny = u->height_fn(u->height_ctx, nx, nz);
                            if (fe5e_compute_elevation_mod(ny, t->wy, true) > 0) {
                                cand_x[n_cand] = nx;
                                cand_z[n_cand] = nz;
                                n_cand++;
                            }
                        }
                    }
                }
                for (int iz = iz0; iz <= iz1 && n_cand < 96; ++iz) {
                    for (int ix = ix0; ix <= ix1 && n_cand < 96; ++ix) {
                        int idx = iz * nav.w + ix;
                        if (g_nav_dist[idx] > mov + 0.25f) continue;
                        float nx, nz;
                        nav_node_world(&nav, idx, &nx, &nz);
                        float dt = ai_dist2d(nx, nz, t->wx, t->wz);
                        if (dt >= r_min && dt <= r_max) {
                            cand_x[n_cand] = nx;
                            cand_z[n_cand] = nz;
                            n_cand++;
                        }
                    }
                }
            }

            /* Evaluate each candidate vantage point */
            for (int ci = 0; ci < n_cand; ++ci) {
                float cx = cand_x[ci];
                float cz = cand_z[ci];
                float dt = ai_dist2d(cx, cz, t->wx, t->wz);
                if (dt < r_min || dt > r_max) continue;
                int eff_r = fe5e_euclidean_to_fe_range(dt);
                if (eff_r < w->min_range || eff_r > w->max_range) continue;

                if (!ai_point_clear_to_stop(&nav, cx, cz)) continue;

                Fe5eGhostState cand_trail;
                if (!nav_reconstruct_smooth_trail(&nav, cx, cz, mov, false, &cand_trail)) {
                    continue;
                }

                /* Final double-check after exact trail packing */
                float fx = cand_trail.ghost_x;
                float fz = cand_trail.ghost_z;
                float fdist = ai_dist2d(fx, fz, t->wx, t->wz);
                int feff = fe5e_euclidean_to_fe_range(fdist);
                if (feff < w->min_range || feff > w->max_range) continue;
                if (!ai_point_clear_to_stop(&nav, fx, fz)) continue;

                float score = base_score + target_bias;

                /* BG3 Threatened Disadvantage awareness: ranged attacks from inside hostile melee reach */
                bool ranged_shot = fe5e_reactions_is_ranged_attack(w->weapon_type, fx, fz, t->wx, t->wz);
                bool shot_threatened = ranged_shot && is_point_threatened_by_melee(fx, fz, u);
                if (shot_threatened) {
                    score -= pw.threatened_penalty;
                } else if (w->max_range >= 2 && fdist > FE5E_MELEE_INTERACT_REACH) {
                    score += pw.standoff_bonus;
                }

                /* BG3 Per-Vantage High Ground (+2) / Low Ground (-2) hunting for ranged attack rolls! */
                if (u->height_fn && ranged_shot && !w->is_save_spell) {
                    float fy = u->height_fn(u->height_ctx, fx, fz);
                    int8_t elev = fe5e_compute_elevation_mod(fy, t->wy, true);
                    if (elev > 0)      score += pw.high_ground_bonus;
                    else if (elev < 0) score -= pw.low_ground_penalty;
                }

                /* BG3 Melee Pinning: Vanguard/Bulwark/Skirmisher love locking down player Archers/Mages! */
                if (has_melee && pw.pin_ranged_bonus > 0.0f) {
                    int pinned = count_pinned_ranged_targets(fx, fz, u);
                    if (pinned > 0) {
                        score += pw.pin_ranged_bonus * (float)((pinned > 2) ? 2 : pinned);
                    }
                }

                /* BG3 Opportunity Attack avoidance with Lethal-OA Survival Scaling:
                 * Healthy units may boldly risk a non-lethal OA to confirm a kill on a backliner,
                 * but critically wounded units (hp <= expected OA dmg) heavily avoid suicide OAs! */
                int oa_exp_dmg = 0;
                int n_oa = count_path_oa_provocations(u, &cand_trail, reactors, reactor_avg_dmg, num_reactors, &oa_exp_dmg);
                bool lethal_oa_risk = (n_oa > 0 && u->hp > 0 && oa_exp_dmg >= u->hp);
                if (n_oa > 0) {
                    score -= pw.oa_penalty * (float)n_oa;
                    if (lethal_oa_risk) {
                        /* Expected to die to the OA BEFORE ever reaching the target! */
                        score -= 140.0f;
                    } else if (u->hp > 0 && oa_exp_dmg * 2 >= u->hp) {
                        /* Heavy (>50% current HP) OA chunk: requires a real kill or high-value payoff */
                        score -= 22.0f;
                    }
                }

                /* Defensive cover & movement efficiency tie-breaker */
                float tmult = ai_query_terrain(u->terrain_fn, u->terrain_ctx, fx, fz);
                if (tmult >= 1.99f) score += pw.terrain_cover_bonus;
                score -= cand_trail.spent_units * pw.move_cost_penalty;

                if (!found_attack || score > best_score) {
                    found_attack         = true;
                    best_attack_is_clean = (!shot_threatened && n_oa == 0);
                    best_attack_is_kill  = (likely_kill && !lethal_oa_risk);
                    best_score           = score;
                    best_plan.kind               = FE5E_AI_PLAN_ATTACK;
                    best_plan.target_ptr         = t->unit_ptr;
                    best_plan.weapon_slot        = w->slot;
                    best_plan.used_dash          = false;
                    best_plan.used_disengage     = false;
                    best_plan.used_kite          = false;
                    best_plan.dest_wx            = fx;
                    best_plan.dest_wz            = fz;
                    best_plan.attack_euclid_dist = fdist;
                    best_plan.attack_eff_range   = feff;
                    best_plan.trail              = cand_trail;
                }
            }
        }
    }

    /* ========================================================================
     * Phase 1b: BG3 Proactive AI Disengage (Escape Melee Threat with 0 OA!)
     *   - Marksman / Arcanist / Support pinned inside melee without a clean shot
     *   - Master-Class ranged unit (actions_left >= 2): Disengage -> back off -> 2nd Action clean shot!
     *   - Badly wounded Skirmisher (HP <= 45%) pinned by an OA reactor
     * ======================================================================== */
    if (u->allow_disengage && !u->is_disengaged && mov >= 1.25f && pw.disengage_urgency > 0.0f &&
        is_point_threatened_by_melee(u->start_wx, u->start_wz, u) &&
        is_point_threatened_by_oa_reactor(u->start_wx, u->start_wz, reactors, num_reactors)) {
        float hp_ratio = (u->max_hp > 0) ? ((float)u->hp / (float)u->max_hp) : 1.0f;
        bool want_disengage = false;

        if (u->actions_left >= 2 && pw.disengage_urgency >= 0.85f &&
            (!found_attack || !best_attack_is_clean)) {
            /* Master-Class Archer/Mage: spend 1st Action on Disengage -> shoot cleanly with 2nd Action! */
            want_disengage = true;
        } else if (pw.disengage_urgency >= 0.85f) {
            /* 1-Action Marksman / Arcanist / Support: escape unless we have a clean non-DIS shot or kill */
            if (!found_attack || (!best_attack_is_clean && !best_attack_is_kill)) {
                want_disengage = true;
            }
        } else if (hp_ratio <= 0.45f && (!found_attack || !best_attack_is_kill)) {
            /* Critically injured Skirmisher disengages to survive */
            want_disengage = true;
        }

        if (want_disengage) {
            bool keep_shot = (u->actions_left >= 2);
            Fe5eGhostState dis_trail;
            if (plan_safe_reposition_move(u, &nav, &pw, reactors, num_reactors, mov, true, keep_shot, 1.0f, &dis_trail, NULL)) {
                /* For 2-action Master Class, ensure we actually keep a target in ranged reach (or escape if no attack) */
                if (!keep_shot || !found_attack || spot_can_ranged_attack_any_target(dis_trail.ghost_x, dis_trail.ghost_z, u)) {
                    out_plan->kind           = FE5E_AI_PLAN_DISENGAGE;
                    out_plan->used_disengage = true;
                    out_plan->dest_wx        = dis_trail.ghost_x;
                    out_plan->dest_wz        = dis_trail.ghost_z;
                    out_plan->trail          = dis_trail;
                    return true;
                }
            }
        }
    }

    if (found_attack) {
        *out_plan = best_plan;
        return true;
    }

    /* ========================================================================
     * Phase 2: Continuous Pursuit & Smart BG3 Dash (No Attack in Range)
     * ======================================================================== */
    if (!u->allow_move_without_attack || mov <= 0.10f) {
        return false;
    }

    int max_wpn_rng = 1;
    for (int wi = 0; wi < u->num_weapons; ++wi) {
        if (u->weapons[wi].max_range > max_wpn_rng) {
            max_wpn_rng = u->weapons[wi].max_range;
        }
    }

    /* Find the nearest reachable hostile by continuous weighted Dijkstra nav cost */
    int   best_ti      = -1;
    int   best_node    = -1;
    float best_path_d  = FE5E_NAV_INF;
    float best_goal_x  = u->start_wx;
    float best_goal_z  = u->start_wz;

    bool has_upright_target = false;
    for (int ti = 0; ti < u->num_targets; ++ti) {
        if (!u->targets[ti].is_downed) { has_upright_target = true; break; }
    }

    for (int ti = 0; ti < u->num_targets; ++ti) {
        const Fe5eAiTarget *t = &u->targets[ti];
        if (t->is_downed && (u->downed_ai_mode == 2 || (u->downed_ai_mode == 0 && has_upright_target))) {
            continue;
        }
        /* Probe nav nodes around target at melee stand-off radius ~1.0u */
        int ix0 = (int)floorf((t->wx - 1.50f - nav.origin_x) / FE5E_NAV_STEP);
        int ix1 = (int)ceilf ((t->wx + 1.50f - nav.origin_x) / FE5E_NAV_STEP);
        int iz0 = (int)floorf((t->wz - 1.50f - nav.origin_z) / FE5E_NAV_STEP);
        int iz1 = (int)ceilf ((t->wz + 1.50f - nav.origin_z) / FE5E_NAV_STEP);
        if (ix0 < 0) ix0 = 0;
        if (ix1 >= nav.w) ix1 = nav.w - 1;
        if (iz0 < 0) iz0 = 0;
        if (iz1 >= nav.h) iz1 = nav.h - 1;

        for (int iz = iz0; iz <= iz1; ++iz) {
            for (int ix = ix0; ix <= ix1; ++ix) {
                int idx = iz * nav.w + ix;
                if (g_nav_dist[idx] >= best_path_d) continue;
                float nx, nz;
                nav_node_world(&nav, idx, &nx, &nz);
                float dt = ai_dist2d(nx, nz, t->wx, t->wz);
                if (dt >= FE5E_UNIT_MIN_SEP && dt <= 1.65f) {
                    best_path_d = g_nav_dist[idx];
                    best_ti     = ti;
                    best_node   = idx;
                    best_goal_x = nx;
                    best_goal_z = nz;
                }
            }
        }
    }

    /* If walls/units completely sealed off immediate surroundings of all targets,
     * walk toward the reachable nav node closest in Euclidean distance to any target */
    if (best_ti < 0) {
        float best_euclid = 1e9f;
        int total = nav.w * nav.h;
        for (int ti = 0; ti < u->num_targets; ++ti) {
            const Fe5eAiTarget *t = &u->targets[ti];
            if (t->is_downed && (u->downed_ai_mode == 2 || (u->downed_ai_mode == 0 && has_upright_target))) {
                continue;
            }
            for (int i = 0; i < total; ++i) {
                if (g_nav_dist[i] >= FE5E_NAV_INF * 0.5f) continue;
                float nx, nz;
                nav_node_world(&nav, i, &nx, &nz);
                float d = ai_dist2d(nx, nz, t->wx, t->wz);
                if (d < best_euclid) {
                    best_euclid = d;
                    best_ti     = ti;
                    best_node   = i;
                    best_goal_x = nx;
                    best_goal_z = nz;
                    best_path_d = g_nav_dist[i];
                }
            }
        }
    }

    if (best_ti < 0 || best_node < 0) return false;

    /* Decide smart BG3 AI Dash (2x continuous Mov sprint!) */
    bool want_dash = false;
    if (u->allow_dash) {
        float dist_to_t = ai_dist2d(u->start_wx, u->start_wz, u->targets[best_ti].wx, u->targets[best_ti].wz);
        float eff_dist  = (best_path_d < FE5E_NAV_INF * 0.5f && best_path_d > dist_to_t) ? best_path_d : dist_to_t;
        want_dash = fe5e_ai_should_dash(
            (int)roundf(mov),
            (int)ceilf(eff_dist),
            max_wpn_rng,
            u->hp,
            u->max_hp,
            u->num_weapons > 0
        );
    }

    float eff_budget = want_dash ? (mov * 2.0f) : mov;

    /* Aim cleanly at target with a natural 0.95u stop buffer (never walking into their body disc) */
    const Fe5eAiTarget *pt = &u->targets[best_ti];
    float direct_to_t = ai_dist2d(u->start_wx, u->start_wz, pt->wx, pt->wz);
    float aim_x = best_goal_x;
    float aim_z = best_goal_z;
    if (direct_to_t > 1.0f) {
        float sx = pt->wx + ((u->start_wx - pt->wx) / direct_to_t) * 0.95f;
        float sz = pt->wz + ((u->start_wz - pt->wz) / direct_to_t) * 0.95f;
        if (ai_segment_cost(&nav, u->start_wx, u->start_wz, sx, sz) >= 0.0f) {
            aim_x = sx;
            aim_z = sz;
        }
    }

    Fe5eGhostState move_trail;
    if (!nav_reconstruct_smooth_trail(&nav, aim_x, aim_z, eff_budget, true, &move_trail)) {
        return false;
    }
    trim_trail_tip_until_clear(&nav, &move_trail);

    if (fe5e_ghost_total_arc_len(&move_trail) < 0.08f) {
        return false; /* Couldn't advance meaningfully */
    }

    /* Only mark used_dash if the unit actually moved farther than normal 1x mov_budget! */
    if (want_dash && move_trail.spent_units <= mov + 0.15f) {
        want_dash = false;
    }

    out_plan->kind               = FE5E_AI_PLAN_MOVE;
    out_plan->target_ptr         = pt->unit_ptr;
    out_plan->weapon_slot        = -1;
    out_plan->used_dash          = want_dash;
    out_plan->dest_wx            = move_trail.ghost_x;
    out_plan->dest_wz            = move_trail.ghost_z;
    out_plan->attack_euclid_dist = 0.0f;
    out_plan->attack_eff_range   = 0;
    out_plan->trail              = move_trail;
    return true;
}
