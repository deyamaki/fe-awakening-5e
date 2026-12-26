#include "recomp.h"
#include "fe5e_actions.h"
#include "fe5e_camera.h"
#include "fe5e_debug.h"
#include "fe5e_downed.h"
#include "fe5e_free_move.h"
#include "fe5e_log.h"
#include "fe5e_reactions.h"
#include "fe5e_rules.h"
#include "fe5e_submenu.h"
#include "fe5e_throw.h"

extern int fe5e_job_ptr_to_idx(Context *ctx, uint32_t job_ptr);

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Verified Awakening MapInfo / UnitPool / MapStatus globals */
#define FE_MAP_INFO_PTR_ADDR    0x004D1120u /* MapInfo* (+0x04=MapMove*, +0x0C=MapMind*, +0x18=Cursor*, +0x1C=MapTarget*, +0x52=UnitGrid) */
#define FE_UNIT_POOL_PTR_ADDR   0x004D1104u /* UnitPool* (faction 0/1/2 linked lists, stride 0x0C) */
#define FE_MAP_STATUS_PTR_ADDR  0x004D1850u /* MapStatus* (+0x08=active_force) */
#define FE_MAP_SEQ_STATE_ADDR   0x004D5E2Cu /* MapSeq state ptr (+0x3C == 3 during Battle Prep formation mode) */
#define FE_INPUT_PAD_PTR_ADDR   0x004BDD74u /* InputPad* (+0x08=held, +0x10=just_pressed) */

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
extern void __orig_f_001DC39C(Context *ctx); /* mapUnitCommand::United::Decide (Pair Up -> opens -50% Move / Bonus Action submenu) */
extern void __orig_f_001DB6D0(Context *ctx); /* mapUnitCommand::UnitedChange::CheckUsability (Switch: locked on Pair-Up turn, pending BNS) */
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
extern void recomp_call(Context *ctx); /* Indirect guest function call dispatcher */
extern void f_002D4D3C(Context *ctx); /* Unit::CanUseItem(unit, item_data, in_map) -> int */
extern void f_002E6CC8(Context *ctx); /* Unit::CanEquipWeapon(unit, item_data, flags) -> int */
extern void f_002BC20C(Context *ctx); /* Unit::CanRally(unit, x, y) -> int */
extern void f_002EB280(Context *ctx); /* MapGrid::GetUnitAt(grid, x, y) -> Unit* */
extern void f_002F3AC0(Context *ctx); /* Unit::GetMaxHp(unit, flags) -> int */
extern void f_002EDEF4(Context *ctx); /* Unit::GetStat(unit, stat_idx, flags) -> int */
extern void f_0031521C(Context *ctx); /* Heap::Alloc(size) -> void* */
extern void f_002DD6A0(Context *ctx); /* MapTarget::Clear(target) */
extern void f_002DD5D4(Context *ctx); /* MapTarget::Build(target) */
extern void f_002DD354(Context *ctx); /* MapUnitCommandItem::Ctor(obj) -> obj */
extern void f_001DBE10(Context *ctx); /* mapUnitCommand::Fixed::Decide (Wait -> MapSeqMind) */
extern void f_00177C50(Context *ctx); /* MapSeqHuman::SelectUnitAtCursor(human_proc) -> int */
extern void f_00397F68(Context *ctx); /* MapStatus::IsPhaseAutoEnding(map_status) -> int */
extern void f_002EB31C(Context *ctx); /* MapHUD::ShowUnitCard(unit, flags) */
extern void f_00199178(Context *ctx); /* MapBattle::Create(parent_proc) — blocking native Overworld MapBattle */

/* Live 3D Throw Aiming bridge (implemented in fe5e_free_move_hooks.c) */
extern void fe5e_throw_ui_reset(void);
extern void fe5e_throw_ui_begin_aim(
    Context *ctx, uint32_t actor_u, int inv_slot, const Fe5eThrowItemInfo *info, float range_u
);
extern int  fe5e_throw_ui_tick_idle(Context *ctx, uint32_t human_ptr);

/* Overworld floating action indicator & aggro-probe bridge (implemented in fe5e_initiative_hooks.c) */
extern void fe5e_hud_push_action_toast(uint32_t unit_ptr, const char *label, uint32_t rgba, bool is_ai);
extern void fe5e_initiative_check_aggro_after_action(Context *ctx);
extern uint32_t fe5e_initiative_get_round(void);
extern bool fe5e_initiative_is_unit_done_this_round(Context *ctx, uint32_t unit_ptr);
extern bool fe5e_initiative_is_unit_in_active_group(uint32_t unit_ptr);
extern void fe5e_initiative_wake_revived_unit(uint32_t unit_ptr);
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
extern uint32_t fe5e_free_move_get_hovered_unit(void);
extern uint32_t fe5e_free_move_find_unit_at_cursor_now(Context *ctx);
extern void fe5e_free_move_request_y_menu(uint32_t unit_ptr);
extern void fe5e_free_move_on_cmd_menu_cancel(void);
extern void fe5e_free_move_clear_y_menu_state(void);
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

#define FE_VTABLE_MAP_UNIT_CMD    0x0049FE60u /* mapUnitCommand::MapUnitCommand */
#define FE_VTABLE_CMD_TRANSPORTER 0x0049FB40u /* Convoy -> Free */
#define FE_VTABLE_CMD_TREASURE    0x0049FBCCu /* Chest -> Bonus */
#define FE_VTABLE_CMD_UNIT_TRADE  0x0049FC58u /* Transfer -> Free */
#define FE_VTABLE_CMD_ITEM        0x0049FD48u /* Item -> Bonus (if consumable) + Free (Equip/Discard) */
#define FE_VTABLE_CMD_UNIT_CHG    0x0049FDD4u /* Switch -> Free */
#define FE_VTABLE_CMD_ROD         0x004A0008u /* Staff -> Action (non-Physic) and/or Bonus (Physic) */
#define FE_VTABLE_CMD_DOOR        0x004A0094u /* Door -> Bonus */
#define FE_VTABLE_CMD_TALK        0x004A0120u /* Talk -> Free */
#define FE_VTABLE_CMD_CHEER       0x004A01ACu /* mapUnitCommand::Cheer (Rally + custom/category proxies) */
#define FE_VTABLE_CMD_DANCE       0x004A0238u /* Dance -> Action */
#define FE_VTABLE_CMD_FIXED       0x004A02C4u /* mapUnitCommand::Fixed (Wait) */
#define FE_VTABLE_CMD_TRADE       0x004A0350u /* Trade -> Free */
#define FE_VTABLE_CMD_VISIT       0x004A03DCu /* Visit -> Bonus */
#define FE_VTABLE_CMD_ATTACK      0x004A0468u /* Attack -> Action */
#define FE_VTABLE_CMD_UNITED      0x004A04F4u /* Pair Up -> Action */
#define FE_VTABLE_CMD_BREAKDOWN   0x004A0580u /* BreakDown -> Action */
#define FE_VTABLE_CMD_UNITED_OFF  0x004A060Cu /* Separate -> Bonus (if separate_is_bonus) else Top-level */

typedef enum Fe5eMenuCategory {
    FE5E_CAT_MENU_ACTION = 0,
    FE5E_CAT_MENU_BONUS  = 1,
    FE5E_CAT_MENU_FREE   = 2,
    FE5E_CAT_MENU_COUNT  = 3
} Fe5eMenuCategory;

typedef struct Fe5eCatSubItem {
    uint32_t         real_item;    /* Original native MapUnitCommandItem* (0 for custom Help/Dash/Disengage) */
    uint32_t         vtable;       /* Native item vtable */
    uint32_t         name_u16;     /* UTF-16LE label pointer */
    uint32_t         help_u16;     /* UTF-16LE help pointer */
    bool             enabled;      /* True = selectable inside submenu; false = grayed out */
    Fe5eCustomAction custom_kind;  /* FE5E_CUSTOM_NONE for native items; HELP/DASH/DISENGAGE for custom */
} Fe5eCatSubItem;

typedef struct Fe5eGroupedMenuState {
    bool           active;
    uint32_t       menu_proc;
    uint32_t       wait_item;
    uint32_t       cat_objs[FE5E_CAT_MENU_COUNT];
    bool           cat_enabled[FE5E_CAT_MENU_COUNT];
    bool           cat_no_resource[FE5E_CAT_MENU_COUNT];
    int            cat_count[FE5E_CAT_MENU_COUNT];
    Fe5eCatSubItem buckets[FE5E_CAT_MENU_COUNT][FE5E_SUBMENU_MAX_ITEMS];
    int            open_cat;
} Fe5eGroupedMenuState;

static Fe5eGroupedMenuState g_cat;

/* Remembers the last chosen category & submenu item so pressing B from Target/Weapon
 * Select re-opens that exact category submenu with the cursor on the item just chosen.
 * Full-screen inventory/trade/convoy commands and any committed free sub-action return
 * cleanly to the top-level Main Menu instead of re-opening the Free submenu. */
static struct {
    bool             active;
    uint32_t         source_menu;        /* Old MapUnitCommand* that armed this return (never restore onto same menu) */
    uint32_t         unit_ptr;
    int              cat_idx;
    uint32_t         item_vtable;
    Fe5eCustomAction custom_kind;
    int              sub_layer1_idx;     /* >= 0 to also restore Layer-1 submenu (e.g. Pair Up cost, Throw item) */
    uint8_t          pre_committed_mask;
} g_cat_return;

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

/* Snapshot of the original lead's exact action/movement state before an uncommitted
 * in-menu Switch (MapMind+0x0F == 0). If the player presses B to exit/cancel the menu,
 * Awakening reverts Switch back to orig_lead via f_003D0610; restoring this snapshot
 * prevents Switch -> Cancel from wiping spent movement/actions! */
static struct {
    bool                active;
    uint32_t            orig_lead;
    uint32_t            cur_lead;
    bool                had_state;
    Fe5eUnitActionState state;
} g_switch_undo;

static void fe5e_actions_revert_uncommitted_switch(void) {
    if (!g_switch_undo.active) return;
    uint32_t orig_u = g_switch_undo.orig_lead;
    uint32_t cur_u  = g_switch_undo.cur_lead;
    bool     had    = g_switch_undo.had_state;
    Fe5eUnitActionState saved = g_switch_undo.state;
    g_switch_undo.active = false;

    if (cur_u >= 0x00100000u && cur_u != orig_u) {
        fe5e_actions_clear_unit(&g_actions, cur_u);
    }
    if (orig_u >= 0x00100000u) {
        if (had) {
            Fe5eUnitActionState *dst = fe5e_actions_find(&g_actions, orig_u);
            if (!dst) {
                dst = fe5e_actions_begin_turn_ex(&g_actions, orig_u, saved.max_mov, saved.actions_max);
            }
            if (dst) {
                *dst = saved;
                dst->unit_ptr = orig_u;
            }
        } else {
            fe5e_actions_clear_unit(&g_actions, orig_u);
        }
    }
}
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
static uint32_t         g_help_cmd_obj        = 0u;
static uint32_t         g_active_united_item  = 0u;
static uint32_t         g_active_unit_cmd_menu = 0u;
static Fe5ePairUpLeadCost g_pairup_lead_cost  = FE5E_PAIRUP_COST_HALF_MOV;

/* Deferred Pair-Up Lead cost for BG3 Initiative units paired onto BEFORE their Initiative
 * group activates later in the same round (so fe5e_actions_on_unit_turn_begin applies it cleanly!) */
typedef struct Fe5eDeferredPairUp {
    uint32_t           unit_ptr;
    Fe5ePairUpLeadCost mode;
    uint32_t           round;
} Fe5eDeferredPairUp;
#define FE5E_MAX_DEFERRED_PAIRUPS 16
static Fe5eDeferredPairUp g_deferred_pairups[FE5E_MAX_DEFERRED_PAIRUPS];
static uint32_t           g_deferred_pairup_cnt = 0u;
static uint32_t         g_cmd_scratch_buf     = 0u; /* 3584B guest heap: [0..255]=item ptr array, [256..]=UTF-16LE strings */
static uint32_t         g_str_dash_name       = 0u;
static uint32_t         g_str_dash_help       = 0u;
static uint32_t         g_str_diseng_name     = 0u;
static uint32_t         g_str_diseng_help     = 0u;
static uint32_t         g_str_help_name       = 0u;
static uint32_t         g_str_help_help       = 0u;
static uint32_t         g_str_cat_name[FE5E_CAT_MENU_COUNT];
static uint32_t         g_str_cat_help_ok[FE5E_CAT_MENU_COUNT];
static uint32_t         g_str_cat_help_nores[FE5E_CAT_MENU_COUNT];
static uint32_t         g_str_cat_help_empty[FE5E_CAT_MENU_COUNT];
static uint32_t         g_str_bonus_item_help = 0u;
static uint32_t         g_str_free_item_help  = 0u;
static uint32_t         g_str_throw_name      = 0u;
static uint32_t         g_str_throw_help      = 0u;

