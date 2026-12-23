#include "recomp.h"
#include "fe5e_actions.h"
#include "fe5e_camera.h"
#include "fe5e_debug.h"
#include "fe5e_free_move.h"
#include "fe5e_log.h"
#include "fe5e_reactions.h"
#include "fe5e_rules.h"

extern int fe5e_job_ptr_to_idx(Context *ctx, uint32_t job_ptr);

#include <math.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Verified Awakening MapInfo / UnitPool / MapStatus globals */
#define FE_MAP_INFO_PTR_ADDR    0x004D1120u /* MapInfo* (+0x04=MapMove*, +0x0C=MapMind*, +0x18=Cursor*, +0x1C=MapTarget*, +0x52=UnitGrid) */
#define FE_UNIT_POOL_PTR_ADDR   0x004D1104u /* UnitPool* (faction 0/1/2 linked lists, stride 0x0C) */
#define FE_MAP_STATUS_PTR_ADDR  0x004D1850u /* MapStatus* (+0x08=active_force) */
#define FE_MAP_SEQ_STATE_ADDR   0x004D5E2Cu /* MapSeq state ptr (+0x3C == 3 during Battle Prep formation mode) */

/* Original recompiled functions hooked via hooks.json */
extern void __orig_f_0016040C(Context *ctx); /* MapSeqMind::Dispatch */
extern void __orig_f_00160034(Context *ctx); /* MapSeqMind::FinishAction */
extern void __orig_f_002E65DC(Context *ctx); /* MapRange::CalcUnitRange */
extern void __orig_f_00177040(Context *ctx); /* MapSeqHuman::TickIdle (auto-enter move state after Dash) */
extern void __orig_f_00177ED4(Context *ctx); /* MapSeqHuman::OnConfirmTile */
extern void __orig_f_001DC1D4(Context *ctx); /* mapUnitCommand::Attack::CheckUsability */
extern void __orig_f_001DBD0C(Context *ctx); /* mapUnitCommand::Dance::CheckUsability */
extern void __orig_f_001DB8F4(Context *ctx); /* mapUnitCommand::Rod::CheckUsability */
extern void __orig_f_0018714C(Context *ctx); /* mapItemMenu::Rod::CheckUsability */
extern void __orig_f_001DA1C0(Context *ctx); /* mapItemSubMenu::Use::CheckUsability */
extern void __orig_f_001DBC34(Context *ctx); /* mapUnitCommand::Cheer::CheckUsability (Rally / Dash / Disengage) */
extern void __orig_f_001DBCF0(Context *ctx); /* mapUnitCommand::Cheer::GetName */
extern void __orig_f_001DBCD8(Context *ctx); /* mapUnitCommand::Cheer::GetHelp */
extern void __orig_f_001DBC68(Context *ctx); /* mapUnitCommand::Cheer::Decide */
extern void __orig_f_0030071C(Context *ctx); /* Menu::InitItems (injects Dash & Disengage into MapUnitCommand) */
extern void __orig_f_001DB2FC(Context *ctx); /* mapUnitCommand::TreasureBox::CheckUsability (Chest) */
extern void __orig_f_001DB9B4(Context *ctx); /* mapUnitCommand::Door::CheckUsability */
extern void __orig_f_001DBFFC(Context *ctx); /* mapUnitCommand::Visit::CheckUsability */
extern void __orig_f_001DC308(Context *ctx); /* mapUnitCommand::United::CheckUsability (Pair Up) */
extern void __orig_f_001DB6D0(Context *ctx); /* mapUnitCommand::UnitedChange::CheckUsability (Switch: Free before Action, locked after Action) */
extern void __orig_f_001DB77C(Context *ctx); /* mapUnitCommand::UnitedChange::Decide (Switch) */
extern void __orig_f_001DB8AC(Context *ctx); /* MapUnitCommandItem::Cancel (B-button exit after Trade/Convoy/Switch/Transfer) */
extern void __orig_f_001DB820(Context *ctx); /* mapUnitCommand::MapUnitCommand::OnCancel (committed exit -> keep active) */
extern void __orig_f_001DBEB4(Context *ctx); /* mapUnitCommand::Trade::CheckUsability (1x/turn Free Trade) */
extern void __orig_f_001DA8F4(Context *ctx); /* mapItemSubMenu::Trade::CheckUsability (1x/turn Free Trade from Item menu) */
extern void __orig_f_001DAF88(Context *ctx); /* mapUnitCommand::Transporter::CheckUsability (1x/turn Free Convoy) */
extern void __orig_f_001DB458(Context *ctx); /* mapUnitCommand::UnitedTrade::CheckUsability (1x/turn Free Transfer) */
extern void __orig_f_003C5414(Context *ctx); /* AIThink::Execute (up-front smart BG3 AI Dash) */
extern void __orig_f_002CD408(Context *ctx); /* Unit::GetMov (2x Mov during single-pass AI Dash plan/path) */

/* Native Awakening helper functions */
extern void f_002EBEC8(Context *ctx); /* MapMind::GetUnit(mind) -> Unit* */
extern void f_002EB2E8(Context *ctx); /* MapMind::GetTargetUnit(mind) -> Unit* */
extern void f_002EBAE8(Context *ctx); /* MapMind::Init(mind, unit) */
extern void f_002F5594(Context *ctx); /* ItemSlot::GetItemData(unit_item_slot_ptr) -> ItemData* */
extern void f_002D4D3C(Context *ctx); /* Unit::CanUseItem(unit, item_data, in_map) -> int */
extern void f_002E6CC8(Context *ctx); /* Unit::CanEquipWeapon(unit, item_data, flags) -> int */
extern void f_002BC20C(Context *ctx); /* Unit::CanRally(unit, x, y) -> int */
extern void f_002EB280(Context *ctx); /* MapGrid::GetUnitAt(grid, x, y) -> Unit* */
extern void f_002F3AC0(Context *ctx); /* Unit::GetMaxHp(unit, flags) -> int */
extern void f_0031521C(Context *ctx); /* Heap::Alloc(size) -> void* */
extern void f_002DD354(Context *ctx); /* MapUnitCommandItem::Ctor(obj) -> obj */
extern void f_001DBE10(Context *ctx); /* mapUnitCommand::Fixed::Decide (Wait -> MapSeqMind) */
extern void f_00177C50(Context *ctx); /* MapSeqHuman::SelectUnitAtCursor(human_proc) -> int */
extern void f_00397F68(Context *ctx); /* MapStatus::IsPhaseAutoEnding(map_status) -> int */
extern void f_002EB31C(Context *ctx); /* MapHUD::ShowUnitCard(unit, flags) */
extern void f_00199178(Context *ctx); /* MapBattle::Create(parent_proc) — blocking native Overworld MapBattle */

/* Overworld floating action indicator & aggro-probe bridge (implemented in fe5e_initiative_hooks.c) */
extern void fe5e_hud_push_action_toast(uint32_t unit_ptr, const char *label, uint32_t rgba, bool is_ai);
extern void fe5e_initiative_check_aggro_after_action(Context *ctx);
extern void fe5e_camera_set_unit_facing_delta(uint32_t unit_ptr, int dx, int dz);
extern void fe5e_camera_set_unit_facing_deg(uint32_t unit_ptr, float world_deg);
extern bool fe5e_reactions_is_oa_seq_active_for_proc(uint32_t proc_ptr);
extern int  fe5e_reactions_dispatch_oa_step(
    Context *ctx,
    uint32_t proc_ptr,
    uint32_t mind_ptr,
    uint32_t mover_ptr,
    bool *io_has_fm_trail,
    float *io_fm_spent,
    Fe5eVec2 *io_fm_pts,
    int *io_fm_npts,
    bool *out_mover_killed
);
extern void fe5e_reactions_on_unit_turn_begin(uint32_t unit_ptr);
extern void fe5e_reactions_capture_move_path(Context *ctx, uint32_t unit_ptr);
extern int  fe5e_free_move_prepare_confirm(Context *ctx, uint32_t unit_ptr);
extern bool fe5e_free_move_get_unit_world_pos(Context *ctx, uint32_t unit_ptr, float *out_wx, float *out_wz);
extern void fe5e_free_move_on_pair_switch(Context *ctx, uint32_t old_lead, uint32_t new_lead);
extern void fe5e_free_move_on_idle_tick_pre(Context *ctx, uint32_t human_ptr);
extern uint32_t fe5e_free_move_on_idle_tick_post(Context *ctx, uint32_t human_ptr);
extern bool fe5e_free_move_on_mind_dispatch(
    uint32_t unit_ptr,
    float *out_spent_units,
    Fe5eVec2 *out_pts,
    int *out_npts,
    int max_pts
);
extern bool fe5e_free_move_plan_ai_turn(
    Context *ctx,
    uint32_t u,
    uint32_t mind,
    uint8_t orig_mind_id,
    bool allow_dash,
    bool allow_disengage,
    bool is_disengaged,
    int actions_left,
    bool kite_only_pass,
    bool *out_used_dash,
    bool *out_used_disengage,
    bool *out_used_kite
);
extern bool fe5e_free_move_unit_wants_post_attack_kite(Context *ctx, uint32_t u);

#define FE_VTABLE_MAP_UNIT_CMD   0x0049FE60u /* mapUnitCommand::MapUnitCommand */
#define FE_VTABLE_CMD_CHEER      0x004A01ACu /* mapUnitCommand::Cheer (reused for Dash & Disengage) */
#define FE_VTABLE_CMD_FIXED      0x004A02C4u /* mapUnitCommand::Fixed (Wait) */

typedef struct Fe5ePendingMind {
    bool     valid;
    uint32_t unit_ptr;
    uint32_t target_ptr;
    uint8_t  mind_id;
    uint8_t  committed_free_mask;
    uint16_t item_id;
    int8_t   start_x;
    int8_t   start_y;
    int8_t   dest_x;
    int8_t   dest_y;
    int8_t   grid_cost;
    int8_t   move_cost;
    bool     has_free_move_cost;
    float    free_move_cost;
    int8_t   full_mov;
} Fe5ePendingMind;

/* Persistent post-hook state for f_00160034 so it survives 3dsrecomp EXIT_BUDGET/EXIT_SVC yields! */
typedef struct Fe5eFinishPostState {
    bool           active;
    bool           keep_active;
    bool           is_ai_unit;
    bool           was_player_dash;
    uint32_t       unit_ptr;
    uint32_t       saved_gf_bits;
    uint8_t        log_mind_id;
    uint16_t       log_item_id;
    const char    *log_cmd_str;
    Fe5eActionCost log_cost;
    int8_t         log_move_cost;
    int8_t         log_full_mov;
    int8_t         log_sx, log_sy, log_dx, log_dy, log_gcost;
    uint8_t        log_act_left;
    uint8_t        log_bns_left;
    int8_t         log_rem_mov;
} Fe5eFinishPostState;

static Fe5eActionTable     g_actions;
static Fe5ePendingMind     g_pending_mind;
static Fe5eFinishPostState g_finish_post;
static struct {
    bool     active;
    uint32_t old_lead;
    uint32_t new_lead;
} g_switch_post;
static Fe5eCustomAction    g_pending_custom_mind     = FE5E_CUSTOM_NONE;
static uint8_t          g_pending_menu_exit_flags = 0u;
static uint32_t         g_dash_reselect_unit      = 0u; /* One-shot: auto-enter Move state right after Dash */
static uint32_t         g_ai_dash_boost_unit      = 0u; /* Non-zero while Unit::GetMov returns 2x Mov for single-pass AI Dash */
static uint32_t         g_ai_dash_active_unit     = 0u; /* Tracks current single-pass AI Dash unit for telemetry & FinishAction */
static uint32_t         g_ai_disengage_active_unit = 0u;/* Tracks current BG3 AI Disengage unit (immune to OAs!) */
static uint32_t         g_ai_kite_pending_unit    = 0u; /* Unit queued for a 1-shot post-attack Split Movement kite pass */
static uint32_t         g_ai_kite_active_unit     = 0u; /* Tracks currently executing post-attack kite walk */
static bool             g_in_ai_think             = false;
static uint32_t         g_dash_cmd_obj        = 0u;
static uint32_t         g_disengage_cmd_obj   = 0u;
static uint32_t         g_cmd_scratch_buf     = 0u; /* 1024B guest heap: [0..127]=item ptr array, [128..]=UTF-16LE strings */
static uint32_t         g_str_dash_name       = 0u;
static uint32_t         g_str_dash_help       = 0u;
static uint32_t         g_str_diseng_name     = 0u;
static uint32_t         g_str_diseng_help     = 0u;

