#include "recomp.h"
#include "fe5e_debug.h"
#include "fe5e_downed.h"
#include "fe5e_free_move.h"
#include "fe5e_initiative.h"
#include "fe5e_log.h"
#include "fe5e_reactions.h"
#include "fe5e_rules.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Verified Awakening MapSeq, Phase, Render & Camera globals */
#define FE_MAP_INFO_PTR_ADDR    0x004D1120u /* MapInfo* (+0x14=Camera*, +0x18=Cursor*) */
#define FE_UNIT_POOL_PTR_ADDR   0x004D1104u /* UnitPool* (faction 0/1/2 linked lists, stride 0x0C) */
#define FE_MAP_STATUS_PTR_ADDR  0x004D1850u /* MapStatus* (+0x00..02=ctrl, +0x08=active_force, +0x0A=turn, +0x0C=max_turn) */
#define FE_MAP_SEQ_STATE_ADDR   0x004D5E2Cu /* MapSeq state ptr (+0x3C == 3 during Battle Prep formation mode) */
#define FE_TOP2D_TARGET_GLOBAL  0x004D5658u /* *(g)+0x08 -> Top-screen 2D ortho render target */
#define FE_SKIP_TOP_CLEAR_ADDR  0x004BDDDCu /* 1B GraphicsState.skip_top_clear (0=clear, 1=hold, 2=skip 1 frame) */

/* Original recompiled functions hooked by scripts/build_mod.py */
extern void fe5e_actions_on_map_start(void);
extern void fe5e_camera_on_map_start(void);
extern void fe5e_reactions_on_map_start(void);
extern void fe5e_free_move_on_map_start(void);
extern bool fe5e_free_move_get_unit_world_pos(Context *ctx, uint32_t unit_ptr, float *out_wx, float *out_wz);
extern uint32_t fe5e_free_move_get_hovered_unit(void);
extern float fe5e_actions_get_remaining_mov_f(Context *ctx, uint32_t unit_ptr);
extern float fe5e_actions_get_total_mov_f(Context *ctx, uint32_t unit_ptr);
extern bool  fe5e_free_move_get_ghost_hud(
    Context *ctx,
    uint32_t *out_unit,
    float *out_wx,
    float *out_wy,
    float *out_wz,
    float *out_rem_m,
    float *out_budget_m,
    bool *out_diff,
    bool *out_leash,
    bool *out_overlap
);
extern void fe5e_sync_bow_ranges(Context *ctx);
extern void fe5e_reactions_on_new_round(void);
extern void fe5e_reactions_on_unit_turn_begin(uint32_t unit_ptr);
extern bool fe5e_reactions_unit_has_reaction(uint32_t unit_ptr);
extern int  fe5e_reactions_preview_oa_threats(Context *ctx, uint32_t *out_reactors, int max_out);
extern int  fe5e_reactions_get_threat_zones(Context *ctx, Fe5eThreatZone *out_zones, int max_out);
extern bool fe5e_reactions_is_unit_currently_threatened(Context *ctx, uint32_t unit_ptr);
extern void    fe5e_actions_on_player_phase_begin(Context *ctx);
extern void    fe5e_actions_on_phase_begin(Context *ctx, uint8_t faction);
extern uint8_t fe5e_actions_get_max_actions(Context *ctx, uint32_t unit_ptr);
extern bool fe5e_actions_get_hud_state(
    Context *ctx,
    uint32_t unit_ptr,
    uint8_t *out_actions,
    uint8_t *out_bonus,
    int8_t  *out_rem_mov,
    int8_t  *out_max_mov,
    bool    *out_partial,
    bool    *out_dashed,
    bool    *out_disengaged
);
extern void f_002EBEC8(Context *ctx); /* MapMind::GetUnit */
extern void f_002EB280(Context *ctx); /* MapGrid::GetUnitAt */
extern void f_0031521C(Context *ctx); /* Heap::Alloc(size) -> void* */
extern void f_003CB68C(Context *ctx); /* AIThink::Ctor(buf) */
extern void f_00272990(Context *ctx); /* AIThink::EvalSlot(ai_think, slot_idx) -> native AI_AC_* evaluator! */
extern void f_00271628(Context *ctx); /* AI::WakeUnitAndBand(unit, flags) -> sets Unit+0x35=1 across pack! */
extern void f_002F3AC0(Context *ctx); /* Unit::GetMaxHp(unit, flags) */
extern void f_002F5594(Context *ctx); /* ItemSlot::GetItemData(slot_ptr) */
extern void f_002E6CC8(Context *ctx); /* Unit::CanEquipWeapon(unit, item_data, flags) */
extern void f_002F5338(Context *ctx); /* Unit::TransferForce(unit, force_idx, append) */
extern void f_00397D64(Context *ctx); /* MapStatus::SetGameOver(ms) */
extern void f_002EADE8(Context *ctx); /* MapStatus::IsGameOver(ms) -> bool */
extern void fe5e_downed_trigger_tpk_check(Context *ctx);
extern void fe5e_actions_on_unit_turn_begin(Context *ctx, uint32_t unit_ptr);

extern void __orig_f_003BCC04(Context *ctx); /* MapSeq::PhaseBegin */
extern void __orig_f_003BC0DC(Context *ctx); /* MapSeq::DispatchPhase (Human vs AI) */
extern void __orig_f_0039802C(Context *ctx); /* MapStatus::AdvancePhase */
extern void __orig_f_003BC120(Context *ctx); /* MapSeq::ShowPhaseBanner */
extern void __orig_f_003BC758(Context *ctx); /* MapSeq::ShowTurnBanner */
extern void __orig_f_003BC398(Context *ctx); /* MapSeq::ProcTerrainHeal */
extern void __orig_f_003BC6A8(Context *ctx); /* MapSeq::ProcTerrainDamage */
extern void __orig_f_003BC270(Context *ctx); /* MapSeq::PanToTurnEvent */
extern void __orig_f_003BCAC0(Context *ctx); /* MapSeq::RunTurnEvent */
extern void __orig_f_002794E0(Context *ctx); /* Event::TriggerByType (master Chapter Event / Turn Event / Reinforcement runner!) */
extern void __orig_f_001C3850(Context *ctx); /* ProcMapRender::Draw (runs every map frame) */

/* Native Awakening Top-Screen 2D & Camera projection primitives */
extern void f_002F502C(Context *ctx); /* Camera::WorldToScreen(camera, world_vec3_ptr) -> vfp[0..2]=(sx,sy,sz) */
extern void f_003026D8(Context *ctx); /* Font::Begin */
extern void f_00302690(Context *ctx); /* Font::SetStyle(id) */
extern void f_00302390(Context *ctx); /* Font::End */
extern void f_002F50E4(Context *ctx); /* Render::PushState */
extern void f_002F501C(Context *ctx); /* Render::FlushBatch / SetOrtho2D */
extern void f_002F4FF0(Context *ctx); /* Render::SetPass(0=TOP_3D, 1=TOP_2D_UI, 3=BOTTOM_2D_UI) */
extern void f_002F4FB0(Context *ctx); /* Render::SetCullMode(0=NONE, 2=BACK) */
extern void f_002F4FC8(Context *ctx); /* Render::SetDepthTest(0=OFF) */
extern void f_002F4F84(Context *ctx); /* Render::SetBlend(1=ALPHA, 0=NORMAL) */
extern void f_002F0FF8(Context *ctx); /* Render::SetOrthoZ(s0=z) */
extern void f_002F4F9C(Context *ctx); /* Render::SetTarget */
extern void f_002F4F4C(Context *ctx); /* Render::Apply2D */
extern void f_002F4E70(Context *ctx); /* Render::PopState */
extern void f_002F0854(Context *ctx); /* Font::DrawLeft(rgba_ptr, utf16_ptr, s0=x, s1=y, s2=z) */
extern void f_00302408(Context *ctx); /* Font::MeasureWidth(utf16_ptr) -> r0=px */
extern void f_002DE5CC(Context *ctx); /* Render::AllocDynamicVerts(num_verts) -> vbuf_ptr (24 bytes/vert) */

static Fe5eInitQueue g_init_q;
static Fe5eRng       g_init_rng;
static bool          g_init_rng_seeded = false;
static bool          g_new_round_effects_pending = false;
static uint8_t       g_round_pan_done_mask   = 0u;
static uint8_t       g_round_event_done_mask = 0u;
static uint32_t      g_phase_serial          = 1u; /* Increments every mini-phase AdvancePhase */
static uint32_t      g_round_ev_serial[3][5] = {{0}}; /* [faction 0..2][ev_type 12..16] = phase_serial when first allowed */
static bool          g_hud_logged_once       = false;
static bool          g_map_render_in_progress = false;
static uint32_t      g_ai_probe_buf          = 0u;    /* 0x418-byte guest AIThink scratch buffer for native AI_AC_* probing */
static bool          g_in_aggro_probe        = false;

#define FE5E_MAX_ACTION_TOASTS 8
typedef struct Fe5eActionToast {
    uint32_t unit_ptr;
    char     label[24];
    uint32_t rgba;
    int64_t  start_ms;
    int32_t  duration_ms;
    bool     is_ai;
    bool     has_world_pos;
    float    wx;
    float    wy;
    float    wz;
} Fe5eActionToast;

static Fe5eActionToast g_toasts[FE5E_MAX_ACTION_TOASTS];
static char            g_last_banner_text[40] = "";
static uint32_t        g_last_banner_rgba     = 0u;
static int64_t         g_last_banner_ms       = 0;

static int64_t hud_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static void push_toast_internal(
    uint32_t unit_ptr,
    bool has_world,
    float wx,
    float wy,
    float wz,
    const char *label,
    uint32_t rgba,
    bool is_ai,
    int32_t duration_ms
) {
    if (!label || !label[0]) return;
    int64_t now = hud_now_ms();

    /* Reuse slot for same unit or oldest/expired slot */
    int pick = 0;
    int64_t oldest = now + 1000000LL;
    for (int i = 0; i < FE5E_MAX_ACTION_TOASTS; ++i) {
        if (g_toasts[i].unit_ptr == unit_ptr && unit_ptr != 0u) {
            pick = i;
            break;
        }
        if (g_toasts[i].duration_ms == 0 || (now - g_toasts[i].start_ms) >= g_toasts[i].duration_ms) {
            pick = i;
            break;
        }
        if (g_toasts[i].start_ms < oldest) {
            oldest = g_toasts[i].start_ms;
            pick = i;
        }
    }
    g_toasts[pick].unit_ptr      = unit_ptr;
    snprintf(g_toasts[pick].label, sizeof(g_toasts[pick].label), "%s", label);
    g_toasts[pick].rgba          = rgba;
    g_toasts[pick].start_ms      = now;
    g_toasts[pick].duration_ms   = duration_ms;
    g_toasts[pick].is_ai         = is_ai;
    g_toasts[pick].has_world_pos = has_world;
    g_toasts[pick].wx            = wx;
    g_toasts[pick].wy            = wy;
    g_toasts[pick].wz            = wz;

    snprintf(g_last_banner_text, sizeof(g_last_banner_text), "%s: %s", is_ai ? "ENEMY" : "ACT", label);
    g_last_banner_rgba = rgba;
    g_last_banner_ms   = now;
}

void fe5e_hud_push_action_toast(uint32_t unit_ptr, const char *label, uint32_t rgba, bool is_ai) {
    push_toast_internal(unit_ptr, false, 0.0f, 0.0f, 0.0f, label, rgba, is_ai, 1900);
}

void fe5e_hud_push_world_toast(
    uint32_t unit_ptr,
    float wx,
    float wy,
    float wz,
    const char *label,
    uint32_t rgba,
    bool is_ai
) {
    push_toast_internal(unit_ptr, true, wx, wy, wz, label, rgba, is_ai, 2400);
}

static bool init_readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages || len == 0u) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    return ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static bool init_writable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x004B6000u || !ctx || len == 0u || (addr + len - 1u) < addr) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    if (ctx->write_pages && ctx->write_pages[p0] != NULL && ctx->write_pages[p1] != NULL) {
        return true;
    }
    /* Zakuro clears write_pages[p] on GPU-cached FCRAM/Linear RAM pages to trap writes
     * via ctx->host->write* for texture/buffer cache invalidation. If the page is mapped
     * readable in writable RAM (>= 0x004B6000), mem_write* safely routes through host->write*! */
    return ctx->read_pages && ctx->host != NULL &&
           ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static uint8_t rd8(Context *ctx, uint32_t a) {
    return init_readable(ctx, a, 1u) ? mem_read8(ctx, a) : 0u;
}
static uint16_t rd16(Context *ctx, uint32_t a) {
    return init_readable(ctx, a, 2u) ? mem_read16(ctx, a) : 0u;
}
static uint32_t rd32(Context *ctx, uint32_t a) {
    return init_readable(ctx, a, 4u) ? mem_read32(ctx, a) : 0u;
}
static void wr8(Context *ctx, uint32_t a, uint8_t v) {
    if (init_writable(ctx, a, 1u)) mem_write8(ctx, a, v);
}
static void wr16(Context *ctx, uint32_t a, uint16_t v) {
    if (init_writable(ctx, a, 2u)) mem_write16(ctx, a, v);
}
static void wr32(Context *ctx, uint32_t a, uint32_t v) {
    if (init_writable(ctx, a, 4u)) mem_write32(ctx, a, v);
}
static uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float    u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static uint32_t rgba_u32(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static void ensure_init_rng_seeded(uint32_t entropy) {
    if (!g_init_rng_seeded) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        uint32_t seed = (uint32_t)ts.tv_nsec ^ ((uint32_t)ts.tv_sec * 2654435761u) ^ (entropy * 2246822519u) ^ 0xB631417u;
        fe5e_rng_seed(&g_init_rng, seed);
        g_init_rng_seeded = true;
    }
}

static uint8_t read_unit_eff_spd(Context *ctx, uint32_t u) {
    uint32_t pp = rd32(ctx, u + 0x64u);
    uint32_t jp = rd32(ctx, u + 0x68u);
    int32_t pb = pp ? (int32_t)(int8_t)rd8(ctx, pp + 0x1Cu + 4u) : 0;
    int32_t jb = jp ? (int32_t)(int8_t)rd8(ctx, jp + 0x18u + 4u) : 0;
    int32_t ud = (int32_t)(int8_t)rd8(ctx, u + 0x84u + 4u);
    int32_t tot = pb + jb + ud;
    if (tot < 0) tot = 0;
    if (tot > 99) tot = 99;
    return (uint8_t)tot;
}

