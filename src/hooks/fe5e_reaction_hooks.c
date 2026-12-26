#include "recomp.h"
#include "fe5e_debug.h"
#include "fe5e_downed.h"
#include "fe5e_log.h"
#include "fe5e_reactions.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Verified Awakening MapInfo & UnitPool globals */
#define FE_MAP_INFO_PTR_ADDR    0x004D1120u /* MapInfo* (+0x0C=MapMind*, +0x20=MapRender*) */
#define FE_UNIT_POOL_PTR_ADDR   0x004D1104u /* UnitPool* (faction 0/1/2 linked lists, stride 0x0C) */

/* Native Awakening helper functions */
extern void __orig_f_00198138(Context *ctx); /* MapSeqBattle::SpreadPairUpStance */
extern void __orig_f_002CB4E8(Context *ctx); /* MapBattle::Init */
extern void f_002F5594(Context *ctx); /* ItemSlot::GetItemData(unit_item_slot_ptr) -> ItemData* */
extern void f_002E6CC8(Context *ctx); /* Unit::CanEquipWeapon(unit, item_data, flags) -> int */
extern void f_002F3AC0(Context *ctx); /* Unit::GetMaxHp(unit, flags) -> int */
extern void f_002EBEC8(Context *ctx); /* MapMind::GetUnit(mind) -> Unit* */

/* Mod subsystem bridges */
extern bool fe5e_actions_is_disengaged(uint32_t unit_ptr);
extern bool fe5e_initiative_is_unit_in_queue(uint32_t unit_ptr);
extern void fe5e_hud_push_action_toast(uint32_t unit_ptr, const char *label, uint32_t rgba, bool is_ai);
extern void fe5e_camera_set_unit_facing_delta(uint32_t unit_ptr, int dx, int dz);
extern bool fe5e_free_move_is_ghost_active(void);
extern int  fe5e_free_move_get_preview_trail(uint32_t *out_unit, Fe5eVec2 *out_pts, int max_pts);
extern bool fe5e_free_move_get_unit_world_pos(Context *ctx, uint32_t unit_ptr, float *out_wx, float *out_wz);
extern void fe5e_free_move_set_visual_world_pos(Context *ctx, uint32_t unit_ptr, float wx, float wz);
extern bool fe5e_free_move_pick_logical_tile_at(Context *ctx, uint32_t unit_ptr, float wx, float wz, int8_t *out_tx, int8_t *out_tz);
extern void f_002F712C(Context *ctx); /* MapGrid::Rebuild(grid) */

static Fe5eReactionTable g_reactions;
static Fe5eOaBattleSeq   g_oa_seq;
static uint32_t          g_cb4e8_proc = 0u;

/* Snapshot of the Player's last confirmed MapMove path (captured in f_00177ED4 right on A-confirm)
 * so MapSeqMind::Dispatch (f_0016040C) always has the exact polyline even if the Command Menu clears MapMove. */
typedef struct Fe5eCapturedMovePath {
    bool     valid;
    uint32_t unit_ptr;
    int      sx;
    int      sy;
    int      dx;
    int      dy;
    uint8_t  dir_bytes[FE5E_MAX_GRID_MOVE_BYTES];
} Fe5eCapturedMovePath;

static Fe5eCapturedMovePath g_captured_move;

static bool rct_readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages || len == 0u) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    return ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static bool rct_writable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x004B6000u || !ctx || len == 0u || (addr + len - 1u) < addr) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    if (ctx->write_pages && ctx->write_pages[p0] != NULL && ctx->write_pages[p1] != NULL) {
        return true;
    }
    return ctx->read_pages && ctx->host != NULL &&
           ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static uint8_t  rd8(Context *ctx, uint32_t a)  { return rct_readable(ctx, a, 1u) ? mem_read8(ctx, a)  : 0u; }
static uint16_t rd16(Context *ctx, uint32_t a) { return rct_readable(ctx, a, 2u) ? mem_read16(ctx, a) : 0u; }
static uint32_t rd32(Context *ctx, uint32_t a) { return rct_readable(ctx, a, 4u) ? mem_read32(ctx, a) : 0u; }
static void     wr8(Context *ctx, uint32_t a, uint8_t v)   { if (rct_writable(ctx, a, 1u)) mem_write8(ctx, a, v); }
static void     wr32(Context *ctx, uint32_t a, uint32_t v) { if (rct_writable(ctx, a, 4u)) mem_write32(ctx, a, v); }

static float    u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static uint32_t rct_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static uint32_t rct_call_guest(
    Context *ctx,
    uint32_t addr,
    void (*fn)(Context *),
    uint32_t r0,
    uint32_t r1,
    uint32_t r2
) {
    uint32_t sr[16];
    uint32_t svfp[16];
    memcpy(sr, ctx->r, sizeof(sr));
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v, sthumb = ctx->thumb;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->thumb  = 0u;
    ctx->r[0]   = r0;
    ctx->r[1]   = r1;
    ctx->r[2]   = r2;
    ctx->r[14]  = 0u;
    ctx->r[15]  = addr;
    fn(ctx);
    uint32_t ret = ctx->r[0];

    memcpy(ctx->r, sr, sizeof(sr));
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv; ctx->thumb = sthumb;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
    return ret;
}

static uint8_t get_unit_faction(Context *ctx, uint32_t u) {
    uint32_t fp = rd32(ctx, u + 0x6Cu);
    return (fp >= 0x00100000u) ? rd8(ctx, fp + 0x08u) : 0xFFu;
}

/*
 * Find unit's currently equipped weapon ItemData* (first equippable weapon slot, matching Awakening).
 * Optionally requires melee reach (min_range == 1 & melee weapon type) for Opportunity Attacks!
 * When out_slot != NULL, writes the exact inventory slot index [0..4] (or -1 if none).
 */