static bool act_readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages || len == 0u) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    return ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static bool act_writable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x004B6000u || !ctx || len == 0u || (addr + len - 1u) < addr) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    if (ctx->write_pages && ctx->write_pages[p0] != NULL && ctx->write_pages[p1] != NULL) {
        return true;
    }
    return ctx->read_pages && ctx->host != NULL &&
           ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static uint8_t rd8(Context *ctx, uint32_t a) {
    return act_readable(ctx, a, 1u) ? mem_read8(ctx, a) : 0u;
}
static uint16_t rd16(Context *ctx, uint32_t a) {
    return act_readable(ctx, a, 2u) ? mem_read16(ctx, a) : 0u;
}
static uint32_t rd32(Context *ctx, uint32_t a) {
    return act_readable(ctx, a, 4u) ? mem_read32(ctx, a) : 0u;
}
static void wr32(Context *ctx, uint32_t a, uint32_t v) {
    if (act_writable(ctx, a, 4u)) mem_write32(ctx, a, v);
}

static uint32_t call_guest_ret(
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

static uint32_t get_mind_ptr(Context *ctx) {
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    return (mi >= 0x00100000u) ? rd32(ctx, mi + 0x0Cu) : 0u;
}

static uint32_t get_mind_unit(Context *ctx) {
    uint32_t mind = get_mind_ptr(ctx);
    if (mind < 0x00100000u) return 0u;
    uint32_t u = call_guest_ret(ctx, 0x002EBEC8u, f_002EBEC8, mind, 0u, 0u);
    return (u >= 0x00100000u) ? u : 0u;
}

static uint8_t get_unit_faction(Context *ctx, uint32_t u) {
    uint32_t force = rd32(ctx, u + 0x6Cu);
    return (force >= 0x00100000u) ? rd8(ctx, force + 0x08u) : 0xFFu;
}

static int8_t get_unit_full_mov(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return 0;
    int32_t m = (int32_t)call_guest_ret(ctx, 0x002CD408u, __orig_f_002CD408, u, 3u, 0u);
    if (m < 0) m = 0;
    if (m > 30) m = 30;
    return (int8_t)m;
}

static uint32_t act_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static uint16_t get_unit_slot_item_id(Context *ctx, uint32_t u, int slot) {
    if (u < 0x00100000u || slot < 0 || slot >= 5) return 0u;
    return rd16(ctx, u + 0xA0u + (uint32_t)slot * 4u);
}

static bool get_unit_attack_info(Context *ctx, uint32_t u, int *out_max_range) {
    if (out_max_range) *out_max_range = 1;
    if (u < 0x00100000u) return false;
    bool has_wpn = false;
    int best_rng = 1;
    for (int slot = 0; slot < 5; ++slot) {
        if (get_unit_slot_item_id(ctx, u, slot) == 0u) continue;
        uint32_t idata = call_guest_ret(ctx, 0x002F5594u, f_002F5594, u + 0xA0u + (uint32_t)slot * 4u, 0u, 0u);
        if (idata >= 0x00100000u && call_guest_ret(ctx, 0x002E6CC8u, f_002E6CC8, u, idata, 0u) != 0u) {
            has_wpn = true;
            uint8_t wtype = rd8(ctx, idata + 0x18u);
            int rng = (int)rd8(ctx, idata + 0x24u); /* ItemData + 0x24 = max_range (+0x23 is min_range!) */
            if ((wtype == 3u || wtype == 4u) && rng < 2) rng = 2; /* Bow / Tome minimum max-range 2 */
            if (rng < 1) rng = 1;
            if (rng > best_rng) best_rng = rng;
        }
    }
    if (out_max_range) *out_max_range = best_rng;
    return has_wpn;
}

static int find_nearest_hostile_dist(Context *ctx, uint32_t u, uint8_t my_fac, int8_t sx, int8_t sy) {
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return 999;
    int best = 999;
    for (uint32_t fac = 0u; fac < 3u; ++fac) {
        /* Hostile check: Enemy (1) is hostile to Player (0) & Ally (2); Player/Ally are hostile to Enemy (1) */
        bool hostile = (my_fac == 1u) ? (fac != 1u) : (fac == 1u);
        if (!hostile) continue;
        uint32_t other = rd32(ctx, pool_base + fac * 0x0Cu);
        int guard = 0;
        while (other >= 0x00100000u && guard++ < 128) {
            if (other != u) {
                uint32_t fl = rd32(ctx, other + 0x94u);
                uint8_t hp = rd8(ctx, other + 0x8Fu);
                if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u)) == 0u) {
                    int8_t ox = (int8_t)rd8(ctx, other + 0x90u);
                    int8_t oy = (int8_t)rd8(ctx, other + 0x91u);
                    if (ox >= 0 && ox < 32 && oy >= 0 && oy < 32) {
                        int d = abs((int)ox - (int)sx) + abs((int)oy - (int)sy);
                        if (d < best) best = d;
                    }
                }
            }
            other = rd32(ctx, other + 0x0Cu);
        }
    }
    return best;
}

static void emit_action_toast(uint32_t u, uint8_t mind_id, uint16_t item_id, Fe5eCustomAction custom_act, bool is_ai_dash, bool is_ai_disengage, bool is_ai_kite, bool is_ai) {
    if (u < 0x00100000u) return;
    if (is_ai_dash || custom_act == FE5E_CUSTOM_DASH) {
        fe5e_hud_push_action_toast(u, "DASH!", act_rgba(0x66, 0xFF, 0xEE, 0xFF), is_ai);
        return;
    }
    if (is_ai_disengage || custom_act == FE5E_CUSTOM_DISENGAGE) {
        fe5e_hud_push_action_toast(u, "DISENGAGE", act_rgba(0x78, 0xD8, 0xFF, 0xFF), is_ai);
        return;
    }
    if (is_ai_kite) {
        fe5e_hud_push_action_toast(u, "REPOSITION", act_rgba(0x98, 0xDC, 0xFF, 0xFF), is_ai);
        return;
    }
    if (custom_act == FE5E_CUSTOM_MENU_EXIT) {
        if ((g_pending_menu_exit_flags & 0x02u) != 0u) {
            fe5e_hud_push_action_toast(u, "TRADE (FREE)", act_rgba(0xC8, 0xFF, 0xE0, 0xFF), is_ai);
        } else if ((g_pending_menu_exit_flags & 0x04u) != 0u) {
            fe5e_hud_push_action_toast(u, "CONVOY (FREE)", act_rgba(0xC8, 0xFF, 0xE0, 0xFF), is_ai);
        } else if ((g_pending_menu_exit_flags & 0x08u) != 0u) {
            fe5e_hud_push_action_toast(u, "TRANSFER (FREE)", act_rgba(0xC8, 0xFF, 0xE0, 0xFF), is_ai);
        }
        return;
    }
    switch (mind_id) {
    case FE5E_MIND_ITEM_USE:
        fe5e_hud_push_action_toast(u, "ITEM (BNS)", act_rgba(0xFF, 0xA0, 0x30, 0xFF), is_ai);
        break;
    case FE5E_MIND_STAFF:
        if (item_id == FE5E_ITEM_PHYSIC) {
            fe5e_hud_push_action_toast(u, "PHYSIC (BNS)", act_rgba(0xFF, 0xA0, 0x30, 0xFF), is_ai);
        }
        break;
    case FE5E_MIND_RALLY:
        fe5e_hud_push_action_toast(u, "RALLY (BNS)", act_rgba(0xFF, 0xA0, 0x30, 0xFF), is_ai);
        break;
    case FE5E_MIND_PAIR_UP:
        fe5e_hud_push_action_toast(u, "PAIR UP (ACT)", act_rgba(0x4C, 0xE8, 0x80, 0xFF), is_ai);
        break;
    case FE5E_MIND_CHEST:
        fe5e_hud_push_action_toast(u, "CHEST (BNS)", act_rgba(0xFF, 0xA0, 0x30, 0xFF), is_ai);
        break;
    case FE5E_MIND_DOOR:
        fe5e_hud_push_action_toast(u, "DOOR (BNS)", act_rgba(0xFF, 0xA0, 0x30, 0xFF), is_ai);
        break;
    case FE5E_MIND_VISIT_1:
    case FE5E_MIND_VISIT_2:
        fe5e_hud_push_action_toast(u, "VISIT (BNS)", act_rgba(0xFF, 0xA0, 0x30, 0xFF), is_ai);
        break;
    case FE5E_MIND_TALK:
        fe5e_hud_push_action_toast(u, "TALK (FREE)", act_rgba(0xC8, 0xFF, 0xE0, 0xFF), is_ai);
        break;
    default:
        break;
    }
}

static void write_guest_utf16(Context *ctx, uint32_t addr, const char *ascii, uint32_t max_chars) {
    if (!act_writable(ctx, addr, max_chars * 2u)) return;
    uint32_t i = 0u;
    while (ascii[i] != '\0' && i + 1u < max_chars) {
        mem_write16(ctx, addr + i * 2u, (uint16_t)(uint8_t)ascii[i]);
        i++;
    }
    mem_write16(ctx, addr + i * 2u, 0u);
}

static bool ensure_custom_cmd_pool(Context *ctx) {
    if (g_cmd_scratch_buf >= 0x00100000u && act_writable(ctx, g_cmd_scratch_buf, 1024u)) {
        return true;
    }
    uint32_t buf = call_guest_ret(ctx, 0x0031521Cu, f_0031521C, 1024u, 0u, 0u);
    if (buf < 0x00100000u || !act_writable(ctx, buf, 1024u)) return false;
    g_cmd_scratch_buf = buf;
    g_str_dash_name   = buf + 128u;
    g_str_dash_help   = buf + 192u;
    g_str_diseng_name = buf + 448u;
    g_str_diseng_help = buf + 512u;
    write_guest_utf16(ctx, g_str_dash_name,   "Dash", 32u);
    write_guest_utf16(ctx, g_str_dash_help,   "Action: Add your full base movement (+Mov) for this turn.", 120u);
    write_guest_utf16(ctx, g_str_diseng_name, "Disengage", 32u);
    write_guest_utf16(ctx, g_str_diseng_help, "Action: Move safely without provoking Opportunity Attacks.", 120u);
    return true;
}

static bool is_player_unit(Context *ctx, uint32_t u) {
    return u >= 0x00100000u && get_unit_faction(ctx, u) == 0u;
}

static uint8_t get_unit_max_actions(Context *ctx, uint32_t u) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_promoted_extra_action || u < 0x00100000u) return 1u;
    uint32_t jp = rd32(ctx, u + 0x68u);
    if (jp < 0x00100000u) return 1u;
    /* Verified ID_上級職 (Master / Promoted class) bit 3 in JobData+0x00, plus table fallback */
    if ((rd32(ctx, jp + 0x00u) & 0x08u) != 0u) return 2u;
    int jidx = fe5e_job_ptr_to_idx(ctx, jp);
    if (jidx >= 0 && fe5e_job_is_promoted((uint8_t)jidx)) return 2u;
    return 1u;
}

uint8_t fe5e_actions_get_max_actions(Context *ctx, uint32_t unit_ptr) {
    return get_unit_max_actions(ctx, unit_ptr);
}

void fe5e_actions_clear_unit_state(uint32_t unit_ptr) {
    fe5e_actions_clear_unit(&g_actions, unit_ptr);
}

bool fe5e_actions_is_ai_followup(uint32_t unit_ptr, bool *out_dashed) {
    const Fe5eUnitActionState *s = fe5e_actions_find_const(&g_actions, unit_ptr);
    if (out_dashed) *out_dashed = (s != NULL && s->dashed != 0u);
    return s != NULL && s->acted_this_turn > 0u;
}

/* ============================================================================
 * Public Lifecycle & HUD Bridge (called from fe5e_initiative_hooks.c)
 * ============================================================================ */

void fe5e_actions_on_map_start(void) {
    fe5e_actions_reset_all(&g_actions);
    memset(&g_pending_mind, 0, sizeof(g_pending_mind));
    g_pending_custom_mind     = FE5E_CUSTOM_NONE;
    g_pending_menu_exit_flags = 0u;
    g_dash_reselect_unit      = 0u;
    g_finish_post.active      = false;
    g_switch_post.active      = false;
    g_ai_dash_boost_unit       = 0u;
    g_ai_dash_active_unit      = 0u;
    g_ai_disengage_active_unit = 0u;
    g_ai_kite_pending_unit     = 0u;
    g_ai_kite_active_unit      = 0u;
    g_in_ai_think              = false;
    g_dash_cmd_obj             = 0u;
    g_disengage_cmd_obj        = 0u;
}

bool fe5e_actions_is_disengaged(uint32_t unit_ptr) {
    if (unit_ptr >= 0x00100000u && unit_ptr == g_ai_disengage_active_unit) return true;
    const Fe5eUnitActionState *s = fe5e_actions_find_const(&g_actions, unit_ptr);
    return s != NULL && s->disengaged != 0u;
}