static uint32_t call_guest_ret_init(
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

static int init_unit_max_attack_range(Context *ctx, uint32_t u) {
    int best_rng = 1;
    for (int slot = 0; slot < 5; ++slot) {
        if (rd16(ctx, u + 0xA0u + (uint32_t)slot * 4u) == 0u) continue;
        uint32_t idata = call_guest_ret_init(ctx, 0x002F5594u, f_002F5594, u + 0xA0u + (uint32_t)slot * 4u, 0u, 0u);
        if (idata >= 0x00100000u && call_guest_ret_init(ctx, 0x002E6CC8u, f_002E6CC8, u, idata, 0u) != 0u) {
            uint8_t wtype = rd8(ctx, idata + 0x18u);
            int rng = (int)rd8(ctx, idata + 0x24u); /* ItemData + 0x24 = max_range (+0x23 is min_range!) */
            if ((wtype == 3u || wtype == 4u) && rng < 2) rng = 2;
            if (rng > best_rng) best_rng = rng;
        }
    }
    return best_rng;
}

static bool init_has_hostile_within_reach(Context *ctx, uint32_t u, uint8_t my_fac, int mov_units, int max_wpn_rng) {
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return false;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    bool use_euclid = (cfg && cfg->enable_free_movement != 0);

    int8_t ux = (int8_t)rd8(ctx, u + 0x90u);
    int8_t uy = (int8_t)rd8(ctx, u + 0x91u);
    float uwx = (float)ux + 0.5f, uwz = (float)uy + 0.5f;
    if (use_euclid) {
        fe5e_free_move_get_unit_world_pos(ctx, u, &uwx, &uwz);
    }
    float max_euclid = (float)mov_units + fe5e_fe_range_to_max_euclidean(max_wpn_rng);
    int   max_manh   = mov_units + max_wpn_rng;

    for (uint32_t fac = 0u; fac < 3u; ++fac) {
        bool hostile = (my_fac == 1u) ? (fac != 1u) : (fac == 1u);
        if (!hostile) continue;
        uint32_t o = rd32(ctx, pool_base + fac * 0x0Cu);
        int guard = 0;
        while (o >= 0x00100000u && guard++ < 128) {
            uint32_t fl = rd32(ctx, o + 0x94u);
            uint8_t hp = rd8(ctx, o + 0x8Fu);
            if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u)) == 0u) {
                int8_t ox = (int8_t)rd8(ctx, o + 0x90u);
                int8_t oy = (int8_t)rd8(ctx, o + 0x91u);
                if (ox >= 0 && ox < 64 && oy >= 0 && oy < 64) {
                    if (use_euclid) {
                        float owx = (float)ox + 0.5f, owz = (float)oy + 0.5f;
                        fe5e_free_move_get_unit_world_pos(ctx, o, &owx, &owz);
                        if (hypotf(owx - uwx, owz - uwz) <= max_euclid) return true;
                    } else {
                        int d = abs((int)ox - (int)ux) + abs((int)oy - (int)uy);
                        if (d <= max_manh) return true;
                    }
                }
            }
            o = rd32(ctx, o + 0x0Cu);
        }
    }
    return false;
}

static bool is_unit_no_move(Context *ctx, uint32_t u) {
    /* Awakening marks stationary throne/gate bosses & guards with SID_移動禁止 (GameData bit 6 = 0x40),
     * checked via f_002EF8C0 as (Unit+0x00 | PersonData+0x00 | JobData+0x00) & 0x40.
     * Dispos+0x10 bit 0x1000 sets this bit on Unit+0x00 at spawn (e.g. Ch 3 Raimi, Ch 8 Chalard,
     * Ch 9 Campari/Gangrel, Ch 10 Mustafa) even when their Dispos AI says AI_AC_Everytime + AI_MV_NearestEnemy! */
    uint32_t pp = rd32(ctx, u + 0x64u);
    uint32_t jp = rd32(ctx, u + 0x68u);
    uint32_t attr_lo = rd32(ctx, u + 0x00u)
                     | (pp >= 0x00100000u ? rd32(ctx, pp + 0x00u) : 0u)
                     | (jp >= 0x00100000u ? rd32(ctx, jp + 0x00u) : 0u);
    return (attr_lo & 0x40u) != 0u;
}

static void read_guest_cstr(Context *ctx, uint32_t addr, char *buf, size_t max_len);
static void read_current_chapter_cid(Context *ctx, char *buf, size_t max_len);

/*
 * Probe dormant Enemy/Ally units using Awakening's native AI_AC_* activation evaluator
 * (f_00272990 slot 0: AttackRange, BandRange, Area, Turn, Flag, HealRange, etc.).
 * Temporarily aligns MapStatus+0x08 and clears HAS_ACTED on the probed faction so
 * BandRange & Area evaluate identically to vanilla Enemy Phase, then restores both!
 * Defers probing while Round-1 opening-priority units (e.g. Ch 5 Ricken & Maribelle)
 * have not finished their opening turn so spawn-tile proximity cannot prematurely
 * wake dormant AI_AC_AttackRange bands (corner Wyverns + Boss Orton).
 */
static void probe_dormant_ai_units(Context *ctx, bool advancing_active_group) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_initiative || !cfg->initiative_aggro_only) return;
    if (g_in_aggro_probe) return;

    char cid[32] = "";
    if (!g_init_q.initialized) {
        read_current_chapter_cid(ctx, cid, sizeof(cid));
    }
    if (fe5e_init_should_defer_aggro_probe(&g_init_q, cid, advancing_active_group)) {
        if (!g_init_q.initialized && cid[0] != '\0') {
            fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[INIT] Chapter %s deferring dormant AI_AC_AttackRange probe until Round-1 priority group finishes", cid);
        }
        return;
    }

    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    uint32_t ms        = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
    if (pool_base < 0x00100000u || ms < 0x00100000u) return;

    g_in_aggro_probe = true;

    for (uint32_t fac = 1u; fac < 3u; ++fac) {
        /* Quick scan: does this faction even have any dormant units needing native AI_AC_* eval? */
        bool need_probe = false;
        uint32_t u = rd32(ctx, pool_base + fac * 0x0Cu);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 128) {
            uint32_t fl = rd32(ctx, u + 0x94u);
            uint8_t hp  = rd8(ctx, u + 0x8Fu);
            if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u)) == 0u && fe5e_init_find(&g_init_q, u) == NULL) {
                uint8_t ai_phase = rd8(ctx, u + 0x35u);
                uint8_t ai_ac    = rd8(ctx, u + 0x38u);
                if (ai_phase == 0u && ai_ac >= 2u && !is_unit_no_move(ctx, u)) {
                    need_probe = true;
                    break;
                }
            }
            u = rd32(ctx, u + 0x0Cu);
        }
        if (!need_probe) continue;

        if (g_ai_probe_buf < 0x00100000u || !init_writable(ctx, g_ai_probe_buf, 0x418u)) {
            g_ai_probe_buf = call_guest_ret_init(ctx, 0x0031521Cu, f_0031521C, 0x418u, 0u, 0u);
        }
        if (g_ai_probe_buf < 0x00100000u || !init_writable(ctx, g_ai_probe_buf, 0x418u)) continue;

        /* Save active_force and HAS_ACTED bits on this faction before running native AI_AC eval */
        uint8_t old_force = rd8(ctx, ms + 0x08u);
        wr8(ctx, ms + 0x08u, (uint8_t)fac);

        uint32_t saved_u[128];
        uint32_t saved_fl[128];
        uint32_t saved_n = 0u;
        u = rd32(ctx, pool_base + fac * 0x0Cu);
        guard = 0;
        while (u >= 0x00100000u && guard++ < 128 && saved_n < 128u) {
            uint32_t fl = rd32(ctx, u + 0x94u);
            saved_u[saved_n]  = u;
            saved_fl[saved_n] = fl;
            saved_n++;
            if ((fl & 0x01u) != 0u) {
                wr32(ctx, u + 0x94u, fl & ~0x01u);
            }
            u = rd32(ctx, u + 0x0Cu);
        }

        /* Evaluate Slot 0 (AI_AC_*) on each dormant unit */
        for (uint32_t i = 0u; i < saved_n; ++i) {
            uint32_t cu = saved_u[i];
            uint32_t fl = saved_fl[i];
            uint8_t hp  = rd8(ctx, cu + 0x8Fu);
            if (hp == 0u || (fl & (0xC0u | 0x20u | 0x04u)) != 0u) continue;
            if (is_unit_no_move(ctx, cu)) continue; /* Stationary bosses wake strictly by weapon range or damage */
            if (rd8(ctx, cu + 0x35u) != 0u) continue; /* Already awakened (possibly by packmate!) */
            uint8_t ai_ac = rd8(ctx, cu + 0x38u);
            if (ai_ac < 2u) continue;

            int32_t max_hp = (int32_t)call_guest_ret_init(ctx, 0x002F3AC0u, f_002F3AC0, cu, 3u, 0u);
            if (max_hp > 0 && (int32_t)hp < max_hp) {
                /* Damaged in combat -> immediately wake unit and its pack! */
                call_guest_ret_init(ctx, 0x00271628u, f_00271628, cu, 0u, 0u);
                continue;
            }

            call_guest_ret_init(ctx, 0x003CB68Cu, f_003CB68C, g_ai_probe_buf, 0u, 0u);
            wr32(ctx, g_ai_probe_buf, cu);
            call_guest_ret_init(ctx, 0x00272990u, f_00272990, g_ai_probe_buf, 0u, 0u);
        }

        /* Restore HAS_ACTED bits and active_force immediately */
        for (uint32_t i = 0u; i < saved_n; ++i) {
            uint32_t cur_fl = rd32(ctx, saved_u[i] + 0x94u);
            wr32(ctx, saved_u[i] + 0x94u, (cur_fl & ~0x01u) | (saved_fl[i] & 0x01u));
        }
        wr8(ctx, ms + 0x08u, old_force);
    }

    g_in_aggro_probe = false;
}

static bool is_unit_combat_active(Context *ctx, uint32_t u, uint8_t fac, bool aggro_only) {
    if (!aggro_only || fac == 0u) return true;
    if (fe5e_init_find(&g_init_q, u) != NULL) return true; /* Once in Initiative, always stays in! */

    uint8_t ai_phase = rd8(ctx, u + 0x35u);
    uint8_t ai_ac    = rd8(ctx, u + 0x38u);
    uint8_t ai_mi    = rd8(ctx, u + 0x39u);
    uint8_t ai_at    = rd8(ctx, u + 0x3Au);
    uint8_t ai_mv    = rd8(ctx, u + 0x3Bu);
    bool    no_move  = is_unit_no_move(ctx, u);

    /* Damaged in combat -> immediately enters Initiative (and wakes pack if applicable) */
    uint8_t hp = rd8(ctx, u + 0x8Fu);
    int32_t max_hp = (int32_t)call_guest_ret_init(ctx, 0x002F3AC0u, f_002F3AC0, u, 3u, 0u);
    if (max_hp > 0 && (int32_t)hp < max_hp) {
        if (ai_ac != 0u && ai_ac != 1u) {
            call_guest_ret_init(ctx, 0x00271628u, f_00271628, u, 0u, 0u);
        }
        return true;
    }

    /* Stationary throne/gate bosses & guards (SID_移動禁止 bit 0x40 OR AI_MV_Null == 0 && AI_MI_Null == 0):
     * Even when Awakening tags them AI_AC_Everytime (1) + AI_MV_NearestEnemy (1) (e.g., Ch 3 Raimi,
     * Ch 8 Chalard, Ch 9 Campari/Gangrel, Ch 10 Mustafa), they NEVER move from their tile —
     * keep them out of Initiative until a hostile enters weapon range! */
    if (no_move || (ai_mv == 0u && ai_mi == 0u)) {
        if (ai_at == 0u || ai_at == 12u) {
            return false; /* Purely passive / Idle NPC (e.g., unrecruited Ally like Kellam) */
        }
        int max_rng = init_unit_max_attack_range(ctx, u);
        return init_has_hostile_within_reach(ctx, u, fac, 0, max_rng);
    }

    /* Tethered AttackRange sentries (AI_MV_AttackRange 4/5/6 with AI_AC_Everytime):
     * Stay out of Initiative until a hostile enters (Mov + continuous weapon reach) */
    if ((ai_mv == 4u || ai_mv == 5u || ai_mv == 6u) && ai_mi == 0u && ai_phase == 0u && ai_ac == 1u) {
        int max_rng = init_unit_max_attack_range(ctx, u);
        int mov = 6;
        uint32_t jp = rd32(ctx, u + 0x68u);
        if (jp >= 0x00100000u) {
            int jm = (int)rd8(ctx, jp + 0x16u);
            if (jm >= 1 && jm <= 15) mov = jm;
        }
        return init_has_hostile_within_reach(ctx, u, fac, mov, max_rng);
    }

    if (ai_phase != 0u || ai_ac == 1u) {
        if (!g_init_q.initialized) {
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E INIT] T1 active non-player 0x%08X fac=%u attr0=0x%08X phase=%u ai=(%u,%u,%u,%u) hp=%u/%d",
                u, (unsigned)fac, rd32(ctx, u + 0x00u), (unsigned)ai_phase,
                (unsigned)ai_ac, (unsigned)ai_mi, (unsigned)ai_at, (unsigned)ai_mv,
                (unsigned)hp, (int)max_hp
            );
        }
        return true; /* Actively charging, awakened pack, or mission AI */
    }

    /* Special stationary bosses with AI_AC_Null (0) + MustAttack / special AI */
    if (ai_ac == 0u && (ai_at == 2u || ai_at == 5u || ai_at == 6u || ai_mv == 21u || ai_mv == 22u)) {
        int max_rng = init_unit_max_attack_range(ctx, u);
        return init_has_hostile_within_reach(ctx, u, fac, 0, max_rng);
    }

    return false;
}

static void read_guest_cstr(Context *ctx, uint32_t addr, char *buf, size_t max_len) {
    if (!buf || max_len == 0u) return;
    buf[0] = '\0';
    if (addr < 0x00100000u) return;
    size_t i = 0u;
    for (; i + 1u < max_len; ++i) {
        uint8_t c = rd8(ctx, addr + (uint32_t)i);
        buf[i] = (char)c;
        if (c == 0u) return;
    }
    buf[i] = '\0';
}

/* Read current chapter's CID string (e.g. "CID_005") from (*GameUserData + 0x0C) -> ChapterData + 0x00 */
static void read_current_chapter_cid(Context *ctx, char *buf, size_t max_len) {
    if (!buf || max_len == 0u) return;
    buf[0] = '\0';
    uint32_t gud = rd32(ctx, FE_MAP_SEQ_STATE_ADDR);
    if (gud < 0x00100000u) return;
    uint32_t ch_data = rd32(ctx, gud + 0x0Cu);
    if (ch_data < 0x00100000u) return;
    uint32_t cid_ptr = rd32(ctx, ch_data + 0x00u);
    read_guest_cstr(ctx, cid_ptr, buf, max_len);
}

