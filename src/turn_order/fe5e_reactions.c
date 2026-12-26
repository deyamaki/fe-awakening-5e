#include "fe5e_reactions.h"

#include <math.h>
#include <string.h>

void fe5e_reactions_reset_all(Fe5eReactionTable *tbl) {
    if (!tbl) return;
    memset(tbl, 0, sizeof(*tbl));
}

void fe5e_reactions_refresh_all(Fe5eReactionTable *tbl) {
    if (!tbl) return;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        tbl->entries[i].reactions_left = 1u;
    }
}

void fe5e_reactions_refresh_unit(Fe5eReactionTable *tbl, uint32_t unit_ptr) {
    if (!tbl || unit_ptr == 0u) return;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        if (tbl->entries[i].unit_ptr == unit_ptr) {
            tbl->entries[i].reactions_left = 1u;
            return;
        }
    }
    if (tbl->count < FE5E_MAX_REACTION_UNITS) {
        tbl->entries[tbl->count].unit_ptr       = unit_ptr;
        tbl->entries[tbl->count].reactions_left = 1u;
        tbl->count++;
    }
}

void fe5e_reactions_clear_unit(Fe5eReactionTable *tbl, uint32_t unit_ptr) {
    if (!tbl || unit_ptr == 0u) return;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        if (tbl->entries[i].unit_ptr == unit_ptr) {
            tbl->entries[i] = tbl->entries[tbl->count - 1u];
            tbl->count--;
            return;
        }
    }
}

bool fe5e_reactions_has(const Fe5eReactionTable *tbl, uint32_t unit_ptr) {
    if (!tbl || unit_ptr == 0u) return false;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        if (tbl->entries[i].unit_ptr == unit_ptr) {
            return tbl->entries[i].reactions_left > 0u;
        }
    }
    /* Unseen live unit defaults to having its 1 Reaction ready */
    return true;
}

bool fe5e_reactions_spend(Fe5eReactionTable *tbl, uint32_t unit_ptr) {
    if (!tbl || unit_ptr == 0u) return false;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        if (tbl->entries[i].unit_ptr == unit_ptr) {
            if (tbl->entries[i].reactions_left == 0u) return false;
            tbl->entries[i].reactions_left--;
            return true;
        }
    }
    if (tbl->count < FE5E_MAX_REACTION_UNITS) {
        tbl->entries[tbl->count].unit_ptr       = unit_ptr;
        tbl->entries[tbl->count].reactions_left = 0u;
        tbl->count++;
        return true;
    }
    return false;
}

float fe5e_reactions_weapon_reach(uint8_t weapon_type, int min_range, int max_range) {
    (void)max_range;
    /* Pure 5e / BG3 rule: Opportunity Attacks require a melee-capable weapon!
     * Awakening ItemData+0x18 weapon types:
     *   0=Sword, 1=Lance, 2=Axe, 3=Bow, 4=Tome, 5=Staff, 6=Dragonstone/Breath, 7=Beaststone, 8=Monster Claws */
    if (min_range != 1) return 0.0f;
    if (weapon_type == 0u || weapon_type == 1u || weapon_type == 2u ||
        weapon_type == 6u || weapon_type == 7u || weapon_type == 8u) {
        return FE5E_REACH_MELEE_STD;
    }
    return 0.0f;
}

bool fe5e_reactions_are_hostile(uint8_t fac_a, uint8_t fac_b) {
    /* Player (0) & Ally (2) vs Enemy (1) */
    bool a_enemy = (fac_a == 1u);
    bool b_enemy = (fac_b == 1u);
    return a_enemy != b_enemy;
}

int fe5e_reactions_decode_mind_path(
    int start_x,
    int start_z,
    const uint8_t *dir_bytes,
    int max_bytes,
    Fe5eVec2 *out_pts,
    int max_pts
) {
    if (!out_pts || max_pts <= 0) return 0;
    int x = start_x;
    int z = start_z;
    int n = 0;
    out_pts[n].x = (float)x + 0.5f;
    out_pts[n].z = (float)z + 0.5f;
    n++;

    if (!dir_bytes || max_bytes <= 0) return n;
    for (int i = 0; i < max_bytes && n < max_pts; ++i) {
        uint8_t b = dir_bytes[i];
        if ((b & 0x80u) != 0u || b == 0u) break;
        int dx = 0, dz = 0;
        if ((b & 0x01u) != 0u) dx -= 1;
        if ((b & 0x02u) != 0u) dx += 1;
        if ((b & 0x04u) != 0u) dz += 1;
        if ((b & 0x08u) != 0u) dz -= 1;
        if (dx == 0 && dz == 0) break;
        x += dx;
        z += dz;
        out_pts[n].x = (float)x + 0.5f;
        out_pts[n].z = (float)z + 0.5f;
        n++;
    }
    return n;
}