/* BG3 Throw Layer-1 item submenu & pending 3D aiming transition state */
typedef struct Fe5eThrowMenuSlot {
    int               inv_slot;
    Fe5eThrowItemInfo info;
    char              label[40];
    char              help[120];
} Fe5eThrowMenuSlot;

static struct {
    uint32_t          actor_u;
    int               count;
    Fe5eThrowMenuSlot slots[5];
} g_throw_menu;

static struct {
    bool              armed;
    bool              ready;
    uint32_t          actor_u;
    int               inv_slot;
    int               menu_idx;
    Fe5eThrowItemInfo info;
    float             range_u;
} g_pending_throw_aim;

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
    if (custom_act == FE5E_CUSTOM_BG3_MOVE || custom_act == FE5E_CUSTOM_THROW_AIM) {
        return; /* Silent clean BG3 inching / Throw aiming entry (toast fires on bottle impact!) */
    }
    if (is_ai_dash || custom_act == FE5E_CUSTOM_DASH) {
        fe5e_hud_push_action_toast(u, "DASH!", act_rgba(0x66, 0xFF, 0xEE, 0xFF), is_ai);
        return;
    }
    if (is_ai_disengage || custom_act == FE5E_CUSTOM_DISENGAGE) {
        fe5e_hud_push_action_toast(u, "DISENGAGE", act_rgba(0x78, 0xD8, 0xFF, 0xFF), is_ai);
        return;
    }
    if (custom_act == FE5E_CUSTOM_HELP) {
        fe5e_hud_push_action_toast(u, "HELP (ACT)", act_rgba(0x50, 0xFF, 0x98, 0xFF), false);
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
    if (g_cmd_scratch_buf >= 0x00100000u && act_writable(ctx, g_cmd_scratch_buf, 4096u)) {
        return true;
    }
    uint32_t buf = call_guest_ret(ctx, 0x0031521Cu, f_0031521C, 4096u, 0u, 0u);
    if (buf < 0x00100000u || !act_writable(ctx, buf, 4096u)) return false;
    g_cmd_scratch_buf     = buf;
    g_str_dash_name       = buf + 256u;
    g_str_dash_help       = buf + 320u;
    g_str_diseng_name     = buf + 576u;
    g_str_diseng_help     = buf + 640u;
    g_str_help_name       = buf + 896u;
    g_str_help_help       = buf + 960u;
    g_str_cat_name[0]     = buf + 1216u;
    g_str_cat_name[1]     = buf + 1280u;
    g_str_cat_name[2]     = buf + 1344u;
    g_str_cat_help_ok[0]  = buf + 1408u;
    g_str_cat_help_ok[1]  = buf + 1600u;
    g_str_cat_help_ok[2]  = buf + 1792u;
    g_str_cat_help_nores[0] = buf + 1984u;
    g_str_cat_help_nores[1] = buf + 2176u;
    g_str_cat_help_nores[2] = buf + 2368u;
    g_str_cat_help_empty[0] = buf + 2560u;
    g_str_cat_help_empty[1] = buf + 2752u;
    g_str_cat_help_empty[2] = buf + 2944u;
    g_str_bonus_item_help = buf + 3136u;
    g_str_free_item_help  = buf + 3328u;
    g_str_throw_name      = buf + 3520u;
    g_str_throw_help      = buf + 3584u;

    write_guest_utf16(ctx, g_str_dash_name,   "Dash", 32u);
    write_guest_utf16(ctx, g_str_dash_help,   "Action: Add your full base movement (+Mov) for this turn.", 120u);
    write_guest_utf16(ctx, g_str_diseng_name, "Disengage", 32u);
    write_guest_utf16(ctx, g_str_diseng_help, "Action: Move safely without provoking Opportunity Attacks.", 120u);
    write_guest_utf16(ctx, g_str_help_name,   "Help", 32u);
    write_guest_utf16(ctx, g_str_help_help,   "Action: Revive a downed ally to 1 HP (Bonus Action + Move only).", 120u);
    write_guest_utf16(ctx, g_str_throw_name,  "Throw", 32u);
    write_guest_utf16(ctx, g_str_throw_help,  "Action: Throw a Potion (all uses, splash heal/revive) or Tonic (half splash buff).", 120u);

    write_guest_utf16(ctx, g_str_cat_name[0], "Action", 32u);
    write_guest_utf16(ctx, g_str_cat_name[1], "Bonus",  32u);
    write_guest_utf16(ctx, g_str_cat_name[2], "Free",   32u);

    write_guest_utf16(ctx, g_str_cat_help_ok[0],    "Main Action commands (Attack, Staff, Help, Throw, Pair Up, Dash, Disengage).", 92u);
    write_guest_utf16(ctx, g_str_cat_help_ok[1],    "Bonus Action commands (Items, Physic, Rally, Door, Chest, Visit).", 92u);
    write_guest_utf16(ctx, g_str_cat_help_ok[2],    "Free commands costing no Action or Bonus (Talk, Trade, Switch, Convoy, Equip).", 92u);

    write_guest_utf16(ctx, g_str_cat_help_nores[0], "Action: No Main Actions remaining this turn.", 92u);
    write_guest_utf16(ctx, g_str_cat_help_nores[1], "Bonus: No Bonus Actions remaining this turn.", 92u);
    write_guest_utf16(ctx, g_str_cat_help_nores[2], "Free: No Free commands available right now.", 92u);

    write_guest_utf16(ctx, g_str_cat_help_empty[0], "Action: No Main Actions available right now.", 92u);
    write_guest_utf16(ctx, g_str_cat_help_empty[1], "Bonus: No Bonus Actions available right now.", 92u);
    write_guest_utf16(ctx, g_str_cat_help_empty[2], "Free: No Free commands available right now.", 92u);

    write_guest_utf16(ctx, g_str_bonus_item_help,   "Bonus Action: Use a Potion, Tonic, Seal, or consumable item.", 92u);
    write_guest_utf16(ctx, g_str_free_item_help,    "Free: Equip a weapon or manage inventory (Using items costs Bonus).", 92u);
    return true;
}

static uint32_t call_vtable_fn(Context *ctx, uint32_t obj, uint32_t slot_byte_off) {
    if (obj < 0x00100000u) return 0u;
    uint32_t vt = rd32(ctx, obj);
    if (vt < 0x00100000u) return 0u;
    uint32_t fn = rd32(ctx, vt + slot_byte_off);
    if (fn < 0x00100000u) return 0u;
    return call_guest_ret(ctx, fn, recomp_call, obj, 0u, 0u);
}

static bool unit_has_consumable_item(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return false;
    for (int s = 0; s < 5; ++s) {
        uint16_t iid = get_unit_slot_item_id(ctx, u, s);
        /* Potions/Tonics (152..163), Boosters/Seals (167..179), Confects/Seed of Trust (183..187) */
        if ((iid >= 152u && iid <= 163u) || (iid >= 167u && iid <= 179u) || (iid >= 183u && iid <= 187u)) {
            return true;
        }
    }
    return false;
}

/* Locate nearest BG3 Downed Blue Player ally within continuous FE5E_HELP_REACH_UNITS (2.00u = 3.0m). */
static uint32_t find_nearest_downed_ally(Context *ctx, uint32_t actor_u) {
    if (actor_u < 0x00100000u || fe5e_downed_count() == 0u) return 0u;
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return 0u;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    float ax = (float)(int8_t)rd8(ctx, actor_u + 0x90u) + 0.5f;
    float az = (float)(int8_t)rd8(ctx, actor_u + 0x91u) + 0.5f;
    fe5e_free_move_get_unit_world_pos(ctx, actor_u, &ax, &az);

    /* Only use MapMind integer destination when grid movement (Free Movement OFF) is active;
     * in Free Movement, fe5e_free_move_get_unit_world_pos() is already the exact continuous spot
     * (never snap back to a displaced logical tile or stale MapMind coords)! */
    if (!cfg || !cfg->enable_free_movement) {
        uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
        uint32_t mind = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x0Cu) : 0u;
        if (mind >= 0x00100000u) {
            int8_t sx = (int8_t)rd8(ctx, mind + 0x02u);
            int8_t sz = (int8_t)rd8(ctx, mind + 0x03u);
            int8_t dx = (int8_t)rd8(ctx, mind + 0x05u);
            int8_t dz = (int8_t)rd8(ctx, mind + 0x06u);
            if (dx != sx || dz != sz) {
                ax = (float)dx + 0.5f;
                az = (float)dz + 0.5f;
            }
        }
    }

    const float max_r2 = (FE5E_HELP_REACH_UNITS + 0.01f) * (FE5E_HELP_REACH_UNITS + 0.01f);
    uint32_t best = 0u;
    float best_d2 = max_r2 + 1.0f;

    uint32_t ally = rd32(ctx, pool_base + 0x00u);
    int guard = 0;
    while (ally >= 0x00100000u && guard++ < 128) {
        if (ally != actor_u && fe5e_downed_is_downed(ally)) {
            uint8_t hp = rd8(ctx, ally + 0x8Fu);
            uint32_t fl = rd32(ctx, ally + 0x94u);
            if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u)) == 0u) {
                float bx = (float)(int8_t)rd8(ctx, ally + 0x90u) + 0.5f;
                float bz = (float)(int8_t)rd8(ctx, ally + 0x91u) + 0.5f;
                fe5e_free_move_get_unit_world_pos(ctx, ally, &bx, &bz);
                float ddx = bx - ax;
                float ddz = bz - az;
                float d2  = ddx * ddx + ddz * ddz;
                if (d2 <= max_r2 && d2 < best_d2) {
                    best_d2 = d2;
                    best    = ally;
                }
            }
        }
        ally = rd32(ctx, ally + 0x0Cu);
    }
    return best;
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

void fe5e_actions_arm_bg3_direct_move(void) {
    g_pending_custom_mind = FE5E_CUSTOM_BG3_MOVE;
}

void fe5e_actions_on_map_start(void) {
    fe5e_actions_reset_all(&g_actions);
    memset(&g_pending_mind, 0, sizeof(g_pending_mind));
    g_pending_custom_mind     = FE5E_CUSTOM_NONE;
    g_pending_menu_exit_flags = 0u;
    g_dash_reselect_unit      = 0u;
    g_finish_post.active      = false;
    g_switch_post.active      = false;
    g_switch_undo.active      = false;
    g_ai_dash_boost_unit       = 0u;
    g_ai_dash_active_unit      = 0u;
    g_ai_disengage_active_unit = 0u;
    g_ai_kite_pending_unit     = 0u;
    g_ai_kite_active_unit      = 0u;
    g_in_ai_think              = false;
    g_dash_cmd_obj             = 0u;
    g_disengage_cmd_obj        = 0u;
    g_help_cmd_obj             = 0u;
    g_active_united_item       = 0u;
    g_active_unit_cmd_menu     = 0u;
    g_pairup_lead_cost         = FE5E_PAIRUP_COST_HALF_MOV;
    g_deferred_pairup_cnt      = 0u;
    memset(&g_cat, 0, sizeof(g_cat));
    g_cat.open_cat = -1;
    memset(&g_cat_return, 0, sizeof(g_cat_return));
    memset(&g_throw_menu, 0, sizeof(g_throw_menu));
    memset(&g_pending_throw_aim, 0, sizeof(g_pending_throw_aim));
    fe5e_throw_global_tonics_reset();
    fe5e_throw_ui_reset();
    fe5e_submenu_on_map_start();
}

bool fe5e_actions_is_disengaged(uint32_t unit_ptr) {
    if (unit_ptr >= 0x00100000u && unit_ptr == g_ai_disengage_active_unit) return true;
    const Fe5eUnitActionState *s = fe5e_actions_find_const(&g_actions, unit_ptr);
    return s != NULL && s->disengaged != 0u;
}

void fe5e_actions_on_unit_turn_begin(Context *ctx, uint32_t unit_ptr);