uint32_t fe5e_initiative_get_round(void) {
    return g_init_q.initialized ? g_init_q.round : 0u;
}

/* Returns 1 = indoor chapter, 0 = outdoor chapter, -1 = no active chapter map */
int8_t fe5e_initiative_get_indoor_state(Context *ctx) {
    if (!ctx) return -1;
    char cid[32];
    read_current_chapter_cid(ctx, cid, sizeof(cid));
    if (cid[0] == '\0') return -1;
    /* Verified Awakening indoor chapters & paralogues (Arena Ferox, Castles, Forts, Ruins, Caverns) */
    static const char *const k_indoor_cids[] = {
        "CID_004", "CID_006", "CID_017", "CID_020", "CID_021", "CID_023",
        "CID_X001", "CID_X004", "CID_X008", "CID_X012", "CID_X015",
        "CID_X016", "CID_X019", "CID_X022"
    };
    for (size_t i = 0; i < sizeof(k_indoor_cids) / sizeof(k_indoor_cids[0]); ++i) {
        if (strcmp(cid, k_indoor_cids[i]) == 0) return 1;
    }
    return 0;
}

/* Scan Awakening's live UnitPool (factions 0=Player, 1=Enemy, 2=Ally) for combat-active map units */
static uint32_t collect_live_map_units(Context *ctx, Fe5eInitUnitInput *out, uint32_t max_out) {
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return 0u;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    bool aggro_only = (cfg && cfg->initiative_aggro_only != 0);

    char chapter_cid[32] = "";
    if (!g_init_q.initialized || g_init_q.round <= 1u) {
        read_current_chapter_cid(ctx, chapter_cid, sizeof(chapter_cid));
    }

    uint32_t n = 0u;
    for (uint32_t fac = 0u; fac < 3u; ++fac) {
        uint32_t u = rd32(ctx, pool_base + fac * 0x0Cu);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 128 && n < max_out) {
            uint32_t flags = rd32(ctx, u + 0x94u);
            uint8_t hp = rd8(ctx, u + 0x8Fu);
            int8_t ux = (int8_t)rd8(ctx, u + 0x90u);
            int8_t uy = (int8_t)rd8(ctx, u + 0x91u);
            /* Active on map: alive (hp > 0), not stowed/hidden (0x20), not Pair-Up back (0x04), on grid, combat-active */
            if (hp > 0u && (flags & (0x20u | 0x04u)) == 0u && ux >= 0 && ux < 64 && uy >= 0 && uy < 64 &&
                is_unit_combat_active(ctx, u, (uint8_t)fac, aggro_only)) {
                uint32_t partner = 0u;
                if ((flags & 0x02u) != 0u) {
                    uint32_t p = rd32(ctx, u + 0x70u);
                    if (p >= 0x00100000u) partner = p;
                }
                uint8_t r1_prio = 0u;
                if (fac == 0u && chapter_cid[0] != '\0') {
                    uint32_t pp = rd32(ctx, u + 0x64u);
                    if (pp >= 0x00100000u) {
                        char pid[48];
                        read_guest_cstr(ctx, rd32(ctx, pp + 0x08u), pid, sizeof(pid));
                        r1_prio = fe5e_init_chapter_round1_priority(chapter_cid, pid);
                    }
                }
                out[n].unit_ptr        = u;
                out[n].partner_ptr     = partner;
                out[n].faction         = (uint8_t)fac;
                out[n].dex_stat        = read_unit_eff_spd(ctx, u);
                out[n].round1_priority = r1_prio;
                n++;
            }
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    return n;
}

/* Snap tactical map cursor onto the active unit so the player sees immediately who is up */
static void snap_cursor_to_unit(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return;
    int8_t ux = (int8_t)rd8(ctx, u + 0x90u);
    int8_t uy = (int8_t)rd8(ctx, u + 0x91u);
    if (ux < 0 || uy < 0 || ux >= 64 || uy >= 64) return;

    uint32_t map_info = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (map_info < 0x00100000u) return;
    uint32_t cursor = rd32(ctx, map_info + 0x18u);
    if (cursor < 0x00100000u || !init_writable(ctx, cursor, 0x40u)) return;

    float fx = (float)ux + 0.5f;
    float fy = (float)uy + 0.5f;
    fe5e_free_move_get_unit_world_pos(ctx, u, &fx, &fy);
    wr32(ctx, cursor + 0x14u, f2u(fx));
    wr32(ctx, cursor + 0x18u, f2u(fy));
    wr32(ctx, cursor + 0x0Cu, f2u(fx));
    wr32(ctx, cursor + 0x10u, f2u(fy));
    wr32(ctx, cursor + 0x04u, f2u(fx));
    wr32(ctx, cursor + 0x08u, f2u(fy));
    uint32_t force_ptr = rd32(ctx, u + 0x6Cu);
    uint8_t fac = (force_ptr >= 0x00100000u) ? rd8(ctx, force_ptr + 0x08u) : 0u;
    if (fac == 0u) {
        wr32(ctx, cursor + 0x38u, rd32(ctx, cursor + 0x38u) | 0x02u);
    } else {
        /* Never leave the player's idle cursor ring visible during Enemy/Ally AI turns */
        wr32(ctx, cursor + 0x38u, rd32(ctx, cursor + 0x38u) & ~0x03u);
    }
}

/*
 * Apply Awakening HAS_ACTED (Unit + 0x94 bit 0x01) mask so ONLY the unit(s) in the
 * current BG3 Initiative group can act during this mini-phase!
 */
static void apply_active_group_mask(Context *ctx) {
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u || !g_init_q.initialized) return;

    uint32_t fac = (uint32_t)g_init_q.active_faction;
    if (fac >= 3u) return;

    uint32_t u = rd32(ctx, pool_base + fac * 0x0Cu);
    int guard = 0;
    while (u >= 0x00100000u && guard++ < 128) {
        uint32_t flags = rd32(ctx, u + 0x94u);
        if ((flags & (0x20u | 0x04u)) == 0u) {
            if (fe5e_init_is_unit_active(&g_init_q, u) && !fe5e_downed_is_downed(u)) {
                wr32(ctx, u + 0x94u, flags & ~0x01u); /* Ready to act! */
            } else {
                wr32(ctx, u + 0x94u, flags | 0x01u);  /* Waiting for Initiative slot or Downed */
            }
        }
        u = rd32(ctx, u + 0x0Cu);
    }
}

/* Check if unit is a Game-Over Lord (Chrom or Robin) by PersonData + 0x08 PID string. */
static bool is_gameover_lord_unit(Context *ctx, uint32_t u) {
    uint32_t pp = rd32(ctx, u + 0x64u);
    if (pp < 0x00100000u) return false;
    uint32_t pid_ptr = rd32(ctx, pp + 0x08u);
    if (pid_ptr < 0x00100000u || !init_readable(ctx, pid_ptr, 32u)) return false;
    char pid[32];
    for (uint32_t i = 0u; i < 31u; ++i) {
        uint8_t c = mem_read8(ctx, pid_ptr + i);
        pid[i] = (char)c;
        if (c == 0u) break;
    }
    pid[31] = '\0';
    /* Shift-JIS PIDs: Chrom (PID_クロム), Male/Female Robin (PID_プレイヤー男 / PID_プレイヤー女) */
    if (strcmp(pid, "PID_\x83\x4E\x83\x8D\x83\x80") == 0) return true;
    if (strncmp(pid, "PID_\x83\x76\x83\x8C\x83\x43\x83\x84\x81\x5B", 14) == 0) return true;
    return false;
}

/* Permanently kill a Player unit who failed 3 BG3 Death Saving Throws. */
static void kill_unit_from_failed_death_saves(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return;
    bool is_lord = is_gameover_lord_unit(ctx, u);

    /* Remove from MapInfo occupancy grids */
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi >= 0x00100000u) {
        int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
        int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
        uint8_t slot = rd8(ctx, u + 0x8Cu);
        if (tx >= 0 && tx < 32 && tz >= 0 && tz < 32) {
            uint32_t idx = (uint32_t)tx | ((uint32_t)tz << 5);
            if (rd8(ctx, mi + 0x52u + idx) == slot)  wr8(ctx, mi + 0x52u + idx, 0u);
            if (rd8(ctx, mi + 0x452u + idx) == slot) wr8(ctx, mi + 0x452u + idx, 0u);
        }
    }

    wr8(ctx, u + 0x8Fu, 0u);
    uint32_t fl = rd32(ctx, u + 0x94u);
    wr32(ctx, u + 0x94u, fl | 0x08u | 0x01u); /* DEAD + HAS_ACTED */

    /* Transfer to Force 4 (Awakening's Dead/Retreated force: deletes MapActor & respects Classic/Casual!) */
    call_guest_ret_init(ctx, 0x002F5338u, f_002F5338, u, 4u, 1u);

    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
        "[5E DOWN] Unit 0x%08X PERISHED after 3 failed Death Saves! (lord=%d)", u, is_lord ? 1 : 0);

    if (is_lord) {
        uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
        call_guest_ret_init(ctx, 0x00397D64u, f_00397D64, ms, 0u, 0u);
    } else {
        fe5e_downed_trigger_tpk_check(ctx);
    }
}

/* Roll automatic BG3 Death Saving Throws at the start of any Downed unit's Initiative turn. */
static void process_active_group_death_saves(Context *ctx, const Fe5eDebugConfig *cfg) {
    if (!cfg || !cfg->enable_5e_death_saves || !g_init_q.initialized) return;
    if (g_init_q.active_faction != 0u || fe5e_downed_count() == 0u) return;

    ensure_init_rng_seeded(g_init_q.round ^ 0xD5A7E5u ^ g_phase_serial);
    uint8_t forced = (cfg->force_d20 >= 1 && cfg->force_d20 <= 20) ? (uint8_t)cfg->force_d20 : 0u;

    for (uint32_t i = 0u; i < g_init_q.count; ++i) {
        const Fe5eInitEntry *e = &g_init_q.entries[i];
        if (!e->in_active_group || e->faction != 0u) continue;
        uint32_t u = e->unit_ptr;
        if (!fe5e_downed_is_downed(u)) continue;

        if (fe5e_downed_needs_save_this_round(u, g_init_q.round)) {
            Fe5eDeathSaveResult r = fe5e_downed_roll_save(&g_init_rng, u, forced, g_init_q.round);
            char msg[36];
            if (r.outcome == FE5E_DSAVE_NAT20_UP) {
                wr8(ctx, u + 0x8Fu, 1u);
                uint32_t fl = rd32(ctx, u + 0x94u);
                wr32(ctx, u + 0x94u, fl & ~0x01u); /* Wake up conscious & able to move/heal right away! */
                fe5e_downed_mark_revived_bonus_only(u); /* BG3: revived units get Bonus Action + Movement only */
                fe5e_actions_on_unit_turn_begin(ctx, u);
                snprintf(msg, sizeof(msg), "NAT 20! (1 HP, BNS)");
                fe5e_hud_push_action_toast(u, msg, rgba_u32(0x50, 0xFF, 0x98, 0xFF), false);
            } else if (r.outcome == FE5E_DSAVE_STABILIZED) {
                snprintf(msg, sizeof(msg), "SAVE %u: STABLE!", (unsigned)r.die);
                fe5e_hud_push_action_toast(u, msg, rgba_u32(0xFF, 0xD8, 0x58, 0xFF), false);
            } else if (r.outcome == FE5E_DSAVE_SUCCESS) {
                snprintf(msg, sizeof(msg), "SAVE %u (%u/3 OK)", (unsigned)r.die, (unsigned)r.successes);
                fe5e_hud_push_action_toast(u, msg, rgba_u32(0x78, 0xFF, 0xA8, 0xFF), false);
            } else if (r.outcome == FE5E_DSAVE_CRIT_FAIL) {
                snprintf(msg, sizeof(msg), "NAT 1! (%u/3 FAIL)", (unsigned)r.failures);
                fe5e_hud_push_action_toast(u, msg, rgba_u32(0xFF, 0x3C, 0x30, 0xFF), false);
            } else if (r.outcome == FE5E_DSAVE_FAIL) {
                snprintf(msg, sizeof(msg), "FAIL %u (%u/3)", (unsigned)r.die, (unsigned)r.failures);
                fe5e_hud_push_action_toast(u, msg, rgba_u32(0xFF, 0x64, 0x48, 0xFF), false);
            } else if (r.outcome == FE5E_DSAVE_DEAD) {
                snprintf(msg, sizeof(msg), "PERISHED! (3 FAIL)");
                fe5e_hud_push_action_toast(u, msg, rgba_u32(0xFF, 0x20, 0x20, 0xFF), false);
                kill_unit_from_failed_death_saves(ctx, u);
            }
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E DSAVE] Unit 0x%08X rolled %u -> outcome=%d (OK=%u/3 FAIL=%u/3)",
                u, (unsigned)r.die, (int)r.outcome, (unsigned)r.successes, (unsigned)r.failures
            );
            fe5e_trace_json(
                FE5E_CAT_COMBAT, "death_save",
                "\"unit\":\"0x%08X\",\"round\":%u,\"die\":%u,\"outcome\":%d,\"ok\":%u,\"fail\":%u",
                u, g_init_q.round, (unsigned)r.die, (int)r.outcome, (unsigned)r.successes, (unsigned)r.failures
            );
        }
    }
}

bool fe5e_initiative_is_unit_in_active_group(uint32_t unit_ptr) {
    if (!g_init_q.initialized || unit_ptr < 0x00100000u) return false;
    return fe5e_init_is_unit_active(&g_init_q, unit_ptr);
}

/* Pull a newly revived Blue Player unit into the active Player Initiative group so
 * the player can immediately move them out of danger & use a Bonus Action (BG3 parity!)
 * without granting a duplicate second turn later in the same round. */
void fe5e_initiative_wake_revived_unit(uint32_t unit_ptr) {
    if (!g_init_q.initialized || unit_ptr < 0x00100000u) return;
    if (g_init_q.active_faction != 0u) return;
    for (uint32_t i = 0u; i < g_init_q.count; ++i) {
        if (g_init_q.entries[i].unit_ptr == unit_ptr && g_init_q.entries[i].faction == 0u) {
            g_init_q.entries[i].in_active_group = 1u;
            g_init_q.entries[i].acted           = 0u;
            g_init_q.entries[i].display_rank    = 1u;
            return;
        }
    }
}