/*
 * Check if continuous segment A -> B exits circle (cx, cz, r).
 * Returns true if the segment enters or starts inside the circle (d_min <= r)
 * AND ends strictly outside (d_end > r + eps), computing the exact boundary
 * exit parameter t_exit in [0, 1].
 */
static bool segment_exits_circle(
    Fe5eVec2 a,
    Fe5eVec2 b,
    float cx,
    float cz,
    float r,
    float *out_t,
    float *out_ex,
    float *out_ez
) {
    const float eps = 0.02f;
    float vx = b.x - a.x;
    float vz = b.z - a.z;
    float seg_len_sq = vx * vx + vz * vz;
    if (seg_len_sq < 1e-6f) return false;

    float end_dx = b.x - cx;
    float end_dz = b.z - cz;
    float r_out = r + eps;
    if (end_dx * end_dx + end_dz * end_dz <= r_out * r_out) {
        return false; /* Segment ends inside (or on) melee reach -> no exit! */
    }

    /* Closest point on segment [0, 1] to circle center O */
    float ax = a.x - cx;
    float az = a.z - cz;
    float t_closest = -(ax * vx + az * vz) / seg_len_sq;
    if (t_closest < 0.0f) t_closest = 0.0f;
    if (t_closest > 1.0f) t_closest = 1.0f;

    float px = ax + t_closest * vx;
    float pz = az + t_closest * vz;
    float dmin_sq = px * px + pz * pz;
    if (dmin_sq > r * r) {
        return false; /* Never entered melee reach on this segment */
    }

    /* Exact exit intersection along segment in [t_closest, 1]:
     * |a - c + t * v|^2 = r^2 -> seg_len_sq * t^2 + 2*(a-c).v * t + |a-c|^2 - r^2 = 0 */
    float half_b = ax * vx + az * vz;
    float c_term = (ax * ax + az * az) - r * r;
    float disc = half_b * half_b - seg_len_sq * c_term;
    float t_exit = t_closest;
    if (disc >= 0.0f) {
        t_exit = (-half_b + sqrtf(disc)) / seg_len_sq;
        if (t_exit < t_closest) t_exit = t_closest;
        if (t_exit > 1.0f) t_exit = 1.0f;
    }

    if (out_t)  *out_t  = t_exit;
    if (out_ex) *out_ex = a.x + t_exit * vx;
    if (out_ez) *out_ez = a.z + t_exit * vz;
    return true;
}

int fe5e_reactions_find_oa_triggers(
    const Fe5eVec2 *waypoints,
    int num_waypoints,
    uint8_t mover_faction,
    bool mover_disengaged,
    const Fe5eReactorCandidate *candidates,
    int num_candidates,
    Fe5eOaTrigger *out_triggers,
    int max_triggers
) {
    if (!waypoints || num_waypoints < 2 || mover_disengaged ||
        !candidates || num_candidates <= 0 || !out_triggers || max_triggers <= 0) {
        return 0;
    }

    int count = 0;
    const float exit_eps = 0.02f;
    for (int c = 0; c < num_candidates && count < max_triggers; ++c) {
        const Fe5eReactorCandidate *cand = &candidates[c];
        if (cand->unit_ptr == 0u || !cand->has_reaction || !cand->is_combat_active) continue;
        if (cand->reach_radius <= 0.0f) continue;
        if (!fe5e_reactions_are_hostile(mover_faction, cand->faction)) continue;

        /* Track continuous inside-reach state across all polyline segments so densely sampled
         * trails (0.14u steps) can NEVER slip through the [r, r + exit_eps] boundary band! */
        bool was_inside = false;
        float start_dx = waypoints[0].x - cand->wx;
        float start_dz = waypoints[0].z - cand->wz;
        if (start_dx * start_dx + start_dz * start_dz <= cand->reach_radius * cand->reach_radius) {
            was_inside = true;
        }

        /* Find the FIRST segment along the continuous polyline where the mover exits this candidate's reach */
        for (int i = 0; i < num_waypoints - 1; ++i) {
            float t_seg = 0.0f, ex = 0.0f, ez = 0.0f;
            if (segment_exits_circle(waypoints[i], waypoints[i + 1],
                                     cand->wx, cand->wz, cand->reach_radius,
                                     &t_seg, &ex, &ez)) {
                out_triggers[count].reactor_ptr  = cand->unit_ptr;
                out_triggers[count].exit_x       = ex;
                out_triggers[count].exit_z       = ez;
                out_triggers[count].path_t       = (float)i + t_seg;
                out_triggers[count].exit_seg_idx = i;
                count++;
                break; /* Each reactor can trigger at most once (1 Reaction/round) */
            }

            /* Update was_inside if this segment touched the reach circle */
            float vx = waypoints[i + 1].x - waypoints[i].x;
            float vz = waypoints[i + 1].z - waypoints[i].z;
            float len_sq = vx * vx + vz * vz;
            float ax = waypoints[i].x - cand->wx;
            float az = waypoints[i].z - cand->wz;
            float tc = (len_sq > 1e-6f) ? (-(ax * vx + az * vz) / len_sq) : 0.0f;
            if (tc < 0.0f) tc = 0.0f;
            if (tc > 1.0f) tc = 1.0f;
            float px = ax + tc * vx;
            float pz = az + tc * vz;
            if (px * px + pz * pz <= cand->reach_radius * cand->reach_radius) {
                was_inside = true;
            }

            /* If previously inside and now clearly outside r + exit_eps, fire the OA cleanly! */
            float edx = waypoints[i + 1].x - cand->wx;
            float edz = waypoints[i + 1].z - cand->wz;
            float r_out = cand->reach_radius + exit_eps;
            if (was_inside && (edx * edx + edz * edz > r_out * r_out)) {
                out_triggers[count].reactor_ptr  = cand->unit_ptr;
                out_triggers[count].exit_x       = waypoints[i].x;
                out_triggers[count].exit_z       = waypoints[i].z;
                out_triggers[count].path_t       = (float)i;
                out_triggers[count].exit_seg_idx = i;
                count++;
                break;
            }
        }
    }

    /* Sort chronologically by path_t (stable insertion sort) */
    for (int i = 1; i < count; ++i) {
        Fe5eOaTrigger key = out_triggers[i];
        int j = i;
        while (j > 0 && out_triggers[j - 1].path_t > key.path_t) {
            out_triggers[j] = out_triggers[j - 1];
            j--;
        }
        out_triggers[j] = key;
    }

    return count;
}