void fe5e_actions_on_unit_turn_begin(Context *ctx, uint32_t unit_ptr) {
    if (unit_ptr < 0x00100000u) return;
    int8_t mov = get_unit_full_mov(ctx, unit_ptr);
    uint8_t max_act = get_unit_max_actions(ctx, unit_ptr);
    fe5e_actions_begin_turn_ex(&g_actions, unit_ptr, mov, max_act);
    fe5e_reactions_on_unit_turn_begin(unit_ptr);
}

void fe5e_actions_on_phase_begin(Context *ctx, uint8_t faction) {
    if (faction >= 3u) return;
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return;
    uint32_t u = rd32(ctx, pool_base + (uint32_t)faction * 0x0Cu);
    int guard = 0;
    while (u >= 0x00100000u && guard++ < 128) {
        uint32_t flags = rd32(ctx, u + 0x94u);
        uint8_t hp = rd8(ctx, u + 0x8Fu);
        if (hp > 0u && (flags & (0x20u | 0x04u | 0x01u)) == 0u) {
            fe5e_actions_on_unit_turn_begin(ctx, u);
        }
        u = rd32(ctx, u + 0x0Cu);
    }
}

void fe5e_actions_on_player_phase_begin(Context *ctx) {
    fe5e_actions_on_phase_begin(ctx, 0u);
}

void fe5e_actions_on_unit_switch(Context *ctx, uint32_t old_lead, uint32_t new_lead) {
    if (old_lead < 0x00100000u || new_lead < 0x00100000u || old_lead == new_lead) return;
    int8_t  new_mov = get_unit_full_mov(ctx, new_lead);
    uint8_t new_max = get_unit_max_actions(ctx, new_lead);
    if (!fe5e_actions_find(&g_actions, old_lead)) {
        int8_t  old_mov = get_unit_full_mov(ctx, old_lead);
        uint8_t old_max = get_unit_max_actions(ctx, old_lead);
        fe5e_actions_begin_turn_ex(&g_actions, old_lead, old_mov, old_max);
    }
    fe5e_actions_transfer_switch_ex(&g_actions, old_lead, new_lead, new_mov, new_max);
}

bool fe5e_actions_get_hud_state(
    Context *ctx,
    uint32_t unit_ptr,
    uint8_t *out_actions,
    uint8_t *out_bonus,
    int8_t  *out_rem_mov,
    int8_t  *out_max_mov,
    bool    *out_partial,
    bool    *out_dashed,
    bool    *out_disengaged
) {
    if (unit_ptr < 0x00100000u) return false;
    const Fe5eUnitActionState *s = fe5e_actions_find_const(&g_actions, unit_ptr);
    int8_t  base_mov = (s && s->max_mov > 0) ? s->max_mov : get_unit_full_mov(ctx, unit_ptr);
    uint8_t live_max = get_unit_max_actions(ctx, unit_ptr);
    if (!s) {
        if (out_actions)    *out_actions    = live_max;
        if (out_bonus)      *out_bonus      = 1u;
        if (out_rem_mov)    *out_rem_mov    = base_mov;
        if (out_max_mov)    *out_max_mov    = base_mov;
        if (out_partial)    *out_partial    = false;
        if (out_dashed)     *out_dashed     = false;
        if (out_disengaged) *out_disengaged = false;
        return true;
    }
    if (out_actions)    *out_actions    = s->actions_left;
    if (out_bonus)      *out_bonus      = s->bonus_actions_left;
    if (out_rem_mov)    *out_rem_mov    = fe5e_actions_remaining_mov(s, base_mov);
    if (out_max_mov)    *out_max_mov    = fe5e_actions_total_mov(s, base_mov);
    if (out_partial)    *out_partial    = (s->acted_this_turn != 0u);
    if (out_dashed)     *out_dashed     = (s->dashed != 0u);
    if (out_disengaged) *out_disengaged = (s->disengaged != 0u);
    return true;
}

float fe5e_actions_get_remaining_mov_f(Context *ctx, uint32_t unit_ptr) {
    if (unit_ptr < 0x00100000u) return 0.0f;
    const Fe5eUnitActionState *s = fe5e_actions_find_const(&g_actions, unit_ptr);
    int8_t base_mov = (s && s->max_mov > 0) ? s->max_mov : get_unit_full_mov(ctx, unit_ptr);
    return fe5e_actions_remaining_mov_f(s, base_mov);
}

float fe5e_actions_get_total_mov_f(Context *ctx, uint32_t unit_ptr) {
    if (unit_ptr < 0x00100000u) return 0.0f;
    const Fe5eUnitActionState *s = fe5e_actions_find_const(&g_actions, unit_ptr);
    int8_t base_mov = (s && s->max_mov > 0) ? s->max_mov : get_unit_full_mov(ctx, unit_ptr);
    return (float)fe5e_actions_total_mov(s, base_mov);
}

/* ============================================================================
 * Smart Auto-End Helper: Does this unit have any usable Bonus Action right now?
 * Checks: Usable Consumable Item (Vulnerary/Tonic/Seal), Physic + injured ally
 * in range, Rally, Chest, Door, or Visit tile.
 * ============================================================================ */
static bool unit_has_usable_bonus_now(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return false;
    int8_t ux = (int8_t)rd8(ctx, u + 0x90u);
    int8_t uy = (int8_t)rd8(ctx, u + 0x91u);

    /* 1. Usable Consumable Items (Potions at < max HP, Tonics, Stat Boosters, Seals) */
    bool has_physic = false;
    for (int slot = 0; slot < 5; ++slot) {
        uint16_t item_id = get_unit_slot_item_id(ctx, u, slot);
        if (item_id == 0u) continue;
        if (item_id == FE5E_ITEM_PHYSIC) {
            has_physic = true;
            continue;
        }
        uint32_t item_data = call_guest_ret(ctx, 0x002F5594u, f_002F5594, u + 0xA0u + (uint32_t)slot * 4u, 0u, 0u);
        if (item_data >= 0x00100000u) {
            if (call_guest_ret(ctx, 0x002D4D3Cu, f_002D4D3C, u, item_data, 1u) != 0u) {
                return true;
            }
        }
    }

    /* 2. Physic (Healing Word) with an injured Player/Ally unit within staff range */
    if (has_physic) {
        uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
        if (pool_base >= 0x00100000u) {
            /* Compute effective MAG for Physic range = max(5, MAG / 2) */
            uint32_t pp = rd32(ctx, u + 0x64u);
            uint32_t jp = rd32(ctx, u + 0x68u);
            int32_t mag = (pp ? (int32_t)(int8_t)rd8(ctx, pp + 0x1Cu + 2u) : 0)
                        + (jp ? (int32_t)(int8_t)rd8(ctx, jp + 0x18u + 2u) : 0)
                        + (int32_t)(int8_t)rd8(ctx, u + 0x84u + 2u);
            int32_t rng = mag / 2;
            if (rng < 5) rng = 5;

            for (uint32_t fac_idx = 0u; fac_idx < 2u; ++fac_idx) {
                uint32_t fac = (fac_idx == 0u) ? 0u : 2u; /* Player & Ally */
                uint32_t ally = rd32(ctx, pool_base + fac * 0x0Cu);
                int guard = 0;
                while (ally >= 0x00100000u && guard++ < 128) {
                    uint32_t af = rd32(ctx, ally + 0x94u);
                    uint8_t ahp = rd8(ctx, ally + 0x8Fu);
                    if (ally != u && ahp > 0u && (af & (0x20u | 0x04u)) == 0u) {
                        int32_t amax = (int32_t)call_guest_ret(ctx, 0x002F3AC0u, f_002F3AC0, ally, 3u, 0u);
                        if ((int32_t)ahp < amax) {
                            int8_t ax = (int8_t)rd8(ctx, ally + 0x90u);
                            int8_t ay = (int8_t)rd8(ctx, ally + 0x91u);
                            const Fe5eDebugConfig *fm_cfg = fe5e_debug_get();
                            int32_t dist;
                            if (fm_cfg && fm_cfg->enable_free_movement) {
                                float uwx = (float)ux + 0.5f, uwz = (float)uy + 0.5f;
                                float awx = (float)ax + 0.5f, awz = (float)ay + 0.5f;
                                fe5e_free_move_get_unit_world_pos(ctx, u, &uwx, &uwz);
                                fe5e_free_move_get_unit_world_pos(ctx, ally, &awx, &awz);
                                dist = fe5e_euclidean_to_fe_range(hypotf(awx - uwx, awz - uwz));
                            } else {
                                dist = abs((int)ax - (int)ux) + abs((int)ay - (int)uy);
                            }
                            if (dist >= 1 && dist <= rng) {
                                return true;
                            }
                        }
                    }
                    ally = rd32(ctx, ally + 0x0Cu);
                }
            }
        }
    }

    /* 3. Rally skill (Cheer) usable from current tile */
    if (call_guest_ret(ctx, 0x002BC20Cu, f_002BC20C, u, (uint32_t)(int32_t)ux, (uint32_t)(int32_t)uy) != 0u) {
        return true;
    }

    /* 4. Chest / Door / Visit usable from current tile (native checks read current MapMind unit) */
    if (call_guest_ret(ctx, 0x001DB2FCu, __orig_f_001DB2FC, 0u, 0u, 0u) == 1u) return true;
    if (call_guest_ret(ctx, 0x001DB9B4u, __orig_f_001DB9B4, 0u, 0u, 0u) == 1u) return true;
    if (call_guest_ret(ctx, 0x001DBFFCu, __orig_f_001DBFFC, 0u, 0u, 0u) == 1u) return true;

    return false;
}

/* ============================================================================
 * Hook 0a: f_002CD408 — Unit::GetMov(unit, flags)
 * Returns 2x Mov ONLY while single-pass BG3 AI Dash is planning & pathing for
 * g_ai_dash_boost_unit, then immediately reverts to normal 1x Mov!
 * ============================================================================ */
void f_002CD408(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002CD408u);
    uint32_t u = is_entry ? ctx->r[0] : 0u;
    __orig_f_002CD408(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) {
        if (g_ai_dash_boost_unit != 0u && u == g_ai_dash_boost_unit) {
            int32_t m = (int32_t)ctx->r[0];
            if (m > 0) {
                int32_t doubled = m * 2;
                if (doubled > 24) doubled = 24;
                ctx->r[0] = (uint32_t)doubled;
            }
        } else if (g_in_ai_think && u >= 0x00100000u && !is_player_unit(ctx, u)) {
            /* Clamp vanilla AIThink GetMov to remaining Split Movement on follow-up actions (e.g. 2nd Action / post-Potion) */
            const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
            if (st && st->acted_this_turn > 0u) {
                int32_t m = (int32_t)ctx->r[0];
                int8_t rem = fe5e_actions_remaining_mov(st, (int8_t)m);
                if (rem < 0) rem = 0;
                ctx->r[0] = (uint32_t)rem;
            }
        }
    }
}

/* ============================================================================
 * Hook 0b: f_003C5414 — AIThink::Execute(AIThink *this)
 * 1. When Pillar 3 Free Movement is active, replaces legacy grid Attack & Move
 *    decisions with our pure-C Continuous Euclidean AI Planner (exact Euclidean
 *    weapon ranges, smooth string-pulled navigation, Threatened/OA awareness,
 *    and single-pass continuous 2x BG3 Dash!).
 * 2. When Free Movement is disabled, falls back to legacy grid-based BG3 AI Dash.
 * Uses persistent static state so 3dsrecomp EXIT_BUDGET/EXIT_SVC yields never
 * drop the post-hook or leak g_in_ai_think!
 * ============================================================================ */
static uint32_t g_ai_think_ptr = 0u;