static const char *fac_name(uint8_t fac) {
    if (fac == 0u) return "PLAYER";
    if (fac == 1u) return "ENEMY";
    return "ALLY";
}

static void log_active_group(bool new_round) {
    uint32_t active_cnt = 0u;
    uint32_t lead = 0u;
    int16_t top_score = 0;
    for (uint32_t i = 0; i < g_init_q.count; ++i) {
        if (g_init_q.entries[i].in_active_group) {
            if (active_cnt == 0u) {
                lead = g_init_q.entries[i].unit_ptr;
                top_score = g_init_q.entries[i].score;
            }
            active_cnt++;
        }
    }
    fe5e_log_cat(
        FE5E_LVL_INFO, FE5E_CAT_COMBAT,
        "[5E INIT] %sRound %u | Active: %s x%u (Lead 0x%08X, Init %d, 1d%u) | Queue=%u",
        new_round ? "NEW " : "",
        g_init_q.round, fac_name(g_init_q.active_faction), active_cnt,
        lead, (int)top_score, (unsigned)g_init_q.die_sides, g_init_q.count
    );
    fe5e_trace_json(
        FE5E_CAT_COMBAT, "initiative_turn",
        "\"round\":%u,\"new_round\":%d,\"faction\":\"%s\",\"group_size\":%u,"
        "\"lead_unit\":\"0x%08X\",\"top_score\":%d,\"die_sides\":%u,\"total_units\":%u",
        g_init_q.round, new_round ? 1 : 0, fac_name(g_init_q.active_faction),
        active_cnt, lead, (int)top_score, (unsigned)g_init_q.die_sides, g_init_q.count
    );
}

static void announce_newly_joined(const Fe5eInitEntry *joined, uint32_t count) {
    for (uint32_t i = 0u; i < count; ++i) {
        const Fe5eInitEntry *e = &joined[i];
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E INIT] JOINED! %s 0x%08X rolled %d (1d%u=%u, DEX %+d) -> %s",
            fac_name(e->faction), e->unit_ptr, (int)e->score,
            (unsigned)g_init_q.die_sides, (unsigned)e->die_roll, (int)e->dex_mod,
            e->acted ? "NEXT ROUND" : "THIS ROUND"
        );
        fe5e_trace_json(
            FE5E_CAT_COMBAT, "initiative_join",
            "\"round\":%u,\"faction\":\"%s\",\"unit\":\"0x%08X\","
            "\"score\":%d,\"roll\":%u,\"dex_mod\":%d,\"die_sides\":%u,\"acted\":%u",
            g_init_q.round, fac_name(e->faction), e->unit_ptr,
            (int)e->score, (unsigned)e->die_roll, (int)e->dex_mod,
            (unsigned)g_init_q.die_sides, (unsigned)e->acted
        );
        uint32_t col = (e->faction == 0u) ? rgba_u32(0x78, 0xFF, 0x98, 0xFF)
                     : (e->faction == 1u) ? rgba_u32(0xFF, 0x78, 0x58, 0xFF)
                                          : rgba_u32(0x78, 0xE8, 0xFF, 0xFF);
        fe5e_hud_push_action_toast(e->unit_ptr, e->acted ? "JOIN (NEXT)" : "JOINED!", col, e->faction != 0u);
    }
}

/* Called on MapSeq::Create (f_00153628) so every new chapter rolls fresh BG3 Initiative */
void fe5e_initiative_on_map_start(void) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    uint8_t die_sides = (cfg && cfg->initiative_die_mode == 1) ? 20u : 4u;
    fe5e_init_reset(&g_init_q, die_sides);
    fe5e_downed_reset_map();
    fe5e_actions_on_map_start();
    fe5e_camera_on_map_start();
    fe5e_reactions_on_map_start();
    fe5e_free_move_on_map_start();
    g_new_round_effects_pending = true;
    g_round_pan_done_mask   = 0u;
    g_round_event_done_mask = 0u;
    g_phase_serial++;
    memset(g_round_ev_serial, 0, sizeof(g_round_ev_serial));
    g_hud_logged_once        = false;
    g_map_render_in_progress = false;
    g_ai_probe_buf           = 0u;
    g_in_aggro_probe        = false;
    memset(g_toasts, 0, sizeof(g_toasts));
    g_last_banner_text[0]   = '\0';
    g_last_banner_ms        = 0;
}

/* Query whether a unit is currently combat-active in the BG3 Initiative queue */
bool fe5e_initiative_is_unit_in_queue(uint32_t unit_ptr) {
    if (!g_init_q.initialized || unit_ptr < 0x00100000u) return false;
    return fe5e_init_find(&g_init_q, unit_ptr) != NULL;
}

/* Returns true ONLY if unit has genuinely finished its turn this round.
 * In BG3 Initiative mode, units waiting for an upcoming Initiative slot later this round
 * have HAS_ACTED (0x01) temporarily set to lock them — they are NOT done yet! */
bool fe5e_initiative_is_unit_done_this_round(Context *ctx, uint32_t unit_ptr) {
    if (unit_ptr < 0x00100000u) return true;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (cfg && cfg->enable_5e_initiative && g_init_q.initialized) {
        const Fe5eInitEntry *e = fe5e_init_find(&g_init_q, unit_ptr);
        if (e) {
            if (e->acted != 0u) return true;
            if (e->in_active_group != 0u) {
                return (rd32(ctx, unit_ptr + 0x94u) & 0x01u) != 0u;
            }
            return false; /* Upcoming turn later this round -> NOT done */
        }
    }
    return (rd32(ctx, unit_ptr + 0x94u) & 0x01u) != 0u;
}

/* Called right after any unit finishes a move/attack so newly triggered packs roll Initiative immediately! */
void fe5e_initiative_check_aggro_after_action(Context *ctx) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_initiative || !g_init_q.initialized) return;

    probe_dormant_ai_units(ctx, false);

    Fe5eInitUnitInput live[FE5E_MAX_INIT_UNITS];
    uint32_t n = collect_live_map_units(ctx, live, FE5E_MAX_INIT_UNITS);
    if (n == 0u) return;

    ensure_init_rng_seeded(live[0].unit_ptr ^ n ^ g_init_q.round);
    Fe5eInitEntry joined[32];
    uint32_t jn = fe5e_init_sync_units_ex(&g_init_q, &g_init_rng, live, n, joined, 32u);
    if (jn > 0u) {
        announce_newly_joined(joined, jn > 32u ? 32u : jn);
    }
}

/* Called after Playground sandbox / Creative Mode edits or RunTurnEvent reinforcements */
void fe5e_initiative_resync_live(Context *ctx) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_initiative) return;
    probe_dormant_ai_units(ctx, false);
    Fe5eInitUnitInput live[FE5E_MAX_INIT_UNITS];
    uint32_t n = collect_live_map_units(ctx, live, FE5E_MAX_INIT_UNITS);
    if (n == 0u) return;
    ensure_init_rng_seeded(live[0].unit_ptr ^ n);
    bool was_init = g_init_q.initialized;
    Fe5eInitEntry joined[32];
    uint32_t jn = fe5e_init_sync_units_ex(&g_init_q, &g_init_rng, live, n, joined, 32u);
    if (was_init && jn > 0u) {
        announce_newly_joined(joined, jn > 32u ? 32u : jn);
    }
    if (g_init_q.initialized) {
        if (fe5e_init_active_lead_unit(&g_init_q) == 0u) {
            bool nr = false;
            fe5e_init_select_next_group(&g_init_q, cfg->initiative_linked_turns != 0, &nr);
        }
        apply_active_group_mask(ctx);
    }
}

static bool ensure_initiative_initialized(Context *ctx, const Fe5eDebugConfig *cfg) {
    uint8_t want_die = (cfg->initiative_die_mode == 1) ? 20u : 4u;
    if (g_init_q.initialized && g_init_q.die_sides != want_die) {
        /* Hot-reload flip-flop between BG3 1d4 and 5e 1d20 -> cleanly reroll! */
        fe5e_init_reset(&g_init_q, want_die);
    }

    probe_dormant_ai_units(ctx, false);

    Fe5eInitUnitInput live[FE5E_MAX_INIT_UNITS];
    uint32_t n = collect_live_map_units(ctx, live, FE5E_MAX_INIT_UNITS);
    if (n == 0u) return false;

    ensure_init_rng_seeded(live[0].unit_ptr ^ n);
    if (!g_init_q.initialized) {
        fe5e_init_reset(&g_init_q, want_die);
        fe5e_init_sync_units(&g_init_q, &g_init_rng, live, n);
        bool nr = false;
        if (fe5e_init_select_next_group(&g_init_q, cfg->initiative_linked_turns != 0, &nr) == 0u) {
            return false;
        }
        g_new_round_effects_pending = true;
        uint32_t prio_cnt = 0u;
        for (uint32_t i = 0u; i < g_init_q.count; ++i) {
            if (g_init_q.entries[i].round1_priority > 0u) prio_cnt++;
        }
        if (prio_cnt > 0u) {
            char cid[32];
            read_current_chapter_cid(ctx, cid, sizeof(cid));
            fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[INIT] Chapter %s Round-1 opening priority active for %u unit(s)", cid, prio_cnt);
            fe5e_trace_json(FE5E_CAT_COMBAT, "chapter_round1_priority",
                "\"chapter\":\"%s\",\"priority_units\":%u,\"lead_unit\":\"0x%08X\"",
                cid, prio_cnt, fe5e_init_active_lead_unit(&g_init_q));
        }
        log_active_group(true);
    } else {
        Fe5eInitEntry joined[32];
        uint32_t jn = fe5e_init_sync_units_ex(&g_init_q, &g_init_rng, live, n, joined, 32u);
        if (jn > 0u) {
            announce_newly_joined(joined, jn > 32u ? 32u : jn);
        }
        /* If every unit in the active group disappeared (e.g. sandbox clear), select next group */
        if (fe5e_init_active_lead_unit(&g_init_q) == 0u) {
            bool nr = false;
            if (fe5e_init_select_next_group(&g_init_q, cfg->initiative_linked_turns != 0, &nr) == 0u) {
                return false;
            }
            if (nr) g_new_round_effects_pending = true;
            log_active_group(nr);
        }
    }
    return true;
}

/* ============================================================================
 * Hook 1: f_003BCC04 — MapSeq::PhaseBegin
 * ============================================================================ */
void f_003BCC04(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x003BCC04u);
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    bool active = false;

    if (is_entry) {
        fe5e_debug_poll();
        cfg = fe5e_debug_get();
        if (cfg->enable_5e_initiative && ensure_initiative_initialized(ctx, cfg)) {
            uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
            if (ms >= 0x00100000u) {
                wr8(ctx, ms + 0x08u, g_init_q.active_faction);
                active = true;
            }
        }
    }

    __orig_f_003BCC04(ctx);

    if (is_entry && ctx->exit == EXIT_NONE) {
        if (active) {
            apply_active_group_mask(ctx);
            process_active_group_death_saves(ctx, cfg);
            if (cfg && cfg->enable_5e_actions) {
                fe5e_actions_on_phase_begin(ctx, g_init_q.active_faction);
            }
            if (g_init_q.active_faction == 0u) {
                snap_cursor_to_unit(ctx, fe5e_init_active_lead_unit(&g_init_q));
            }
        } else if (cfg && cfg->enable_5e_actions) {
            uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
            if (ms >= 0x00100000u) {
                fe5e_actions_on_phase_begin(ctx, rd8(ctx, ms + 0x08u));
            }
        }
    }
}

/* ============================================================================
 * Hook 2: f_003BC0DC — MapSeq::DispatchPhase (Human vs AI branch)
 * Ensures active_force and unit HAS_ACTED mask are always synced before Human/AI runs.
 * ============================================================================ */
void f_003BC0DC(Context *ctx) {
    if (ctx->r[15] == 0x003BC0DCu) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_initiative && ensure_initiative_initialized(ctx, cfg)) {
            uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
            if (ms >= 0x00100000u) {
                wr8(ctx, ms + 0x08u, g_init_q.active_faction);
                apply_active_group_mask(ctx);
                process_active_group_death_saves(ctx, cfg);
                if (cfg->enable_5e_actions) {
                    fe5e_actions_on_phase_begin(ctx, g_init_q.active_faction);
                }
                if (g_init_q.active_faction == 0u) {
                    snap_cursor_to_unit(ctx, fe5e_init_active_lead_unit(&g_init_q));
                }
            }
        } else if (cfg && cfg->enable_5e_actions) {
            uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
            if (ms >= 0x00100000u) {
                fe5e_actions_on_phase_begin(ctx, rd8(ctx, ms + 0x08u));
            }
        }
    }
    __orig_f_003BC0DC(ctx);
}

/* ============================================================================
 * Hook 3: f_0039802C — MapStatus::AdvancePhase(MapStatus *ms)
 * Replaces Player->Enemy->Ally cycling with BG3 Individual / Linked Initiative!
 * Increments Awakening's real Turn Counter (ms + 0x0A) once per full BG3 Round.
 * ============================================================================ */