/* Unified BG3 Revive Economy (Help, Healing Staves, Fortify):
 * Regardless of how a Downed ally is revived, they wake up with Bonus Action + full Movement
 * only (ACT = 0, BNS = 1) and immediately become movable during Player Phase so they can
 * reposition out of danger or drink a potion right away! */
void fe5e_actions_on_unit_revived(Context *ctx, uint32_t revived_u) {
    if (revived_u < 0x00100000u) return;
    fe5e_downed_mark_revived_bonus_only(revived_u);
    fe5e_initiative_wake_revived_unit(revived_u);

    uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
    bool player_phase = (ms >= 0x00100000u && rd8(ctx, ms + 0x08u) == 0u);
    if (player_phase && is_player_unit(ctx, revived_u)) {
        uint32_t rfl = rd32(ctx, revived_u + 0x94u);
        if (act_writable(ctx, revived_u + 0x94u, 4u)) {
            wr32(ctx, revived_u + 0x94u, rfl & ~0x01u); /* Immediately un-gray so player can move/heal now! */
        }
        fe5e_actions_on_unit_turn_begin(ctx, revived_u);
    }
}

void fe5e_actions_on_unit_turn_begin(Context *ctx, uint32_t unit_ptr) {
    if (unit_ptr < 0x00100000u) return;
    int8_t mov = get_unit_full_mov(ctx, unit_ptr);
    uint8_t max_act = get_unit_max_actions(ctx, unit_ptr);
    Fe5eUnitActionState *st = fe5e_actions_begin_turn_ex(&g_actions, unit_ptr, mov, max_act);
    fe5e_reactions_on_unit_turn_begin(unit_ptr);

    /* Apply any deferred same-round Pair-Up Mount cost queued while this unit waited for its Initiative slot */
    if (st && g_deferred_pairup_cnt > 0u) {
        uint32_t cur_round = fe5e_initiative_get_round();
        for (uint32_t i = 0u; i < g_deferred_pairup_cnt; ) {
            if (g_deferred_pairups[i].round != cur_round) {
                g_deferred_pairups[i] = g_deferred_pairups[--g_deferred_pairup_cnt];
                continue;
            }
            if (g_deferred_pairups[i].unit_ptr == unit_ptr) {
                Fe5ePairUpLeadCost mode = g_deferred_pairups[i].mode;
                g_deferred_pairups[i] = g_deferred_pairups[--g_deferred_pairup_cnt];
                fe5e_actions_apply_pairup_lead_cost(st, mov, mode, false);
                continue;
            }
            i++;
        }
    }
    /* BG3 Revived-by-Help: starts conscious turn with only Bonus Action + Movement (ACT = 0, BNS = 1)! */
    if (st && fe5e_downed_consume_revived_bonus_only(unit_ptr)) {
        fe5e_actions_apply_revived_bonus_only(st);
        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E DOWN] Unit 0x%08X woke from Help -> Bonus Action + Movement only (ACT=0, BNS=1)",
            unit_ptr);
    }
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
    /* Always read live Unit::GetMov(u, 3) when movement is requested so mid-turn
     * Pair-Up, Separate, Rally Movement, Boots, and Mov+1 update the action bar immediately! */
    int8_t  base_mov = (out_rem_mov || out_max_mov)
                     ? get_unit_full_mov(ctx, unit_ptr)
                     : ((s && s->max_mov > 0) ? s->max_mov : 0);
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
    if (out_actions)    *out_actions    = fe5e_actions_effective_actions_left(s);
    if (out_bonus)      *out_bonus      = fe5e_actions_effective_bonus_left(s);
    if (out_rem_mov)    *out_rem_mov    = fe5e_actions_remaining_mov(s, base_mov);
    if (out_max_mov)    *out_max_mov    = fe5e_actions_total_mov(s, base_mov);
    if (out_partial)    *out_partial    = (s->acted_this_turn != 0u);
    if (out_dashed)     *out_dashed     = (s->dashed != 0u);
    if (out_disengaged) *out_disengaged = (s->disengaged != 0u);
    return true;
}

static int8_t estimate_paired_lead_mov(Context *ctx, uint32_t lead_ptr, uint32_t partner_ptr) {
    int8_t mov = get_unit_full_mov(ctx, lead_ptr);
    if (partner_ptr >= 0x00100000u) {
        uint32_t pjob = rd32(ctx, partner_ptr + 0x68u);
        if (pjob >= 0x00100000u) {
            int8_t pbonus = (int8_t)rd8(ctx, pjob + 0x38u);
            int sum = (int)mov + (int)pbonus;
            if (sum < 0) sum = 0;
            if (sum > 30) sum = 30;
            mov = (int8_t)sum;
        }
    }
    return mov;
}

bool fe5e_actions_get_pairup_preview_cost(
    Context *ctx,
    uint32_t lead_ptr,
    uint32_t partner_ptr,
    Fe5ePairUpLeadCost *out_applied_mode,
    bool *out_lead_done,
    float *out_half_mov_m
) {
    if (lead_ptr < 0x00100000u) return false;
    bool done = fe5e_initiative_is_unit_done_this_round(ctx, lead_ptr);
    int8_t paired_mov = estimate_paired_lead_mov(ctx, lead_ptr, partner_ptr);
    bool waiting_init_slot = !done && ((rd32(ctx, lead_ptr + 0x94u) & 0x01u) != 0u);
    const Fe5eUnitActionState *st = waiting_init_slot ? NULL : fe5e_actions_find_const(&g_actions, lead_ptr);
    Fe5ePairUpLeadCost mode = g_pairup_lead_cost;
    if (!done && !fe5e_actions_lead_can_pay_pairup(st, paired_mov, mode, false)) {
        Fe5ePairUpLeadCost alt = (mode == FE5E_PAIRUP_COST_BONUS)
                               ? FE5E_PAIRUP_COST_HALF_MOV
                               : FE5E_PAIRUP_COST_BONUS;
        if (fe5e_actions_lead_can_pay_pairup(st, paired_mov, alt, false)) {
            mode = alt;
        } else {
            mode = FE5E_PAIRUP_COST_HALF_MOV;
        }
    }
    if (out_applied_mode) *out_applied_mode = mode;
    if (out_lead_done)    *out_lead_done    = done;
    if (out_half_mov_m)   *out_half_mov_m   = (float)paired_mov * 0.5f * 1.5f;
    return true;
}

float fe5e_actions_get_remaining_mov_f(Context *ctx, uint32_t unit_ptr) {
    if (unit_ptr < 0x00100000u) return 0.0f;
    const Fe5eUnitActionState *s = fe5e_actions_find_const(&g_actions, unit_ptr);
    int8_t base_mov = get_unit_full_mov(ctx, unit_ptr);
    return fe5e_actions_remaining_mov_f(s, base_mov);
}