void f_003C5414(Context *ctx) {
    if (ctx->r[15] == 0x003C5414u) {
        if (g_in_ai_think) {
            __orig_f_003C5414(ctx);
            return;
        }
        g_ai_dash_boost_unit       = 0u;
        g_ai_dash_active_unit      = 0u;
        g_ai_disengage_active_unit = 0u;
        g_ai_kite_active_unit      = 0u;
        g_ai_think_ptr             = ctx->r[0];
        g_in_ai_think              = true;
    }

    __orig_f_003C5414(ctx);

    if (ctx->exit == EXIT_NONE && g_in_ai_think && g_ai_think_ptr >= 0x00100000u) {
        uint32_t ai_think = g_ai_think_ptr;
        g_ai_think_ptr    = 0u;
        g_in_ai_think     = false;

        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t u    = rd32(ctx, ai_think);
        uint32_t mind = get_mind_ptr(ctx);
        if (cfg && u >= 0x00100000u && mind >= 0x00100000u && !is_player_unit(ctx, u)) {
            uint8_t mind_id = rd8(ctx, mind + 0x07u);
            if (cfg->enable_free_movement) {
                const Fe5eUnitActionState *ai_st = fe5e_actions_find_const(&g_actions, u);
                bool already_dashed     = (ai_st != NULL && ai_st->dashed != 0u);
                bool already_disengaged = (ai_st != NULL && ai_st->disengaged != 0u);
                int  actions_left       = ai_st ? (int)ai_st->actions_left : (int)get_unit_max_actions(ctx, u);
                bool kite_only          = (u == g_ai_kite_pending_unit);
                if (kite_only) g_ai_kite_pending_unit = 0u;

                /* Hard safety guard: an AI unit with 0 Actions left that is NOT on an explicit
                 * post-attack Kite pass must NEVER plan another Attack/Action in the same turn! */
                if (ai_st != NULL && ai_st->actions_left == 0u && !kite_only) {
                    wr32(ctx, u + 0x94u, rd32(ctx, u + 0x94u) | 0x01u);
                    if (act_writable(ctx, mind + 0x07u, 1u)) {
                        mem_write8(ctx, mind + 0x07u, 0u);
                    }
                    fe5e_actions_clear_unit(&g_actions, u);
                    return;
                }

                bool allow_dash = (cfg->enable_5e_actions != 0 && cfg->enable_ai_bg3_actions != 0 &&
                                   !already_dashed && !kite_only && actions_left > 0);
                bool allow_dis  = (cfg->enable_5e_actions != 0 && cfg->enable_ai_bg3_actions != 0 &&
                                   cfg->enable_ai_personalities != 0 && !already_disengaged &&
                                   !kite_only && actions_left > 0);
                bool used_dash      = false;
                bool used_disengage = false;
                bool used_kite      = false;
                if (fe5e_free_move_plan_ai_turn(
                        ctx, u, mind, mind_id,
                        allow_dash, allow_dis, already_disengaged, actions_left, kite_only,
                        &used_dash, &used_disengage, &used_kite)) {
                    if (used_dash) {
                        g_ai_dash_active_unit = u;
                    }
                    if (used_disengage) {
                        g_ai_disengage_active_unit = u;
                        /* Mark disengaged immediately so f_0016040C suppresses Player OAs cleanly! */
                        Fe5eUnitActionState *st = fe5e_actions_get_or_init_ex(
                            &g_actions, u, get_unit_full_mov(ctx, u), get_unit_max_actions(ctx, u)
                        );
                        if (st) st->disengaged = 1u;
                    }
                    if (used_kite) {
                        g_ai_kite_active_unit = u;
                    }
                    return;
                }
            } else if (cfg->enable_5e_actions && cfg->enable_ai_bg3_actions) {
                uint8_t fac = get_unit_faction(ctx, u);
                int8_t  sx  = (int8_t)rd8(ctx, u + 0x90u);
                int8_t  sy  = (int8_t)rd8(ctx, u + 0x91u);
                int8_t  dx  = (int8_t)rd8(ctx, mind + 0x05u);
                int8_t  dy  = (int8_t)rd8(ctx, mind + 0x06u);

                if ((mind_id == FE5E_MIND_WAIT || mind_id == FE5E_MIND_MOVE_WAIT) &&
                    dx >= 0 && dx < 32 && dy >= 0 && dy < 32 && (dx != sx || dy != sy)) {
                    int8_t full_mov = get_unit_full_mov(ctx, u);
                    int hp = (int)rd8(ctx, u + 0x8Fu);
                    int max_hp = (int)call_guest_ret(ctx, 0x002F3AC0u, f_002F3AC0, u, 3u, 0u);
                    int wpn_rng = 1;
                    bool has_wpn = get_unit_attack_info(ctx, u, &wpn_rng);
                    int nearest = find_nearest_hostile_dist(ctx, u, fac, sx, sy);

                    if (fe5e_ai_should_dash(full_mov, nearest, wpn_rng, hp, max_hp, has_wpn)) {
                        uint8_t saved_mind_buf[16];
                        for (uint32_t k = 0u; k < 16u; ++k) saved_mind_buf[k] = rd8(ctx, mind + k);

                        call_guest_ret(ctx, 0x002EBAE8u, f_002EBAE8, mind, u, 0u);
                        g_ai_dash_boost_unit = u;
                        g_in_ai_think = true;
                        call_guest_ret(ctx, 0x003C5414u, __orig_f_003C5414, ai_think, 0u, 0u);
                        g_in_ai_think = false;

                        int8_t ndx = (int8_t)rd8(ctx, mind + 0x05u);
                        int8_t ndy = (int8_t)rd8(ctx, mind + 0x06u);
                        if (ndx >= 0 && ndx < 32 && ndy >= 0 && ndy < 32 && (ndx != sx || ndy != sy)) {
                            if (act_writable(ctx, mind + 0x07u, 1u)) {
                                mem_write8(ctx, mind + 0x07u, FE5E_MIND_WAIT);
                            }
                            g_ai_dash_active_unit = u;
                        } else {
                            g_ai_dash_boost_unit = 0u;
                            for (uint32_t k = 0u; k < 16u; ++k) {
                                if (act_writable(ctx, mind + k, 1u)) mem_write8(ctx, mind + k, saved_mind_buf[k]);
                            }
                        }
                    }
                }
            }
        }
    }
}

/* ============================================================================
 * Hook 1: f_0016040C — MapSeqMind::Dispatch
 * Snapshots unit, mind_id, item_id, and exact terrain move cost BEFORE the
 * command executes (so broken staves / consumed potions are still readable),
 * clears the temporary AI Dash GetMov boost, and emits live action toasts!
 * ============================================================================ */
void f_0016040C(Context *ctx) {
    if (ctx->r[15] == 0x0016040Cu) {
        g_ai_dash_boost_unit = 0u; /* Path is already built by f_0021E404; restore normal 1x Mov immediately! */
        uint32_t proc_ptr = ctx->r[0];
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && (cfg->enable_5e_actions || cfg->enable_5e_reactions)) {
            uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
            uint32_t mind = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x0Cu) : 0u;
            uint32_t u = (mind >= 0x00100000u) ? get_mind_unit(ctx) : 0u;
            bool resuming_oa = fe5e_reactions_is_oa_seq_active_for_proc(proc_ptr);

            if (resuming_oa || u >= 0x00100000u) {
                /* Pillar 3 Free Movement: capture exact curved trail + cost ONLY on initial entry
                 * (when resuming after an OA MapBattle, fe5e_reactions_dispatch_oa_step restores them!). */
                Fe5eVec2 fm_pts[FE5E_MAX_PATH_WAYPOINTS];
                int fm_npts = 0;
                float fm_spent = 0.0f;
                bool has_fm_trail = false;
                if (!resuming_oa && u >= 0x00100000u) {
                    has_fm_trail = fe5e_free_move_on_mind_dispatch(
                        u, &fm_spent, fm_pts, &fm_npts, FE5E_MAX_PATH_WAYPOINTS
                    );
                }

                /* BG3 Opportunity Attacks: launch Awakening's native Overworld Map-Battle
                 * ("Animations Off") clash with Hit/Kill EXP & Level-Up before mover's action! */
                bool oa_mover_killed = false;
                if (fe5e_reactions_dispatch_oa_step(
                        ctx, proc_ptr, mind, u,
                        &has_fm_trail, &fm_spent, fm_pts, &fm_npts, &oa_mover_killed) != 0) {
                    /* Direct tail-call into MapBattle::Create(proc_ptr) — 100% yield/SVC-safe! */
                    ctx->r[0]  = proc_ptr;
                    ctx->r[15] = 0x00199178u;
                    f_00199178(ctx);
                    return;
                }

                /* Re-read mover & MapMind after OA completion/restoration */
                u = (mind >= 0x00100000u) ? get_mind_unit(ctx) : 0u;
                if (cfg->enable_5e_actions && u >= 0x00100000u) {
                    uint8_t fac             = get_unit_faction(ctx, u);
                    uint8_t mind_id         = rd8(ctx, mind + 0x07u);
                    bool    is_ai_dash      = (fac != 0u && u == g_ai_dash_active_unit);
                    bool    is_ai_disengage = (fac != 0u && u == g_ai_disengage_active_unit);
                    bool    is_ai_kite      = (fac != 0u && u == g_ai_kite_active_unit);

                    int8_t  slot    = (int8_t)rd8(ctx, mind + 0x08u);
                    uint16_t item_id = (slot >= 0 && slot < 5) ? get_unit_slot_item_id(ctx, u, (int)slot) : 0u;

                    /* Emit live floating overworld indicator right as the unit begins its action! */
                    if (!oa_mover_killed) {
                        emit_action_toast(
                            u, mind_id, item_id,
                            (fac == 0u) ? g_pending_custom_mind : FE5E_CUSTOM_NONE,
                            is_ai_dash, is_ai_disengage, is_ai_kite, fac != 0u
                        );
                    }

                    /* Keep continuous coordinates locked across Pair Up (0x10) and Switch (0x11) */
                    if (mind_id == FE5E_MIND_SWITCH) {
                        uint32_t partner = rd32(ctx, u + 0x70u);
                        if (partner >= 0x00100000u) {
                            fe5e_free_move_on_pair_switch(ctx, u, partner);
                        }
                    } else if (mind_id == FE5E_MIND_PAIR_UP) {
                        uint32_t pair_target = call_guest_ret(ctx, 0x002EB2E8u, f_002EB2E8, mind, 0u, 0u);
                        if (pair_target >= 0x00100000u) {
                            fe5e_free_move_on_pair_switch(ctx, pair_target, u);
                        }
                    }

                    /* Measure exact terrain-adjusted movement cost from MapRange grid */
                    int8_t sx = (int8_t)rd8(ctx, mind + 0x02u);
                    int8_t sy = (int8_t)rd8(ctx, mind + 0x03u);
                    int8_t dx = (int8_t)rd8(ctx, mind + 0x05u);
                    int8_t dy = (int8_t)rd8(ctx, mind + 0x06u);
                    if (dx < 0 || dx >= 32 || dy < 0 || dy >= 32) {
                        dx = (int8_t)rd8(ctx, u + 0x90u);
                        dy = (int8_t)rd8(ctx, u + 0x91u);
                    }

                    int8_t move_cost = 0;
                    int8_t grid_cost = -1;
                    if (dx != sx || dy != sy) {
                        uint32_t range_obj = rd32(ctx, mi);
                        uint32_t cost_grid = (range_obj >= 0x00100000u) ? rd32(ctx, range_obj + 0x80Cu) : 0u;
                        if (cost_grid >= 0x00100000u && dx >= 0 && dx < 32 && dy >= 0 && dy < 32) {
                            grid_cost = (int8_t)rd8(ctx, cost_grid + (uint32_t)((int)dx | ((int)dy << 5)));
                        }
                        if (grid_cost >= 0 && grid_cost <= 30) {
                            move_cost = grid_cost;
                        } else {
                            int d = abs((int)dx - (int)sx) + abs((int)dy - (int)sy);
                            move_cost = (d > 30) ? 30 : (int8_t)d;
                        }
                    }

                    uint32_t target_u = 0u;
                    if (mind_id == FE5E_MIND_DANCE || mind_id == FE5E_MIND_ATTACK ||
                        mind_id == FE5E_MIND_STAFF || mind_id == FE5E_MIND_TALK) {
                        target_u = call_guest_ret(ctx, 0x002EB2E8u, f_002EB2E8, mind, 0u, 0u);
                    }

                    /* Update unit persistent facing toward action target using true continuous coords! */
                    if (!oa_mover_killed) {
                        if (target_u >= 0x00100000u && target_u != u) {
                            float uwx = (float)dx + 0.5f, uwz = (float)dy + 0.5f;
                            float twx = (float)(int8_t)rd8(ctx, target_u + 0x90u) + 0.5f;
                            float twz = (float)(int8_t)rd8(ctx, target_u + 0x91u) + 0.5f;
                            fe5e_free_move_get_unit_world_pos(ctx, u, &uwx, &uwz);
                            fe5e_free_move_get_unit_world_pos(ctx, target_u, &twx, &twz);
                            float fdx = twx - uwx;
                            float fdz = twz - uwz;
                            if (fdx * fdx + fdz * fdz > 1e-4f) {
                                fe5e_camera_set_unit_facing_deg(u, fe5e_cam_vel_to_world_deg(fdx, fdz));
                            }
                        } else if (has_fm_trail && fm_npts >= 2) {
                            float fdx = fm_pts[fm_npts - 1].x - fm_pts[fm_npts - 2].x;
                            float fdz = fm_pts[fm_npts - 1].z - fm_pts[fm_npts - 2].z;
                            if (fdx * fdx + fdz * fdz > 1e-4f) {
                                fe5e_camera_set_unit_facing_deg(u, fe5e_cam_vel_to_world_deg(fdx, fdz));
                            }
                        } else if (dx != sx || dy != sy) {
                            fe5e_camera_set_unit_facing_delta(u, (int)dx - (int)sx, (int)dy - (int)sy);
                        }
                    }

                    g_pending_mind.valid      = true;
                    g_pending_mind.unit_ptr   = u;
                    g_pending_mind.target_ptr = target_u;
                    g_pending_mind.mind_id    = mind_id;
                    g_pending_mind.committed_free_mask = rd8(ctx, mind + 0x0Fu);
                    g_pending_mind.item_id    = item_id;
                    g_pending_mind.start_x    = sx;
                    g_pending_mind.start_y    = sy;
                    g_pending_mind.dest_x     = dx;
                    g_pending_mind.dest_y     = dy;
                    g_pending_mind.grid_cost  = grid_cost;
                    g_pending_mind.move_cost  = has_fm_trail ? 0 : move_cost;
                    g_pending_mind.has_free_move_cost = has_fm_trail;
                    g_pending_mind.free_move_cost     = has_fm_trail ? fm_spent : 0.0f;
                    g_pending_mind.full_mov   = get_unit_full_mov(ctx, u);
                } else {
                    g_pending_mind.valid = false;
                }
            } else {
                g_pending_mind.valid = false;
            }
        }
    }
    __orig_f_0016040C(ctx);
}