static uint32_t find_unit_weapon_data_ex(
    Context *ctx,
    uint32_t u,
    bool require_melee,
    uint16_t *out_item_id,
    int *out_slot
) {
    if (out_item_id) *out_item_id = 0u;
    if (out_slot)    *out_slot    = -1;
    for (int slot = 0; slot < 5; ++slot) {
        uint32_t slot_ptr = u + 0xA0u + (uint32_t)slot * 4u;
        uint16_t iid = rd16(ctx, slot_ptr);
        if (iid == 0u) continue;
        uint32_t idata = rct_call_guest(ctx, 0x002F5594u, f_002F5594, slot_ptr, 0u, 0u);
        if (idata < 0x00100000u) continue;
        if (rct_call_guest(ctx, 0x002E6CC8u, f_002E6CC8, u, idata, 0u) == 0u) continue;
        if (require_melee) {
            uint8_t wtype = rd8(ctx, idata + 0x18u);
            /* Verified ItemData layout: +0x20=Mt, +0x21=Hit, +0x22=Crit, +0x23=MinRange, +0x24=MaxRange */
            int min_rng   = (int)rd8(ctx, idata + 0x23u);
            int max_rng   = (int)rd8(ctx, idata + 0x24u);
            if (fe5e_reactions_weapon_reach(wtype, min_rng, max_rng) <= 0.0f) {
                /* Awakening's equipped weapon is always the FIRST equippable weapon in inventory;
                 * if the unit is currently holding a Bow/Tome/Staff, they do NOT have a melee weapon drawn! */
                return 0u;
            }
        }
        if (out_item_id) *out_item_id = iid;
        if (out_slot)    *out_slot    = slot;
        return idata;
    }
    return 0u;
}

static float get_unit_melee_reach(Context *ctx, uint32_t u) {
    uint16_t iid = 0u;
    uint32_t idata = find_unit_weapon_data_ex(ctx, u, true, &iid, NULL);
    if (idata < 0x00100000u) return 0.0f;
    uint8_t wtype = rd8(ctx, idata + 0x18u);
    int min_rng   = (int)rd8(ctx, idata + 0x23u);
    int max_rng   = (int)rd8(ctx, idata + 0x24u);
    float reach = fe5e_reactions_weapon_reach(wtype, min_rng, max_rng);
    /* Future-proof: weapons with FE5E_WPROP_REACH can threaten 10 ft (2.15f) once enabled */
    return reach;
}

static void read_unit_world_pos(Context *ctx, uint32_t u, float *out_x, float *out_z) {
    if (fe5e_free_move_get_unit_world_pos(ctx, u, out_x, out_z)) {
        return;
    }
    uint32_t actor = rd32(ctx, u + 0x7Cu);
    if (actor >= 0x00100000u && rct_readable(ctx, actor + 0x04u, 12u)) {
        float wx = u2f(mem_read32(ctx, actor + 0x04u));
        float wz = u2f(mem_read32(ctx, actor + 0x0Cu));
        if (wx > -10.0f && wx < 64.0f && wz > -10.0f && wz < 64.0f) {
            if (out_x) *out_x = wx;
            if (out_z) *out_z = wz;
            return;
        }
    }
    int8_t ux = (int8_t)rd8(ctx, u + 0x90u);
    int8_t uy = (int8_t)rd8(ctx, u + 0x91u);
    if (out_x) *out_x = (float)ux + 0.5f;
    if (out_z) *out_z = (float)uy + 0.5f;
}

static int collect_oa_candidates(
    Context *ctx,
    uint32_t mover_ptr,
    uint8_t mover_fac,
    bool require_reaction,
    bool include_dormant,
    Fe5eReactorCandidate *out,
    int max_out
) {
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return 0;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    bool init_on = (cfg && cfg->enable_5e_initiative != 0);

    int n = 0;
    for (uint32_t fac = 0u; fac < 3u; ++fac) {
        if (!fe5e_reactions_are_hostile(mover_fac, (uint8_t)fac)) continue;
        uint32_t u = rd32(ctx, pool_base + fac * 0x0Cu);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 128 && n < max_out) {
            if (u != mover_ptr) {
                uint32_t fl = rd32(ctx, u + 0x94u);
                uint8_t hp  = rd8(ctx, u + 0x8Fu);
                if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u)) == 0u && !fe5e_downed_is_downed(u)) {
                    bool has_rct = fe5e_reactions_has(&g_reactions, u);
                    bool active  = include_dormant || (!init_on) || (fac == 0u) || fe5e_initiative_is_unit_in_queue(u);
                    if ((!require_reaction || has_rct) && active) {
                        float reach = get_unit_melee_reach(ctx, u);
                        if (reach > 0.0f) {
                            float wx = 0.0f, wz = 0.0f;
                            read_unit_world_pos(ctx, u, &wx, &wz);
                            out[n].unit_ptr         = u;
                            out[n].faction          = (uint8_t)fac;
                            out[n].wx               = wx;
                            out[n].wz               = wz;
                            out[n].reach_radius     = reach;
                            out[n].has_reaction     = has_rct;
                            out[n].is_combat_active = true;
                            n++;
                        }
                    }
                }
            }
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    return n;
}

/* ============================================================================
 * Public Lifecycle & HUD Bridges
 * ============================================================================ */

void fe5e_reactions_on_map_start(void) {
    fe5e_reactions_reset_all(&g_reactions);
    fe5e_oa_seq_reset(&g_oa_seq);
    g_cb4e8_proc = 0u;
    memset(&g_captured_move, 0, sizeof(g_captured_move));
}

bool fe5e_reactions_is_oa_battle_active(void) {
    return g_oa_seq.active && g_oa_seq.in_oa_battle;
}

/* ============================================================================
 * Hook: f_002CB4E8 — MapBattle::Init(battle_proc, battle_info, battle_calc, flags)
 * When an Opportunity Attack MapBattle is active, forces Awakening's fast
 * Overworld Map-Battle ("Animations Off") mode (flags |= 0x01) regardless of
 * the player's global animation setting, and suppresses Boss pre-battle speech
 * (flags &= ~0x2000) while keeping 100% native Hit/Kill EXP & Level-Up screens!
 * Uses persistent static state for 3dsrecomp EXIT_BUDGET/EXIT_SVC yield safety.
 * ============================================================================ */