void f_0039802C(Context *ctx) {
    if (ctx->r[15] == 0x0039802Cu) {
        fe5e_debug_poll();
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t ms = ctx->r[0];
        if (cfg && cfg->enable_5e_initiative && ms >= 0x00100000u) {
            /* If Game Over was already triggered (e.g. TPK or Lord failed 3 Death Saves), end MapSeq cleanly! */
            if (cfg->enable_5e_death_saves &&
                call_guest_ret_init(ctx, 0x002EADE8u, f_002EADE8, ms, 0u, 0u) != 0u) {
                ctx->r[0]  = 0u;
                ctx->r[15] = ctx->r[14];
                return;
            }
            probe_dormant_ai_units(ctx, true);

            Fe5eInitUnitInput live[FE5E_MAX_INIT_UNITS];
            uint32_t n = collect_live_map_units(ctx, live, FE5E_MAX_INIT_UNITS);
            if (n > 0u) {
                ensure_init_rng_seeded(live[0].unit_ptr ^ n ^ g_init_q.round);
                uint8_t want_die = (cfg->initiative_die_mode == 1) ? 20u : 4u;
                bool was_init = g_init_q.initialized;
                if (!g_init_q.initialized || g_init_q.die_sides != want_die) {
                    fe5e_init_reset(&g_init_q, want_die);
                    was_init = false;
                }
                /* Sync BEFORE finishing active group so active_ref accurately drives BG3 Slot Rule */
                Fe5eInitEntry joined[32];
                uint32_t jn = fe5e_init_sync_units_ex(&g_init_q, &g_init_rng, live, n, joined, 32u);
                if (was_init && jn > 0u) {
                    announce_newly_joined(joined, jn > 32u ? 32u : jn);
                }
                fe5e_init_finish_active_group(&g_init_q);

                bool new_round = false;
                uint32_t sel = fe5e_init_select_next_group(&g_init_q, cfg->initiative_linked_turns != 0, &new_round);
                if (sel > 0u) {
                    g_phase_serial++;
                    if (new_round) {
                        fe5e_actions_on_map_start(); /* Wipe all action states cleanly on every new BG3 Round */
                        fe5e_reactions_on_new_round(); /* Refresh 1 Reaction/round for all units on new Round */
                        g_new_round_effects_pending = true;
                        g_round_pan_done_mask   = 0u;
                        g_round_event_done_mask = 0u;
                        memset(g_round_ev_serial, 0, sizeof(g_round_ev_serial));
                        uint16_t max_turn = rd16(ctx, ms + 0x0Cu);
                        uint16_t cur_turn = rd16(ctx, ms + 0x0Au);
                        if (max_turn != 0u && cur_turn >= max_turn) {
                            /* Respect chapter turn-limit defeat/victory condition! */
                            wr8(ctx, ms + 0x08u, 0u);
                            ctx->r[0]  = 0u;
                            ctx->r[15] = ctx->r[14];
                            return;
                        }
                        if (cur_turn < 999u) {
                            wr16(ctx, ms + 0x0Au, (uint16_t)(cur_turn + 1u));
                        }
                        /* Re-probe AI_AC_Turn units now that Awakening's turn counter incremented! */
                        probe_dormant_ai_units(ctx, false);
                        uint32_t n2 = collect_live_map_units(ctx, live, FE5E_MAX_INIT_UNITS);
                        if (n2 > 0u) {
                            /* Brand-new Round start: newly awakened Turn-N units enter fresh with acted=0! */
                            g_init_q.has_active_ref = false;
                            for (uint32_t i = 0u; i < g_init_q.count; ++i) g_init_q.entries[i].in_active_group = 0u;
                            uint32_t jn2 = fe5e_init_sync_units_ex(&g_init_q, &g_init_rng, live, n2, joined, 32u);
                            if (jn2 > 0u) {
                                announce_newly_joined(joined, jn2 > 32u ? 32u : jn2);
                            }
                            bool dummy_nr = false;
                            fe5e_init_select_next_group(&g_init_q, cfg->initiative_linked_turns != 0, &dummy_nr);
                        }
                    }

                    wr8(ctx, ms + 0x08u, g_init_q.active_faction);
                    if (g_init_q.active_faction < 3u && rd8(ctx, ms + (uint32_t)g_init_q.active_faction) == 1u) {
                        wr8(ctx, ms + 0x09u, g_init_q.active_faction);
                    }
                    if (rd8(ctx, ms + 0x08u) != g_init_q.active_faction) {
                        fe5e_log_cat(
                            FE5E_LVL_ERROR, FE5E_CAT_COMBAT,
                            "[5E INIT] MapStatus+0x08 write mismatch! ms=0x%08X want=%u got=%u",
                            ms, (unsigned)g_init_q.active_faction, (unsigned)rd8(ctx, ms + 0x08u)
                        );
                    }
                    log_active_group(new_round);
                    ctx->r[0]  = 1u;
                    ctx->r[15] = ctx->r[14]; /* Emulate ARM bx lr cleanly */
                    return;
                }
            }
        }
    }
    __orig_f_0039802C(ctx);
}

/* ============================================================================
 * Hooks 4 & 5: f_003BC120 & f_003BC758 — Suppress Phase Banner Spam
 * Skips the 2-second "PLAYER PHASE" / "ENEMY PHASE" banners between individual turns!
 * ============================================================================ */
void f_003BC120(Context *ctx) {
    if (ctx->r[15] == 0x003BC120u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_initiative) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003BC120(ctx);
}

void f_003BC758(Context *ctx) {
    if (ctx->r[15] == 0x003BC758u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_initiative) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003BC758(ctx);
}

/* ============================================================================
 * Hooks 6 & 7: f_003BC398 (Terrain Heal) & f_003BC6A8 (Terrain Damage)
 * Fire once per full BG3 Round instead of repeating on every individual unit turn!
 * ============================================================================ */
void f_003BC398(Context *ctx) {
    if (ctx->r[15] == 0x003BC398u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_initiative && !g_new_round_effects_pending) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003BC398(ctx);
}

void f_003BC6A8(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x003BC6A8u);
    if (is_entry) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_initiative) {
            if (!g_new_round_effects_pending) {
                ctx->r[15] = ctx->r[14];
                return;
            }
            g_new_round_effects_pending = false;
        }
    }
    __orig_f_003BC6A8(ctx);
}

/* ============================================================================
 * Hooks 7b & 7c: f_003BC270 (PanToTurnEvent) & f_003BCAC0 (RunTurnEvent)
 * In vanilla FE, each (Turn, Faction) occurs once per chapter turn. In BG3 Initiative,
 * a faction can act multiple times in the same Round (e.g. Player group 1, Enemy, Player group 2).
 * Without gating, Awakening fires Turn-N Player/Enemy Events TWICE in the same Round,
 * duplicating arriving allies (Virion/Sully in Ch.1!) and enemy reinforcements!
 * Gating by per-Round faction bitmask guarantees each (Round, Faction) event fires AT MOST ONCE.
 * ============================================================================ */
void f_003BC270(Context *ctx) {
    if (ctx->r[15] == 0x003BC270u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_initiative) {
            uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
            uint8_t fac = (ms >= 0x00100000u) ? rd8(ctx, ms + 0x08u) : g_init_q.active_faction;
            if (fac < 3u) {
                uint8_t bit = (uint8_t)(1u << fac);
                if ((g_round_pan_done_mask & bit) != 0u) {
                    ctx->r[15] = ctx->r[14];
                    return;
                }
                g_round_pan_done_mask |= bit;
            }
        }
    }
    __orig_f_003BC270(ctx);
}

void f_003BCAC0(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x003BCAC0u);
    bool ran_event = false;
    if (is_entry) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_initiative) {
            uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
            uint8_t fac = (ms >= 0x00100000u) ? rd8(ctx, ms + 0x08u) : g_init_q.active_faction;
            if (fac < 3u) {
                uint8_t bit = (uint8_t)(1u << fac);
                if ((g_round_event_done_mask & bit) != 0u) {
                    ctx->r[15] = ctx->r[14];
                    return;
                }
                g_round_event_done_mask |= bit;
                ran_event = true;
            }
        }
    }
    __orig_f_003BCAC0(ctx);
    if (is_entry && ctx->exit == EXIT_NONE && ran_event) {
        /* Immediately roll newly arrived allies / reinforcements into the live Initiative queue */
        fe5e_initiative_resync_live(ctx);
    }
}

/* ============================================================================
 * Hook 7d: f_002794E0 — Event::TriggerByType(parent_proc, event_type, arg2, arg3)
 * Master Chapter Script / Story Event / Reinforcement trigger!
 * Verified Awakening event_type enum (all 15 callers in code017..code137):
 *   7/8/9  = Chapter opening / prep / map start (once per chapter)
 *   12 (0x0C, f_003ADBD4) = Turn Start Event (story dialogue, Sully/Virion arrival, reinforcements!)
 *   13 (0x0D, f_003ACD44) = Turn/Phase End Event
 *   14 (0x0E, f_003B798C) = Turn After-Banner Event (Ch.1 tutorials, dialogue, reinforcements!)
 *   15 (0x0F, f_003B78E4) = MapSeq Phase Event
 *   16 (0x10, f_003DB048) = MapSeqAI Phase Event
 *   17/18/22/23/25 = Village, Talk/Area/Mind, Battle, Cursor, Action (NEVER gated!)
 * Allowing each (faction, ev_type in 12..16) ONLY during the FIRST mini-phase of that
 * faction in each BG3 Round guarantees story dialogue, ally arrivals, and reinforcements
 * NEVER replay or duplicate, while letting multi-event chains finish in that first mini-phase!
 * ============================================================================ */
void f_002794E0(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002794E0u);
    uint32_t ev_type = is_entry ? ctx->r[1] : 0u;
    if (is_entry && (ev_type >= 12u && ev_type <= 16u)) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_initiative) {
            uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
            uint8_t fac = (ms >= 0x00100000u) ? rd8(ctx, ms + 0x08u) : g_init_q.active_faction;
            if (fac < 3u) {
                uint32_t slot = ev_type - 12u;
                uint32_t prev = g_round_ev_serial[fac][slot];
                if (prev != 0u && prev != g_phase_serial) {
                    fe5e_trace_json(
                        FE5E_CAT_COMBAT, "event_skip_dup",
                        "\"round\":%u,\"faction\":%u,\"ev_type\":%u,\"first_serial\":%u,\"cur_serial\":%u",
                        g_init_q.round, (unsigned)fac, ev_type, prev, g_phase_serial
                    );
                    ctx->r[0]  = 0u;
                    ctx->r[15] = ctx->r[14];
                    return;
                }
                g_round_ev_serial[fac][slot] = g_phase_serial;
                fe5e_trace_json(
                    FE5E_CAT_COMBAT, "event_allow",
                    "\"round\":%u,\"faction\":%u,\"ev_type\":%u,\"serial\":%u",
                    g_init_q.round, (unsigned)fac, ev_type, g_phase_serial
                );
            }
        }
    }
    __orig_f_002794E0(ctx);
    if (is_entry && ctx->exit == EXIT_NONE && ctx->r[0] != 0u) {
        uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
        uint8_t fac = (ms >= 0x00100000u) ? rd8(ctx, ms + 0x08u) : g_init_q.active_faction;
        fe5e_trace_json(
            FE5E_CAT_COMBAT, "event_started",
            "\"round\":%u,\"faction\":%u,\"ev_type\":%u,\"serial\":%u,\"proc\":\"0x%08X\"",
            g_init_q.round, (unsigned)fac, ev_type, g_phase_serial, ctx->r[0]
        );
    }
}

/* ============================================================================
 * Hook 8: f_001C3850 — ProcMapRender::Draw
 * Projects every live map unit's 3D world position via Camera::WorldToScreen (f_002F502C)
 * and draws a crisp color-coded Turn Order badge ("1", "2", "3"...) right next to each unit
 * on the overworld map, plus a compact bottom-right Action / Movement HUD strip!
 * ============================================================================ */

static void call_guest_void(Context *ctx, uint32_t addr, void (*fn)(Context *), uint32_t arg0, bool has_arg0) {
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr13 = ctx->r[13], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    if (has_arg0) ctx->r[0] = arg0;
    ctx->r[14] = 0u;
    ctx->r[15] = addr;
    fn(ctx);

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = sr13; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
}

static void call_guest_2args(Context *ctx, uint32_t addr, void (*fn)(Context *), uint32_t arg0, uint32_t arg1) {
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr13 = ctx->r[13], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->r[0]   = arg0;
    ctx->r[1]   = arg1;
    ctx->r[14]  = 0u;
    ctx->r[15]  = addr;
    fn(ctx);

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = sr13; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
}

static void call_guest_f0(Context *ctx, uint32_t addr, void (*fn)(Context *), float f0) {
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr13 = ctx->r[13], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->vfp[0] = f2u(f0);
    ctx->r[14]  = 0u;
    ctx->r[15]  = addr;
    fn(ctx);

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = sr13; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
}

static bool project_world_to_screen(Context *ctx, uint32_t camera, float wx, float wy, float wz, float *out_x, float *out_y) {
    uint32_t orig_sp = ctx->r[13];
    uint32_t scratch = (orig_sp - 0x80u) & ~7u;
    if (!init_writable(ctx, scratch, 0x20u)) return false;

    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    mem_write32(ctx, scratch + 0u, f2u(wx));
    mem_write32(ctx, scratch + 4u, f2u(wy));
    mem_write32(ctx, scratch + 8u, f2u(wz));

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->r[13]  = scratch;
    ctx->r[0]   = camera;
    ctx->r[1]   = scratch;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x002F502Cu;
    f_002F502C(ctx);

    float scr_x = u2f(ctx->vfp[0]);
    float scr_y = u2f(ctx->vfp[1]);
    float scr_z = u2f(ctx->vfp[2]);

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = orig_sp; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;

    /* PICA200 NDC Z is in [-1.0, 0.0] (negative!) — accept [-1.05, 1.05] */
    if (scr_z < -1.05f || scr_z > 1.05f || scr_x < -16.0f || scr_x > 412.0f || scr_y < -16.0f || scr_y > 252.0f) {
        return false;
    }
    *out_x = scr_x;
    *out_y = scr_y;
    return true;
}

static float measure_map_label(Context *ctx, const char *text) {
    if (!text || !text[0]) return 0.0f;
    size_t len = strlen(text);
    if (len > 48u) len = 48u;
    uint32_t orig_sp = ctx->r[13];
    uint32_t scratch = (orig_sp - 0x100u) & ~7u;
    if (!init_writable(ctx, scratch, 0x80u)) return (float)len * 6.0f;

    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    uint32_t str_addr = scratch + 0x10u;
    for (size_t i = 0; i < len; ++i) {
        mem_write16(ctx, str_addr + (uint32_t)(i * 2u), (uint16_t)(uint8_t)text[i]);
    }
    mem_write16(ctx, str_addr + (uint32_t)(len * 2u), 0u);

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->r[13]  = scratch;
    ctx->r[0]   = str_addr;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x00302408u;
    f_00302408(ctx);
    int32_t width = (int32_t)ctx->r[0];

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = orig_sp; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;

    if (width <= 0 || width >= 400) return (float)len * 6.0f;
    return (float)width;
}

static void draw_map_label(Context *ctx, float x, float y, uint32_t rgba, const char *text) {
    if (!text || !text[0]) return;
    uint32_t orig_sp = ctx->r[13];
    uint32_t scratch = (orig_sp - 0x100u) & ~7u;
    if (!init_writable(ctx, scratch, 0x80u)) return;

    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    uint32_t str_addr = scratch + 0x10u;
    size_t len = strlen(text);
    if (len > 48u) len = 48u;
    for (size_t i = 0; i < len; ++i) {
        mem_write16(ctx, str_addr + (uint32_t)(i * 2u), (uint16_t)(uint8_t)text[i]);
    }
    mem_write16(ctx, str_addr + (uint32_t)(len * 2u), 0u);

    /* 1px crisp black drop-shadow for readability over bright grass/sand/water tiles */
    mem_write32(ctx, scratch + 0x00u, rgba_u32(0x00, 0x00, 0x00, 0xE8));
    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->r[13]  = scratch;
    ctx->r[0]   = scratch + 0x00u;
    ctx->r[1]   = str_addr;
    ctx->vfp[0] = f2u(x + 1.0f);
    ctx->vfp[1] = f2u(y + 1.0f);
    ctx->vfp[2] = 0u;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x002F0854u;
    f_002F0854(ctx);

    /* Main colored badge */
    mem_write32(ctx, scratch + 0x00u, rgba);
    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->r[13]  = scratch;
    ctx->r[0]   = scratch + 0x00u;
    ctx->r[1]   = str_addr;
    ctx->vfp[0] = f2u(x);
    ctx->vfp[1] = f2u(y);
    ctx->vfp[2] = 0u;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x002F0854u;
    f_002F0854(ctx);

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = orig_sp; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
}