/* ============================================================================
 * Hook 2: f_00160034 — MapSeqMind::FinishAction
 * Core BG3 Action / Bonus Action / Split Movement resolution!
 * Uses Awakening's native Galeforce branch (flags 0x80000 / 0x100000) to keep
 * the unit un-acted with zero gray-sprite flash whenever resources remain,
 * then immediately restores the real Galeforce bits!
 * ============================================================================ */
void f_00160034(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x00160034u);
    const Fe5eDebugConfig *cfg = fe5e_debug_get();

    if (is_entry) {
        memset(&g_finish_post, 0, sizeof(g_finish_post));
        g_finish_post.log_gcost = -1;
    }

    if (is_entry && cfg && cfg->enable_5e_actions) {
        uint32_t u = get_mind_unit(ctx);
        Fe5eCustomAction custom_act = g_pending_custom_mind;
        uint8_t exit_flags = g_pending_menu_exit_flags;
        g_pending_custom_mind     = FE5E_CUSTOM_NONE;
        g_pending_menu_exit_flags = 0u;
        g_dash_reselect_unit      = 0u;

        if (u >= 0x00100000u && is_player_unit(ctx, u)) {
            uint32_t flags = rd32(ctx, u + 0x94u);
            uint8_t  hp    = rd8(ctx, u + 0x8Fu);
            /* Only retain turn if unit is alive and still lead on the map (not Pair-Up back 0x04 / stowed 0x20 / dead 0xC0) */
            bool still_on_map = (hp > 0u) && ((flags & (0xC0u | 0x20u | 0x04u)) == 0u);

            uint8_t  mind_id   = g_pending_mind.valid && g_pending_mind.unit_ptr == u ? g_pending_mind.mind_id : rd8(ctx, get_mind_ptr(ctx) + 0x07u);
            uint16_t item_id   = g_pending_mind.valid && g_pending_mind.unit_ptr == u ? g_pending_mind.item_id : 0u;
            int8_t   move_cost = g_pending_mind.valid && g_pending_mind.unit_ptr == u ? g_pending_mind.move_cost : 0;
            bool     has_fm_c  = g_pending_mind.valid && g_pending_mind.unit_ptr == u && g_pending_mind.has_free_move_cost;
            float    fm_cost   = has_fm_c ? g_pending_mind.free_move_cost : 0.0f;
            int8_t   full_mov  = g_pending_mind.valid && g_pending_mind.unit_ptr == u ? g_pending_mind.full_mov : get_unit_full_mov(ctx, u);

            Fe5eUnitActionState *st = fe5e_actions_get_or_init_ex(&g_actions, u, full_mov, get_unit_max_actions(ctx, u));
            uint8_t free_mask = exit_flags;
            if (g_pending_mind.valid && g_pending_mind.unit_ptr == u) {
                free_mask |= g_pending_mind.committed_free_mask;
            }
            if (free_mask != 0u) {
                fe5e_actions_mark_free_used(st, free_mask);
            }
            Fe5eActionCost cost = FE5E_COST_END_TURN;
            bool should_end = true;
            /* When continuous Free Movement distance (fm_cost) is active, deduct movement ONCE via
             * fe5e_actions_spend_mov_f() instead of double-charging grid Manhattan move_cost + fm_cost! */
            int8_t grid_mc = has_fm_c ? 0 : move_cost;

            if (custom_act == FE5E_CUSTOM_DASH && still_on_map) {
                /* Cancelable additive Dash (+base Mov on top of remaining Mov, works even at 0m left!):
                 * Action only commits once player confirms movement; pressing B cancels cleanly! */
                fe5e_actions_begin_dash_preview(st, grid_mc, full_mov);
                if (has_fm_c && fm_cost > 0.0f) fe5e_actions_spend_mov_f(st, fm_cost, full_mov);
                cost = FE5E_COST_FREE;
                g_finish_post.log_cmd_str = "Dash (Preview)";
                g_finish_post.was_player_dash = true;
                should_end = false;
            } else if (custom_act == FE5E_CUSTOM_DISENGAGE && still_on_map) {
                if (st->dash_pending) {
                    if (has_fm_c ? (fm_cost > 0.05f) : (move_cost > 0)) {
                        fe5e_actions_commit_dash_preview(st);
                    } else {
                        fe5e_actions_cancel_dash_preview(st);
                    }
                }
                fe5e_actions_apply_disengage(st, grid_mc, full_mov);
                if (has_fm_c && fm_cost > 0.0f) fe5e_actions_spend_mov_f(st, fm_cost, full_mov);
                cost = FE5E_COST_ACTION;
                g_finish_post.log_cmd_str = "Disengage";
                g_finish_post.was_player_dash = false;
                should_end = false;
            } else if (custom_act == FE5E_CUSTOM_MENU_EXIT && still_on_map) {
                if (st->dash_pending) {
                    if (has_fm_c ? (fm_cost > 0.05f) : (move_cost > 0)) {
                        fe5e_actions_commit_dash_preview(st);
                    } else {
                        fe5e_actions_cancel_dash_preview(st);
                    }
                }
                /* B-button exit from MapUnitCommand after Trade/Convoy/Switch/Transfer/Equip:
                 * Commits the movement walked so far as FREE and returns to the map with remaining Mov/ACT/BNS! */
                cost = FE5E_COST_FREE;
                g_finish_post.log_cmd_str = ((exit_flags & 0x02u) != 0u) ? "Trade (Exit)"
                                          : ((exit_flags & 0x04u) != 0u) ? "Convoy (Exit)"
                                          : ((exit_flags & 0x08u) != 0u) ? "Transfer (Exit)"
                                                                         : "Menu Exit";
                if (has_fm_c && fm_cost > 0.0f) fe5e_actions_spend_mov_f(st, fm_cost, full_mov);
                should_end = fe5e_actions_consume(st, FE5E_COST_FREE, grid_mc, full_mov, false, cfg->actions_manual_end_turn != 0);
            } else {
                /* Commit pending Dash once player actually moved & confirmed (or cancel if 0 distance moved!) */
                if (st->dash_pending) {
                    bool moved_with_dash = has_fm_c ? (fm_cost > 0.05f) : (move_cost > 0);
                    if (moved_with_dash) {
                        fe5e_actions_commit_dash_preview(st);
                    } else {
                        fe5e_actions_cancel_dash_preview(st);
                    }
                }
                /* If Dance just refreshed an ally, grant that ally a full fresh Action + Bonus + Mov! */
                if (mind_id == FE5E_MIND_DANCE && g_pending_mind.valid && g_pending_mind.target_ptr >= 0x00100000u) {
                    fe5e_actions_on_unit_turn_begin(ctx, g_pending_mind.target_ptr);
                }

                cost = fe5e_actions_classify_mind(mind_id, item_id, cfg->separate_is_bonus_action != 0);
                if (has_fm_c && fm_cost > 0.0f) fe5e_actions_spend_mov_f(st, fm_cost, full_mov);

                /* Evaluate Smart Auto-End bonus availability only when needed */
                bool has_usable_bonus = false;
                bool manual_end = (cfg->actions_manual_end_turn != 0);
                if (still_on_map && !manual_end && cost == FE5E_COST_ACTION && st->bonus_actions_left > 0u) {
                    int8_t rem_after = fe5e_actions_remaining_mov(st, full_mov) - grid_mc;
                    if (rem_after <= 0) {
                        has_usable_bonus = unit_has_usable_bonus_now(ctx, u);
                    }
                }

                should_end = fe5e_actions_consume(st, cost, grid_mc, full_mov, has_usable_bonus, manual_end);
            }

            if (!still_on_map) {
                should_end = true;
            }

            g_finish_post.active        = true;
            g_finish_post.unit_ptr      = u;
            g_finish_post.log_mind_id   = mind_id;
            g_finish_post.log_item_id   = item_id;
            g_finish_post.log_cost      = cost;
            g_finish_post.log_move_cost = move_cost;
            g_finish_post.log_full_mov  = fe5e_actions_total_mov(st, full_mov);
            if (g_pending_mind.valid && g_pending_mind.unit_ptr == u) {
                g_finish_post.log_sx    = g_pending_mind.start_x;
                g_finish_post.log_sy    = g_pending_mind.start_y;
                g_finish_post.log_dx    = g_pending_mind.dest_x;
                g_finish_post.log_dy    = g_pending_mind.dest_y;
                g_finish_post.log_gcost = g_pending_mind.grid_cost;
            }
            g_finish_post.log_act_left  = st->actions_left;
            g_finish_post.log_bns_left  = st->bonus_actions_left;
            g_finish_post.log_rem_mov   = fe5e_actions_remaining_mov(st, full_mov);

            if (!should_end) {
                /* Borrow Awakening's Galeforce branch so HAS_ACTED (0x01) is skipped cleanly! */
                g_finish_post.saved_gf_bits = flags & 0x00180000u;
                wr32(ctx, u + 0x94u, (flags | 0x00080000u) & ~0x00100000u);
                g_finish_post.keep_active = true;
            }
        } else if (u >= 0x00100000u && cfg->enable_ai_bg3_actions) {
            /* Enemy / Ally AI BG3 Action Economy: Dash, Disengage, Bonus Potions, 2nd Action & Post-Attack Kite! */
            uint32_t flags = rd32(ctx, u + 0x94u);
            uint8_t  hp    = rd8(ctx, u + 0x8Fu);
            bool still_on_map      = (hp > 0u) && ((flags & (0xC0u | 0x20u | 0x04u)) == 0u);
            bool was_ai_dash       = (u == g_ai_dash_active_unit);
            bool was_ai_disengage  = (u == g_ai_disengage_active_unit);
            bool was_ai_kite       = (u == g_ai_kite_active_unit);
            g_ai_dash_active_unit      = 0u;
            g_ai_dash_boost_unit       = 0u;
            g_ai_disengage_active_unit = 0u;
            g_ai_kite_active_unit      = 0u;

            if (still_on_map) {
                uint8_t  mind_id   = g_pending_mind.valid && g_pending_mind.unit_ptr == u ? g_pending_mind.mind_id : rd8(ctx, get_mind_ptr(ctx) + 0x07u);
                uint16_t item_id   = g_pending_mind.valid && g_pending_mind.unit_ptr == u ? g_pending_mind.item_id : 0u;
                int8_t   move_cost = g_pending_mind.valid && g_pending_mind.unit_ptr == u ? g_pending_mind.move_cost : 0;
                bool     has_fm_c  = g_pending_mind.valid && g_pending_mind.unit_ptr == u && g_pending_mind.has_free_move_cost;
                float    fm_cost   = has_fm_c ? g_pending_mind.free_move_cost : 0.0f;
                int8_t   full_mov  = g_pending_mind.valid && g_pending_mind.unit_ptr == u ? g_pending_mind.full_mov : get_unit_full_mov(ctx, u);

                Fe5eUnitActionState *st = fe5e_actions_get_or_init_ex(&g_actions, u, full_mov, get_unit_max_actions(ctx, u));
                bool allow_kite = (cfg->enable_free_movement != 0 && cfg->enable_ai_personalities != 0 &&
                                   fe5e_free_move_unit_wants_post_attack_kite(ctx, u));
                bool trig_bonus = false;
                bool trig_extra = false;
                bool trig_kite  = false;
                bool ai_keep = fe5e_actions_ai_consume_v2(
                    st, mind_id, item_id,
                    was_ai_dash, was_ai_disengage, was_ai_kite, allow_kite,
                    move_cost, fm_cost, full_mov,
                    &trig_bonus, &trig_extra, &trig_kite
                );

                if (was_ai_dash || was_ai_disengage || was_ai_kite || ai_keep) {
                    g_finish_post.active        = true;
                    g_finish_post.is_ai_unit    = true;
                    g_finish_post.unit_ptr      = u;
                    g_finish_post.log_mind_id   = mind_id;
                    g_finish_post.log_item_id   = item_id;
                    g_finish_post.log_cmd_str   = was_ai_dash      ? (trig_extra ? "AI Dash -> 2nd ACT" : "AI Dash")
                                                : was_ai_disengage ? (trig_extra ? "AI Disengage -> 2nd ACT" : "AI Disengage")
                                                : was_ai_kite      ? "AI Kite"
                                                : trig_kite        ? "AI -> Kite"
                                                : trig_bonus       ? "AI Bonus"
                                                : trig_extra       ? "AI Extra Action"
                                                                   : "AI Action";
                    g_finish_post.log_cost      = (was_ai_dash || was_ai_disengage) ? FE5E_COST_ACTION
                                                : was_ai_kite ? FE5E_COST_FREE
                                                : trig_bonus  ? FE5E_COST_BONUS
                                                              : FE5E_COST_ACTION;
                    g_finish_post.log_move_cost = move_cost;
                    g_finish_post.log_full_mov  = fe5e_actions_total_mov(st, full_mov);
                    g_finish_post.log_act_left  = st->actions_left;
                    g_finish_post.log_bns_left  = st->bonus_actions_left;
                    g_finish_post.log_rem_mov   = fe5e_actions_remaining_mov(st, full_mov);
                    if (g_pending_mind.valid && g_pending_mind.unit_ptr == u) {
                        g_finish_post.log_sx    = g_pending_mind.start_x;
                        g_finish_post.log_sy    = g_pending_mind.start_y;
                        g_finish_post.log_dx    = g_pending_mind.dest_x;
                        g_finish_post.log_dy    = g_pending_mind.dest_y;
                        g_finish_post.log_gcost = g_pending_mind.grid_cost;
                    }
                    if (ai_keep) {
                        g_finish_post.saved_gf_bits = flags & 0x00180000u;
                        wr32(ctx, u + 0x94u, (flags | 0x00080000u) & ~0x00100000u);
                        g_finish_post.keep_active = true;
                        if (trig_kite) {
                            g_ai_kite_pending_unit = u;
                        } else if (trig_extra) {
                            fe5e_hud_push_action_toast(u, "2ND ACTION!", act_rgba(0xFF, 0xDF, 0x55, 0xFF), true);
                        }
                    }
                }
                if (!ai_keep) {
                    if (g_ai_kite_pending_unit == u) g_ai_kite_pending_unit = 0u;
                    fe5e_actions_clear_unit(&g_actions, u);
                }
            }
        }
        g_pending_mind.valid = false;
    }

    __orig_f_00160034(ctx);

    if (ctx->exit == EXIT_NONE && g_finish_post.active && g_finish_post.unit_ptr >= 0x00100000u) {
        Fe5eFinishPostState fp = g_finish_post;
        g_finish_post.active = false;

        if (fp.keep_active) {
            uint32_t post_flags = rd32(ctx, fp.unit_ptr + 0x94u);
            /* Restore real Galeforce bits and guarantee unit remains active (HAS_ACTED = 0) */
            post_flags = (post_flags & ~0x00180001u) | fp.saved_gf_bits;
            wr32(ctx, fp.unit_ptr + 0x94u, post_flags);

            /* Snap map cursor right back onto the still-active Player unit so it's immediately obvious! */
            if (!fp.is_ai_unit) {
                int8_t ux = (int8_t)rd8(ctx, fp.unit_ptr + 0x90u);
                int8_t uy = (int8_t)rd8(ctx, fp.unit_ptr + 0x91u);
                uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
                uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
                if (cursor >= 0x00100000u && act_writable(ctx, cursor, 0x40u) && ux >= 0 && uy >= 0 && ux < 32 && uy < 32) {
                    float fx = (float)ux + 0.5f, fy = (float)uy + 0.5f;
                    fe5e_free_move_get_unit_world_pos(ctx, fp.unit_ptr, &fx, &fy);
                    uint32_t fxu, fyu;
                    memcpy(&fxu, &fx, 4); memcpy(&fyu, &fy, 4);
                    wr32(ctx, cursor + 0x14u, fxu); wr32(ctx, cursor + 0x18u, fyu);
                    wr32(ctx, cursor + 0x0Cu, fxu); wr32(ctx, cursor + 0x10u, fyu);
                    wr32(ctx, cursor + 0x04u, fxu); wr32(ctx, cursor + 0x08u, fyu);
                    wr32(ctx, cursor + 0x38u, rd32(ctx, cursor + 0x38u) | 0x02u);
                }
                /* Choosing Dash transitions straight into Move mode on the first idle tick! */
                if (fp.was_player_dash && fp.log_rem_mov > 0) {
                    g_dash_reselect_unit = fp.unit_ptr;
                }
            }
        } else {
            /* Unit's turn is done -> clear its entry so stale 0/0/0 state can NEVER leak into next round! */
            fe5e_actions_clear_unit(&g_actions, fp.unit_ptr);
        }

        const char *cmd_label = fp.log_cmd_str ? fp.log_cmd_str : fe5e_mind_name(fp.log_mind_id, fp.log_item_id);
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E ACT] 0x%08X %s (%s) (%d,%d)->(%d,%d) gcost=%d | Mov -%d (%d/%d left) | ACT=%u BNS=%u -> %s",
            fp.unit_ptr,
            cmd_label,
            fe5e_action_cost_name(fp.log_cost),
            (int)fp.log_sx, (int)fp.log_sy, (int)fp.log_dx, (int)fp.log_dy, (int)fp.log_gcost,
            (int)fp.log_move_cost, (int)fp.log_rem_mov, (int)fp.log_full_mov,
            (unsigned)fp.log_act_left, (unsigned)fp.log_bns_left,
            fp.keep_active ? "KEEP ACTIVE" : "END TURN"
        );
        fe5e_trace_json(
            FE5E_CAT_COMBAT, "action_economy",
            "\"unit\":\"0x%08X\",\"cmd\":\"%s\",\"mind_id\":%u,\"item_id\":%u,\"is_ai\":%d,"
            "\"cost\":\"%s\",\"sx\":%d,\"sy\":%d,\"dx\":%d,\"dy\":%d,\"gcost\":%d,"
            "\"mov_spent\":%d,\"rem_mov\":%d,\"max_mov\":%d,"
            "\"actions_left\":%u,\"bonus_left\":%u,\"keep_active\":%d",
            fp.unit_ptr,
            cmd_label,
            (unsigned)fp.log_mind_id, (unsigned)fp.log_item_id, fp.is_ai_unit ? 1 : 0,
            fe5e_action_cost_name(fp.log_cost),
            (int)fp.log_sx, (int)fp.log_sy, (int)fp.log_dx, (int)fp.log_dy, (int)fp.log_gcost,
            (int)fp.log_move_cost, (int)fp.log_rem_mov, (int)fp.log_full_mov,
            (unsigned)fp.log_act_left, (unsigned)fp.log_bns_left,
            fp.keep_active ? 1 : 0
        );

        /* Immediately wake any dormant enemies/packs triggered by this move or attack! */
        fe5e_initiative_check_aggro_after_action(ctx);
    }
}