void f_002CB4E8(Context *ctx) {
    if (ctx->r[15] == 0x002CB4E8u) {
        g_cb4e8_proc = ctx->r[0];
    }

    __orig_f_002CB4E8(ctx);

    if (ctx->exit == EXIT_NONE && g_cb4e8_proc >= 0x00100000u) {
        uint32_t bp = g_cb4e8_proc;
        g_cb4e8_proc = 0u;
        if (g_oa_seq.active && g_oa_seq.in_oa_battle) {
            uint32_t fl = rd32(ctx, bp + 0x38u);
            wr32(ctx, bp + 0x38u, (fl | 0x01u) & ~0x2000u);
        }
    }
}

/* ============================================================================
 * Hook: f_00198138 — MapSeqBattle::SpreadPairUpStance(battle_proc)
 * During an Overworld Map-Battle Opportunity Attack, the mover's MapActor and
 * g_fpos are temporarily placed at the continuous OA exit point while logical
 * Unit+0x90/+0x91 stay at the mover's destination tile (preserving Unit::Kill
 * and MapInfo+0x52 grid cleanup). Vanilla f_00198138 reads Unit+0x90/+0x91
 * directly (bypassing MapActor::CalcWorldPos) and launches a blocking straight-
 * line lerp (f_002CBC3C) toward (dest_tx+0.5, dest_tz+0.5), marching Paired-Up
 * units diagonally across mountains at 0.0625u/frame. Skipping f_00198138
 * during OA battles also leaves bp+0x38 bit 0x100 clear so post-battle rejoin
 * (f_00197A3C) cleanly no-ops too, while keeping reactor lunge (f_00196CD8)
 * and lunge return (f_00199A18) 100% intact.
 * ============================================================================ */
void f_00198138(Context *ctx) {
    if (ctx->r[15] == 0x00198138u && fe5e_reactions_is_oa_battle_active()) {
        ctx->r[15] = ctx->r[14];
        return;
    }
    __orig_f_00198138(ctx);
}

/*
 * Snapshot the live MapMove path (*(*(0x004D1120) + 0x04)) right when the player
 * confirms a destination tile in MapSeqHuman::OnConfirmTile (f_00177ED4).
 * Verified MapMove layout (f_002DAE74 / f_00179334):
 *   +0x00..+0x3F: direction bytes (0x01=-X, 0x02=+X, 0x04=+Z, 0x08=-Z, 0x80=END)
 *   +0x81/+0x82:  start X / Z
 *   +0x83/+0x84:  end X / Z
 */
void fe5e_reactions_capture_move_path(Context *ctx, uint32_t unit_ptr) {
    if (unit_ptr < 0x00100000u) return;
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u) return;
    uint32_t map_move = rd32(ctx, mi + 0x04u);
    if (map_move < 0x00100000u) return;
    uint8_t b0 = rd8(ctx, map_move);
    if ((b0 & 0x80u) != 0u || b0 == 0u) return;

    int sx = (int)(int8_t)rd8(ctx, map_move + 0x81u);
    int sy = (int)(int8_t)rd8(ctx, map_move + 0x82u);
    int dx = (int)(int8_t)rd8(ctx, map_move + 0x83u);
    int dy = (int)(int8_t)rd8(ctx, map_move + 0x84u);
    if (sx < 0 || sx >= 32 || sy < 0 || sy >= 32) return;

    g_captured_move.valid    = true;
    g_captured_move.unit_ptr = unit_ptr;
    g_captured_move.sx       = sx;
    g_captured_move.sy       = sy;
    g_captured_move.dx       = dx;
    g_captured_move.dy       = dy;
    for (int i = 0; i < FE5E_MAX_GRID_MOVE_BYTES; ++i) {
        g_captured_move.dir_bytes[i] = rd8(ctx, map_move + (uint32_t)i);
        if ((g_captured_move.dir_bytes[i] & 0x80u) != 0u) break;
    }
}

void fe5e_reactions_on_new_round(void) {
    fe5e_reactions_refresh_all(&g_reactions);
}

void fe5e_reactions_on_unit_turn_begin(uint32_t unit_ptr) {
    fe5e_reactions_refresh_unit(&g_reactions, unit_ptr);
}

bool fe5e_reactions_unit_has_reaction(uint32_t unit_ptr) {
    if (fe5e_downed_is_downed(unit_ptr)) return false;
    return fe5e_reactions_has(&g_reactions, unit_ptr);
}

/*
 * Read-only live preview for ProcMapRender::Draw (f_001C3850):
 * When the player is hovering a movement path (blue move arrow active), returns
 * every hostile unit pointer that would Opportunity-Attack along that path!
 */