static uint32_t call_guest_ret3(Context *ctx, uint32_t addr, void (*fn)(Context *), uint32_t r0, uint32_t r1, uint32_t r2) {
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

static bool is_active_player_unit(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return false;
    uint32_t force = rd32(ctx, u + 0x6Cu);
    if (force < 0x00100000u || rd8(ctx, force + 0x08u) != 0u) return false;
    uint32_t flags = rd32(ctx, u + 0x94u);
    uint8_t hp = rd8(ctx, u + 0x8Fu);
    return hp > 0u && (flags & (0x01u | 0x04u | 0x20u)) == 0u;
}

static uint32_t pick_hud_action_unit(Context *ctx, uint32_t map_info) {
    /* 1. Active Player unit currently under the continuous circular cursor (or legacy tile cursor) */
    uint32_t fm_hov = fe5e_free_move_get_hovered_unit();
    if (is_active_player_unit(ctx, fm_hov)) {
        return fm_hov;
    }
    uint32_t cursor = rd32(ctx, map_info + 0x18u);
    if (cursor >= 0x00100000u) {
        int32_t cx = (int32_t)u2f(rd32(ctx, cursor + 0x14u));
        int32_t cy = (int32_t)u2f(rd32(ctx, cursor + 0x18u));
        if (cx >= 0 && cx < 32 && cy >= 0 && cy < 32) {
            uint32_t hovered = call_guest_ret3(ctx, 0x002EB280u, f_002EB280, map_info + 0x52u, (uint32_t)cx, (uint32_t)cy);
            if (is_active_player_unit(ctx, hovered)) {
                return hovered;
            }
        }
    }
    /* 2. Currently selected MapMind unit (covers unit picked up during movement / command menu!) */
    uint32_t mind = rd32(ctx, map_info + 0x0Cu);
    if (mind >= 0x00100000u) {
        uint32_t sel = call_guest_ret3(ctx, 0x002EBEC8u, f_002EBEC8, mind, 0u, 0u);
        if (is_active_player_unit(ctx, sel)) {
            return sel;
        }
    }
    /* 3. Active Initiative lead unit (or first un-acted Player unit) */
    if (g_init_q.initialized && g_init_q.active_faction == 0u) {
        for (uint32_t i = 0; i < g_init_q.count; ++i) {
            if (g_init_q.entries[i].in_active_group && is_active_player_unit(ctx, g_init_q.entries[i].unit_ptr)) {
                return g_init_q.entries[i].unit_ptr;
            }
        }
    }
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base >= 0x00100000u) {
        uint32_t u = rd32(ctx, pool_base);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 64) {
            if (is_active_player_unit(ctx, u)) return u;
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    return 0u;
}

static void emit_3d_quad(
    Context *ctx,
    float x0, float y0, float z0,
    float x1, float y1, float z1,
    float x2, float y2, float z2,
    float x3, float y3, float z3,
    uint32_t rgba
) {
    uint32_t v = call_guest_ret_init(ctx, 0x002DE5CCu, f_002DE5CC, 4u, 0u, 0u);
    if (v < 0x004B6000u || !init_writable(ctx, v, 96u)) return;

    const uint32_t u_mid = f2u(0.5f);
    const float xs[4] = { x0, x1, x2, x3 };
    const float ys[4] = { y0, y1, y2, y3 };
    const float zs[4] = { z0, z1, z2, z3 };
    for (int i = 0; i < 4; ++i) {
        uint32_t base = v + (uint32_t)i * 0x18u;
        mem_write32(ctx, base + 0x00u, f2u(xs[i]));
        mem_write32(ctx, base + 0x04u, f2u(ys[i]));
        mem_write32(ctx, base + 0x08u, f2u(zs[i]));
        mem_write32(ctx, base + 0x0Cu, u_mid);
        mem_write32(ctx, base + 0x10u, u_mid);
        mem_write32(ctx, base + 0x14u, rgba);
    }
}

/*
 * Draw 3D ground-hugging translucent red OA Threat Circles with crisp solid outlines
 * directly in Awakening's 3D world perspective pass (f_002F4FF0(0) + f_002DE5CC).
 * Conforms naturally to our 360-deg free camera orbit, pitch, and zoom!
 */
static void draw_3d_oa_threat_circles(Context *ctx, int64_t now_ms) {
    Fe5eThreatZone zones[16];
    int nz = fe5e_reactions_get_threat_zones(ctx, zones, 16);
    if (nz <= 0) return;

    uint32_t g2d = rd32(ctx, FE_TOP2D_TARGET_GLOBAL);
    uint32_t white_tex = (g2d >= 0x00100000u) ? rd32(ctx, g2d + 0x1Cu) : 0u;
    if (white_tex < 0x00100000u) return;

    call_guest_void(ctx, 0x002F50E4u, f_002F50E4, 0u, false);        /* Render::PushState */
    call_guest_void(ctx, 0x002F501Cu, f_002F501C, 0u, false);        /* Render::BeginNewBatch */
    call_guest_void(ctx, 0x002F4FF0u, f_002F4FF0, 0u, true);         /* Render::SetPass(0 = TOP_3D_WORLD) */
    call_guest_void(ctx, 0x002F4FB0u, f_002F4FB0, 0u, true);         /* Render::SetLayer(0 = Ground 3D) */
    call_guest_void(ctx, 0x002F4FC8u, f_002F4FC8, 0u, true);         /* Render::SetDepthTest(0 = OFF, ground overlay) */
    call_guest_2args(ctx, 0x002F4F84u, f_002F4F84, 1u, 0u);          /* Render::SetBlend(1 = ALPHA) */
    call_guest_void(ctx, 0x002F4F9Cu, f_002F4F9C, white_tex, true);  /* Render::SetTexture(white 1x1) */
    call_guest_void(ctx, 0x002F4F4Cu, f_002F4F4C, 0u, false);        /* Render::CommitBatch */

    const int SEGS = 32;
    const float TWO_PI = 6.283185307f;
    float pulse = 0.5f + 0.5f * sinf((float)(now_ms % 60000LL) * 0.010f);

    for (int zi = 0; zi < nz; ++zi) {
        const Fe5eThreatZone *z = &zones[zi];
        float cx = z->wx;
        float cy = z->wy + 0.06f;
        float cz = z->wz;
        float R  = z->radius;

        uint32_t fill_rgba, ring_rgba;
        float r_in, r_out;
        if (z->provoked_by_path) {
            uint8_t fa = (uint8_t)(72 + (int)(pulse * 32.0f));
            uint8_t rg = (uint8_t)(44 + (int)(pulse * 52.0f));
            fill_rgba = rgba_u32(0xFF, 0x2C, 0x26, fa);
            ring_rgba = rgba_u32(0xFF, rg,   0x28, 0xF5);
            r_in      = R - 0.085f;
            r_out     = R + 0.035f;
        } else {
            fill_rgba = rgba_u32(0xE8, 0x24, 0x24, 0x30);
            ring_rgba = rgba_u32(0xFF, 0x3A, 0x34, 0xD8);
            r_in      = R - 0.060f;
            r_out     = R + 0.020f;
        }

        for (int s = 0; s < SEGS; ++s) {
            float a0 = TWO_PI * ((float)s / (float)SEGS);
            float a1 = TWO_PI * ((float)(s + 1) / (float)SEGS);
            float c0 = cosf(a0), s0 = sinf(a0);
            float c1 = cosf(a1), s1 = sinf(a1);

            /* Translucent inner fill disc wedge (center -> inner edge of outline ring) */
            emit_3d_quad(
                ctx,
                cx,              cy, cz,
                cx,              cy, cz,
                cx + c0 * r_in,  cy, cz + s0 * r_in,
                cx + c1 * r_in,  cy, cz + s1 * r_in,
                fill_rgba
            );

            /* Crisp solid outer outline ring */
            emit_3d_quad(
                ctx,
                cx + c0 * r_in,  cy + 0.01f, cz + s0 * r_in,
                cx + c1 * r_in,  cy + 0.01f, cz + s1 * r_in,
                cx + c0 * r_out, cy + 0.01f, cz + s0 * r_out,
                cx + c1 * r_out, cy + 0.01f, cz + s1 * r_out,
                ring_rgba
            );
        }
    }

    /* Never call f_002F501C before PopState — f_002F501C begins a new uncommitted batch! */
    call_guest_void(ctx, 0x002F4E70u, f_002F4E70, 0u, false);        /* Render::PopState */
}

/* Draw pulsing crimson (active Death Saves) or warm gold (Stabilized) 3D rings under BG3 Downed allies! */
static void draw_3d_downed_rings(Context *ctx, int64_t now_ms) {
    if (fe5e_downed_count() == 0u) return;
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return;

    uint32_t g2d = rd32(ctx, FE_TOP2D_TARGET_GLOBAL);
    uint32_t white_tex = (g2d >= 0x00100000u) ? rd32(ctx, g2d + 0x1Cu) : 0u;
    if (white_tex < 0x00100000u) return;

    call_guest_void(ctx, 0x002F50E4u, f_002F50E4, 0u, false);
    call_guest_void(ctx, 0x002F501Cu, f_002F501C, 0u, false);
    call_guest_void(ctx, 0x002F4FF0u, f_002F4FF0, 0u, true);
    call_guest_void(ctx, 0x002F4FB0u, f_002F4FB0, 0u, true);
    call_guest_void(ctx, 0x002F4FC8u, f_002F4FC8, 0u, true);
    call_guest_2args(ctx, 0x002F4F84u, f_002F4F84, 1u, 0u);
    call_guest_void(ctx, 0x002F4F9Cu, f_002F4F9C, white_tex, true);
    call_guest_void(ctx, 0x002F4F4Cu, f_002F4F4C, 0u, false);

    const int SEGS = 28;
    const float TWO_PI = 6.283185307f;
    float pulse = 0.5f + 0.5f * sinf((float)(now_ms % 60000LL) * 0.008f);

    uint32_t u = rd32(ctx, pool_base + 0x00u);
    int guard = 0;
    while (u >= 0x00100000u && guard++ < 128) {
        const Fe5eDownedEntry *de = fe5e_downed_get(u);
        if (de) {
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            uint32_t actor = rd32(ctx, u + 0x7Cu);
            if (actor >= 0x00100000u && init_readable(ctx, actor + 0x04u, 12u)) {
                wx = u2f(mem_read32(ctx, actor + 0x04u));
                wy = u2f(mem_read32(ctx, actor + 0x08u));
                wz = u2f(mem_read32(ctx, actor + 0x0Cu));
            } else {
                wx = (float)(int8_t)rd8(ctx, u + 0x90u) + 0.5f;
                wz = (float)(int8_t)rd8(ctx, u + 0x91u) + 0.5f;
            }
            float cy = wy + 0.07f;
            float r_in  = 0.44f;
            float r_out = 0.56f + pulse * 0.04f;
            uint32_t fill_rgba, ring_rgba;
            if (de->stabilized) {
                fill_rgba = rgba_u32(0xFF, 0xCC, 0x38, (uint8_t)(48 + (int)(pulse * 24.0f)));
                ring_rgba = rgba_u32(0xFF, 0xDE, 0x58, 0xF0);
            } else {
                fill_rgba = rgba_u32(0xE8, 0x1E, 0x1E, (uint8_t)(64 + (int)(pulse * 40.0f)));
                ring_rgba = rgba_u32(0xFF, (uint8_t)(40 + (int)(pulse * 60.0f)), 0x28, 0xF8);
            }
            for (int s = 0; s < SEGS; ++s) {
                float a0 = TWO_PI * ((float)s / (float)SEGS);
                float a1 = TWO_PI * ((float)(s + 1) / (float)SEGS);
                float c0 = cosf(a0), s0 = sinf(a0);
                float c1 = cosf(a1), s1 = sinf(a1);
                emit_3d_quad(ctx,
                    wx, cy, wz, wx, cy, wz,
                    wx + c0 * r_in, cy, wz + s0 * r_in,
                    wx + c1 * r_in, cy, wz + s1 * r_in,
                    fill_rgba);
                emit_3d_quad(ctx,
                    wx + c0 * r_in,  cy + 0.01f, wz + s0 * r_in,
                    wx + c1 * r_in,  cy + 0.01f, wz + s1 * r_in,
                    wx + c0 * r_out, cy + 0.01f, wz + s0 * r_out,
                    wx + c1 * r_out, cy + 0.01f, wz + s1 * r_out,
                    ring_rgba);
            }
        }
        u = rd32(ctx, u + 0x0Cu);
    }

    call_guest_void(ctx, 0x002F4E70u, f_002F4E70, 0u, false);
}

static void draw_overworld_turn_numbers(Context *ctx, bool draw_init_hud, bool draw_action_hud) {
    /* Never display Initiative rolls, Action HUD, or stale toasts during Battle Prep! */
    uint32_t seq_state = rd32(ctx, FE_MAP_SEQ_STATE_ADDR);
    if (seq_state >= 0x00100000u && rd8(ctx, seq_state + 0x3Cu) == 3u) {
        if (g_init_q.initialized || g_init_q.count > 0u) {
            fe5e_initiative_on_map_start();
        }
        return;
    }

    uint32_t map_info = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (map_info < 0x00100000u) return;
    uint32_t camera = rd32(ctx, map_info + 0x14u);
    if (camera < 0x00100000u) return;

    uint32_t g2d = rd32(ctx, FE_TOP2D_TARGET_GLOBAL);
    uint32_t target2d = (g2d >= 0x00100000u) ? rd32(ctx, g2d + 0x08u) : 0u;
    if (target2d < 0x00100000u) return;

    bool init_ready = draw_init_hud && g_init_q.initialized && g_init_q.count > 0u;
    uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
    uint8_t active_fac = init_ready ? g_init_q.active_faction
                                    : ((ms >= 0x00100000u) ? rd8(ctx, ms + 0x08u) : 0u);
    /* Only show Action HUD once combat has actually begun (or when Initiative is disabled) */
    bool show_act = draw_action_hud && (active_fac == 0u) && (!draw_init_hud || init_ready);
    int64_t now_ms = hud_now_ms();
    bool has_live_toasts = (g_last_banner_text[0] != '\0' && (now_ms - g_last_banner_ms) < 2400LL);
    if (!has_live_toasts) {
        for (int ti = 0; ti < FE5E_MAX_ACTION_TOASTS; ++ti) {
            if (g_toasts[ti].duration_ms > 0 && (now_ms - g_toasts[ti].start_ms) < g_toasts[ti].duration_ms) {
                has_live_toasts = true;
                break;
            }
        }
    }
    bool has_downed = (fe5e_downed_count() > 0u);
    if (!init_ready && !show_act && !has_live_toasts && !has_downed) return;

    /* 3D Ground-Hugging OA Threat Circles & BG3 Downed Rings (drawn in 3D Perspective pass before 2D HUD!) */
    if (show_act) {
        draw_3d_oa_threat_circles(ctx, now_ms);
    }
    if (has_downed) {
        draw_3d_downed_rings(ctx, now_ms);
    }

    /* Exact Top-Screen 2D UI Ortho pass (verified in f_003F5FA0 + f_001FC6F8 + f_001FD9B0!):
     *   f_002F50E4()          = PushState
     *   f_003026D8()          = Font::Begin
     *   f_00302690(2)         = Font::SetStyle(2)
     *   f_002F501C()          = BeginNewBatch
     *   f_002F4FF0(1)         = SetPass(1 = TOP_2D_UI)
     *   f_002F4FB0(0xFFFFFFFF)= SetLayer(0xFFFF = TOPMOST 2D UI!)
     *   f_002F4FC8(0)         = Depth test OFF
     *   f_002F4F84(1, 0)      = Alpha blend ON
     *   f_002F0FF8(0.0f)      = Ortho Z = 0.0f
     *   f_002F4F9C(target2d)  = Top-Screen 2D Font target
     *   f_002F4F4C()          = CommitBatch
     */
    call_guest_void(ctx, 0x002F50E4u, f_002F50E4, 0u, false);         /* Render::PushState */
    call_guest_void(ctx, 0x003026D8u, f_003026D8, 0u, false);         /* Font::Begin */
    call_guest_void(ctx, 0x00302690u, f_00302690, 2u, true);          /* Font::SetStyle(2) */
    call_guest_void(ctx, 0x002F501Cu, f_002F501C, 0u, false);         /* Render::BeginNewBatch */
    call_guest_void(ctx, 0x002F4FF0u, f_002F4FF0, 1u, true);          /* Render::SetPass(1 = TOP_2D_UI!) */
    call_guest_void(ctx, 0x002F4FB0u, f_002F4FB0, 0xFFFFFFFFu, true); /* Render::SetLayer(0xFFFF = TOPMOST 2D!) */
    call_guest_void(ctx, 0x002F4FC8u, f_002F4FC8, 0u, true);          /* Render::SetDepthTest(0 = OFF) */
    call_guest_2args(ctx, 0x002F4F84u, f_002F4F84, 1u, 0u);           /* Render::SetBlend(1, 0) */
    call_guest_f0(ctx, 0x002F0FF8u, f_002F0FF8, 0.0f);                /* Render::SetOrthoZ(0.0f) */
    call_guest_void(ctx, 0x002F4F9Cu, f_002F4F9C, target2d, true);    /* Render::SetTarget(top2d) */
    call_guest_void(ctx, 0x002F4F4Cu, f_002F4F4C, 0u, false);         /* Render::CommitBatch */

    /* Compact bottom-right Action / Bonus Action / Reaction / Movement strip (prepared here,
     * drawn AFTER world-space turn numbers so HUD chrome always layers cleanly on top!) */
    bool     have_act_hud = false;
    uint32_t col_act = 0u, col_bns = 0u, col_rct = 0u, col_mov = 0u;
    char     act_buf[12] = "";
    const char *bns_str  = "bns";
    const char *rct_str  = "rct";
    char     mov_buf[44] = "";
    bool     ghost_on    = false;
    float    g_wx = 0.0f, g_wy = 0.0f, g_wz = 0.0f, g_rem_m = 0.0f;
    bool     g_diff = false, g_leash = false, g_overlap = false;

    if (show_act) {
        uint32_t hu = pick_hud_action_unit(ctx, map_info);
        uint8_t act_l = 1u, bns_l = 1u;
        int8_t rem_m = 0, max_m = 0;
        bool partial = false, dashed = false, diseng = false;
        if (hu >= 0x00100000u && fe5e_actions_get_hud_state(ctx, hu, &act_l, &bns_l, &rem_m, &max_m, &partial, &dashed, &diseng)) {
            have_act_hud = true;
            bool has_rct = fe5e_reactions_unit_has_reaction(hu);
            uint8_t act_max = fe5e_actions_get_max_actions(ctx, hu);
            col_act = (act_l >= 2u) ? rgba_u32(0x78, 0xFF, 0x9C, 0xFF)
                    : (act_l >  0u) ? rgba_u32(0x3C, 0xE6, 0x78, 0xFF)
                                    : rgba_u32(0x74, 0x78, 0x84, 0xD0);
            col_bns = (bns_l > 0u) ? rgba_u32(0xFF, 0xA0, 0x30, 0xFF) : rgba_u32(0x74, 0x78, 0x84, 0xD0);
            col_rct = has_rct      ? rgba_u32(0xF0, 0x78, 0xFF, 0xFF) : rgba_u32(0x74, 0x78, 0x84, 0xD0);
            col_mov = (rem_m > 0)  ? (dashed ? rgba_u32(0x88, 0xFF, 0xEA, 0xFF) : rgba_u32(0x68, 0xD4, 0xFF, 0xFF))
                                   : rgba_u32(0x74, 0x78, 0x84, 0xD0);
            bool is_thrt = fe5e_reactions_is_unit_currently_threatened(ctx, hu);
            const Fe5eDebugConfig *fm_cfg = fe5e_debug_get();
            bool use_meters = (fm_cfg && fm_cfg->enable_free_movement != 0);
            uint32_t ghost_u = 0u;
            float g_bud_m = 0.0f;
            ghost_on = use_meters && fe5e_free_move_get_ghost_hud(
                ctx, &ghost_u, &g_wx, &g_wy, &g_wz, &g_rem_m, &g_bud_m, &g_diff, &g_leash, &g_overlap
            );

            if (act_max >= 2u) {
                snprintf(act_buf, sizeof(act_buf), "%s%u", act_l > 0u ? "ACT" : "act", (unsigned)act_l);
            } else {
                snprintf(act_buf, sizeof(act_buf), "%s", act_l > 0u ? "ACT" : "act");
            }
            bns_str = (bns_l > 0u) ? "BNS" : "bns";
            rct_str = has_rct      ? "RCT" : "rct";

            if (use_meters) {
                float disp_rem_m = (ghost_on && ghost_u == hu) ? g_rem_m : (fe5e_actions_get_remaining_mov_f(ctx, hu) * 1.5f);
                float disp_max_m = fe5e_actions_get_total_mov_f(ctx, hu) * 1.5f;
                if (disp_rem_m < 0.05f) disp_rem_m = 0.0f;
                col_mov = (disp_rem_m > 0.05f) ? (dashed ? rgba_u32(0x88, 0xFF, 0xEA, 0xFF) : rgba_u32(0x68, 0xD4, 0xFF, 0xFF))
                                               : rgba_u32(0x74, 0x78, 0x84, 0xD0);
                if (dashed)      snprintf(mov_buf, sizeof(mov_buf), "MOV %.1f/%.1fm DASH%s", disp_rem_m, disp_max_m, is_thrt ? " THRT" : "");
                else if (diseng) snprintf(mov_buf, sizeof(mov_buf), "MOV %.1f/%.1fm SAFE%s", disp_rem_m, disp_max_m, is_thrt ? " THRT" : "");
                else             snprintf(mov_buf, sizeof(mov_buf), "MOV %.1f/%.1fm%s",      disp_rem_m, disp_max_m, is_thrt ? " THRT" : "");
            } else {
                if (dashed)      snprintf(mov_buf, sizeof(mov_buf), "MOV %d/%d DASH%s", (int)rem_m, (int)max_m, is_thrt ? " THRT" : "");
                else if (diseng) snprintf(mov_buf, sizeof(mov_buf), "MOV %d/%d SAFE%s", (int)rem_m, (int)max_m, is_thrt ? " THRT" : "");
                else             snprintf(mov_buf, sizeof(mov_buf), "MOV %d/%d%s",      (int)rem_m, (int)max_m, is_thrt ? " THRT" : "");
            }
        }
    }

    /* 1. World-space Layer (bottom): Turn Order numbers next to every unit in the Initiative queue */
    uint32_t drawn_badges = 0u;
    float first_wx = 0.0f, first_wy = 0.0f, first_wz = 0.0f, first_sx = 0.0f, first_sy = 0.0f;
    bool have_first = false;
    for (uint32_t i = 0; init_ready && i < g_init_q.count; ++i) {
        const Fe5eInitEntry *e = &g_init_q.entries[i];
        uint32_t u = e->unit_ptr;
        if (u < 0x00100000u) continue;
        uint32_t flags = rd32(ctx, u + 0x94u);
        uint8_t hp = rd8(ctx, u + 0x8Fu);
        if (hp == 0u || (flags & (0x20u | 0x04u)) != 0u) continue;

        /* Read live 3D actor position (MapActor = *(Unit + 0x7C), pos at +0x04/+0x08/+0x0C) */
        float wx = 0.0f, wy = 0.0f, wz = 0.0f;
        uint32_t actor = rd32(ctx, u + 0x7Cu);
        if (actor >= 0x00100000u && init_readable(ctx, actor + 0x04u, 12u)) {
            wx = u2f(mem_read32(ctx, actor + 0x04u));
            wy = u2f(mem_read32(ctx, actor + 0x08u));
            wz = u2f(mem_read32(ctx, actor + 0x0Cu));
        } else {
            int8_t ux = (int8_t)rd8(ctx, u + 0x90u);
            int8_t uy = (int8_t)rd8(ctx, u + 0x91u);
            wx = (float)ux + 0.5f;
            wy = 0.0f;
            wz = (float)uy + 0.5f;
        }

        float sx = 0.0f, sy = 0.0f;
        if (!project_world_to_screen(ctx, camera, wx, wy + 0.6f, wz, &sx, &sy)) continue;
        if (!have_first) {
            first_wx = wx; first_wy = wy; first_wz = wz;
            first_sx = sx; first_sy = sy;
            have_first = true;
        }
        drawn_badges++;

        char badge[12];
        uint32_t col;
        if (e->in_active_group) {
            bool is_partial = false;
            if (show_act && e->faction == 0u) {
                fe5e_actions_get_hud_state(ctx, u, NULL, NULL, NULL, NULL, &is_partial, NULL, NULL);
            }
            if ((flags & 0x01u) != 0u) {
                /* Finished its turn inside a Linked Turn! */
                snprintf(badge, sizeof(badge), "-");
                col = rgba_u32(0xA0, 0xA4, 0xB0, 0xC8);
            } else if (is_partial) {
                /* Partially acted (e.g. Action or Bonus Action still available) */
                snprintf(badge, sizeof(badge), "%u+", (unsigned)e->display_rank);
                col = rgba_u32(0xFF, 0xA8, 0x38, 0xFF);
            } else {
                /* Bright Gold with "*" marker for the currently active unit(s) (Linked Turn!) */
                snprintf(badge, sizeof(badge), "%u*", (unsigned)e->display_rank);
                col = rgba_u32(0xFF, 0xEA, 0x45, 0xFF);
            }
        } else if (e->acted || e->display_rank == 0u) {
            /* Already acted this round -> subtle dim dash so the map stays clean */
            snprintf(badge, sizeof(badge), "-");
            col = rgba_u32(0xA0, 0xA4, 0xB0, 0xC8);
        } else {
            /* Upcoming unit this round -> crisp faction-colored turn number */
            snprintf(badge, sizeof(badge), "%u", (unsigned)e->display_rank);
            if (e->faction == 0u)      col = rgba_u32(0x74, 0xD2, 0xFF, 0xFF); /* Player: bright sky-blue */
            else if (e->faction == 1u) col = rgba_u32(0xFF, 0x6E, 0x6E, 0xFF); /* Enemy: crisp coral-red */
            else                       col = rgba_u32(0x78, 0xFF, 0x9C, 0xFF); /* Ally: crisp mint-green */
        }

        draw_map_label(ctx, sx + 7.0f, sy - 11.0f, col, badge);
    }

    /* 2. World-space Floating Tags: Ghost meter, enemy "OA!" markers, and rising action toasts */
    if (have_act_hud && ghost_on) {
        float gsx = 0.0f, gsy = 0.0f;
        if (project_world_to_screen(ctx, camera, g_wx, g_wy + 1.05f, g_wz, &gsx, &gsy)) {
            char gtag[24];
            uint32_t gcol;
            if (g_overlap) {
                snprintf(gtag, sizeof(gtag), "BLOCKED");
                gcol = rgba_u32(0xFF, 0x58, 0x58, 0xFF);
            } else if (g_leash || g_rem_m < 0.05f) {
                snprintf(gtag, sizeof(gtag), "0.0m MAX");
                gcol = rgba_u32(0xFF, 0xD2, 0x48, 0xFF);
            } else if (g_diff) {
                snprintf(gtag, sizeof(gtag), "%.1fm 2x", g_rem_m);
                gcol = rgba_u32(0xFF, 0xC8, 0x50, 0xFF);
            } else {
                snprintf(gtag, sizeof(gtag), "%.1fm", g_rem_m);
                gcol = rgba_u32(0x9A, 0xF4, 0xFF, 0xFF);
            }
            float gx_px = gsx - (float)strlen(gtag) * 3.0f;
            if (gx_px < 4.0f) gx_px = 4.0f;
            if (gx_px > 340.0f) gx_px = 340.0f;
            draw_map_label(ctx, gx_px, gsy - 16.0f, gcol, gtag);
        }
    }

    uint32_t oa_reactors[16];
    int oa_n = show_act ? fe5e_reactions_preview_oa_threats(ctx, oa_reactors, 16) : 0;
    uint32_t oa_col = 0u;
    if (oa_n > 0) {
        uint8_t pulse_g = ((now_ms / 180LL) & 1LL) ? 0x38u : 0x88u;
        oa_col = rgba_u32(0xFF, pulse_g, 0x38, 0xFF);
        for (int oi = 0; oi < oa_n; ++oi) {
            uint32_t ru = oa_reactors[oi];
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            uint32_t actor = rd32(ctx, ru + 0x7Cu);
            if (actor >= 0x00100000u && init_readable(ctx, actor + 0x04u, 12u)) {
                wx = u2f(mem_read32(ctx, actor + 0x04u));
                wy = u2f(mem_read32(ctx, actor + 0x08u));
                wz = u2f(mem_read32(ctx, actor + 0x0Cu));
            } else {
                wx = (float)(int8_t)rd8(ctx, ru + 0x90u) + 0.5f;
                wz = (float)(int8_t)rd8(ctx, ru + 0x91u) + 0.5f;
            }
            float sx = 0.0f, sy = 0.0f;
            if (project_world_to_screen(ctx, camera, wx, wy + 1.05f, wz, &sx, &sy)) {
                draw_map_label(ctx, sx - 11.0f, sy - 16.0f, oa_col, "OA!");
            }
        }
    }

    if (draw_action_hud) {
        for (int ti = 0; ti < FE5E_MAX_ACTION_TOASTS; ++ti) {
            Fe5eActionToast *t = &g_toasts[ti];
            if (t->duration_ms <= 0 || t->unit_ptr < 0x00100000u) continue;
            int64_t elapsed = now_ms - t->start_ms;
            if (elapsed < 0 || elapsed >= t->duration_ms) {
                t->duration_ms = 0;
                continue;
            }
            float prog = (float)elapsed / (float)t->duration_ms; /* 0.0 -> 1.0 */
            float rise_px = prog * 18.0f;
            uint8_t alpha = (prog < 0.70f) ? 0xFFu : (uint8_t)(255.0f * (1.0f - (prog - 0.70f) / 0.30f));
            if (alpha < 12u) continue;

            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            uint32_t actor = (t->unit_ptr >= 0x00100000u) ? rd32(ctx, t->unit_ptr + 0x7Cu) : 0u;
            if (actor >= 0x00100000u && init_readable(ctx, actor + 0x04u, 12u)) {
                wx = u2f(mem_read32(ctx, actor + 0x04u));
                wy = u2f(mem_read32(ctx, actor + 0x08u));
                wz = u2f(mem_read32(ctx, actor + 0x0Cu));
            } else if (t->has_world_pos) {
                /* Unit fell / left the map -> keep floating toast visibly over the exact spot! */
                wx = t->wx;
                wy = t->wy;
                wz = t->wz;
            } else {
                int8_t utx = (int8_t)rd8(ctx, t->unit_ptr + 0x90u);
                int8_t utz = (int8_t)rd8(ctx, t->unit_ptr + 0x91u);
                if (utx < 0 || utz < 0) continue;
                wx = (float)utx + 0.5f;
                wz = (float)utz + 0.5f;
            }
            float sx = 0.0f, sy = 0.0f;
            if (project_world_to_screen(ctx, camera, wx, wy + 1.15f, wz, &sx, &sy)) {
                uint32_t col = (t->rgba & 0x00FFFFFFu) | ((uint32_t)alpha << 24);
                float tw = measure_map_label(ctx, t->label);
                float tx = sx - tw * 0.5f;
                if (tx < 4.0f) tx = 4.0f;
                if (tx + tw > 394.0f) tx = 394.0f - tw;
                if (tx < 4.0f) tx = 4.0f;
                draw_map_label(ctx, tx, sy - 16.0f - rise_px, col, t->label);
            }
        }
    }

    /* 2b. BG3 Downed Death Saving Throw pips floating above every Downed unit! */
    if (has_downed) {
        uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
        if (pool_base >= 0x00100000u) {
            call_guest_void(ctx, 0x00302690u, f_00302690, 3u, true); /* UI_S */
            uint32_t du = rd32(ctx, pool_base + 0x00u);
            int guard = 0;
            while (du >= 0x00100000u && guard++ < 128) {
                const Fe5eDownedEntry *de = fe5e_downed_get(du);
                if (de) {
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    uint32_t actor = rd32(ctx, du + 0x7Cu);
                    if (actor >= 0x00100000u && init_readable(ctx, actor + 0x04u, 12u)) {
                        wx = u2f(mem_read32(ctx, actor + 0x04u));
                        wy = u2f(mem_read32(ctx, actor + 0x08u));
                        wz = u2f(mem_read32(ctx, actor + 0x0Cu));
                    } else {
                        wx = (float)(int8_t)rd8(ctx, du + 0x90u) + 0.5f;
                        wz = (float)(int8_t)rd8(ctx, du + 0x91u) + 0.5f;
                    }
                    float sx = 0.0f, sy = 0.0f;
                    if (project_world_to_screen(ctx, camera, wx, wy + 1.15f, wz, &sx, &sy)) {
                        if (de->stabilized) {
                            const char *st_s = "STABLE";
                            float tw = measure_map_label(ctx, st_s);
                            draw_map_label(ctx, sx - tw * 0.5f, sy - 14.0f, rgba_u32(0xFF, 0xDE, 0x58, 0xFF), st_s);
                        } else {
                            char ok_s[8], fl_s[8];
                            snprintf(ok_s, sizeof(ok_s), "%c%c%c",
                                     de->successes >= 1u ? 'O' : '.',
                                     de->successes >= 2u ? 'O' : '.',
                                     de->successes >= 3u ? 'O' : '.');
                            snprintf(fl_s, sizeof(fl_s), "%c%c%c",
                                     de->failures >= 1u ? 'X' : '.',
                                     de->failures >= 2u ? 'X' : '.',
                                     de->failures >= 3u ? 'X' : '.');
                            float w_ok = measure_map_label(ctx, ok_s);
                            float w_fl = measure_map_label(ctx, fl_s);
                            float tot  = w_ok + 4.0f + w_fl;
                            float px   = sx - tot * 0.5f;
                            draw_map_label(ctx, px,              sy - 14.0f, rgba_u32(0x50, 0xFF, 0x98, 0xFF), ok_s);
                            draw_map_label(ctx, px + w_ok + 4.0f, sy - 14.0f, rgba_u32(0xFF, 0x44, 0x38, 0xFF), fl_s);
                        }
                    }
                }
                du = rd32(ctx, du + 0x0Cu);
            }
            call_guest_void(ctx, 0x00302690u, f_00302690, 2u, true); /* Restore UI_M */
        }
    }

    /* 3. Screen-space HUD Layer (topmost, always renders cleanly ABOVE world-space turn numbers!):
     *    - Bottom-right Action Economy strip (ACT / BNS / RCT / MOV)
     *    - OA RISK! warning banner above the Action strip
     *    - Top-right Action / Opportunity Attack banner (drops cleanly beneath the native
     *      top-right Unit Name Plate whenever that plate is occupying the corner!) */
    if (have_act_hud) {
        call_guest_void(ctx, 0x00302690u, f_00302690, 3u, true); /* Font::SetStyle(3 = UI_S) */
        float w_act = measure_map_label(ctx, act_buf);
        float w_bns = measure_map_label(ctx, bns_str);
        float w_rct = measure_map_label(ctx, rct_str);
        float w_mov = measure_map_label(ctx, mov_buf);
        const float tok_gap = 6.0f;
        float total_w = w_act + tok_gap + w_bns + tok_gap + w_rct + tok_gap + w_mov;
        float x0 = 394.0f - total_w;
        if (x0 < 6.0f) x0 = 6.0f;
        const float ay = 224.0f;

        draw_map_label(ctx, x0,                                                           ay, col_act, act_buf);
        draw_map_label(ctx, x0 + w_act + tok_gap,                                         ay, col_bns, bns_str);
        draw_map_label(ctx, x0 + w_act + tok_gap + w_bns + tok_gap,                       ay, col_rct, rct_str);
        draw_map_label(ctx, x0 + w_act + tok_gap + w_bns + tok_gap + w_rct + tok_gap,     ay, col_mov, mov_buf);
        call_guest_void(ctx, 0x00302690u, f_00302690, 2u, true); /* Restore Font::SetStyle(2 = UI_M) */
    }

    if (oa_n > 0) {
        call_guest_void(ctx, 0x00302690u, f_00302690, 3u, true); /* Font::SetStyle(3 = UI_S) */
        const char *oa_warn = "OA RISK! (Disengage)";
        float oa_x = 394.0f - measure_map_label(ctx, oa_warn);
        if (oa_x < 6.0f) oa_x = 6.0f;
        draw_map_label(ctx, oa_x, 211.0f, oa_col, oa_warn);
        call_guest_void(ctx, 0x00302690u, f_00302690, 2u, true); /* Restore Font::SetStyle(2 = UI_M) */
    }

    /* BG3 Throw Aiming bottom-center HUD preview banner */
    {
        extern bool fe5e_throw_ui_get_hud_banner(char *out_l1, size_t n1, char *out_l2, size_t n2, uint32_t *out_rgba);
        char th_l1[96], th_l2[64];
        uint32_t th_col = 0u;
        if (fe5e_throw_ui_get_hud_banner(th_l1, sizeof(th_l1), th_l2, sizeof(th_l2), &th_col)) {
            call_guest_void(ctx, 0x00302690u, f_00302690, 3u, true); /* Font::SetStyle(3 = UI_S) */
            float w1 = measure_map_label(ctx, th_l1);
            float w2 = measure_map_label(ctx, th_l2);
            float x1 = (400.0f - w1) * 0.5f;
            float x2 = (400.0f - w2) * 0.5f;
            if (x1 < 6.0f) x1 = 6.0f;
            if (x2 < 6.0f) x2 = 6.0f;
            draw_map_label(ctx, x1, 198.0f, th_col, th_l1);
            draw_map_label(ctx, x2, 211.0f, rgba_u32(0xE8, 0xF0, 0xFF, 0xFF), th_l2);
            call_guest_void(ctx, 0x00302690u, f_00302690, 2u, true); /* Restore Font::SetStyle(2 = UI_M) */
        }
    }

    if (draw_action_hud && g_last_banner_text[0] != '\0') {
        int64_t bel = now_ms - g_last_banner_ms;
        if (bel >= 0 && bel < 2400LL) {
            float bp = (float)bel / 2400.0f;
            uint8_t ba = (bp < 0.75f) ? 0xFFu : (uint8_t)(255.0f * (1.0f - (bp - 0.75f) / 0.25f));
            if (ba >= 12u) {
                uint32_t bcol = (g_last_banner_rgba & 0x00FFFFFFu) | ((uint32_t)ba << 24);
                call_guest_void(ctx, 0x00302690u, f_00302690, 3u, true); /* Font::SetStyle(3 = UI_S) */
                draw_map_label(ctx, 6.0f, 224.0f, bcol, g_last_banner_text);
                call_guest_void(ctx, 0x00302690u, f_00302690, 2u, true); /* Restore Font::SetStyle(2 = UI_M) */
            }
        } else {
            g_last_banner_text[0] = '\0';
        }
    }

    if (init_ready && !g_hud_logged_once) {
        g_hud_logged_once = true;
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E INIT HUD] Draw active! cam=0x%08X target2d=0x%08X drawn=%u/%u first=(%.2f,%.2f,%.2f)->(%.1f,%.1f)",
            camera, target2d, drawn_badges, g_init_q.count,
            first_wx, first_wy, first_wz, first_sx, first_sy
        );
        fe5e_trace_json(
            FE5E_CAT_COMBAT, "initiative_hud",
            "\"cam\":\"0x%08X\",\"target2d\":\"0x%08X\",\"drawn\":%u,\"total\":%u,"
            "\"wx\":%.2f,\"wy\":%.2f,\"wz\":%.2f,\"sx\":%.1f,\"sy\":%.1f",
            camera, target2d, drawn_badges, g_init_q.count,
            first_wx, first_wy, first_wz, first_sx, first_sy
        );
    }

    call_guest_void(ctx, 0x00302390u, f_00302390, 0u, false); /* Font::End */
    call_guest_void(ctx, 0x002F4E70u, f_002F4E70, 0u, false); /* Render::PopState */
}