/* ============================================================================
 * Hook 3: f_002E65DC — MapRange::CalcUnitRange(range, unit, mov_ovr, p4, [sp]=flags2)
 * Enforces Split Movement remaining budget and hides red Attack / green Staff
 * range overlays when Action / Bonus Action are already spent!
 * ============================================================================ */
void f_002E65DC(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002E65DCu);
    bool patched_stack_flags = false;
    uint32_t saved_sp_flags = 0u;
    uint32_t sp_addr = 0u;

    if (is_entry) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_actions) {
            uint32_t u = ctx->r[1];
            if (is_player_unit(ctx, u)) {
                const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
                if (st && (st->mov_spent > 0 || st->mov_bonus > 0 || st->acted_this_turn != 0u)) {
                    /* Split Movement + Dash Bonus: replace mov_override (-1) with exact remaining movement */
                    if ((int32_t)ctx->r[2] < 0 && (st->mov_spent > 0 || st->mov_bonus > 0)) {
                        int8_t full_mov = get_unit_full_mov(ctx, u);
                        int8_t rem = fe5e_actions_remaining_mov(st, full_mov);
                        ctx->r[2] = (uint32_t)(int32_t)rem;
                    }

                    /* Hide misleading red Attack tiles when Action is spent (and green Staff when both spent) */
                    sp_addr = ctx->r[13];
                    if (act_writable(ctx, sp_addr, 4u)) {
                        saved_sp_flags = mem_read32(ctx, sp_addr);
                        uint32_t new_flags = saved_sp_flags;
                        if (st->actions_left == 0u) {
                            new_flags &= ~0x00010000u; /* Clear red Attack range */
                        }
                        if (st->actions_left == 0u && st->bonus_actions_left == 0u) {
                            new_flags &= ~0x00020000u; /* Clear green Staff range */
                        }
                        if (new_flags != saved_sp_flags) {
                            mem_write32(ctx, sp_addr, new_flags);
                            patched_stack_flags = true;
                        }
                    }
                }
            }
        }
    }

    __orig_f_002E65DC(ctx);

    if (patched_stack_flags && ctx->exit == EXIT_NONE) {
        mem_write32(ctx, sp_addr, saved_sp_flags);
    }
}

/* ============================================================================
 * Hook 4: f_00177ED4 — MapSeqHuman::OnConfirmTile
 * Blocks direct-click quick-Attack / quick-Dance / quick-PairUp / quick-Staff
 * shortcuts on occupied tiles when the required Action / Bonus Action is spent!
 * ============================================================================ */
static bool unit_can_cast_any_staff_now(Context *ctx, uint32_t u, const Fe5eUnitActionState *st) {
    if (!st) return true;
    if (st->actions_left > 0u && st->bonus_actions_left > 0u) return true;
    if (st->actions_left == 0u && st->bonus_actions_left == 0u) return false;
    for (int slot = 0; slot < 5; ++slot) {
        uint16_t id = get_unit_slot_item_id(ctx, u, slot);
        if (id == 0u) continue;
        if (fe5e_actions_can_pay(st, fe5e_actions_classify_staff(id))) {
            /* If bonus-only, require Physic specifically */
            if (st->actions_left == 0u && id != FE5E_ITEM_PHYSIC) continue;
            return true;
        }
    }
    return false;
}

void f_00177ED4(Context *ctx) {
    if (ctx->r[15] == 0x00177ED4u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_movement) {
            uint32_t ru = get_mind_unit(ctx);
            if (is_player_unit(ctx, ru)) {
                int fm_res = fe5e_free_move_prepare_confirm(ctx, ru);
                if (fm_res == 1) {
                    /* Ghost overlaps another unit's body disc -> stay smoothly in Move mode */
                    ctx->r[0]  = 1u;
                    ctx->r[15] = ctx->r[14];
                    return;
                }
            }
        }
        if (cfg && cfg->enable_5e_reactions) {
            uint32_t ru = get_mind_unit(ctx);
            if (is_player_unit(ctx, ru)) {
                fe5e_reactions_capture_move_path(ctx, ru);
            }
        }
        if (cfg && cfg->enable_5e_actions) {
            uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
            uint32_t u  = get_mind_unit(ctx);
            if (mi >= 0x00100000u && is_player_unit(ctx, u)) {
                const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
                if (st && (fe5e_actions_effective_actions_left(st) == 0u || st->bonus_actions_left == 0u)) {
                    uint32_t cursor = rd32(ctx, mi + 0x18u);
                    if (cursor >= 0x00100000u) {
                        uint32_t fx_u = rd32(ctx, cursor + 0x14u);
                        uint32_t fy_u = rd32(ctx, cursor + 0x18u);
                        float fx, fy;
                        memcpy(&fx, &fx_u, 4);
                        memcpy(&fy, &fy_u, 4);
                        int32_t cx = (int32_t)fx;
                        int32_t cy = (int32_t)fy;
                        uint32_t occ = call_guest_ret(ctx, 0x002EB280u, f_002EB280, mi + 0x52u, (uint32_t)cx, (uint32_t)cy);
                        if (occ >= 0x00100000u) {
                            uint32_t map_move = rd32(ctx, mi + 0x04u);
                            uint8_t mode = (map_move >= 0x00100000u) ? rd8(ctx, map_move + 0x88u) : 0u;
                            bool blocked = false;
                            if ((mode == FE5E_MIND_ATTACK || mode == FE5E_MIND_DANCE || mode == FE5E_MIND_PAIR_UP) &&
                                fe5e_actions_effective_actions_left(st) == 0u) {
                                blocked = true;
                            } else if (mode == FE5E_MIND_STAFF && !unit_can_cast_any_staff_now(ctx, u, st)) {
                                blocked = true;
                            }
                            if (blocked) {
                                ctx->r[0]  = 1u;
                                ctx->r[15] = ctx->r[14];
                                return;
                            }
                        }
                    }
                }
            }
        }
    }
    __orig_f_00177ED4(ctx);
}