int fe5e_reactions_preview_oa_threats(Context *ctx, uint32_t *out_reactors, int max_out) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_reactions || !out_reactors || max_out <= 0) return 0;

    /* Pillar 3 Free Movement: evaluate OAs directly on the live smooth curved ghost trail! */
    Fe5eVec2 pts[FE5E_MAX_PATH_WAYPOINTS];
    uint32_t u = 0u;
    int npts = fe5e_free_move_get_preview_trail(&u, pts, FE5E_MAX_PATH_WAYPOINTS);
    if (npts > 0) {
        if (u < 0x00100000u || get_unit_faction(ctx, u) != 0u) return 0;
        if (fe5e_actions_is_disengaged(u) || npts < 2) return 0;

        Fe5eReactorCandidate cands[64];
        int nc = collect_oa_candidates(ctx, u, 0u, true, false, cands, 64);
        if (nc <= 0) return 0;

        Fe5eOaTrigger trigs[FE5E_MAX_OA_TRIGGERS];
        int nt = fe5e_reactions_find_oa_triggers(pts, npts, 0u, false, cands, nc, trigs, FE5E_MAX_OA_TRIGGERS);
        if (nt > max_out) nt = max_out;
        for (int i = 0; i < nt; ++i) {
            out_reactors[i] = trigs[i].reactor_ptr;
        }
        return nt;
    }

    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u) return 0;

    /* Check if Awakening's live blue movement arrow (MapRender->arrow[5]) is currently visible */
    uint32_t map_render = rd32(ctx, mi + 0x20u);
    if (map_render < 0x00100000u) return 0;
    uint32_t arrow_obj = rd32(ctx, map_render + 0x14u);
    if (arrow_obj < 0x00100000u) return 0;
    uint32_t arrow_buf = rd32(ctx, arrow_obj);
    if (arrow_buf < 0x00100000u || rd32(ctx, arrow_buf + 0x08u) == 0u) return 0;

    uint32_t mind = rd32(ctx, mi + 0x0Cu);
    if (mind < 0x00100000u) return 0;
    u = rct_call_guest(ctx, 0x002EBEC8u, f_002EBEC8, mind, 0u, 0u);
    if (u < 0x00100000u || get_unit_faction(ctx, u) != 0u) return 0;
    if (fe5e_actions_is_disengaged(u)) return 0;

    /* Awakening's live hovered blue-arrow path lives in MapMove = *(MapInfo + 0x04)! */
    uint32_t map_move = rd32(ctx, mi + 0x04u);
    if (map_move < 0x00100000u) return 0;
    int sx = (int)(int8_t)rd8(ctx, map_move + 0x81u);
    int sy = (int)(int8_t)rd8(ctx, map_move + 0x82u);
    if (sx < 0 || sx >= 32 || sy < 0 || sy >= 32) return 0;

    uint8_t path_bytes[FE5E_MAX_GRID_MOVE_BYTES];
    for (int i = 0; i < FE5E_MAX_GRID_MOVE_BYTES; ++i) {
        path_bytes[i] = rd8(ctx, map_move + (uint32_t)i);
        if ((path_bytes[i] & 0x80u) != 0u) break;
    }

    npts = fe5e_reactions_decode_mind_path(sx, sy, path_bytes, FE5E_MAX_GRID_MOVE_BYTES, pts, FE5E_MAX_PATH_WAYPOINTS);
    if (npts < 2) return 0;

    Fe5eReactorCandidate cands[64];
    int nc = collect_oa_candidates(ctx, u, 0u, true, false, cands, 64);
    if (nc <= 0) return 0;

    Fe5eOaTrigger trigs[FE5E_MAX_OA_TRIGGERS];
    int nt = fe5e_reactions_find_oa_triggers(pts, npts, 0u, false, cands, nc, trigs, FE5E_MAX_OA_TRIGGERS);
    if (nt > max_out) nt = max_out;
    for (int i = 0; i < nt; ++i) {
        out_reactors[i] = trigs[i].reactor_ptr;
    }
    return nt;
}

/*
 * Return 3D ground OA Threat Zones while the player is moving a unit (blue move range or
 * blue move arrow active). Shows nearby active melee hostiles with a ready Reaction, and
 * flags `provoked_by_path = true` on any enemy whose circle the hovered move path exits!
 */
int fe5e_reactions_get_threat_zones(Context *ctx, Fe5eThreatZone *out_zones, int max_out) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_reactions || !out_zones || max_out <= 0) return 0;

    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u) return 0;

    uint32_t map_render = rd32(ctx, mi + 0x20u);
    if (map_render < 0x00100000u) return 0;

    /* Check if player is currently moving/aiming a unit:
     *   arrow_vis: blue move arrow (MapRender+0x14) has vertices
     *   range_vis: blue move range overlay (MapRender+0x00) has vertices */
    uint32_t arrow_obj = rd32(ctx, map_render + 0x14u);
    uint32_t arrow_buf = (arrow_obj >= 0x00100000u) ? rd32(ctx, arrow_obj) : 0u;
    bool arrow_vis     = (arrow_buf >= 0x00100000u && rd32(ctx, arrow_buf + 0x08u) > 0u);

    uint32_t range_obj = rd32(ctx, map_render + 0x00u);
    uint32_t range_buf = (range_obj >= 0x00100000u) ? rd32(ctx, range_obj) : 0u;
    bool range_vis     = (range_buf >= 0x00100000u && rd32(ctx, range_buf + 0x08u) > 0u);
    bool ghost_vis     = fe5e_free_move_is_ghost_active();

    if (!arrow_vis && !range_vis && !ghost_vis) return 0;

    uint32_t mind = rd32(ctx, mi + 0x0Cu);
    if (mind < 0x00100000u) return 0;
    uint32_t u = rct_call_guest(ctx, 0x002EBEC8u, f_002EBEC8, mind, 0u, 0u);
    if (u < 0x00100000u || get_unit_faction(ctx, u) != 0u) return 0;
    /* Disengaged units cannot provoke OAs -> hide threat circles as instant visual feedback! */
    if (fe5e_actions_is_disengaged(u)) return 0;

    float ux = 0.0f, uz = 0.0f;
    read_unit_world_pos(ctx, u, &ux, &uz);
    float ex = ux, ez = uz;

    Fe5eReactorCandidate cands[64];
    int nc = collect_oa_candidates(ctx, u, 0u, true, false, cands, 64);
    if (nc <= 0) return 0;

    /* Compute which enemies are actively provoked by the hovered move arrow / curved ghost trail */
    Fe5eOaTrigger trigs[FE5E_MAX_OA_TRIGGERS];
    int nt = 0;
    if (ghost_vis) {
        Fe5eVec2 gpts[FE5E_MAX_PATH_WAYPOINTS];
        uint32_t gu = 0u;
        int gnpts = fe5e_free_move_get_preview_trail(&gu, gpts, FE5E_MAX_PATH_WAYPOINTS);
        if (gnpts >= 2 && gu == u) {
            ex = gpts[gnpts - 1].x;
            ez = gpts[gnpts - 1].z;
            nt = fe5e_reactions_find_oa_triggers(gpts, gnpts, 0u, false, cands, nc, trigs, FE5E_MAX_OA_TRIGGERS);
        }
    } else if (arrow_vis) {
        uint32_t map_move = rd32(ctx, mi + 0x04u);
        if (map_move >= 0x00100000u) {
            int sx = (int)(int8_t)rd8(ctx, map_move + 0x81u);
            int sy = (int)(int8_t)rd8(ctx, map_move + 0x82u);
            if (sx >= 0 && sx < 32 && sy >= 0 && sy < 32) {
                uint8_t path_bytes[FE5E_MAX_GRID_MOVE_BYTES];
                for (int i = 0; i < FE5E_MAX_GRID_MOVE_BYTES; ++i) {
                    path_bytes[i] = rd8(ctx, map_move + (uint32_t)i);
                    if ((path_bytes[i] & 0x80u) != 0u) break;
                }
                Fe5eVec2 pts[FE5E_MAX_PATH_WAYPOINTS];
                int npts = fe5e_reactions_decode_mind_path(sx, sy, path_bytes, FE5E_MAX_GRID_MOVE_BYTES, pts, FE5E_MAX_PATH_WAYPOINTS);
                if (npts >= 2) {
                    ex = pts[npts - 1].x;
                    ez = pts[npts - 1].z;
                    nt = fe5e_reactions_find_oa_triggers(pts, npts, 0u, false, cands, nc, trigs, FE5E_MAX_OA_TRIGGERS);
                }
            }
        }
    }

    int out_n = 0;
    const float prox_sq = 10.5f * 10.5f;
    for (int i = 0; i < nc && out_n < max_out; ++i) {
        bool provoked = false;
        for (int t = 0; t < nt; ++t) {
            if (trigs[t].reactor_ptr == cands[i].unit_ptr) {
                provoked = true;
                break;
            }
        }
        float d0x = cands[i].wx - ux, d0z = cands[i].wz - uz;
        float d1x = cands[i].wx - ex, d1z = cands[i].wz - ez;
        if (!provoked && (d0x * d0x + d0z * d0z) > prox_sq && (d1x * d1x + d1z * d1z) > prox_sq) {
            continue;
        }

        float wy = 0.0f;
        uint32_t actor = rd32(ctx, cands[i].unit_ptr + 0x7Cu);
        if (actor >= 0x00100000u && rct_readable(ctx, actor + 0x08u, 4u)) {
            wy = u2f(mem_read32(ctx, actor + 0x08u));
        }

        out_zones[out_n].unit_ptr         = cands[i].unit_ptr;
        out_zones[out_n].wx               = cands[i].wx;
        out_zones[out_n].wy               = wy;
        out_zones[out_n].wz               = cands[i].wz;
        out_zones[out_n].radius           = cands[i].reach_radius;
        out_zones[out_n].provoked_by_path = provoked;
        out_n++;
    }
    return out_n;
}