float fe5e_actions_get_total_mov_f(Context *ctx, uint32_t unit_ptr) {
    if (unit_ptr < 0x00100000u) return 0.0f;
    const Fe5eUnitActionState *s = fe5e_actions_find_const(&g_actions, unit_ptr);
    int8_t base_mov = get_unit_full_mov(ctx, unit_ptr);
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
        g_cat_return.active  = false; /* Real command dispatched -> clear B-cancel submenu return memory */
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
                    if (fac == 0u) {
                        g_switch_undo.active = false;
                        fe5e_free_move_clear_y_menu_state();
                        if (g_pending_custom_mind == FE5E_CUSTOM_BG3_MOVE &&
                            rd8(ctx, mind + 0x07u) == FE5E_MIND_MOVE_WAIT) {
                            /* Route BG3 direct move through clean silent Wait (0x01) instead of Ambush Bump (0x18)! */
                            if (act_writable(ctx, mind + 0x07u, 1u)) {
                                mem_write8(ctx, mind + 0x07u, FE5E_MIND_WAIT);
                            }
                        }
                    }
                    uint8_t mind_id         = rd8(ctx, mind + 0x07u);
                    bool    is_ai_dash      = (fac != 0u && u == g_ai_dash_active_unit);
                    bool    is_ai_disengage = (fac != 0u && u == g_ai_disengage_active_unit);
                    bool    is_ai_kite      = (fac != 0u && u == g_ai_kite_active_unit);

                    int8_t  slot    = (int8_t)rd8(ctx, mind + 0x08u);
                    uint16_t item_id = (slot >= 0 && slot < 5) ? get_unit_slot_item_id(ctx, u, (int)slot) : 0u;

                    /* Emit live floating overworld indicator right as the unit begins its action! */
                    if (!oa_mover_killed) {
                        Fe5eCustomAction toast_act = (fac == 0u) ? g_pending_custom_mind : FE5E_CUSTOM_NONE;
                        if (fac == 0u && toast_act == FE5E_CUSTOM_BG3_MOVE) {
                            const Fe5eUnitActionState *pst = fe5e_actions_find_const(&g_actions, u);
                            if (pst && pst->dash_pending) {
                                toast_act = FE5E_CUSTOM_DASH; /* Show "DASH!" right when Dash movement commits */
                            }
                        } else if (fac == 0u && toast_act == FE5E_CUSTOM_DASH && cfg->bg3_direct_move) {
                            toast_act = FE5E_CUSTOM_BG3_MOVE; /* Don't flash premature DASH! before Dash move commits */
                        }
                        emit_action_toast(
                            u, mind_id, item_id,
                            toast_act,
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
                        mind_id == FE5E_MIND_STAFF || mind_id == FE5E_MIND_TALK ||
                        mind_id == FE5E_MIND_PAIR_UP) {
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
            } else if (custom_act == FE5E_CUSTOM_HELP && still_on_map) {
                if (st->dash_pending) {
                    if (has_fm_c ? (fm_cost > 0.05f) : (move_cost > 0)) {
                        fe5e_actions_commit_dash_preview(st);
                    } else {
                        fe5e_actions_cancel_dash_preview(st);
                    }
                }
                fe5e_actions_apply_help(st, grid_mc, full_mov);
                if (has_fm_c && fm_cost > 0.0f) fe5e_actions_spend_mov_f(st, fm_cost, full_mov);
                uint32_t revived_u = find_nearest_downed_ally(ctx, u);
                if (revived_u >= 0x00100000u) {
                    fe5e_downed_clear(revived_u);
                    if (act_writable(ctx, revived_u + 0x8Fu, 1u)) {
                        mem_write8(ctx, revived_u + 0x8Fu, 1u);
                    }
                    fe5e_actions_on_unit_revived(ctx, revived_u);
                    fe5e_hud_push_action_toast(revived_u, "HELPED! (1 HP, BNS)", act_rgba(0x50, 0xFF, 0x98, 0xFF), false);
                    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                        "[5E DOWN] Unit 0x%08X used Help -> revived 0x%08X to 1 HP (BNS + MOV ready now!)",
                        u, revived_u);
                }
                cost = FE5E_COST_ACTION;
                g_finish_post.log_cmd_str = "Help";
                g_finish_post.was_player_dash = false;
                should_end = false;
            } else if (custom_act == FE5E_CUSTOM_BG3_MOVE && still_on_map) {
                /* BG3 Direct Commit-on-Move: commit pending Dash if active, deduct ONLY distance walked,
                 * keep unit active at its new spot, and return straight to Idle cursor! */
                if (st->dash_pending) {
                    if (has_fm_c ? (fm_cost > 0.05f) : (move_cost > 0)) {
                        fe5e_actions_commit_dash_preview(st);
                    } else {
                        fe5e_actions_cancel_dash_preview(st);
                    }
                }
                cost = FE5E_COST_FREE;
                g_finish_post.log_cmd_str = "BG3 Move";
                if (has_fm_c && fm_cost > 0.0f) fe5e_actions_spend_mov_f(st, fm_cost, full_mov);
                should_end = fe5e_actions_consume(st, FE5E_COST_FREE, grid_mc, full_mov, false, cfg->actions_manual_end_turn != 0);
            } else if (custom_act == FE5E_CUSTOM_THROW_AIM && still_on_map) {
                /* Clean menu exit into Live 3D Throw Aiming: commits any movement walked so far
                 * as FREE (Action is only deducted once the thrown bottle impacts!). */
                if (st->dash_pending) {
                    if (has_fm_c ? (fm_cost > 0.05f) : (move_cost > 0)) {
                        fe5e_actions_commit_dash_preview(st);
                    } else {
                        fe5e_actions_cancel_dash_preview(st);
                    }
                }
                cost = FE5E_COST_FREE;
                g_finish_post.log_cmd_str = "Throw (Aim)";
                if (has_fm_c && fm_cost > 0.0f) fe5e_actions_spend_mov_f(st, fm_cost, full_mov);
                should_end = false;
                if (g_pending_throw_aim.armed && g_pending_throw_aim.actor_u == u) {
                    g_pending_throw_aim.ready = true;
                }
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
                /* If a Healing Staff (including AoE Fortify!) raised any Downed ally above 1 HP, revive cleanly! */
                if (mind_id == FE5E_MIND_STAFF && fe5e_downed_count() > 0u) {
                    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
                    uint32_t ally = (pool_base >= 0x00100000u) ? rd32(ctx, pool_base + 0x00u) : 0u;
                    int guard = 0;
                    while (ally >= 0x00100000u && guard++ < 128) {
                        if (fe5e_downed_is_downed(ally) &&
                            (rd8(ctx, ally + 0x8Fu) > 1u ||
                             (g_pending_mind.valid && g_pending_mind.target_ptr == ally))) {
                            fe5e_downed_clear(ally);
                            fe5e_actions_on_unit_revived(ctx, ally);
                            fe5e_hud_push_action_toast(ally, "REVIVED! (BNS)", act_rgba(0x50, 0xFF, 0x98, 0xFF), false);
                        }
                        ally = rd32(ctx, ally + 0x0Cu);
                    }
                }
                /* 5e Mount-Up Pair Up: Lead pays the chosen -50% Move OR Bonus Action cost, keeps Main Action,
                 * and Switch is locked for the rest of this turn! */
                if (mind_id == FE5E_MIND_PAIR_UP && g_pending_mind.valid && g_pending_mind.target_ptr >= 0x00100000u) {
                    uint32_t lead_u = g_pending_mind.target_ptr;
                    bool lead_done = fe5e_initiative_is_unit_done_this_round(ctx, lead_u);
                    bool waiting_init_slot = !lead_done && ((rd32(ctx, lead_u + 0x94u) & 0x01u) != 0u);
                    int8_t lead_mov = get_unit_full_mov(ctx, lead_u);
                    uint8_t lead_max_act = get_unit_max_actions(ctx, lead_u);
                    Fe5ePairUpLeadCost applied = g_pairup_lead_cost;
                    if (waiting_init_slot) {
                        /* Lead hasn't taken its Initiative turn yet this round: queue cost so its upcoming turn applies it! */
                        if (g_deferred_pairup_cnt < FE5E_MAX_DEFERRED_PAIRUPS) {
                            g_deferred_pairups[g_deferred_pairup_cnt].unit_ptr = lead_u;
                            g_deferred_pairups[g_deferred_pairup_cnt].mode     = g_pairup_lead_cost;
                            g_deferred_pairups[g_deferred_pairup_cnt].round    = fe5e_initiative_get_round();
                            g_deferred_pairup_cnt++;
                        }
                    } else {
                        Fe5eUnitActionState *lead_st = fe5e_actions_get_or_init_ex(&g_actions, lead_u, lead_mov, lead_max_act);
                        applied = fe5e_actions_apply_pairup_lead_cost(lead_st, lead_mov, g_pairup_lead_cost, lead_done);
                    }
                    if (!lead_done) {
                        if (applied == FE5E_PAIRUP_COST_BONUS) {
                            fe5e_hud_push_action_toast(lead_u, "PAIR (BNS)", act_rgba(0xFF, 0xA0, 0x30, 0xFF), false);
                        } else {
                            fe5e_hud_push_action_toast(lead_u, "PAIR (-50% MOV)", act_rgba(0x68, 0xD4, 0xFF, 0xFF), false);
                        }
                    }
                    fe5e_log_cat(
                        FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                        "[5E ACT] Pair Up 0x%08X -> Lead 0x%08X (done=%d, deferred=%d, cost=%s, switch_locked=1)",
                        u, lead_u, lead_done ? 1 : 0, waiting_init_slot ? 1 : 0,
                        (applied == FE5E_PAIRUP_COST_BONUS) ? "BNS" : "-50%MOV"
                    );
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

static int find_top_cat_index(uint32_t obj) {
    if (!g_cat.active || obj < 0x00100000u) return -1;
    for (int i = 0; i < FE5E_CAT_MENU_COUNT; ++i) {
        if (g_cat.cat_objs[i] == obj) return i;
    }
    return -1;
}

static bool unit_has_throwable_item(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return false;
    for (int s = 0; s < 5; ++s) {
        uint16_t iid  = get_unit_slot_item_id(ctx, u, s);
        uint8_t  uses = rd8(ctx, u + 0xA0u + (uint32_t)s * 4u + 2u);
        if (fe5e_throw_classify_item(iid, uses).kind != FE5E_THROW_NONE) return true;
    }
    return false;
}

static void on_throw_item_decide(Context *ctx, int item_index, void *user_data) {
    (void)user_data;
    if (item_index < 0 || item_index >= g_throw_menu.count) return;
    const Fe5eThrowMenuSlot *ts = &g_throw_menu.slots[item_index];
    uint32_t u = g_throw_menu.actor_u;
    if (u < 0x00100000u) return;

    int str_val = (int)(int32_t)call_guest_ret(ctx, 0x002EDEF4u, f_002EDEF4, u, 1u, 1u);
    g_pending_throw_aim.armed    = true;
    g_pending_throw_aim.ready    = false;
    g_pending_throw_aim.actor_u  = u;
    g_pending_throw_aim.inv_slot = ts->inv_slot;
    g_pending_throw_aim.menu_idx = item_index;
    g_pending_throw_aim.info     = ts->info;
    g_pending_throw_aim.range_u  = fe5e_throw_calc_range(str_val);

    g_cat_return.active   = false;
    g_pending_custom_mind = FE5E_CUSTOM_THROW_AIM;
    uint32_t wait_it = (g_cat.wait_item >= 0x00100000u) ? g_cat.wait_item : g_cat.cat_objs[0];
    call_guest_ret(ctx, 0x001DBE10u, f_001DBE10, wait_it, 0u, 0u);
}

static bool open_throw_item_submenu(Context *ctx, uint32_t u, int initial_index, bool instant) {
    if (u < 0x00100000u) return false;
    memset(&g_throw_menu, 0, sizeof(g_throw_menu));
    g_throw_menu.actor_u = u;

    Fe5eSubMenuSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.parent_menu_fallback = g_cat.menu_proc;
    spec.instant              = instant;

    for (int s = 0; s < 5; ++s) {
        uint16_t iid  = get_unit_slot_item_id(ctx, u, s);
        uint8_t  uses = rd8(ctx, u + 0xA0u + (uint32_t)s * 4u + 2u);
        Fe5eThrowItemInfo ti = fe5e_throw_classify_item(iid, uses);
        if (ti.kind == FE5E_THROW_NONE) continue;

        int idx = g_throw_menu.count++;
        Fe5eThrowMenuSlot *dst = &g_throw_menu.slots[idx];
        dst->inv_slot = s;
        dst->info     = ti;
        if (ti.kind == FE5E_THROW_POTION) {
            if (ti.uses > 1u) {
                snprintf(dst->label, sizeof(dst->label), "%s x%u", ti.short_name, (unsigned)ti.uses);
            } else {
                snprintf(dst->label, sizeof(dst->label), "%s", ti.short_name);
            }
            snprintf(
                dst->help, sizeof(dst->help),
                "Throw whole bottle (%u use%s): %ud%u+%d splash heal & revives downed allies.",
                (unsigned)ti.uses, (ti.uses > 1u) ? "s" : "",
                (unsigned)ti.dice_count, (unsigned)ti.dice_sides, (int)ti.flat_bonus
            );
        } else {
            snprintf(dst->label, sizeof(dst->label), "%s", ti.short_name);
            snprintf(
                dst->help, sizeof(dst->help),
                "Splash Tonic (half strength): +%d %s to all allies in splash for this map.",
                (int)ti.tonic_bonus, ti.stat_abbr
            );
        }
        spec.items[idx].label   = dst->label;
        spec.items[idx].help    = dst->help;
        spec.items[idx].enabled = true;
    }

    if (g_throw_menu.count <= 0) return false;
    spec.item_count        = g_throw_menu.count;
    spec.initial_index     = (initial_index >= 0 && initial_index < g_throw_menu.count) ? initial_index : 0;
    spec.on_decide         = on_throw_item_decide;
    spec.user_data         = NULL;
    spec.decide_close_mask = 0x0110u; /* Close L1 + L0 + Main cleanly */
    return fe5e_submenu_open(ctx, &spec);
}

/* Called by fe5e_free_move_hooks.c right when the thrown bottle impacts (tx, tz). */
void fe5e_actions_on_throw_impact(
    Context *ctx, uint32_t actor_u, int inv_slot, const Fe5eThrowItemInfo *info, float tx, float tz
) {
    if (!ctx || !info || actor_u < 0x00100000u) return;

    /* 1. Seed a crisp 5e RNG for potion splash roll */
    Fe5eRng rng;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    uint64_t seed = ((uint64_t)ts.tv_nsec ^ ((uint64_t)ts.tv_sec << 24) ^
                     ((uint64_t)actor_u << 7) ^ ((uint64_t)info->item_id << 32)) | 1ULL;
    fe5e_rng_seed(&rng, seed);

    int32_t heal_roll = (info->kind == FE5E_THROW_POTION) ? fe5e_throw_roll_potion(&rng, info) : 0;
    int affected = 0;

    /* 2. Apply splash to all friendly units (Player faction 0 + Ally faction 2) inside splash radius */
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    const float hit_r  = FE5E_THROW_SPLASH_RADIUS + 0.15f;
    const float hit_r2 = hit_r * hit_r;
    if (pool_base >= 0x00100000u) {
        static const uint32_t k_friendly_facs[2] = { 0u, 2u };
        for (int fi = 0; fi < 2; ++fi) {
            uint32_t ally = rd32(ctx, pool_base + k_friendly_facs[fi] * 0x0Cu);
            int guard = 0;
            while (ally >= 0x00100000u && guard++ < 128) {
                uint32_t fl = rd32(ctx, ally + 0x94u);
                bool downed = fe5e_downed_is_downed(ally);
                bool on_map = ((fl & (0xC0u | 0x20u | 0x04u)) == 0u) && (rd8(ctx, ally + 0x8Fu) > 0u || downed);
                if (on_map) {
                    float ux = (float)(int8_t)rd8(ctx, ally + 0x90u) + 0.5f;
                    float uz = (float)(int8_t)rd8(ctx, ally + 0x91u) + 0.5f;
                    fe5e_free_move_get_unit_world_pos(ctx, ally, &ux, &uz);
                    float dx = ux - tx, dz = uz - tz;
                    if (dx * dx + dz * dz <= hit_r2) {
                        if (info->kind == FE5E_THROW_POTION) {
                            int32_t max_hp = (int32_t)call_guest_ret(ctx, 0x002F3AC0u, f_002F3AC0, ally, 3u, 0u);
                            if (max_hp < 1) max_hp = 1;
                            if (max_hp > 80) max_hp = 80;
                            if (downed) {
                                int32_t new_hp = (heal_roll > max_hp) ? max_hp : heal_roll;
                                if (new_hp < 1) new_hp = 1;
                                fe5e_downed_clear(ally);
                                if (act_writable(ctx, ally + 0x8Fu, 1u)) {
                                    mem_write8(ctx, ally + 0x8Fu, (uint8_t)new_hp);
                                }
                                fe5e_actions_on_unit_revived(ctx, ally);
                                char msg[40];
                                snprintf(msg, sizeof(msg), "REVIVED +%d HP!", (int)new_hp);
                                fe5e_hud_push_action_toast(ally, msg, act_rgba(0x50, 0xFF, 0x98, 0xFF), false);
                                affected++;
                            } else {
                                int32_t cur_hp = (int32_t)rd8(ctx, ally + 0x8Fu);
                                int32_t new_hp = cur_hp + heal_roll;
                                if (new_hp > max_hp) new_hp = max_hp;
                                int32_t gained = new_hp - cur_hp;
                                if (gained > 0 && act_writable(ctx, ally + 0x8Fu, 1u)) {
                                    mem_write8(ctx, ally + 0x8Fu, (uint8_t)new_hp);
                                    char msg[32];
                                    snprintf(msg, sizeof(msg), "+%d HP!", (int)gained);
                                    fe5e_hud_push_action_toast(ally, msg, act_rgba(0x58, 0xFF, 0xA8, 0xFF), false);
                                    affected++;
                                } else {
                                    fe5e_hud_push_action_toast(ally, "FULL HP", act_rgba(0xB0, 0xF0, 0xC8, 0xFF), false);
                                }
                            }
                        } else if (info->kind == FE5E_THROW_TONIC && !downed) {
                            bool applied = fe5e_throw_tonic_apply(fe5e_throw_global_tonics(), ally, info->tonic_stat);
                            if (applied) {
                                if (info->tonic_stat == 0u && act_writable(ctx, ally + 0x8Fu, 1u)) {
                                    int32_t max_hp = (int32_t)call_guest_ret(ctx, 0x002F3AC0u, f_002F3AC0, ally, 3u, 0u);
                                    int32_t cur_hp = (int32_t)rd8(ctx, ally + 0x8Fu) + (int32_t)info->tonic_bonus;
                                    if (max_hp > 0 && cur_hp > max_hp) cur_hp = max_hp;
                                    mem_write8(ctx, ally + 0x8Fu, (uint8_t)cur_hp);
                                }
                                char msg[32];
                                snprintf(msg, sizeof(msg), "+%d %s!", (int)info->tonic_bonus, info->stat_abbr);
                                fe5e_hud_push_action_toast(ally, msg, act_rgba(0xFF, 0xDA, 0x58, 0xFF), false);
                                affected++;
                            } else {
                                fe5e_hud_push_action_toast(ally, "ALREADY BUFFED", act_rgba(0xC8, 0xC8, 0xD4, 0xFF), false);
                            }
                        }
                    }
                }
                ally = rd32(ctx, ally + 0x0Cu);
            }
        }
    }

    /* 3. Remove the entire thrown item from actor's inventory and compact slots 0..4 */
    if (inv_slot >= 0 && inv_slot < 5 && act_writable(ctx, actor_u + 0xA0u, 20u)) {
        for (int s = inv_slot; s < 4; ++s) {
            uint32_t next_slot = rd32(ctx, actor_u + 0xA0u + (uint32_t)(s + 1) * 4u);
            wr32(ctx, actor_u + 0xA0u + (uint32_t)s * 4u, next_slot);
        }
        wr32(ctx, actor_u + 0xA0u + 16u, 0u);
    }

    /* 4. Deduct 1 Main Action from the thrower (keeping Bonus + remaining Movement active!) */
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    int8_t full_mov = get_unit_full_mov(ctx, actor_u);
    Fe5eUnitActionState *st = fe5e_actions_get_or_init_ex(&g_actions, actor_u, full_mov, get_unit_max_actions(ctx, actor_u));
    if (st->dash_pending) {
        fe5e_actions_cancel_dash_preview(st);
    }
    bool manual_end = (cfg && cfg->actions_manual_end_turn != 0);
    bool has_bns    = (!manual_end && st->bonus_actions_left > 0u &&
                       fe5e_actions_remaining_mov(st, full_mov) <= 0)
                    ? unit_has_usable_bonus_now(ctx, actor_u) : false;
    bool should_end = fe5e_actions_consume(st, FE5E_COST_ACTION, 0, full_mov, has_bns, manual_end);
    if (should_end && act_writable(ctx, actor_u + 0x94u, 4u)) {
        wr32(ctx, actor_u + 0x94u, rd32(ctx, actor_u + 0x94u) | 0x01u);
        fe5e_actions_clear_unit(&g_actions, actor_u);
    }

    char tmsg[40];
    if (info->kind == FE5E_THROW_POTION) {
        snprintf(tmsg, sizeof(tmsg), "THREW %s (%d HP)", info->short_name, (int)heal_roll);
        fe5e_hud_push_action_toast(actor_u, tmsg, act_rgba(0x58, 0xFF, 0xA8, 0xFF), false);
    } else {
        snprintf(tmsg, sizeof(tmsg), "THREW %s", info->short_name);
        fe5e_hud_push_action_toast(actor_u, tmsg, act_rgba(0xFF, 0xDA, 0x58, 0xFF), false);
    }
    fe5e_log_cat(
        FE5E_LVL_INFO, FE5E_CAT_COMBAT,
        "[5E THROW] 0x%08X threw %s (id=%u uses=%u) -> (%.2f,%.2f) | roll=%d affected=%d | end=%d",
        actor_u, info->short_name, (unsigned)info->item_id, (unsigned)info->uses,
        tx, tz, (int)heal_roll, affected, should_end ? 1 : 0
    );
    fe5e_initiative_check_aggro_after_action(ctx);
}

static bool open_pairup_cost_submenu(Context *ctx, uint32_t item_obj, int initial_index, bool instant);

static void on_cat_submenu_decide(Context *ctx, int item_index, void *user_data) {
    int cat = (int)(intptr_t)user_data;
    if (cat < 0 || cat >= FE5E_CAT_MENU_COUNT) return;
    if (item_index < 0 || item_index >= g_cat.cat_count[cat]) return;
    const Fe5eCatSubItem *ent = &g_cat.buckets[cat][item_index];

    if (ent->custom_kind == FE5E_CUSTOM_THROW_AIM) {
        /* Open Layer 1 cascading Throw item picker right beside Action -> Throw! */
        open_throw_item_submenu(ctx, get_mind_unit(ctx), 0, false);
        return;
    }

    if (ent->custom_kind != FE5E_CUSTOM_NONE) {
        /* Custom BG3 Action (Help / Dash / Disengage) -> immediate dispatch, no B-return submenu */
        g_cat_return.active   = false;
        g_pending_custom_mind = ent->custom_kind;
        uint32_t wait_it = (g_cat.wait_item >= 0x00100000u) ? g_cat.wait_item : g_cat.cat_objs[0];
        call_guest_ret(ctx, 0x001DBE10u, f_001DBE10, wait_it, 0u, 0u);
        return;
    }

    if (ent->real_item >= 0x00100000u) {
        /* Remember chosen category + command so pressing B in Target/Weapon/Staff/Pair-Up
         * Select drops the player right back into this category submenu on this exact item.
         * Full-screen inventory/trade/convoy commands (Item, Trade, Convoy) and immediate
         * Switch always return cleanly to the top-level Main Menu when exited/completed. */
        bool return_to_sub = (ent->vtable != FE_VTABLE_CMD_UNIT_CHG &&
                              ent->vtable != FE_VTABLE_CMD_ITEM &&
                              ent->vtable != FE_VTABLE_CMD_TRADE &&
                              ent->vtable != FE_VTABLE_CMD_TRANSPORTER);
        if (return_to_sub) {
            uint32_t mind = get_mind_ptr(ctx);
            g_cat_return.active             = true;
            g_cat_return.source_menu        = g_cat.menu_proc;
            g_cat_return.unit_ptr           = get_mind_unit(ctx);
            g_cat_return.cat_idx            = cat;
            g_cat_return.item_vtable        = ent->vtable;
            g_cat_return.custom_kind        = ent->custom_kind;
            g_cat_return.sub_layer1_idx     = -1;
            g_cat_return.pre_committed_mask = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;
        } else {
            g_cat_return.active = false;
        }
        /* Ensure native item sees parent menu & cleared disabled flag before invoking its Decide(item) */
        wr32(ctx, ent->real_item + 0x0Cu, g_cat.menu_proc);
        wr32(ctx, ent->real_item + 0x30u, rd32(ctx, ent->real_item + 0x30u) & ~2u);
        call_vtable_fn(ctx, ent->real_item, 0x30u);
    }
}

static bool open_cat_submenu(Context *ctx, int cat_idx, int initial_index, bool instant) {
    if (!g_cat.active || cat_idx < 0 || cat_idx >= FE5E_CAT_MENU_COUNT) return false;
    if (!g_cat.cat_enabled[cat_idx] || g_cat.cat_count[cat_idx] <= 0) return false;

    Fe5eSubMenuSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.parent_item_obj      = g_cat.cat_objs[cat_idx];
    spec.parent_menu_fallback = g_cat.menu_proc;
    spec.item_count           = g_cat.cat_count[cat_idx];
    spec.initial_index        = initial_index;
    spec.instant              = instant;
    for (int i = 0; i < spec.item_count; ++i) {
        const Fe5eCatSubItem *ent = &g_cat.buckets[cat_idx][i];
        spec.items[i].label_utf16_ptr = ent->name_u16;
        spec.items[i].help_utf16_ptr  = ent->help_u16;
        spec.items[i].label           = "Command";
        spec.items[i].help            = "";
        spec.items[i].enabled         = ent->enabled;
    }
    spec.on_decide         = on_cat_submenu_decide;
    spec.user_data         = (void *)(intptr_t)cat_idx;
    spec.decide_close_mask = 0x0110u; /* Close submenu + parent MapUnitCommand cleanly */
    g_cat.open_cat         = cat_idx;
    return fe5e_submenu_open(ctx, &spec);
}

bool fe5e_actions_is_pending_menu_restore(uint32_t menu_proc) {
    if (!g_cat_return.active || !g_cat.active || menu_proc < 0x00100000u) return false;
    if (menu_proc != g_cat.menu_proc) return false;
    if (g_cat_return.source_menu >= 0x00100000u && menu_proc == g_cat_return.source_menu) return false;
    return true;
}

void fe5e_actions_on_menu_tick(Context *ctx, uint32_t menu_proc) {
    /* Top-level MapUnitCommand instant restore -> re-open Layer-0 (and Layer-1) submenu synchronously!
     * NEVER fire onto the dying source_menu that armed this return (e.g. during 2-layer close)! */
    if (!ctx || !g_cat_return.active || !g_cat.active || menu_proc != g_cat.menu_proc) return;
    if (g_cat_return.source_menu >= 0x00100000u && menu_proc == g_cat_return.source_menu) return;
    /* Wait until Awakening has computed MapUnitCommand's layout width (+0x60) & item positions */
    if (rd32(ctx, menu_proc + 0x60u) <= 16u) return;

    int      cat      = g_cat_return.cat_idx;
    uint32_t want_u   = g_cat_return.unit_ptr;
    uint32_t want_vt  = g_cat_return.item_vtable;
    Fe5eCustomAction want_ck = g_cat_return.custom_kind;
    int      want_l1  = g_cat_return.sub_layer1_idx;
    uint8_t  pre_mask = g_cat_return.pre_committed_mask;
    g_cat_return.active = false;

    if (get_mind_unit(ctx) != want_u) return;
    uint32_t mind = get_mind_ptr(ctx);
    uint8_t cur_mask = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;
    if (cur_mask != pre_mask) return; /* A free sub-action was committed -> stay on Main Menu */
    if (cat < 0 || cat >= FE5E_CAT_MENU_COUNT) return;
    if (!g_cat.cat_enabled[cat] || g_cat.cat_count[cat] <= 0) return;

    int want_idx = -1;
    for (int i = 0; i < g_cat.cat_count[cat]; ++i) {
        if (g_cat.buckets[cat][i].vtable == want_vt &&
            g_cat.buckets[cat][i].custom_kind == want_ck &&
            g_cat.buckets[cat][i].enabled) {
            want_idx = i;
            break;
        }
    }
    if (want_idx < 0) return; /* Previously chosen item no longer enabled -> stay on Main Menu */
    /* Snap top-level MapUnitCommand & returning submenu(s) straight into settled state on frame 0!
     * Because fe5e_submenu_open(instant=true) now runs CalcWidth/CalcHeight/CalcItemPositions
     * synchronously, Layer 0 AND Layer 1 both open & settle on this exact same frame BEFORE
     * Awakening draws a single pixel -> zero blank-box frames and zero menu waterfall! */
    wr32(ctx, menu_proc + 0xA8u, 0x3F800000u); /* 1.0f */
    fe5e_log_cat(
        FE5E_LVL_INFO, FE5E_CAT_COMBAT,
        "[5E MENU] B-cancel restore cat=%d idx=%d l1=%d (menu=0x%08X)",
        cat, want_idx, want_l1, menu_proc
    );
    if (open_cat_submenu(ctx, cat, want_idx, true) && want_l1 >= 0) {
        fe5e_submenu_set_top_clicked_item(want_idx);
        uint32_t l1_item = g_cat.buckets[cat][want_idx].real_item;
        if (want_vt == FE_VTABLE_CMD_UNITED && l1_item >= 0x00100000u) {
            open_pairup_cost_submenu(ctx, l1_item, want_l1, true);
        } else if (want_ck == FE5E_CUSTOM_THROW_AIM) {
            open_throw_item_submenu(ctx, want_u, want_l1, true);
        }
    }
}

static void cat_bucket_add(
    int cat, uint32_t real_item, uint32_t vtable,
    uint32_t name_u16, uint32_t help_u16, bool enabled, Fe5eCustomAction custom_kind
) {
    if (cat < 0 || cat >= FE5E_CAT_MENU_COUNT) return;
    int idx = g_cat.cat_count[cat];
    if (idx >= FE5E_SUBMENU_MAX_ITEMS) return;
    Fe5eCatSubItem *dst = &g_cat.buckets[cat][idx];
    dst->real_item   = real_item;
    dst->vtable      = vtable;
    dst->name_u16    = name_u16;
    dst->help_u16    = help_u16;
    dst->enabled     = enabled;
    dst->custom_kind = custom_kind;
    g_cat.cat_count[cat] = idx + 1;
}

void f_001DBC34(Context *ctx) { /* mapUnitCommand::Cheer::CheckUsability (Rally + BG3 Categories + Submenu) */
    bool is_entry = (ctx->r[15] == 0x001DBC34u);
    if (is_entry) {
        uint32_t obj = ctx->r[0];
        int cat_idx = find_top_cat_index(obj);
        if (cat_idx >= 0) {
            uint32_t ret = g_cat.cat_enabled[cat_idx] ? 1u : 2u; /* 1=Enabled, 2=Grayed out */
            if (ret == 1u && g_cat_return.active &&
                g_cat_return.cat_idx == cat_idx &&
                g_cat_return.unit_ptr == get_mind_unit(ctx)) {
                ret = 0x11u; /* Place MapUnitCommand cursor directly on the returning category! */
            }
            ctx->r[0]  = ret;
            ctx->r[15] = ctx->r[14];
            return;
        }
        if (obj != 0u && (obj == g_dash_cmd_obj || obj == g_disengage_cmd_obj || obj == g_help_cmd_obj)) {
            const Fe5eDebugConfig *cfg = fe5e_debug_get();
            if (!cfg || !cfg->enable_5e_actions) {
                ctx->r[0]  = 4u; /* Hidden when actions disabled */
                ctx->r[15] = ctx->r[14];
                return;
            }
            uint32_t u = get_mind_unit(ctx);
            if (obj == g_help_cmd_obj) {
                if (!cfg->enable_5e_death_saves || find_nearest_downed_ally(ctx, u) == 0u) {
                    ctx->r[0]  = 4u; /* Hidden when no Downed ally in 2.0u reach */
                    ctx->r[15] = ctx->r[14];
                    return;
                }
            }
            const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
            bool can = true;
            if (st) {
                uint8_t eff_act = fe5e_actions_effective_actions_left(st);
                if (obj == g_dash_cmd_obj)      can = (eff_act > 0u && st->dashed == 0u && st->dash_pending == 0u);
                if (obj == g_disengage_cmd_obj) can = (eff_act > 0u && st->disengaged == 0u);
                if (obj == g_help_cmd_obj)      can = (eff_act > 0u);
            }
            ctx->r[0]  = can ? 1u : 2u; /* 1=Enabled, 2=Grayed out */
            ctx->r[15] = ctx->r[14];
            return;
        }
        uint32_t sub_ret = 0u;
        if (fe5e_submenu_handle_usability(ctx, obj, &sub_ret)) {
            ctx->r[0]  = sub_ret;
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
        int cat_idx = find_top_cat_index(obj);
        if (cat_idx >= 0 && ensure_custom_cmd_pool(ctx)) {
            ctx->r[0]  = g_str_cat_name[cat_idx];
            ctx->r[15] = ctx->r[14];
            return;
        }
        uint32_t sub_ptr = 0u;
        if (fe5e_submenu_handle_get_name(ctx, obj, &sub_ptr)) {
            ctx->r[0]  = sub_ptr;
            ctx->r[15] = ctx->r[14];
            return;
        }
        if (obj != 0u && ensure_custom_cmd_pool(ctx)) {
            if (obj == g_dash_cmd_obj) {
                ctx->r[0]  = g_str_dash_name;
                ctx->r[15] = ctx->r[14];
                return;
            }
            if (obj == g_disengage_cmd_obj) {
                ctx->r[0]  = g_str_diseng_name;
                ctx->r[15] = ctx->r[14];
                return;
            }
            if (obj == g_help_cmd_obj) {
                ctx->r[0]  = g_str_help_name;
                ctx->r[15] = ctx->r[14];
                return;
            }
        }
    }
    __orig_f_001DBCF0(ctx);
}

void f_001DBCD8(Context *ctx) { /* mapUnitCommand::Cheer::GetHelp */
    if (ctx->r[15] == 0x001DBCD8u) {
        uint32_t obj = ctx->r[0];
        int cat_idx = find_top_cat_index(obj);
        if (cat_idx >= 0 && ensure_custom_cmd_pool(ctx)) {
            if (g_cat.cat_enabled[cat_idx]) {
                ctx->r[0] = g_str_cat_help_ok[cat_idx];
            } else if (g_cat.cat_no_resource[cat_idx]) {
                ctx->r[0] = g_str_cat_help_nores[cat_idx];
            } else {
                ctx->r[0] = g_str_cat_help_empty[cat_idx];
            }
            ctx->r[15] = ctx->r[14];
            return;
        }
        uint32_t sub_ptr = 0u;
        if (fe5e_submenu_handle_get_help(ctx, obj, &sub_ptr)) {
            ctx->r[0]  = sub_ptr;
            ctx->r[15] = ctx->r[14];
            return;
        }
        if (obj != 0u && ensure_custom_cmd_pool(ctx)) {
            if (obj == g_dash_cmd_obj) {
                ctx->r[0]  = g_str_dash_help;
                ctx->r[15] = ctx->r[14];
                return;
            }
            if (obj == g_disengage_cmd_obj) {
                ctx->r[0]  = g_str_diseng_help;
                ctx->r[15] = ctx->r[14];
                return;
            }
            if (obj == g_help_cmd_obj) {
                ctx->r[0]  = g_str_help_help;
                ctx->r[15] = ctx->r[14];
                return;
            }
        }
    }
    __orig_f_001DBCD8(ctx);
}

void f_001DBC68(Context *ctx) { /* mapUnitCommand::Cheer::Decide */
    if (ctx->r[15] == 0x001DBC68u) {
        uint32_t obj = ctx->r[0];
        uint32_t sub_ret = 0u;
        if (fe5e_submenu_handle_decide(ctx, obj, &sub_ret)) {
            ctx->r[0]  = sub_ret;
            ctx->r[15] = ctx->r[14];
            return;
        }
        int cat_idx = find_top_cat_index(obj);
        if (cat_idx >= 0) {
            bool disabled = (rd32(ctx, obj + 0x30u) & 2u) != 0u;
            if (disabled || !g_cat.cat_enabled[cat_idx] || g_cat.cat_count[cat_idx] <= 0) {
                ctx->r[0]  = 0x400u; /* Native disabled buzz */
                ctx->r[15] = ctx->r[14];
                return;
            }
            if (open_cat_submenu(ctx, cat_idx, -1, false)) {
                ctx->r[0]  = 0x0100u; /* Confirm SFX + keep parent dimmed/paused behind submenu */
                ctx->r[15] = ctx->r[14];
                return;
            }
            ctx->r[0]  = 0x400u;
            ctx->r[15] = ctx->r[14];
            return;
        }
        if (obj != 0u && (obj == g_dash_cmd_obj || obj == g_disengage_cmd_obj || obj == g_help_cmd_obj)) {
            bool disabled = (rd32(ctx, obj + 0x30u) & 2u) != 0u;
            if (disabled) {
                ctx->r[0]  = 0x400u; /* Native disabled buzz */
                ctx->r[15] = ctx->r[14];
                return;
            }
            /* Route cleanly through Fixed::Decide (Wait -> MapSeqMind) with custom Dash/Disengage/Help tag! */
            g_pending_custom_mind = (obj == g_dash_cmd_obj)      ? FE5E_CUSTOM_DASH
                                  : (obj == g_disengage_cmd_obj) ? FE5E_CUSTOM_DISENGAGE
                                                                 : FE5E_CUSTOM_HELP;
            ctx->r[15] = 0x001DBE10u;
            f_001DBE10(ctx);
            return;
        }
    }
    __orig_f_001DBC68(ctx);
}

/* ============================================================================
 * Hook 16: f_0030071C — Menu::InitItems(menu_proc, item_ptr_array)
 * Groups Awakening's Unit Command Menu (vtable 0x0049FE60) into a clean BG3
 * 4-option top-level menu:
 *   - Action (Attack, Staff, Help, Dance, Pair Up, Dash, Disengage)
 *   - Bonus  (Item [if consumable], Physic, Rally, Door, Chest, Visit, [Separate])
 *   - Free   (Talk, Switch, Transfer, Trade, Convoy, Item [Equip/Discard])
 *   - [Separate] (if paired up and separate_is_bonus == 0)
 *   - Wait
 * Each category opens a cascading Fe5eSubMenu with smooth slide/fade choreography
 * and automatically grays out when no Action/Bonus remains or no commands apply!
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
            g_active_unit_cmd_menu = menu_proc;
            fe5e_submenu_on_parent_menu_init(ctx, menu_proc);

            memset(&g_cat, 0, sizeof(g_cat));
            g_cat.active    = true;
            g_cat.menu_proc = menu_proc;
            g_cat.open_cat  = -1;
            g_dash_cmd_obj      = 0u;
            g_disengage_cmd_obj = 0u;
            g_help_cmd_obj      = 0u;

            uint32_t u = get_mind_unit(ctx);
            const Fe5eUnitActionState *st = is_player_unit(ctx, u) ? fe5e_actions_find_const(&g_actions, u) : NULL;
            uint8_t eff_act  = st ? fe5e_actions_effective_actions_left(st) : 1u;
            uint8_t bns_left = st ? st->bonus_actions_left : 1u;

            uint32_t wait_item     = 0u;
            uint32_t sep_top_item  = 0u;

            /* Inspect every native MapUnitCommandItem* and classify into Action / Bonus / Free / Wait */
            for (uint32_t i = 0u; i < 48u; ++i) {
                uint32_t item = rd32(ctx, arr_ptr + i * 4u);
                if (item == 0u) break;
                uint32_t vt = rd32(ctx, item);
                wr32(ctx, item + 0x0Cu, menu_proc);

                if (vt == FE_VTABLE_CMD_FIXED) {
                    wait_item = item;
                    g_cat.wait_item = item;
                    continue;
                }

                uint32_t usab = call_vtable_fn(ctx, item, 0x00u);
                if (usab == 4u || usab == 0u) continue; /* Hidden / not applicable here */
                bool is_en = (usab == 1u || usab == 0x11u);
                uint32_t name_u16 = call_vtable_fn(ctx, item, 0x10u);
                uint32_t help_u16 = call_vtable_fn(ctx, item, 0x14u);

                if (vt == FE_VTABLE_CMD_UNITED_OFF) {
                    if (cfg->separate_is_bonus_action) {
                        cat_bucket_add(FE5E_CAT_MENU_BONUS, item, vt, name_u16, help_u16, is_en && bns_left > 0u, FE5E_CUSTOM_NONE);
                    } else {
                        sep_top_item = item;
                    }
                } else if (vt == FE_VTABLE_CMD_ROD) {
                    /* Split Staff into Action (non-Physic) and/or Bonus (Physic) using live MapTarget+0x60C mask */
                    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
                    uint32_t mt = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x1Cu) : 0u;
                    uint8_t mask = (mt >= 0x00100000u) ? rd8(ctx, mt + 0x60Cu) : 0u;
                    bool has_act_staff = false, has_bns_staff = false;
                    for (int slot = 0; slot < 5; ++slot) {
                        if ((mask & (uint8_t)(1u << slot)) == 0u) continue;
                        uint16_t iid = get_unit_slot_item_id(ctx, u, slot);
                        if (fe5e_actions_classify_staff(iid) == FE5E_COST_BONUS) has_bns_staff = true;
                        else has_act_staff = true;
                    }
                    if (!has_act_staff && !has_bns_staff) has_act_staff = true;
                    if (has_act_staff) {
                        cat_bucket_add(FE5E_CAT_MENU_ACTION, item, vt, name_u16, help_u16, eff_act > 0u, FE5E_CUSTOM_NONE);
                    }
                    if (has_bns_staff) {
                        cat_bucket_add(FE5E_CAT_MENU_BONUS, item, vt, name_u16, help_u16, bns_left > 0u, FE5E_CUSTOM_NONE);
                    }
                } else if (vt == FE_VTABLE_CMD_ITEM) {
                    /* Item: in Bonus if unit carries a consumable (Potions/Tonics/Seals), AND always in Free for Equip/Discard */
                    if (unit_has_consumable_item(ctx, u)) {
                        cat_bucket_add(FE5E_CAT_MENU_BONUS, item, vt, name_u16, g_str_bonus_item_help, bns_left > 0u, FE5E_CUSTOM_NONE);
                    }
                    cat_bucket_add(FE5E_CAT_MENU_FREE, item, vt, name_u16, g_str_free_item_help, is_en, FE5E_CUSTOM_NONE);
                } else if (vt == FE_VTABLE_CMD_ATTACK || vt == FE_VTABLE_CMD_DANCE ||
                           vt == FE_VTABLE_CMD_UNITED || vt == FE_VTABLE_CMD_BREAKDOWN) {
                    cat_bucket_add(FE5E_CAT_MENU_ACTION, item, vt, name_u16, help_u16, is_en && eff_act > 0u, FE5E_CUSTOM_NONE);
                } else if (vt == FE_VTABLE_CMD_CHEER || vt == FE_VTABLE_CMD_DOOR ||
                           vt == FE_VTABLE_CMD_TREASURE || vt == FE_VTABLE_CMD_VISIT) {
                    cat_bucket_add(FE5E_CAT_MENU_BONUS, item, vt, name_u16, help_u16, is_en && bns_left > 0u, FE5E_CUSTOM_NONE);
                } else if (vt == FE_VTABLE_CMD_TALK || vt == FE_VTABLE_CMD_UNIT_CHG ||
                           vt == FE_VTABLE_CMD_UNIT_TRADE || vt == FE_VTABLE_CMD_TRADE ||
                           vt == FE_VTABLE_CMD_TRANSPORTER) {
                    cat_bucket_add(FE5E_CAT_MENU_FREE, item, vt, name_u16, help_u16, is_en, FE5E_CUSTOM_NONE);
                } else {
                    /* Unknown story/event command -> safe fallback in Action so nothing can ever vanish */
                    cat_bucket_add(FE5E_CAT_MENU_ACTION, item, vt, name_u16, help_u16, is_en, FE5E_CUSTOM_NONE);
                }
            }

            /* Append BG3 Main Actions (Help if Downed ally nearby, Throw if carrying Potion/Tonic, Dash, Disengage) */
            if (cfg->enable_5e_death_saves && find_nearest_downed_ally(ctx, u) != 0u) {
                cat_bucket_add(FE5E_CAT_MENU_ACTION, 0u, 0u, g_str_help_name, g_str_help_help, eff_act > 0u, FE5E_CUSTOM_HELP);
            }
            if (unit_has_throwable_item(ctx, u)) {
                cat_bucket_add(FE5E_CAT_MENU_ACTION, 0u, 0u, g_str_throw_name, g_str_throw_help, eff_act > 0u, FE5E_CUSTOM_THROW_AIM);
            }
            bool can_dash = (eff_act > 0u && (!st || (st->dashed == 0u && st->dash_pending == 0u)));
            bool can_dis  = (eff_act > 0u && (!st || st->disengaged == 0u));
            cat_bucket_add(FE5E_CAT_MENU_ACTION, 0u, 0u, g_str_dash_name,   g_str_dash_help,   can_dash, FE5E_CUSTOM_DASH);
            cat_bucket_add(FE5E_CAT_MENU_ACTION, 0u, 0u, g_str_diseng_name, g_str_diseng_help, can_dis,  FE5E_CUSTOM_DISENGAGE);

            /* Compute enabled / grayed-out state for each top-level category */
            for (int c = 0; c < FE5E_CAT_MENU_COUNT; ++c) {
                bool any_en = false;
                for (int j = 0; j < g_cat.cat_count[c]; ++j) {
                    if (g_cat.buckets[c][j].enabled) { any_en = true; break; }
                }
                if (c == FE5E_CAT_MENU_ACTION) {
                    g_cat.cat_no_resource[c] = (eff_act == 0u);
                    g_cat.cat_enabled[c]     = (eff_act > 0u) && any_en;
                } else if (c == FE5E_CAT_MENU_BONUS) {
                    g_cat.cat_no_resource[c] = (bns_left == 0u);
                    g_cat.cat_enabled[c]     = (bns_left > 0u) && any_en;
                } else {
                    g_cat.cat_no_resource[c] = false;
                    g_cat.cat_enabled[c]     = any_en;
                }
            }

            /* Validate g_cat_return BEFORE __orig_f_0030071C calls CheckUsability so committed
             * free sub-actions or newly-disabled commands leave the Main Menu cursor at the top. */
            if (g_cat_return.active) {
                uint32_t mind = get_mind_ptr(ctx);
                uint8_t cur_mask = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;
                bool still_valid = (g_cat_return.unit_ptr == u &&
                                    cur_mask == g_cat_return.pre_committed_mask &&
                                    g_cat_return.cat_idx >= 0 &&
                                    g_cat_return.cat_idx < FE5E_CAT_MENU_COUNT &&
                                    g_cat.cat_enabled[g_cat_return.cat_idx]);
                if (still_valid) {
                    bool found = false;
                    int rc = g_cat_return.cat_idx;
                    for (int j = 0; j < g_cat.cat_count[rc]; ++j) {
                        if (g_cat.buckets[rc][j].vtable == g_cat_return.item_vtable &&
                            g_cat.buckets[rc][j].custom_kind == g_cat_return.custom_kind &&
                            g_cat.buckets[rc][j].enabled) {
                            found = true;
                            break;
                        }
                    }
                    still_valid = found;
                }
                if (!still_valid) {
                    g_cat_return.active = false;
                }
            }

            /* Allocate 3 genuine 0x38-byte Cheer-vtable top-level category items (Action, Bonus, Free) */
            bool alloc_ok = true;
            for (int c = 0; c < FE5E_CAT_MENU_COUNT; ++c) {
                uint32_t obj = call_guest_ret(ctx, 0x0031521Cu, f_0031521C, 0x38u, 0u, 0u);
                if (obj < 0x00100000u) { alloc_ok = false; break; }
                obj = call_guest_ret(ctx, 0x002DD354u, f_002DD354, obj, 0u, 0u);
                wr32(ctx, obj, FE_VTABLE_CMD_CHEER);
                g_cat.cat_objs[c] = obj;
            }

            if (alloc_ok && wait_item >= 0x00100000u) {
                uint32_t out_n = 0u;
                wr32(ctx, g_cmd_scratch_buf + out_n * 4u, g_cat.cat_objs[FE5E_CAT_MENU_ACTION]); out_n++;
                wr32(ctx, g_cmd_scratch_buf + out_n * 4u, g_cat.cat_objs[FE5E_CAT_MENU_BONUS]);  out_n++;
                wr32(ctx, g_cmd_scratch_buf + out_n * 4u, g_cat.cat_objs[FE5E_CAT_MENU_FREE]);   out_n++;
                if (sep_top_item >= 0x00100000u) {
                    wr32(ctx, g_cmd_scratch_buf + out_n * 4u, sep_top_item); out_n++;
                }
                wr32(ctx, g_cmd_scratch_buf + out_n * 4u, wait_item); out_n++;
                wr32(ctx, g_cmd_scratch_buf + out_n * 4u, 0u);
                ctx->r[1] = g_cmd_scratch_buf;

                fe5e_log_cat(
                    FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                    "[5E MENU] Grouped Unit Command Menu: Action=%d(%s) Bonus=%d(%s) Free=%d(%s) Wait=1",
                    g_cat.cat_count[0], g_cat.cat_enabled[0] ? "ON" : "OFF",
                    g_cat.cat_count[1], g_cat.cat_enabled[1] ? "ON" : "OFF",
                    g_cat.cat_count[2], g_cat.cat_enabled[2] ? "ON" : "OFF"
                );
            } else {
                g_cat.active = false;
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

static void on_pairup_cost_submenu_decide(Context *ctx, int item_index, void *user_data) {
    (void)user_data;
    g_pairup_lead_cost = (item_index == 1)
                       ? FE5E_PAIRUP_COST_BONUS
                       : FE5E_PAIRUP_COST_HALF_MOV;
    /* Explicitly arm 2-layer B-cancel return so pressing B in Pair-Up Target Select drops
     * the player right back onto the chosen "-50% Move" / "Bonus Action" option! */
    uint32_t mind = get_mind_ptr(ctx);
    g_cat_return.active             = true;
    g_cat_return.source_menu        = g_cat.menu_proc;
    g_cat_return.unit_ptr           = get_mind_unit(ctx);
    g_cat_return.cat_idx            = FE5E_CAT_MENU_ACTION;
    g_cat_return.item_vtable        = FE_VTABLE_CMD_UNITED;
    g_cat_return.custom_kind        = FE5E_CUSTOM_NONE;
    g_cat_return.sub_layer1_idx     = (item_index == 1) ? 1 : 0;
    g_cat_return.pre_committed_mask = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;
    if (g_active_united_item >= 0x00100000u) {
        wr32(ctx, g_active_united_item + 0x0Cu, g_cat.menu_proc);
        wr32(ctx, g_active_united_item + 0x30u, rd32(ctx, g_active_united_item + 0x30u) & ~2u);
        call_guest_ret(ctx, 0x001DC39Cu, __orig_f_001DC39C, g_active_united_item, 0u, 0u);
    }
}

static bool open_pairup_cost_submenu(Context *ctx, uint32_t item_obj, int initial_index, bool instant) {
    if (!ctx || item_obj < 0x00100000u) return false;
    uint32_t actor = get_mind_unit(ctx);
    uint32_t mi    = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t mt    = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x1Cu) : 0u;
    if (!is_player_unit(ctx, actor) || mt < 0x00100000u) return false;

    /* Populate Pair-Up targets now to inspect which Lead cost options are available */
    call_guest_ret(ctx, 0x002DD6A0u, f_002DD6A0, mt, 0u, 0u);
    wr32(ctx, mt + 0x00u, actor);
    if (act_writable(ctx, mt + 0x06u, 1u)) mem_write8(ctx, mt + 0x06u, (uint8_t)FE5E_MIND_PAIR_UP);
    call_guest_ret(ctx, 0x002DD5D4u, f_002DD5D4, mt, 0u, 0u);

    int32_t cnt = (int32_t)rd32(ctx, mt + 0x608u);
    bool any_not_done = false;
    bool any_can_mov  = false;
    bool any_can_bns  = false;
    if (cnt > 0 && cnt <= 64) {
        for (int32_t ti = 0; ti < cnt; ++ti) {
            uint32_t tu = rd32(ctx, mt + 0x08u + (uint32_t)ti * 12u);
            if (tu < 0x00100000u) continue;
            bool done = fe5e_initiative_is_unit_done_this_round(ctx, tu);
            if (!done) {
                any_not_done = true;
                int8_t pmov = estimate_paired_lead_mov(ctx, tu, actor);
                bool waiting_init = ((rd32(ctx, tu + 0x94u) & 0x01u) != 0u);
                const Fe5eUnitActionState *tst = waiting_init ? NULL : fe5e_actions_find_const(&g_actions, tu);
                if (fe5e_actions_lead_can_pay_pairup(tst, pmov, FE5E_PAIRUP_COST_HALF_MOV, false)) {
                    any_can_mov = true;
                }
                if (fe5e_actions_lead_can_pay_pairup(tst, pmov, FE5E_PAIRUP_COST_BONUS, false)) {
                    any_can_bns = true;
                }
            }
        }
    }

    if (!any_not_done) return false;

    g_active_united_item = item_obj;
    wr32(ctx, item_obj + 0x0Cu, g_cat.menu_proc);
    wr32(ctx, item_obj + 0x30u, rd32(ctx, item_obj + 0x30u) & ~2u);

    Fe5eSubMenuSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.parent_item_obj      = item_obj;
    spec.parent_menu_fallback = g_active_unit_cmd_menu;
    spec.item_count           = 2;
    spec.initial_index        = (initial_index == 1 && any_can_bns) ? 1 : 0;
    spec.instant              = instant;
    spec.items[0].label       = "-50% Move";
    spec.items[0].help        = "Pair Up: Lead pays half max movement (keeps Bonus & Main Action).";
    spec.items[0].enabled     = any_can_mov || !any_can_bns;
    spec.items[1].label       = "Bonus Action";
    spec.items[1].help        = "Pair Up: Lead pays Bonus Action (keeps full movement & Main Action).";
    spec.items[1].enabled     = any_can_bns;
    spec.on_decide            = on_pairup_cost_submenu_decide;
    spec.decide_close_mask    = 0x0110u;

    return fe5e_submenu_open(ctx, &spec);
}

void f_001DC39C(Context *ctx) { /* mapUnitCommand::United::Decide -> reusable Fe5eSubMenu Lead Cost menu */
    if (ctx->r[15] == 0x001DC39Cu) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t item_obj = ctx->r[0];
        bool disabled = (item_obj >= 0x00100000u) && ((rd32(ctx, item_obj + 0x30u) & 2u) != 0u);
        if (cfg && cfg->enable_5e_actions && !disabled && item_obj >= 0x00100000u) {
            if (open_pairup_cost_submenu(ctx, item_obj, 0, false)) {
                ctx->r[0]  = 0x0100u; /* Confirm SFX + keep parent paused behind submenu */
                ctx->r[15] = ctx->r[14];
                return;
            }
            /* All adjacent allies already ended their turns -> skip cost submenu cleanly */
            g_pairup_lead_cost = FE5E_PAIRUP_COST_HALF_MOV;
        }
    }
    __orig_f_001DC39C(ctx);
}

void f_001DB6D0(Context *ctx) { /* mapUnitCommand::UnitedChange::CheckUsability -> locked on Pair-Up turn, requires ACT+BNS */
    bool is_entry = (ctx->r[15] == 0x001DB6D0u);
    __orig_f_001DB6D0(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_actions && (ctx->r[0] == 1u || ctx->r[0] == 0x11u)) {
            uint32_t u = get_mind_unit(ctx);
            if (is_player_unit(ctx, u)) {
                const Fe5eUnitActionState *st = fe5e_actions_find_const(&g_actions, u);
                if (!fe5e_actions_can_switch(st)) {
                    ctx->r[0] = 2u; /* Grayed out: paired this turn, no ACT, or no BNS left */
                }
            }
        }
    }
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
                            Fe5eUnitActionState *existing_mut = fe5e_actions_find(&g_actions, old_lead);
                            if (existing_mut) {
                                /* Refresh live paired Mov while old_lead is still in front! */
                                existing_mut->max_mov = get_unit_full_mov(ctx, old_lead);
                            }
                            if (!g_switch_undo.active) {
                                g_switch_undo.active    = true;
                                g_switch_undo.orig_lead = old_lead;
                                if (existing_mut) {
                                    g_switch_undo.had_state = true;
                                    g_switch_undo.state     = *existing_mut;
                                } else {
                                    g_switch_undo.had_state = false;
                                }
                            }
                            g_switch_undo.cur_lead = new_lead;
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
        uint32_t obj = ctx->r[0];
        uint32_t sub_ret = 0u;
        if (fe5e_submenu_handle_cancel(ctx, obj, &sub_ret)) {
            g_cat_return.active = false;
            ctx->r[0]  = sub_ret;
            ctx->r[15] = ctx->r[14];
            return;
        }
        g_cat_return.active = false;
        fe5e_submenu_on_parent_menu_close(0u);
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_actions) {
            uint32_t mind = get_mind_ptr(ctx);
            uint8_t committed = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;
            if (committed != 0u) {
                g_switch_undo.active      = false;
                g_pending_custom_mind     = FE5E_CUSTOM_MENU_EXIT;
                g_pending_menu_exit_flags = committed;
                uint32_t ret = call_guest_ret(ctx, 0x001DB820u, __orig_f_001DB820, 0u, 0u, 0u);
                ctx->r[0]  = ret;
                ctx->r[15] = ctx->r[14];
                return;
            } else {
                /* B pressed on a Unit Command Menu item with no committed free sub-action:
                 * 1. Revert any uncommitted Switch back to orig_lead so spent movement/actions are preserved!
                 * 2. Refund any un-committed Dash preview!
                 * 3. If opened via [Y], signal TickMove to exit straight back to Idle! */
                fe5e_actions_revert_uncommitted_switch();
                uint32_t u = get_mind_unit(ctx);
                if (is_player_unit(ctx, u)) {
                    Fe5eUnitActionState *st = fe5e_actions_find(&g_actions, u);
                    if (st && st->dash_pending) {
                        fe5e_actions_cancel_dash_preview(st);
                        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                            "[5E ACT] 0x%08X Cancelled Unit Command Menu item -> refunded pending Dash preview!", u);
                    }
                }
                fe5e_free_move_on_cmd_menu_cancel();
            }
        }
    }
    __orig_f_001DB8AC(ctx);
}