/* ============================================================================
 * Hooks 5..14: Unit Command Menu & Submenu Usability Gates
 * When a unit has spent its Action or Bonus Action, affected commands return 2
 * (GRAYED OUT & unselectable) instead of disappearing, giving clear BG3 feedback!
 * ============================================================================ */

static void gate_command_usability(Context *ctx, Fe5eActionCost required_cost) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_actions) return;
    if (ctx->r[0] != 1u && ctx->r[0] != 0x11u) return;

    uint32_t u = get_mind_unit(ctx);
    if (!is_player_unit(ctx, u)) return;
    const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
    if (!st) return;

    if (!fe5e_actions_can_pay(st, required_cost)) {
        ctx->r[0] = 2u; /* Grayed out / disabled */
    }
}

void f_001DC1D4(Context *ctx) { /* mapUnitCommand::Attack::CheckUsability -> ACTION */
    bool is_entry = (ctx->r[15] == 0x001DC1D4u);
    __orig_f_001DC1D4(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_command_usability(ctx, FE5E_COST_ACTION);
}

void f_001DBD0C(Context *ctx) { /* mapUnitCommand::Dance::CheckUsability -> ACTION */
    bool is_entry = (ctx->r[15] == 0x001DBD0Cu);
    __orig_f_001DBD0C(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_command_usability(ctx, FE5E_COST_ACTION);
}

void f_001DB8F4(Context *ctx) { /* mapUnitCommand::Rod::CheckUsability -> Physic=BONUS, Others=ACTION */
    bool is_entry = (ctx->r[15] == 0x001DB8F4u);
    __orig_f_001DB8F4(ctx);
    if (!is_entry || ctx->exit != EXIT_NONE || ctx->r[0] != 1u) return;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_actions) return;

    uint32_t u = get_mind_unit(ctx);
    if (!is_player_unit(ctx, u)) return;
    const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
    if (!st || (fe5e_actions_effective_actions_left(st) > 0u && st->bonus_actions_left > 0u)) return;

    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t map_target = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x1Cu) : 0u;
    uint8_t mask = (map_target >= 0x00100000u) ? rd8(ctx, map_target + 0x60Cu) : 0u;

    bool any_payable = false;
    for (int slot = 0; slot < 5; ++slot) {
        if ((mask & (uint8_t)(1u << slot)) == 0u) continue;
        uint16_t item_id = get_unit_slot_item_id(ctx, u, slot);
        if (fe5e_actions_can_pay(st, fe5e_actions_classify_staff(item_id))) {
            any_payable = true;
            break;
        }
    }
    if (!any_payable) {
        ctx->r[0] = 2u; /* Grayed out */
    }
}

void f_0018714C(Context *ctx) { /* mapItemMenu::Rod::CheckUsability -> per-slot Physic=BONUS vs Others=ACTION */
    bool is_entry = (ctx->r[15] == 0x0018714Cu);
    uint32_t item_obj = is_entry ? ctx->r[0] : 0u;
    __orig_f_0018714C(ctx);
    if (!is_entry || ctx->exit != EXIT_NONE) return;
    if (ctx->r[0] != 1u && ctx->r[0] != 0x11u) return;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_actions) return;

    uint32_t u = get_mind_unit(ctx);
    if (!is_player_unit(ctx, u)) return;
    const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
    if (!st || (fe5e_actions_effective_actions_left(st) > 0u && st->bonus_actions_left > 0u)) return;

    int slot = (item_obj >= 0x00100000u) ? (int)rd32(ctx, item_obj + 0x2Cu) : -1;
    if (slot < 0 || slot >= 5) return;

    uint16_t item_id = get_unit_slot_item_id(ctx, u, slot);
    if (!fe5e_actions_can_pay(st, fe5e_actions_classify_staff(item_id))) {
        ctx->r[0] = 2u; /* Grayed out */
        return;
    }

    /* If an earlier usable staff slot was grayed out, promote this slot to 0x11 (cursor default) */
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t map_target = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x1Cu) : 0u;
    uint8_t mask = (map_target >= 0x00100000u) ? rd8(ctx, map_target + 0x60Cu) : 0u;
    bool earlier_payable = false;
    for (int j = 0; j < slot; ++j) {
        if ((mask & (uint8_t)(1u << j)) == 0u) continue;
        uint16_t prev_id = get_unit_slot_item_id(ctx, u, j);
        if (fe5e_actions_can_pay(st, fe5e_actions_classify_staff(prev_id))) {
            earlier_payable = true;
            break;
        }
    }
    if (!earlier_payable) {
        ctx->r[0] = 0x11u;
    }
}