/* Pure BG3 Threatened status check for HUD indicator (unit inside an active melee hostile's reach) */
bool fe5e_reactions_is_unit_currently_threatened(Context *ctx, uint32_t unit_ptr) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_reactions || unit_ptr < 0x00100000u) return false;

    uint8_t fac = get_unit_faction(ctx, unit_ptr);
    if (fac >= 3u) return false;

    float wx = 0.0f, wz = 0.0f;
    read_unit_world_pos(ctx, unit_ptr, &wx, &wz);

    Fe5eReactorCandidate cands[64];
    int nc = collect_oa_candidates(ctx, unit_ptr, fac, false, true, cands, 64);
    return fe5e_reactions_is_unit_threatened(wx, wz, fac, cands, nc);
}

/* Pure BG3 Threatened Disadvantage check for ranged attacks (Bows, Tomes, thrown weapons) */
bool fe5e_reactions_is_attack_threatened(
    Context *ctx,
    uint32_t atk_unit_ptr,
    uint32_t def_unit_ptr,
    uint8_t atk_weapon_type
) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_reactions) return false;
    if (atk_unit_ptr < 0x00100000u || def_unit_ptr < 0x00100000u) return false;

    uint8_t atk_fac = get_unit_faction(ctx, atk_unit_ptr);
    if (atk_fac >= 3u) return false;

    float ax = 0.0f, az = 0.0f, dx = 0.0f, dz = 0.0f;
    read_unit_world_pos(ctx, atk_unit_ptr, &ax, &az);
    read_unit_world_pos(ctx, def_unit_ptr, &dx, &dz);

    if (!fe5e_reactions_is_ranged_attack(atk_weapon_type, ax, az, dx, dz)) {
        return false;
    }

    Fe5eReactorCandidate cands[64];
    int nc = collect_oa_candidates(ctx, atk_unit_ptr, atk_fac, false, true, cands, 64);
    return fe5e_reactions_is_unit_threatened(ax, az, atk_fac, cands, nc);
}

/*
 * Arm the next queued Opportunity Attack as a native Awakening Overworld Map-Battle
 * ("Animations Off" mode, forced via f_002CB4E8 hook) with full native camera pan,
 * floating Map HP bars, actor lunge, hit/crit/miss VFX + SFX + flinch + damage numbers,
 * smooth HP drain, clean death fade/unpair, and native Hit EXP vs. Kill EXP + Level-Up!
 */