extern void fe5e_free_move_pre_map_render(Context *ctx);
extern void fe5e_free_move_post_map_render(Context *ctx);

/* Mirrors ProcMapRender::Draw (f_001C3850)'s own visibility gate so overworld turn
 * numbers, rings, and map HUD NEVER bleed onto 3D Battle Animations or story cutscenes! */
static bool is_map_scene_visible(Context *ctx) {
    uint32_t mgr_gptr = rd32(ctx, 0x001C3894u);
    uint32_t mgr      = (mgr_gptr >= 0x00100000u) ? rd32(ctx, mgr_gptr) : 0u;
    if (mgr < 0x00100000u) return false;
    if ((rd8(ctx, mgr + 0x24u) & 1u) != 0u) return false; /* Hidden during 3D Battle / Cutscene */
    if (rd32(ctx, mgr + 0x30u) != 0u) return false;       /* Blocking full-screen scene active */
    uint32_t mi_gptr  = rd32(ctx, 0x001C3898u);
    uint32_t mi       = (mi_gptr >= 0x00100000u) ? rd32(ctx, mi_gptr) : 0u;
    return (mi >= 0x00100000u);
}

void f_001C3850(Context *ctx) {
    if (ctx->r[15] == 0x001C3850u) {
        bool map_vis = is_map_scene_visible(ctx);
        g_map_render_in_progress = map_vis;
        if (map_vis) {
            fe5e_sync_bow_ranges(ctx);
            fe5e_free_move_pre_map_render(ctx);
        }
    }
    __orig_f_001C3850(ctx);

    /* Persistent static guard survives 3dsrecomp EXIT_BUDGET / EXIT_SVC yields! */
    if (ctx->exit == EXIT_NONE && g_map_render_in_progress) {
        g_map_render_in_progress = false;
        fe5e_free_move_post_map_render(ctx);
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg) {
            /* Vanilla MapModel::Update (f_003F3F44) sets skip_top_clear=2 assuming the fixed
             * -50 deg camera never sees past the map border. With 360° Free Camera, pitching low
             * on indoor maps (e.g. Ch. 6) exposes the uncleared shared VRAM framebuffer holding
             * the Bottom Screen! Resetting 2 -> 0 forces f_003158B4 to clear Top Screen to black. */
            if (cfg->enable_free_camera && rd8(ctx, FE_SKIP_TOP_CLEAR_ADDR) == 2u) {
                wr8(ctx, FE_SKIP_TOP_CLEAR_ADDR, 0u);
            }
            bool draw_init = (cfg->enable_5e_initiative != 0 && cfg->show_overworld_turn_nums != 0);
            bool draw_act  = (cfg->enable_5e_actions != 0);
            if (draw_init || draw_act) {
                draw_overworld_turn_numbers(ctx, draw_init, draw_act);
            }
        }
    }
}