void f_001DB820(Context *ctx) {
    if (ctx->r[15] == 0x001DB820u) {
        if (fe5e_submenu_is_deferred_breaking()) {
            __orig_f_001DB820(ctx);
            return;
        }
        g_cat_return.active = false;
        fe5e_submenu_on_parent_menu_close(ctx->r[0]);
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_actions) {
            uint32_t mind = get_mind_ptr(ctx);
            uint8_t committed = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;
            if (committed != 0u) {
                g_switch_undo.active      = false;
                g_pending_custom_mind     = FE5E_CUSTOM_MENU_EXIT;
                g_pending_menu_exit_flags = committed;
            } else {
                /* Cancelling out of Unit Command Menu (B): revert any uncommitted Switch back to
                 * orig_lead, refund any un-committed Dash preview, and signal TickMove to Idle! */
                fe5e_actions_revert_uncommitted_switch();
                uint32_t u = get_mind_unit(ctx);
                if (is_player_unit(ctx, u)) {
                    Fe5eUnitActionState *st = fe5e_actions_find(&g_actions, u);
                    if (st && st->dash_pending) {
                        fe5e_actions_cancel_dash_preview(st);
                        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                            "[5E ACT] 0x%08X Cancelled Unit Command Menu -> refunded pending Dash preview!", u);
                    }
                }
                fe5e_free_move_on_cmd_menu_cancel();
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
        /* 0. BG3 Live 3D Throw Aiming / Bottle Flight takeover */
        if (g_pending_throw_aim.ready) {
            g_pending_throw_aim.ready = false;
            g_pending_throw_aim.armed = false;
            fe5e_throw_ui_begin_aim(
                ctx,
                g_pending_throw_aim.actor_u,
                g_pending_throw_aim.inv_slot,
                &g_pending_throw_aim.info,
                g_pending_throw_aim.range_u
            );
        }
        int throw_res = fe5e_throw_ui_tick_idle(ctx, ctx->r[0]);
        if (throw_res == 1) {
            ctx->r[15] = ctx->r[14];
            return;
        }
        if (throw_res == 2) {
            /* Player pressed B to cancel Throw Aiming -> drop right back into Action -> Throw! */
            uint32_t u = g_pending_throw_aim.actor_u;
            if (is_player_unit(ctx, u)) {
                uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
                uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
                if (cursor >= 0x00100000u && act_writable(ctx, cursor, 0x40u)) {
                    float fx = (float)(int8_t)rd8(ctx, u + 0x90u) + 0.5f;
                    float fz = (float)(int8_t)rd8(ctx, u + 0x91u) + 0.5f;
                    fe5e_free_move_get_unit_world_pos(ctx, u, &fx, &fz);
                    uint32_t fxu, fzu;
                    memcpy(&fxu, &fx, 4); memcpy(&fzu, &fz, 4);
                    wr32(ctx, cursor + 0x14u, fxu); wr32(ctx, cursor + 0x18u, fzu);
                    wr32(ctx, cursor + 0x0Cu, fxu); wr32(ctx, cursor + 0x10u, fzu);
                    wr32(ctx, cursor + 0x04u, fxu); wr32(ctx, cursor + 0x08u, fzu);
                }
                uint32_t mind = get_mind_ptr(ctx);
                g_cat_return.active             = true;
                g_cat_return.source_menu        = 0u;
                g_cat_return.unit_ptr           = u;
                g_cat_return.cat_idx            = FE5E_CAT_MENU_ACTION;
                g_cat_return.item_vtable        = 0u;
                g_cat_return.custom_kind        = FE5E_CUSTOM_THROW_AIM;
                g_cat_return.sub_layer1_idx     = g_pending_throw_aim.menu_idx;
                g_cat_return.pre_committed_mask = (mind >= 0x00100000u) ? rd8(ctx, mind + 0x0Fu) : 0u;

                fe5e_free_move_request_y_menu(u);
                uint32_t sel = call_guest_ret(ctx, 0x00177C50u, f_00177C50, ctx->r[0], 0u, 0u);
                if (sel != 0u) {
                    g_idle_human_ptr = 0u;
                    ctx->r[15] = ctx->r[14];
                    return;
                }
                g_cat_return.active = false;
                fe5e_free_move_clear_y_menu_state();
            }
            ctx->r[15] = ctx->r[14];
            return;
        }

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

        /* Experimental BG3 mode: pressing [Y] while hovering a ready Player unit in Idle
         * immediately locks the cursor on that unit and opens its Unit Command Menu! */
        const Fe5eDebugConfig *cfg_y = fe5e_debug_get();
        if (cfg_y && cfg_y->enable_free_movement && cfg_y->enable_5e_actions &&
            cfg_y->bg3_direct_move && g_dash_reselect_unit == 0u) {
            uint32_t pad = rd32(ctx, FE_INPUT_PAD_PTR_ADDR);
            uint32_t trig = (pad >= 0x00100000u) ? rd32(ctx, pad + 0x10u) : 0u;
            if ((trig & 0x800u) != 0u) {
                uint32_t seq_state = rd32(ctx, FE_MAP_SEQ_STATE_ADDR);
                bool in_prep = (seq_state >= 0x00100000u && rd8(ctx, seq_state + 0x3Cu) == 3u);
                uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
                bool player_phase = (ms >= 0x00100000u && rd8(ctx, ms + 0x08u) == 0u);
                bool phase_ending = (ms >= 0x00100000u) &&
                                    (call_guest_ret(ctx, 0x00397F68u, f_00397F68, ms, 0u, 0u) != 0u);
                if (!in_prep && player_phase && !phase_ending) {
                    uint32_t hov_u = fe5e_free_move_get_hovered_unit();
                    if (hov_u < 0x00100000u) {
                        hov_u = fe5e_free_move_find_unit_at_cursor_now(ctx);
                    }
                    if (is_player_unit(ctx, hov_u) && !fe5e_downed_is_downed(hov_u)) {
                        uint8_t  hp    = rd8(ctx, hov_u + 0x8Fu);
                        uint32_t flags = rd32(ctx, hov_u + 0x94u);
                        bool alive_ready = (hp > 0u) && ((flags & (0xC0u | 0x20u | 0x04u | 0x01u)) == 0u);
                        if (alive_ready) {
                            /* Consume Y trigger so nothing else reacts on this frame */
                            if (act_writable(ctx, pad + 0x10u, 4u)) {
                                wr32(ctx, pad + 0x10u, trig & ~0x800u);
                            }
                            uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
                            uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
                            if (cursor >= 0x00100000u && act_writable(ctx, cursor, 0x40u)) {
                                int8_t ux = (int8_t)rd8(ctx, hov_u + 0x90u);
                                int8_t uy = (int8_t)rd8(ctx, hov_u + 0x91u);
                                float fx = (float)ux + 0.5f, fy = (float)uy + 0.5f;
                                fe5e_free_move_get_unit_world_pos(ctx, hov_u, &fx, &fy);
                                uint32_t fxu, fyu;
                                memcpy(&fxu, &fx, 4); memcpy(&fyu, &fy, 4);
                                wr32(ctx, cursor + 0x14u, fxu); wr32(ctx, cursor + 0x18u, fyu);
                                wr32(ctx, cursor + 0x0Cu, fxu); wr32(ctx, cursor + 0x10u, fyu);
                                wr32(ctx, cursor + 0x04u, fxu); wr32(ctx, cursor + 0x08u, fyu);
                            }
                            fe5e_free_move_request_y_menu(hov_u);
                            uint32_t sel = call_guest_ret(ctx, 0x00177C50u, f_00177C50, ctx->r[0], 0u, 0u);
                            if (sel != 0u) {
                                g_idle_human_ptr = 0u;
                                ctx->r[15] = ctx->r[14];
                                return;
                            }
                            fe5e_free_move_clear_y_menu_state();
                        }
                    }
                }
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
                    if (occ == target_u || cfg->enable_free_movement) {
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