static bool prepare_next_oa_map_battle(Context *ctx, uint32_t mind_ptr) {
    uint32_t mover = g_oa_seq.mover_ptr;
    uint32_t proc  = g_oa_seq.proc_ptr;
    if (mover < 0x00100000u || proc < 0x00100000u || mind_ptr < 0x00100000u) return false;

    uint32_t cur_pc       = rd32(ctx, proc + 0x08u);
    uint32_t script_start = rd32(ctx, proc + 0x04u);
    if (cur_pc < 0x00100000u || script_start < 0x00100000u ||
        cur_pc < script_start + 0x14u || rd8(ctx, cur_pc - 0x14u) == 0u) {
        return false;
    }

    uint8_t cur_hp = rd8(ctx, mover + 0x8Fu);
    if (cur_hp == 0u) return false;

    Fe5eOaTrigger trig;
    while (fe5e_oa_seq_next_trigger(&g_oa_seq, cur_hp, &trig)) {
        uint32_t reactor = trig.reactor_ptr;
        if (reactor < 0x00100000u) continue;
        uint8_t r_hp = rd8(ctx, reactor + 0x8Fu);
        uint32_t r_fl = rd32(ctx, reactor + 0x94u);
        if (r_hp == 0u || (r_fl & (0xC0u | 0x20u | 0x04u)) != 0u) continue;

        int melee_slot = -1;
        uint16_t melee_iid = 0u;
        uint32_t idata = find_unit_weapon_data_ex(ctx, reactor, true, &melee_iid, &melee_slot);
        if (idata < 0x00100000u || melee_slot < 0 || melee_slot >= 5) continue;
        if (fe5e_downed_is_downed(reactor)) continue;

        if (!fe5e_reactions_spend(&g_reactions, reactor)) continue;

        /* Turn reactor to face the fleeing mover at the OA exit point */
        float rx = 0.0f, rz = 0.0f;
        read_unit_world_pos(ctx, reactor, &rx, &rz);
        int fdx = (int)roundf(trig.exit_x - rx);
        int fdz = (int)roundf(trig.exit_z - rz);
        if (fdx != 0 || fdz != 0) {
            fe5e_camera_set_unit_facing_delta(reactor, fdx, fdz);
        }

        /* Place mover visually right at the OA exit point (edge of reactor's melee reach)
         * WITHOUT mutating logical Unit+0x90/+0x91 or MapInfo+0x52 occupancy! */
        fe5e_free_move_set_visual_world_pos(ctx, mover, trig.exit_x, trig.exit_z);

        /* Populate MapMind for the native 1-strike Overworld MapBattle (Side 0=reactor, Side 1=mover) */
        wr8(ctx, mind_ptr + 0x00u, rd8(ctx, reactor + 0x8Cu));
        wr8(ctx, mind_ptr + 0x05u, rd8(ctx, reactor + 0x90u));
        wr8(ctx, mind_ptr + 0x06u, rd8(ctx, reactor + 0x91u));
        wr8(ctx, mind_ptr + 0x07u, 3u); /* FE5E_MIND_ATTACK */
        wr8(ctx, mind_ptr + 0x08u, (uint8_t)melee_slot);
        wr8(ctx, mind_ptr + 0x09u, rd8(ctx, mover + 0x8Cu));
        wr8(ctx, mind_ptr + 0x0Au, rd8(ctx, mover + 0x90u));
        wr8(ctx, mind_ptr + 0x0Bu, rd8(ctx, mover + 0x91u));

        /* Rewind MapSeqMind Proc PC by 1 instruction (0x14 bytes) so the Proc VM
         * advances right back to f_0016040C the instant the blocking MapBattle finishes! */
        wr32(ctx, proc + 0x08u, cur_pc - 0x14u);

        uint8_t r_fac = get_unit_faction(ctx, reactor);
        uint8_t m_fac = get_unit_faction(ctx, mover);
        fe5e_hud_push_action_toast(
            reactor,
            "OPP. ATTACK!",
            (r_fac == 0u) ? rct_rgba(0xF0, 0x78, 0xFF, 0xFF) : rct_rgba(0xFF, 0x52, 0x52, 0xFF),
            r_fac != 0u
        );

        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E REACT] OPP. ATTACK! (Overworld MapBattle) 0x%08X -> 0x%08X (slot=%d, item=0x%04X, mover_hp=%u, exit=[%.2f,%.2f])",
            reactor, mover, melee_slot, (unsigned)melee_iid, (unsigned)cur_hp, trig.exit_x, trig.exit_z
        );
        fe5e_trace_json(
            FE5E_CAT_COMBAT, "opportunity_attack_start",
            "\"reactor\":\"0x%08X\",\"mover\":\"0x%08X\",\"reactor_fac\":%u,\"mover_fac\":%u,"
            "\"slot\":%d,\"item_id\":%u,\"hp_before\":%u,\"exit\":[%.2f,%.2f]",
            reactor, mover, (unsigned)r_fac, (unsigned)m_fac,
            melee_slot, (unsigned)melee_iid, (unsigned)cur_hp, trig.exit_x, trig.exit_z
        );
        return true;
    }

    g_oa_seq.in_oa_battle = false;
    return false;
}

bool fe5e_reactions_is_oa_seq_active_for_proc(uint32_t proc_ptr) {
    return g_oa_seq.active && proc_ptr >= 0x00100000u && g_oa_seq.proc_ptr == proc_ptr;
}

/*
 * Unified Opportunity Attack step called from MapSeqMind::Dispatch (f_0016040C):
 *   - On first entry: evaluates continuous movement polyline for OAs. If triggered, saves
 *     MapMind & destination, arms the first Overworld Map-Battle OA, rewinds Proc PC, and returns 1
 *     (caller directly tail-calls f_00199178(ctx) for 100% 3dsrecomp yield/SVC safety!).
 *   - On re-entry after each OA MapBattle finishes: logs result, chains any remaining OAs (returns 1),
 *     or restores mover's MapMind & visual position (or cancels planned action if mover died) and returns 0!
 */