void f_001DA1C0(Context *ctx) { /* mapItemSubMenu::Use::CheckUsability -> BONUS (Equip/Sort/Discard stay FREE!) */
    bool is_entry = (ctx->r[15] == 0x001DA1C0u);
    __orig_f_001DA1C0(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_command_usability(ctx, FE5E_COST_BONUS);
}

void f_001DBC34(Context *ctx) { /* mapUnitCommand::Cheer::CheckUsability (Rally + injected Dash / Disengage) */
    bool is_entry = (ctx->r[15] == 0x001DBC34u);
    if (is_entry) {
        uint32_t obj = ctx->r[0];
        if (obj != 0u && (obj == g_dash_cmd_obj || obj == g_disengage_cmd_obj)) {
            const Fe5eDebugConfig *cfg = fe5e_debug_get();
            if (!cfg || !cfg->enable_5e_actions) {
                ctx->r[0]  = 4u; /* Hidden when actions disabled */
                ctx->r[15] = ctx->r[14];
                return;
            }
            uint32_t u = get_mind_unit(ctx);
            const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
            bool can = true;
            if (st) {
                uint8_t eff_act = fe5e_actions_effective_actions_left(st);
                if (obj == g_dash_cmd_obj)      can = (eff_act > 0u && st->dashed == 0u && st->dash_pending == 0u);
                if (obj == g_disengage_cmd_obj) can = (eff_act > 0u && st->disengaged == 0u);
            }
            ctx->r[0]  = can ? 1u : 2u; /* 1=Enabled, 2=Grayed out */
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_001DBC34(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_command_usability(ctx, FE5E_COST_BONUS);
}

void f_001DBCF0(Context *ctx) { /* mapUnitCommand::Cheer::GetName */
    if (ctx->r[15] == 0x001DBCF0u) {
        uint32_t obj = ctx->r[0];
        if (obj != 0u && (obj == g_dash_cmd_obj || obj == g_disengage_cmd_obj) && ensure_custom_cmd_pool(ctx)) {
            ctx->r[0]  = (obj == g_dash_cmd_obj) ? g_str_dash_name : g_str_diseng_name;
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_001DBCF0(ctx);
}

void f_001DBCD8(Context *ctx) { /* mapUnitCommand::Cheer::GetHelp */
    if (ctx->r[15] == 0x001DBCD8u) {
        uint32_t obj = ctx->r[0];
        if (obj != 0u && (obj == g_dash_cmd_obj || obj == g_disengage_cmd_obj) && ensure_custom_cmd_pool(ctx)) {
            ctx->r[0]  = (obj == g_dash_cmd_obj) ? g_str_dash_help : g_str_diseng_help;
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_001DBCD8(ctx);
}

void f_001DBC68(Context *ctx) { /* mapUnitCommand::Cheer::Decide */
    if (ctx->r[15] == 0x001DBC68u) {
        uint32_t obj = ctx->r[0];
        if (obj != 0u && (obj == g_dash_cmd_obj || obj == g_disengage_cmd_obj)) {
            bool disabled = (rd32(ctx, obj + 0x30u) & 2u) != 0u;
            if (disabled) {
                ctx->r[0]  = 0x400u; /* Native disabled buzz */
                ctx->r[15] = ctx->r[14];
                return;
            }
            /* Route cleanly through Fixed::Decide (Wait -> MapSeqMind) with custom Dash/Disengage tag! */
            g_pending_custom_mind = (obj == g_dash_cmd_obj) ? FE5E_CUSTOM_DASH : FE5E_CUSTOM_DISENGAGE;
            ctx->r[15] = 0x001DBE10u;
            f_001DBE10(ctx);
            return;
        }
    }
    __orig_f_001DBC68(ctx);
}

/* ============================================================================
 * Hook 16: f_0030071C — Menu::InitItems(menu_proc, item_ptr_array)
 * Injects native BG3 "Dash" and "Disengage" command items right before "Wait"
 * whenever Awakening opens the Unit Command Menu (vtable 0x0049FE60)!
 * ============================================================================ */
void f_0030071C(Context *ctx) {
    if (ctx->r[15] == 0x0030071Cu) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t menu_proc = ctx->r[0];
        uint32_t arr_ptr   = ctx->r[1];
        if (cfg && cfg->enable_5e_actions &&
            menu_proc >= 0x00100000u && arr_ptr >= 0x00100000u &&
            rd32(ctx, menu_proc) == FE_VTABLE_MAP_UNIT_CMD &&
            ensure_custom_cmd_pool(ctx)) {
            /* Allocate 2 genuine 0x38-byte Cheer-vtable command items (menu owns & frees them on close!) */
            uint32_t dash_obj = call_guest_ret(ctx, 0x0031521Cu, f_0031521C, 0x38u, 0u, 0u);
            uint32_t dis_obj  = call_guest_ret(ctx, 0x0031521Cu, f_0031521C, 0x38u, 0u, 0u);
            if (dash_obj >= 0x00100000u && dis_obj >= 0x00100000u) {
                dash_obj = call_guest_ret(ctx, 0x002DD354u, f_002DD354, dash_obj, 0u, 0u);
                dis_obj  = call_guest_ret(ctx, 0x002DD354u, f_002DD354, dis_obj,  0u, 0u);
                wr32(ctx, dash_obj, FE_VTABLE_CMD_CHEER);
                wr32(ctx, dis_obj,  FE_VTABLE_CMD_CHEER);
                g_dash_cmd_obj      = dash_obj;
                g_disengage_cmd_obj = dis_obj;

                uint32_t out_n = 0u;
                bool inserted = false;
                for (uint32_t i = 0u; i < 28u; ++i) {
                    uint32_t item = rd32(ctx, arr_ptr + i * 4u);
                    if (item == 0u) break;
                    if (!inserted && rd32(ctx, item) == FE_VTABLE_CMD_FIXED) {
                        wr32(ctx, g_cmd_scratch_buf + out_n * 4u, dash_obj); out_n++;
                        wr32(ctx, g_cmd_scratch_buf + out_n * 4u, dis_obj);  out_n++;
                        inserted = true;
                    }
                    wr32(ctx, g_cmd_scratch_buf + out_n * 4u, item); out_n++;
                }
                if (!inserted && out_n + 2u < 31u) {
                    wr32(ctx, g_cmd_scratch_buf + out_n * 4u, dash_obj); out_n++;
                    wr32(ctx, g_cmd_scratch_buf + out_n * 4u, dis_obj);  out_n++;
                }
                wr32(ctx, g_cmd_scratch_buf + out_n * 4u, 0u);
                ctx->r[1] = g_cmd_scratch_buf;
            }
        }
    }
    __orig_f_0030071C(ctx);
}

void f_001DB2FC(Context *ctx) { /* mapUnitCommand::TreasureBox::CheckUsability (Chest) -> BONUS */
    bool is_entry = (ctx->r[15] == 0x001DB2FCu);
    __orig_f_001DB2FC(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_command_usability(ctx, FE5E_COST_BONUS);
}

void f_001DB9B4(Context *ctx) { /* mapUnitCommand::Door::CheckUsability -> BONUS */
    bool is_entry = (ctx->r[15] == 0x001DB9B4u);
    __orig_f_001DB9B4(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_command_usability(ctx, FE5E_COST_BONUS);
}

void f_001DBFFC(Context *ctx) { /* mapUnitCommand::Visit::CheckUsability -> BONUS */
    bool is_entry = (ctx->r[15] == 0x001DBFFCu);
    __orig_f_001DBFFC(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_command_usability(ctx, FE5E_COST_BONUS);
}

void f_001DC308(Context *ctx) { /* mapUnitCommand::United::CheckUsability (Pair Up) -> ACTION */
    bool is_entry = (ctx->r[15] == 0x001DC308u);
    __orig_f_001DC308(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_command_usability(ctx, FE5E_COST_ACTION);
}

void f_001DB6D0(Context *ctx) { /* mapUnitCommand::UnitedChange::CheckUsability -> Free before Action, locked after Action! */
    bool is_entry = (ctx->r[15] == 0x001DB6D0u);
    __orig_f_001DB6D0(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_command_usability(ctx, FE5E_COST_ACTION);
}

/* ============================================================================
 * Hook 15: f_001DB77C — mapUnitCommand::UnitedChange::Decide (Switch)
 * Switch is FREE, and transfers both the pair's continuous Free Movement coords
 * and their Action / Bonus Action / Split Mov state cleanly from old_lead to
 * new_lead so swapping lead NEVER snaps to the grid or resets spent actions!
 * Uses persistent static state across __orig_f_001DB77C for 3dsrecomp yield safety.
 * ============================================================================ */
void f_001DB77C(Context *ctx) {
    if (ctx->r[15] == 0x001DB77Cu) {
        g_switch_post.active   = false;
        g_switch_post.old_lead = 0u;
        g_switch_post.new_lead = 0u;

        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg) {
            uint32_t item_obj = ctx->r[0];
            bool disabled = (item_obj >= 0x00100000u) && ((rd32(ctx, item_obj + 0x30u) & 2u) != 0u);
            if (!disabled) {
                uint32_t old_lead = get_mind_unit(ctx);
                if (is_player_unit(ctx, old_lead)) {
                    uint32_t new_lead = rd32(ctx, old_lead + 0x70u);
                    if (new_lead >= 0x00100000u) {
                        /* Sync continuous coordinates BEFORE native Switch runs f_0015F368 / f_002F729C! */
                        if (cfg->enable_free_movement) {
                            fe5e_free_move_on_pair_switch(ctx, old_lead, new_lead);
                        }
                        if (cfg->enable_5e_actions) {
                            g_switch_post.active   = true;
                            g_switch_post.old_lead = old_lead;
                            g_switch_post.new_lead = new_lead;
                        }
                    }
                }
            }
        }
    }

    __orig_f_001DB77C(ctx);

    if (ctx->exit == EXIT_NONE && g_switch_post.active) {
        uint32_t old_lead = g_switch_post.old_lead;
        uint32_t new_lead = g_switch_post.new_lead;
        g_switch_post.active = false;
        uint32_t mind = get_mind_ptr(ctx);
        uint8_t committed = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;
        if (committed != 0u) {
            Fe5eUnitActionState *old_st = fe5e_actions_get_or_init(&g_actions, old_lead, get_unit_full_mov(ctx, old_lead));
            fe5e_actions_mark_free_used(old_st, committed);
        }
        fe5e_actions_on_unit_switch(ctx, old_lead, new_lead);
    }
}

/* ============================================================================
 * Hooks 16 & 17: f_001DB8AC (MapUnitCommandItem::Cancel) &
 *                f_001DB820 (mapUnitCommand::MapUnitCommand::OnCancel)
 *
 * In vanilla FE, once you do Trade / Convoy / Switch / Transfer / Equip,
 * MapMind+0x0F becomes non-zero and pressing B returns 0x400 (buzzer),
 * trapping you inside the Unit Command Menu until you Attack/Item/Wait.
 * In BG3 Split Movement, pressing B after a Free in-menu action commits
 * your current tile & movement walked so far (FE5E_COST_FREE) and drops you
 * cleanly back onto the map cursor with your remaining Movement, Action,
 * and Bonus Action still ready to use!
 * ============================================================================ */
void f_001DB8AC(Context *ctx) {
    if (ctx->r[15] == 0x001DB8ACu) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_actions) {
            uint32_t mind = get_mind_ptr(ctx);
            uint8_t committed = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;
            if (committed != 0u) {
                g_pending_custom_mind     = FE5E_CUSTOM_MENU_EXIT;
                g_pending_menu_exit_flags = committed;
                uint32_t ret = call_guest_ret(ctx, 0x001DB820u, __orig_f_001DB820, 0u, 0u, 0u);
                ctx->r[0]  = ret;
                ctx->r[15] = ctx->r[14];
                return;
            }
        }
    }
    __orig_f_001DB8AC(ctx);
}

void f_001DB820(Context *ctx) {
    if (ctx->r[15] == 0x001DB820u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_actions) {
            uint32_t mind = get_mind_ptr(ctx);
            uint8_t committed = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;
            if (committed != 0u) {
                g_pending_custom_mind     = FE5E_CUSTOM_MENU_EXIT;
                g_pending_menu_exit_flags = committed;
            }
        }
    }
    __orig_f_001DB820(ctx);
}

/* ============================================================================
 * Hooks 18–21: Once-Per-Turn Free Sub-Action Gates
 *   - f_001DBEB4: mapUnitCommand::Trade::CheckUsability       (0x02)
 *   - f_001DA8F4: mapItemSubMenu::Trade::CheckUsability       (0x02)
 *   - f_001DAF88: mapUnitCommand::Transporter::CheckUsability (0x04 Convoy)
 *   - f_001DB458: mapUnitCommand::UnitedTrade::CheckUsability (0x08 Transfer)
 * Matches vanilla FE's 1x/turn limit even after B-button Split Movement exits
 * and transfers spent flags across Switch so infinite item-passing is blocked!
 * ============================================================================ */
static void gate_once_per_turn_free(Context *ctx, uint8_t free_bit) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_actions) return;
    if (ctx->r[0] != 1u && ctx->r[0] != 0x11u) return;
    uint32_t u = get_mind_unit(ctx);
    if (!is_player_unit(ctx, u)) return;
    const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
    if (fe5e_actions_has_used_free(st, free_bit)) {
        ctx->r[0] = 2u; /* Grayed out: already used this turn */
    }
}

void f_001DBEB4(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x001DBEB4u);
    __orig_f_001DBEB4(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_once_per_turn_free(ctx, FE5E_FREE_TRADED);
}

void f_001DA8F4(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x001DA8F4u);
    __orig_f_001DA8F4(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_once_per_turn_free(ctx, FE5E_FREE_TRADED);
}

void f_001DAF88(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x001DAF88u);
    __orig_f_001DAF88(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_once_per_turn_free(ctx, FE5E_FREE_CONVOY);
}

void f_001DB458(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x001DB458u);
    __orig_f_001DB458(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) gate_once_per_turn_free(ctx, FE5E_FREE_TRANSFERRED);
}

/* ============================================================================
 * Hook 22: f_00177040 — MapSeqHuman::TickIdle
 * When the player selects Dash from the Unit Command Menu, immediately invoke
 * Awakening's native MapSeqHuman::SelectUnitAtCursor (f_00177C50) on the very
 * first idle tick so the unit jumps straight into its doubled blue Move grid
 * without requiring an extra A-click on the unit!
 * ============================================================================ */
static uint32_t g_idle_human_ptr = 0u;

void f_00177040(Context *ctx) {
    if (ctx->r[15] == 0x00177040u) {
        g_idle_human_ptr = ctx->r[0];
        fe5e_free_move_on_idle_tick_pre(ctx, g_idle_human_ptr);
        /* If player cancelled out of a pending Dash preview with B back to Idle map, refund the Dash cleanly! */
        if (g_dash_reselect_unit == 0u) {
            int n_cancel = fe5e_actions_cancel_all_pending_dashes(&g_actions);
            if (n_cancel > 0) {
                fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                    "[5E ACT] Cancelled pending Dash preview (%d unit) -> Action preserved!", n_cancel);
            }
        }
    }
    if (ctx->r[15] == 0x00177040u && g_dash_reselect_unit != 0u) {
        uint32_t target_u = g_dash_reselect_unit;
        g_dash_reselect_unit = 0u; /* Strictly one-shot */

        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_actions && is_player_unit(ctx, target_u)) {
            uint32_t seq_state = rd32(ctx, FE_MAP_SEQ_STATE_ADDR);
            bool in_prep = (seq_state >= 0x00100000u && rd8(ctx, seq_state + 0x3Cu) == 3u);
            uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
            bool player_phase = (ms >= 0x00100000u && rd8(ctx, ms + 0x08u) == 0u);
            bool phase_ending = (ms >= 0x00100000u) &&
                                (call_guest_ret(ctx, 0x00397F68u, f_00397F68, ms, 0u, 0u) != 0u);
            uint8_t  hp    = rd8(ctx, target_u + 0x8Fu);
            uint32_t flags = rd32(ctx, target_u + 0x94u);
            bool alive_ready = (hp > 0u) && ((flags & (0xC0u | 0x20u | 0x04u | 0x01u)) == 0u);

            const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, target_u);
            int8_t rem_mov = st ? fe5e_actions_remaining_mov(st, get_unit_full_mov(ctx, target_u)) : 0;

            if (!in_prep && player_phase && !phase_ending && alive_ready && rem_mov > 0) {
                int8_t ux = (int8_t)rd8(ctx, target_u + 0x90u);
                int8_t uy = (int8_t)rd8(ctx, target_u + 0x91u);
                uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
                if (mi >= 0x00100000u && ux >= 0 && ux < 32 && uy >= 0 && uy < 32) {
                    uint32_t occ = call_guest_ret(
                        ctx, 0x002EB280u, f_002EB280,
                        mi + 0x52u, (uint32_t)(int32_t)ux, (uint32_t)(int32_t)uy
                    );
                    if (occ == target_u) {
                        /* Ensure cursor sits squarely on target_u before SelectUnitAtCursor reads it */
                        uint32_t cursor = rd32(ctx, mi + 0x18u);
                        if (cursor >= 0x00100000u && act_writable(ctx, cursor, 0x40u)) {
                            float fx = (float)ux + 0.5f, fy = (float)uy + 0.5f;
                            fe5e_free_move_get_unit_world_pos(ctx, target_u, &fx, &fy);
                            uint32_t fxu, fyu;
                            memcpy(&fxu, &fx, 4); memcpy(&fyu, &fy, 4);
                            wr32(ctx, cursor + 0x14u, fxu); wr32(ctx, cursor + 0x18u, fyu);
                            wr32(ctx, cursor + 0x0Cu, fxu); wr32(ctx, cursor + 0x10u, fyu);
                            wr32(ctx, cursor + 0x04u, fxu); wr32(ctx, cursor + 0x08u, fyu);
                        }
                        uint32_t sel = call_guest_ret(ctx, 0x00177C50u, f_00177C50, ctx->r[0], 0u, 0u);
                        if (sel != 0u) {
                            g_idle_human_ptr = 0u;
                            fe5e_log_cat(
                                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                                "[5E ACT] 0x%08X Dash -> auto-entered Move state (%d Mov left)",
                                target_u, (int)rem_mov
                            );
                            ctx->r[15] = ctx->r[14];
                            return;
                        }
                        fe5e_log_cat(
                            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                            "[5E ACT] 0x%08X Dash auto-move SelectUnitAtCursor returned 0 (flags=0x%08X)",
                            target_u, flags
                        );
                    } else {
                        fe5e_log_cat(
                            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                            "[5E ACT] 0x%08X Dash auto-move tile mismatch: occ=0x%08X at (%d,%d)",
                            target_u, occ, (int)ux, (int)uy
                        );
                    }
                }
            } else {
                fe5e_log_cat(
                    FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                    "[5E ACT] 0x%08X Dash auto-move skipped: prep=%d pphase=%d end=%d ready=%d rem=%d",
                    target_u, in_prep ? 1 : 0, player_phase ? 1 : 0, phase_ending ? 1 : 0,
                    alive_ready ? 1 : 0, (int)rem_mov
                );
            }
        }
    }
    __orig_f_00177040(ctx);
    if (ctx->exit == EXIT_NONE && g_idle_human_ptr >= 0x00100000u) {
        uint32_t hp = g_idle_human_ptr;
        g_idle_human_ptr = 0u;
        uint32_t card_u = fe5e_free_move_on_idle_tick_post(ctx, hp);
        if (card_u >= 0x00100000u) {
            /* Native yield-safe tail-call to f_002EB31C so RomFS portrait reads (EXIT_SVC)
             * complete cleanly instead of being swallowed by fm_call_guest! */
            ctx->r[14] = ctx->r[15];
            ctx->r[0]  = card_u;
            ctx->r[1]  = 0u;
            ctx->r[15] = 0x002EB31Cu;
            f_002EB31C(ctx);
            return;
        }
    }
}