bool fe5e_reactions_is_unit_threatened(
    float unit_wx,
    float unit_wz,
    uint8_t unit_faction,
    const Fe5eReactorCandidate *candidates,
    int num_candidates
) {
    if (!candidates || num_candidates <= 0) return false;
    for (int i = 0; i < num_candidates; ++i) {
        const Fe5eReactorCandidate *c = &candidates[i];
        if (c->unit_ptr == 0u || !c->is_combat_active || c->reach_radius <= 0.0f) continue;
        if (!fe5e_reactions_are_hostile(unit_faction, c->faction)) continue;
        float dx = unit_wx - c->wx;
        float dz = unit_wz - c->wz;
        if (dx * dx + dz * dz <= c->reach_radius * c->reach_radius) {
            return true;
        }
    }
    return false;
}

bool fe5e_reactions_is_ranged_attack(
    uint8_t weapon_type,
    float atk_wx,
    float atk_wz,
    float def_wx,
    float def_wz
) {
    /* Bows (3) and Tomes (4, ranged spell attacks) are always ranged attacks in BG3/5e
     * (Spell Saving Throws bypass attack rolls separately and are unaffected by Threatened). */
    if (weapon_type == 3u || weapon_type == 4u) return true;
    /* Thrown melee weapons (Javelin, Hand Axe, Levin Sword) attacking beyond melee reach are ranged! */
    float dx = def_wx - atk_wx;
    float dz = def_wz - atk_wz;
    return (dx * dx + dz * dz) > (FE5E_REACH_MELEE_STD * FE5E_REACH_MELEE_STD);
}

void fe5e_oa_seq_reset(Fe5eOaBattleSeq *seq) {
    if (!seq) return;
    memset(seq, 0, sizeof(*seq));
}

bool fe5e_oa_seq_start(
    Fe5eOaBattleSeq *seq,
    uint32_t mover_ptr,
    uint32_t proc_ptr,
    const Fe5eOaTrigger *trigs,
    int num_trigs
) {
    if (!seq || mover_ptr == 0u || !trigs || num_trigs <= 0) return false;
    fe5e_oa_seq_reset(seq);
    if (num_trigs > FE5E_MAX_OA_TRIGGERS) num_trigs = FE5E_MAX_OA_TRIGGERS;
    seq->active    = true;
    seq->mover_ptr = mover_ptr;
    seq->proc_ptr  = proc_ptr;
    seq->num_trigs = num_trigs;
    seq->next_trig = 0;
    memcpy(seq->trigs, trigs, (size_t)num_trigs * sizeof(Fe5eOaTrigger));
    return true;
}

bool fe5e_oa_seq_next_trigger(
    Fe5eOaBattleSeq *seq,
    uint8_t mover_cur_hp,
    Fe5eOaTrigger *out_trig
) {
    if (!seq || !seq->active) return false;
    if (mover_cur_hp == 0u || seq->next_trig >= seq->num_trigs) {
        seq->in_oa_battle = false;
        return false;
    }
    Fe5eOaTrigger t = seq->trigs[seq->next_trig++];
    seq->in_oa_battle  = true;
    seq->cur_reactor   = t.reactor_ptr;
    seq->cur_hp_before = mover_cur_hp;
    if (out_trig) *out_trig = t;
    return true;
}