int fe5e_reactions_dispatch_oa_step(
    Context *ctx,
    uint32_t proc_ptr,
    uint32_t mind_ptr,
    uint32_t mover_ptr,
    bool *io_has_fm_trail,
    float *io_fm_spent,
    Fe5eVec2 *io_fm_pts,
    int *io_fm_npts,
    bool *out_mover_killed
) {
    if (out_mover_killed) *out_mover_killed = false;
    if (mind_ptr < 0x00100000u) return 0;

    /* Branch 1: Resuming immediately after an OA Overworld MapBattle completed */
    if (g_oa_seq.active) {
        if (proc_ptr != g_oa_seq.proc_ptr) {
            fe5e_oa_seq_reset(&g_oa_seq);
        } else {
            uint32_t mover    = g_oa_seq.mover_ptr;
            uint32_t reactor  = g_oa_seq.cur_reactor;
            uint8_t  hp_prev  = g_oa_seq.cur_hp_before;
            uint8_t  hp_after = (mover >= 0x00100000u) ? rd8(ctx, mover + 0x8Fu) : 0u;
            uint32_t fl_after = (mover >= 0x00100000u) ? rd32(ctx, mover + 0x94u) : 0x40u;
            bool     dead     = (hp_after == 0u) || ((fl_after & 0x48u) != 0u);
            bool     downed   = (!dead && fe5e_downed_is_downed(mover));

            g_oa_seq.in_oa_battle = false;

            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E REACT] OPP. ATTACK COMPLETE: 0x%08X -> 0x%08X | HP %u->%u (%s)",
                reactor, mover, (unsigned)hp_prev, (unsigned)hp_after,
                dead ? "KILLED" : (hp_after < hp_prev ? "HIT" : "MISS")
            );
            fe5e_trace_json(
                FE5E_CAT_COMBAT, "opportunity_attack",
                "\"reactor\":\"0x%08X\",\"mover\":\"0x%08X\",\"hp_before\":%u,\"hp_after\":%u,"
                "\"damage\":%d,\"hit\":%d,\"killed\":%d,\"mode\":\"map_battle\"",
                reactor, mover, (unsigned)hp_prev, (unsigned)hp_after,
                (hp_after < hp_prev) ? (int)(hp_prev - hp_after) : 0,
                (hp_after < hp_prev) ? 1 : 0,
                dead ? 1 : 0
            );

            /* If mover survived upright and more OAs remain along the path, chain the next Overworld MapBattle! */
            if (!dead && !downed && prepare_next_oa_map_battle(ctx, mind_ptr)) {
                return 1;
            }

            /* All OAs done! Restore mover's original MapMind */
            for (uint32_t k = 0u; k < 64u; ++k) {
                wr8(ctx, mind_ptr + k, g_oa_seq.saved_mind[k]);
            }

            if (dead || downed) {
                /* Mover fell (dead or Downed) during the OA: cancel mover's planned action cleanly! */
                wr8(ctx, mind_ptr + 0x07u, 1u); /* FE5E_MIND_WAIT -> FinishAction cleans up cleanly */
                if (out_mover_killed) *out_mover_killed = true;

                if (downed && !dead && mover >= 0x00100000u) {
                    /* Snap Downed mover's logical tile (Unit+0x90/+0x91, MapMind+0x05/+0x06, MapInfo+0x52)
                     * to where they actually fell (the OA exit spot) instead of leaving it stranded at
                     * their far-away Dash destination (which caused camera & targeting pans to jump there!). */
                    float fall_wx = g_oa_seq.dest_wx, fall_wz = g_oa_seq.dest_wz;
                    read_unit_world_pos(ctx, mover, &fall_wx, &fall_wz);
                    int8_t fall_tx = (int8_t)rd8(ctx, mover + 0x90u);
                    int8_t fall_tz = (int8_t)rd8(ctx, mover + 0x91u);
                    if (fe5e_free_move_pick_logical_tile_at(ctx, mover, fall_wx, fall_wz, &fall_tx, &fall_tz)) {
                        wr8(ctx, mover + 0x90u, (uint8_t)fall_tx);
                        wr8(ctx, mover + 0x91u, (uint8_t)fall_tz);
                        wr8(ctx, mind_ptr + 0x05u, (uint8_t)fall_tx);
                        wr8(ctx, mind_ptr + 0x06u, (uint8_t)fall_tz);
                        fe5e_free_move_set_visual_world_pos(ctx, mover, fall_wx, fall_wz);
                        uint32_t mi_r = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
                        if (mi_r >= 0x00100000u) {
                            rct_call_guest(ctx, 0x002F712Cu, f_002F712C, mi_r + 0x52u, 0u, 0u);
                        }
                        fe5e_log_cat(
                            FE5E_LVL_INFO, FE5E_CAT_MOVE,
                            "[5E REACT] Downed mover 0x%08X snapped logical tile to OA fall spot (%d,%d) [%.2f,%.2f]",
                            mover, (int)fall_tx, (int)fall_tz, fall_wx, fall_wz
                        );
                    }
                }

                /* If mover was Paired Up, f_0019757C unpaired the surviving partner onto a live map tile;
                 * restore partner's visual MapActor & continuous g_fpos away from the temporary OA exit point! */
                uint32_t partner = g_oa_seq.saved_partner_ptr;
                if (partner >= 0x00100000u) {
                    uint8_t  p_hp = rd8(ctx, partner + 0x8Fu);
                    uint32_t p_fl = rd32(ctx, partner + 0x94u);
                    if (p_hp > 0u && (p_fl & (0xC0u | 0x20u | 0x0Cu)) == 0u) {
                        int8_t ptx = (int8_t)rd8(ctx, partner + 0x90u);
                        int8_t ptz = (int8_t)rd8(ctx, partner + 0x91u);
                        if (ptx == g_oa_seq.dest_tx && ptz == g_oa_seq.dest_tz) {
                            fe5e_free_move_set_visual_world_pos(ctx, partner, g_oa_seq.dest_wx, g_oa_seq.dest_wz);
                        } else if (ptx >= 0 && ptx < 32 && ptz >= 0 && ptz < 32) {
                            fe5e_free_move_set_visual_world_pos(ctx, partner, (float)ptx + 0.5f, (float)ptz + 0.5f);
                        }
                    }
                }
            } else {
                /* Mover survived! Restore continuous visual position to its real destination */
                fe5e_free_move_set_visual_world_pos(ctx, mover, g_oa_seq.dest_wx, g_oa_seq.dest_wz);
                if (io_has_fm_trail) *io_has_fm_trail = g_oa_seq.has_fm_trail;
                if (io_fm_spent)     *io_fm_spent     = g_oa_seq.fm_spent;
                if (g_oa_seq.has_fm_last_dir && io_fm_pts && io_fm_npts) {
                    io_fm_pts[0].x = g_oa_seq.dest_wx - g_oa_seq.fm_last_dir.x;
                    io_fm_pts[0].z = g_oa_seq.dest_wz - g_oa_seq.fm_last_dir.z;
                    io_fm_pts[1].x = g_oa_seq.dest_wx;
                    io_fm_pts[1].z = g_oa_seq.dest_wz;
                    *io_fm_npts = 2;
                }
            }

            fe5e_oa_seq_reset(&g_oa_seq);
            return 0;
        }
    }

    /* Branch 2: Fresh MapSeqMind::Dispatch — check whether this movement provokes any OA */
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_reactions) return 0;
    if (mover_ptr < 0x00100000u || proc_ptr < 0x00100000u) return 0;

    uint8_t mover_hp  = rd8(ctx, mover_ptr + 0x8Fu);
    uint32_t mover_fl = rd32(ctx, mover_ptr + 0x94u);
    if (mover_hp == 0u || (mover_fl & (0xC0u | 0x20u | 0x04u)) != 0u) return 0;

    uint8_t mover_fac = get_unit_faction(ctx, mover_ptr);
    if (mover_fac >= 3u) return 0;

    if (fe5e_actions_is_disengaged(mover_ptr)) return 0;

    /* If Free Movement handled this dispatch and the unit stood still (< 2 trail pts), never
     * fall back to legacy grid path decoding (avoids sub-tile rounding phantom OAs). */
    bool has_fm = (io_has_fm_trail && *io_has_fm_trail);
    int  fm_n   = (io_fm_npts) ? *io_fm_npts : 0;
    if (has_fm && fm_n < 2) {
        if (g_captured_move.unit_ptr == mover_ptr) g_captured_move.valid = false;
        return 0;
    }

    int sx = (int)(int8_t)rd8(ctx, mind_ptr + 0x02u);
    int sy = (int)(int8_t)rd8(ctx, mind_ptr + 0x03u);
    int dx = (int)(int8_t)rd8(ctx, mind_ptr + 0x05u);
    int dy = (int)(int8_t)rd8(ctx, mind_ptr + 0x06u);
    if (sx < 0 || sx >= 32 || sy < 0 || sy >= 32) return 0;

    Fe5eVec2 pts[FE5E_MAX_PATH_WAYPOINTS];
    int npts = 0;
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t map_move = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x04u) : 0u;

    if (has_fm && io_fm_pts && fm_n >= 2) {
        npts = (fm_n > FE5E_MAX_PATH_WAYPOINTS) ? FE5E_MAX_PATH_WAYPOINTS : fm_n;
        memcpy(pts, io_fm_pts, (size_t)npts * sizeof(Fe5eVec2));
    } else if (map_move >= 0x00100000u &&
        (int)(int8_t)rd8(ctx, map_move + 0x81u) == sx &&
        (int)(int8_t)rd8(ctx, map_move + 0x82u) == sy &&
        (rd8(ctx, map_move) & 0x80u) == 0u &&
        rd8(ctx, map_move) != 0u) {
        uint8_t path_bytes[FE5E_MAX_GRID_MOVE_BYTES];
        for (int i = 0; i < FE5E_MAX_GRID_MOVE_BYTES; ++i) {
            path_bytes[i] = rd8(ctx, map_move + (uint32_t)i);
            if ((path_bytes[i] & 0x80u) != 0u) break;
        }
        npts = fe5e_reactions_decode_mind_path(sx, sy, path_bytes, FE5E_MAX_GRID_MOVE_BYTES, pts, FE5E_MAX_PATH_WAYPOINTS);
    } else if (g_captured_move.valid &&
               g_captured_move.unit_ptr == mover_ptr &&
               g_captured_move.sx == sx &&
               g_captured_move.sy == sy &&
               g_captured_move.dx == dx &&
               g_captured_move.dy == dy) {
        npts = fe5e_reactions_decode_mind_path(sx, sy, g_captured_move.dir_bytes, FE5E_MAX_GRID_MOVE_BYTES, pts, FE5E_MAX_PATH_WAYPOINTS);
    } else if ((rd8(ctx, mind_ptr + 0x12u) & 0x80u) == 0u && rd8(ctx, mind_ptr + 0x12u) != 0u) {
        uint8_t path_bytes[FE5E_MAX_GRID_MOVE_BYTES];
        for (int i = 0; i < FE5E_MAX_GRID_MOVE_BYTES; ++i) {
            path_bytes[i] = rd8(ctx, mind_ptr + 0x12u + (uint32_t)i);
            if ((path_bytes[i] & 0x80u) != 0u) break;
        }
        npts = fe5e_reactions_decode_mind_path(sx, sy, path_bytes, FE5E_MAX_GRID_MOVE_BYTES, pts, FE5E_MAX_PATH_WAYPOINTS);
    }

    if (npts < 2 && (dx != sx || dy != sy) && dx >= 0 && dx < 32 && dy >= 0 && dy < 32) {
        pts[0].x = (float)sx + 0.5f;
        pts[0].z = (float)sy + 0.5f;
        pts[1].x = (float)dx + 0.5f;
        pts[1].z = (float)dy + 0.5f;
        npts = 2;
    }
    if (g_captured_move.unit_ptr == mover_ptr) {
        g_captured_move.valid = false;
    }
    if (npts < 2) return 0;

    Fe5eReactorCandidate cands[64];
    int nc = collect_oa_candidates(ctx, mover_ptr, mover_fac, true, false, cands, 64);
    if (nc <= 0) return 0;

    Fe5eOaTrigger trigs[FE5E_MAX_OA_TRIGGERS];
    int nt = fe5e_reactions_find_oa_triggers(pts, npts, mover_fac, false, cands, nc, trigs, FE5E_MAX_OA_TRIGGERS);
    if (nt <= 0) return 0;

    if (!fe5e_oa_seq_start(&g_oa_seq, mover_ptr, proc_ptr, trigs, nt)) {
        return 0;
    }

    /* Snapshot mover's original 64-byte MapMind, logical tile, Pair-Up partner & real continuous destination */
    for (uint32_t k = 0u; k < 64u; ++k) {
        g_oa_seq.saved_mind[k] = rd8(ctx, mind_ptr + k);
    }
    read_unit_world_pos(ctx, mover_ptr, &g_oa_seq.dest_wx, &g_oa_seq.dest_wz);
    g_oa_seq.dest_tx = (int8_t)rd8(ctx, mover_ptr + 0x90u);
    g_oa_seq.dest_tz = (int8_t)rd8(ctx, mover_ptr + 0x91u);
    g_oa_seq.saved_partner_ptr = 0u;
    if ((rd32(ctx, mover_ptr + 0x94u) & 0x02u) != 0u) {
        uint32_t partner = rd32(ctx, mover_ptr + 0x70u);
        if (partner >= 0x00100000u) {
            g_oa_seq.saved_partner_ptr = partner;
        }
    }
    g_oa_seq.has_fm_trail = has_fm;
    g_oa_seq.fm_spent     = (io_fm_spent) ? *io_fm_spent : 0.0f;
    if (npts >= 2) {
        g_oa_seq.fm_last_dir.x   = pts[npts - 1].x - pts[npts - 2].x;
        g_oa_seq.fm_last_dir.z   = pts[npts - 1].z - pts[npts - 2].z;
        g_oa_seq.has_fm_last_dir = true;
    }

    if (prepare_next_oa_map_battle(ctx, mind_ptr)) {
        return 1;
    }

    fe5e_oa_seq_reset(&g_oa_seq);
    return 0;
}
