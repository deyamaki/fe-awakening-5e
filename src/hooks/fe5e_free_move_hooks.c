#include "recomp.h"
#include "fe5e_ai_free_move.h"
#include "fe5e_camera.h"
#include "fe5e_debug.h"
#include "fe5e_downed.h"
#include "fe5e_free_move.h"
#include "fe5e_hooks.h"
#include "fe5e_log.h"
#include "fe5e_reactions.h"
#include "fe5e_rules.h"
#include "fe5e_throw.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ============================================================================
 * Fire Emblem: Awakening 5e — Pillar 3: Free Movement Hooks, Gridless Cursor & 3D Overlays
 *
 * Hooks:
 *   - f_002DC7F4 (MapCursor::Tick)             : True gridless smooth camera-relative analog/D-Pad cursor
 *   - f_00177C50 (MapSeqHuman::SelectUnitAtCursor) : Continuous Euclidean proximity unit selection
 *   - f_003F2A3C (MapCursor::JumpToTile)       : Continuous world-pos targeting for L-button & menu jumps
 *   - f_00177850 (MapSeqHuman::TickMove)       : Steerable analog ghost + live terrain/camera
 *   - f_003F4914 (MapArrow::Draw)              : 3D max-range ring, glowing FE curved ribbon,
 *                                                circular foot ring & native translucent ghost sprite
 *   - f_003F1808 (MapCursor::DrawBrackets)     : Hide blue square tile brackets in Free Movement mode
 *   - f_003F2AC4 (MapCursor::DrawGlove)        : Hide floating white glove in Free Movement mode
 *   - f_0038F680 (ProcMoveCommon::Tick)        : Walk real MapActor smoothly along curved ghost trail
 *   - f_002F729C (MapActor::SyncPosFromUnit)   : Preserve authoritative continuous (wx, wy, wz)
 *   - f_002CB3F0 (MapActor::CalcWorldPos)      : Authoritative continuous world pos for ALL callers
 *   - f_002CBC3C (MapBattle::GlideActorToPos)  : Keep Overworld Dual/Pair-Up battle staging centered on continuous g_fpos
 *   - f_003F7738 (MapGrid::Draw)               : Hide outer map-border grid lines (paired with GameConfig+0x0C=0)
 * ============================================================================ */

#define FE_MAP_INFO_PTR_ADDR     0x004D1120u /* MapInfo* (+0x04=MapMove*, +0x0C=MapMind*, +0x14=Camera*, +0x18=Cursor*, +0x20=MapRender*, +0x52=UnitGrid, +0x854=TerrainGrid, +0x185C=HeightGrid) */
#define FE_UNIT_POOL_PTR_ADDR    0x004D1104u /* UnitPool* (faction 0/1/2 linked lists, stride 0x0C) */
#define FE_MAP_STATUS_PTR_ADDR   0x004D1850u /* MapStatus* */
#define FE_INPUT_PAD_PTR_ADDR    0x004BDD74u /* InputPad* (+0x00=lx, +0x04=ly, +0x08=held, +0x10=just_pressed) */
#define FE_TERRAIN_DATA_PTR_ADDR 0x004D0C00u /* TerrainData* (stride 0x1C) */
#define FE_TERRAIN_COST_BASE0    0x004D0C08u /* Terrain cost base ptr pair (+0x00=base0, +0x04=table) */
#define FE_FRAME_COUNTER_ADDR    0x004BDF08u /* Global frame counter for sprite & ribbon shimmer */
#define FE_TOP2D_TARGET_GLOBAL   0x004D5658u /* *(g)+0x1C = white 1x1 texture */
#define FE_MAP_VIS_CFG_GLOBAL    0x004D5670u /* *(g)+0x12 = hide Layer 5 map unit sprites (NEVER set!) */
#define FE_SPRITE_MGR_GLOBAL     0x004D56ACu /* Sprite draw manager passed to f_0026C32C */
#define FE_GAME_CONFIG_PTR_ADDR  0x004D5E0Cu /* GameConfig* (+0x0C = native 3D floor grid shader opacity byte!) */
#define FE_MAP_SEQ_STATE_ADDR    0x004D5E2Cu /* MapSeq state ptr (+0x3C == 3 during Battle Prep formation mode) */

/* Original recompiled functions hooked via hooks.json */
extern void __orig_f_00177850(Context *ctx); /* MapSeqHuman::TickMove */
extern void __orig_f_003F4914(Context *ctx); /* MapArrow::Draw */
extern void __orig_f_003F1808(Context *ctx); /* MapCursor::DrawBrackets */
extern void __orig_f_003F2AC4(Context *ctx); /* MapCursor::DrawGlove */
extern void __orig_f_0038F680(Context *ctx); /* ProcMoveCommon::Tick */
extern void __orig_f_002F729C(Context *ctx); /* MapActor::SyncPosFromUnit */
extern void __orig_f_002CB3F0(Context *ctx); /* MapActor::CalcWorldPos */
extern void __orig_f_002CBC3C(Context *ctx); /* MapBattle::GlideActorToPos */
extern void __orig_f_003F7738(Context *ctx); /* MapGrid::Draw */
extern void __orig_f_002DC7F4(Context *ctx); /* MapCursor::Tick */
extern void __orig_f_00177C50(Context *ctx); /* MapSeqHuman::SelectUnitAtCursor */
extern void __orig_f_0017697C(Context *ctx); /* MapSeqHuman::ToggleEnemyDangerRange */
extern void __orig_f_002DD704(Context *ctx); /* MapSeqHuman::FindNextCycleUnit */
extern void __orig_f_003F2A3C(Context *ctx); /* MapCursor::JumpToTile */
extern void __orig_f_002DACB8(Context *ctx); /* MapMove::CheckAmbushCollision */
extern void __orig_f_002DD5D4(Context *ctx); /* MapTarget::Build */
extern void __orig_f_001FF178(Context *ctx); /* MapSeqTargetSelect::Tick */
extern void __orig_f_0021E404(Context *ctx); /* MapSeqAI::BuildMovePath */
extern void __orig_f_001608E0(Context *ctx); /* MapSeqMind::MoveActor */
extern void __orig_f_001784C4(Context *ctx); /* MapSeqHuman::OnConfirmPrep */
extern void __orig_f_002C44A8(Context *ctx); /* MapSortie::ApplySelection */
extern void __orig_f_0027244C(Context *ctx); /* Map::FindAdjacentSupportPartner */
extern void __orig_f_002AECCC(Context *ctx); /* BattleAura::EvalNearbyUnit */

/* Native Awakening functions invoked cleanly via guest call wrapper */
extern void f_004149EC(Context *ctx); /* Unit::GetSupportPartnerScore(unit, ally) -> score */
extern void f_002CD7A4(Context *ctx); /* Contains L_002C785C: Unit::BuildMapSpriteHandle(out, unit) */
extern void f_002EBEC8(Context *ctx); /* MapMind::GetUnit(mind) -> Unit* */
extern void f_002EB2E8(Context *ctx); /* MapMind::GetTargetUnit(mind) -> Unit* */
extern void f_002EB280(Context *ctx); /* MapGrid::GetUnitAt(grid, x, y) -> Unit* */
extern void f_002EB53C(Context *ctx); /* MapGrid::AddUnit(grid, unit, mode, x, y) */
extern void f_002F712C(Context *ctx); /* MapGrid::Rebuild(grid) */
extern void f_002F6ED4(Context *ctx); /* MapDanger::Rebuild(danger) */
extern void f_002F729C(Context *ctx); /* MapActor::SyncPosFromUnit(actor, flag) */
extern void f_002FB01C(Context *ctx); /* SoundMgr::GetInstance() -> mgr* */
extern void f_002DBDF4(Context *ctx); /* MapPrepOverlay::Rebuild(prep_ov) */
extern void f_002DBDD0(Context *ctx); /* MapStatus::ShouldAutoCancel(map_status) */
extern void f_002DC7B0(Context *ctx); /* MapRenderOverlay::SetVisible(overlay, vis, mode) */
extern void f_002DC4F4(Context *ctx); /* MapSeqHuman::CheckExtraButtons(human) */
extern void f_00177ED4(Context *ctx); /* MapSeqHuman::OnConfirmTile(human) */
extern void f_002EB31C(Context *ctx); /* MapHUD::ShowUnitCard(unit, flags) */
extern void f_002EBE54(Context *ctx); /* MapActor::SetIdle(actor, sync_partner) */
extern void f_002DC6B4(Context *ctx); /* MapActor::SetHoverMarch(actor, sync_partner) */
extern void f_002CD408(Context *ctx); /* Unit::GetMov(unit, flags) */
extern void f_002F3AC0(Context *ctx); /* Unit::GetMaxHp(unit, flags) */
extern void f_002F5594(Context *ctx); /* ItemSlot::GetItemData(slot_ptr) -> ItemData* */
extern void f_002E6CC8(Context *ctx); /* Unit::CanEquipItem(unit, item_data, flags) -> bool */
extern void f_002E601C(Context *ctx); /* Unit::EquipSlot(unit, slot) -> bool */
extern void f_002F226C(Context *ctx); /* Unit::GetEquippedSlot(unit) -> int */
extern void f_002E6C94(Context *ctx); /* Unit::GetItemMaxRange(unit, item_data) -> int */
extern void f_002EBB80(Context *ctx); /* MapMind::GetTransferUnit(mind) -> Unit* */
extern void f_002EAB40(Context *ctx); /* MapActor::StartMoveProc(actor, parent_proc, steps, flags) */
extern void f_00271628(Context *ctx); /* AI::WakeUnitAndBand(unit, flags) */
extern void f_0026F304(Context *ctx); /* Unit::CanTargetWithItemSlot(unit, slot, tx, tz, dist, flags) */
extern void f_003F9D7C(Context *ctx); /* MapTarget::BuildUsableStaffMask(map_target) -> mask */
extern void f_002ECDF0(Context *ctx); /* Force::IsAllied(force_ptr, faction_id) -> bool */
extern void f_0026D00C(Context *ctx); /* Unit::CanPairUpWith(unit, ally) -> bool */
extern void f_00267108(Context *ctx); /* Unit::CanTalkTo(unit, other) -> bool */
extern void f_00273670(Context *ctx); /* Unit::CanDance(unit) -> bool */
extern void f_00271A80(Context *ctx); /* Unit::CanBeDanced(unit, ally) -> bool */
extern void f_003A3000(Context *ctx); /* Unit::CanTransferWith(unit, ally) -> bool */
extern void f_00282144(Context *ctx); /* MapActor::SetFacingFromVelocity(actor, vel_vec3) */
extern void f_0030FCA8(Context *ctx); /* Proc::Break(proc) */
extern void f_0031521C(Context *ctx); /* Heap::Alloc(size) */
extern void f_002F502C(Context *ctx); /* Camera::WorldToScreen(cam, world_vec3) -> vfp[0..2] */
extern void f_003C2218(Context *ctx); /* Camera::BuildBillboardMatrix(cam, out_mat48, screen_vec3) */
extern void f_003DD6EC(Context *ctx); /* UnitSprite::GetAnimFrame(out48, handle, anim_id, frame) [s0=scale] */
extern void f_0026C32C(Context *ctx); /* SpriteMgr::Draw(mgr, handle, anim48, rgba_ptr, [sp]=0) */
extern void f_002F50E4(Context *ctx); /* Render::PushState */
extern void f_002F501C(Context *ctx); /* Render::FlushBatch */
extern void f_002F4FF0(Context *ctx); /* Render::SetPass(0=TOP_3D) */
extern void f_002F4FB0(Context *ctx); /* Render::SetCullMode */
extern void f_002F4FC8(Context *ctx); /* Render::SetDepthTest */
extern void f_002F4F84(Context *ctx); /* Render::SetBlend */
extern void f_002F4F9C(Context *ctx); /* Render::SetTexture */
extern void f_002F4F70(Context *ctx); /* Render::SetModelMatrix */
extern void f_002EA50C(Context *ctx); /* Render::SetNearestFilter */
extern void f_003A211C(Context *ctx); /* Render::SetAlphaRef */
extern void f_002F4F4C(Context *ctx); /* Render::ApplyState */
extern void f_002F4E70(Context *ctx); /* Render::PopState */
extern void f_002DE5CC(Context *ctx); /* Render::AllocDynamicVerts(num_verts) -> vbuf_ptr (24 bytes/vert) */
extern void f_002CB4B0(Context *ctx); /* Input::IsFastMoveHeld */

/* Bridges to sibling mod subsystems */
extern float fe5e_camera_get_yaw_deg(void);
extern float fe5e_camera_get_unit_facing_deg(uint32_t unit_ptr);
extern void  fe5e_camera_set_unit_facing_deg(uint32_t unit_ptr, float world_deg);
extern float fe5e_actions_get_remaining_mov_f(Context *ctx, uint32_t unit_ptr);
extern void  fe5e_actions_arm_bg3_direct_move(void);
extern void  fe5e_actions_clear_unit_state(uint32_t unit_ptr);
extern bool  fe5e_actions_is_ai_followup(uint32_t unit_ptr, bool *out_dashed);
extern bool  fe5e_actions_is_disengaged(uint32_t unit_ptr);
extern bool  fe5e_actions_get_hud_state(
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
extern int   fe5e_reactions_preview_oa_threats(Context *ctx, uint32_t *out_reactors, int max_out);
extern bool  fe5e_reactions_unit_has_reaction(uint32_t unit_ptr);
extern bool  fe5e_initiative_is_unit_in_queue(uint32_t unit_ptr);

/* ============================================================================
 * Persistent Subsystem State (survives 3dsrecomp EXIT_BUDGET / EXIT_SVC yields!)
 * ============================================================================ */

static Fe5eFreePosTable g_fpos;
static Fe5eGhostState   g_ghost;
static int64_t          g_last_ghost_ms = 0;
static int              g_ghost_age_frames = 0;
static int              g_last_terrain_tx = -1;
static int              g_last_terrain_tz = -1;
static uint32_t         g_scratch_buf = 0u; /* 512-byte guest scratch for ghost sprite draw & vel vec */

/* Recorded smooth trail handed off from Ghost Confirm (A) -> ProcMoveCommon::Tick -> MapSeqMind::Dispatch */
typedef struct Fe5eWalkPlayback {
    bool           armed;         /* Armed by OnConfirmTile, consumed by ProcMoveCommon / Mind::Dispatch */
    bool           animating;     /* Currently driving ProcMoveCommon::Tick */
    bool           walk_finished; /* Smooth walk reached end, waiting for Mind::Dispatch commit or B-undo */
    uint32_t       unit_ptr;
    uint32_t       partner_ptr;
    uint32_t       lead_proc;
    uint32_t       partner_proc;
    float          arc_pos;
    float          partner_arc;
    float          total_arc;
    float          spent_units;
    int8_t         dest_tx;
    int8_t         dest_tz;
    Fe5eGhostState trail;
} Fe5eWalkPlayback;

static Fe5eWalkPlayback g_walk;

/* Experimental BG3 Direct Move + [Y] Unit Command Menu state */
static uint32_t g_bg3_y_menu_unit       = 0u;
static bool     g_bg3_menu_opened_via_y = false;
static bool     g_bg3_cancel_to_idle    = false;
static bool     g_bg3_force_open_menu   = false;
static bool     g_bg3_restore_cursor    = false;
static float    g_bg3_restore_cx        = 0.0f;
static float    g_bg3_restore_cz        = 0.0f;

/* Continuous Battle Prep Formation state (free placement anywhere inside Deployment Zone!) */
static uint32_t g_prep_pick_unit = 0u;
static bool     g_prep_drop_valid = false;

/* Free-Placement Separate Circle state (drop partner anywhere inside continuous ring!) */
#define FE5E_SEPARATE_MAX_R  FE5E_REACH_MELEE_STD /* 1.50u (2.25m) continuous drop ring */
#define FE5E_SEPARATE_MIN_R  FE5E_UNIT_MIN_SEP    /* 0.72u center-to-center clearance from lead */

typedef struct Fe5eSeparateState {
    bool     active;
    uint32_t proc_ptr;
    uint32_t lead_unit;
    uint32_t partner_unit;
    float    lead_wx;
    float    lead_wz;
    float    drop_wx;
    float    drop_wz;
    int8_t   drop_tx;
    int8_t   drop_tz;
    bool     valid;
    int64_t  last_ms;
    uint32_t last_frame;
} Fe5eSeparateState;

typedef struct Fe5eSeparatePending {
    bool     active;
    uint32_t partner_unit;
    uint32_t proc_ptr;
    float    start_wx;
    float    start_wz;
    float    wx;
    float    wz;
    int8_t   tx;
    int8_t   tz;
    float    t;
    bool     glide_done;
} Fe5eSeparatePending;

static Fe5eSeparateState   g_sep;
static Fe5eSeparatePending g_sep_pending;
static struct {
    uint32_t     deploy_ptr;
    int          n_zone;
    Fe5ePrepTile zone[48];
} g_prep_zone_snap;
static struct {
    bool     active;
    uint32_t mi;
    uint8_t  bounds[4];
} g_sortie_hook;

/* Persistent restore guards for DrawBrackets / DrawGlove hooks */
typedef struct Fe5eCursorVisRestore {
    bool     active;
    uint32_t cursor_ptr;
    uint32_t orig_flags;
} Fe5eCursorVisRestore;

static Fe5eCursorVisRestore g_brackets_restore;
static Fe5eCursorVisRestore g_glove_restore;
static bool                 g_ghost_logged_once = false;

/* Free Gridless Map Cursor + Proximity Idle Hover state (survives 3dsrecomp yields!) */
#define FE5E_CURSOR_HOVER_RADIUS 0.52f

static int64_t  g_last_cursor_ms       = 0;
static uint32_t g_idle_active_frame      = 0u;
static uint32_t g_idle_hovered_unit      = 0u;
static bool     g_idle_force_card_refresh = false;
static uint32_t g_last_grid_repair_frame = 0u;
static uint32_t g_last_l_cycle_unit      = 0u;
static uint32_t g_last_l_cycle_frame     = 0u;
static int      g_idle_last_terrain_tx   = -1;
static int      g_idle_last_terrain_tz   = -1;
static bool     g_saved_grid_opacity_valid = false;
static uint8_t  g_saved_grid_opacity   = 0x80u;
static uint32_t g_snap_warn_unit       = 0u;
static uint32_t g_snap_warn_frame      = 0u;
static uint32_t g_calcpos_log_unit     = 0u;

/* Scoped cursor + MapInfo+0x52 single-cell swap guard (yield-safe in static storage!).
 * Guarantees Awakening's vanilla f_002EB280(MapInfo+0x52, floor(cursor)) lookup returns
 * the exact continuous-hovered unit (or NULL on empty ground) even in dense crowds or
 * if any external event ever caused a logical tile collision! */
typedef struct FmCursorGridSwap {
    bool     active;
    uint32_t cursor_ptr;
    float    orig_tx;
    float    orig_tz;
    uint32_t grid_addr;
    uint8_t  orig_slot_id;
} FmCursorGridSwap;

static FmCursorGridSwap g_select_restore;
static FmCursorGridSwap g_danger_restore;

typedef struct Fe5eJumpPost {
    bool     active;
    uint32_t cursor_ptr;
    int32_t  tx;
    int32_t  tz;
} Fe5eJumpPost;

static Fe5eJumpPost g_jump_post;

/* Persistent restore guard for f_001C3850 Danger/Enemy/Hover square-mesh suppression */
typedef struct Fe5eMapRenderRestore {
    bool     active;
    bool     global_danger_on;
    bool     marked_danger_on;
    uint32_t hovered_unit;
    FmCursorGridSwap quick_info_swap;

    uint32_t addr_danger_global;
    uint32_t orig_danger_global;

    uint32_t addr_marked_0;
    uint32_t orig_marked_0;
    uint32_t addr_marked_1;
    uint32_t orig_marked_1;

    uint32_t addr_hover_range;
    uint32_t orig_hover_range;
} Fe5eMapRenderRestore;

static Fe5eMapRenderRestore g_render_restore;

/* ============================================================================
 * Memory & Guest Call Helpers
 * ============================================================================ */

static int64_t fm_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static bool fm_readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages || len == 0u) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    return ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static bool fm_writable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x004B6000u || !ctx || len == 0u || (addr + len - 1u) < addr) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    if (ctx->write_pages && ctx->write_pages[p0] != NULL && ctx->write_pages[p1] != NULL) {
        return true;
    }
    return ctx->read_pages && ctx->host != NULL &&
           ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static uint8_t  rd8(Context *ctx, uint32_t a)  { return fm_readable(ctx, a, 1u) ? mem_read8(ctx, a)  : 0u; }
static uint32_t rd32(Context *ctx, uint32_t a) { return fm_readable(ctx, a, 4u) ? mem_read32(ctx, a) : 0u; }
static void     wr8(Context *ctx, uint32_t a, uint8_t v)   { if (fm_writable(ctx, a, 1u)) mem_write8(ctx, a, v); }
static void     wr32(Context *ctx, uint32_t a, uint32_t v) { if (fm_writable(ctx, a, 4u)) mem_write32(ctx, a, v); }

static float    u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static uint32_t f2u(float f)    { uint32_t u; memcpy(&u, &f, 4); return u; }
static float    rdf32(Context *ctx, uint32_t a) { return u2f(rd32(ctx, a)); }
static void     wrf32(Context *ctx, uint32_t a, float f) { wr32(ctx, a, f2u(f)); }

static uint32_t rgba_u32(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static uint32_t fm_call_guest(
    Context *ctx,
    uint32_t addr,
    void (*fn)(Context *),
    uint32_t r0,
    uint32_t r1,
    uint32_t r2,
    uint32_t r3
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
    ctx->r[3]   = r3;
    ctx->r[14]  = 0u;
    ctx->r[15]  = addr;
    if (fn) fn(ctx);
    else    recomp_call(ctx);
    uint32_t ret = ctx->r[0];

    memcpy(ctx->r, sr, sizeof(sr));
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv; ctx->thumb = sthumb;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
    return ret;
}

static uint32_t fm_call_guest6(
    Context *ctx,
    uint32_t addr,
    void (*fn)(Context *),
    uint32_t r0,
    uint32_t r1,
    uint32_t r2,
    uint32_t r3,
    uint32_t arg4,
    uint32_t arg5
) {
    uint32_t new_sp = (ctx->r[13] - 8u) & ~7u;
    if (!fm_writable(ctx, new_sp, 8u)) return 0u;

    uint32_t sr[16];
    uint32_t svfp[16];
    memcpy(sr, ctx->r, sizeof(sr));
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v, sthumb = ctx->thumb;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    mem_write32(ctx, new_sp + 0u, arg4);
    mem_write32(ctx, new_sp + 4u, arg5);

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->thumb  = 0u;
    ctx->r[13]  = new_sp;
    ctx->r[0]   = r0;
    ctx->r[1]   = r1;
    ctx->r[2]   = r2;
    ctx->r[3]   = r3;
    ctx->r[14]  = 0u;
    ctx->r[15]  = addr;
    if (fn) fn(ctx);
    else    recomp_call(ctx);
    uint32_t ret = ctx->r[0];

    memcpy(ctx->r, sr, sizeof(sr));
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv; ctx->thumb = sthumb;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
    return ret;
}

static void fm_call_guest_vfp(
    Context *ctx,
    uint32_t addr,
    void (*fn)(Context *),
    uint32_t r0,
    uint32_t r1,
    uint32_t r2,
    uint32_t r3,
    float s0,
    float s1,
    float *out_s0,
    float *out_s1,
    float *out_s2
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
    ctx->r[3]   = r3;
    ctx->vfp[0] = f2u(s0);
    ctx->vfp[1] = f2u(s1);
    ctx->r[14]  = 0u;
    ctx->r[15]  = addr;
    if (fn) fn(ctx);
    else    recomp_call(ctx);

    if (out_s0) *out_s0 = u2f(ctx->vfp[0]);
    if (out_s1) *out_s1 = u2f(ctx->vfp[1]);
    if (out_s2) *out_s2 = u2f(ctx->vfp[2]);

    memcpy(ctx->r, sr, sizeof(sr));
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv; ctx->thumb = sthumb;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
}

static bool ensure_scratch_buf(Context *ctx) {
    if (g_scratch_buf >= 0x00100000u && fm_writable(ctx, g_scratch_buf, 512u)) {
        return true;
    }
    uint32_t buf = fm_call_guest(ctx, 0x0031521Cu, f_0031521C, 512u, 0u, 0u, 0u);
    if (buf < 0x00100000u || !fm_writable(ctx, buf, 512u)) return false;
    g_scratch_buf = buf;
    return true;
}

/* ============================================================================
 * Direct Heightmap & Terrain Cost Queries (Zero Guest Call Overhead!)
 * ============================================================================ */

static uint8_t get_unit_faction(Context *ctx, uint32_t u) {
    uint32_t fp = rd32(ctx, u + 0x6Cu);
    return (fp >= 0x00100000u) ? rd8(ctx, fp + 0x08u) : 0xFFu;
}

static bool fm_is_in_battle_prep(Context *ctx) {
    uint32_t seq_state = rd32(ctx, FE_MAP_SEQ_STATE_ADDR);
    return (seq_state >= 0x00100000u && rd8(ctx, seq_state + 0x3Cu) == 3u);
}

static bool fm_is_free_cursor_active(Context *ctx) {
    (void)ctx;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    return cfg && cfg->enable_free_movement;
}

static bool fm_is_in_idle_browse(Context *ctx) {
    if (g_ghost.active || g_idle_active_frame == 0u) return false;
    uint32_t cur_f = rd32(ctx, FE_FRAME_COUNTER_ADDR);
    return (cur_f - g_idle_active_frame) <= 3u;
}

/*
 * Find the closest live on-map unit within `max_radius` world units of (cx, cz),
 * using every unit's authoritative continuous world position in g_fpos!
 */
static uint32_t fm_find_unit_at_cursor(Context *ctx, float cx, float cz, float max_radius) {
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return 0u;

    float best_d2 = max_radius * max_radius;
    uint32_t best_u = 0u;

    for (uint32_t fac = 0u; fac < 3u; ++fac) {
        uint32_t u = rd32(ctx, pool_base + fac * 0x0Cu);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 128) {
            uint32_t fl = rd32(ctx, u + 0x94u);
            uint8_t  hp = rd8(ctx, u + 0x8Fu);
            /* Match f_002F712C (MapGrid::Rebuild)'s exact 0x22004 exclusion mask so
             * standby/escaped/removed/hidden units never trigger an infinite per-frame rebuild! */
            if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u | 0x22000u)) == 0u) {
                int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
                int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
                if (tx >= 0 && tx < 32 && tz >= 0 && tz < 32) {
                    float wx = 0.0f, wz = 0.0f;
                    fe5e_fpos_sync_or_get(&g_fpos, u, tx, tz, &wx, &wz);
                    float dx = wx - cx;
                    float dz = wz - cz;
                    float d2 = dx * dx + dz * dz;
                    if (d2 <= best_d2) {
                        best_d2 = d2;
                        best_u  = u;
                    }
                }
            }
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    return best_u;
}

/*
 * Direct bilinear interpolation of Awakening's 3D heightmap at (*MapInfo + 0x185C).
 * Matches f_00281E9C: each tile (tx, tz) has a 0x24-byte cell containing 4 float32
 * corner heights [NW, NE, SW, SE] at +0x00 (top/air) or +0x10 (ground when +0x21 == 0).
 */
static float sample_map_height(Context *ctx, float wx, float wz, bool use_ground_layer) {
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u) return 0.0f;

    int tx = (int)floorf(wx);
    int tz = (int)floorf(wz);
    if (tx < 0) tx = 0;
    if (tx > 31) tx = 31;
    if (tz < 0) tz = 0;
    if (tz > 31) tz = 31;

    float fx = wx - (float)tx;
    float fz = wz - (float)tz;
    if (fx < 0.0f) fx = 0.0f;
    if (fx > 1.0f) fx = 1.0f;
    if (fz < 0.0f) fz = 0.0f;
    if (fz > 1.0f) fz = 1.0f;

    uint32_t cell = mi + 0x185Cu + (uint32_t)((tx | (tz << 5)) * 0x24);
    if (!fm_readable(ctx, cell, 0x24u)) return 0.0f;

    uint32_t layer_off = (use_ground_layer && rd8(ctx, cell + 0x21u) == 0u) ? 0x10u : 0x00u;
    float h00 = rdf32(ctx, cell + layer_off + 0x00u); /* NW */
    float h10 = rdf32(ctx, cell + layer_off + 0x04u); /* NE */
    float h01 = rdf32(ctx, cell + layer_off + 0x08u); /* SW */
    float h11 = rdf32(ctx, cell + layer_off + 0x0Cu); /* SE */

    float h0 = h00 + (h10 - h00) * fx;
    float h1 = h01 + (h11 - h01) * fx;
    return h0 + (h1 - h0) * fz;
}

static bool fm_tile_is_walkable_floor(
    Context *ctx,
    uint32_t mi,
    uint32_t terrain_table,
    uint32_t cost_base0,
    uint32_t cost_tbl,
    int tx,
    int tz
) {
    if (tx < 0 || tx >= 32 || tz < 0 || tz >= 32) return false;
    if (mi < 0x00100000u || terrain_table < 0x00100000u) return true;

    uint8_t tid = rd8(ctx, mi + 0x854u + (uint32_t)(tx | (tz << 5)));
    uint32_t row = terrain_table + (uint32_t)tid * 0x1Cu;
    if (!fm_readable(ctx, row, 0x1Cu)) return false;

    uint32_t flags = rd32(ctx, row + 0x10u);
    if ((flags & 0x10u) != 0u) return false;

    if (cost_tbl < 0x00100000u || cost_base0 == 0u) return true;
    uint32_t cat_ptr = rd32(ctx, row + 0x08u);
    if (cat_ptr < cost_base0) return false;

    uint32_t cat_idx = (cat_ptr - cost_base0) >> 2;
    uint32_t entry_addr = cost_tbl + 4u + cat_idx; /* Infantry (move_type == 0) */
    if (!fm_readable(ctx, entry_addr, 1u)) return false;
    return ((int8_t)rd8(ctx, entry_addr)) >= 0;
}

/*
 * Ground height sampler for 3D tactical overlays (Danger Zones, Deployment Zones, Rings).
 * On walkable floor tiles returns Awakening's exact bilinear ground height; on impassable
 * walls/cliffs/voids (where Awakening's heightmap jumps +1.5..+2.0 onto masonry roofs),
 * snaps cleanly to the nearest walkable neighbor's floor height so overlays never climb walls!
 */
static float sample_overlay_ground_height(Context *ctx, float wx, float wz) {
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u) return 0.0f;

    int tx = (int)floorf(wx);
    int tz = (int)floorf(wz);
    if (tx < 0) tx = 0;
    if (tx > 31) tx = 31;
    if (tz < 0) tz = 0;
    if (tz > 31) tz = 31;

    uint32_t terrain_table = rd32(ctx, FE_TERRAIN_DATA_PTR_ADDR);
    uint32_t cost_base0    = rd32(ctx, FE_TERRAIN_COST_BASE0);
    uint32_t cost_tbl      = rd32(ctx, FE_TERRAIN_COST_BASE0 + 4u);

    if (fm_tile_is_walkable_floor(ctx, mi, terrain_table, cost_base0, cost_tbl, tx, tz)) {
        return sample_map_height(ctx, wx, wz, true);
    }

    float best_d2 = 1e9f;
    float best_h  = 0.0f;
    bool  found   = false;
    for (int dz = -2; dz <= 2; ++dz) {
        for (int dx = -2; dx <= 2; ++dx) {
            if (dx == 0 && dz == 0) continue;
            int ntx = tx + dx;
            int ntz = tz + dz;
            if (!fm_tile_is_walkable_floor(ctx, mi, terrain_table, cost_base0, cost_tbl, ntx, ntz)) {
                continue;
            }
            float cx = (float)ntx + 0.5f;
            float cz = (float)ntz + 0.5f;
            float d2 = (cx - wx) * (cx - wx) + (cz - wz) * (cz - wz);
            if (d2 < best_d2) {
                best_d2 = d2;
                best_h  = sample_map_height(ctx, cx, cz, true);
                found   = true;
            }
        }
    }
    if (found) return best_h;
    return sample_map_height(ctx, wx, wz, true);
}

typedef struct FmTerrainQueryCtx {
    Context *ctx;
    uint32_t mi;
    uint32_t terrain_table;
    uint32_t cost_base0;
    uint32_t cost_tbl;
    uint32_t cost_stride;
    uint8_t  move_type;
} FmTerrainQueryCtx;

static bool fm_tile_occupied_by_other(Context *ctx, uint32_t mi, uint32_t self_u, int tx, int tz);
static bool fm_pick_free_logical_tile(
    Context *ctx,
    uint32_t mi,
    uint32_t unit_ptr,
    const FmTerrainQueryCtx *tq,
    float wx,
    float wz,
    int8_t *out_tx,
    int8_t *out_tz
);

static void fm_cursor_grid_swap_begin(
    Context *ctx,
    FmCursorGridSwap *swap,
    uint32_t mi,
    uint32_t cursor,
    uint32_t target_u
) {
    memset(swap, 0, sizeof(*swap));
    if (mi < 0x00100000u || cursor < 0x00100000u || !fm_writable(ctx, cursor + 0x14u, 8u)) {
        return;
    }

    swap->active     = true;
    swap->cursor_ptr = cursor;
    swap->orig_tx    = rdf32(ctx, cursor + 0x14u);
    swap->orig_tz    = rdf32(ctx, cursor + 0x18u);

    if (target_u >= 0x00100000u) {
        int8_t utx = (int8_t)rd8(ctx, target_u + 0x90u);
        int8_t utz = (int8_t)rd8(ctx, target_u + 0x91u);
        uint8_t slot = rd8(ctx, target_u + 0x8Cu);
        if (utx >= 0 && utx < 32 && utz >= 0 && utz < 32) {
            wrf32(ctx, cursor + 0x14u, (float)utx + 0.5f);
            wrf32(ctx, cursor + 0x18u, (float)utz + 0.5f);
            uint32_t addr = mi + 0x52u + ((uint32_t)(int)utx | ((uint32_t)(int)utz << 5));
            if (slot != 0u && fm_writable(ctx, addr, 1u)) {
                uint8_t cur_slot = rd8(ctx, addr);
                if (cur_slot != slot) {
                    swap->grid_addr    = addr;
                    swap->orig_slot_id = cur_slot;
                    wr8(ctx, addr, slot);
                }
            }
        }
    } else {
        int itx = (int)floorf(swap->orig_tx);
        int itz = (int)floorf(swap->orig_tz);
        if (itx >= 0 && itx < 32 && itz >= 0 && itz < 32) {
            uint32_t addr = mi + 0x52u + ((uint32_t)itx | ((uint32_t)itz << 5));
            if (fm_writable(ctx, addr, 1u)) {
                uint8_t cur_slot = rd8(ctx, addr);
                if (cur_slot != 0u) {
                    swap->grid_addr    = addr;
                    swap->orig_slot_id = cur_slot;
                    wr8(ctx, addr, 0u);
                }
            }
        }
    }
}

static void fm_cursor_grid_swap_end(Context *ctx, FmCursorGridSwap *swap) {
    if (!swap || !swap->active) return;
    if (swap->cursor_ptr >= 0x00100000u && fm_writable(ctx, swap->cursor_ptr + 0x14u, 8u)) {
        wrf32(ctx, swap->cursor_ptr + 0x14u, swap->orig_tx);
        wrf32(ctx, swap->cursor_ptr + 0x18u, swap->orig_tz);
    }
    if (swap->grid_addr >= 0x00100000u && fm_writable(ctx, swap->grid_addr, 1u)) {
        wr8(ctx, swap->grid_addr, swap->orig_slot_id);
    }
    memset(swap, 0, sizeof(*swap));
}

static float fm_query_terrain_cost(void *user_ctx, int tx, int tz) {
    const FmTerrainQueryCtx *q = (const FmTerrainQueryCtx *)user_ctx;
    if (!q || tx < 0 || tx >= 32 || tz < 0 || tz >= 32) return -1.0f;
    if (q->mi < 0x00100000u || q->terrain_table < 0x00100000u) return 1.0f;

    uint8_t tid = rd8(q->ctx, q->mi + 0x854u + (uint32_t)(tx | (tz << 5)));
    uint32_t row = q->terrain_table + (uint32_t)tid * 0x1Cu;
    if (!fm_readable(q->ctx, row, 0x1Cu)) return -1.0f;

    /* Bit 0x10 of TerrainData+0x10 marks unconditionally impassable void/border tiles (f_002E5EA0) */
    uint32_t flags = rd32(q->ctx, row + 0x10u);
    if ((flags & 0x10u) != 0u) return -1.0f;

    if (q->cost_tbl < 0x00100000u || q->cost_base0 == 0u) return 1.0f;
    uint32_t cat_ptr = rd32(q->ctx, row + 0x08u);
    if (cat_ptr < q->cost_base0) return -1.0f;

    uint32_t cat_idx = (cat_ptr - q->cost_base0) >> 2;
    uint32_t entry_addr = q->cost_tbl + 4u + cat_idx + q->cost_stride * (uint32_t)q->move_type;
    if (!fm_readable(q->ctx, entry_addr, 1u)) return -1.0f;

    int8_t cost = (int8_t)rd8(q->ctx, entry_addr);
    if (cost < 0) return -1.0f;
    if (cost == 0) return 1.0f;
    return (float)cost;
}

static void init_terrain_query_ctx(Context *ctx, uint32_t unit_ptr, FmTerrainQueryCtx *out) {
    memset(out, 0, sizeof(*out));
    out->ctx = ctx;
    out->mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    out->terrain_table = rd32(ctx, FE_TERRAIN_DATA_PTR_ADDR);
    out->cost_base0 = rd32(ctx, FE_TERRAIN_COST_BASE0);
    out->cost_tbl = rd32(ctx, FE_TERRAIN_COST_BASE0 + 4u);
    if (out->cost_tbl >= 0x00100000u) {
        uint32_t n = rd32(ctx, out->cost_tbl);
        out->cost_stride = (n + 3u) & ~3u;
    }
    uint32_t jp = rd32(ctx, unit_ptr + 0x68u);
    out->move_type = (jp >= 0x00100000u) ? rd8(ctx, jp + 0x50u) : 0u;
}

static int collect_live_obstacles(
    Context *ctx,
    uint32_t self_ptr,
    uint8_t self_fac,
    Fe5eMoveObstacle *out,
    int max_out
) {
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return 0;

    int n = 0;
    for (uint32_t fac = 0u; fac < 3u; ++fac) {
        bool hostile = fe5e_reactions_are_hostile(self_fac, (uint8_t)fac);
        uint32_t u = rd32(ctx, pool_base + fac * 0x0Cu);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 128 && n < max_out) {
            if (u != self_ptr) {
                uint32_t fl = rd32(ctx, u + 0x94u);
                uint8_t hp  = rd8(ctx, u + 0x8Fu);
                if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u)) == 0u) {
                    int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
                    int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
                    float wx = 0.0f, wz = 0.0f;
                    fe5e_fpos_sync_or_get(&g_fpos, u, tx, tz, &wx, &wz);
                    out[n].unit_ptr   = u;
                    out[n].wx         = wx;
                    out[n].wz         = wz;
                    /* Downed units never act as hostile body-blocking walls */
                    out[n].is_hostile = fe5e_downed_is_downed(u) ? false : hostile;
                    n++;
                }
            }
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    return n;
}

/* ============================================================================
 * 3D World-Space Drawing Helpers (f_002F4FF0(0) + f_002DE5CC)
 * ============================================================================ */

static void emit_3d_quad_fm(
    Context *ctx,
    float x0, float y0, float z0,
    float x1, float y1, float z1,
    float x2, float y2, float z2,
    float x3, float y3, float z3,
    uint32_t rgba0, uint32_t rgba1, uint32_t rgba2, uint32_t rgba3
) {
    uint32_t v = fm_call_guest(ctx, 0x002DE5CCu, f_002DE5CC, 4u, 0u, 0u, 0u);
    if (v < 0x00100000u || !fm_writable(ctx, v, 96u)) return;
    const float xs[4] = { x0, x1, x2, x3 };
    const float ys[4] = { y0, y1, y2, y3 };
    const float zs[4] = { z0, z1, z2, z3 };
    const uint32_t cs[4] = { rgba0, rgba1, rgba2, rgba3 };
    for (int i = 0; i < 4; ++i) {
        uint32_t base = v + (uint32_t)i * 24u;
        mem_write32(ctx, base + 0x00u, f2u(xs[i]));
        mem_write32(ctx, base + 0x04u, f2u(ys[i]));
        mem_write32(ctx, base + 0x08u, f2u(zs[i]));
        mem_write32(ctx, base + 0x0Cu, 0u);
        mem_write32(ctx, base + 0x10u, 0u);
        mem_write32(ctx, base + 0x14u, cs[i]);
    }
}

static void get_map_playable_bounds(Context *ctx, float *min_x, float *min_z, float *max_x, float *max_z) {
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi >= 0x00100000u) {
        *min_x = (float)rd8(ctx, mi + 0x4Eu) + 0.06f;
        *min_z = (float)rd8(ctx, mi + 0x4Fu) + 0.06f;
        *max_x = (float)rd8(ctx, mi + 0x50u) - 0.06f;
        *max_z = (float)rd8(ctx, mi + 0x51u) - 0.06f;
        if (*max_x > *min_x + 1.0f && *max_z > *min_z + 1.0f) return;
    }
    *min_x = 0.06f; *min_z = 0.06f; *max_x = 31.94f; *max_z = 31.94f;
}

static float clampf_fm(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float ray_clip_box_t(
    float cx, float cz,
    float dx, float dz,
    float min_x, float min_z, float max_x, float max_z
) {
    float tmax = 1e6f;
    if (dx > 1e-5f) {
        float t = (max_x - cx) / dx;
        if (t < tmax) tmax = t;
    } else if (dx < -1e-5f) {
        float t = (min_x - cx) / dx;
        if (t < tmax) tmax = t;
    }
    if (dz > 1e-5f) {
        float t = (max_z - cz) / dz;
        if (t < tmax) tmax = t;
    } else if (dz < -1e-5f) {
        float t = (min_z - cz) / dz;
        if (t < tmax) tmax = t;
    }
    return (tmax < 0.0f) ? 0.0f : tmax;
}

static void draw_3d_ground_ring(
    Context *ctx,
    float cx,
    float cz,
    float r_in,
    float r_out,
    float y_bias,
    int segs,
    uint32_t ring_rgba,
    uint32_t fill_rgba
) {
    const float TWO_PI = 6.283185307f;
    float min_x, min_z, max_x, max_z;
    get_map_playable_bounds(ctx, &min_x, &min_z, &max_x, &max_z);

    float ccx = clampf_fm(cx, min_x, max_x);
    float ccz = clampf_fm(cz, min_z, max_z);
    /* Keep the entire ring coplanar at the center unit's floor elevation + exact ray-box clipping.
     * Sampling per-vertex wall/pillar height (+2.0u on indoor maps like Ch. 6 / Premonition)
     * tilts fan triangles into 3D sails that fold over each other into bright beams radiating
     * out from the unit and jagged border spikes climbing walls! With SetDepthTest(0 = OFF),
     * a coplanar ray-clipped ring is mathematically guaranteed zero fold-over at all 360° angles. */
    float cy = sample_overlay_ground_height(ctx, ccx, ccz) + y_bias;

    for (int s = 0; s < segs; ++s) {
        float a0 = TWO_PI * ((float)s / (float)segs);
        float a1 = TWO_PI * ((float)(s + 1) / (float)segs);
        float c0 = cosf(a0), s0 = sinf(a0);
        float c1 = cosf(a1), s1 = sinf(a1);

        float tmax0 = ray_clip_box_t(ccx, ccz, c0, s0, min_x, min_z, max_x, max_z);
        float tmax1 = ray_clip_box_t(ccx, ccz, c1, s1, min_x, min_z, max_x, max_z);
        bool  in0   = (tmax0 > r_in + 0.001f);
        bool  in1   = (tmax1 > r_in + 0.001f);

        if (in0 != in1) {
            /* Exact circle-vs-map-edge intersection angle via bisection so the rim terminates
             * crisply right at the map border (zero tapered diagonal needle along the edge!). */
            float lo = a0, hi = a1;
            for (int it = 0; it < 8; ++it) {
                float mid = 0.5f * (lo + hi);
                float tmid = ray_clip_box_t(ccx, ccz, cosf(mid), sinf(mid), min_x, min_z, max_x, max_z);
                bool in_mid = (tmid > r_in + 0.001f);
                if (in_mid == in0) lo = mid;
                else               hi = mid;
            }
            float ah = 0.5f * (lo + hi);
            float ch = cosf(ah), sh = sinf(ah);
            float tmaxh = ray_clip_box_t(ccx, ccz, ch, sh, min_x, min_z, max_x, max_z);
            float tinh  = (r_in  < tmaxh) ? r_in  : tmaxh;
            float touth = (r_out < tmaxh) ? r_out : tmaxh;

            float tin0 = (r_in < tmax0) ? r_in : tmax0;
            float tin1 = (r_in < tmax1) ? r_in : tmax1;
            float ix0 = ccx + c0 * tin0, iz0 = ccz + s0 * tin0;
            float ixh = ccx + ch * tinh, izh = ccz + sh * tinh;
            float ix1 = ccx + c1 * tin1, iz1 = ccz + s1 * tin1;

            if ((fill_rgba >> 24) > 0u) {
                emit_3d_quad_fm(ctx, ccx, cy, ccz, ccx, cy, ccz, ix0, cy, iz0, ixh, cy, izh,
                                fill_rgba, fill_rgba, fill_rgba, fill_rgba);
                emit_3d_quad_fm(ctx, ccx, cy, ccz, ccx, cy, ccz, ixh, cy, izh, ix1, cy, iz1,
                                fill_rgba, fill_rgba, fill_rgba, fill_rgba);
            }
            if ((ring_rgba >> 24) > 0u) {
                float oxh = ccx + ch * touth, ozh = ccz + sh * touth;
                if (in0) {
                    float tout0 = (r_out < tmax0) ? r_out : tmax0;
                    float ox0 = ccx + c0 * tout0, oz0 = ccz + s0 * tout0;
                    emit_3d_quad_fm(ctx, ix0, cy + 0.008f, iz0, ixh, cy + 0.008f, izh,
                                    ox0, cy + 0.008f, oz0, oxh, cy + 0.008f, ozh,
                                    ring_rgba, ring_rgba, ring_rgba, ring_rgba);
                } else {
                    float tout1 = (r_out < tmax1) ? r_out : tmax1;
                    float ox1 = ccx + c1 * tout1, oz1 = ccz + s1 * tout1;
                    emit_3d_quad_fm(ctx, ixh, cy + 0.008f, izh, ix1, cy + 0.008f, iz1,
                                    oxh, cy + 0.008f, ozh, ox1, cy + 0.008f, oz1,
                                    ring_rgba, ring_rgba, ring_rgba, ring_rgba);
                }
            }
            continue;
        }

        float tin0  = (r_in  < tmax0) ? r_in  : tmax0;
        float tin1  = (r_in  < tmax1) ? r_in  : tmax1;
        float tout0 = (r_out < tmax0) ? r_out : tmax0;
        float tout1 = (r_out < tmax1) ? r_out : tmax1;

        float ix0 = ccx + c0 * tin0;
        float iz0 = ccz + s0 * tin0;
        float ix1 = ccx + c1 * tin1;
        float iz1 = ccz + s1 * tin1;
        float ox0 = ccx + c0 * tout0;
        float oz0 = ccz + s0 * tout0;
        float ox1 = ccx + c1 * tout1;
        float oz1 = ccz + s1 * tout1;

        if ((fill_rgba >> 24) > 0u) {
            emit_3d_quad_fm(
                ctx,
                ccx, cy, ccz,
                ccx, cy, ccz,
                ix0, cy, iz0,
                ix1, cy, iz1,
                fill_rgba, fill_rgba, fill_rgba, fill_rgba
            );
        }
        if (in0 && in1 && (ring_rgba >> 24) > 0u) {
            emit_3d_quad_fm(
                ctx,
                ix0, cy + 0.008f, iz0,
                ix1, cy + 0.008f, iz1,
                ox0, cy + 0.008f, oz0,
                ox1, cy + 0.008f, oz1,
                ring_rgba, ring_rgba, ring_rgba, ring_rgba
            );
        }
    }
}

/*
 * Draw the glowing curved Fire Emblem cyan arrow ribbon + crisp arrowhead along g_ghost.pts!
 * Features:
 *   - Laplacian centerline smoothing so analog movement curves are buttery smooth
 *   - Curvature-clamped + forward-monotonic left/right edges (ZERO bowtie clipping on bends!)
 *   - 3 adjacent non-overlapping quad strips (left feather + shimmering core + right feather)
 *     so translucent glow never double-blends or creates dark/bright seams on turns!
 *   - Clean start anchor disc + crisp arrowhead terminating cleanly at the ghost's circular foot rim!
 */
static void draw_3d_curved_fe_ribbon(Context *ctx, const Fe5eGhostState *g, int64_t now_ms, bool has_oa_risk) {
    if (!g || g->num_pts < 2) return;
    float total_arc = fe5e_ghost_total_arc_len(g);
    if (total_arc < 0.22f) return;

    /* Small glowing anchor disc at the anchored unit's start position */
    uint32_t anchor_col = has_oa_risk ? rgba_u32(0xFF, 0x62, 0x42, 0xC8)
                                      : rgba_u32(0x70, 0xEA, 0xFF, 0xC8);
    uint32_t anchor_fill = has_oa_risk ? rgba_u32(0xFF, 0x42, 0x26, 0x48)
                                       : rgba_u32(0x28, 0xD0, 0xFF, 0x48);
    draw_3d_ground_ring(ctx, g->start_x, g->start_z, 0.08f, 0.14f, 0.075f, 14, anchor_col, anchor_fill);

    /* Trim arrowhead tip cleanly to kiss the outer rim of the ghost's circular foot ring (~0.38u) */
    float rim_trim = (total_arc > 0.72f) ? 0.37f : (total_arc * 0.45f);
    float tip_arc  = total_arc - rim_trim;
    if (tip_arc < 0.16f) return;

    float head_len = (tip_arc < 0.55f) ? (tip_arc * 0.55f) : 0.32f;
    float shaft_end_arc = tip_arc - head_len * 0.78f;
    if (shaft_end_arc < 0.04f) shaft_end_arc = 0.04f;

    /* Step 1: Uniform arc-length resampling along [0, shaft_end_arc] */
    const int max_samples = 64;
    int n = (int)ceilf(shaft_end_arc / 0.13f) + 1;
    if (n < 3) n = 3;
    if (n > max_samples) n = max_samples;

    float sx[64], sz[64], sy[64];
    float tx_arr[64], tz_arr[64];
    bool  sdiff[64];

    for (int i = 0; i < n; ++i) {
        float frac = (float)i / (float)(n - 1);
        float a = frac * shaft_end_arc;
        float px = 0.0f, pz = 0.0f, dtx = 0.0f, dtz = 1.0f;
        fe5e_ghost_sample_at_arc(g, a, &px, &pz, &dtx, &dtz);
        sx[i] = px;
        sz[i] = pz;

        bool is_diff = false;
        for (int k = 1; k < g->num_pts; ++k) {
            if (a <= g->pts[k].cum_arc || k == g->num_pts - 1) {
                is_diff = (g->pts[k].terrain_mult >= 1.99f);
                break;
            }
        }
        sdiff[i] = is_diff;
    }

    /* Step 2: 3 passes of Laplacian centerline smoothing (endpoints pinned) */
    for (int pass = 0; pass < 3; ++pass) {
        float tmp_x[64], tmp_z[64];
        tmp_x[0] = sx[0];
        tmp_z[0] = sz[0];
        tmp_x[n - 1] = sx[n - 1];
        tmp_z[n - 1] = sz[n - 1];
        for (int i = 1; i < n - 1; ++i) {
            tmp_x[i] = 0.25f * sx[i - 1] + 0.50f * sx[i] + 0.25f * sx[i + 1];
            tmp_z[i] = 0.25f * sz[i - 1] + 0.50f * sz[i] + 0.25f * sz[i + 1];
        }
        for (int i = 0; i < n; ++i) {
            sx[i] = tmp_x[i];
            sz[i] = tmp_z[i];
        }
    }

    /* Compute smooth central-difference tangents & terrain heights */
    for (int i = 0; i < n; ++i) {
        int i0 = (i > 0) ? (i - 1) : 0;
        int i1 = (i < n - 1) ? (i + 1) : (n - 1);
        float dx = sx[i1] - sx[i0];
        float dz = sz[i1] - sz[i0];
        float len = sqrtf(dx * dx + dz * dz);
        if (len > 1e-5f) {
            tx_arr[i] = dx / len;
            tz_arr[i] = dz / len;
        } else {
            tx_arr[i] = (i > 0) ? tx_arr[i - 1] : 0.0f;
            tz_arr[i] = (i > 0) ? tz_arr[i - 1] : 1.0f;
        }
        sy[i] = sample_map_height(ctx, sx[i], sz[i], true) + 0.088f;
    }

    /* Step 3: Build curvature-clamped non-folding core & feather edge vertices */
    const float w_core = 0.105f;
    const float w_glow = 0.205f;

    float lcx[64], lcz[64], rcx[64], rcz[64];
    float lox[64], loz[64], rox[64], roz[64];

    for (int i = 0; i < n; ++i) {
        float nx = -tz_arr[i];
        float nz =  tx_arr[i];
        float wl_c = w_core, wr_c = w_core;
        float wl_g = w_glow, wr_g = w_glow;

        /* Shrink inner edge smoothly on tight turns so quads never self-intersect */
        if (i > 0 && i < n - 1) {
            float dx0 = sx[i] - sx[i - 1], dz0 = sz[i] - sz[i - 1];
            float dx1 = sx[i + 1] - sx[i], dz1 = sz[i + 1] - sz[i];
            float l0 = sqrtf(dx0 * dx0 + dz0 * dz0);
            float l1 = sqrtf(dx1 * dx1 + dz1 * dz1);
            if (l0 > 1e-4f && l1 > 1e-4f) {
                float u0x = dx0 / l0, u0z = dz0 / l0;
                float u1x = dx1 / l1, u1z = dz1 / l1;
                float cross = u0x * u1z - u0z * u1x; /* >0 = turning toward +N (R), <0 = toward -N (L) */
                float dot   = u0x * u1x + u0z * u1z;
                if (dot < -1.0f) dot = -1.0f;
                if (dot >  1.0f) dot =  1.0f;
                float ang = acosf(dot);
                if (ang > 0.08f) {
                    float min_seg = (l0 < l1) ? l0 : l1;
                    float max_inner = min_seg / (2.0f * tanf(ang * 0.5f));
                    if (max_inner < 0.02f) max_inner = 0.02f;
                    if (cross < 0.0f) {
                        /* Left side is inside of bend */
                        if (wl_c > max_inner) wl_c = max_inner;
                        if (wl_g > max_inner * 1.15f) wl_g = max_inner * 1.15f;
                    } else if (cross > 0.0f) {
                        /* Right side is inside of bend */
                        if (wr_c > max_inner) wr_c = max_inner;
                        if (wr_g > max_inner * 1.15f) wr_g = max_inner * 1.15f;
                    }
                }
            }
        }

        lcx[i] = sx[i] - nx * wl_c; lcz[i] = sz[i] - nz * wl_c;
        rcx[i] = sx[i] + nx * wr_c; rcz[i] = sz[i] + nz * wr_c;
        lox[i] = sx[i] - nx * wl_g; loz[i] = sz[i] - nz * wl_g;
        rox[i] = sx[i] + nx * wr_g; roz[i] = sz[i] + nz * wr_g;
    }

    /* Final anti-fold forward-monotonicity guard: guarantees zero bowtie inversions! */
    for (int i = 1; i < n; ++i) {
        float seg_x = sx[i] - sx[i - 1];
        float seg_z = sz[i] - sz[i - 1];
        if ((lcx[i] - lcx[i - 1]) * seg_x + (lcz[i] - lcz[i - 1]) * seg_z < 0.0f) {
            lcx[i] = lcx[i - 1]; lcz[i] = lcz[i - 1];
        }
        if ((rcx[i] - rcx[i - 1]) * seg_x + (rcz[i] - rcz[i - 1]) * seg_z < 0.0f) {
            rcx[i] = rcx[i - 1]; rcz[i] = rcz[i - 1];
        }
        if ((lox[i] - lox[i - 1]) * seg_x + (loz[i] - loz[i - 1]) * seg_z < 0.0f) {
            lox[i] = lox[i - 1]; loz[i] = loz[i - 1];
        }
        if ((rox[i] - rox[i - 1]) * seg_x + (roz[i] - roz[i - 1]) * seg_z < 0.0f) {
            rox[i] = rox[i - 1]; roz[i] = roz[i - 1];
        }
    }

    float phase = (float)(now_ms % 60000LL) * 0.0085f;

    /* Step 4: Emit 3 adjacent, zero-overlap strips (Left Feather, Shimmering Core, Right Feather) */
    for (int i = 0; i < n - 1; ++i) {
        float wave0 = 0.5f + 0.5f * sinf((float)i * 0.60f - phase);
        float wave1 = 0.5f + 0.5f * sinf((float)(i + 1) * 0.60f - phase);

        uint32_t core0, core1, glow_in0, glow_in1, glow_out0, glow_out1;
        if (has_oa_risk) {
            core0     = rgba_u32(0xFF, (uint8_t)(0x58 + (int)(wave0 * 0x44)), 0x38, 0xEC);
            core1     = rgba_u32(0xFF, (uint8_t)(0x58 + (int)(wave1 * 0x44)), 0x38, 0xEC);
            glow_in0  = rgba_u32(0xFF, 0x44, 0x26, 0x6E);
            glow_in1  = rgba_u32(0xFF, 0x44, 0x26, 0x6E);
            glow_out0 = rgba_u32(0xFF, 0x44, 0x26, 0x00);
            glow_out1 = rgba_u32(0xFF, 0x44, 0x26, 0x00);
        } else if (sdiff[i]) {
            core0     = rgba_u32(0xFF, (uint8_t)(0xC8 + (int)(wave0 * 0x2A)), (uint8_t)(0x54 + (int)(wave0 * 0x42)), 0xEC);
            core1     = rgba_u32(0xFF, (uint8_t)(0xC8 + (int)(wave1 * 0x2A)), (uint8_t)(0x54 + (int)(wave1 * 0x42)), 0xEC);
            glow_in0  = rgba_u32(0xFF, 0xB8, 0x28, 0x6E);
            glow_in1  = rgba_u32(0xFF, 0xB8, 0x28, 0x6E);
            glow_out0 = rgba_u32(0xFF, 0xB8, 0x28, 0x00);
            glow_out1 = rgba_u32(0xFF, 0xB8, 0x28, 0x00);
        } else {
            core0     = rgba_u32((uint8_t)(0x74 + (int)(wave0 * 0x76)), (uint8_t)(0xEA + (int)(wave0 * 0x15)), 0xFF, 0xEC);
            core1     = rgba_u32((uint8_t)(0x74 + (int)(wave1 * 0x76)), (uint8_t)(0xEA + (int)(wave1 * 0x15)), 0xFF, 0xEC);
            glow_in0  = rgba_u32(0x28, 0xD4, 0xFF, 0x6E);
            glow_in1  = rgba_u32(0x28, 0xD4, 0xFF, 0x6E);
            glow_out0 = rgba_u32(0x28, 0xD4, 0xFF, 0x00);
            glow_out1 = rgba_u32(0x28, 0xD4, 0xFF, 0x00);
        }

        /* Left outer feathered aura */
        emit_3d_quad_fm(
            ctx,
            lox[i],     sy[i],     loz[i],
            lcx[i],     sy[i],     lcz[i],
            lox[i + 1], sy[i + 1], loz[i + 1],
            lcx[i + 1], sy[i + 1], lcz[i + 1],
            glow_out0, glow_in0, glow_out1, glow_in1
        );
        /* Center shimmering core */
        emit_3d_quad_fm(
            ctx,
            lcx[i],     sy[i],     lcz[i],
            rcx[i],     sy[i],     rcz[i],
            lcx[i + 1], sy[i + 1], lcz[i + 1],
            rcx[i + 1], sy[i + 1], rcz[i + 1],
            core0, core0, core1, core1
        );
        /* Right outer feathered aura */
        emit_3d_quad_fm(
            ctx,
            rcx[i],     sy[i],     rcz[i],
            rox[i],     sy[i],     roz[i],
            rcx[i + 1], sy[i + 1], rcz[i + 1],
            rox[i + 1], sy[i + 1], roz[i + 1],
            glow_in0, glow_out0, glow_in1, glow_out1
        );
    }

    /* Step 5: Crisp Glowing Fire Emblem Arrowhead kissing the ghost's circular foot rim! */
    float dir_x = g->ghost_x - sx[n - 1];
    float dir_z = g->ghost_z - sz[n - 1];
    float dlen  = sqrtf(dir_x * dir_x + dir_z * dir_z);
    if (dlen > 1e-4f) {
        dir_x /= dlen;
        dir_z /= dlen;
    } else {
        dir_x = tx_arr[n - 1];
        dir_z = tz_arr[n - 1];
    }
    float ln_x = -dir_z;
    float ln_z =  dir_x;

    float base_x = sx[n - 1];
    float base_z = sz[n - 1];
    float tip_x  = base_x + dir_x * head_len;
    float tip_z  = base_z + dir_z * head_len;

    float base_y = sample_map_height(ctx, base_x, base_z, true) + 0.092f;
    float tip_y  = sample_map_height(ctx, tip_x,  tip_z,  true) + 0.092f;

    float hw_glow = 0.30f;
    uint32_t head_glow = has_oa_risk ? rgba_u32(0xFF, 0x44, 0x26, 0x58)
                       : (g->on_difficult_terrain ? rgba_u32(0xFF, 0xB8, 0x28, 0x58)
                                                  : rgba_u32(0x28, 0xD8, 0xFF, 0x58));
    emit_3d_quad_fm(
        ctx,
        base_x - ln_x * hw_glow - dir_x * 0.03f, base_y,          base_z - ln_z * hw_glow - dir_z * 0.03f,
        base_x + ln_x * hw_glow - dir_x * 0.03f, base_y,          base_z + ln_z * hw_glow - dir_z * 0.03f,
        tip_x  + dir_x * 0.05f,                  tip_y,           tip_z  + dir_z * 0.05f,
        tip_x  + dir_x * 0.05f,                  tip_y,           tip_z  + dir_z * 0.05f,
        head_glow, head_glow, head_glow, head_glow
    );

    float hw_core = 0.21f;
    uint32_t head_core = has_oa_risk ? rgba_u32(0xFF, 0x7A, 0x52, 0xF5)
                       : (g->on_difficult_terrain ? rgba_u32(0xFF, 0xE2, 0x7A, 0xF5)
                                                  : rgba_u32(0xCC, 0xFC, 0xFF, 0xF5));
    emit_3d_quad_fm(
        ctx,
        base_x - ln_x * hw_core, base_y + 0.006f, base_z - ln_z * hw_core,
        base_x + ln_x * hw_core, base_y + 0.006f, base_z + ln_z * hw_core,
        tip_x,                   tip_y  + 0.006f, tip_z,
        tip_x,                   tip_y  + 0.006f, tip_z,
        head_core, head_core, head_core, head_core
    );
}

/*
 * Draw Awakening's authentic translucent Ghost Sprite directly through Awakening's
 * own proven MapActor::Draw (__orig_f_003D0E7C) pipeline!
 * Called from fe5e_camera_hooks.c right after the real anchored MapActor finishes drawing.
 * Builds a temporary 0x40-byte shadow MapActor in g_scratch_buf with:
 *   - continuous (ghost_x, gy, ghost_z)
 *   - crisp camera-relative cardinal walking animation (2=W, 3=E, 4=S, 5=N)
 *   - moving flag (0x02) so HP bars & Pair-Up icons are cleanly hidden
 *   - alpha = 0xB0 (translucent ghost!)
 */
void fe5e_free_move_on_actor_drawn(
    Context *ctx,
    uint32_t actor_ptr,
    uint32_t render_ptr,
    void (*orig_draw_fn)(Context *)
) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_movement) return;
    if (actor_ptr < 0x00100000u || render_ptr < 0x00100000u) return;

    /* Lightweight non-mutating anti-snap diagnostic: if a stationary solo unit's MapActor
     * diverges > 0.15u from our authoritative continuous g_fpos, trace it immediately! */
    uint32_t drawn_u = rd32(ctx, actor_ptr + 0x00u);
    uint32_t actor_fl = rd32(ctx, actor_ptr + 0x24u);
    if (drawn_u >= 0x00100000u && (actor_fl & 2u) == 0u &&
        !(g_walk.animating && g_walk.unit_ptr == drawn_u)) {
        const Fe5eFreePosEntry *e = fe5e_fpos_find_const(&g_fpos, drawn_u);
        uint32_t fl = rd32(ctx, drawn_u + 0x94u);
        if (e && (fl & 6u) == 0u) { /* Solo unit (no Pair-Up lead/back visual offset) */
            int8_t tx = (int8_t)rd8(ctx, drawn_u + 0x90u);
            int8_t tz = (int8_t)rd8(ctx, drawn_u + 0x91u);
            if (e->tile_x == tx && e->tile_z == tz) {
                float ax = rdf32(ctx, actor_ptr + 0x04u);
                float az = rdf32(ctx, actor_ptr + 0x0Cu);
                float dx = ax - e->wx;
                float dz = az - e->wz;
                if (dx * dx + dz * dz > 0.15f * 0.15f) {
                    uint32_t cur_f = rd32(ctx, FE_FRAME_COUNTER_ADDR);
                    if (g_snap_warn_unit != drawn_u || (cur_f - g_snap_warn_frame) > 60u) {
                        g_snap_warn_unit  = drawn_u;
                        g_snap_warn_frame = cur_f;
                        fe5e_trace_json(
                            FE5E_CAT_MOVE, "actor_pos_snap_detected",
                            "\"unit\":\"0x%08X\",\"actor\":[%.2f,%.2f],\"fpos\":[%.2f,%.2f],\"tile\":[%d,%d],\"pending\":%d",
                            drawn_u, ax, az, e->wx, e->wz, (int)tx, (int)tz,
                            e->has_pending_undo ? 1 : 0
                        );
                    }
                }
            }
        }
    }

    bool draw_ghost_sprite = (g_ghost.active && drawn_u == g_ghost.unit_ptr);
    bool draw_prep_sprite  = (!draw_ghost_sprite && g_prep_pick_unit != 0u &&
                              drawn_u == g_prep_pick_unit && fm_is_in_battle_prep(ctx));
    bool draw_sep_sprite   = (!draw_ghost_sprite && !draw_prep_sprite &&
                              g_sep.active && drawn_u == g_sep.partner_unit);
    if ((!draw_ghost_sprite && !draw_prep_sprite && !draw_sep_sprite) || !orig_draw_fn) return;
    if (!ensure_scratch_buf(ctx)) return;

    uint32_t shadow_actor = g_scratch_buf + 0x100u; /* 0x40 bytes inside 512-byte scratch */
    if (!fm_writable(ctx, shadow_actor, 0x40u)) return;

    float sx_w = g_ghost.ghost_x;
    float sz_w = g_ghost.ghost_z;
    float face_deg = g_ghost.facing_deg;
    bool  is_moving = g_ghost.is_moving;
    bool  blocked   = g_ghost.overlap_blocked;
    if (draw_prep_sprite) {
        uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
        uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
        if (cursor < 0x00100000u) return;
        sx_w      = rdf32(ctx, cursor + 0x04u);
        sz_w      = rdf32(ctx, cursor + 0x08u);
        face_deg  = fe5e_camera_get_unit_facing_deg(drawn_u);
        is_moving = true;
        blocked   = !g_prep_drop_valid;
    } else if (draw_sep_sprite) {
        sx_w      = g_sep.drop_wx;
        sz_w      = g_sep.drop_wz;
        float fdx = g_sep.drop_wx - g_sep.lead_wx;
        float fdz = g_sep.drop_wz - g_sep.lead_wz;
        face_deg  = (fdx * fdx + fdz * fdz > 1e-4f)
                  ? (atan2f(fdx, -fdz) * (180.0f / 3.14159265f))
                  : fe5e_camera_get_unit_facing_deg(drawn_u);
        is_moving = true;
        blocked   = !g_sep.valid;
    }

    /* Copy live MapActor fields cleanly so every internal pointer & flag matches */
    for (uint32_t off = 0u; off < 0x40u; off += 4u) {
        wr32(ctx, shadow_actor + off, rd32(ctx, actor_ptr + off));
    }

    float gy = sample_map_height(ctx, sx_w, sz_w, true);
    wrf32(ctx, shadow_actor + 0x04u, sx_w);
    wrf32(ctx, shadow_actor + 0x08u, gy);
    wrf32(ctx, shadow_actor + 0x0Cu, sz_w);
    wrf32(ctx, shadow_actor + 0x10u, 0.0f);
    wrf32(ctx, shadow_actor + 0x14u, 0.0f);
    wrf32(ctx, shadow_actor + 0x18u, 0.0f);

    /* Camera-relative crisp cardinal walking direction (2=West, 3=East, 4=South, 5=North) */
    float cam_yaw = fe5e_camera_get_yaw_deg();
    float rel_deg = fe5e_cam_wrap_deg(face_deg - cam_yaw);
    int card = fe5e_cam_rel_deg_to_cardinal_idle_anim(rel_deg);
    int anim_id = (card == FE5E_ANIM_IDLE_SOUTH) ? FE5E_ANIM_SOUTH : card;
    uint32_t raw_frame = rd32(ctx, FE_FRAME_COUNTER_ADDR);
    uint32_t frame_cnt = is_moving ? raw_frame : (raw_frame >> 1);

    wr8(ctx, shadow_actor + 0x1Cu, (uint8_t)(int8_t)anim_id);
    wr32(ctx, shadow_actor + 0x20u, frame_cnt);
    /* Bit 0x02 (is_moving) suppresses duplicate HP bars/icons & enables full stride! */
    wr32(ctx, shadow_actor + 0x24u, rd32(ctx, actor_ptr + 0x24u) | 0x02u);
    /* Authentic translucent ghost alpha (slightly dimmer if blocked by overlap/out-of-zone) */
    wr8(ctx, shadow_actor + 0x2Eu, blocked ? 0x78u : 0xB0u);
    wr8(ctx, shadow_actor + 0x2Fu, 0xFFu);

    if (draw_ghost_sprite && !g_ghost_logged_once) {
        g_ghost_logged_once = true;
        fe5e_trace_json(
            FE5E_CAT_MOVE, "ghost_draw",
            "\"unit\":\"0x%08X\",\"shadow\":\"0x%08X\",\"gx\":%.2f,\"gy\":%.2f,\"gz\":%.2f,\"anim\":%d,\"moving\":%d",
            g_ghost.unit_ptr, shadow_actor, sx_w, gy, sz_w,
            anim_id, is_moving ? 1 : 0
        );
    }

    fm_call_guest(ctx, 0x003D0E7Cu, orig_draw_fn, shadow_actor, render_ptr, 0u, 0u);
}

/* ============================================================================
 * Public Bridges Called by Initiative, Action & Reaction Subsystems
 * ============================================================================ */

static void fm_danger_caches_invalidate(void);

void fe5e_free_move_on_map_start(void) {
    fe5e_fpos_reset(&g_fpos);
    fe5e_ghost_reset(&g_ghost);
    memset(&g_walk, 0, sizeof(g_walk));
    fm_danger_caches_invalidate();
    g_prep_pick_unit  = 0u;
    g_prep_drop_valid = false;
    memset(&g_sep, 0, sizeof(g_sep));
    memset(&g_sep_pending, 0, sizeof(g_sep_pending));
    g_prep_zone_snap.deploy_ptr = 0u;
    g_prep_zone_snap.n_zone     = 0;
    g_sortie_hook.active        = false;
    g_last_ghost_ms        = 0;
    g_ghost_age_frames     = 0;
    g_last_terrain_tx      = -1;
    g_last_terrain_tz      = -1;
    g_brackets_restore.active = false;
    g_glove_restore.active    = false;
    memset(&g_render_restore, 0, sizeof(g_render_restore));
    g_ghost_logged_once    = false;
    g_last_cursor_ms       = 0;
    g_idle_active_frame       = 0u;
    g_idle_hovered_unit       = 0u;
    g_idle_force_card_refresh = false;
    g_last_grid_repair_frame  = 0u;
    g_last_l_cycle_unit       = 0u;
    g_last_l_cycle_frame      = 0u;
    g_idle_last_terrain_tx    = -1;
    g_idle_last_terrain_tz    = -1;
    g_snap_warn_unit       = 0u;
    g_snap_warn_frame      = 0u;
    g_calcpos_log_unit     = 0u;
    memset(&g_select_restore, 0, sizeof(g_select_restore));
    memset(&g_danger_restore, 0, sizeof(g_danger_restore));
    memset(&g_jump_post, 0, sizeof(g_jump_post));
    g_bg3_y_menu_unit       = 0u;
    g_bg3_menu_opened_via_y = false;
    g_bg3_cancel_to_idle    = false;
    g_bg3_force_open_menu   = false;
    g_bg3_restore_cursor    = false;
}

void fe5e_free_move_request_y_menu(uint32_t unit_ptr) {
    g_bg3_y_menu_unit       = unit_ptr;
    g_bg3_menu_opened_via_y = (unit_ptr >= 0x00100000u);
    g_bg3_cancel_to_idle    = false;
    g_bg3_force_open_menu   = false;
}

void fe5e_free_move_on_cmd_menu_cancel(void) {
    if (g_bg3_menu_opened_via_y) {
        g_bg3_cancel_to_idle    = true;
        g_bg3_menu_opened_via_y = false;
    }
}

void fe5e_free_move_clear_y_menu_state(void) {
    g_bg3_y_menu_unit       = 0u;
    g_bg3_menu_opened_via_y = false;
    g_bg3_cancel_to_idle    = false;
    g_bg3_force_open_menu   = false;
}

uint32_t fe5e_free_move_find_unit_at_cursor_now(Context *ctx) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_movement) return 0u;
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
    if (cursor < 0x00100000u) return 0u;
    float cx = rdf32(ctx, cursor + 0x04u);
    float cz = rdf32(ctx, cursor + 0x08u);
    return fm_find_unit_at_cursor(ctx, cx, cz, FE5E_CURSOR_HOVER_RADIUS);
}

void fe5e_free_move_init(void) {
    fe5e_free_move_on_map_start();
    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_MOVE, "Pillar 3 Free Movement initialized (steerable ghost + curved ribbon + meters)");
}

bool fe5e_free_move_is_ghost_active(void) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    return cfg && cfg->enable_free_movement && g_ghost.active;
}

uint32_t fe5e_free_move_get_hovered_unit(void) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    return (cfg && cfg->enable_free_movement && !g_ghost.active) ? g_idle_hovered_unit : 0u;
}

static int fm_copy_trail_pts_resampled(
    const Fe5eTrailPoint *src,
    int src_n,
    Fe5eVec2 *out_pts,
    int max_pts
) {
    if (!src || src_n <= 0 || !out_pts || max_pts <= 0) return 0;
    if (src_n <= max_pts) {
        for (int i = 0; i < src_n; ++i) {
            out_pts[i].x = src[i].x;
            out_pts[i].z = src[i].z;
        }
        return src_n;
    }
    if (max_pts == 1) {
        out_pts[0].x = src[src_n - 1].x;
        out_pts[0].z = src[src_n - 1].z;
        return 1;
    }
    /* Uniform endpoint-preserving decimation so long trails NEVER lose their tail! */
    for (int i = 0; i < max_pts; ++i) {
        int idx = (int)(((int64_t)i * (int64_t)(src_n - 1)) / (int64_t)(max_pts - 1));
        out_pts[i].x = src[idx].x;
        out_pts[i].z = src[idx].z;
    }
    return max_pts;
}

/* Feeds the live smooth curved ghost trail straight into fe5e_reaction_hooks.c! */
int fe5e_free_move_get_preview_trail(uint32_t *out_unit, Fe5eVec2 *out_pts, int max_pts) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_movement || !g_ghost.active) return 0;
    if (out_unit) *out_unit = g_ghost.unit_ptr;
    if (!out_pts || max_pts <= 0) return g_ghost.num_pts;
    return fm_copy_trail_pts_resampled(g_ghost.pts, g_ghost.num_pts, out_pts, max_pts);
}

bool fe5e_free_move_get_ghost_hud(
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
) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_movement || !g_ghost.active) return false;
    if (out_unit)     *out_unit     = g_ghost.unit_ptr;
    if (out_wx)       *out_wx       = g_ghost.ghost_x;
    if (out_wy)       *out_wy       = sample_map_height(ctx, g_ghost.ghost_x, g_ghost.ghost_z, true);
    if (out_wz)       *out_wz       = g_ghost.ghost_z;
    if (out_rem_m)    *out_rem_m    = fe5e_units_to_meters(fe5e_ghost_remaining_units(&g_ghost));
    if (out_budget_m) *out_budget_m = fe5e_units_to_meters(g_ghost.budget_units);
    if (out_diff)     *out_diff     = g_ghost.on_difficult_terrain;
    if (out_leash)    *out_leash    = g_ghost.at_leash_limit;
    if (out_overlap)  *out_overlap  = g_ghost.overlap_blocked;
    return true;
}

/* Exported ground-layer height query for BG3 High/Low Ground elevation checks
 * (always samples walkable terrain ground layer when present so fliers do NOT get
 * a permanent free +2 over flat plains, only when perched on elevated terrain!). */
float fe5e_free_move_sample_ground_y(Context *ctx, float wx, float wz) {
    return sample_map_height(ctx, wx, wz, true);
}

/* Authoritative world position query for reactions, threatened checks, and HUD */
bool fe5e_free_move_get_unit_world_pos(Context *ctx, uint32_t unit_ptr, float *out_wx, float *out_wz) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_movement || unit_ptr < 0x00100000u) return false;
    int8_t tx = (int8_t)rd8(ctx, unit_ptr + 0x90u);
    int8_t tz = (int8_t)rd8(ctx, unit_ptr + 0x91u);
    fe5e_fpos_sync_or_get(&g_fpos, unit_ptr, tx, tz, out_wx, out_wz);
    return true;
}

/* Temporarily place or restore a unit's visual MapActor & continuous g_fpos without mutating
 * logical Unit+0x90/+0x91 or MapInfo+0x52 occupancy (used during Overworld Map-Battle OAs).
 * Leaf-safe (no nested f_002F729C guest calls): preserves Awakening's ±0.25u Pair-Up
 * Lead/Backline visual offsets directly when Unit+0x94 & 0x02 is set. */
void fe5e_free_move_set_visual_world_pos(Context *ctx, uint32_t unit_ptr, float wx, float wz) {
    if (unit_ptr < 0x00100000u) return;
    int8_t tx = (int8_t)rd8(ctx, unit_ptr + 0x90u);
    int8_t tz = (int8_t)rd8(ctx, unit_ptr + 0x91u);
    bool is_pair_lead = ((rd32(ctx, unit_ptr + 0x94u) & 2u) != 0u);
    uint32_t partner  = is_pair_lead ? rd32(ctx, unit_ptr + 0x70u) : 0u;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (cfg && cfg->enable_free_movement) {
        fe5e_fpos_set(&g_fpos, unit_ptr, wx, wz, tx, tz);
        if (partner >= 0x00100000u) {
            fe5e_fpos_set(&g_fpos, partner, wx, wz, tx, tz);
        }
    }
    uint32_t actor = rd32(ctx, unit_ptr + 0x7Cu);
    if (is_pair_lead && partner >= 0x00100000u) {
        float lx = wx + 0.25f;
        float lz = wz + 0.25f;
        float ly = sample_map_height(ctx, lx, lz, true);
        if (actor >= 0x00100000u && fm_writable(ctx, actor + 0x04u, 12u)) {
            wrf32(ctx, actor + 0x04u, lx);
            wrf32(ctx, actor + 0x08u, ly);
            wrf32(ctx, actor + 0x0Cu, lz);
        }
        uint32_t p_actor = rd32(ctx, partner + 0x7Cu);
        if (p_actor >= 0x00100000u && fm_writable(ctx, p_actor + 0x04u, 12u)) {
            float px = wx - 0.25f;
            float pz = wz - 0.25f;
            float py = sample_map_height(ctx, px, pz, true);
            wrf32(ctx, p_actor + 0x04u, px);
            wrf32(ctx, p_actor + 0x08u, py);
            wrf32(ctx, p_actor + 0x0Cu, pz);
        }
    } else if (actor >= 0x00100000u && fm_writable(ctx, actor + 0x04u, 12u)) {
        float wy = sample_map_height(ctx, wx, wz, true);
        wrf32(ctx, actor + 0x04u, wx);
        wrf32(ctx, actor + 0x08u, wy);
        wrf32(ctx, actor + 0x0Cu, wz);
    }
}

/*
 * Called from f_00177ED4 (MapSeqHuman::OnConfirmTile) when the player presses A while steering
 * the free ghost! Prepares Awakening's MapMove & cursor for a guaranteed clean transition to
 * Label 0x0B (smooth walk -> Unit Command Menu) and arms g_walk with our curved trail.
 *
 * Returns:
 *   0 = not in free-move ghost mode (let vanilla f_00177ED4 run untouched)
 *   1 = blocked (e.g. overlapping another unit's body disc -> caller should return 1 immediately)
 *   2 = ready (MapMove & cursor prepped -> caller lets __orig_f_00177ED4 proceed cleanly!)
 */
int fe5e_free_move_prepare_confirm(Context *ctx, uint32_t unit_ptr) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_movement || !g_ghost.active || g_ghost.unit_ptr != unit_ptr) {
        return 0;
    }

    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u) return 0;

    /* Block confirm if overlapping another unit's body disc (stay smoothly in Move mode!) */
    Fe5eMoveObstacle obs[128];
    int n_obs = collect_live_obstacles(ctx, unit_ptr, 0u, obs, 128);
    if (!fe5e_ghost_is_position_clear(&g_ghost, obs, n_obs)) {
        g_ghost.overlap_blocked = true;
        return 1;
    }

    int8_t start_tx = (int8_t)rd8(ctx, unit_ptr + 0x90u);
    int8_t start_tz = (int8_t)rd8(ctx, unit_ptr + 0x91u);
    float arc_len = fe5e_ghost_total_arc_len(&g_ghost);

    int dest_tx = (int)start_tx;
    int dest_tz = (int)start_tz;

    /* If the unit actually moved (> 0.05u), choose logical MapInfo+0x52 integer tile:
     * prefer (floor(gx), floor(gz)); if occupied by another unit whose body disc doesn't
     * overlap ours, pick nearest free walkable neighbor!
     * If standing still (arc_len <= 0.05u), KEEP (start_tx, start_tz) so standing in place
     * NEVER shifts the logical tile or synthesizes a fake 1-tile MapMove step! */
    if (arc_len > 0.05f) {
        FmTerrainQueryCtx tq;
        init_terrain_query_ctx(ctx, unit_ptr, &tq);

        int8_t chosen_tx = start_tx, chosen_tz = start_tz;
        if (!fm_pick_free_logical_tile(ctx, mi, unit_ptr, &tq, g_ghost.ghost_x, g_ghost.ghost_z,
                                       &chosen_tx, &chosen_tz)) {
            /* No free occupancy slot nearby -> cannot stop here */
            g_ghost.overlap_blocked = true;
            return 1;
        }
        dest_tx = (int)chosen_tx;
        dest_tz = (int)chosen_tz;
    }

    /* Populate MapMove (*(MapInfo + 0x04)) with a valid short cardinal step list from
     * (start_tx, start_tz) -> (dest_tx, dest_tz) so f_00177ED4 & f_002EAB40 spawn ProcMoveCommon! */
    uint32_t map_move = rd32(ctx, mi + 0x04u);
    if (map_move >= 0x00100000u && fm_writable(ctx, map_move, 0x8Cu)) {
        int idx = 0;
        int cx = (int)start_tx;
        int cz = (int)start_tz;
        while (cx != dest_tx && idx < 60) {
            wr8(ctx, map_move + (uint32_t)idx, (dest_tx > cx) ? 0x02u : 0x01u);
            cx += (dest_tx > cx) ? 1 : -1;
            idx++;
        }
        while (cz != dest_tz && idx < 60) {
            wr8(ctx, map_move + (uint32_t)idx, (dest_tz > cz) ? 0x04u : 0x08u);
            cz += (dest_tz > cz) ? 1 : -1;
            idx++;
        }
        /* Same integer tile, but continuous off-grid move > 0.05u -> insert 0x20 hop so ProcMoveCommon animates! */
        if (idx == 0 && arc_len > 0.05f) {
            wr8(ctx, map_move + 0u, 0x20u);
            idx = 1;
        }
        wr8(ctx, map_move + (uint32_t)idx, 0x80u);
        wr8(ctx, map_move + 0x81u, (uint8_t)start_tx);
        wr8(ctx, map_move + 0x82u, (uint8_t)start_tz);
        wr8(ctx, map_move + 0x83u, (uint8_t)dest_tx);
        wr8(ctx, map_move + 0x84u, (uint8_t)dest_tz);
        wr8(ctx, map_move + 0x85u, (uint8_t)dest_tx);
        wr8(ctx, map_move + 0x86u, (uint8_t)dest_tz);
        wr8(ctx, map_move + 0x88u, 0u);

        /* Mirror step list + start coords into MapMind so Label 0x1C (BG3 direct commit-on-move)
         * drives MapSeqMind::MoveActor (f_001608E0 -> ProcMoveCommon) cleanly without Label 0x0B! */
        uint32_t mind = rd32(ctx, mi + 0x0Cu);
        if (mind >= 0x00100000u && fm_writable(ctx, mind, 0x54u)) {
            wr8(ctx, mind + 0x02u, (uint8_t)start_tx);
            wr8(ctx, mind + 0x03u, (uint8_t)start_tz);
            for (int k = 0; k <= idx && k < 62; ++k) {
                wr8(ctx, mind + 0x12u + (uint32_t)k, rd8(ctx, map_move + (uint32_t)k));
            }
        }
    }

    /* Guarantee Awakening's legacy BFS map (*(mi+0x80C)) accepts diagonal Euclidean destinations! */
    uint32_t map_range = rd32(ctx, mi + 0x00u);
    if (map_range >= 0x00100000u) {
        uint32_t cost_grid = rd32(ctx, map_range + 0x80Cu);
        if (cost_grid >= 0x00100000u) {
            uint32_t cell_addr = cost_grid + (uint32_t)(dest_tx | (dest_tz << 5));
            if ((int8_t)rd8(ctx, cell_addr) < 0) {
                wr8(ctx, cell_addr, 0u);
            }
        }
    }

    /* Sync cursor integer target so f_00177ED4 reads our exact (dest_tx, dest_tz) */
    uint32_t cursor = rd32(ctx, mi + 0x18u);
    if (cursor >= 0x00100000u) {
        wrf32(ctx, cursor + 0x14u, (float)dest_tx + 0.5f);
        wrf32(ctx, cursor + 0x18u, (float)dest_tz + 0.5f);
    }

    /* Record pending continuous position (reverts cleanly on Command Menu B-cancel!) */
    fe5e_fpos_begin_pending_move(
        &g_fpos, unit_ptr,
        g_ghost.start_x, g_ghost.start_z, start_tx, start_tz,
        g_ghost.ghost_x, g_ghost.ghost_z, (int8_t)dest_tx, (int8_t)dest_tz
    );
    uint32_t pair_p = ((rd32(ctx, unit_ptr + 0x94u) & 2u) != 0u) ? rd32(ctx, unit_ptr + 0x70u) : 0u;
    if (pair_p >= 0x00100000u) {
        fe5e_fpos_copy(&g_fpos, unit_ptr, pair_p);
    }

    /* Arm smooth curved walk playback for ProcMoveCommon::Tick & MapSeqMind::Dispatch! */
    memset(&g_walk, 0, sizeof(g_walk));
    g_walk.armed         = true;
    g_walk.animating     = false;
    g_walk.walk_finished = (arc_len <= 0.05f);
    g_walk.unit_ptr      = unit_ptr;
    g_walk.partner_ptr   = pair_p;
    g_walk.total_arc     = arc_len;
    g_walk.spent_units   = g_ghost.spent_units;
    g_walk.dest_tx       = (int8_t)dest_tx;
    g_walk.dest_tz       = (int8_t)dest_tz;
    g_walk.trail         = g_ghost;

    /* End live ghost preview (unit is about to walk!) */
    g_ghost.active = false;
    fe5e_trace_json(
        FE5E_CAT_MOVE, "free_move_confirm",
        "\"unit\":\"0x%08X\",\"sx\":%.2f,\"sz\":%.2f,\"gx\":%.2f,\"gz\":%.2f,\"dest_t\":[%d,%d],\"arc\":%.2f,\"spent\":%.2f",
        unit_ptr, g_walk.trail.start_x, g_walk.trail.start_z,
        g_walk.trail.ghost_x, g_walk.trail.ghost_z,
        dest_tx, dest_tz, arc_len, g_walk.spent_units
    );
    return 2;
}

/*
 * Keep Paired-Up Lead & Partner continuous coordinates 100% locked together across
 * Switch (f_001DB77C / f_0015F368) and Pair Up (mind_id == 0x10) so swapping lead
 * NEVER sees a stale partner tile and NEVER snaps the pair back to the grid!
 */
void fe5e_free_move_on_pair_switch(Context *ctx, uint32_t old_lead, uint32_t new_lead) {
    if (old_lead < 0x00100000u || new_lead < 0x00100000u || old_lead == new_lead) return;
    int8_t tx = (int8_t)rd8(ctx, old_lead + 0x90u);
    int8_t tz = (int8_t)rd8(ctx, old_lead + 0x91u);
    float wx = 0.0f, wz = 0.0f;
    fe5e_fpos_sync_or_get(&g_fpos, old_lead, tx, tz, &wx, &wz);
    fe5e_fpos_copy(&g_fpos, old_lead, new_lead);
    if (g_walk.armed && g_walk.unit_ptr == old_lead) {
        g_walk.unit_ptr    = new_lead;
        g_walk.partner_ptr = old_lead;
    }
}

/*
 * Called from f_0016040C (MapSeqMind::Dispatch) when a unit commits any command.
 * Commits the pending continuous world position and hands the exact curved trail +
 * continuous spent_units to Opportunity Attacks & Split Movement!
 */
bool fe5e_free_move_on_mind_dispatch(
    uint32_t unit_ptr,
    float *out_spent_units,
    Fe5eVec2 *out_pts,
    int *out_npts,
    int max_pts
) {
    fe5e_fpos_commit_pending(&g_fpos, unit_ptr);
    if (g_walk.armed && g_walk.unit_ptr == unit_ptr && g_walk.partner_ptr >= 0x00100000u) {
        fe5e_fpos_copy(&g_fpos, unit_ptr, g_walk.partner_ptr);
    }
    if (!g_walk.armed || g_walk.unit_ptr != unit_ptr) {
        return false;
    }

    if (out_spent_units) *out_spent_units = g_walk.spent_units;
    if (out_pts && out_npts && max_pts > 0) {
        *out_npts = fm_copy_trail_pts_resampled(g_walk.trail.pts, g_walk.trail.num_pts, out_pts, max_pts);
    }

    g_walk.armed = false;
    g_walk.animating = false;
    return true;
}

/* ============================================================================
 * Hook 1: f_00177850 — MapSeqHuman::TickMove
 * Replaces tile-snapping cursor movement with smooth analog Ghost Steering!
 * ============================================================================ */
/* Prepare an instant 0m in-place confirmation for [Y] Unit Command Menu without activating g_ghost
 * (eliminates the 1-frame translucent ghost / meter / ring flash when pressing Y!). */
static void fm_prepare_inplace_menu_confirm(Context *ctx, uint32_t mi, uint32_t u) {
    int8_t utx = (int8_t)rd8(ctx, u + 0x90u);
    int8_t utz = (int8_t)rd8(ctx, u + 0x91u);
    float swx = (float)utx + 0.5f, swz = (float)utz + 0.5f;
    fe5e_fpos_sync_or_get(&g_fpos, u, utx, utz, &swx, &swz);

    /* Save exact continuous position so B-cancel restores the cursor with zero tile-snap! */
    g_bg3_restore_cx = swx;
    g_bg3_restore_cz = swz;

    uint32_t map_move = rd32(ctx, mi + 0x04u);
    if (map_move >= 0x00100000u && fm_writable(ctx, map_move, 0x8Cu)) {
        wr8(ctx, map_move + 0x00u, 0x80u);
        wr8(ctx, map_move + 0x81u, (uint8_t)utx);
        wr8(ctx, map_move + 0x82u, (uint8_t)utz);
        wr8(ctx, map_move + 0x83u, (uint8_t)utx);
        wr8(ctx, map_move + 0x84u, (uint8_t)utz);
        wr8(ctx, map_move + 0x85u, (uint8_t)utx);
        wr8(ctx, map_move + 0x86u, (uint8_t)utz);
        wr8(ctx, map_move + 0x88u, 0u);
    }
    uint32_t map_range = rd32(ctx, mi + 0x00u);
    if (map_range >= 0x00100000u) {
        uint32_t cost_grid = rd32(ctx, map_range + 0x80Cu);
        if (cost_grid >= 0x00100000u && utx >= 0 && utx < 32 && utz >= 0 && utz < 32) {
            uint32_t cell_addr = cost_grid + (uint32_t)((int)utx | ((int)utz << 5));
            if ((int8_t)rd8(ctx, cell_addr) < 0) {
                wr8(ctx, cell_addr, 0u);
            }
        }
    }
    uint32_t map_render = rd32(ctx, mi + 0x20u);
    if (map_render >= 0x00100000u) {
        uint32_t range_ov = rd32(ctx, map_render + 0x0Cu);
        if (range_ov >= 0x00100000u) {
            fm_call_guest(ctx, 0x002DC7B0u, f_002DC7B0, range_ov, 0u, 0u, 0u);
        }
    }
    uint32_t cursor = rd32(ctx, mi + 0x18u);
    if (cursor >= 0x00100000u) {
        wrf32(ctx, cursor + 0x14u, (float)utx + 0.5f);
        wrf32(ctx, cursor + 0x18u, (float)utz + 0.5f);
    }

    uint32_t pair_p = ((rd32(ctx, u + 0x94u) & 2u) != 0u) ? rd32(ctx, u + 0x70u) : 0u;
    memset(&g_walk, 0, sizeof(g_walk));
    g_walk.armed         = true;
    g_walk.animating     = false;
    g_walk.walk_finished = true;
    g_walk.unit_ptr      = u;
    g_walk.partner_ptr   = pair_p;
    g_walk.total_arc     = 0.0f;
    g_walk.spent_units   = 0.0f;
    g_walk.dest_tx       = utx;
    g_walk.dest_tz       = utz;
    g_ghost.active       = false;
}

void f_00177850(Context *ctx) {
    if (ctx->r[15] == 0x00177850u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_movement) {
            uint32_t human = ctx->r[0];
            uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
            if (ms >= 0x00100000u &&
                fm_call_guest(ctx, 0x002DBDD0u, f_002DBDD0, ms, 0u, 0u, 0u) != 0u) {
                g_ghost.active = false;
                ctx->r[0]  = human;
                ctx->r[15] = 0x002DBC98u;
                recomp_call(ctx);
                return;
            }

            uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
            uint32_t mind = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x0Cu) : 0u;
            uint32_t u = (mind >= 0x00100000u)
                       ? fm_call_guest(ctx, 0x002EBEC8u, f_002EBEC8, mind, 0u, 0u, 0u)
                       : 0u;

            if (u >= 0x00100000u && get_unit_faction(ctx, u) == 0u) {
                /* If player pressed B to close a [Y]-opened Unit Command Menu, drop straight back to Idle
                 * with ZERO ghost activation and restore exact continuous cursor position! */
                if (g_bg3_cancel_to_idle) {
                    g_bg3_cancel_to_idle = false;
                    g_ghost.active       = false;
                    g_walk.armed         = false;
                    g_walk.animating     = false;
                    g_bg3_restore_cursor = true;
                    ctx->r[0]  = human;
                    ctx->r[15] = 0x002DBC98u;
                    recomp_call(ctx);
                    return;
                }

                /* [Y] shortcut from Idle -> open Unit Command Menu IMMEDIATELY on frame 0 with ZERO ghost flash! */
                if (g_bg3_y_menu_unit == u) {
                    g_bg3_y_menu_unit = 0u;
                    fm_prepare_inplace_menu_confirm(ctx, mi, u);
                    g_bg3_force_open_menu = true;
                    ctx->r[0]  = human;
                    ctx->r[15] = 0x00177ED4u;
                    f_00177ED4(ctx);
                    return;
                }

                int64_t now_ms = fm_now_ms();

                /* Initialize or re-enter Ghost Move mode (including after B-cancel from Command Menu!) */
                if (!g_ghost.active || g_ghost.unit_ptr != u) {
                    /* If returning from a canceled Command Menu, revert pending continuous position! */
                    float rwx = 0.0f, rwz = 0.0f;
                    if (fe5e_fpos_revert_pending(&g_fpos, u, &rwx, &rwz)) {
                        g_walk.armed = false;
                        g_walk.animating = false;
                        uint32_t actor = rd32(ctx, u + 0x7Cu);
                        if (actor >= 0x00100000u) {
                            wrf32(ctx, actor + 0x04u, rwx);
                            wrf32(ctx, actor + 0x08u, sample_map_height(ctx, rwx, rwz, true));
                            wrf32(ctx, actor + 0x0Cu, rwz);
                        }
                    }

                    int8_t utx = (int8_t)rd8(ctx, u + 0x90u);
                    int8_t utz = (int8_t)rd8(ctx, u + 0x91u);
                    float swx = 0.0f, swz = 0.0f;
                    fe5e_fpos_sync_or_get(&g_fpos, u, utx, utz, &swx, &swz);

                    float budget = fe5e_actions_get_remaining_mov_f(ctx, u);
                    float init_face = fe5e_camera_get_unit_facing_deg(u);
                    fe5e_ghost_begin(&g_ghost, u, swx, swz, budget, init_face);
                    g_last_ghost_ms    = now_ms;
                    g_ghost_age_frames = 0;
                    g_last_terrain_tx  = -1;
                    g_last_terrain_tz  = -1;

                    /* Hide Awakening's rigid blue tile-grid range overlay while in Free Move! */
                    uint32_t map_render = rd32(ctx, mi + 0x20u);
                    if (map_render >= 0x00100000u) {
                        uint32_t range_ov = rd32(ctx, map_render + 0x0Cu);
                        if (range_ov >= 0x00100000u) {
                            fm_call_guest(ctx, 0x002DC7B0u, f_002DC7B0, range_ov, 0u, 0u, 0u);
                        }
                    }
                    /* Native yield-safe tail-call to f_002EB31C so RomFS portrait reads (EXIT_SVC)
                     * NEVER get swallowed by fm_call_guest! */
                    ctx->r[0]  = u;
                    ctx->r[1]  = 0u;
                    ctx->r[15] = 0x002EB31Cu;
                    f_002EB31C(ctx);
                    return;
                }

                float dt = (g_last_ghost_ms > 0)
                         ? (float)(now_ms - g_last_ghost_ms) * 0.001f
                         : (1.0f / 60.0f);
                g_last_ghost_ms = now_ms;

                /* Read Left Analog Stick (or D-Pad fallback) & rotate by 360° Free Cam yaw! */
                uint32_t pad = rd32(ctx, FE_INPUT_PAD_PTR_ADDR);
                float lx = 0.0f, ly = 0.0f;
                uint32_t just_pressed = 0u;
                if (pad >= 0x00100000u) {
                    lx = rdf32(ctx, pad + 0x00u);
                    ly = rdf32(ctx, pad + 0x04u);
                    uint32_t held = rd32(ctx, pad + 0x08u);
                    just_pressed  = rd32(ctx, pad + 0x10u);
                    if (fabsf(lx) < 0.08f && fabsf(ly) < 0.08f && (held & 0xF0u) != 0u) {
                        if (held & 0x10u) lx += 1.0f; /* Right */
                        if (held & 0x20u) lx -= 1.0f; /* Left */
                        if (held & 0x40u) ly += 1.0f; /* Up */
                        if (held & 0x80u) ly -= 1.0f; /* Down */
                    }
                }

                float cam_yaw = fe5e_camera_get_yaw_deg();
                float rlx = 0.0f, rly = 0.0f;
                fe5e_cam_rotate_stick(lx, ly, cam_yaw, &rlx, &rly);
                /* Awakening stick +ly = North (-Z), +lx = East (+X) */
                float world_ix =  rlx;
                float world_iz = -rly;

                float min_x = (float)rd8(ctx, mi + 0x4Eu);
                float min_z = (float)rd8(ctx, mi + 0x4Fu);
                float max_x = (float)rd8(ctx, mi + 0x50u);
                float max_z = (float)rd8(ctx, mi + 0x51u);

                FmTerrainQueryCtx tq;
                init_terrain_query_ctx(ctx, u, &tq);
                Fe5eMoveObstacle obs[128];
                int n_obs = collect_live_obstacles(ctx, u, 0u, obs, 128);

                fe5e_ghost_step(
                    &g_ghost, world_ix, world_iz, dt,
                    min_x, min_z, max_x, max_z,
                    fm_query_terrain_cost, &tq,
                    obs, n_obs
                );

                /* Smoothly follow ghost with Awakening's camera & keep cursor floats synced */
                uint32_t cam = rd32(ctx, mi + 0x14u);
                if (cam >= 0x00100000u) {
                    fm_call_guest_vfp(
                        ctx, 0x002CC4A8u, NULL, cam, 0u, 0u, 0u,
                        g_ghost.ghost_x, g_ghost.ghost_z, NULL, NULL, NULL
                    );
                }
                uint32_t cursor = rd32(ctx, mi + 0x18u);
                if (cursor >= 0x00100000u) {
                    wrf32(ctx, cursor + 0x04u, g_ghost.ghost_x);
                    wrf32(ctx, cursor + 0x08u, g_ghost.ghost_z);
                    wrf32(ctx, cursor + 0x0Cu, g_ghost.ghost_x);
                    wrf32(ctx, cursor + 0x10u, g_ghost.ghost_z);
                    wrf32(ctx, cursor + 0x14u, g_ghost.ghost_x);
                    wrf32(ctx, cursor + 0x18u, g_ghost.ghost_z);
                }

                /* Update Awakening's bottom-screen Terrain Boost card live whenever ghost crosses tiles! */
                int gtx = (int)floorf(g_ghost.ghost_x);
                int gtz = (int)floorf(g_ghost.ghost_z);
                if (gtx != g_last_terrain_tx || gtz != g_last_terrain_tz) {
                    g_last_terrain_tx = gtx;
                    g_last_terrain_tz = gtz;
                    fm_call_guest(ctx, 0x002DD294u, NULL, human, (uint32_t)gtx, (uint32_t)gtz, 0u);
                }

                /* Handle A (Confirm Move), Y (Open Unit Command Menu), B (Cancel), and X (Danger Zone)
                 * via native yield-safe tail-calls so RomFS portrait/menu/voice SVCs never get swallowed! */
                g_ghost_age_frames++;
                bool bg3_mode = (cfg->enable_5e_actions != 0 && cfg->bg3_direct_move != 0);
                if (bg3_mode && g_ghost_age_frames > 1 && (just_pressed & 0x800u) != 0u) {
                    /* Pressing Y while in Move Mode opens the Unit Command Menu cleanly on the unit (0m)! */
                    fm_prepare_inplace_menu_confirm(ctx, mi, u);
                    g_bg3_menu_opened_via_y = true;
                    g_bg3_force_open_menu   = true;
                    ctx->r[0]  = human;
                    ctx->r[15] = 0x00177ED4u;
                    f_00177ED4(ctx);
                    return;
                } else if (g_ghost_age_frames > 1 && (just_pressed & 1u) != 0u) {
                    /* In BG3 direct-move mode, A strictly commits movement (> 0.05u); Y opens the command menu! */
                    if (!bg3_mode || fe5e_ghost_total_arc_len(&g_ghost) > 0.05f) {
                        ctx->r[0]  = human;
                        ctx->r[15] = 0x00177ED4u;
                        f_00177ED4(ctx);
                        return;
                    }
                    ctx->r[15] = ctx->r[14];
                    return;
                } else if ((just_pressed & 2u) != 0u) {
                    g_ghost.active = false;
                    ctx->r[0]  = human;
                    ctx->r[15] = 0x002DBC98u;
                    recomp_call(ctx);
                    return;
                } else {
                    ctx->r[0]  = human;
                    ctx->r[15] = 0x002DC4F4u;
                    f_002DC4F4(ctx);
                    return;
                }
            }
        } else {
            g_ghost.active = false;
        }
    }
    __orig_f_00177850(ctx);
}

static void fm_get_live_unit_pos(Context *ctx, uint32_t u, float *out_wx, float *out_wz) {
    uint32_t pos_u = u;
    if ((rd32(ctx, u + 0x94u) & 4u) != 0u) {
        uint32_t lead = rd32(ctx, u + 0x70u);
        if (lead >= 0x00100000u) pos_u = lead;
    }
    if (g_walk.animating && (pos_u == g_walk.unit_ptr || pos_u == g_walk.partner_ptr)) {
        uint32_t actor = rd32(ctx, pos_u + 0x7Cu);
        if (actor >= 0x00100000u) {
            *out_wx = rdf32(ctx, actor + 0x04u);
            *out_wz = rdf32(ctx, actor + 0x0Cu);
            return;
        }
    }
    int8_t tx = (int8_t)rd8(ctx, pos_u + 0x90u);
    int8_t tz = (int8_t)rd8(ctx, pos_u + 0x91u);
    fe5e_fpos_sync_or_get(&g_fpos, pos_u, tx, tz, out_wx, out_wz);
}

static bool fm_unit_attack_range_euclid(Context *ctx, uint32_t u, float *out_min_r, float *out_max_r) {
    if (out_min_r) *out_min_r = 0.0f;
    if (out_max_r) *out_max_r = 0.0f;
    if (u < 0x00100000u) return false;
    int min_fe = 99;
    int max_fe = 0;
    for (int slot = 0; slot < 5; ++slot) {
        uint32_t slot_addr = u + 0xA0u + (uint32_t)slot * 4u;
        if ((rd32(ctx, slot_addr) & 0xFFFFu) == 0u) continue;
        uint32_t idata = fm_call_guest(ctx, 0x002F5594u, f_002F5594, slot_addr, 0u, 0u, 0u);
        if (idata >= 0x00100000u &&
            fm_call_guest(ctx, 0x002E6CC8u, f_002E6CC8, u, idata, 0u, 0u) != 0u) {
            uint8_t wtype = rd8(ctx, idata + 0x18u);
            if (wtype == 5u || wtype > 8u) continue; /* Exclude Staves (5) & consumables (9+); keep Monster Claws (8)! */
            int r_min = (int)rd8(ctx, idata + 0x23u);
            int r_max = (int)fm_call_guest(ctx, 0x002E6C94u, f_002E6C94, u, idata, 0u, 0u);
            if (r_min < 1) r_min = 1;
            if (r_max < r_min) r_max = r_min;
            if (r_min < min_fe) min_fe = r_min;
            if (r_max > max_fe) max_fe = r_max;
        }
    }
    if (max_fe <= 0) return false;
    if (out_max_r) *out_max_r = fe5e_fe_range_to_max_euclidean(max_fe);
    if (out_min_r) *out_min_r = (min_fe > 1) ? fe5e_fe_range_to_min_euclidean(min_fe) : 0.0f;
    return true;
}

static bool fm_player_has_action_left(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return false;
    uint8_t act = 1u;
    if (fe5e_actions_get_hud_state(ctx, u, &act, NULL, NULL, NULL, NULL, NULL, NULL)) {
        return act > 0u;
    }
    return true;
}

static void fm_player_action_flags(Context *ctx, uint32_t u, bool *out_act, bool *out_bns) {
    uint8_t act = 1u, bns = 1u;
    if (u >= 0x00100000u) {
        fe5e_actions_get_hud_state(ctx, u, &act, &bns, NULL, NULL, NULL, NULL, NULL);
    }
    if (out_act) *out_act = (act > 0u);
    if (out_bns) *out_bns = (bns > 0u);
}

static bool fm_unit_staff_range_euclid(
    Context *ctx,
    uint32_t u,
    bool allow_action_staff,
    bool allow_bonus_physic,
    float *out_max_r,
    int *out_max_fe_rng
) {
    if (out_max_r) *out_max_r = 0.0f;
    if (out_max_fe_rng) *out_max_fe_rng = 0;
    if (u < 0x00100000u || (!allow_action_staff && !allow_bonus_physic)) return false;

    int max_fe = 0;
    for (int slot = 0; slot < 5; ++slot) {
        uint32_t slot_addr = u + 0xA0u + (uint32_t)slot * 4u;
        uint16_t item_id   = (uint16_t)(rd32(ctx, slot_addr) & 0xFFFFu);
        if (item_id == 0u) continue;
        uint32_t idata = fm_call_guest(ctx, 0x002F5594u, f_002F5594, slot_addr, 0u, 0u, 0u);
        if (idata >= 0x00100000u && rd8(ctx, idata + 0x18u) == 5u &&
            fm_call_guest(ctx, 0x002E6CC8u, f_002E6CC8, u, idata, 1u, 0u) != 0u) {
            /* Respect 5e Action Economy: Physic (item_id 135) is a Bonus Action; other staves use Action */
            if (!allow_action_staff && item_id != 135u) continue;
            int r_max = (int)fm_call_guest(ctx, 0x002E6C94u, f_002E6C94, u, idata, 0u, 0u);
            if (r_max < 1) r_max = 1;
            if (r_max > max_fe) max_fe = r_max;
        }
    }
    if (max_fe <= 0) return false;
    if (out_max_fe_rng) *out_max_fe_rng = max_fe;
    if (out_max_r) *out_max_r = fe5e_fe_range_to_max_euclidean(max_fe);
    return true;
}

/* Draw a crisp 3D pulsing target-ready reticle (ring + 4 glowing cardinal lock ticks) under a unit */
static void draw_target_ready_indicator(
    Context *ctx,
    float wx,
    float wz,
    float pulse,
    bool is_heal
) {
    float r_in  = 0.37f + 0.018f * pulse;
    float r_out = 0.44f + 0.018f * pulse;
    uint8_t a_ring = (uint8_t)(0xC8 + (int)(pulse * 0x34));
    uint32_t ring_c = is_heal ? rgba_u32(0x44, 0xF8, 0x8E, a_ring)
                              : rgba_u32(0xFF, 0x3E, 0x4E, a_ring);
    uint32_t fill_c = is_heal ? rgba_u32(0x28, 0xE8, 0x74, 0x2A)
                              : rgba_u32(0xFF, 0x24, 0x36, 0x2A);
    draw_3d_ground_ring(ctx, wx, wz, r_in, r_out, 0.072f, 24, ring_c, fill_c);

    /* 4 bright cardinal reticle ticks extending outward so targetability pops instantaneously! */
    static const float dirs[4][2] = { { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f } };
    float t0 = r_out + 0.01f;
    float t1 = r_out + 0.14f + 0.025f * pulse;
    float hw = 0.036f;
    uint32_t tick_c = is_heal ? rgba_u32(0xA4, 0xFF, 0xC8, 0xF0)
                              : rgba_u32(0xFF, 0xA8, 0xA8, 0xF0);
    for (int d = 0; d < 4; ++d) {
        float dx = dirs[d][0], dz = dirs[d][1];
        float nx = -dz * hw,   nz = dx * hw;
        float x0 = wx + dx * t0, z0 = wz + dz * t0;
        float x1 = wx + dx * t1, z1 = wz + dz * t1;
        float y0 = sample_map_height(ctx, x0, z0, false) + 0.076f;
        float y1 = sample_map_height(ctx, x1, z1, false) + 0.076f;
        emit_3d_quad_fm(
            ctx,
            x0 - nx, y0, z0 - nz,
            x0 + nx, y0, z0 + nz,
            x1 - nx, y1, z1 - nz,
            x1 + nx, y1, z1 + nz,
            tick_c, tick_c, tick_c, tick_c
        );
    }
}

/* Highlight every enemy in weapon reach (crimson reticle) and every wounded ally in staff reach (emerald reticle)
 * directly from the acting unit's live standing or ghost position `(origin_x, origin_z)`! */
static void draw_in_range_target_indicators(
    Context *ctx,
    uint32_t actor_u,
    float origin_x,
    float origin_z,
    bool show_atk,
    bool show_staff,
    int staff_max_fe_rng,
    float pulse
) {
    if (actor_u < 0x00100000u || (!show_atk && !show_staff)) return;
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return;

    /* Pre-collect actor's equippable weapon [min, max] ranges so we match MapTarget::Build 100% */
    int w_min[5], w_max[5], n_wpn = 0;
    if (show_atk) {
        for (int s = 0; s < 5; ++s) {
            uint32_t slot_addr = actor_u + 0xA0u + (uint32_t)s * 4u;
            if ((rd32(ctx, slot_addr) & 0xFFFFu) == 0u) continue;
            uint32_t idata = fm_call_guest(ctx, 0x002F5594u, f_002F5594, slot_addr, 0u, 0u, 0u);
            if (idata >= 0x00100000u &&
                fm_call_guest(ctx, 0x002E6CC8u, f_002E6CC8, actor_u, idata, 0u, 0u) != 0u) {
                uint8_t wt = rd8(ctx, idata + 0x18u);
                if (wt == 5u || wt > 8u) continue;
                int rmin = (int)rd8(ctx, idata + 0x23u);
                int rmax = (int)fm_call_guest(ctx, 0x002E6C94u, f_002E6C94, actor_u, idata, 0u, 0u);
                if (rmin < 1) rmin = 1;
                if (rmax < rmin) rmax = rmin;
                w_min[n_wpn] = rmin;
                w_max[n_wpn] = rmax;
                n_wpn++;
            }
        }
    }

    uint8_t actor_fac = get_unit_faction(ctx, actor_u);
    int drawn = 0;

    for (uint32_t fac = 0u; fac < 3u && drawn < 12; ++fac) {
        uint32_t t = rd32(ctx, pool_base + fac * 0x0Cu);
        int guard = 0;
        while (t >= 0x00100000u && guard++ < 128 && drawn < 12) {
            if (t != actor_u) {
                uint32_t tfl = rd32(ctx, t + 0x94u);
                uint8_t  thp = rd8(ctx, t + 0x8Fu);
                if (thp > 0u && (tfl & (0xC0u | 0x20u | 0x04u)) == 0u) {
                    uint32_t tforce = rd32(ctx, t + 0x6Cu);
                    bool allied = (tforce >= 0x00100000u) &&
                                  (fm_call_guest(ctx, 0x002ECDF0u, f_002ECDF0, tforce, actor_fac, 0u, 0u) != 0u);

                    float twx = 0.0f, twz = 0.0f;
                    fm_get_live_unit_pos(ctx, t, &twx, &twz);
                    float d = hypotf(twx - origin_x, twz - origin_z);
                    int eff_d = fe5e_euclidean_to_fe_range(d);

                    if (!allied && n_wpn > 0) {
                        bool in_wpn_rng = false;
                        for (int wi = 0; wi < n_wpn; ++wi) {
                            if (eff_d >= w_min[wi] && eff_d <= w_max[wi]) {
                                in_wpn_rng = true;
                                break;
                            }
                        }
                        if (in_wpn_rng) {
                            draw_target_ready_indicator(ctx, twx, twz, pulse, false);
                            drawn++;
                        }
                    } else if (allied && show_staff && staff_max_fe_rng > 0 && eff_d <= staff_max_fe_rng) {
                        int max_hp = (int)fm_call_guest(ctx, 0x002F3AC0u, f_002F3AC0, t, 3u, 0u, 0u);
                        if (max_hp > 0 && (int)thp < max_hp) {
                            draw_target_ready_indicator(ctx, twx, twz, pulse, true);
                            drawn++;
                        }
                    }
                }
            }
            t = rd32(ctx, t + 0x0Cu);
        }
    }
}

static void draw_standing_attack_rings(
    Context *ctx,
    float wx,
    float wz,
    float min_r,
    float max_r,
    uint32_t outer_col,
    uint32_t fill_col
) {
    if (max_r <= 0.25f) return;
    int segs = (max_r >= 3.0f) ? 44 : 36;
    draw_3d_ground_ring(ctx, wx, wz, max_r - 0.055f, max_r + 0.020f, 0.052f, segs, outer_col, fill_col);
    if (min_r > 0.25f && min_r < max_r - 0.15f) {
        /* Inner minimum-range deadzone ring (e.g., Bows at min_range = 2 -> 1.50u) */
        draw_3d_ground_ring(
            ctx, wx, wz,
            min_r - 0.032f, min_r + 0.014f,
            0.050f, 32,
            rgba_u32(0xFF, 0x9C, 0x5A, 0x78),
            rgba_u32(0x00, 0x00, 0x00, 0x00)
        );
    }
}

/* ============================================================================
 * Hook 2: f_003F4914 — MapArrow::Draw
 * When our steerable free ghost is active, replaces Awakening's rigid 90-degree
 * tile arrow with:
 *   1. Subtle 3D Maximum-Range Ring + Max Attack Reach Ring around anchor
 *   2. Live Standing Attack Range Ring around the Ghost's current position
 *   3. Glowing curved Fire Emblem cyan arrow ribbon + arrowhead along the trail
 *   4. Subtle circular foot ring under the ghost (replaces square tile brackets)
 *   5. Authentic translucent marching ghost sprite with camera-relative facing!
 * ============================================================================ */
void f_003F4914(Context *ctx) {
    if (ctx->r[15] == 0x003F4914u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_movement && g_ghost.active) {
            uint32_t g2d = rd32(ctx, FE_TOP2D_TARGET_GLOBAL);
            uint32_t white_tex = (g2d >= 0x00100000u) ? rd32(ctx, g2d + 0x1Cu) : 0u;
            if (white_tex >= 0x00100000u) {
                int64_t now_ms = fm_now_ms();
                float pulse = 0.5f + 0.5f * sinf((float)(now_ms % 60000LL) * 0.008f);

                /* Check if current curved trail provokes any Opportunity Attack */
                uint32_t oa_reactors[8];
                bool has_oa_risk = (fe5e_reactions_preview_oa_threats(ctx, oa_reactors, 8) > 0);

                bool can_act = true, can_bns = true;
                fm_player_action_flags(ctx, g_ghost.unit_ptr, &can_act, &can_bns);
                float atk_min_r = 0.0f, atk_max_r = 0.0f;
                bool show_atk = can_act &&
                                fm_unit_attack_range_euclid(ctx, g_ghost.unit_ptr, &atk_min_r, &atk_max_r);
                float staff_max_r = 0.0f;
                int   staff_max_fe = 0;
                bool show_staff = fm_unit_staff_range_euclid(
                    ctx, g_ghost.unit_ptr, can_act, can_bns, &staff_max_r, &staff_max_fe
                );

                fm_call_guest(ctx, 0x002F50E4u, f_002F50E4, 0u, 0u, 0u, 0u); /* PushState */
                fm_call_guest(ctx, 0x002F501Cu, f_002F501C, 0u, 0u, 0u, 0u); /* BeginNewBatch */
                fm_call_guest(ctx, 0x002F4FF0u, f_002F4FF0, 0u, 0u, 0u, 0u); /* SetPass(0 = TOP_3D_WORLD) */
                fm_call_guest(ctx, 0x002F4FB0u, f_002F4FB0, 0u, 0u, 0u, 0u); /* SetLayer(0 = Ground 3D) */
                fm_call_guest(ctx, 0x002F4FC8u, f_002F4FC8, 0u, 0u, 0u, 0u); /* SetDepthTest(0 = OFF) */
                fm_call_guest(ctx, 0x002F4F84u, f_002F4F84, 1u, 0u, 0u, 0u); /* SetBlend(1 = ALPHA) */
                fm_call_guest(ctx, 0x002F4F9Cu, f_002F4F9C, white_tex, 0u, 0u, 0u);
                fm_call_guest(ctx, 0x002F4F4Cu, f_002F4F4C, 0u, 0u, 0u, 0u); /* CommitBatch */

                /* 1. Subtle 3D Maximum-Range Ring (+ Outer Max Attack / Heal Reach Ring!) around anchored start */
                if (g_ghost.budget_units > 0.25f) {
                    float R = g_ghost.budget_units;
                    uint32_t max_ring = rgba_u32(0x52, 0xB8, 0xFF, 0x78);
                    uint32_t max_fill = rgba_u32(0x28, 0x82, 0xE8, 0x16);
                    draw_3d_ground_ring(ctx, g_ghost.start_x, g_ghost.start_z, R - 0.055f, R + 0.025f, 0.045f, 44, max_ring, max_fill);

                    if (show_atk && atk_max_r > 0.25f) {
                        float R_atk = R + atk_max_r;
                        int segs = (R_atk >= 6.0f) ? 52 : 44;
                        draw_3d_ground_ring(
                            ctx, g_ghost.start_x, g_ghost.start_z,
                            R_atk - 0.055f, R_atk + 0.020f,
                            0.043f, segs,
                            rgba_u32(0xFF, 0x4E, 0x5E, 0x84),
                            rgba_u32(0x00, 0x00, 0x00, 0x00)
                        );
                    }
                    if (show_staff && staff_max_r > 0.25f) {
                        float R_stf = R + staff_max_r;
                        int segs = (R_stf >= 6.0f) ? 52 : 44;
                        draw_3d_ground_ring(
                            ctx, g_ghost.start_x, g_ghost.start_z,
                            R_stf - 0.055f, R_stf + 0.020f,
                            0.044f, segs,
                            rgba_u32(0x46, 0xF0, 0x8C, 0x8A),
                            rgba_u32(0x00, 0x00, 0x00, 0x00)
                        );
                    }
                }

                /* 2. Live Standing Attack & Healing Range Rings centered on the Ghost's current standing spot! */
                bool is_still = (fe5e_ghost_total_arc_len(&g_ghost) <= 0.05f || g_ghost.budget_units <= 0.25f);
                if (show_atk && atk_max_r > 0.25f) {
                    uint8_t a_out = is_still ? (uint8_t)(0xB8 + (int)(pulse * 0x24)) : 0xA4u;
                    uint32_t a_fill = is_still ? rgba_u32(0xFF, 0x36, 0x48, 0x16) : rgba_u32(0xFF, 0x36, 0x48, 0x0C);
                    draw_standing_attack_rings(
                        ctx, g_ghost.ghost_x, g_ghost.ghost_z,
                        atk_min_r, atk_max_r,
                        rgba_u32(0xFF, 0x44, 0x54, a_out),
                        a_fill
                    );
                }
                if (show_staff && staff_max_r > 0.25f) {
                    uint8_t s_out = is_still ? (uint8_t)(0xBA + (int)(pulse * 0x24)) : 0xA6u;
                    uint32_t s_fill = is_still ? rgba_u32(0x2E, 0xE6, 0x7A, 0x18) : rgba_u32(0x2E, 0xE6, 0x7A, 0x0C);
                    draw_standing_attack_rings(
                        ctx, g_ghost.ghost_x, g_ghost.ghost_z,
                        0.0f, staff_max_r,
                        rgba_u32(0x44, 0xF2, 0x88, s_out),
                        s_fill
                    );
                }

                /* 2b. Live In-Range Target Indicators (crimson lock on attackable enemies, emerald on wounded allies)! */
                draw_in_range_target_indicators(
                    ctx, g_ghost.unit_ptr,
                    g_ghost.ghost_x, g_ghost.ghost_z,
                    show_atk, show_staff, staff_max_fe,
                    pulse
                );

                /* 3. Glowing Curved Fire Emblem Cyan Arrow Ribbon + Arrowhead */
                draw_3d_curved_fe_ribbon(ctx, &g_ghost, now_ms, has_oa_risk);

                /* 3. Subtle Circular Foot Ring under the Ghost (replaces square tile brackets!) */
                uint32_t foot_ring, foot_fill;
                if (g_ghost.overlap_blocked) {
                    foot_ring = rgba_u32(0xFF, 0x44, 0x44, 0xE8);
                    foot_fill = rgba_u32(0xFF, 0x2A, 0x2A, 0x3A);
                } else if (g_ghost.at_leash_limit) {
                    foot_ring = rgba_u32(0xFF, 0xC8, 0x44, 0xE8);
                    foot_fill = rgba_u32(0xFF, 0xAA, 0x20, 0x34);
                } else {
                    uint8_t a_ring = (uint8_t)(0xBC + (int)(pulse * 0x38));
                    foot_ring = rgba_u32(0x98, 0xF4, 0xFF, a_ring);
                    foot_fill = rgba_u32(0x38, 0xCC, 0xFF, 0x2E);
                }
                float r_pulse = 0.015f * pulse;
                draw_3d_ground_ring(
                    ctx,
                    g_ghost.ghost_x, g_ghost.ghost_z,
                    0.33f + r_pulse, 0.40f + r_pulse,
                    0.07f, 24, foot_ring, foot_fill
                );

                /* Never call f_002F501C before PopState — f_002F501C begins a new uncommitted batch! */
                fm_call_guest(ctx, 0x002F4E70u, f_002F4E70, 0u, 0u, 0u, 0u); /* PopState */
            }

            /* Note: Translucent animated Ghost Sprite now renders cleanly via MapActor::Draw (f_003D0E7C)! */
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003F4914(ctx);
}

/* ============================================================================
 * Hooks 3 & 4: f_003F1808 (MapCursor::DrawBrackets) & f_003F2AC4 (DrawGlove)
 * Cleanly hide the blue square tile brackets & floating white glove ALWAYS in
 * Free Movement mode (replaced by our 3D terrain-hugging Circular Cursor in idle
 * browse and circular foot ring while steering the ghost!).
 * Restores bit 0/1 right after each call so Awakening still knows whether the
 * cursor is logically visible (auto-hides cleanly during menus/combat/cutscenes).
 * Uses persistent static restore state so 3dsrecomp yields never leak flags!
 * ============================================================================ */
void f_003F1808(Context *ctx) {
    if (ctx->r[15] == 0x003F1808u) {
        g_brackets_restore.active = false;
        uint32_t cursor = ctx->r[0];
        if (fm_is_free_cursor_active(ctx) && cursor >= 0x00100000u) {
            uint32_t fl = rd32(ctx, cursor + 0x38u);
            if ((fl & 2u) != 0u) {
                g_brackets_restore.active     = true;
                g_brackets_restore.cursor_ptr = cursor;
                g_brackets_restore.orig_flags = fl;
                wr32(ctx, cursor + 0x38u, fl & ~2u);
            }
        }
    }

    __orig_f_003F1808(ctx);

    if (ctx->exit == EXIT_NONE && g_brackets_restore.active) {
        uint32_t cur = rd32(ctx, g_brackets_restore.cursor_ptr + 0x38u);
        /* Preserve bit 31 (detached model state) updated by f_003F1808, restore bit 1! */
        wr32(ctx, g_brackets_restore.cursor_ptr + 0x38u, cur | 2u);
        g_brackets_restore.active = false;
    }
}

void f_003F2AC4(Context *ctx) {
    if (ctx->r[15] == 0x003F2AC4u) {
        g_glove_restore.active = false;
        uint32_t cursor = ctx->r[0];
        if (fm_is_free_cursor_active(ctx) && cursor >= 0x00100000u) {
            uint32_t fl = rd32(ctx, cursor + 0x38u);
            if ((fl & 1u) != 0u) {
                g_glove_restore.active     = true;
                g_glove_restore.cursor_ptr = cursor;
                g_glove_restore.orig_flags = fl;
                wr32(ctx, cursor + 0x38u, fl & ~1u);
            }
        }
    }

    __orig_f_003F2AC4(ctx);

    if (ctx->exit == EXIT_NONE && g_glove_restore.active) {
        uint32_t cur = rd32(ctx, g_glove_restore.cursor_ptr + 0x38u);
        wr32(ctx, g_glove_restore.cursor_ptr + 0x38u, cur | 1u);
        g_glove_restore.active = false;
    }
}

/* ============================================================================
 * Gridless Battle Prep ("Select Units" / Formation) Continuous Deployment Zone
 * Replaces rigid blue deployment squares with ONE smooth, unified glowing blue
 * area covering the exact footprint of the chapter's deployment tiles, letting
 * the player pick up and freely place units anywhere inside that area (with
 * full unit-to-unit body separation, swap support, and live reach preview!).
 * ============================================================================ */

typedef struct FmPrepSlot {
    int8_t tx;
    int8_t tz;
} FmPrepSlot;

static void fm_mark_minimap_dirty(Context *ctx, uint32_t mi) {
    uint32_t map_render = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x20u) : 0u;
    uint32_t minimap    = (map_render >= 0x00100000u) ? rd32(ctx, map_render + 0x04u) : 0u;
    if (minimap >= 0x00100000u && fm_writable(ctx, minimap + 0x04u, 1u)) {
        wr8(ctx, minimap + 0x04u, 1u);
    }
}

static void fm_prep_ensure_zone_snapshot(Context *ctx, uint32_t mi) {
    if (mi < 0x00100000u) return;
    uint32_t deploy = rd32(ctx, mi + 0x08u);
    if (deploy < 0x00100000u) return;
    if (g_prep_zone_snap.deploy_ptr == deploy && g_prep_zone_snap.n_zone > 0) return;

    int n = 0;
    int32_t cnt = (int32_t)rd32(ctx, deploy + 0x58u);
    if (cnt > 0 && cnt <= 32) {
        for (int32_t i = 0; i < cnt && n < 48; ++i) {
            int8_t tx = (int8_t)rd8(ctx, deploy + 0x18u + (uint32_t)i * 2u);
            int8_t tz = (int8_t)rd8(ctx, deploy + 0x19u + (uint32_t)i * 2u);
            if (tx >= 0 && tx < 32 && tz >= 0 && tz < 32) {
                g_prep_zone_snap.zone[n].tx = tx;
                g_prep_zone_snap.zone[n].tz = tz;
                n++;
            }
        }
    }
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base >= 0x00100000u) {
        uint32_t u = rd32(ctx, pool_base + 0u);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 64 && n < 48) {
            uint32_t fl = rd32(ctx, u + 0x94u);
            uint8_t  hp = rd8(ctx, u + 0x8Fu);
            if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u | 0x1000u)) == 0u) {
                int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
                int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
                if (tx >= 0 && tx < 32 && tz >= 0 && tz < 32) {
                    if (fe5e_prep_find_deploy_slot(g_prep_zone_snap.zone, n, tx, tz) < 0) {
                        g_prep_zone_snap.zone[n].tx = tx;
                        g_prep_zone_snap.zone[n].tz = tz;
                        n++;
                    }
                }
            }
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    if (n > 0) {
        g_prep_zone_snap.deploy_ptr = deploy;
        g_prep_zone_snap.n_zone     = n;
    }
}

static void fm_prep_sync_locked_move_guest(
    Context *ctx,
    uint32_t mi,
    uint32_t u,
    int8_t old_tx,
    int8_t old_tz,
    int8_t new_tx,
    int8_t new_tz
) {
    if (mi < 0x00100000u || u < 0x00100000u) return;
    if ((rd32(ctx, u + 0x94u) & 0x1000u) == 0u) return;
    uint32_t deploy = rd32(ctx, mi + 0x08u);
    if (deploy < 0x00100000u) return;
    int32_t cnt = (int32_t)rd32(ctx, deploy + 0x58u);
    if (cnt <= 0 || cnt > 32) return;
    if (!fm_writable(ctx, deploy + 0x18u, (uint32_t)cnt * 2u)) return;

    Fe5ePrepTile slots[32];
    for (int32_t i = 0; i < cnt; ++i) {
        slots[i].tx = (int8_t)rd8(ctx, deploy + 0x18u + (uint32_t)i * 2u);
        slots[i].tz = (int8_t)rd8(ctx, deploy + 0x19u + (uint32_t)i * 2u);
    }
    int updated = fe5e_prep_sync_locked_move(slots, cnt, old_tx, old_tz, new_tx, new_tz);
    if (updated >= 0 && updated < cnt) {
        wr8(ctx, deploy + 0x18u + (uint32_t)updated * 2u, (uint8_t)slots[updated].tx);
        wr8(ctx, deploy + 0x19u + (uint32_t)updated * 2u, (uint8_t)slots[updated].tz);
    }
}

static void fm_prep_repair_deploy_slots_guest(Context *ctx, uint32_t mi) {
    if (mi < 0x00100000u) return;
    fm_prep_ensure_zone_snapshot(ctx, mi);
    uint32_t deploy = rd32(ctx, mi + 0x08u);
    if (deploy < 0x00100000u) return;
    int32_t cnt = (int32_t)rd32(ctx, deploy + 0x58u);
    if (cnt <= 0 || cnt > 32) return;
    if (!fm_writable(ctx, deploy + 0x18u, (uint32_t)cnt * 2u)) return;

    Fe5ePrepTile slots[32];
    for (int32_t i = 0; i < cnt; ++i) {
        slots[i].tx = (int8_t)rd8(ctx, deploy + 0x18u + (uint32_t)i * 2u);
        slots[i].tz = (int8_t)rd8(ctx, deploy + 0x19u + (uint32_t)i * 2u);
    }

    Fe5ePrepTile locked[16];
    int n_locked = 0;
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base >= 0x00100000u) {
        uint32_t u = rd32(ctx, pool_base + 0u);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 64 && n_locked < 16) {
            uint32_t fl = rd32(ctx, u + 0x94u);
            if ((fl & 0x1000u) != 0u) {
                int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
                int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
                if (tx >= 0 && tx < 32 && tz >= 0 && tz < 32) {
                    locked[n_locked].tx = tx;
                    locked[n_locked].tz = tz;
                    n_locked++;
                }
            }
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    if (n_locked <= 0 || g_prep_zone_snap.n_zone <= 0) return;

    int repaired = fe5e_prep_repair_locked_conflicts(
        slots, cnt, locked, n_locked,
        g_prep_zone_snap.zone, g_prep_zone_snap.n_zone
    );
    if (repaired > 0) {
        for (int32_t i = 0; i < cnt; ++i) {
            wr8(ctx, deploy + 0x18u + (uint32_t)i * 2u, (uint8_t)slots[i].tx);
            wr8(ctx, deploy + 0x19u + (uint32_t)i * 2u, (uint8_t)slots[i].tz);
        }
        fe5e_trace_json(
            FE5E_CAT_MOVE, "prep_deploy_repair",
            "\"repaired\":%d,\"slots\":%d,\"locked\":%d",
            repaired, (int)cnt, n_locked
        );
    }
}

static int fm_collect_prep_slots(Context *ctx, FmPrepSlot *out_slots, int max_slots) {
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u || max_slots <= 0) return 0;
    fm_prep_ensure_zone_snapshot(ctx, mi);
    int n = 0;

    /* 0. Include snapshotted initial Deployment Zone tiles so the visual footprint never shrinks */
    uint32_t deploy = rd32(ctx, mi + 0x08u);
    if (deploy >= 0x00100000u && g_prep_zone_snap.deploy_ptr == deploy) {
        for (int i = 0; i < g_prep_zone_snap.n_zone && n < max_slots; ++i) {
            out_slots[n].tx = g_prep_zone_snap.zone[i].tx;
            out_slots[n].tz = g_prep_zone_snap.zone[i].tz;
            n++;
        }
    }

    /* 1. All standard deployment tiles from MapInfo + 0x08 (MapDeploy) */
    if (deploy >= 0x00100000u) {
        int32_t cnt = (int32_t)rd32(ctx, deploy + 0x58u);
        if (cnt > 0 && cnt <= 32) {
            for (int32_t i = 0; i < cnt && n < max_slots; ++i) {
                int8_t tx = (int8_t)rd8(ctx, deploy + 0x18u + (uint32_t)i * 2u);
                int8_t tz = (int8_t)rd8(ctx, deploy + 0x19u + (uint32_t)i * 2u);
                if (tx >= 0 && tx < 32 && tz >= 0 && tz < 32) {
                    bool dup = false;
                    for (int k = 0; k < n; ++k) {
                        if (out_slots[k].tx == tx && out_slots[k].tz == tz) { dup = true; break; }
                    }
                    if (!dup) {
                        out_slots[n].tx = tx;
                        out_slots[n].tz = tz;
                        n++;
                    }
                }
            }
        }
    }

    /* 2. Include any movable deployed Player unit's starting tile (excluding 0x1000 position-locked units like story Chrom) */
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base >= 0x00100000u) {
        uint32_t u = rd32(ctx, pool_base + 0u);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 64 && n < max_slots) {
            uint32_t fl = rd32(ctx, u + 0x94u);
            uint8_t  hp = rd8(ctx, u + 0x8Fu);
            if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u | 0x1000u)) == 0u) {
                int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
                int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
                if (tx >= 0 && tx < 32 && tz >= 0 && tz < 32) {
                    bool dup = false;
                    for (int k = 0; k < n; ++k) {
                        if (out_slots[k].tx == tx && out_slots[k].tz == tz) { dup = true; break; }
                    }
                    if (!dup) {
                        out_slots[n].tx = tx;
                        out_slots[n].tz = tz;
                        n++;
                    }
                }
            }
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    return n;
}

/* Smooth rounded-tile union SDF covering the exact [tx, tx+1] x [tz, tz+1] footprint of
 * every deployment tile: <= 0 inside the Deployment Zone, > 0 outside, zero interior seams! */
static float fm_prep_zone_sdf(const FmPrepSlot *slots, int n_slots, float x, float z) {
    float best = 1e6f;
    const float r = 0.22f;
    const float b = 0.50f - r; /* 0.28f -> flat edges sit at exact +-0.50u, adjacent tiles fuse cleanly! */
    for (int i = 0; i < n_slots; ++i) {
        float cx = (float)slots[i].tx + 0.5f;
        float cz = (float)slots[i].tz + 0.5f;
        float qx = fabsf(x - cx) - b;
        float qz = fabsf(z - cz) - b;
        float ox = (qx > 0.0f) ? qx : 0.0f;
        float oz = (qz > 0.0f) ? qz : 0.0f;
        float in_d = (qx > qz) ? qx : qz;
        if (in_d > 0.0f) in_d = 0.0f;
        float d = sqrtf(ox * ox + oz * oz) + in_d - r;
        if (d < best) best = d;
    }
    return best;
}

static void fm_play_se(Context *ctx, uint32_t se_name_addr) {
    uint32_t smgr = fm_call_guest(ctx, 0x002FB01Cu, f_002FB01C, 0u, 0u, 0u, 0u);
    if (smgr >= 0x00100000u) {
        uint32_t vt = rd32(ctx, smgr);
        uint32_t fn = (vt >= 0x00100000u) ? rd32(ctx, vt) : 0u;
        if (fn >= 0x00100000u) {
            fm_call_guest(ctx, fn, NULL, smgr, se_name_addr, 0u, 0u);
        }
    }
}

static bool fm_prep_is_unit_locked(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return true;
    /* Only lock units with bit 0x1000 whose starting tile isn't part of the movable deployment slots */
    if ((rd32(ctx, u + 0x94u) & 0x1000u) == 0u) return false;
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t deploy = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x08u) : 0u;
    if (deploy < 0x00100000u) return true;
    int32_t cnt = (int32_t)rd32(ctx, deploy + 0x58u);
    int8_t utx = (int8_t)rd8(ctx, u + 0x90u);
    int8_t utz = (int8_t)rd8(ctx, u + 0x91u);
    for (int32_t i = 0; i < cnt && i < 32; ++i) {
        if ((int8_t)rd8(ctx, deploy + 0x18u + (uint32_t)i * 2u) == utx &&
            (int8_t)rd8(ctx, deploy + 0x19u + (uint32_t)i * 2u) == utz) {
            return false;
        }
    }
    return true; /* Keep story-locked 0x1000 units (e.g. Chrom) pinned to their vanilla spot */
}

static bool fm_prep_can_place_at(
    Context *ctx,
    uint32_t pick_u,
    float cx,
    float cz,
    const FmPrepSlot *slots,
    int n_slots
) {
    if (pick_u < 0x00100000u || n_slots <= 0) return false;
    if (fm_prep_zone_sdf(slots, n_slots, cx, cz) > 0.03f) return false;

    int tx = (int)floorf(cx);
    int tz = (int)floorf(cz);
    float min_x, min_z, max_x, max_z;
    get_map_playable_bounds(ctx, &min_x, &min_z, &max_x, &max_z);
    if (cx < min_x + 0.25f || cx > max_x - 0.25f || cz < min_z + 0.25f || cz > max_z - 0.25f) {
        return false;
    }

    FmTerrainQueryCtx tq;
    init_terrain_query_ctx(ctx, pick_u, &tq);
    if (fm_query_terrain_cost(&tq, tx, tz) < 0.0f) return false;

    /* Respect continuous body separation (0.72u) against all other live on-map units */
    Fe5eMoveObstacle obs[128];
    int n_obs = collect_live_obstacles(ctx, pick_u, 0u, obs, 128);
    const float min_sep2 = FE5E_UNIT_MIN_SEP * FE5E_UNIT_MIN_SEP;
    for (int i = 0; i < n_obs; ++i) {
        float dx = cx - obs[i].wx;
        float dz = cz - obs[i].wz;
        if (dx * dx + dz * dz < min_sep2) return false;
    }
    return true;
}

static void fm_grid_remove_unit_direct(Context *ctx, uint32_t mi, uint32_t u) {
    if (mi < 0x00100000u || u < 0x00100000u) return;
    int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
    int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
    if (tx < 0 || tx >= 32 || tz < 0 || tz >= 32) return;
    uint32_t cell = (uint32_t)((int)tx | ((int)tz << 5));
    uint8_t slot_id = rd8(ctx, u + 0x8Cu);
    if (slot_id != 0u) {
        if (rd8(ctx, mi + 0x52u + cell) == slot_id)  wr8(ctx, mi + 0x52u + cell, 0u);
        if (rd8(ctx, mi + 0x452u + cell) == slot_id) wr8(ctx, mi + 0x452u + cell, 0u);
    }
}

static bool fm_prep_find_logical_tile(
    Context *ctx,
    uint32_t mi,
    uint32_t pick_u,
    float cx,
    float cz,
    const FmPrepSlot *slots,
    int n_slots,
    int8_t *out_tx,
    int8_t *out_tz
) {
    int pref_tx = (int)floorf(cx);
    int pref_tz = (int)floorf(cz);
    float fmin_x, fmin_z, fmax_x, fmax_z;
    get_map_playable_bounds(ctx, &fmin_x, &fmin_z, &fmax_x, &fmax_z);
    int min_x = (int)fmin_x, min_z = (int)fmin_z;
    int max_x = (int)fmax_x - 1, max_z = (int)fmax_z - 1;

    FmTerrainQueryCtx tq;
    init_terrain_query_ctx(ctx, pick_u, &tq);

    /* Pass 1: Prefer the closest unoccupied walkable tile inside the Deployment Zone itself
     * so logical tiles stay cleanly bounded inside the chapter's deployment footprint. */
    if (slots && n_slots > 0) {
        float best_d2 = 1e9f;
        int bx = -1, bz = -1;
        for (int i = 0; i < n_slots; ++i) {
            int tx = (int)slots[i].tx;
            int tz = (int)slots[i].tz;
            if (tx < min_x || tx > max_x || tz < min_z || tz > max_z) continue;
            if (fm_query_terrain_cost(&tq, tx, tz) < 0.0f) continue;
            if (fm_tile_occupied_by_other(ctx, mi, pick_u, tx, tz)) continue;
            float ddx = ((float)tx + 0.5f) - cx;
            float ddz = ((float)tz + 0.5f) - cz;
            float d2  = ddx * ddx + ddz * ddz;
            if (d2 < best_d2) { best_d2 = d2; bx = tx; bz = tz; }
        }
        if (bx >= 0) {
            *out_tx = (int8_t)bx;
            *out_tz = (int8_t)bz;
            return true;
        }
    }

    /* Pass 2: Fallback nearby walkable tile search if every zone cell is occupied */
    for (int rad = 0; rad <= 3; ++rad) {
        float best_d2 = 1e9f;
        int bx = -1, bz = -1;
        for (int dz = -rad; dz <= rad; ++dz) {
            for (int dx = -rad; dx <= rad; ++dx) {
                int tx = pref_tx + dx;
                int tz = pref_tz + dz;
                if (tx < min_x || tx > max_x || tz < min_z || tz > max_z) continue;
                if (fm_query_terrain_cost(&tq, tx, tz) < 0.0f) continue;
                if (fm_tile_occupied_by_other(ctx, mi, pick_u, tx, tz)) continue;
                float ddx = ((float)tx + 0.5f) - cx;
                float ddz = ((float)tz + 0.5f) - cz;
                float d2  = ddx * ddx + ddz * ddz;
                if (d2 < best_d2) { best_d2 = d2; bx = tx; bz = tz; }
            }
        }
        if (bx >= 0) {
            *out_tx = (int8_t)bx;
            *out_tz = (int8_t)bz;
            return true;
        }
    }
    *out_tx = (int8_t)rd8(ctx, pick_u + 0x90u);
    *out_tz = (int8_t)rd8(ctx, pick_u + 0x91u);
    return false;
}

static void emit_3d_poly_fm(Context *ctx, const float *px, const float *pz, int nv, float y_bias, uint32_t rgba);

/* Smooth Marching-Squares Deployment Zone renderer (soft glowing cyan-blue area + crisp perimeter!) */
static void draw_prep_deployment_zone(
    Context *ctx,
    const FmPrepSlot *slots,
    int n_slots,
    bool carrying_unit,
    float pulse
) {
    if (n_slots <= 0) return;

    float min_x = 1e6f, min_z = 1e6f, max_x = -1e6f, max_z = -1e6f;
    for (int i = 0; i < n_slots; ++i) {
        float x0 = (float)slots[i].tx;
        float z0 = (float)slots[i].tz;
        if (x0 < min_x) min_x = x0;
        if (z0 < min_z) min_z = z0;
        if (x0 + 1.0f > max_x) max_x = x0 + 1.0f;
        if (z0 + 1.0f > max_z) max_z = z0 + 1.0f;
    }

    float map_min_x, map_min_z, map_max_x, map_max_z;
    get_map_playable_bounds(ctx, &map_min_x, &map_min_z, &map_max_x, &map_max_z);
    float bx0 = fmaxf(map_min_x, min_x - 0.25f);
    float bz0 = fmaxf(map_min_z, min_z - 0.25f);
    float bx1 = fminf(map_max_x, max_x + 0.25f);
    float bz1 = fminf(map_max_z, max_z + 0.25f);
    if (bx1 <= bx0 + 0.1f || bz1 <= bz0 + 0.1f) return;

    const float STEP = 0.25f;
    const int MAX_G = 48;
    int nx = (int)ceilf((bx1 - bx0) / STEP);
    int nz = (int)ceilf((bz1 - bz0) / STEP);
    if (nx < 2) nx = 2;
    if (nz < 2) nz = 2;
    if (nx > MAX_G) nx = MAX_G;
    if (nz > MAX_G) nz = MAX_G;
    float dx_s = (bx1 - bx0) / (float)nx;
    float dz_s = (bz1 - bz0) / (float)nz;

    static float p_sdf[49][49];
    static float p_hy [49][49];
    for (int iz = 0; iz <= nz; ++iz) {
        float z = bz0 + (float)iz * dz_s;
        for (int ix = 0; ix <= nx; ++ix) {
            float x = bx0 + (float)ix * dx_s;
            p_sdf[iz][ix] = fm_prep_zone_sdf(slots, n_slots, x, z);
            p_hy [iz][ix] = sample_overlay_ground_height(ctx, x, z);
        }
    }

    uint8_t fill_a   = carrying_unit ? (uint8_t)(0x2C + (int)(pulse * 0x10)) : 0x24u;
    uint8_t border_a = carrying_unit ? (uint8_t)(0xCC + (int)(pulse * 0x2E)) : 0xB8u;
    uint32_t fill_rgba   = rgba_u32(0x30, 0xA8, 0xFF, fill_a);
    uint32_t border_rgba = rgba_u32(0x74, 0xE2, 0xFF, border_a);

    for (int iz = 0; iz < nz; ++iz) {
        float z0 = bz0 + (float)iz * dz_s;
        float z1 = z0 + dz_s;
        int ix = 0;
        while (ix < nx) {
            float d0 = p_sdf[iz][ix];
            float d1 = p_sdf[iz][ix + 1];
            float d2 = p_sdf[iz + 1][ix + 1];
            float d3 = p_sdf[iz + 1][ix];

            int m = (d0 <= 0.0f ? 1 : 0) | (d1 <= 0.0f ? 2 : 0)
                  | (d2 <= 0.0f ? 4 : 0) | (d3 <= 0.0f ? 8 : 0);
            if (m == 0) { ix++; continue; }

            if (m == 15) {
                int start_ix = ix;
                float h_top = p_hy[iz][ix];
                float h_bot = p_hy[iz + 1][ix];
                bool flat_start = (fabsf(p_hy[iz][ix + 1] - h_top) < 0.02f &&
                                   fabsf(p_hy[iz + 1][ix + 1] - h_bot) < 0.02f);
                ix++;
                if (flat_start) {
                    while (ix < nx &&
                           p_sdf[iz][ix] <= 0.0f && p_sdf[iz][ix + 1] <= 0.0f &&
                           p_sdf[iz + 1][ix + 1] <= 0.0f && p_sdf[iz + 1][ix] <= 0.0f &&
                           fabsf(p_hy[iz][ix + 1] - h_top) < 0.02f &&
                           fabsf(p_hy[iz + 1][ix + 1] - h_bot) < 0.02f) {
                        ix++;
                    }
                }
                float sx0 = bx0 + (float)start_ix * dx_s;
                float sx1 = bx0 + (float)ix * dx_s;
                emit_3d_quad_fm(
                    ctx,
                    sx0, p_hy[iz][start_ix]     + 0.034f, z0,
                    sx1, p_hy[iz][ix]           + 0.034f, z0,
                    sx0, p_hy[iz + 1][start_ix] + 0.034f, z1,
                    sx1, p_hy[iz + 1][ix]       + 0.034f, z1,
                    fill_rgba, fill_rgba, fill_rgba, fill_rgba
                );
                continue;
            }

            float x0 = bx0 + (float)ix * dx_s;
            float x1 = x0 + dx_s;
            const float cx[4] = { x0, x1, x1, x0 };
            const float cz[4] = { z0, z0, z1, z1 };
            const float cd[4] = { d0, d1, d2, d3 };
            float poly_x[6], poly_z[6];
            float iso_x[4], iso_z[4];
            int nv = 0, ni = 0;

            for (int k = 0; k < 4 && nv < 6; ++k) {
                int kn = (k + 1) & 3;
                bool in0 = (cd[k]  <= 0.0f);
                bool in1 = (cd[kn] <= 0.0f);
                if (in0) {
                    poly_x[nv] = cx[k];
                    poly_z[nv] = cz[k];
                    nv++;
                }
                if (in0 != in1 && nv < 6) {
                    float denom = cd[k] - cd[kn];
                    float t = (fabsf(denom) > 1e-5f) ? (cd[k] / denom) : 0.5f;
                    t = clampf_fm(t, 0.0f, 1.0f);
                    float ex = cx[k] + (cx[kn] - cx[k]) * t;
                    float ez = cz[k] + (cz[kn] - cz[k]) * t;
                    poly_x[nv] = ex;
                    poly_z[nv] = ez;
                    nv++;
                    if (ni < 4) { iso_x[ni] = ex; iso_z[ni] = ez; ni++; }
                }
            }
            if (nv >= 3) {
                emit_3d_poly_fm(ctx, poly_x, poly_z, nv, 0.034f, fill_rgba);
            }
            /* Emit crisp glowing contour ribbon along the d == 0 Deployment Zone perimeter */
            for (int seg = 0; seg + 1 < ni; seg += 2) {
                float ax = iso_x[seg],     az = iso_z[seg];
                float bx = iso_x[seg + 1], bz = iso_z[seg + 1];
                float sdx = bx - ax, sdz = bz - az;
                float slen = sqrtf(sdx * sdx + sdz * sdz);
                if (slen > 1e-4f) {
                    float nx_p = (-sdz / slen) * 0.034f;
                    float nz_p = ( sdx / slen) * 0.034f;
                    float ya = sample_overlay_ground_height(ctx, ax, az) + 0.044f;
                    float yb = sample_overlay_ground_height(ctx, bx, bz) + 0.044f;
                    emit_3d_quad_fm(
                        ctx,
                        ax - nx_p, ya, az - nz_p,
                        ax + nx_p, ya, az + nz_p,
                        bx - nx_p, yb, bz - nz_p,
                        bx + nx_p, yb, bz + nz_p,
                        border_rgba, border_rgba, border_rgba, border_rgba
                    );
                }
            }
            ix++;
        }
    }
}

/* ============================================================================
 * Hook 4e: f_001784C4 — MapSeqHuman::OnConfirmPrep(human_proc)
 * Replaces rigid Battle Prep blue-square slot swapping with true free continuous
 * unit placement & swapping anywhere inside the smooth Deployment Zone!
 * ============================================================================ */
void f_001784C4(Context *ctx) {
    if (ctx->r[15] == 0x001784C4u && fm_is_free_cursor_active(ctx) && fm_is_in_battle_prep(ctx)) {
        uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
        uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
        uint32_t map_render = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x20u) : 0u;
        uint32_t prep_ov = (map_render >= 0x00100000u) ? rd32(ctx, map_render + 0x08u) : 0u;
        if (cursor >= 0x00100000u && prep_ov >= 0x00100000u) {
            float cx = rdf32(ctx, cursor + 0x04u);
            float cz = rdf32(ctx, cursor + 0x08u);
            uint32_t hov = fm_find_unit_at_cursor(ctx, cx, cz, FE5E_CURSOR_HOVER_RADIUS);
            uint32_t hov_player = (hov >= 0x00100000u && get_unit_faction(ctx, hov) == 0u) ? hov : 0u;

            FmPrepSlot slots[48];
            int n_slots = fm_collect_prep_slots(ctx, slots, 48);

            if (g_prep_pick_unit == 0u) {
                if (hov_player >= 0x00100000u) {
                    if (fm_prep_is_unit_locked(ctx, hov_player)) {
                        fm_play_se(ctx, 0x001787ECu); /* Locked buzzer */
                        ctx->r[0]  = 1u;
                        ctx->r[15] = ctx->r[14];
                        return;
                    }
                    g_prep_pick_unit = hov_player;
                    /* Set prep_ov+0x08 = 0 so Awakening's native B handler cancels pickup without leaving Formation! */
                    wr32(ctx, prep_ov + 0x08u, 0u);
                    fm_play_se(ctx, 0x001787F8u); /* Pick up SE */
                    ctx->r[0]  = 1u;
                    ctx->r[15] = ctx->r[14];
                    return;
                }
                /* Clicked empty ground or enemy with no unit picked up -> return 0 for vanilla inspect/menu */
                ctx->r[0]  = 0u;
                ctx->r[15] = ctx->r[14];
                return;
            }

            /* Currently carrying g_prep_pick_unit! */
            uint32_t pick_u = g_prep_pick_unit;
            if (hov_player == pick_u) {
                /* Clicked same unit -> drop cleanly in place */
                g_prep_pick_unit = 0u;
                wr32(ctx, prep_ov + 0x08u, 0xFFFFFFFFu);
                fm_play_se(ctx, 0x001787F8u);
                ctx->r[0]  = 1u;
                ctx->r[15] = ctx->r[14];
                return;
            }

            if (hov_player >= 0x00100000u && !fm_prep_is_unit_locked(ctx, hov_player)) {
                /* Clicked another deployed player unit -> cleanly SWAP continuous positions & tiles! */
                uint32_t u1 = pick_u;
                uint32_t u2 = hov_player;
                int8_t tx1 = (int8_t)rd8(ctx, u1 + 0x90u), tz1 = (int8_t)rd8(ctx, u1 + 0x91u);
                int8_t tx2 = (int8_t)rd8(ctx, u2 + 0x90u), tz2 = (int8_t)rd8(ctx, u2 + 0x91u);
                float wx1 = (float)tx1 + 0.5f, wz1 = (float)tz1 + 0.5f;
                float wx2 = (float)tx2 + 0.5f, wz2 = (float)tz2 + 0.5f;
                fe5e_fpos_sync_or_get(&g_fpos, u1, tx1, tz1, &wx1, &wz1);
                fe5e_fpos_sync_or_get(&g_fpos, u2, tx2, tz2, &wx2, &wz2);

                fm_grid_remove_unit_direct(ctx, mi, u1);
                fm_grid_remove_unit_direct(ctx, mi, u2);

                wr8(ctx, u1 + 0x90u, (uint8_t)tx2); wr8(ctx, u1 + 0x91u, (uint8_t)tz2);
                wr8(ctx, u2 + 0x90u, (uint8_t)tx1); wr8(ctx, u2 + 0x91u, (uint8_t)tz1);
                fe5e_fpos_set(&g_fpos, u1, wx2, wz2, tx2, tz2);
                fe5e_fpos_set(&g_fpos, u2, wx1, wz1, tx1, tz1);

                /* Keep MapDeploy +0x18 slots strictly disjoint from 0x1000 locked units (e.g. Chrom)
                 * so Select Units (f_002C44A8) never runs out of free slots and leaves a unit at (-1,-1)! */
                fm_prep_sync_locked_move_guest(ctx, mi, u1, tx1, tz1, tx2, tz2);
                fm_prep_sync_locked_move_guest(ctx, mi, u2, tx2, tz2, tx1, tz1);

                uint32_t p1 = rd32(ctx, u1 + 0x70u);
                if (p1 >= 0x00100000u) {
                    wr8(ctx, p1 + 0x90u, (uint8_t)tx2); wr8(ctx, p1 + 0x91u, (uint8_t)tz2);
                    fe5e_fpos_copy(&g_fpos, u1, p1);
                }
                uint32_t p2 = rd32(ctx, u2 + 0x70u);
                if (p2 >= 0x00100000u) {
                    wr8(ctx, p2 + 0x90u, (uint8_t)tx1); wr8(ctx, p2 + 0x91u, (uint8_t)tz1);
                    fe5e_fpos_copy(&g_fpos, u2, p2);
                }

                fm_call_guest6(ctx, 0x002EB53Cu, f_002EB53C, mi + 0x52u, u1, 0u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0u);
                fm_call_guest6(ctx, 0x002EB53Cu, f_002EB53C, mi + 0x52u, u2, 0u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0u);
                fm_mark_minimap_dirty(ctx, mi);

                uint32_t a1 = rd32(ctx, u1 + 0x7Cu);
                uint32_t a2 = rd32(ctx, u2 + 0x7Cu);
                if (a1 >= 0x00100000u) fm_call_guest(ctx, 0x002F729Cu, f_002F729C, a1, 1u, 0u, 0u);
                if (a2 >= 0x00100000u) fm_call_guest(ctx, 0x002F729Cu, f_002F729C, a2, 1u, 0u, 0u);

                g_prep_pick_unit = 0u;
                wr32(ctx, prep_ov + 0x08u, 0xFFFFFFFFu);
                fm_play_se(ctx, 0x001787F8u);
                ctx->r[0]  = 1u;
                ctx->r[15] = ctx->r[14];
                return;
            }

            /* Clicked empty ground -> place freely anywhere inside the Deployment Zone! */
            if (fm_prep_can_place_at(ctx, pick_u, cx, cz, slots, n_slots)) {
                int8_t old_tx = (int8_t)rd8(ctx, pick_u + 0x90u);
                int8_t old_tz = (int8_t)rd8(ctx, pick_u + 0x91u);
                int8_t dest_tx = 0, dest_tz = 0;
                fm_prep_find_logical_tile(ctx, mi, pick_u, cx, cz, slots, n_slots, &dest_tx, &dest_tz);

                fm_grid_remove_unit_direct(ctx, mi, pick_u);
                wr8(ctx, pick_u + 0x90u, (uint8_t)dest_tx);
                wr8(ctx, pick_u + 0x91u, (uint8_t)dest_tz);
                fe5e_fpos_set(&g_fpos, pick_u, cx, cz, dest_tx, dest_tz);
                fm_prep_sync_locked_move_guest(ctx, mi, pick_u, old_tx, old_tz, dest_tx, dest_tz);

                uint32_t partner = rd32(ctx, pick_u + 0x70u);
                if (partner >= 0x00100000u) {
                    wr8(ctx, partner + 0x90u, (uint8_t)dest_tx);
                    wr8(ctx, partner + 0x91u, (uint8_t)dest_tz);
                    fe5e_fpos_copy(&g_fpos, pick_u, partner);
                }

                fm_call_guest6(ctx, 0x002EB53Cu, f_002EB53C, mi + 0x52u, pick_u, 0u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0u);
                fm_mark_minimap_dirty(ctx, mi);
                uint32_t actor = rd32(ctx, pick_u + 0x7Cu);
                if (actor >= 0x00100000u) {
                    fm_call_guest(ctx, 0x002F729Cu, f_002F729C, actor, 1u, 0u, 0u);
                }

                fe5e_trace_json(
                    FE5E_CAT_MOVE, "prep_free_place",
                    "\"unit\":\"0x%08X\",\"pos\":[%.2f,%.2f],\"tile\":[%d,%d]",
                    pick_u, cx, cz, (int)dest_tx, (int)dest_tz
                );

                g_prep_pick_unit = 0u;
                wr32(ctx, prep_ov + 0x08u, 0xFFFFFFFFu);
                fm_play_se(ctx, 0x001787F8u);
                ctx->r[0]  = 1u;
                ctx->r[15] = ctx->r[14];
                return;
            }

            /* Invalid drop (outside Deployment Zone, impassable, or overlapping another unit) -> buzzer! */
            fm_play_se(ctx, 0x001787ECu);
            ctx->r[0]  = 1u;
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_001784C4(ctx);
}

/* ============================================================================
 * Hook 4f: f_002C44A8 — MapSortie::ApplySelection()
 * Runs whenever Battle Prep "Select Units" applies deploy/undeploy changes:
 *   1. Pre-repairs MapDeploy+0x18 so no 0x1000 locked unit (e.g. Chrom) occupies
 *      a selectable deploy slot before Awakening assigns newly deployed units.
 *   2. Snapshots & guards MapInfo+0x4E..0x51 playable map bounds so an OOB (-1,-1)
 *      write in f_002F712C (mi+0x52-1 = mi+0x51 max_z!) can NEVER corrupt camera/cursor bounds.
 *   3. Clears stale g_fpos for benched Force 3 units, rescues any stranded Force 0 unit,
 *      and gently separates newly deployed units if their slot center overlaps a free-placed ally.
 * ============================================================================ */
void f_002C44A8(Context *ctx) {
    if (ctx->r[15] == 0x002C44A8u) {
        g_sortie_hook.active = false;
        uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
        if (mi >= 0x00100000u) {
            g_sortie_hook.active    = true;
            g_sortie_hook.mi        = mi;
            g_sortie_hook.bounds[0] = rd8(ctx, mi + 0x4Eu);
            g_sortie_hook.bounds[1] = rd8(ctx, mi + 0x4Fu);
            g_sortie_hook.bounds[2] = rd8(ctx, mi + 0x50u);
            g_sortie_hook.bounds[3] = rd8(ctx, mi + 0x51u);
            fm_prep_repair_deploy_slots_guest(ctx, mi);
        }
    }

    __orig_f_002C44A8(ctx);

    if (ctx->exit == EXIT_NONE && g_sortie_hook.active) {
        uint32_t mi = g_sortie_hook.mi;
        uint8_t orig_b[4] = {
            g_sortie_hook.bounds[0], g_sortie_hook.bounds[1],
            g_sortie_hook.bounds[2], g_sortie_hook.bounds[3]
        };
        g_sortie_hook.active = false;
        g_prep_pick_unit     = 0u;

        if (mi < 0x00100000u) return;

        /* 1. Restore MapInfo+0x4E..0x51 playable bounds if anything clobbered them */
        if (orig_b[2] > orig_b[0] + 1u && orig_b[3] > orig_b[1] + 1u &&
            fm_writable(ctx, mi + 0x4Eu, 4u)) {
            bool clobbered = false;
            for (uint32_t k = 0u; k < 4u; ++k) {
                if (rd8(ctx, mi + 0x4Eu + k) != orig_b[k]) {
                    wr8(ctx, mi + 0x4Eu + k, orig_b[k]);
                    clobbered = true;
                }
            }
            if (clobbered) {
                fe5e_trace_json(
                    FE5E_CAT_MOVE, "prep_bounds_restored",
                    "\"bounds\":[%u,%u,%u,%u]",
                    (unsigned)orig_b[0], (unsigned)orig_b[1],
                    (unsigned)orig_b[2], (unsigned)orig_b[3]
                );
            }
        }

        uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
        if (pool_base < 0x00100000u) return;

        /* 2. Remove stale continuous positions for all benched (Force 3) units */
        uint32_t bu = rd32(ctx, pool_base + 3u * 0x0Cu);
        int guard = 0;
        while (bu >= 0x00100000u && guard++ < 96) {
            fe5e_fpos_remove(&g_fpos, bu);
            bu = rd32(ctx, bu + 0x0Cu);
        }

        /* 3. Verify every deployed (Force 0) unit has valid in-bounds coordinates and
         *    does not physically overlap another freely-placed ally inside the Deployment Zone */
        FmPrepSlot slots[48];
        int n_slots = fm_collect_prep_slots(ctx, slots, 48);
        bool need_grid_rebuild = false;

        uint32_t u = rd32(ctx, pool_base + 0u);
        guard = 0;
        while (u >= 0x00100000u && guard++ < 64) {
            int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
            int8_t tz = (int8_t)rd8(ctx, u + 0x91u);

            if (tx < 0 || tx >= 32 || tz < 0 || tz >= 32) {
                /* Belt-and-suspenders rescue: assign a valid unoccupied Deployment Zone tile! */
                float ref_x = (n_slots > 0) ? ((float)slots[0].tx + 0.5f) : ((float)orig_b[0] + 1.5f);
                float ref_z = (n_slots > 0) ? ((float)slots[0].tz + 0.5f) : ((float)orig_b[1] + 1.5f);
                int8_t rtx = (int8_t)floorf(ref_x), rtz = (int8_t)floorf(ref_z);
                if (fm_prep_find_logical_tile(ctx, mi, u, ref_x, ref_z, slots, n_slots, &rtx, &rtz)) {
                    tx = rtx;
                    tz = rtz;
                } else if (n_slots > 0) {
                    tx = slots[0].tx;
                    tz = slots[0].tz;
                } else {
                    tx = (int8_t)orig_b[0];
                    tz = (int8_t)orig_b[1];
                }
                wr8(ctx, u + 0x90u, (uint8_t)tx);
                wr8(ctx, u + 0x91u, (uint8_t)tz);
                fe5e_fpos_set(&g_fpos, u, (float)tx + 0.5f, (float)tz + 0.5f, tx, tz);
                uint32_t actor = rd32(ctx, u + 0x7Cu);
                if (actor >= 0x00100000u) {
                    fm_call_guest(ctx, 0x002F729Cu, f_002F729C, actor, 1u, 0u, 0u);
                }
                need_grid_rebuild = true;
                fe5e_trace_json(
                    FE5E_CAT_MOVE, "prep_unit_rescued",
                    "\"unit\":\"0x%08X\",\"tile\":[%d,%d]",
                    u, (int)tx, (int)tz
                );
            } else {
                const Fe5eFreePosEntry *e = fe5e_fpos_find_const(&g_fpos, u);
                if (!e || e->tile_x != tx || e->tile_z != tz) {
                    float wx = (float)tx + 0.5f;
                    float wz = (float)tz + 0.5f;
                    bool nudged = false;
                    if (n_slots > 0 && !fm_prep_can_place_at(ctx, u, wx, wz, slots, n_slots)) {
                        const float radii[5] = { 0.25f, 0.50f, 0.75f, 1.00f, 1.25f };
                        const float two_pi = 6.283185307f;
                        for (int ri = 0; ri < 5 && !nudged; ++ri) {
                            for (int ai = 0; ai < 12; ++ai) {
                                float ang = two_pi * (float)ai / 12.0f;
                                float cx  = wx + cosf(ang) * radii[ri];
                                float cz  = wz + sinf(ang) * radii[ri];
                                if (fm_prep_can_place_at(ctx, u, cx, cz, slots, n_slots)) {
                                    wx = cx;
                                    wz = cz;
                                    nudged = true;
                                    break;
                                }
                            }
                        }
                    }
                    fe5e_fpos_set(&g_fpos, u, wx, wz, tx, tz);
                    if (nudged) {
                        uint32_t actor = rd32(ctx, u + 0x7Cu);
                        if (actor >= 0x00100000u) {
                            fm_call_guest(ctx, 0x002F729Cu, f_002F729C, actor, 1u, 0u, 0u);
                        }
                    }
                }
            }
            u = rd32(ctx, u + 0x0Cu);
        }

        if (need_grid_rebuild) {
            fm_call_guest(ctx, 0x002F712Cu, f_002F712C, mi + 0x52u, 0u, 0u, 0u);
            fm_call_guest(ctx, 0x002F6ED4u, f_002F6ED4, mi + 0xB85Cu, 0u, 0u, 0u);
            fm_mark_minimap_dirty(ctx, mi);
        }
    }
}

/* ============================================================================
 * Hooks 4b, 4c, 4d: True Gridless Free-Roaming Circular Cursor & Proximity Hover
 *   - f_002DC7F4 (MapCursor::Tick)             : Smooth camera-relative continuous analog/D-Pad
 *                                                steering with ZERO integer tile snapping!
 *   - f_00177C50 (MapSeqHuman::SelectUnitAtCursor) : Euclidean proximity unit pick (r <= 0.52u)
 *   - f_003F2A3C (MapCursor::JumpToTile)       : L-button & system jumps target continuous (wx, wz)
 *   - fe5e_free_move_on_idle_tick_pre/post     : Continuous unit hover card + terrain card,
 *                                                ZERO square blue/red hover grids!
 * ============================================================================ */
void f_002DC7F4(Context *ctx) {
    if (ctx->r[15] == 0x002DC7F4u && fm_is_free_cursor_active(ctx)) {
        uint32_t cursor = ctx->r[0];
        uint32_t mi     = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
        if (cursor >= 0x00100000u && mi >= 0x00100000u && fm_writable(ctx, cursor, 0x40u)) {
            uint32_t cflags = rd32(ctx, cursor + 0x38u);
            /* Always clear tile-changed dirty flag (bit 3) so TickIdle's vanilla tile-grid
             * hover block never runs and never flashes square blue/red movement tiles! */
            wr32(ctx, cursor + 0x38u, (cflags & ~0x08u) | 0x20000000u);

            int64_t now_ms = fm_now_ms();
            float dt = (g_last_cursor_ms > 0)
                     ? (float)(now_ms - g_last_cursor_ms) * 0.001f
                     : (1.0f / 60.0f);
            g_last_cursor_ms = now_ms;
            dt = clampf_fm(dt, 1.0f / 240.0f, 1.0f / 15.0f);

            /* If a native cursor glide (L-button jump) is currently animating, keep synced cleanly */
            if ((cflags & 0x10u) != 0u) {
                float gx = rdf32(ctx, cursor + 0x04u);
                float gz = rdf32(ctx, cursor + 0x08u);
                wrf32(ctx, cursor + 0x0Cu, gx);
                wrf32(ctx, cursor + 0x10u, gz);
                ctx->r[15] = ctx->r[14];
                return;
            }

            /* Read Left Analog Stick + D-Pad held bits (both drive smooth continuous motion!) */
            uint32_t pad = rd32(ctx, FE_INPUT_PAD_PTR_ADDR);
            float lx = 0.0f, ly = 0.0f;
            bool fast_held = false;
            if (pad >= 0x00100000u) {
                lx = rdf32(ctx, pad + 0x00u);
                ly = rdf32(ctx, pad + 0x04u);
                uint32_t held = rd32(ctx, pad + 0x08u);
                const Fe5eDebugConfig *cfg_cur = fe5e_debug_get();
                bool bg3_y_menu = (cfg_cur && cfg_cur->bg3_direct_move != 0);
                fast_held = ((held & (bg3_y_menu ? 0x02u : (0x02u | 0x800u))) != 0u); /* B fast-cursor (Y reserved for Unit Menu in BG3 mode) */
                if (fabsf(lx) < 0.08f && fabsf(ly) < 0.08f && (held & 0xF0u) != 0u) {
                    if (held & 0x10u) lx += 1.0f; /* Right */
                    if (held & 0x20u) lx -= 1.0f; /* Left */
                    if (held & 0x40u) ly += 1.0f; /* Up */
                    if (held & 0x80u) ly -= 1.0f; /* Down */
                }
            }

            float cx = rdf32(ctx, cursor + 0x04u);
            float cz = rdf32(ctx, cursor + 0x08u);

            /* Rotate stick input by 360-degree Free Cam yaw */
            float mag = sqrtf(lx * lx + ly * ly);
            const float deadzone = 0.10f;
            if (mag > deadzone) {
                float rlx = 0.0f, rly = 0.0f;
                fe5e_cam_rotate_stick(lx, ly, fe5e_camera_get_yaw_deg(), &rlx, &rly);
                float wx_in =  rlx;
                float wz_in = -rly;
                float rmag  = sqrtf(wx_in * wx_in + wz_in * wz_in);
                if (rmag > 1e-4f) {
                    float norm   = clampf_fm((mag - deadzone) / (1.0f - deadzone), 0.0f, 1.0f);
                    float shaped = norm * (0.40f + 0.60f * norm);
                    float speed  = fast_held ? 12.2f : 7.0f; /* Smooth BG3 free-cursor speed (u/s) */
                    cx += (wx_in / rmag) * shaped * speed * dt;
                    cz += (wz_in / rmag) * shaped * speed * dt;
                }
            }

            /* Clamp smoothly to playable map bounds (ZERO integer snapping!) */
            float min_x, min_z, max_x, max_z;
            get_map_playable_bounds(ctx, &min_x, &min_z, &max_x, &max_z);
            cx = clampf_fm(cx, min_x + 0.08f, max_x - 0.08f);
            cz = clampf_fm(cz, min_z + 0.08f, max_z - 0.08f);

            wrf32(ctx, cursor + 0x04u, cx);
            wrf32(ctx, cursor + 0x08u, cz);
            wrf32(ctx, cursor + 0x0Cu, cx);
            wrf32(ctx, cursor + 0x10u, cz);
            wrf32(ctx, cursor + 0x14u, cx);
            wrf32(ctx, cursor + 0x18u, cz);

            /* Smoothly track Awakening's 3D camera directly to continuous (cx, cz) */
            uint32_t cam = rd32(ctx, mi + 0x14u);
            if (cam >= 0x00100000u) {
                fm_call_guest_vfp(
                    ctx, 0x002CC4A8u, NULL, cam, 0u, 0u, 0u,
                    cx, cz, NULL, NULL, NULL
                );
            }

            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_002DC7F4(ctx);
}

/* Self-healing logical tile & MapInfo+0x52 integrity check during Player Idle.
 * Resolves any duplicate logical (tx, tz) collision (including pre-existing bookmark saves!)
 * WITHOUT moving any unit's continuous visual (wx, wz) position, then rebuilds MapInfo+0x52/0x452. */
static void fm_repair_occupancy_grid_if_needed(Context *ctx, uint32_t mi) {
    if (mi < 0x00100000u) return;
    if (g_ghost.active || g_walk.armed || g_walk.animating || g_sep.active || g_sep_pending.active) return;
    if (fm_is_in_battle_prep(ctx)) return;

    uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
    if (ms < 0x00100000u) return;
    if (rd8(ctx, ms + 0x08u) != 0u) return;        /* Player phase idle only */
    if ((rd32(ctx, ms + 0x04u) & 2u) != 0u) return; /* Never while MapMind is busy */

    uint32_t cur_f = rd32(ctx, FE_FRAME_COUNTER_ADDR);
    if (g_last_grid_repair_frame != 0u && (cur_f - g_last_grid_repair_frame) < 12u) return;
    g_last_grid_repair_frame = cur_f;

    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) return;

    uint32_t owner[32][32];
    memset(owner, 0, sizeof(owner));
    bool need_rebuild = false;

    for (uint32_t fac = 0u; fac < 3u; ++fac) {
        uint32_t u = rd32(ctx, pool_base + fac * 0x0Cu);
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 128) {
            uint32_t fl = rd32(ctx, u + 0x94u);
            uint8_t  hp = rd8(ctx, u + 0x8Fu);
            /* Match f_002F712C (MapGrid::Rebuild)'s exact 0x22004 exclusion mask so
             * standby/escaped/removed/hidden units never trigger an infinite per-frame rebuild! */
            if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u | 0x22000u)) == 0u) {
                int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
                int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
                if (tx >= 0 && tx < 32 && tz >= 0 && tz < 32) {
                    uint32_t prev = owner[(int)tz][(int)tx];
                    if (prev != 0u && prev != u) {
                        /* Keep whichever unit's continuous position is closer to this tile center */
                        float pwx = (float)tx + 0.5f, pwz = (float)tz + 0.5f;
                        float uwx = (float)tx + 0.5f, uwz = (float)tz + 0.5f;
                        fe5e_fpos_sync_or_get(&g_fpos, prev, tx, tz, &pwx, &pwz);
                        fe5e_fpos_sync_or_get(&g_fpos, u,    tx, tz, &uwx, &uwz);
                        float tcx = (float)tx + 0.5f, tcz = (float)tz + 0.5f;
                        float pd2 = (pwx - tcx) * (pwx - tcx) + (pwz - tcz) * (pwz - tcz);
                        float ud2 = (uwx - tcx) * (uwx - tcx) + (uwz - tcz) * (uwz - tcz);

                        uint32_t mover = (ud2 >= pd2) ? u : prev;
                        float mwx = (mover == u) ? uwx : pwx;
                        float mwz = (mover == u) ? uwz : pwz;
                        if (mover == prev) {
                            owner[(int)tz][(int)tx] = u;
                        }

                        FmTerrainQueryCtx tq;
                        init_terrain_query_ctx(ctx, mover, &tq);
                        int8_t ntx = tx, ntz = tz;
                        if (fm_pick_free_logical_tile(ctx, mi, mover, &tq, mwx, mwz, &ntx, &ntz) &&
                            (ntx != tx || ntz != tz)) {
                            if (fm_writable(ctx, mover + 0x90u, 2u)) {
                                wr8(ctx, mover + 0x90u, (uint8_t)ntx);
                                wr8(ctx, mover + 0x91u, (uint8_t)ntz);
                            }
                            /* Keep stowed Pair-Up partner synced to Lead's logical tile */
                            uint32_t mfl = rd32(ctx, mover + 0x94u);
                            uint32_t partner = rd32(ctx, mover + 0x70u);
                            if ((mfl & 0x02u) != 0u && partner >= 0x00100000u &&
                                fm_writable(ctx, partner + 0x90u, 2u)) {
                                wr8(ctx, partner + 0x90u, (uint8_t)ntx);
                                wr8(ctx, partner + 0x91u, (uint8_t)ntz);
                            }
                            /* Preserve continuous visual coordinates with zero sprite jump! */
                            fe5e_fpos_set(&g_fpos, mover, mwx, mwz, ntx, ntz);
                            owner[(int)ntz][(int)ntx] = mover;
                            need_rebuild = true;
                            fe5e_log_cat(
                                FE5E_LVL_INFO, FE5E_CAT_MOVE,
                                "[5E MOVE] Repaired logical tile collision at (%d,%d): reassigned 0x%08X -> (%d,%d) (visual=(%.2f,%.2f))",
                                (int)tx, (int)tz, mover, (int)ntx, (int)ntz, mwx, mwz
                            );
                        }
                    } else {
                        owner[(int)tz][(int)tx] = u;
                    }

                    /* Detect missing/stale MapInfo+0x452 (unconditional all-unit grid, immune to
                     * fog-of-war!) ONLY when this tile isn't still an unresolvable collision. */
                    int8_t cur_tx = (int8_t)rd8(ctx, u + 0x90u);
                    int8_t cur_tz = (int8_t)rd8(ctx, u + 0x91u);
                    uint8_t slot  = rd8(ctx, u + 0x8Cu);
                    if (slot != 0u && cur_tx >= 0 && cur_tx < 32 && cur_tz >= 0 && cur_tz < 32 &&
                        owner[(int)cur_tz][(int)cur_tx] == u) {
                        uint32_t cell = (uint32_t)(int)cur_tx | ((uint32_t)(int)cur_tz << 5);
                        if (rd8(ctx, mi + 0x452u + cell) != slot) {
                            need_rebuild = true;
                        }
                    }
                }
            }
            u = rd32(ctx, u + 0x0Cu);
        }
    }

    if (need_rebuild) {
        fm_call_guest(ctx, 0x002F712Cu, f_002F712C, mi + 0x52u, 0u, 0u, 0u);
        fm_call_guest(ctx, 0x002F6ED4u, f_002F6ED4, mi + 0xB85Cu, 0u, 0u, 0u);
        fm_mark_minimap_dirty(ctx, mi);
        g_idle_force_card_refresh = true;
    }
}

void fe5e_free_move_on_idle_tick_pre(Context *ctx, uint32_t human_ptr) {
    (void)human_ptr;
    if (!fm_is_free_cursor_active(ctx)) return;
    g_idle_active_frame = rd32(ctx, FE_FRAME_COUNTER_ADDR);

    /* MapSeqHuman::TickIdle only runs during active player idle map browse:
     * clear any stale move/cancel flags and guarantee the overworld cursor's
     * visibility bits (cursor+0x38 & 0x03) are restored so it can NEVER go invisible
     * after [Y] menu B-cancel, direct walk commits, Pair Up, or phase transitions! */
    g_ghost.active       = false;
    g_bg3_cancel_to_idle = false;

    uint32_t mi     = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    fm_repair_occupancy_grid_if_needed(ctx, mi);
    uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
    if (cursor >= 0x00100000u && fm_writable(ctx, cursor, 0x40u)) {
        if (g_bg3_restore_cursor) {
            g_bg3_restore_cursor = false;
            wrf32(ctx, cursor + 0x04u, g_bg3_restore_cx);
            wrf32(ctx, cursor + 0x08u, g_bg3_restore_cz);
            wrf32(ctx, cursor + 0x0Cu, g_bg3_restore_cx);
            wrf32(ctx, cursor + 0x10u, g_bg3_restore_cz);
            wrf32(ctx, cursor + 0x14u, g_bg3_restore_cx);
            wrf32(ctx, cursor + 0x18u, g_bg3_restore_cz);
            /* Cancel any integer-tile glide started by CancelMove (f_002DCAB0) */
            wr32(ctx, cursor + 0x38u, rd32(ctx, cursor + 0x38u) & ~0x10u);
        }

        uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
        uint8_t active_fac = (ms >= 0x00100000u) ? rd8(ctx, ms + 0x08u) : 0u;
        if (active_fac == 0u && !g_brackets_restore.active && !g_glove_restore.active) {
            uint32_t cfl = rd32(ctx, cursor + 0x38u);
            if ((cfl & 0x03u) == 0u) {
                wr32(ctx, cursor + 0x38u, cfl | 0x03u);
            }
        }
    }
}

/* Returns a Unit* needing a native yield-safe tail-call to f_002EB31C (ShowUnitCard)
 * so RomFS portrait loads (EXIT_SVC) complete cleanly without fm_call_guest swallowing SVC! */
uint32_t fe5e_free_move_on_idle_tick_post(Context *ctx, uint32_t human_ptr) {
    if (!fm_is_free_cursor_active(ctx) || g_ghost.active) return 0u;
    if (human_ptr < 0x00100000u) return 0u;

    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u) return 0u;
    uint32_t cursor = rd32(ctx, mi + 0x18u);
    if (cursor < 0x00100000u) return 0u;

    /* Always keep Awakening's square hover-range overlay OFF in Free Movement idle browse! */
    uint32_t map_render = rd32(ctx, mi + 0x20u);
    if (map_render >= 0x00100000u) {
        uint32_t range_ov = rd32(ctx, map_render + 0x0Cu);
        if (range_ov >= 0x00100000u) {
            fm_call_guest(ctx, 0x002DC7B0u, f_002DC7B0, range_ov, 0u, 0u, 0u);
        }
        /* Keep Battle Prep free-pickup state synced with Awakening's B-cancel (prep_ov + 0x08 < 0) */
        if (g_prep_pick_unit != 0u) {
            if (!fm_is_in_battle_prep(ctx)) {
                g_prep_pick_unit = 0u;
            } else {
                uint32_t prep_ov = rd32(ctx, map_render + 0x08u);
                if (prep_ov >= 0x00100000u && (int32_t)rd32(ctx, prep_ov + 0x08u) < 0) {
                    g_prep_pick_unit = 0u;
                }
            }
        }
    }

    float cx = rdf32(ctx, cursor + 0x04u);
    float cz = rdf32(ctx, cursor + 0x08u);
    uint32_t hov = fm_find_unit_at_cursor(ctx, cx, cz, FE5E_CURSOR_HOVER_RADIUS);
    uint32_t card_unit = 0u;

    if (hov != g_idle_hovered_unit || (g_idle_force_card_refresh && hov >= 0x00100000u)) {
        bool unit_changed = (hov != g_idle_hovered_unit);
        g_idle_hovered_unit = hov;
        g_idle_force_card_refresh = false;

        if (unit_changed) {
            /* Stop previous hovered unit's idle march animation */
            uint32_t prev_march = rd32(ctx, human_ptr + 0x2Cu);
            if (prev_march >= 0x00100000u && prev_march != hov) {
                uint32_t pa = rd32(ctx, prev_march + 0x7Cu);
                if (pa >= 0x00100000u) {
                    fm_call_guest(ctx, 0x002EBE54u, f_002EBE54, pa, 1u, 0u, 0u);
                }
                wr32(ctx, human_ptr + 0x2Cu, 0u);
            }
        }

        if (hov >= 0x00100000u) {
            if (unit_changed) {
                uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
                uint8_t active_fac = (ms >= 0x00100000u) ? rd8(ctx, ms + 0x08u) : 0u;
                uint32_t ufl = rd32(ctx, hov + 0x94u);
                if (get_unit_faction(ctx, hov) == active_fac && (ufl & 1u) == 0u) {
                    uint32_t ha = rd32(ctx, hov + 0x7Cu);
                    if (ha >= 0x00100000u) {
                        fm_call_guest(ctx, 0x002DC6B4u, f_002DC6B4, ha, 1u, 0u, 0u);
                        wr32(ctx, human_ptr + 0x2Cu, hov);
                    }
                }
            }
            /* Hand back to f_00177040 for native yield-safe tail-call to f_002EB31C!
             * Guard against redundant ShowUnitCard calls when MapPanel (*0x004D619C) is
             * ALREADY displaying this exact unit (f_002EB31C unconditionally wipes HelpManager
             * via f_002C8FC4 -> f_002B78FC, which cancels bottom-screen tooltips mid-click!). */
            bool already_shown = false;
            if (!unit_changed) {
                uint32_t mp = rd32(ctx, 0x004D619Cu);
                if (mp >= 0x00100000u && rd32(ctx, mp + 0x40u) == hov) {
                    already_shown = true;
                }
            }
            if (!already_shown) {
                card_unit = hov;
            }
        }
    }

    /* Update Awakening's bottom-screen Terrain Boost card smoothly whenever crossing tiles */
    int tx = (int)floorf(cx);
    int tz = (int)floorf(cz);
    if (tx >= 0 && tx < 32 && tz >= 0 && tz < 32 &&
        (tx != g_idle_last_terrain_tx || tz != g_idle_last_terrain_tz)) {
        g_idle_last_terrain_tx = tx;
        g_idle_last_terrain_tz = tz;
        fm_call_guest(ctx, 0x002DD294u, NULL, human_ptr, (uint32_t)tx, (uint32_t)tz, 0u);
    }

    return card_unit;
}

void f_00177C50(Context *ctx) {
    if (ctx->r[15] == 0x00177C50u) {
        g_select_restore.active = false;
        if (fm_is_free_cursor_active(ctx)) {
            uint32_t mi     = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
            uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
            if (cursor >= 0x00100000u) {
                float cx = rdf32(ctx, cursor + 0x04u);
                float cz = rdf32(ctx, cursor + 0x08u);
                uint32_t u = fm_find_unit_at_cursor(ctx, cx, cz, FE5E_CURSOR_HOVER_RADIUS);
                if (u >= 0x00100000u && fe5e_downed_is_downed(u)) {
                    u = 0u; /* Cannot select/command a BG3 Downed unit */
                }
                fm_cursor_grid_swap_begin(ctx, &g_select_restore, mi, cursor, u);
            }
        }
    }

    __orig_f_00177C50(ctx);

    if (ctx->exit == EXIT_NONE && g_select_restore.active) {
        fm_cursor_grid_swap_end(ctx, &g_select_restore);
        g_idle_force_card_refresh = true;
    }
}

/* Hook: f_0017697C — MapSeqHuman::ToggleEnemyDangerRange
 * Ensures pressing A/B to toggle an enemy's individual Danger Range targets the EXACT
 * enemy under our continuous circular cursor (never an adjacent unit sharing the integer cell!). */
void f_0017697C(Context *ctx) {
    if (ctx->r[15] == 0x0017697Cu) {
        g_danger_restore.active = false;
        if (fm_is_free_cursor_active(ctx)) {
            uint32_t mi     = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
            uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
            if (cursor >= 0x00100000u) {
                float cx = rdf32(ctx, cursor + 0x04u);
                float cz = rdf32(ctx, cursor + 0x08u);
                uint32_t u = fm_find_unit_at_cursor(ctx, cx, cz, FE5E_CURSOR_HOVER_RADIUS);
                fm_cursor_grid_swap_begin(ctx, &g_danger_restore, mi, cursor, u);
            }
        }
    }

    __orig_f_0017697C(ctx);

    if (ctx->exit == EXIT_NONE && g_danger_restore.active) {
        fm_cursor_grid_swap_end(ctx, &g_danger_restore);
        g_idle_force_card_refresh = true;
    }
}

/* Hook: f_002DD704 — MapSeqHuman::FindNextCycleUnit(human, cur_unit)
 * Supplies the exact continuous-hovered unit as cur_unit and records the chosen target unit
 * so JumpToTile (f_003F2A3C) lands squarely on THAT unit's continuous (wx, wz)! */
static bool g_l_cycle_active = false;

void f_002DD704(Context *ctx) {
    if (ctx->r[15] == 0x002DD704u) {
        g_l_cycle_active = false;
        if (fm_is_free_cursor_active(ctx)) {
            g_l_cycle_active = true;
            uint32_t mi     = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
            uint32_t cursor = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x18u) : 0u;
            if (cursor >= 0x00100000u) {
                float cx = rdf32(ctx, cursor + 0x04u);
                float cz = rdf32(ctx, cursor + 0x08u);
                ctx->r[1] = fm_find_unit_at_cursor(ctx, cx, cz, FE5E_CURSOR_HOVER_RADIUS);
            }
        }
    }

    __orig_f_002DD704(ctx);

    if (ctx->exit == EXIT_NONE && g_l_cycle_active) {
        g_l_cycle_active = false;
        uint32_t chosen = ctx->r[0];
        if (chosen >= 0x00100000u) {
            g_last_l_cycle_unit       = chosen;
            g_last_l_cycle_frame      = rd32(ctx, FE_FRAME_COUNTER_ADDR);
            g_idle_force_card_refresh = true;
        }
    }
}

void f_003F2A3C(Context *ctx) {
    if (ctx->r[15] == 0x003F2A3Cu) {
        g_jump_post.active = false;
        if (fm_is_free_cursor_active(ctx)) {
            g_jump_post.active     = true;
            g_jump_post.cursor_ptr = ctx->r[0];
            g_jump_post.tx         = (int32_t)ctx->r[1];
            g_jump_post.tz         = (int32_t)ctx->r[2];
        }
    }

    __orig_f_003F2A3C(ctx);

    if (ctx->exit == EXIT_NONE && g_jump_post.active) {
        uint32_t cursor = g_jump_post.cursor_ptr;
        int32_t tx      = g_jump_post.tx;
        int32_t tz      = g_jump_post.tz;
        g_jump_post.active = false;

        uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
        if (mi >= 0x00100000u && cursor >= 0x00100000u && tx >= 0 && tx < 32 && tz >= 0 && tz < 32) {
            uint32_t u = 0u;
            /* 0. If L-button cycler (f_002DD704) just chose a specific unit on this tile, use it directly! */
            if (g_last_l_cycle_unit >= 0x00100000u) {
                uint32_t cur_f = rd32(ctx, FE_FRAME_COUNTER_ADDR);
                if ((cur_f - g_last_l_cycle_frame) <= 1u &&
                    (int32_t)(int8_t)rd8(ctx, g_last_l_cycle_unit + 0x90u) == tx &&
                    (int32_t)(int8_t)rd8(ctx, g_last_l_cycle_unit + 0x91u) == tz) {
                    u = g_last_l_cycle_unit;
                }
                g_last_l_cycle_unit = 0u;
            }
            /* 1. Check active MapTarget entries so Target Select always resolves the exact target unit */
            if (u < 0x00100000u) {
                uint32_t map_target = rd32(ctx, mi + 0x1Cu);
                if (map_target >= 0x00100000u) {
                    int32_t cnt = (int32_t)rd32(ctx, map_target + 0x608u);
                    if (cnt > 0 && cnt <= 64) {
                        for (int32_t ti = 0; ti < cnt; ++ti) {
                            uint32_t ent = map_target + 0x08u + (uint32_t)ti * 12u;
                            int8_t etx = (int8_t)rd8(ctx, ent + 0x05u);
                            int8_t etz = (int8_t)rd8(ctx, ent + 0x06u);
                            uint32_t tu = rd32(ctx, ent + 0x00u);
                            if (etx == (int8_t)tx && etz == (int8_t)tz && tu >= 0x00100000u) {
                                u = tu;
                                break;
                            }
                        }
                    }
                }
            }
            /* 2. Fall back to primary & mirror unit grids */
            if (u < 0x00100000u) {
                u = fm_call_guest(ctx, 0x002EB280u, f_002EB280, mi + 0x52u, (uint32_t)tx, (uint32_t)tz, 0u);
            }
            if (u < 0x00100000u) {
                u = fm_call_guest(ctx, 0x002EB280u, f_002EB280, mi + 0x452u, (uint32_t)tx, (uint32_t)tz, 0u);
            }
            if (u >= 0x00100000u) {
                float wx = (float)tx + 0.5f, wz = (float)tz + 0.5f;
                fm_get_live_unit_pos(ctx, u, &wx, &wz);
                wrf32(ctx, cursor + 0x14u, wx);
                wrf32(ctx, cursor + 0x18u, wz);
                if (rd32(ctx, cursor + 0x28u) <= 1u) {
                    wrf32(ctx, cursor + 0x04u, wx);
                    wrf32(ctx, cursor + 0x08u, wz);
                    wrf32(ctx, cursor + 0x0Cu, wx);
                    wrf32(ctx, cursor + 0x10u, wz);
                }
            }
        }
    }
}

/* ============================================================================
 * Hook 5: f_0038F680 — ProcMoveCommon::Tick
 * Smoothly walks the real MapActor (and Paired-Up partner!) along our exact
 * recorded curved ghost trail polyline, updating 3D height, 8-way camera-relative
 * facing, and smooth camera tracking!
 * ============================================================================ */
void f_0038F680(Context *ctx) {
    /* Smooth direct glide for Free-Placement Separate partner drop! */
    if (ctx->r[15] == 0x0038F680u && g_sep_pending.active && !g_sep_pending.glide_done) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t proc  = ctx->r[0];
        uint32_t actor = (proc >= 0x00100000u) ? rd32(ctx, proc + 0x2Cu) : 0u;
        uint32_t unit  = (actor >= 0x00100000u) ? rd32(ctx, actor + 0x00u) : 0u;
        if (cfg && cfg->enable_free_movement && unit != 0u && unit == g_sep_pending.partner_unit) {
            if (g_sep_pending.proc_ptr == 0u) {
                g_sep_pending.proc_ptr = proc;
                g_sep_pending.t        = 0.0f;
                float ax = rdf32(ctx, actor + 0x04u);
                float az = rdf32(ctx, actor + 0x0Cu);
                if (ax > 0.01f || az > 0.01f) {
                    g_sep_pending.start_wx = ax;
                    g_sep_pending.start_wz = az;
                }
            }

            float dx   = g_sep_pending.wx - g_sep_pending.start_wx;
            float dz   = g_sep_pending.wz - g_sep_pending.start_wz;
            float dist = sqrtf(dx * dx + dz * dz);

            uint32_t fast_ptr = rd32(ctx, 0x004D5E0Cu);
            float speed = 0.165f;
            if (fast_ptr >= 0x00100000u &&
                fm_call_guest(ctx, 0x002CB4B0u, f_002CB4B0, fast_ptr, 0u, 0u, 0u) != 0u) {
                speed *= 2.0f;
            }
            if (dist < 0.05f) {
                g_sep_pending.t = 1.0f;
            } else {
                g_sep_pending.t += speed / dist;
                if (g_sep_pending.t > 1.0f) g_sep_pending.t = 1.0f;
            }

            float wx = g_sep_pending.start_wx + dx * g_sep_pending.t;
            float wz = g_sep_pending.start_wz + dz * g_sep_pending.t;
            float wy = sample_map_height(ctx, wx, wz, true);
            wrf32(ctx, actor + 0x04u, wx);
            wrf32(ctx, actor + 0x08u, wy);
            wrf32(ctx, actor + 0x0Cu, wz);

            if (dist > 1e-4f && ensure_scratch_buf(ctx)) {
                uint32_t p_vel = g_scratch_buf + 0xA0u;
                wrf32(ctx, p_vel + 0x00u, (dx / dist) * 0.25f);
                wrf32(ctx, p_vel + 0x04u, 0.0f);
                wrf32(ctx, p_vel + 0x08u, (dz / dist) * 0.25f);
                fm_call_guest(ctx, 0x00282144u, f_00282144, actor, p_vel, 0u, 0u);
            }

            if (g_sep_pending.t >= 1.0f) {
                fe5e_fpos_set(&g_fpos, unit, g_sep_pending.wx, g_sep_pending.wz,
                              g_sep_pending.tx, g_sep_pending.tz);
                if (dist > 1e-4f) {
                    fe5e_camera_set_unit_facing_deg(unit, atan2f(dx, -dz) * (180.0f / 3.14159265f));
                }
                g_sep_pending.glide_done = true;
                g_sep_pending.proc_ptr   = 0u;
                fm_call_guest(ctx, 0x0030FCA8u, f_0030FCA8, proc, 0u, 0u, 0u);
            }
            ctx->r[15] = ctx->r[14];
            return;
        }
    }

    if (ctx->r[15] == 0x0038F680u && g_walk.armed) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t proc  = ctx->r[0];
        uint32_t actor = (proc >= 0x00100000u) ? rd32(ctx, proc + 0x2Cu) : 0u;
        uint32_t unit  = (actor >= 0x00100000u) ? rd32(ctx, actor + 0x00u) : 0u;

        bool is_lead    = (unit != 0u && unit == g_walk.unit_ptr);
        bool is_partner = (unit != 0u && g_walk.partner_ptr != 0u && unit == g_walk.partner_ptr);

        if (cfg && cfg->enable_free_movement && (is_lead || is_partner)) {
            if (is_lead && g_walk.lead_proc == 0u) {
                g_walk.lead_proc = proc;
                g_walk.animating = true;
                g_walk.arc_pos   = 0.0f;
            }
            if (is_partner && g_walk.partner_proc == 0u) {
                g_walk.partner_proc = proc;
                g_walk.partner_arc  = -0.45f; /* Partner trails smoothly 0.45u behind Lead */
            }

            /* Respect Awakening's native fast-move speed (A held = 2x speed) */
            uint32_t fast_ptr = rd32(ctx, 0x004D5E0Cu);
            float speed = 0.165f;
            if (fast_ptr >= 0x00100000u &&
                fm_call_guest(ctx, 0x002CB4B0u, f_002CB4B0, fast_ptr, 0u, 0u, 0u) != 0u) {
                speed *= 2.0f;
            }

            float *cur_arc = is_lead ? &g_walk.arc_pos : &g_walk.partner_arc;
            *cur_arc += speed;

            float sample_arc = (*cur_arc < 0.0f) ? 0.0f : *cur_arc;
            bool finished = (*cur_arc >= g_walk.total_arc);
            if (finished) sample_arc = g_walk.total_arc;

            float wx = 0.0f, wz = 0.0f, tx = 0.0f, tz = 1.0f;
            if (fe5e_ghost_sample_at_arc(&g_walk.trail, sample_arc, &wx, &wz, &tx, &tz)) {
                float wy = sample_map_height(ctx, wx, wz, true);
                wrf32(ctx, actor + 0x04u, wx);
                wrf32(ctx, actor + 0x08u, wy);
                wrf32(ctx, actor + 0x0Cu, wz);

                /* Drive Awakening's 8-way walk animation + our persistent camera-relative facing! */
                if (ensure_scratch_buf(ctx)) {
                    uint32_t p_vel = g_scratch_buf + 0xA0u;
                    wrf32(ctx, p_vel + 0x00u, tx * 0.25f);
                    wrf32(ctx, p_vel + 0x04u, 0.0f);
                    wrf32(ctx, p_vel + 0x08u, tz * 0.25f);
                    fm_call_guest(ctx, 0x00282144u, f_00282144, actor, p_vel, 0u, 0u);
                }

                /* Keep camera tracking smoothly with the walking Lead unit */
                if (is_lead) {
                    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
                    uint32_t cam = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x14u) : 0u;
                    if (cam >= 0x00100000u) {
                        fm_call_guest_vfp(
                            ctx, 0x002CC4A8u, NULL, cam, 0u, 0u, 0u,
                            wx, wz, NULL, NULL, NULL
                        );
                    }
                }
            }

            if (finished) {
                if (is_lead) {
                    g_walk.animating     = false;
                    g_walk.walk_finished = true;
                    g_walk.lead_proc     = 0u;
                    g_calcpos_log_unit   = unit;
                    fe5e_camera_set_unit_facing_deg(unit, g_walk.trail.facing_deg);
                    fe5e_trace_json(
                        FE5E_CAT_MOVE, "walk_finish",
                        "\"unit\":\"0x%08X\",\"wx\":%.2f,\"wz\":%.2f,\"unit_t\":[%d,%d]",
                        unit, wx, wz,
                        (int)(int8_t)rd8(ctx, unit + 0x90u),
                        (int)(int8_t)rd8(ctx, unit + 0x91u)
                    );
                } else {
                    g_walk.partner_proc  = 0u;
                }
                fm_call_guest(ctx, 0x0030FCA8u, f_0030FCA8, proc, 0u, 0u, 0u); /* Proc::Break -> finish cleanly! */
            }

            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_0038F680(ctx);
}

/* ============================================================================
 * Hook 6: f_002F729C — MapActor::SyncPosFromUnit(MapActor *actor, int sync_partner)
 * Native f_002F729C immediately calls f_002CB3F0 (CalcWorldPos) which ALREADY
 * applies our continuous (wx + pair_dx, wy, wz + pair_dz) while preserving
 * Awakening's exact Pair-Up Lead/Backline side-by-side offset!
 * Here we simply mirror Lead's continuous g_fpos entry onto its Paired-Up
 * partner BEFORE __orig_f_002F729C runs so Switch & Pair-Up stay 100% locked!
 * ============================================================================ */
void f_002F729C(Context *ctx) {
    if (ctx->r[15] == 0x002F729Cu) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t actor = ctx->r[0];
        if (cfg && cfg->enable_free_movement && actor >= 0x00100000u) {
            uint32_t u = rd32(ctx, actor + 0x00u);
            if (u >= 0x00100000u && g_sep_pending.active && u == g_sep_pending.partner_unit) {
                int8_t stx = (int8_t)rd8(ctx, u + 0x90u);
                int8_t stz = (int8_t)rd8(ctx, u + 0x91u);
                if ((rd32(ctx, u + 0x94u) & 4u) == 0u &&
                    stx == g_sep_pending.tx && stz == g_sep_pending.tz) {
                    fe5e_fpos_set(&g_fpos, u, g_sep_pending.wx, g_sep_pending.wz, stx, stz);
                    g_sep_pending.active = false;
                }
            }
            if (u >= 0x00100000u && (rd32(ctx, u + 0x94u) & 2u) != 0u) {
                uint32_t p = rd32(ctx, u + 0x70u);
                if (p >= 0x00100000u) {
                    int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
                    int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
                    const Fe5eFreePosEntry *eu = fe5e_fpos_find_const(&g_fpos, u);
                    const Fe5eFreePosEntry *ep = fe5e_fpos_find_const(&g_fpos, p);
                    /* If Lead was just switched in from backline and partner holds the
                     * authoritative continuous pos for (tx,tz), inherit it before CalcWorldPos! */
                    if ((!eu || eu->tile_x != tx || eu->tile_z != tz) &&
                        ep && ep->tile_x == tx && ep->tile_z == tz) {
                        fe5e_fpos_copy(&g_fpos, p, u);
                    } else if (eu && eu->tile_x == tx && eu->tile_z == tz) {
                        fe5e_fpos_copy(&g_fpos, u, p);
                    }
                }
            }
        }
    }

    __orig_f_002F729C(ctx);
}

/* ============================================================================
 * Hook 7: f_002CB3F0 — MapActor::CalcWorldPos(MapActor *actor) -> vfp[0..2]
 * The root world-position calculator called by ProcMoveCommon::End (f_002C225C),
 * SyncPosFromUnit (f_002F729C), Pair-Up, Switch, and Combat End!
 * Overrides vfp[0..2] with our authoritative continuous (wx, wy, wz) while
 * preserving Awakening's exact Pair-Up Lead/Backline visual offset!
 * ============================================================================ */
static uint32_t g_calcpos_actor = 0u;

void f_002CB3F0(Context *ctx) {
    if (ctx->r[15] == 0x002CB3F0u) {
        g_calcpos_actor = ctx->r[0];
    }

    __orig_f_002CB3F0(ctx);

    if (ctx->exit == EXIT_NONE && g_calcpos_actor >= 0x00100000u) {
        uint32_t actor = g_calcpos_actor;
        g_calcpos_actor = 0u;

        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_movement) {
            uint32_t u = rd32(ctx, actor + 0x00u);
            if (u >= 0x00100000u) {
                int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
                int8_t tz = (int8_t)rd8(ctx, u + 0x91u);

                /* Commit pending Free-Placement Separate continuous position the instant partner lands */
                if (g_sep_pending.active && u == g_sep_pending.partner_unit &&
                    (rd32(ctx, u + 0x94u) & 4u) == 0u &&
                    tx == g_sep_pending.tx && tz == g_sep_pending.tz) {
                    fe5e_fpos_set(&g_fpos, u, g_sep_pending.wx, g_sep_pending.wz, tx, tz);
                    g_sep_pending.active = false;
                }

                /* Preserve Awakening's exact Pair-Up Lead/Backline delta just computed in vfp[0,2] */
                float orig_x = u2f(ctx->vfp[0]);
                float orig_z = u2f(ctx->vfp[2]);
                float pair_dx = orig_x - ((float)tx + 0.5f);
                float pair_dz = orig_z - ((float)tz + 0.5f);

                uint32_t target_u = u;
                if ((rd32(ctx, u + 0x94u) & 4u) != 0u) {
                    uint32_t lead = rd32(ctx, u + 0x70u);
                    if (lead >= 0x00100000u) target_u = lead;
                }

                float wx = 0.0f, wz = 0.0f;
                bool use_cont = false;
                const Fe5eFreePosEntry *e = fe5e_fpos_find_const(&g_fpos, target_u);
                if (e && e->tile_x == tx && e->tile_z == tz) {
                    wx = e->wx;
                    wz = e->wz;
                    use_cont = true;
                } else if (target_u == u && e) {
                    /* Guard: never revert while walk is still armed/in-progress before f_0026DC88 updates Unit+0x90/0x91! */
                    if (g_walk.armed && g_walk.unit_ptr == u && !g_walk.walk_finished &&
                        e->has_pending_undo && e->prev_tx == tx && e->prev_tz == tz) {
                        wx = e->prev_wx;
                        wz = e->prev_wz;
                        use_cont = true;
                    } else if (e->has_pending_undo && e->prev_tx == tx && e->prev_tz == tz &&
                               fe5e_fpos_revert_pending(&g_fpos, u, &wx, &wz)) {
                        g_walk.armed = false;
                        g_walk.animating = false;
                        use_cont = true;
                    } else {
                        fe5e_fpos_set(&g_fpos, u, (float)tx + 0.5f, (float)tz + 0.5f, tx, tz);
                    }
                }

                if (use_cont) {
                    float fx = wx + pair_dx;
                    float fz = wz + pair_dz;
                    float fy = sample_map_height(ctx, fx, fz, true);
                    ctx->vfp[0] = f2u(fx);
                    ctx->vfp[1] = f2u(fy);
                    ctx->vfp[2] = f2u(fz);
                    if (g_calcpos_log_unit == u) {
                        g_calcpos_log_unit = 0u;
                        fe5e_trace_json(
                            FE5E_CAT_MOVE, "calcpos_after_walk",
                            "\"unit\":\"0x%08X\",\"use_cont\":1,\"orig\":[%.2f,%.2f],\"out\":[%.2f,%.2f],\"tile\":[%d,%d]",
                            u, orig_x, orig_z, fx, fz, (int)tx, (int)tz
                        );
                    }
                } else if (g_calcpos_log_unit == u) {
                    g_calcpos_log_unit = 0u;
                    fe5e_trace_json(
                        FE5E_CAT_MOVE, "calcpos_after_walk",
                        "\"unit\":\"0x%08X\",\"use_cont\":0,\"orig\":[%.2f,%.2f],\"tile\":[%d,%d]",
                        u, orig_x, orig_z, (int)tx, (int)tz
                    );
                }
            }
        }
    }
}

/* ============================================================================
 * Hook 7b: f_002CBC3C — MapBattle::GlideActorToPos(actor, battle_proc, dest_vec3, speed)
 *
 * When invoked by MapBattle's Overworld Dual/Pair-Up staging helpers:
 *   - f_00197A3C (0x00197A3C..0x00197C50): MoveDualPartnersToBattlePos
 *   - f_00198138 (0x00198138..0x001983B0): SpreadDualPartnersForBattle
 * vanilla computes dest_vec3 around the side lead's integer tile center
 * (lead_tx + 0.5, lead_tz + 0.5) ± 0.25, ignoring Free Movement's continuous
 * g_fpos and pulling adjacent/paired units toward grid centers or cliffs.
 *
 * Leaf-safe pre-hook (zero nested guest calls, zero static state across yields):
 * shifts dest_vec3 to center around the side lead's authoritative continuous
 * g_fpos while clamping away from impassable/cliff tiles. LR gating guarantees
 * attacker melee lunge (f_00196CD8) and post-lunge return (f_00199A18) are
 * never touched.
 * ============================================================================ */
void f_002CBC3C(Context *ctx) {
    if (ctx->r[15] == 0x002CBC3Cu) {
        uint32_t lr = ctx->r[14];
        bool from_dual_stage =
            (lr >= 0x00197A3Cu && lr <= 0x00197C50u) ||
            (lr >= 0x00198138u && lr <= 0x001983B0u);
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (from_dual_stage && cfg && cfg->enable_free_movement) {
            uint32_t actor = ctx->r[0];
            uint32_t bp    = ctx->r[1];
            uint32_t dest  = ctx->r[2];
            if (actor >= 0x00100000u && bp >= 0x00100000u &&
                dest >= 0x00100000u && fm_writable(ctx, dest, 12u)) {
                uint32_t u = rd32(ctx, actor + 0x00u);
                if (u >= 0x00100000u) {
                    uint32_t u0 = rd32(ctx, bp + 0x4Cu); /* Side 0 Main/Lead */
                    uint32_t u1 = rd32(ctx, bp + 0x50u); /* Side 1 Main/Lead */
                    uint32_t s0 = rd32(ctx, bp + 0x54u); /* Side 0 Support */
                    uint32_t s1 = rd32(ctx, bp + 0x58u); /* Side 1 Support */
                    uint32_t lead_u = 0u;
                    if (u == u0 || u == s0) {
                        lead_u = u0;
                    } else if (u == u1 || u == s1) {
                        lead_u = u1;
                    }
                    if (lead_u >= 0x00100000u) {
                        int8_t lead_tx = (int8_t)rd8(ctx, lead_u + 0x90u);
                        int8_t lead_tz = (int8_t)rd8(ctx, lead_u + 0x91u);
                        float lead_wx = 0.0f, lead_wz = 0.0f;
                        fe5e_fpos_sync_or_get(&g_fpos, lead_u, lead_tx, lead_tz, &lead_wx, &lead_wz);

                        float vx = rdf32(ctx, dest + 0x00u);
                        float vz = rdf32(ctx, dest + 0x08u);
                        float min_x, min_z, max_x, max_z;
                        get_map_playable_bounds(ctx, &min_x, &min_z, &max_x, &max_z);

                        FmTerrainQueryCtx tq;
                        init_terrain_query_ctx(ctx, u, &tq);

                        float out_x = vx, out_z = vz;
                        fe5e_compute_dual_stage_pos(
                            vx, vz,
                            lead_tx, lead_tz,
                            lead_wx, lead_wz,
                            min_x, min_z, max_x, max_z,
                            fm_query_terrain_cost, &tq,
                            &out_x, &out_z
                        );
                        wrf32(ctx, dest + 0x00u, out_x);
                        wrf32(ctx, dest + 0x08u, out_z);
                    }
                }
            }
        }
    }

    __orig_f_002CBC3C(ctx);
}

/* ============================================================================
 * Hook 8: f_003F7738 — MapGrid::Draw(MapGrid *grid)
 * Cleanly hides Awakening's square floor grid & map-border lines whenever
 * Pillar 3 Free Movement is enabled (zero side effects on unit sprites or terrain!).
 * ============================================================================ */
void f_003F7738(Context *ctx) {
    if (ctx->r[15] == 0x003F7738u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_movement) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003F7738(ctx);
}

/* ============================================================================
 * Hook 8b: f_002DACB8 — MapMove::CheckAmbushCollision(MapMove *mm, Unit *u)
 * In vanilla FE, f_00177ED4 calls f_002DACB8 -> f_003D9B10 to walk the legacy
 * cardinal tile list and check if an enemy sits on any intermediate tile.
 * With Free Movement, our curved trail already collides against walls & enemies;
 * bypassing this legacy L-path check prevents mind_id=0x18 (forced End Turn)!
 * ============================================================================ */
void f_002DACB8(Context *ctx) {
    if (ctx->r[15] == 0x002DACB8u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_movement && g_walk.armed && ctx->r[1] == g_walk.unit_ptr) {
            bool force_menu = g_bg3_force_open_menu;
            g_bg3_force_open_menu = false;
            if (cfg->enable_5e_actions && cfg->bg3_direct_move && !force_menu && g_walk.total_arc > 0.05f) {
                /* BG3 Commit-on-Move: return 1 so f_00177ED4 routes directly to Label 0x1C (MapSeqMind),
                 * walking smoothly along g_walk.trail, firing OAs, deducting only distance moved, and
                 * staying right there without popping open the Unit Command Menu! */
                fe5e_actions_arm_bg3_direct_move();
                ctx->r[0]  = 1u;
                ctx->r[15] = ctx->r[14];
                return;
            }
            ctx->r[0]  = 0u; /* Path already validated by continuous ghost engine -> Label 0x0B menu */
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_002DACB8(ctx);
}

/* ============================================================================
 * Hook 8c: f_002DD5D4 — MapTarget::Build(MapTarget *mt)
 * Replaces Awakening's legacy Manhattan integer-tile adjacency/range checks
 * (|dx|+|dz| == 1 / [min_r, max_r]) with true continuous Euclidean world-space
 * distance against Fe5eFreePosTable for Attack, Staff, Pair Up, Trade, Talk,
 * Dance, and Transfer!
 * ============================================================================ */
static void fm_map_target_append(
    Context *ctx,
    uint32_t mt,
    uint32_t target_u,
    uint8_t slot_mask,
    int8_t pref_slot
) {
    int32_t cnt = (int32_t)rd32(ctx, mt + 0x608u);
    if (cnt < 0 || cnt >= 120) return;

    uint32_t entry = mt + 0x08u + (uint32_t)cnt * 12u;
    if (!fm_writable(ctx, entry, 12u)) return;

    wr32(ctx, entry + 0x00u, target_u);
    uint32_t pos_u = target_u;
    if ((rd32(ctx, target_u + 0x94u) & 4u) != 0u) {
        uint32_t lead = rd32(ctx, target_u + 0x70u);
        if (lead >= 0x00100000u) pos_u = lead;
    }
    wr8(ctx, entry + 0x05u, rd8(ctx, pos_u + 0x90u));
    wr8(ctx, entry + 0x06u, rd8(ctx, pos_u + 0x91u));

    int8_t slot = pref_slot;
    if (slot_mask != 0u && slot < 0) {
        for (int b = 0; b < 5; ++b) {
            if ((slot_mask & (uint8_t)(1u << b)) != 0u) {
                slot = (int8_t)b;
                break;
            }
        }
    }
    wr8(ctx, entry + 0x07u, (uint8_t)slot);
    wr8(ctx, entry + 0x08u, slot_mask);

    wr32(ctx, mt + 0x608u, (uint32_t)(cnt + 1));
    if (slot_mask != 0u) {
        wr8(ctx, mt + 0x60Cu, rd8(ctx, mt + 0x60Cu) | slot_mask);
    }
}

static void fm_map_target_append_tile(Context *ctx, uint32_t mt, int8_t tx, int8_t tz) {
    int32_t cnt = (int32_t)rd32(ctx, mt + 0x608u);
    if (cnt < 0 || cnt >= 120) return;
    uint32_t entry = mt + 0x08u + (uint32_t)cnt * 12u;
    if (!fm_writable(ctx, entry, 12u)) return;

    wr32(ctx, entry + 0x00u, 0u);
    wr8(ctx,  entry + 0x04u, 0u);
    wr8(ctx,  entry + 0x05u, (uint8_t)tx);
    wr8(ctx,  entry + 0x06u, (uint8_t)tz);
    wr8(ctx,  entry + 0x07u, 0xFFu);
    wr8(ctx,  entry + 0x08u, 0u);
    wr32(ctx, mt + 0x608u, (uint32_t)(cnt + 1));
}

/*
 * Validates a continuous drop point (wx, wz) for Free-Placement Separate:
 *   1. Distance from lead (lead_wx, lead_wz) is within [FE5E_SEPARATE_MIN_R, FE5E_SEPARATE_MAX_R].
 *   2. Inside playable map bounds with body clearance margin.
 *   3. Terrain at (wx, wz), 4 cardinal body probes, and line-of-sight samples from lead
 *      are all passable for partner_u's movement type (respecting flying vs foot/cavalry!).
 *   4. No body-disc overlap with any live on-map unit (lead, allies, or enemies).
 *   5. Resolves an unoccupied, passable logical tile (out_tx, out_tz) for Awakening's MapGrid.
 */
static bool fm_separate_eval_spot(
    Context *ctx,
    uint32_t lead_u,
    uint32_t partner_u,
    float lead_wx,
    float lead_wz,
    float wx,
    float wz,
    int8_t *out_tx,
    int8_t *out_tz
) {
    (void)lead_u;
    if (partner_u < 0x00100000u) return false;

    float ldx = wx - lead_wx;
    float ldz = wz - lead_wz;
    float dist = sqrtf(ldx * ldx + ldz * ldz);
    if (dist < FE5E_SEPARATE_MIN_R - 0.005f || dist > FE5E_SEPARATE_MAX_R + 0.005f) {
        return false;
    }

    float min_x, min_z, max_x, max_z;
    get_map_playable_bounds(ctx, &min_x, &min_z, &max_x, &max_z);
    if (wx < min_x + 0.20f || wx > max_x - 0.20f ||
        wz < min_z + 0.20f || wz > max_z - 0.20f) {
        return false;
    }

    FmTerrainQueryCtx tq;
    init_terrain_query_ctx(ctx, partner_u, &tq);

    int base_tx = (int)floorf(wx);
    int base_tz = (int)floorf(wz);
    if (fm_query_terrain_cost(&tq, base_tx, base_tz) <= 0.0f) return false;

    /* 4 cardinal body-clearance probes so partner doesn't clip into walls/pillars/cliffs */
    const float r_clr = 0.20f;
    static const float clr_dx[4] = {  1.0f, -1.0f,  0.0f,  0.0f };
    static const float clr_dz[4] = {  0.0f,  0.0f,  1.0f, -1.0f };
    for (int i = 0; i < 4; ++i) {
        int ptx = (int)floorf(wx + clr_dx[i] * r_clr);
        int ptz = (int)floorf(wz + clr_dz[i] * r_clr);
        if (fm_query_terrain_cost(&tq, ptx, ptz) <= 0.0f) return false;
    }

    /* Line-of-sight / wall-obstruction probes from lead to drop point */
    static const float los_t[2] = { 0.35f, 0.65f };
    for (int i = 0; i < 2; ++i) {
        float mx = lead_wx + ldx * los_t[i];
        float mz = lead_wz + ldz * los_t[i];
        if (fm_query_terrain_cost(&tq, (int)floorf(mx), (int)floorf(mz)) <= 0.0f) {
            return false;
        }
    }

    /* Single scan of all live on-map units for body-disc overlap + MapGrid tile occupancy */
    uint32_t occ_rows[32];
    memset(occ_rows, 0, sizeof(occ_rows));
    const float min_sep = FE5E_UNIT_MIN_SEP - 0.02f;
    const float min_sep2 = min_sep * min_sep;

    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base >= 0x00100000u) {
        for (uint32_t fac = 0u; fac < 3u; ++fac) {
            uint32_t u = rd32(ctx, pool_base + fac * 0x0Cu);
            int guard = 0;
            while (u >= 0x00100000u && guard++ < 128) {
                if (u != partner_u) {
                    uint32_t fl = rd32(ctx, u + 0x94u);
                    uint8_t  hp = rd8(ctx, u + 0x8Fu);
                    if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u)) == 0u) {
                        int8_t utx = (int8_t)rd8(ctx, u + 0x90u);
                        int8_t utz = (int8_t)rd8(ctx, u + 0x91u);
                        if (utx >= 0 && utx < 32 && utz >= 0 && utz < 32) {
                            occ_rows[(uint32_t)utz] |= (1u << (uint32_t)utx);
                            float uwx = 0.0f, uwz = 0.0f;
                            fe5e_fpos_sync_or_get(&g_fpos, u, utx, utz, &uwx, &uwz);
                            float ddx = wx - uwx;
                            float ddz = wz - uwz;
                            if (ddx * ddx + ddz * ddz < min_sep2) {
                                return false;
                            }
                        }
                    }
                }
                u = rd32(ctx, u + 0x0Cu);
            }
        }
    }

    /* Resolve clean unoccupied logical tile for Awakening's MapGrid */
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    int tx_min = (int)floorf(min_x);
    int tz_min = (int)floorf(min_z);
    int tx_max = (int)ceilf(max_x) - 1;
    int tz_max = (int)ceilf(max_z) - 1;
    if (tx_min < 0) tx_min = 0;
    if (tz_min < 0) tz_min = 0;
    if (tx_max > 31) tx_max = 31;
    if (tz_max > 31) tz_max = 31;

    if (base_tx >= tx_min && base_tx <= tx_max && base_tz >= tz_min && base_tz <= tz_max &&
        (occ_rows[(uint32_t)base_tz] & (1u << (uint32_t)base_tx)) == 0u &&
        (mi < 0x00100000u || !fm_tile_occupied_by_other(ctx, mi, partner_u, base_tx, base_tz))) {
        if (out_tx) *out_tx = (int8_t)base_tx;
        if (out_tz) *out_tz = (int8_t)base_tz;
        return true;
    }

    for (int rad = 1; rad <= 3; ++rad) {
        int best_tx = -1, best_tz = -1;
        float best_d2 = 1e9f;
        for (int oz = -rad; oz <= rad; ++oz) {
            for (int ox = -rad; ox <= rad; ++ox) {
                if (ox == 0 && oz == 0) continue;
                if (rad > 1 && ox > -rad && ox < rad && oz > -rad && oz < rad) continue;
                int ntx = base_tx + ox;
                int ntz = base_tz + oz;
                if (ntx < tx_min || ntx > tx_max || ntz < tz_min || ntz > tz_max) continue;
                if ((occ_rows[(uint32_t)ntz] & (1u << (uint32_t)ntx)) != 0u) continue;
                if (mi >= 0x00100000u && fm_tile_occupied_by_other(ctx, mi, partner_u, ntx, ntz)) continue;
                if (fm_query_terrain_cost(&tq, ntx, ntz) <= 0.0f) continue;
                float cx = (float)ntx + 0.5f;
                float cz = (float)ntz + 0.5f;
                float d2 = (cx - wx) * (cx - wx) + (cz - wz) * (cz - wz);
                if (d2 < best_d2) {
                    best_d2 = d2;
                    best_tx = ntx;
                    best_tz = ntz;
                }
            }
        }
        if (best_tx >= 0) {
            if (out_tx) *out_tx = (int8_t)best_tx;
            if (out_tz) *out_tz = (int8_t)best_tz;
            return true;
        }
    }
    return false;
}

static bool fm_separate_find_default_spot(
    Context *ctx,
    uint32_t lead_u,
    uint32_t partner_u,
    float lead_wx,
    float lead_wz,
    float *out_wx,
    float *out_wz,
    int8_t *out_tx,
    int8_t *out_tz
) {
    static const float radii[3] = { 1.05f, 0.85f, 1.35f };
    float base_rad = fe5e_camera_get_unit_facing_deg(lead_u) * (3.14159265f / 180.0f);
    for (int ri = 0; ri < 3; ++ri) {
        float r = radii[ri];
        for (int ai = 0; ai < 16; ++ai) {
            float ang = base_rad + (float)ai * (6.28318531f / 16.0f);
            float cx = lead_wx + sinf(ang) * r;
            float cz = lead_wz - cosf(ang) * r;
            int8_t tx = 0, tz = 0;
            if (fm_separate_eval_spot(ctx, lead_u, partner_u, lead_wx, lead_wz, cx, cz, &tx, &tz)) {
                if (out_wx) *out_wx = cx;
                if (out_wz) *out_wz = cz;
                if (out_tx) *out_tx = tx;
                if (out_tz) *out_tz = tz;
                return true;
            }
        }
    }
    return false;
}

void f_002DD5D4(Context *ctx) {
    if (ctx->r[15] == 0x002DD5D4u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t mt = ctx->r[0];
        if (cfg && cfg->enable_free_movement && mt >= 0x00100000u && fm_writable(ctx, mt, 0x610u)) {
            uint8_t mode = rd8(ctx, mt + 0x06u);
            bool handle = (mode == 0x02u || mode == 0x03u || mode == 0x04u ||
                           mode == 0x06u || mode == 0x0Cu || mode == 0x10u ||
                           mode == 0x12u || mode == 0x13u || mode == 0x1Bu || mode == 0x1Cu);
            if (handle) {
                uint32_t actor_u = rd32(ctx, mt + 0x00u);
                wr32(ctx, mt + 0x608u, 0u);
                wr8(ctx, mt + 0x60Cu, 0u);
                if (actor_u < 0x00100000u) {
                    ctx->r[15] = ctx->r[14];
                    return;
                }

                int8_t eval_tx = (int8_t)rd8(ctx, mt + 0x04u);
                int8_t eval_tz = (int8_t)rd8(ctx, mt + 0x05u);
                int8_t unit_tx = (int8_t)rd8(ctx, actor_u + 0x90u);
                int8_t unit_tz = (int8_t)rd8(ctx, actor_u + 0x91u);
                if (eval_tx < 0) { eval_tx = unit_tx; wr8(ctx, mt + 0x04u, (uint8_t)eval_tx); }
                if (eval_tz < 0) { eval_tz = unit_tz; wr8(ctx, mt + 0x05u, (uint8_t)eval_tz); }

                /* Use authoritative continuous world position when evaluating at unit's live tile! */
                float ux = (float)eval_tx + 0.5f;
                float uz = (float)eval_tz + 0.5f;
                if (eval_tx == unit_tx && eval_tz == unit_tz) {
                    fe5e_fpos_sync_or_get(&g_fpos, actor_u, unit_tx, unit_tz, &ux, &uz);
                }

                /* Separate (0x13): enable whenever ANY valid unobstructed continuous drop spot
                 * exists inside the 1.50u ring (including diagonals & sub-tile gaps!). */
                if (mode == 0x13u) {
                    uint32_t partner_u = rd32(ctx, actor_u + 0x70u);
                    if (partner_u >= 0x00100000u && (rd32(ctx, actor_u + 0x94u) & 2u) != 0u) {
                        float def_wx = 0.0f, def_wz = 0.0f;
                        int8_t def_tx = 0, def_tz = 0;
                        if (fm_separate_find_default_spot(ctx, actor_u, partner_u, ux, uz,
                                                          &def_wx, &def_wz, &def_tx, &def_tz)) {
                            fm_map_target_append_tile(ctx, mt, def_tx, def_tz);
                            wr32(ctx, mt + 0x618u, 0u);
                        }
                    }
                    ctx->r[15] = ctx->r[14];
                    return;
                }

                uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
                if (pool_base < 0x00100000u) {
                    ctx->r[15] = ctx->r[14];
                    return;
                }

                uint8_t actor_fac = get_unit_faction(ctx, actor_u);
                uint32_t actor_partner = rd32(ctx, actor_u + 0x70u);

                /* Pre-checks per mode */
                uint8_t usable_mask = 0u;
                if (mode == 0x03u) {
                    for (int s = 0; s < 5; ++s) {
                        uint32_t idata = fm_call_guest(ctx, 0x002F5594u, f_002F5594, actor_u + 0xA0u + (uint32_t)s * 4u, 0u, 0u, 0u);
                        if (idata >= 0x00100000u &&
                            fm_call_guest(ctx, 0x002E6CC8u, f_002E6CC8, actor_u, idata, 0u, 0u) != 0u) {
                            usable_mask |= (uint8_t)(1u << s);
                        }
                    }
                    if (usable_mask == 0u) { ctx->r[15] = ctx->r[14]; return; }
                } else if (mode == 0x04u || mode == 0x1Bu || mode == 0x1Cu) {
                    usable_mask = (uint8_t)fm_call_guest(ctx, 0x003F9D7Cu, f_003F9D7C, mt, 0u, 0u, 0u);
                    if (usable_mask == 0u) { ctx->r[15] = ctx->r[14]; return; }
                } else if (mode == 0x10u) {
                    if (actor_partner != 0u) { ctx->r[15] = ctx->r[14]; return; }
                } else if (mode == 0x02u) {
                    uint32_t ms = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
                    if (ms >= 0x00100000u && (rd32(ctx, ms + 0x04u) & 1u) != 0u) {
                        ctx->r[15] = ctx->r[14];
                        return;
                    }
                } else if (mode == 0x0Cu) {
                    if (fm_call_guest(ctx, 0x00273670u, f_00273670, actor_u, 0u, 0u, 0u) == 0u) {
                        ctx->r[15] = ctx->r[14];
                        return;
                    }
                } else if (mode == 0x12u) {
                    if (actor_partner >= 0x00100000u && get_unit_faction(ctx, actor_partner) != actor_fac) {
                        ctx->r[15] = ctx->r[14];
                        return;
                    }
                }

                /* Scan all live on-map units using continuous Euclidean distance! */
                for (uint32_t fac = 0u; fac < 3u; ++fac) {
                    uint32_t t = rd32(ctx, pool_base + fac * 0x0Cu);
                    int guard = 0;
                    while (t >= 0x00100000u && guard++ < 128) {
                        if (t != actor_u) {
                            uint32_t tfl = rd32(ctx, t + 0x94u);
                            uint8_t  thp = rd8(ctx, t + 0x8Fu);
                            int8_t   ttx = (int8_t)rd8(ctx, t + 0x90u);
                            int8_t   ttz = (int8_t)rd8(ctx, t + 0x91u);
                            if (thp > 0u && (tfl & (0xC0u | 0x20u | 0x04u)) == 0u &&
                                ttx >= 0 && ttx < 32 && ttz >= 0 && ttz < 32) {
                                float twx = 0.0f, twz = 0.0f;
                                fe5e_fpos_sync_or_get(&g_fpos, t, ttx, ttz, &twx, &twz);
                                float dist = sqrtf((twx - ux) * (twx - ux) + (twz - uz) * (twz - uz));
                                int eff_dist = fe5e_euclidean_to_fe_range(dist);

                                if (mode == 0x03u) {
                                    /* Attack: hostile targets in continuous weapon range */
                                    uint32_t tforce = rd32(ctx, t + 0x6Cu);
                                    if (tforce >= 0x00100000u &&
                                        fm_call_guest(ctx, 0x002ECDF0u, f_002ECDF0, tforce, actor_fac, 0u, 0u) == 0u) {
                                        uint8_t ok_mask = 0u;
                                        for (int s = 0; s < 5; ++s) {
                                            uint8_t bit = (uint8_t)(1u << s);
                                            if ((usable_mask & bit) != 0u &&
                                                fm_call_guest6(ctx, 0x0026F304u, f_0026F304,
                                                               actor_u, (uint32_t)s,
                                                               (uint32_t)(int32_t)ttx, (uint32_t)(int32_t)ttz,
                                                               (uint32_t)eff_dist, 5u) != 0u) {
                                                ok_mask |= bit;
                                            }
                                        }
                                        if (ok_mask != 0u) {
                                            fm_map_target_append(ctx, mt, t, ok_mask, -1);
                                        }
                                    }
                                } else if (mode == 0x04u || mode == 0x1Bu || mode == 0x1Cu) {
                                    /* Staff / Rod: targets in continuous staff range */
                                    uint8_t ok_mask = 0u;
                                    int8_t  pref = -1;
                                    bool check_pref = (rd8(ctx, mt + 0x07u) != 0u);
                                    for (int s = 0; s < 5; ++s) {
                                        uint8_t bit = (uint8_t)(1u << s);
                                        if ((usable_mask & bit) != 0u &&
                                            fm_call_guest6(ctx, 0x0026F304u, f_0026F304,
                                                           actor_u, (uint32_t)s,
                                                           (uint32_t)(int32_t)ttx, (uint32_t)(int32_t)ttz,
                                                           (uint32_t)eff_dist, 6u) != 0u) {
                                            ok_mask |= bit;
                                            if (check_pref && pref < 0 &&
                                                fm_call_guest6(ctx, 0x0026F304u, f_0026F304,
                                                               actor_u, (uint32_t)s,
                                                               (uint32_t)(int32_t)ttx, (uint32_t)(int32_t)ttz,
                                                               (uint32_t)eff_dist, 0x0Eu) != 0u) {
                                                pref = (int8_t)s;
                                            }
                                        }
                                    }
                                    if (ok_mask != 0u) {
                                        fm_map_target_append(ctx, mt, t, ok_mask, pref);
                                    }
                                } else if (eff_dist == 1) {
                                    /* Adjacent continuous interactions (<= 1.50u = 2.25m!) */
                                    if (mode == 0x10u) {
                                        /* Pair Up */
                                        if (fm_call_guest(ctx, 0x0026D00Cu, f_0026D00C, actor_u, t, 0u, 0u) != 0u) {
                                            fm_map_target_append(ctx, mt, t, 0u, -1);
                                        }
                                    } else if (mode == 0x06u) {
                                        /* Trade (lead + paired partner of same faction) */
                                        if (fac == actor_fac) {
                                            bool actor_has_item = ((rd32(ctx, actor_u + 0xA0u) & 0xFFFFu) != 0u);
                                            if (actor_has_item || ((rd32(ctx, t + 0xA0u) & 0xFFFFu) != 0u)) {
                                                fm_map_target_append(ctx, mt, t, 0u, -1);
                                            }
                                            uint32_t tp = rd32(ctx, t + 0x70u);
                                            if (tp >= 0x00100000u && get_unit_faction(ctx, tp) == actor_fac &&
                                                (actor_has_item || ((rd32(ctx, tp + 0xA0u) & 0xFFFFu) != 0u))) {
                                                fm_map_target_append(ctx, mt, tp, 0u, -1);
                                            }
                                        }
                                    } else if (mode == 0x02u) {
                                        /* Talk (lead + paired partner) */
                                        if (fm_call_guest(ctx, 0x00267108u, f_00267108, actor_u, t, 0u, 0u) != 0u) {
                                            fm_map_target_append(ctx, mt, t, 0u, -1);
                                        }
                                        uint32_t tp = rd32(ctx, t + 0x70u);
                                        if (tp >= 0x00100000u &&
                                            fm_call_guest(ctx, 0x00267108u, f_00267108, actor_u, tp, 0u, 0u) != 0u) {
                                            fm_map_target_append(ctx, mt, tp, 0u, -1);
                                        }
                                    } else if (mode == 0x0Cu) {
                                        /* Dance */
                                        if (fm_call_guest(ctx, 0x00271A80u, f_00271A80, actor_u, t, 0u, 0u) != 0u) {
                                            fm_map_target_append(ctx, mt, t, 0u, -1);
                                        }
                                    } else if (mode == 0x12u) {
                                        /* Transfer */
                                        if (fm_call_guest(ctx, 0x003A3000u, f_003A3000, actor_u, t, 0u, 0u) != 0u) {
                                            fm_map_target_append(ctx, mt, t, 0u, -1);
                                        }
                                    }
                                }
                            }
                        }
                        t = rd32(ctx, t + 0x0Cu);
                    }
                }

                /* Own paired-up partner entries for Trade & Talk (matching vanilla f_002DD5D4!) */
                if (mode == 0x06u && actor_partner >= 0x00100000u &&
                    get_unit_faction(ctx, actor_partner) == actor_fac) {
                    if (((rd32(ctx, actor_u + 0xA0u) & 0xFFFFu) != 0u) ||
                        ((rd32(ctx, actor_partner + 0xA0u) & 0xFFFFu) != 0u)) {
                        fm_map_target_append(ctx, mt, actor_partner, 0u, -1);
                    }
                } else if (mode == 0x02u && rd8(ctx, mt + 0x07u) == 0u &&
                           actor_partner >= 0x00100000u &&
                           fm_call_guest(ctx, 0x00267108u, f_00267108, actor_u, actor_partner, 0u, 0u) != 0u) {
                    fm_map_target_append(ctx, mt, actor_partner, 0u, -1);
                }

                ctx->r[15] = ctx->r[14];
                return;
            }
        }
    }
    __orig_f_002DD5D4(ctx);
}

/* ============================================================================
 * Hook #123: f_001FF178 — MapSeqTargetSelect::Tick(MapSeqTargetSelect *proc)
 *
 * When targeting Separate (mt_mode == 0x13) in Free Movement mode, replaces
 * Awakening's 4-cardinal tile cycling with smooth analog/D-Pad free placement
 * anywhere inside the 1.50u Separate ring (terrain passability, wall/LOS
 * clearance, and unit body-disc occupancy validated every frame).
 * ============================================================================ */
void f_001FF178(Context *ctx) {
    if (ctx->r[15] == 0x001FF178u && fm_is_free_cursor_active(ctx)) {
        uint32_t proc = ctx->r[0];
        uint32_t mi   = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
        uint32_t mt   = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x1Cu) : 0u;
        uint8_t  mode = (mt >= 0x00100000u) ? rd8(ctx, mt + 0x06u) : 0u;

        if (mode != 0x13u) {
            g_sep.active = false;
            __orig_f_001FF178(ctx);
            return;
        }

        uint32_t lead_u    = rd32(ctx, mt + 0x00u);
        uint32_t partner_u = (lead_u >= 0x00100000u) ? rd32(ctx, lead_u + 0x70u) : 0u;
        if (lead_u < 0x00100000u || partner_u < 0x00100000u || proc < 0x00100000u) {
            g_sep.active = false;
            __orig_f_001FF178(ctx);
            return;
        }

        /* Initialize continuous Separate picker on first tick of this target session */
        if (!g_sep.active || g_sep.proc_ptr != proc || g_sep.lead_unit != lead_u) {
            memset(&g_sep, 0, sizeof(g_sep));
            float lwx = 0.0f, lwz = 0.0f;
            fm_get_live_unit_pos(ctx, lead_u, &lwx, &lwz);

            float dwx = lwx + 1.0f, dwz = lwz;
            int8_t dtx = (int8_t)floorf(dwx), dtz = (int8_t)floorf(dwz);
            bool ok = fm_separate_find_default_spot(ctx, lead_u, partner_u, lwx, lwz,
                                                    &dwx, &dwz, &dtx, &dtz);
            g_sep.active       = true;
            g_sep.proc_ptr     = proc;
            g_sep.lead_unit    = lead_u;
            g_sep.partner_unit = partner_u;
            g_sep.lead_wx      = lwx;
            g_sep.lead_wz      = lwz;
            g_sep.drop_wx      = dwx;
            g_sep.drop_wz      = dwz;
            g_sep.drop_tx      = dtx;
            g_sep.drop_tz      = dtz;
            g_sep.valid        = ok;
            g_sep.last_ms      = fm_now_ms();
        }
        g_sep.last_frame = rd32(ctx, FE_FRAME_COUNTER_ADDR);

        uint32_t pad = rd32(ctx, FE_INPUT_PAD_PTR_ADDR);
        uint32_t just_pressed = (pad >= 0x00100000u) ? rd32(ctx, pad + 0x10u) : 0u;
        uint32_t held         = (pad >= 0x00100000u) ? rd32(ctx, pad + 0x08u) : 0u;
        float lx              = (pad >= 0x00100000u) ? rdf32(ctx, pad + 0x00u) : 0.0f;
        float ly              = (pad >= 0x00100000u) ? rdf32(ctx, pad + 0x04u) : 0.0f;

        /* B button -> clean native cancel back to Unit Command menu */
        if ((just_pressed & 0x02u) != 0u) {
            g_sep.active = false;
            __orig_f_001FF178(ctx);
            return;
        }

        /* Smooth camera-relative analog stick + D-Pad steering inside the Separate circle */
        if (fabsf(lx) < 0.08f && fabsf(ly) < 0.08f && (held & 0xF0u) != 0u) {
            if (held & 0x10u) lx += 1.0f; /* Right */
            if (held & 0x20u) lx -= 1.0f; /* Left */
            if (held & 0x40u) ly += 1.0f; /* Up */
            if (held & 0x80u) ly -= 1.0f; /* Down */
        }

        int64_t now_ms = fm_now_ms();
        float dt = (g_sep.last_ms > 0) ? (float)(now_ms - g_sep.last_ms) * 0.001f : (1.0f / 60.0f);
        g_sep.last_ms = now_ms;
        dt = clampf_fm(dt, 1.0f / 240.0f, 1.0f / 15.0f);

        float mag = sqrtf(lx * lx + ly * ly);
        const float deadzone = 0.10f;
        if (mag > deadzone) {
            float rlx = 0.0f, rly = 0.0f;
            fe5e_cam_rotate_stick(lx, ly, fe5e_camera_get_yaw_deg(), &rlx, &rly);
            float wx_in =  rlx;
            float wz_in = -rly;
            float rmag  = sqrtf(wx_in * wx_in + wz_in * wz_in);
            if (rmag > 1e-4f) {
                float norm   = clampf_fm((mag - deadzone) / (1.0f - deadzone), 0.0f, 1.0f);
                float shaped = norm * (0.45f + 0.55f * norm);
                const float sep_speed = 4.8f;
                g_sep.drop_wx += (wx_in / rmag) * shaped * sep_speed * dt;
                g_sep.drop_wz += (wz_in / rmag) * shaped * sep_speed * dt;
            }
        }

        /* Clamp drop reticle inside the 1.50u Separate circle and playable map bounds */
        float rdx = g_sep.drop_wx - g_sep.lead_wx;
        float rdz = g_sep.drop_wz - g_sep.lead_wz;
        float rdist = sqrtf(rdx * rdx + rdz * rdz);
        if (rdist > FE5E_SEPARATE_MAX_R) {
            float s = FE5E_SEPARATE_MAX_R / rdist;
            g_sep.drop_wx = g_sep.lead_wx + rdx * s;
            g_sep.drop_wz = g_sep.lead_wz + rdz * s;
        }
        float min_x, min_z, max_x, max_z;
        get_map_playable_bounds(ctx, &min_x, &min_z, &max_x, &max_z);
        g_sep.drop_wx = clampf_fm(g_sep.drop_wx, min_x + 0.20f, max_x - 0.20f);
        g_sep.drop_wz = clampf_fm(g_sep.drop_wz, min_z + 0.20f, max_z - 0.20f);

        g_sep.valid = fm_separate_eval_spot(
            ctx, g_sep.lead_unit, g_sep.partner_unit,
            g_sep.lead_wx, g_sep.lead_wz,
            g_sep.drop_wx, g_sep.drop_wz,
            &g_sep.drop_tx, &g_sep.drop_tz
        );

        /* Keep MapCursor & 3D camera smoothly synced to the live reticle */
        uint32_t cursor = rd32(ctx, mi + 0x18u);
        if (cursor >= 0x00100000u && fm_writable(ctx, cursor, 0x20u)) {
            wrf32(ctx, cursor + 0x04u, g_sep.drop_wx);
            wrf32(ctx, cursor + 0x08u, g_sep.drop_wz);
            wrf32(ctx, cursor + 0x0Cu, g_sep.drop_wx);
            wrf32(ctx, cursor + 0x10u, g_sep.drop_wz);
            wrf32(ctx, cursor + 0x14u, g_sep.drop_wx);
            wrf32(ctx, cursor + 0x18u, g_sep.drop_wz);
        }
        uint32_t cam = rd32(ctx, mi + 0x14u);
        if (cam >= 0x00100000u) {
            fm_call_guest_vfp(
                ctx, 0x002CC4A8u, NULL, cam, 0u, 0u, 0u,
                g_sep.drop_wx, g_sep.drop_wz, NULL, NULL, NULL
            );
        }

        /* A button -> confirm drop if valid, else buzz! */
        if ((just_pressed & 0x01u) != 0u) {
            if (!g_sep.valid) {
                fm_play_se(ctx, 0x001787ECu); /* Blocked / occupied buzzer */
                ctx->r[15] = ctx->r[14];
                return;
            }

            /* Inject chosen logical tile into selected MapTargetEntry for native L_001FFC48 */
            uint32_t sel_entry = rd32(ctx, proc + 0x344u);
            if (sel_entry >= 0x00100000u && fm_writable(ctx, sel_entry, 12u)) {
                wr32(ctx, sel_entry + 0x00u, 0u);
                wr8(ctx,  sel_entry + 0x05u, (uint8_t)g_sep.drop_tx);
                wr8(ctx,  sel_entry + 0x06u, (uint8_t)g_sep.drop_tz);
            }
            int32_t mt_sel = (int32_t)rd32(ctx, mt + 0x618u);
            if (mt_sel >= 0 && mt_sel < 120) {
                uint32_t e2 = mt + 0x08u + (uint32_t)mt_sel * 12u;
                if (fm_writable(ctx, e2, 12u)) {
                    wr32(ctx, e2 + 0x00u, 0u);
                    wr8(ctx,  e2 + 0x05u, (uint8_t)g_sep.drop_tx);
                    wr8(ctx,  e2 + 0x06u, (uint8_t)g_sep.drop_tz);
                }
            }

            /* Arm smooth continuous partner glide & exact fpos commit */
            memset(&g_sep_pending, 0, sizeof(g_sep_pending));
            g_sep_pending.active       = true;
            g_sep_pending.partner_unit = g_sep.partner_unit;
            g_sep_pending.start_wx     = g_sep.lead_wx;
            g_sep_pending.start_wz     = g_sep.lead_wz;
            g_sep_pending.wx           = g_sep.drop_wx;
            g_sep_pending.wz           = g_sep.drop_wz;
            g_sep_pending.tx           = g_sep.drop_tx;
            g_sep_pending.tz           = g_sep.drop_tz;

            /* Disarm any stale prior walk trail so ProcSeparate's ProcMoveCommon never hijacks */
            g_walk.armed     = false;
            g_walk.animating = false;

            fe5e_trace_json(
                FE5E_CAT_MOVE, "separate_free_drop",
                "\"lead\":\"0x%08X\",\"partner\":\"0x%08X\",\"lead_pos\":[%.2f,%.2f],\"drop\":[%.2f,%.2f],\"tile\":[%d,%d]",
                g_sep.lead_unit, g_sep.partner_unit,
                g_sep.lead_wx, g_sep.lead_wz,
                g_sep.drop_wx, g_sep.drop_wz,
                (int)g_sep.drop_tx, (int)g_sep.drop_tz
            );

            g_sep.active = false;
            __orig_f_001FF178(ctx);
            return;
        }

        /* Consume D-Pad/stick so vanilla f_001FF178 never snaps back to discrete grid entries */
        ctx->r[15] = ctx->r[14];
        return;
    }
    __orig_f_001FF178(ctx);
}

/* ============================================================================
 * Pillar 3 Slice 3.3 — Continuous Euclidean AI Planning, Pathing & Walk Hooks
 *   - fe5e_free_move_plan_ai_turn()          : Full continuous Euclidean Attack,
 *                                              Pursuit & BG3 Dash planner called
 *                                              from f_003C5414 (AIThink::Execute)
 *   - fe5e_free_move_smooth_ai_mission_walk(): Smooth string-pulled trails for
 *                                              Healers/Thieves/Rally/Escape
 *   - f_0021E404 (MapSeqAI::BuildMovePath)   : Clean step handoff (no BFS/ambush)
 *   - f_001608E0 (MapSeqMind::MoveActor)     : Smooth animation even on sub-tile
 *                                              same-cell continuous AI moves!
 * ============================================================================ */

static bool fm_is_unit_immobile_boss(Context *ctx, uint32_t u);

static bool fm_tile_occupied_by_other(Context *ctx, uint32_t mi, uint32_t self_u, int tx, int tz) {
    uint32_t o1 = fm_call_guest(ctx, 0x002EB280u, f_002EB280, mi + 0x52u,  (uint32_t)tx, (uint32_t)tz, 0u);
    if (o1 >= 0x00100000u && o1 != self_u) return true;
    uint32_t o2 = fm_call_guest(ctx, 0x002EB280u, f_002EB280, mi + 0x452u, (uint32_t)tx, (uint32_t)tz, 0u);
    if (o2 >= 0x00100000u && o2 != self_u) return true;

    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base >= 0x00100000u) {
        for (uint32_t fac = 0u; fac < 3u; ++fac) {
            uint32_t o = rd32(ctx, pool_base + fac * 0x0Cu);
            int guard = 0;
            while (o >= 0x00100000u && guard++ < 128) {
                if (o != self_u) {
                    uint32_t fl = rd32(ctx, o + 0x94u);
                    uint8_t  hp = rd8(ctx, o + 0x8Fu);
                    if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u)) == 0u) {
                        if ((int)(int8_t)rd8(ctx, o + 0x90u) == tx &&
                            (int)(int8_t)rd8(ctx, o + 0x91u) == tz) {
                            return true;
                        }
                    }
                }
                o = rd32(ctx, o + 0x0Cu);
            }
        }
    }
    return false;
}

static bool fm_pick_free_logical_tile(
    Context *ctx,
    uint32_t mi,
    uint32_t unit_ptr,
    const FmTerrainQueryCtx *tq,
    float wx,
    float wz,
    int8_t *out_tx,
    int8_t *out_tz
) {
    int min_x = (int)rd8(ctx, mi + 0x4Eu);
    int min_z = (int)rd8(ctx, mi + 0x4Fu);
    int max_x = (int)rd8(ctx, mi + 0x50u) - 1;
    int max_z = (int)rd8(ctx, mi + 0x51u) - 1;

    int pref_tx = (int)floorf(wx);
    int pref_tz = (int)floorf(wz);
    if (pref_tx < min_x) pref_tx = min_x;
    if (pref_tx > max_x) pref_tx = max_x;
    if (pref_tz < min_z) pref_tz = min_z;
    if (pref_tz > max_z) pref_tz = max_z;

    if (!fm_tile_occupied_by_other(ctx, mi, unit_ptr, pref_tx, pref_tz) &&
        fm_query_terrain_cost((void *)tq, pref_tx, pref_tz) >= 0.0f) {
        *out_tx = (int8_t)pref_tx;
        *out_tz = (int8_t)pref_tz;
        return true;
    }

    for (int rad = 1; rad <= 6; ++rad) {
        float best_d2 = 1e9f;
        int bx = -1, bz = -1;
        for (int dz = -rad; dz <= rad; ++dz) {
            for (int dx = -rad; dx <= rad; ++dx) {
                if (rad > 1 && dx > -rad && dx < rad && dz > -rad && dz < rad) continue;
                int cx = pref_tx + dx;
                int cz = pref_tz + dz;
                if (cx < min_x || cx > max_x || cz < min_z || cz > max_z) continue;
                if (fm_query_terrain_cost((void *)tq, cx, cz) < 0.0f) continue;
                if (fm_tile_occupied_by_other(ctx, mi, unit_ptr, cx, cz)) continue;
                float ddx = ((float)cx + 0.5f) - wx;
                float ddz = ((float)cz + 0.5f) - wz;
                float d2 = ddx * ddx + ddz * ddz;
                if (d2 < best_d2) {
                    best_d2 = d2;
                    bx = cx;
                    bz = cz;
                }
            }
        }
        if (bx >= 0) {
            *out_tx = (int8_t)bx;
            *out_tz = (int8_t)bz;
            return true;
        }
    }

    *out_tx = (int8_t)rd8(ctx, unit_ptr + 0x90u);
    *out_tz = (int8_t)rd8(ctx, unit_ptr + 0x91u);
    return false;
}

/* Exported logical-tile picker at an arbitrary continuous world position (used when
 * an Opportunity Attack knocks a moving unit Downed mid-walk so their logical tile
 * and camera anchor snap right to where they actually fell!). */
bool fe5e_free_move_pick_logical_tile_at(
    Context *ctx,
    uint32_t unit_ptr,
    float wx,
    float wz,
    int8_t *out_tx,
    int8_t *out_tz
) {
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u || unit_ptr < 0x00100000u) return false;
    FmTerrainQueryCtx tq;
    init_terrain_query_ctx(ctx, unit_ptr, &tq);
    return fm_pick_free_logical_tile(ctx, mi, unit_ptr, &tq, wx, wz, out_tx, out_tz);
}

/* Exported safe drop-spot finder for BG3 Downed auto-Separate (and any forced unpair):
 * checks MapInfo+0x52, MapInfo+0x452, ALL live UnitPool units (catching mid-attack enemies!),
 * passable terrain for partner_u, and continuous body separation around lead_u. */
bool fe5e_free_move_find_safe_drop_spot(
    Context *ctx,
    uint32_t lead_u,
    uint32_t partner_u,
    int8_t *out_tx,
    int8_t *out_tz,
    float *out_wx,
    float *out_wz
) {
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u || lead_u < 0x00100000u || partner_u < 0x00100000u) return false;

    int min_x = (int)rd8(ctx, mi + 0x4Eu);
    int min_z = (int)rd8(ctx, mi + 0x4Fu);
    int max_x = (int)rd8(ctx, mi + 0x50u) - 1;
    int max_z = (int)rd8(ctx, mi + 0x51u) - 1;

    float lwx = (float)(int8_t)rd8(ctx, lead_u + 0x90u) + 0.5f;
    float lwz = (float)(int8_t)rd8(ctx, lead_u + 0x91u) + 0.5f;
    fm_get_live_unit_pos(ctx, lead_u, &lwx, &lwz);
    int base_tx = (int)floorf(lwx);
    int base_tz = (int)floorf(lwz);

    FmTerrainQueryCtx tq;
    init_terrain_query_ctx(ctx, partner_u, &tq);

    Fe5eMoveObstacle obs[128];
    int n_obs = collect_live_obstacles(ctx, partner_u, 0u, obs, 128);

    /* Three passes: prefer full body-disc clearance (0.70u), relax to 0.45u, then any unique tile */
    static const float sep_passes[3] = { 0.70f, 0.45f, 0.0f };
    for (int pass = 0; pass < 3; ++pass) {
        float min_sep2 = sep_passes[pass] * sep_passes[pass];
        for (int rad = 1; rad <= 8; ++rad) {
            float best_d2 = 1e9f;
            int bx = -1, bz = -1;
            for (int dz = -rad; dz <= rad; ++dz) {
                for (int dx = -rad; dx <= rad; ++dx) {
                    if (rad > 1 && dx > -rad && dx < rad && dz > -rad && dz < rad) continue;
                    int tx = base_tx + dx;
                    int tz = base_tz + dz;
                    if (tx < min_x || tx > max_x || tz < min_z || tz > max_z) continue;
                    if (fm_query_terrain_cost(&tq, tx, tz) < 0.0f) continue;
                    if (fm_tile_occupied_by_other(ctx, mi, partner_u, tx, tz)) continue;

                    float cx = (float)tx + 0.5f;
                    float cz = (float)tz + 0.5f;
                    if (min_sep2 > 0.0f) {
                        bool blocked = false;
                        for (int oi = 0; oi < n_obs; ++oi) {
                            float odx = cx - obs[oi].wx;
                            float odz = cz - obs[oi].wz;
                            if (odx * odx + odz * odz < min_sep2) {
                                blocked = true;
                                break;
                            }
                        }
                        if (blocked) continue;
                    }

                    float d2 = (cx - lwx) * (cx - lwx) + (cz - lwz) * (cz - lwz);
                    if (d2 < best_d2) {
                        best_d2 = d2;
                        bx = tx;
                        bz = tz;
                    }
                }
            }
            if (bx >= 0) {
                if (out_tx) *out_tx = (int8_t)bx;
                if (out_tz) *out_tz = (int8_t)bz;
                if (out_wx) *out_wx = (float)bx + 0.5f;
                if (out_wz) *out_wz = (float)bz + 0.5f;
                return true;
            }
        }
    }
    return false;
}

static void fm_build_ai_5e_snapshot(
    Context *ctx,
    uint32_t u,
    int weapon_slot,
    Fe5eUnitSnapshot *out
) {
    memset(out, 0, sizeof(*out));
    out->weapon_type = 0xFFu;
    if (u < 0x00100000u) return;

    uint32_t pp = rd32(ctx, u + 0x64u);
    uint32_t jp = rd32(ctx, u + 0x68u);
    uint8_t stats[8] = {0};
    for (uint32_t i = 0; i < 8u; ++i) {
        int32_t v = (pp >= 0x00100000u ? (int32_t)(int8_t)rd8(ctx, pp + 0x1Cu + i) : 0)
                  + (jp >= 0x00100000u ? (int32_t)(int8_t)rd8(ctx, jp + 0x18u + i) : 0)
                  + (int32_t)(int8_t)rd8(ctx, u + 0x84u + i);
        if (v < 0) v = 0;
        if (v > 99) v = 99;
        stats[i] = (uint8_t)v;
    }

    out->hp_max     = stats[0];
    out->fe_str     = stats[1];
    out->fe_mag     = stats[2];
    out->fe_skl     = stats[3];
    out->fe_spd     = stats[4];
    out->fe_lck     = stats[5];
    out->fe_def     = stats[6];
    out->fe_res     = stats[7];
    out->hp_current = rd8(ctx, u + 0x8Fu);
    out->level      = rd8(ctx, u + 0x8Du);
    if (out->level == 0u) out->level = 1u;

    int jidx = fe5e_job_ptr_to_idx(ctx, jp);
    out->class_id    = (jidx >= 0) ? (uint8_t)jidx : 0u;
    out->is_promoted = fe5e_job_is_promoted(out->class_id) ? 1u : 0u;
    if (jp >= 0x00100000u) {
        out->unit_type_mask = rd8(ctx, jp + 0x5Au);
    }
    if (pp >= 0x00100000u && rd8(ctx, pp + 0x44u) == 9u) {
        out->unit_type_mask |= FE5E_EFF_MONSTER;
    }

    int slot = weapon_slot;
    if (slot < 0) {
        slot = (int)fm_call_guest(ctx, 0x002F226Cu, f_002F226C, u, 0u, 0u, 0u);
    }
    if (slot >= 0 && slot < 5) {
        uint32_t slot_addr = u + 0xA0u + (uint32_t)slot * 4u;
        uint32_t idata = fm_call_guest(ctx, 0x002F5594u, f_002F5594, slot_addr, 0u, 0u, 0u);
        if (idata >= 0x00100000u) {
            out->weapon_id       = (uint16_t)(rd8(ctx, idata + 0x14u) | ((uint16_t)rd8(ctx, idata + 0x15u) << 8));
            out->weapon_type     = rd8(ctx, idata + 0x18u);
            out->weapon_wexp     = rd8(ctx, idata + 0x1Cu);
            out->weapon_might    = rd8(ctx, idata + 0x20u);
            out->weapon_hit      = rd8(ctx, idata + 0x21u);
            out->weapon_crit     = rd8(ctx, idata + 0x22u);
            out->weapon_eff_mask = rd8(ctx, idata + 0x30u);
            out->is_magic        = (out->weapon_type == 4u);
            if (out->weapon_type < 6u) {
                uint8_t bonus_wexp = rd8(ctx, u + 0xBEu + (uint32_t)out->weapon_type);
                uint32_t job_ptr = rd32(ctx, u + 0x68u);
                if (job_ptr >= 0x00100000u) {
                    uint8_t base_wexp = rd8(ctx, job_ptr + 0x54u + (uint32_t)out->weapon_type);
                    uint32_t total = (base_wexp == 0u) ? 0u : ((uint32_t)base_wexp + (uint32_t)bonus_wexp);
                    out->unit_weapon_wexp = (total > 255u) ? 255u : (uint8_t)total;
                } else {
                    out->unit_weapon_wexp = bonus_wexp;
                }
            }
        }
    }
}

static float fm_unit_melee_threat_radius(Context *ctx, uint32_t u) {
    int slot = (int)fm_call_guest(ctx, 0x002F226Cu, f_002F226C, u, 0u, 0u, 0u);
    if (slot < 0 || slot >= 5) return 0.0f;
    uint32_t idata = fm_call_guest(ctx, 0x002F5594u, f_002F5594, u + 0xA0u + (uint32_t)slot * 4u, 0u, 0u, 0u);
    if (idata < 0x00100000u) return 0.0f;
    uint8_t wtype = rd8(ctx, idata + 0x18u);
    uint8_t min_r = rd8(ctx, idata + 0x23u);
    if ((wtype == 0u || wtype == 1u || wtype == 2u || wtype == 6u || wtype == 7u || wtype == 8u) && min_r == 1u) {
        return FE5E_REACH_MELEE_STD;
    }
    return 0.0f;
}

static void fm_arm_ai_walk(
    Context *ctx,
    uint32_t u,
    float start_wx,
    float start_wz,
    int8_t start_tx,
    int8_t start_tz,
    const Fe5eGhostState *trail,
    int8_t dest_tx,
    int8_t dest_tz
) {
    float arc_len = fe5e_ghost_total_arc_len(trail);
    fe5e_fpos_begin_pending_move(
        &g_fpos, u,
        start_wx, start_wz, start_tx, start_tz,
        trail->ghost_x, trail->ghost_z, dest_tx, dest_tz
    );

    memset(&g_walk, 0, sizeof(g_walk));
    g_walk.armed         = true;
    g_walk.animating     = false;
    g_walk.walk_finished = (arc_len <= 0.05f);
    g_walk.unit_ptr      = u;
    g_walk.partner_ptr   = ((rd32(ctx, u + 0x94u) & 2u) != 0u) ? rd32(ctx, u + 0x70u) : 0u;
    g_walk.total_arc     = arc_len;
    g_walk.spent_units   = trail->spent_units;
    g_walk.dest_tx       = dest_tx;
    g_walk.dest_tz       = dest_tz;
    g_walk.trail         = *trail;
}

bool fe5e_free_move_smooth_ai_mission_walk(
    Context *ctx,
    uint32_t u,
    uint32_t mind,
    int8_t goal_tx,
    int8_t goal_tz
) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_movement || u < 0x00100000u || mind < 0x00100000u) return false;
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u) return false;

    int8_t start_tx = (int8_t)rd8(ctx, u + 0x90u);
    int8_t start_tz = (int8_t)rd8(ctx, u + 0x91u);
    float start_wx = 0.0f, start_wz = 0.0f;
    fe5e_fpos_sync_or_get(&g_fpos, u, start_tx, start_tz, &start_wx, &start_wz);

    float goal_wx = (float)goal_tx + 0.5f;
    float goal_wz = (float)goal_tz + 0.5f;
    float mov = fm_is_unit_immobile_boss(ctx, u)
              ? 0.0f
              : (float)(int)fm_call_guest(ctx, 0x002CD408u, f_002CD408, u, 3u, 0u, 0u);
    if (mov < 0.1f) return false;

    FmTerrainQueryCtx tq;
    init_terrain_query_ctx(ctx, u, &tq);
    Fe5eMoveObstacle obs[128];
    int n_obs = collect_live_obstacles(ctx, u, get_unit_faction(ctx, u), obs, 128);

    float min_x, min_z, max_x, max_z;
    get_map_playable_bounds(ctx, &min_x, &min_z, &max_x, &max_z);

    Fe5eGhostState trail;
    if (!fe5e_ai_build_continuous_path(
            u, start_wx, start_wz, goal_wx, goal_wz, mov + 0.35f, 0.0f,
            min_x, min_z, max_x, max_z,
            fm_query_terrain_cost, &tq, obs, n_obs, &trail)) {
        return false;
    }

    int8_t dest_tx = goal_tx, dest_tz = goal_tz;
    fm_pick_free_logical_tile(ctx, mi, u, &tq, trail.ghost_x, trail.ghost_z, &dest_tx, &dest_tz);
    wr8(ctx, mind + 0x05u, (uint8_t)dest_tx);
    wr8(ctx, mind + 0x06u, (uint8_t)dest_tz);
    fm_arm_ai_walk(ctx, u, start_wx, start_wz, start_tx, start_tz, &trail, dest_tx, dest_tz);
    return true;
}

static float fm_query_ground_height(void *user_ctx, float wx, float wz) {
    return sample_map_height((Context *)user_ctx, wx, wz, true);
}

static bool fm_unit_is_ranged_or_caster(Context *ctx, uint32_t u) {
    if (u < 0x00100000u) return false;
    bool has_ranged_or_staff = false;
    bool has_pure_melee      = false;
    for (int s = 0; s < 5; ++s) {
        uint32_t slot_addr = u + 0xA0u + (uint32_t)s * 4u;
        if ((rd32(ctx, slot_addr) & 0xFFFFu) == 0u) continue;
        uint32_t idata = fm_call_guest(ctx, 0x002F5594u, f_002F5594, slot_addr, 0u, 0u, 0u);
        if (idata < 0x00100000u) continue;
        uint8_t wtype = rd8(ctx, idata + 0x18u);
        if (wtype == 5u) {
            has_ranged_or_staff = true;
        } else if (wtype == 3u || wtype == 4u) {
            if (fm_call_guest(ctx, 0x002E6CC8u, f_002E6CC8, u, idata, 0u, 0u) != 0u) {
                has_ranged_or_staff = true;
            }
        } else if (wtype <= 2u || wtype == 6u || wtype == 7u || wtype == 8u) {
            if (fm_call_guest(ctx, 0x002E6CC8u, f_002E6CC8, u, idata, 0u, 0u) != 0u) {
                int min_r = (int)rd8(ctx, idata + 0x23u);
                if (min_r <= 1) has_pure_melee = true;
            }
        }
    }
    return has_ranged_or_staff && !has_pure_melee;
}

static Fe5eAiPersonality fm_classify_unit_personality(Context *ctx, uint32_t u, bool *out_is_boss) {
    if (out_is_boss) *out_is_boss = false;
    if (u < 0x00100000u) return FE5E_AI_PERS_BALANCED;

    uint32_t jp = rd32(ctx, u + 0x68u);
    int jidx = (jp >= 0x00100000u) ? fe5e_job_ptr_to_idx(ctx, jp) : -1;
    uint8_t job_id = (jidx >= 0 && jidx < 256) ? (uint8_t)jidx : 0xFFu;

    bool has_bow = false, has_tome = false, has_melee = false, has_staff = false;
    for (int s = 0; s < 5; ++s) {
        uint32_t slot_addr = u + 0xA0u + (uint32_t)s * 4u;
        if ((rd32(ctx, slot_addr) & 0xFFFFu) == 0u) continue;
        uint32_t idata = fm_call_guest(ctx, 0x002F5594u, f_002F5594, slot_addr, 0u, 0u, 0u);
        if (idata < 0x00100000u) continue;
        uint8_t wtype = rd8(ctx, idata + 0x18u);
        if (wtype == 5u) {
            has_staff = true;
            continue;
        }
        if (wtype > 8u) continue;
        if (fm_call_guest(ctx, 0x002E6CC8u, f_002E6CC8, u, idata, 0u, 0u) == 0u) continue;
        if (wtype == 3u)      has_bow   = true;
        else if (wtype == 4u) has_tome  = true;
        else                  has_melee = true;
    }

    if (out_is_boss) {
        uint32_t pp = rd32(ctx, u + 0x64u);
        uint32_t attr_hi = rd32(ctx, u + 0x04u)
                         | (pp >= 0x00100000u ? rd32(ctx, pp + 0x04u) : 0u);
        *out_is_boss = fm_is_unit_immobile_boss(ctx, u) || ((attr_hi & 0x00000001u) != 0u);
    }

    return fe5e_ai_classify_personality(job_id, has_bow, has_tome, has_melee, has_staff);
}

bool fe5e_free_move_unit_wants_post_attack_kite(Context *ctx, uint32_t u) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_ai_personalities || u < 0x00100000u) return false;
    uint8_t ai_mi = rd8(ctx, u + 0x39u);
    uint8_t ai_mv = rd8(ctx, u + 0x3Bu);
    if (fm_is_unit_immobile_boss(ctx, u) || (ai_mv == 0u && ai_mi == 0u)) return false;
    if ((ai_mv == 4u || ai_mv == 5u || ai_mv == 6u) && ai_mi == 0u) return false; /* Tethered post guard */
    bool is_boss = false;
    Fe5eAiPersonality pers = fm_classify_unit_personality(ctx, u, &is_boss);
    Fe5eAiPersonalityWeights pw = fe5e_ai_personality_weights(pers, is_boss);
    if (!pw.kite_after_attack) return false;

    /* If not Disengaged and already inside an active melee hostile's OA threat zone,
     * a 0-OA post-attack kite is impossible — finish the turn immediately instead of looping! */
    if (!fe5e_actions_is_disengaged(u)) {
        uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
        uint8_t fac = get_unit_faction(ctx, u);
        if (pool_base >= 0x00100000u && fac < 3u) {
            int8_t ux = (int8_t)rd8(ctx, u + 0x90u);
            int8_t uz = (int8_t)rd8(ctx, u + 0x91u);
            float uwx = 0.0f, uwz = 0.0f;
            fe5e_fpos_sync_or_get(&g_fpos, u, ux, uz, &uwx, &uwz);
            for (uint32_t hf = 0u; hf < 3u; ++hf) {
                if (!fe5e_reactions_are_hostile(fac, (uint8_t)hf)) continue;
                uint32_t t = rd32(ctx, pool_base + hf * 0x0Cu);
                int guard = 0;
                while (t >= 0x00100000u && guard++ < 128) {
                    uint8_t thp = rd8(ctx, t + 0x8Fu);
                    uint32_t tfl = rd32(ctx, t + 0x94u);
                    if (thp > 0u && (tfl & (0xC0u | 0x20u | 0x04u)) == 0u &&
                        fe5e_reactions_unit_has_reaction(t)) {
                        float r = fm_unit_melee_threat_radius(ctx, t);
                        if (r > 0.0f) {
                            int8_t ttx = (int8_t)rd8(ctx, t + 0x90u);
                            int8_t ttz = (int8_t)rd8(ctx, t + 0x91u);
                            float twx = 0.0f, twz = 0.0f;
                            fe5e_fpos_sync_or_get(&g_fpos, t, ttx, ttz, &twx, &twz);
                            float dx = uwx - twx, dz = uwz - twz;
                            if (dx * dx + dz * dz <= r * r + 1e-4f) {
                                return false;
                            }
                        }
                    }
                    t = rd32(ctx, t + 0x0Cu);
                }
            }
        }
    }
    return true;
}

/*
 * Master Continuous Euclidean AI Planner (called from f_003C5414 AIThink::Execute).
 * Replaces grid-based Attack & Pursuit decisions with exact Euclidean targeting,
 * continuous any-angle string-pulled navigation, BG3 Personalities (High Ground,
 * Pinning, Armor-Breaker, AI Disengage, Post-Attack Split Movement Kite), and
 * single-pass continuous BG3 Dash!
 *
 * Returns true if this function handled the AI's turn completely (updated MapMind
 * and armed continuous walk playback); returns false to keep vanilla's decision.
 */
bool fe5e_free_move_plan_ai_turn(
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
) {
    if (out_used_dash)      *out_used_dash      = false;
    if (out_used_disengage) *out_used_disengage = false;
    if (out_used_kite)      *out_used_kite      = false;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_movement || u < 0x00100000u || mind < 0x00100000u) {
        return false;
    }

    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (mi < 0x00100000u || pool_base < 0x00100000u) return false;

    uint8_t fac = get_unit_faction(ctx, u);
    if (fac == 0u || fac >= 3u) return false;

    /* Preserve special non-combat AI missions (Staff=4, Item=5, Rally=0x0D, Chest/Door/Visit/Escape=0x0E)
     * while upgrading their movement path to a smooth string-pulled continuous trail! */
    if (!kite_only_pass && orig_mind_id != 0u && orig_mind_id != 1u && orig_mind_id != 3u && orig_mind_id != 0x16u) {
        int8_t sx = (int8_t)rd8(ctx, u + 0x90u);
        int8_t sz = (int8_t)rd8(ctx, u + 0x91u);
        int8_t dx = (int8_t)rd8(ctx, mind + 0x05u);
        int8_t dz = (int8_t)rd8(ctx, mind + 0x06u);
        if (dx >= 0 && dx < 32 && dz >= 0 && dz < 32 && (dx != sx || dz != sz)) {
            fe5e_free_move_smooth_ai_mission_walk(ctx, u, mind, dx, dz);
        }
        return true;
    }

    uint8_t ai_phase = rd8(ctx, u + 0x35u);
    uint8_t ai_ac    = rd8(ctx, u + 0x38u);
    uint8_t ai_mi    = rd8(ctx, u + 0x39u);
    uint8_t ai_at    = rd8(ctx, u + 0x3Au);
    uint8_t ai_mv    = rd8(ctx, u + 0x3Bu);
    bool is_immobile = fm_is_unit_immobile_boss(ctx, u) || (ai_mv == 0u && ai_mi == 0u);
    bool is_passive  = (ai_at == 0u || ai_at == 12u);

    bool ai_dashed = false;
    bool ai_followup = fe5e_actions_is_ai_followup(u, &ai_dashed);

    /* Never wake passive NPCs (e.g. unrecruited Kellam) or dormant scripted packs! */
    if (orig_mind_id == 0u && !kite_only_pass) {
        if (is_passive) return false;
        bool may_euclid_attack = (ai_phase != 0u) || (ai_ac == 1u) || is_immobile ||
                                 ai_followup || fe5e_initiative_is_unit_in_queue(u);
        if (!may_euclid_attack) return false;
    }

    int8_t start_tx = (int8_t)rd8(ctx, u + 0x90u);
    int8_t start_tz = (int8_t)rd8(ctx, u + 0x91u);
    float start_wx = 0.0f, start_wz = 0.0f;
    fe5e_fpos_sync_or_get(&g_fpos, u, start_tx, start_tz, &start_wx, &start_wz);

    float mov = 0.0f;
    if (!is_immobile) {
        if ((ai_followup || kite_only_pass) && cfg->enable_5e_actions) {
            /* Respect exact remaining Split Movement on 2nd Action / post-Dash / post-Disengage / Kite! */
            mov = fe5e_actions_get_remaining_mov_f(ctx, u);
        } else {
            mov = (float)(int)fm_call_guest(ctx, 0x002CD408u, f_002CD408, u, 3u, 0u, 0u);
        }
    }
    if (mov < 0.0f) mov = 0.0f;

    /* Respect tethered AttackRange sentries (ai_mv 4/5/6): they stay at post unless someone enters Euclidean reach!
     * Also on a follow-up action after Dashing, only continue if an enemy is actually attackable (avoid empty Wait!). */
    bool is_tethered = (ai_mv == 4u || ai_mv == 5u || ai_mv == 6u) && ai_mi == 0u;
    bool allow_move_no_atk = !is_immobile && (orig_mind_id != 0u) && !is_tethered && !kite_only_pass;
    if (ai_followup && !kite_only_pass) {
        allow_move_no_atk = (!is_immobile && !is_tethered && !ai_dashed && !is_disengaged && mov >= 0.75f);
    }

    bool is_boss = false;
    Fe5eAiPersonality personality = cfg->enable_ai_personalities
                                  ? fm_classify_unit_personality(ctx, u, &is_boss)
                                  : FE5E_AI_PERS_BALANCED;

    static Fe5eAiUnitContext aictx;
    memset(&aictx, 0, sizeof(aictx));
    aictx.unit_ptr                  = u;
    aictx.faction                   = fac;
    aictx.personality               = personality;
    aictx.is_boss                   = is_boss;
    aictx.is_disengaged             = is_disengaged;
    aictx.allow_disengage           = allow_disengage && !is_immobile && !is_tethered && !kite_only_pass;
    aictx.actions_left              = (actions_left > 0) ? actions_left : 1;
    aictx.kite_only_pass            = kite_only_pass;
    aictx.start_wx                  = start_wx;
    aictx.start_wz                  = start_wz;
    aictx.mov_budget                = mov;
    aictx.allow_dash                = allow_dash && !is_immobile && !ai_dashed && !kite_only_pass;
    aictx.allow_move_without_attack = allow_move_no_atk;
    aictx.hp                        = (int)rd8(ctx, u + 0x8Fu);
    aictx.max_hp                    = (int)fm_call_guest(ctx, 0x002F3AC0u, f_002F3AC0, u, 3u, 0u, 0u);
    get_map_playable_bounds(ctx, &aictx.min_x, &aictx.min_z, &aictx.max_x, &aictx.max_z);
    if (cfg->enable_5e_high_ground) {
        aictx.height_fn  = fm_query_ground_height;
        aictx.height_ctx = ctx;
    }

    /* Collect all equippable weapons (0=Swd..4=Tome, 6=Beaststone, 7=Dragonstone) */
    Fe5eUnitSnapshot atk_snaps[FE5E_AI_MAX_WEAPONS];
    for (int s = 0; s < 5; ++s) {
        uint32_t slot_addr = u + 0xA0u + (uint32_t)s * 4u;
        if ((rd32(ctx, slot_addr) & 0xFFFFu) == 0u) continue;
        uint32_t idata = fm_call_guest(ctx, 0x002F5594u, f_002F5594, slot_addr, 0u, 0u, 0u);
        if (idata < 0x00100000u) continue;
        if (fm_call_guest(ctx, 0x002E6CC8u, f_002E6CC8, u, idata, 0u, 0u) == 0u) continue;
        uint8_t wtype = rd8(ctx, idata + 0x18u);
        if (wtype == 5u || wtype > 8u) continue;

        int min_r = (int)rd8(ctx, idata + 0x23u);
        int max_r = (int)fm_call_guest(ctx, 0x002E6C94u, f_002E6C94, u, idata, 0u, 0u);
        if (min_r < 1) min_r = 1;
        if (max_r < min_r) max_r = min_r;

        int idx = aictx.num_weapons++;
        aictx.weapons[idx].slot          = s;
        aictx.weapons[idx].weapon_type   = (wtype >= 6u) ? 5u : wtype;
        aictx.weapons[idx].min_range     = min_r;
        aictx.weapons[idx].max_range     = max_r;
        aictx.weapons[idx].is_ranged     = (wtype == 3u || wtype == 4u || max_r >= 2);
        aictx.weapons[idx].power_hint    = (int)rd8(ctx, idata + 0x20u);
        fm_build_ai_5e_snapshot(ctx, u, s, &atk_snaps[idx]);
        aictx.weapons[idx].is_save_spell = (cfg->enable_5e_saves != 0 &&
                                            fe5e_weapon_save_type(atk_snaps[idx].weapon_id) != FE5E_SAVE_NONE);
    }

    /* Collect all live hostile targets at authoritative continuous coordinates + 5e matchup scores */
    aictx.downed_ai_mode = cfg->downed_ai_mode;
    Fe5eWtMode wt_mode = (cfg->weapon_triangle_mode >= 0 && cfg->weapon_triangle_mode <= 2)
                       ? (Fe5eWtMode)cfg->weapon_triangle_mode : FE5E_WT_ADV_DIS;
    for (uint32_t tfac = 0u; tfac < 3u; ++tfac) {
        if (!fe5e_reactions_are_hostile(fac, (uint8_t)tfac)) continue;
        uint32_t t = rd32(ctx, pool_base + tfac * 0x0Cu);
        int guard = 0;
        while (t >= 0x00100000u && guard++ < 128 && aictx.num_targets < FE5E_AI_MAX_TARGETS) {
            uint32_t tfl = rd32(ctx, t + 0x94u);
            uint8_t  thp = rd8(ctx, t + 0x8Fu);
            int8_t   ttx = (int8_t)rd8(ctx, t + 0x90u);
            int8_t   ttz = (int8_t)rd8(ctx, t + 0x91u);
            if (thp > 0u && (tfl & (0xC0u | 0x20u | 0x04u)) == 0u &&
                ttx >= 0 && ttx < 32 && ttz >= 0 && ttz < 32) {
                float twx = 0.0f, twz = 0.0f;
                fe5e_fpos_sync_or_get(&g_fpos, t, ttx, ttz, &twx, &twz);

                Fe5eAiTarget *ent = &aictx.targets[aictx.num_targets++];
                memset(ent, 0, sizeof(*ent));
                ent->unit_ptr            = t;
                ent->wx                  = twx;
                ent->wz                  = twz;
                ent->wy                  = sample_map_height(ctx, twx, twz, true);
                ent->hp                  = (int)thp;
                ent->max_hp              = (int)fm_call_guest(ctx, 0x002F3AC0u, f_002F3AC0, t, 3u, 0u, 0u);
                bool t_downed            = fe5e_downed_is_downed(t);
                ent->is_downed           = t_downed;
                ent->melee_threat_radius = t_downed ? 0.0f : fm_unit_melee_threat_radius(ctx, t);
                ent->has_reaction        = t_downed ? false : fe5e_reactions_unit_has_reaction(t);
                ent->is_ranged_or_caster = fm_unit_is_ranged_or_caster(ctx, t);

                Fe5eUnitSnapshot def_snap;
                fm_build_ai_5e_snapshot(ctx, t, -1, &def_snap);
                def_snap.is_downed = t_downed;
                ent->ac = (int)fe5e_compute_effective_ac(
                    (aictx.num_weapons > 0) ? &atk_snaps[0] : &def_snap, &def_snap
                );
                if (ent->melee_threat_radius > 0.0f) {
                    Fe5eUnitSnapshot my_def_snap;
                    fm_build_ai_5e_snapshot(ctx, u, -1, &my_def_snap);
                    Fe5eDamageProfile oa_dp = fe5e_compute_damage_profile(&def_snap, &my_def_snap);
                    ent->oa_avg_dmg = (oa_dp.avg_dmg > 0) ? (int)oa_dp.avg_dmg : 1;
                }
                for (int s = 0; s < FE5E_AI_MAX_WEAPONS; ++s) ent->weapon_score[s] = -1.0f;

                for (int wi = 0; wi < aictx.num_weapons; ++wi) {
                    int sl = aictx.weapons[wi].slot;
                    Fe5eUnitSnapshot atk_eval = atk_snaps[wi];
                    /* Per-vantage elevation is evaluated dynamically inside fe5e_ai_plan_continuous_turn
                     * whenever aictx.height_fn is set; only bake start elevation if height_fn is NULL. */
                    if (!aictx.height_fn && cfg->enable_5e_high_ground && aictx.weapons[wi].is_ranged &&
                        !aictx.weapons[wi].is_save_spell) {
                        float ay = sample_map_height(ctx, aictx.start_wx, aictx.start_wz, true);
                        atk_eval.elevation_atk_mod = fe5e_compute_elevation_mod(ay, ent->wy, true);
                    }
                    Fe5eMatchupModifiers mods = fe5e_compute_matchup_modifiers(
                        &atk_eval, &def_snap, cfg->enable_5e_advantage != 0, wt_mode, 0
                    );
                    Fe5eDamageProfile dp = fe5e_compute_damage_profile(&atk_eval, &def_snap);
                    int32_t atk_b = fe5e_compute_effective_attack_bonus(&atk_eval, &def_snap) + mods.wt_atk_mod + mods.elev_atk_mod;
                    int32_t def_ac = fe5e_compute_effective_ac(&atk_snaps[wi], &def_snap);
                    uint8_t hit_p = fe5e_calc_hit_chance_pct(atk_b, def_ac, mods.mode);
                    float exp_dmg = ((float)hit_p * 0.01f) * (float)dp.avg_dmg;
                    float sc = exp_dmg * 4.0f + ((float)hit_p * 0.05f);
                    if (dp.avg_dmg >= ent->hp && hit_p >= 35u) {
                        sc += 55.0f; /* Strong preference for securing a kill! */
                    } else if (dp.max_dmg >= ent->hp && hit_p >= 35u) {
                        sc += 22.0f;
                    }
                    if (mods.mode == FE5E_ROLL_ADVANTAGE)    sc += 6.0f;
                    if (mods.mode == FE5E_ROLL_DISADVANTAGE) sc -= 5.0f;
                    if (sc < 0.5f) sc = 0.5f;
                    ent->weapon_score[sl] = sc;
                }
            }
            t = rd32(ctx, t + 0x0Cu);
        }
    }

    FmTerrainQueryCtx tq;
    init_terrain_query_ctx(ctx, u, &tq);
    Fe5eMoveObstacle obs[128];
    int n_obs = collect_live_obstacles(ctx, u, fac, obs, 128);
    aictx.obstacles     = obs;
    aictx.num_obstacles = n_obs;
    aictx.terrain_fn    = fm_query_terrain_cost;
    aictx.terrain_ctx   = &tq;

    static Fe5eAiPlan plan;
    bool ok = fe5e_ai_plan_continuous_turn(&aictx, &plan);
    const char *pers_name = fe5e_ai_personality_name(personality);

    if (!ok || plan.kind == FE5E_AI_PLAN_NONE) {
        /* Nobody reachable in true Euclidean space (or post-attack Kite has no safe spot):
         * clear any stale grid-planned Attack/Move & action state so MapSeqAI finishes cleanly with zero ghost battle!
         * CRITICAL: On follow-up or post-attack Kite passes, explicitly set HAS_ACTED (0x01) because clearing
         * mind_id to 0 skips MapSeqMind::FinishAction (f_00160034); otherwise MapSeqAI would see HAS_ACTED == 0
         * with a wiped action state and grant the unit a brand-new full turn (double-attack bug)! */
        wr8(ctx, mind + 0x07u, 0u);
        if (kite_only_pass || ai_followup) {
            wr32(ctx, u + 0x94u, rd32(ctx, u + 0x94u) | 0x01u);
        }
        fe5e_actions_clear_unit_state(u);
        return true;
    }

    int8_t dest_tx = start_tx, dest_tz = start_tz;
    fm_pick_free_logical_tile(ctx, mi, u, &tq, plan.dest_wx, plan.dest_wz, &dest_tx, &dest_tz);

    if (plan.kind == FE5E_AI_PLAN_ATTACK) {
        /* Wake unit & pack if an unawakened sentry/boss caught a diagonal Euclidean target! */
        if (ai_phase == 0u && ai_ac >= 2u) {
            fm_call_guest(ctx, 0x00271628u, f_00271628, u, 0u, 0u, 0u);
        }
        /* Equip chosen weapon slot cleanly (mirrors vanilla f_003CAF28!) */
        int eq_slot = plan.weapon_slot;
        if (fm_call_guest(ctx, 0x002E601Cu, f_002E601C, u, (uint32_t)plan.weapon_slot, 0u, 0u) != 0u) {
            int ns = (int)fm_call_guest(ctx, 0x002F226Cu, f_002F226C, u, 0u, 0u, 0u);
            if (ns >= 0 && ns < 5) eq_slot = ns;
        }
        wr8(ctx, mind + 0x05u, (uint8_t)dest_tx);
        wr8(ctx, mind + 0x06u, (uint8_t)dest_tz);
        wr8(ctx, mind + 0x07u, 3u); /* FE5E_MIND_ATTACK */
        wr8(ctx, mind + 0x08u, (uint8_t)eq_slot);
        wr8(ctx, mind + 0x09u, rd8(ctx, plan.target_ptr + 0x8Cu));
        wr8(ctx, mind + 0x0Au, rd8(ctx, plan.target_ptr + 0x90u));
        wr8(ctx, mind + 0x0Bu, rd8(ctx, plan.target_ptr + 0x91u));

        fm_arm_ai_walk(ctx, u, start_wx, start_wz, start_tx, start_tz, &plan.trail, dest_tx, dest_tz);

        fe5e_trace_json(
            FE5E_CAT_MOVE, "ai_free_move_plan",
            "\"unit\":\"0x%08X\",\"personality\":\"%s\",\"kind\":\"ATTACK\",\"target\":\"0x%08X\",\"slot\":%d,"
            "\"start\":[%.2f,%.2f],\"dest\":[%.2f,%.2f],\"tile\":[%d,%d],"
            "\"spent\":%.2f,\"euclid\":%.2f,\"eff_range\":%d,\"orig_mind\":%u",
            u, pers_name, plan.target_ptr, eq_slot,
            start_wx, start_wz, plan.dest_wx, plan.dest_wz, (int)dest_tx, (int)dest_tz,
            plan.trail.spent_units, plan.attack_euclid_dist, plan.attack_eff_range,
            (unsigned)orig_mind_id
        );
        return true;
    }

    if (plan.kind == FE5E_AI_PLAN_DISENGAGE) {
        wr8(ctx, mind + 0x05u, (uint8_t)dest_tx);
        wr8(ctx, mind + 0x06u, (uint8_t)dest_tz);
        wr8(ctx, mind + 0x07u, 1u); /* FE5E_MIND_WAIT (action consumed as BG3 Disengage) */
        if (out_used_disengage) *out_used_disengage = true;

        fm_arm_ai_walk(ctx, u, start_wx, start_wz, start_tx, start_tz, &plan.trail, dest_tx, dest_tz);

        fe5e_trace_json(
            FE5E_CAT_MOVE, "ai_free_move_plan",
            "\"unit\":\"0x%08X\",\"personality\":\"%s\",\"kind\":\"DISENGAGE\","
            "\"start\":[%.2f,%.2f],\"dest\":[%.2f,%.2f],\"tile\":[%d,%d],"
            "\"spent\":%.2f,\"orig_mind\":%u",
            u, pers_name,
            start_wx, start_wz, plan.dest_wx, plan.dest_wz, (int)dest_tx, (int)dest_tz,
            plan.trail.spent_units, (unsigned)orig_mind_id
        );
        return true;
    }

    if (plan.kind == FE5E_AI_PLAN_KITE) {
        wr8(ctx, mind + 0x05u, (uint8_t)dest_tx);
        wr8(ctx, mind + 0x06u, (uint8_t)dest_tz);
        wr8(ctx, mind + 0x07u, 1u); /* FE5E_MIND_WAIT (post-attack Split Movement kite) */
        if (out_used_kite) *out_used_kite = true;

        fm_arm_ai_walk(ctx, u, start_wx, start_wz, start_tx, start_tz, &plan.trail, dest_tx, dest_tz);

        fe5e_trace_json(
            FE5E_CAT_MOVE, "ai_free_move_plan",
            "\"unit\":\"0x%08X\",\"personality\":\"%s\",\"kind\":\"KITE\","
            "\"start\":[%.2f,%.2f],\"dest\":[%.2f,%.2f],\"tile\":[%d,%d],"
            "\"spent\":%.2f,\"orig_mind\":%u",
            u, pers_name,
            start_wx, start_wz, plan.dest_wx, plan.dest_wz, (int)dest_tx, (int)dest_tz,
            plan.trail.spent_units, (unsigned)orig_mind_id
        );
        return true;
    }

    if (plan.kind == FE5E_AI_PLAN_MOVE) {
        wr8(ctx, mind + 0x05u, (uint8_t)dest_tx);
        wr8(ctx, mind + 0x06u, (uint8_t)dest_tz);
        wr8(ctx, mind + 0x07u, 1u); /* FE5E_MIND_WAIT */
        if (out_used_dash) *out_used_dash = plan.used_dash;

        fm_arm_ai_walk(ctx, u, start_wx, start_wz, start_tx, start_tz, &plan.trail, dest_tx, dest_tz);

        fe5e_trace_json(
            FE5E_CAT_MOVE, "ai_free_move_plan",
            "\"unit\":\"0x%08X\",\"personality\":\"%s\",\"kind\":\"MOVE\",\"target\":\"0x%08X\",\"dash\":%d,"
            "\"start\":[%.2f,%.2f],\"dest\":[%.2f,%.2f],\"tile\":[%d,%d],"
            "\"spent\":%.2f,\"orig_mind\":%u",
            u, pers_name, plan.target_ptr, plan.used_dash ? 1 : 0,
            start_wx, start_wz, plan.dest_wx, plan.dest_wz, (int)dest_tx, (int)dest_tz,
            plan.trail.spent_units, (unsigned)orig_mind_id
        );
        return true;
    }

    return false;
}

/* ============================================================================
 * Hook 8d: f_0021E404 — MapSeqAI::BuildMovePath(MapSeqAI *seq, Unit *u)
 * Writes our clean minimal step handoff into MapMove & MapMind+0x12 when a
 * continuous AI walk is armed, bypassing Awakening's legacy BFS pathfinder and
 * cardinal L-path ambush collision trap (mind_id = 0x18)!
 * ============================================================================ */
void f_0021E404(Context *ctx) {
    if (ctx->r[15] == 0x0021E404u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t u = ctx->r[1];
        if (cfg && cfg->enable_free_movement && g_walk.armed && g_walk.unit_ptr == u) {
            uint32_t mi       = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
            uint32_t map_move = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x04u) : 0u;
            uint32_t mind     = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x0Cu) : 0u;
            if (map_move >= 0x00100000u && mind >= 0x00100000u &&
                fm_call_guest(ctx, 0x002EBB80u, f_002EBB80, mind, 0u, 0u, 0u) == 0u) {
                int8_t start_tx = (int8_t)rd8(ctx, u + 0x90u);
                int8_t start_tz = (int8_t)rd8(ctx, u + 0x91u);
                int8_t dest_tx  = (int8_t)rd8(ctx, mind + 0x05u);
                int8_t dest_tz  = (int8_t)rd8(ctx, mind + 0x06u);

                uint8_t steps[64];
                memset(steps, 0, sizeof(steps));
                int idx = 0;
                int cx = (int)start_tx;
                int cz = (int)start_tz;
                while (cx != (int)dest_tx && idx < 60) {
                    steps[idx++] = ((int)dest_tx > cx) ? 0x02u : 0x01u;
                    cx += ((int)dest_tx > cx) ? 1 : -1;
                }
                while (cz != (int)dest_tz && idx < 60) {
                    steps[idx++] = ((int)dest_tz > cz) ? 0x04u : 0x08u;
                    cz += ((int)dest_tz > cz) ? 1 : -1;
                }
                if (idx == 0 && g_walk.total_arc > 0.05f) {
                    steps[idx++] = 0x20u; /* Sub-tile continuous move hop -> spawns ProcMoveCommon! */
                }
                steps[idx] = 0x80u;

                for (int k = 0; k < 64; ++k) {
                    wr8(ctx, map_move + (uint32_t)k, steps[k]);
                    wr8(ctx, mind + 0x12u + (uint32_t)k, steps[k]);
                }
                wr8(ctx, map_move + 0x81u, (uint8_t)start_tx);
                wr8(ctx, map_move + 0x82u, (uint8_t)start_tz);
                wr8(ctx, map_move + 0x83u, (uint8_t)dest_tx);
                wr8(ctx, map_move + 0x84u, (uint8_t)dest_tz);
                wr8(ctx, map_move + 0x85u, (uint8_t)dest_tx);
                wr8(ctx, map_move + 0x86u, (uint8_t)dest_tz);
                wr8(ctx, map_move + 0x88u, 0u);

                ctx->r[15] = ctx->r[14];
                return;
            }
        }
    }
    __orig_f_0021E404(ctx);
}

/* ============================================================================
 * Hook 8e: f_001608E0 — MapSeqMind::MoveActor(Proc *proc)
 * Ensures even sub-tile continuous AI movements (where dest_tx == start_tx and
 * dest_tz == start_tz while total_arc > 0.05u) animate smoothly along g_walk.trail!
 * ============================================================================ */
void f_001608E0(Context *ctx) {
    if (ctx->r[15] == 0x001608E0u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_movement &&
            g_walk.armed && !g_walk.walk_finished && g_walk.total_arc > 0.05f) {
            uint32_t mi   = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
            uint32_t mind = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x0Cu) : 0u;
            uint32_t u    = (mind >= 0x00100000u)
                          ? fm_call_guest(ctx, 0x002EBEC8u, f_002EBEC8, mind, 0u, 0u, 0u)
                          : 0u;
            if (u == g_walk.unit_ptr &&
                rd8(ctx, u + 0x90u) == rd8(ctx, mind + 0x05u) &&
                rd8(ctx, u + 0x91u) == rd8(ctx, mind + 0x06u)) {
                uint32_t actor = rd32(ctx, u + 0x7Cu);
                if (actor >= 0x00100000u) {
                    uint32_t proc = ctx->r[0];
                    ctx->r[0]  = actor;
                    ctx->r[1]  = proc;
                    ctx->r[2]  = mind + 0x12u;
                    ctx->r[3]  = 1u;
                    ctx->r[15] = 0x002EAB40u;
                    f_002EAB40(ctx);
                    return;
                }
            }
        }
    }
    __orig_f_001608E0(ctx);
}

/* ============================================================================
 * Unified Obstacle- & Blocker-Aware Real-Time 3D Enemy Danger Zones (f_001C3850)
 *   1. Reads Awakening's authoritative Danger Zone toggle (*(MapInfo+0xBA5C) & 1)
 *      so the Danger Zone stays visible & updates dynamically while steering!
 *   2. Runs exact 0.50u bounded Dijkstra per enemy using Awakening's real terrain
 *      movement costs, wall clearance, and continuous hostile body-blocking
 *      (substituting the moving shadow's live position in real time so plugging a
 *      chokepoint immediately morphs & shrinks the danger field behind you!).
 *   3. Renders ONE unified, non-overlapping Marching-Squares fill + smooth isoline
 *      contour border (wraps cleanly around walls, cliffs, forests & blockers!).
 *   4. Clicking (A -> Unit+0x94 & 0x8000) or hovering an enemy isolates THAT enemy's
 *      exact obstacle-wrapping amber movement contour + crimson attack danger zone!
 * ============================================================================ */

typedef struct FmDangerEnemySpec {
    uint32_t unit_ptr;
    float    wx;
    float    wz;
    float    mov;
    float    min_reach;
    float    max_reach;
    bool     is_marked;
    bool     is_hovered;
} FmDangerEnemySpec;

typedef struct FmDangerFieldCache {
    bool            valid;
    uint64_t        fingerprint;
    Fe5eDangerField field;
} FmDangerFieldCache;

static FmDangerFieldCache g_danger_global_cache;
static FmDangerFieldCache g_danger_focus_cache;

static void fm_danger_caches_invalidate(void) {
    g_danger_global_cache.valid       = false;
    g_danger_global_cache.fingerprint = 0u;
    g_danger_focus_cache.valid        = false;
    g_danger_focus_cache.fingerprint  = 0u;
}

static bool fm_is_unit_immobile_boss(Context *ctx, uint32_t u) {
    uint32_t pp = rd32(ctx, u + 0x64u);
    uint32_t jp = rd32(ctx, u + 0x68u);
    uint32_t attr_lo = rd32(ctx, u + 0x00u)
                     | (pp >= 0x00100000u ? rd32(ctx, pp + 0x00u) : 0u)
                     | (jp >= 0x00100000u ? rd32(ctx, jp + 0x00u) : 0u);
    if ((attr_lo & 0x40u) != 0u) return true; /* SID_移動禁止 */
    /* Stationary guards with AI_MV_Null (0) && AI_MI_Null (0) */
    uint8_t ai_mi = rd8(ctx, u + 0x39u);
    uint8_t ai_mv = rd8(ctx, u + 0x3Bu);
    return (ai_mv == 0u && ai_mi == 0u);
}

static inline void fm_hash_u32(uint64_t *h, uint32_t v) {
    *h ^= (uint64_t)v;
    *h *= 1099511628211ULL;
}

static uint64_t fm_danger_fingerprint(
    uint32_t map_info_ptr,
    float min_x, float min_z, float max_x, float max_z,
    const FmDangerEnemySpec *enemies, int n_enemies,
    bool focus_only,
    const Fe5eMoveObstacle *obstacles, int n_obstacles
) {
    uint64_t h = 14695981039346656037ULL;
    fm_hash_u32(&h, map_info_ptr);
    fm_hash_u32(&h, (uint32_t)(int32_t)floorf(min_x * 16.0f));
    fm_hash_u32(&h, (uint32_t)(int32_t)floorf(min_z * 16.0f));
    fm_hash_u32(&h, (uint32_t)(int32_t)floorf(max_x * 16.0f));
    fm_hash_u32(&h, (uint32_t)(int32_t)floorf(max_z * 16.0f));
    fm_hash_u32(&h, focus_only ? 1u : 0u);

    for (int i = 0; i < n_enemies; ++i) {
        if (focus_only && !enemies[i].is_marked && !enemies[i].is_hovered) continue;
        fm_hash_u32(&h, enemies[i].unit_ptr);
        fm_hash_u32(&h, (uint32_t)(int32_t)floorf(enemies[i].wx * 32.0f + 0.5f));
        fm_hash_u32(&h, (uint32_t)(int32_t)floorf(enemies[i].wz * 32.0f + 0.5f));
        fm_hash_u32(&h, (uint32_t)(int32_t)floorf(enemies[i].mov * 16.0f + 0.5f));
        fm_hash_u32(&h, (uint32_t)(int32_t)floorf(enemies[i].min_reach * 32.0f + 0.5f));
        fm_hash_u32(&h, (uint32_t)(int32_t)floorf(enemies[i].max_reach * 32.0f + 0.5f));
    }
    fm_hash_u32(&h, (uint32_t)n_obstacles);
    for (int i = 0; i < n_obstacles; ++i) {
        fm_hash_u32(&h, obstacles[i].unit_ptr);
        fm_hash_u32(&h, obstacles[i].is_hostile ? 1u : 0u);
        fm_hash_u32(&h, (uint32_t)(int32_t)floorf(obstacles[i].wx * 32.0f + 0.5f));
        fm_hash_u32(&h, (uint32_t)(int32_t)floorf(obstacles[i].wz * 32.0f + 0.5f));
    }
    return h;
}

static void fm_danger_cache_update(
    Context *ctx,
    FmDangerFieldCache *cache,
    uint32_t map_info_ptr,
    float min_x, float min_z, float max_x, float max_z,
    const FmDangerEnemySpec *enemies, int n_enemies,
    bool focus_only,
    const Fe5eMoveObstacle *obstacles, int n_obstacles
) {
    uint64_t fp = fm_danger_fingerprint(
        map_info_ptr, min_x, min_z, max_x, max_z,
        enemies, n_enemies, focus_only, obstacles, n_obstacles
    );
    if (cache->valid && cache->fingerprint == fp) {
        return; /* Exact scene match -> 0.00ms cached reuse! */
    }

    fe5e_danger_field_init(&cache->field, min_x, min_z, max_x, max_z);
    for (int i = 0; i < n_enemies; ++i) {
        if (focus_only && !enemies[i].is_marked && !enemies[i].is_hovered) continue;
        FmTerrainQueryCtx tq;
        init_terrain_query_ctx(ctx, enemies[i].unit_ptr, &tq);

        Fe5eDangerEnemy de;
        de.unit_ptr  = enemies[i].unit_ptr;
        de.wx        = enemies[i].wx;
        de.wz        = enemies[i].wz;
        de.mov       = enemies[i].mov;
        de.min_reach = enemies[i].min_reach;
        de.max_reach = enemies[i].max_reach;
        de.cost_fn   = fm_query_terrain_cost;
        de.cost_ctx  = &tq;

        fe5e_danger_field_add_enemy(&cache->field, &de, obstacles, n_obstacles, focus_only);
    }

    cache->fingerprint = fp;
    cache->valid       = true;
}

/* Emit a clipped convex polygon (3..6 verts) as 1..4 ground-hugging quads */
static void emit_3d_poly_counted_fm(Context *ctx, const float *px, const float *pz, int nv, float y_bias, uint32_t rgba, int *quad_count) {
    if (nv < 3) return;
    float py[6];
    for (int i = 0; i < nv; ++i) {
        py[i] = sample_overlay_ground_height(ctx, px[i], pz[i]) + y_bias;
    }
    if (nv == 3) {
        emit_3d_quad_fm(
            ctx,
            px[0], py[0], pz[0],
            px[1], py[1], pz[1],
            px[2], py[2], pz[2],
            px[2], py[2], pz[2],
            rgba, rgba, rgba, rgba
        );
        if (quad_count) (*quad_count)++;
    } else if (nv == 4) {
        emit_3d_quad_fm(
            ctx,
            px[0], py[0], pz[0],
            px[1], py[1], pz[1],
            px[3], py[3], pz[3],
            px[2], py[2], pz[2],
            rgba, rgba, rgba, rgba
        );
        if (quad_count) (*quad_count)++;
    } else {
        /* Triangle fan for 5..6-vertex Marching-Squares polygon */
        for (int i = 1; i + 1 < nv; ++i) {
            emit_3d_quad_fm(
                ctx,
                px[0],     py[0],     pz[0],
                px[i],     py[i],     pz[i],
                px[i + 1], py[i + 1], pz[i + 1],
                px[i + 1], py[i + 1], pz[i + 1],
                rgba, rgba, rgba, rgba
            );
            if (quad_count) (*quad_count)++;
        }
    }
}

static void emit_3d_poly_fm(Context *ctx, const float *px, const float *pz, int nv, float y_bias, uint32_t rgba) {
    emit_3d_poly_counted_fm(ctx, px, pz, nv, y_bias, rgba, NULL);
}

/* Emit a crisp ground-hugging Marching-Squares isoline contour ribbon from (ax,az) -> (bx,bz).
 * CW cell traversal guarantees inside (sdf <= 0) is on the right and outside (sdf > 0) is on the left,
 * so outward unit normal is (+(bz-az)/L, -(bx-ax)/L). */
static void emit_marching_border_seg(
    Context *ctx,
    float ax, float az,
    float bx, float bz,
    float min_x, float min_z, float max_x, float max_z,
    float border_in, float border_out,
    float y_bias,
    uint32_t border_rgba,
    int *quad_count
) {
    float vx = bx - ax;
    float vz = bz - az;
    float len = sqrtf(vx * vx + vz * vz);
    if (len < 1e-4f) return;

    float nx =  vz / len;
    float nz = -vx / len;

    float ix0 = clampf_fm(ax - nx * border_in,  min_x, max_x);
    float iz0 = clampf_fm(az - nz * border_in,  min_z, max_z);
    float ix1 = clampf_fm(bx - nx * border_in,  min_x, max_x);
    float iz1 = clampf_fm(bz - nz * border_in,  min_z, max_z);
    float ox0 = clampf_fm(ax + nx * border_out, min_x, max_x);
    float oz0 = clampf_fm(az + nz * border_out, min_z, max_z);
    float ox1 = clampf_fm(bx + nx * border_out, min_x, max_x);
    float oz1 = clampf_fm(bz + nz * border_out, min_z, max_z);

    /* Sample inside walkable floor height for both edges of the narrow ribbon so it never tilts up wall faces */
    float y0 = sample_overlay_ground_height(ctx, ix0, iz0) + y_bias;
    float y1 = sample_overlay_ground_height(ctx, ix1, iz1) + y_bias;

    emit_3d_quad_fm(
        ctx,
        ix0, y0, iz0,
        ix1, y1, iz1,
        ox0, y0, oz0,
        ox1, y1, oz1,
        border_rgba, border_rgba, border_rgba, border_rgba
    );
    if (quad_count) (*quad_count)++;
}

static inline float ms_interp_t(float a, float b) {
    float denom = a - b;
    float t = (fabsf(denom) > 1e-5f) ? (a / denom) : 0.5f;
    return clampf_fm(t, 0.0f, 1.0f);
}

/*
 * Draw an obstacle- & blocker-wrapping 2D SDF field directly via Marching-Squares:
 *   - Coalesced flat-span interior fill quads (zero double-blend, ~8x quad savings!)
 *   - Exact saddle-resolved boundary fill polygons (zero bow-ties!)
 *   - Smooth isoline outer perimeter contour ribbons (wraps seamlessly around walls,
 *     cliffs, chokepoints, and your live moving shadow!)
 */
static void draw_danger_field_sdf(
    Context *ctx,
    const Fe5eDangerField *f,
    const float *sdf,
    uint32_t fill_rgba,
    uint32_t border_rgba,
    float fill_y,
    float border_y,
    float border_in,
    float border_out
) {
    if (!f || !sdf || f->w < 2 || f->h < 2) return;
    bool draw_fill   = (fill_rgba != 0u);
    bool draw_border = (border_rgba != 0u);
    if (!draw_fill && !draw_border) return;

    int w = f->w;
    int h = f->h;
    float ox = f->origin_x;
    float oz = f->origin_z;
    float st = f->step;

    /* Find tight bounding cell range that actually contains sdf <= 0 */
    int min_ix = w, max_ix = -1, min_iz = h, max_iz = -1;
    for (int iz = 0; iz < h; ++iz) {
        const float *row = sdf + iz * w;
        for (int ix = 0; ix < w; ++ix) {
            if (row[ix] <= 0.0f) {
                if (ix < min_ix) min_ix = ix;
                if (ix > max_ix) max_ix = ix;
                if (iz < min_iz) min_iz = iz;
                if (iz > max_iz) max_iz = iz;
            }
        }
    }
    if (max_ix < 0) return;

    /* Expand by 1 cell around active region so boundary transitions are included */
    int c_x0 = (min_ix > 0) ? (min_ix - 1) : 0;
    int c_z0 = (min_iz > 0) ? (min_iz - 1) : 0;
    int c_x1 = (max_ix + 1 < w) ? max_ix : (w - 2);
    int c_z1 = (max_iz + 1 < h) ? max_iz : (h - 2);

    /* Sample terrain heights only inside active sub-rectangle for fast flat-span coalescing */
    static float s_hy[FE5E_DANGER_MAX_H][FE5E_DANGER_MAX_W];
    if (draw_fill) {
        for (int iz = c_z0; iz <= c_z1 + 1; ++iz) {
            float z = oz + ((float)iz + 0.5f) * st;
            for (int ix = c_x0; ix <= c_x1 + 1; ++ix) {
                float x = ox + ((float)ix + 0.5f) * st;
                s_hy[iz][ix] = sample_overlay_ground_height(ctx, x, z);
            }
        }
    }

    int quad_count = 0;
    const int MAX_QUADS = 2200; /* Stay well inside Awakening's 4,096-quad dynamic vertex pool */

    for (int iz = c_z0; iz <= c_z1 && quad_count < MAX_QUADS; ++iz) {
        float z0 = oz + ((float)iz + 0.5f) * st;
        float z1 = z0 + st;
        int ix = c_x0;
        while (ix <= c_x1 && quad_count < MAX_QUADS) {
            float d0 = sdf[iz * w + ix];             /* TL */
            float d1 = sdf[iz * w + (ix + 1)];       /* TR */
            float d2 = sdf[(iz + 1) * w + (ix + 1)]; /* BR */
            float d3 = sdf[(iz + 1) * w + ix];       /* BL */

            int m = (d0 <= 0.0f ? 1 : 0)
                  | (d1 <= 0.0f ? 2 : 0)
                  | (d2 <= 0.0f ? 4 : 0)
                  | (d3 <= 0.0f ? 8 : 0);
            if (m == 0) {
                ix++;
                continue;
            }

            if (m == 15) {
                if (!draw_fill) {
                    ix++;
                    continue;
                }
                int start_ix = ix;
                float h_top = s_hy[iz][ix];
                float h_bot = s_hy[iz + 1][ix];
                bool flat_start = (fabsf(s_hy[iz][ix + 1] - h_top) < 0.02f &&
                                   fabsf(s_hy[iz + 1][ix + 1] - h_bot) < 0.02f);
                ix++;
                if (flat_start) {
                    while (ix <= c_x1 &&
                           sdf[iz * w + ix] <= 0.0f && sdf[iz * w + (ix + 1)] <= 0.0f &&
                           sdf[(iz + 1) * w + (ix + 1)] <= 0.0f && sdf[(iz + 1) * w + ix] <= 0.0f &&
                           fabsf(s_hy[iz][ix + 1] - h_top) < 0.02f &&
                           fabsf(s_hy[iz + 1][ix + 1] - h_bot) < 0.02f) {
                        ix++;
                    }
                }
                float sx0 = ox + ((float)start_ix + 0.5f) * st;
                float sx1 = ox + ((float)ix + 0.5f) * st;
                emit_3d_quad_fm(
                    ctx,
                    sx0, s_hy[iz][start_ix]     + fill_y, z0,
                    sx1, s_hy[iz][ix]           + fill_y, z0,
                    sx0, s_hy[iz + 1][start_ix] + fill_y, z1,
                    sx1, s_hy[iz + 1][ix]       + fill_y, z1,
                    fill_rgba, fill_rgba, fill_rgba, fill_rgba
                );
                quad_count++;
                continue;
            }

            float x0 = ox + ((float)ix + 0.5f) * st;
            float x1 = x0 + st;

            /* Exact saddle resolution for diagonal cases (m == 5 TL+BR, m == 10 TR+BL) */
            if (m == 5 || m == 10) {
                float e0x = x0 + st * ms_interp_t(d0, d1), e0z = z0; /* Top edge */
                float e1x = x1, e1z = z0 + st * ms_interp_t(d1, d2); /* Right edge */
                float e2x = x1 - st * ms_interp_t(d2, d3), e2z = z1; /* Bottom edge */
                float e3x = x0, e3z = z1 - st * ms_interp_t(d3, d0); /* Left edge */
                float dc = 0.25f * (d0 + d1 + d2 + d3);

                if (m == 5) {
                    if (dc > 0.0f) {
                        if (draw_fill) {
                            float tx1[3] = { x0, e0x, e3x }, tz1[3] = { z0, e0z, e3z };
                            float tx2[3] = { x1, e2x, e1x }, tz2[3] = { z1, e2z, e1z };
                            emit_3d_poly_counted_fm(ctx, tx1, tz1, 3, fill_y, fill_rgba, &quad_count);
                            emit_3d_poly_counted_fm(ctx, tx2, tz2, 3, fill_y, fill_rgba, &quad_count);
                        }
                        if (draw_border) {
                            emit_marching_border_seg(ctx, e0x, e0z, e3x, e3z, f->min_x, f->min_z, f->max_x, f->max_z, border_in, border_out, border_y, border_rgba, &quad_count);
                            emit_marching_border_seg(ctx, e2x, e2z, e1x, e1z, f->min_x, f->min_z, f->max_x, f->max_z, border_in, border_out, border_y, border_rgba, &quad_count);
                        }
                    } else {
                        if (draw_fill) {
                            float hx[6] = { x0, e0x, e1x, x1, e2x, e3x };
                            float hz[6] = { z0, e0z, e1z, z1, e2z, e3z };
                            emit_3d_poly_counted_fm(ctx, hx, hz, 6, fill_y, fill_rgba, &quad_count);
                        }
                        if (draw_border) {
                            emit_marching_border_seg(ctx, e0x, e0z, e1x, e1z, f->min_x, f->min_z, f->max_x, f->max_z, border_in, border_out, border_y, border_rgba, &quad_count);
                            emit_marching_border_seg(ctx, e2x, e2z, e3x, e3z, f->min_x, f->min_z, f->max_x, f->max_z, border_in, border_out, border_y, border_rgba, &quad_count);
                        }
                    }
                } else { /* m == 10 */
                    if (dc > 0.0f) {
                        if (draw_fill) {
                            float tx1[3] = { x1, e1x, e0x }, tz1[3] = { z0, e1z, e0z };
                            float tx2[3] = { x0, e3x, e2x }, tz2[3] = { z1, e3z, e2z };
                            emit_3d_poly_counted_fm(ctx, tx1, tz1, 3, fill_y, fill_rgba, &quad_count);
                            emit_3d_poly_counted_fm(ctx, tx2, tz2, 3, fill_y, fill_rgba, &quad_count);
                        }
                        if (draw_border) {
                            emit_marching_border_seg(ctx, e1x, e1z, e0x, e0z, f->min_x, f->min_z, f->max_x, f->max_z, border_in, border_out, border_y, border_rgba, &quad_count);
                            emit_marching_border_seg(ctx, e3x, e3z, e2x, e2z, f->min_x, f->min_z, f->max_x, f->max_z, border_in, border_out, border_y, border_rgba, &quad_count);
                        }
                    } else {
                        if (draw_fill) {
                            float hx[6] = { e0x, x1, e1x, e2x, x0, e3x };
                            float hz[6] = { e0z, z0, e1z, e2z, z1, e3z };
                            emit_3d_poly_counted_fm(ctx, hx, hz, 6, fill_y, fill_rgba, &quad_count);
                        }
                        if (draw_border) {
                            emit_marching_border_seg(ctx, e1x, e1z, e2x, e2z, f->min_x, f->min_z, f->max_x, f->max_z, border_in, border_out, border_y, border_rgba, &quad_count);
                            emit_marching_border_seg(ctx, e3x, e3z, e0x, e0z, f->min_x, f->min_z, f->max_x, f->max_z, border_in, border_out, border_y, border_rgba, &quad_count);
                        }
                    }
                }
                ix++;
                continue;
            }

            /* Standard 12 boundary cases -> CW clip polygon + exact exit->enter contour segment */
            const float cx[4] = { x0, x1, x1, x0 };
            const float cz[4] = { z0, z0, z1, z1 };
            const float cd[4] = { d0, d1, d2, d3 };
            float poly_x[6], poly_z[6];
            int nv = 0;
            float exit_x = 0.0f, exit_z = 0.0f, enter_x = 0.0f, enter_z = 0.0f;
            bool has_exit = false, has_enter = false;

            for (int k = 0; k < 4 && nv < 6; ++k) {
                int kn = (k + 1) & 3;
                bool in0 = (cd[k]  <= 0.0f);
                bool in1 = (cd[kn] <= 0.0f);
                if (in0) {
                    poly_x[nv] = cx[k];
                    poly_z[nv] = cz[k];
                    nv++;
                }
                if (in0 != in1 && nv < 6) {
                    float t = ms_interp_t(cd[k], cd[kn]);
                    float px = cx[k] + (cx[kn] - cx[k]) * t;
                    float pz = cz[k] + (cz[kn] - cz[k]) * t;
                    poly_x[nv] = px;
                    poly_z[nv] = pz;
                    nv++;
                    if (in0) {
                        exit_x = px; exit_z = pz; has_exit = true;
                    } else {
                        enter_x = px; enter_z = pz; has_enter = true;
                    }
                }
            }
            if (draw_fill && nv >= 3) {
                emit_3d_poly_counted_fm(ctx, poly_x, poly_z, nv, fill_y, fill_rgba, &quad_count);
            }
            if (draw_border && has_exit && has_enter) {
                emit_marching_border_seg(
                    ctx, exit_x, exit_z, enter_x, enter_z,
                    f->min_x, f->min_z, f->max_x, f->max_z,
                    border_in, border_out, border_y, border_rgba, &quad_count
                );
            }
            ix++;
        }
    }
}

void fe5e_free_move_pre_map_render(Context *ctx) {
    memset(&g_render_restore, 0, sizeof(g_render_restore));

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    uint32_t gcfg = rd32(ctx, FE_GAME_CONFIG_PTR_ADDR);
    if (gcfg >= 0x00100000u && fm_writable(ctx, gcfg + 0x0Cu, 1u)) {
        if (cfg && cfg->enable_free_movement) {
            /* 0. Root Floor Grid Removal: f_003F3F44 drives the 3D terrain shader grid
             *    material alpha directly from *(GameConfig + 0x0C) every single frame! */
            uint8_t cur_op = rd8(ctx, gcfg + 0x0Cu);
            if (!g_saved_grid_opacity_valid && cur_op != 0u) {
                g_saved_grid_opacity = cur_op;
                g_saved_grid_opacity_valid = true;
            }
            if (cur_op != 0u) {
                wr8(ctx, gcfg + 0x0Cu, 0x00u);
            }
        } else if (g_saved_grid_opacity_valid) {
            wr8(ctx, gcfg + 0x0Cu, g_saved_grid_opacity);
            g_saved_grid_opacity_valid = false;
        }
    }

    if (!cfg || !cfg->enable_free_movement) return;

    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi < 0x00100000u) return;

    /* 1. Read Awakening's authoritative Danger Zone (X) toggle bit at MapInfo + 0xBA5C!
     *    This stays ON even when you click on your unit to move! */
    if ((rd32(ctx, mi + 0xBA5Cu) & 1u) != 0u) {
        g_render_restore.global_danger_on = true;
    }

    uint32_t map_render = rd32(ctx, mi + 0x20u);
    if (map_render < 0x00100000u) return;

    /* 2. Suppress Global Danger Area (X: MapRender + 0x10) square tile mesh */
    uint32_t danger_obj = rd32(ctx, map_render + 0x10u);
    if (danger_obj >= 0x00100000u) {
        uint32_t mesh_ptr = rd32(ctx, danger_obj + 0x00u);
        if (mesh_ptr >= 0x00100000u) {
            uint32_t cnt = rd32(ctx, mesh_ptr + 0x08u);
            if (cnt != 0u) {
                g_render_restore.active             = true;
                g_render_restore.global_danger_on   = true;
                g_render_restore.addr_danger_global = mesh_ptr + 0x08u;
                g_render_restore.orig_danger_global = cnt;
                wr32(ctx, mesh_ptr + 0x08u, 0u);
            }
        }
    }

    /* 3. Suppress Individually Marked Enemy (A on enemy) OR Battle Prep blue squares (MapRender + 0x08) */
    uint32_t marked_obj = rd32(ctx, map_render + 0x08u);
    if (marked_obj >= 0x00100000u) {
        uint32_t m0 = rd32(ctx, marked_obj + 0x00u);
        uint32_t m1 = rd32(ctx, marked_obj + 0x04u);
        uint32_t c0 = (m0 >= 0x00100000u) ? rd32(ctx, m0 + 0x08u) : 0u;
        uint32_t c1 = (m1 >= 0x00100000u) ? rd32(ctx, m1 + 0x08u) : 0u;
        if (c0 != 0u || c1 != 0u) {
            g_render_restore.active = true;
            if (!fm_is_in_battle_prep(ctx)) {
                g_render_restore.marked_danger_on = true;
            }
            if (c0 != 0u) {
                g_render_restore.addr_marked_0 = m0 + 0x08u;
                g_render_restore.orig_marked_0 = c0;
                wr32(ctx, m0 + 0x08u, 0u);
            }
            if (c1 != 0u) {
                g_render_restore.addr_marked_1 = m1 + 0x08u;
                g_render_restore.orig_marked_1 = c1;
                wr32(ctx, m1 + 0x08u, 0u);
            }
        }
    }

    /* 4. Suppress Awakening's square hover/move/target range overlay (MapRender + 0x0C)
     *    ALWAYS in Free Movement mode (outside Battle Prep!) — eliminates blue/red hover grids,
     *    green Pair-Up/Trade/Heal squares, and red Attack target squares completely! */
    if (fm_is_free_cursor_active(ctx)) {
        if (fm_is_in_idle_browse(ctx) && !g_ghost.active) {
            uint32_t cursor = rd32(ctx, mi + 0x18u);
            if (cursor >= 0x00100000u) {
                float cx = rdf32(ctx, cursor + 0x04u);
                float cz = rdf32(ctx, cursor + 0x08u);
                uint32_t hov = fm_find_unit_at_cursor(ctx, cx, cz, FE5E_CURSOR_HOVER_RADIUS);
                g_render_restore.hovered_unit = hov;
                /* Align cursor+0x14/0x18 & MapInfo+0x52 cell for __orig_f_001C3850 so Awakening's
                 * Top-Right Quick-Info Card (f_0041A2E4) ALWAYS shows the exact continuous-hovered unit! */
                fm_cursor_grid_swap_begin(ctx, &g_render_restore.quick_info_swap, mi, cursor, hov);
            }
        }
        uint32_t range_obj = rd32(ctx, map_render + 0x0Cu);
        if (range_obj >= 0x00100000u) {
            uint32_t mesh_ptr = rd32(ctx, range_obj + 0x00u);
            if (mesh_ptr >= 0x00100000u) {
                uint32_t cnt = rd32(ctx, mesh_ptr + 0x08u);
                if (cnt != 0u) {
                    g_render_restore.active           = true;
                    g_render_restore.addr_hover_range = mesh_ptr + 0x08u;
                    g_render_restore.orig_hover_range = cnt;
                    wr32(ctx, mesh_ptr + 0x08u, 0u);
                }
            }
        }
    }
}

/* ============================================================================
 * BG3 Item Throwing: Live 3D Map Aiming, Parabolic Arc, Bottle Flight & Splash
 * ============================================================================ */
extern void fe5e_actions_on_throw_impact(
    Context *ctx, uint32_t actor_u, int inv_slot, const Fe5eThrowItemInfo *info, float tx, float tz
);

typedef enum Fe5eThrowUiPhase {
    FE5E_THROW_UI_NONE   = 0,
    FE5E_THROW_UI_AIM    = 1,
    FE5E_THROW_UI_FLIGHT = 2,
    FE5E_THROW_UI_SPLASH = 3
} Fe5eThrowUiPhase;

typedef struct Fe5eThrowUiState {
    Fe5eThrowUiPhase  phase;
    uint32_t          actor_u;
    int               inv_slot;
    Fe5eThrowItemInfo info;
    float             orig_x;
    float             orig_z;
    float             aim_x;
    float             aim_z;
    float             range_u;
    int64_t           last_tick_ms;
    int64_t           ignore_btn_until_ms;
    int64_t           phase_start_ms;
    int               in_splash_count;
    int               in_splash_downed;
} Fe5eThrowUiState;

static Fe5eThrowUiState g_throw_ui;

void fe5e_throw_ui_reset(void) {
    memset(&g_throw_ui, 0, sizeof(g_throw_ui));
}

static void throw_ui_count_splash_allies(Context *ctx, float tx, float tz, int *out_cnt, int *out_downed) {
    int cnt = 0, dwn = 0;
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base >= 0x00100000u) {
        const float r  = FE5E_THROW_SPLASH_RADIUS + 0.15f;
        const float r2 = r * r;
        static const uint32_t facs[2] = { 0u, 2u };
        for (int fi = 0; fi < 2; ++fi) {
            uint32_t ally = rd32(ctx, pool_base + facs[fi] * 0x0Cu);
            int guard = 0;
            while (ally >= 0x00100000u && guard++ < 128) {
                uint32_t fl = rd32(ctx, ally + 0x94u);
                bool downed = fe5e_downed_is_downed(ally);
                bool on_map = ((fl & (0xC0u | 0x20u | 0x04u)) == 0u) && (rd8(ctx, ally + 0x8Fu) > 0u || downed);
                if (on_map && (g_throw_ui.info.kind == FE5E_THROW_POTION || !downed)) {
                    float ux = (float)(int8_t)rd8(ctx, ally + 0x90u) + 0.5f;
                    float uz = (float)(int8_t)rd8(ctx, ally + 0x91u) + 0.5f;
                    fe5e_free_move_get_unit_world_pos(ctx, ally, &ux, &uz);
                    float dx = ux - tx, dz = uz - tz;
                    if (dx * dx + dz * dz <= r2) {
                        cnt++;
                        if (downed) dwn++;
                    }
                }
                ally = rd32(ctx, ally + 0x0Cu);
            }
        }
    }
    if (out_cnt) *out_cnt = cnt;
    if (out_downed) *out_downed = dwn;
}

void fe5e_throw_ui_begin_aim(
    Context *ctx, uint32_t actor_u, int inv_slot, const Fe5eThrowItemInfo *info, float range_u
) {
    if (!ctx || !info || actor_u < 0x00100000u) return;
    memset(&g_throw_ui, 0, sizeof(g_throw_ui));
    g_throw_ui.phase    = FE5E_THROW_UI_AIM;
    g_throw_ui.actor_u  = actor_u;
    g_throw_ui.inv_slot = inv_slot;
    g_throw_ui.info     = *info;
    g_throw_ui.range_u  = (range_u >= FE5E_THROW_MIN_RANGE) ? range_u : FE5E_THROW_MIN_RANGE;

    float ax = (float)(int8_t)rd8(ctx, actor_u + 0x90u) + 0.5f;
    float az = (float)(int8_t)rd8(ctx, actor_u + 0x91u) + 0.5f;
    fe5e_free_move_get_unit_world_pos(ctx, actor_u, &ax, &az);
    g_throw_ui.orig_x = ax;
    g_throw_ui.orig_z = az;

    /* Smart initial aim: prioritize Downed ally -> injured ally -> nearest ally in throw range */
    float best_x = ax, best_z = az;
    int   best_pri = -1;
    float best_d2  = 1e9f;
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    float r2_lim = g_throw_ui.range_u * g_throw_ui.range_u;
    if (pool_base >= 0x00100000u) {
        static const uint32_t facs[2] = { 0u, 2u };
        for (int fi = 0; fi < 2; ++fi) {
            uint32_t ally = rd32(ctx, pool_base + facs[fi] * 0x0Cu);
            int guard = 0;
            while (ally >= 0x00100000u && guard++ < 128) {
                uint32_t fl = rd32(ctx, ally + 0x94u);
                bool downed = fe5e_downed_is_downed(ally);
                bool on_map = ((fl & (0xC0u | 0x20u | 0x04u)) == 0u) && (rd8(ctx, ally + 0x8Fu) > 0u || downed);
                if (on_map && (info->kind == FE5E_THROW_POTION || !downed)) {
                    float ux = (float)(int8_t)rd8(ctx, ally + 0x90u) + 0.5f;
                    float uz = (float)(int8_t)rd8(ctx, ally + 0x91u) + 0.5f;
                    fe5e_free_move_get_unit_world_pos(ctx, ally, &ux, &uz);
                    float dx = ux - ax, dz = uz - az;
                    float d2 = dx * dx + dz * dz;
                    if (d2 <= r2_lim) {
                        int pri = (ally == actor_u) ? 0 : 1;
                        if (info->kind == FE5E_THROW_POTION && downed) {
                            pri = 3;
                        } else if (info->kind == FE5E_THROW_POTION && ally != actor_u) {
                            pri = 2;
                        }
                        if (pri > best_pri || (pri == best_pri && d2 < best_d2)) {
                            best_pri = pri;
                            best_d2  = d2;
                            best_x   = ux;
                            best_z   = uz;
                        }
                    }
                }
                ally = rd32(ctx, ally + 0x0Cu);
            }
        }
    }

    float min_x, min_z, max_x, max_z;
    get_map_playable_bounds(ctx, &min_x, &min_z, &max_x, &max_z);
    g_throw_ui.aim_x = clampf_fm(best_x, min_x, max_x);
    g_throw_ui.aim_z = clampf_fm(best_z, min_z, max_z);

    int64_t now = fm_now_ms();
    g_throw_ui.last_tick_ms        = now;
    g_throw_ui.ignore_btn_until_ms = now + 180LL;
    g_throw_ui.phase_start_ms      = now;
    throw_ui_count_splash_allies(ctx, g_throw_ui.aim_x, g_throw_ui.aim_z,
                                 &g_throw_ui.in_splash_count, &g_throw_ui.in_splash_downed);
}

int fe5e_throw_ui_tick_idle(Context *ctx, uint32_t human_ptr) {
    (void)human_ptr;
    if (g_throw_ui.phase == FE5E_THROW_UI_NONE) return 0;

    int64_t now = fm_now_ms();
    if (g_throw_ui.phase == FE5E_THROW_UI_SPLASH) {
        if (now - g_throw_ui.phase_start_ms >= 380LL) {
            g_throw_ui.phase = FE5E_THROW_UI_NONE;
        }
        return 0; /* Non-blocking afterglow */
    }

    if (g_throw_ui.phase == FE5E_THROW_UI_FLIGHT) {
        float t = (float)(now - g_throw_ui.phase_start_ms) / 280.0f;
        if (t >= 1.0f) {
            fe5e_actions_on_throw_impact(
                ctx,
                g_throw_ui.actor_u,
                g_throw_ui.inv_slot,
                &g_throw_ui.info,
                g_throw_ui.aim_x,
                g_throw_ui.aim_z
            );
            g_throw_ui.phase          = FE5E_THROW_UI_SPLASH;
            g_throw_ui.phase_start_ms = now;
            return 0;
        }
        return 1;
    }

    /* FE5E_THROW_UI_AIM: smooth camera-relative analog/D-pad steering clamped to throw range */
    float dt = (g_throw_ui.last_tick_ms > 0)
             ? (float)(now - g_throw_ui.last_tick_ms) * 0.001f
             : (1.0f / 60.0f);
    if (dt < 0.001f) dt = 0.001f;
    if (dt > 0.050f) dt = 0.050f;
    g_throw_ui.last_tick_ms = now;

    uint32_t pad = rd32(ctx, FE_INPUT_PAD_PTR_ADDR);
    float lx = 0.0f, ly = 0.0f;
    uint32_t just_pressed = 0u;
    if (pad >= 0x00100000u) {
        lx = rdf32(ctx, pad + 0x00u);
        ly = rdf32(ctx, pad + 0x04u);
        uint32_t held = rd32(ctx, pad + 0x08u);
        just_pressed  = rd32(ctx, pad + 0x10u);
        if (fabsf(lx) < 0.08f && fabsf(ly) < 0.08f && (held & 0xF0u) != 0u) {
            if (held & 0x10u) lx += 1.0f;
            if (held & 0x20u) lx -= 1.0f;
            if (held & 0x40u) ly += 1.0f;
            if (held & 0x80u) ly -= 1.0f;
        }
    }

    float rlx = 0.0f, rly = 0.0f;
    fe5e_cam_rotate_stick(lx, ly, fe5e_camera_get_yaw_deg(), &rlx, &rly);
    float spd = 6.2f;
    float nx = g_throw_ui.aim_x + rlx * spd * dt;
    float nz = g_throw_ui.aim_z - rly * spd * dt;

    /* Clamp within thrower's circular range & playable map bounds */
    float dx = nx - g_throw_ui.orig_x;
    float dz = nz - g_throw_ui.orig_z;
    float dist = sqrtf(dx * dx + dz * dz);
    if (dist > g_throw_ui.range_u && dist > 1e-4f) {
        float sc = g_throw_ui.range_u / dist;
        nx = g_throw_ui.orig_x + dx * sc;
        nz = g_throw_ui.orig_z + dz * sc;
    }
    float min_x, min_z, max_x, max_z;
    get_map_playable_bounds(ctx, &min_x, &min_z, &max_x, &max_z);
    g_throw_ui.aim_x = clampf_fm(nx, min_x, max_x);
    g_throw_ui.aim_z = clampf_fm(nz, min_z, max_z);

    /* Keep camera & MapCursor synced to the Throw landing reticle */
    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (mi >= 0x00100000u) {
        uint32_t cam = rd32(ctx, mi + 0x14u);
        if (cam >= 0x00100000u) {
            fm_call_guest_vfp(
                ctx, 0x002CC4A8u, NULL, cam, 0u, 0u, 0u,
                g_throw_ui.aim_x, g_throw_ui.aim_z, NULL, NULL, NULL
            );
        }
        uint32_t cursor = rd32(ctx, mi + 0x18u);
        if (cursor >= 0x00100000u && fm_writable(ctx, cursor, 0x40u)) {
            wrf32(ctx, cursor + 0x04u, g_throw_ui.aim_x);
            wrf32(ctx, cursor + 0x08u, g_throw_ui.aim_z);
            wrf32(ctx, cursor + 0x0Cu, g_throw_ui.aim_x);
            wrf32(ctx, cursor + 0x10u, g_throw_ui.aim_z);
            wrf32(ctx, cursor + 0x14u, g_throw_ui.aim_x);
            wrf32(ctx, cursor + 0x18u, g_throw_ui.aim_z);
        }
    }

    throw_ui_count_splash_allies(ctx, g_throw_ui.aim_x, g_throw_ui.aim_z,
                                 &g_throw_ui.in_splash_count, &g_throw_ui.in_splash_downed);

    if (now >= g_throw_ui.ignore_btn_until_ms) {
        if ((just_pressed & 0x02u) != 0u) { /* B -> Cancel back to Action -> Throw */
            if (pad >= 0x00100000u && fm_writable(ctx, pad + 0x10u, 4u)) {
                wr32(ctx, pad + 0x10u, just_pressed & ~0x02u);
            }
            g_throw_ui.phase = FE5E_THROW_UI_NONE;
            return 2;
        }
        if ((just_pressed & 0x01u) != 0u) { /* A -> Launch parabolic bottle flight! */
            if (pad >= 0x00100000u && fm_writable(ctx, pad + 0x10u, 4u)) {
                wr32(ctx, pad + 0x10u, just_pressed & ~0x01u);
            }
            g_throw_ui.phase          = FE5E_THROW_UI_FLIGHT;
            g_throw_ui.phase_start_ms = now;
            return 1;
        }
    }
    return 1;
}

bool fe5e_throw_ui_get_hud_banner(char *out_l1, size_t n1, char *out_l2, size_t n2, uint32_t *out_rgba) {
    if (g_throw_ui.phase != FE5E_THROW_UI_AIM) return false;
    const Fe5eThrowItemInfo *ti = &g_throw_ui.info;
    if (ti->kind == FE5E_THROW_POTION) {
        if (g_throw_ui.in_splash_downed > 0) {
            snprintf(out_l1, n1, "THROW %s x%u -> %ud%u+%d Heal (%d ally, %d REVIVE!)",
                     ti->short_name, (unsigned)ti->uses,
                     (unsigned)ti->dice_count, (unsigned)ti->dice_sides, (int)ti->flat_bonus,
                     g_throw_ui.in_splash_count, g_throw_ui.in_splash_downed);
        } else {
            snprintf(out_l1, n1, "THROW %s x%u -> %ud%u+%d Splash (%d in area)",
                     ti->short_name, (unsigned)ti->uses,
                     (unsigned)ti->dice_count, (unsigned)ti->dice_sides, (int)ti->flat_bonus,
                     g_throw_ui.in_splash_count);
        }
        if (out_rgba) *out_rgba = rgba_u32(0x58, 0xFF, 0xA8, 0xFF);
    } else {
        snprintf(out_l1, n1, "THROW %s -> +%d %s Splash (%d in area)",
                 ti->short_name, (int)ti->tonic_bonus, ti->stat_abbr, g_throw_ui.in_splash_count);
        if (out_rgba) *out_rgba = rgba_u32(0xFF, 0xDC, 0x62, 0xFF);
    }
    snprintf(out_l2, n2, "[Stick] Aim   [A] Throw   [B] Cancel");
    return true;
}

static void draw_3d_throw_parabola(
    Context *ctx,
    float x0, float y0, float z0,
    float x1, float y1, float z1,
    float apex_h,
    float t_start, float t_end,
    float half_w,
    uint32_t col
) {
    const int steps = 20;
    float dx = x1 - x0, dz = z1 - z0;
    float len = sqrtf(dx * dx + dz * dz);
    float px = (len > 1e-4f) ? (-dz / len) * half_w : half_w;
    float pz = (len > 1e-4f) ? ( dx / len) * half_w : 0.0f;

    for (int i = 0; i < steps; ++i) {
        float u0 = t_start + (t_end - t_start) * ((float)i / (float)steps);
        float u1 = t_start + (t_end - t_start) * ((float)(i + 1) / (float)steps);
        float ax0 = x0 + dx * u0, az0 = z0 + dz * u0;
        float ay0 = y0 + (y1 - y0) * u0 + 4.0f * apex_h * u0 * (1.0f - u0);
        float ax1 = x0 + dx * u1, az1 = z0 + dz * u1;
        float ay1 = y0 + (y1 - y0) * u1 + 4.0f * apex_h * u1 * (1.0f - u1);

        /* Crossed horizontal + vertical ribbon strips so arc stays crisp at every 360° camera angle */
        emit_3d_quad_fm(ctx,
            ax0 - px, ay0, az0 - pz,  ax0 + px, ay0, az0 + pz,
            ax1 - px, ay1, az1 - pz,  ax1 + px, ay1, az1 + pz,
            col, col, col, col);
        emit_3d_quad_fm(ctx,
            ax0, ay0 - half_w, az0,   ax0, ay0 + half_w, az0,
            ax1, ay1 - half_w, az1,   ax1, ay1 + half_w, az1,
            col, col, col, col);
    }
}

static void draw_3d_throw_overlay(Context *ctx) {
    if (g_throw_ui.phase == FE5E_THROW_UI_NONE) return;
    int64_t now = fm_now_ms();
    bool is_pot = (g_throw_ui.info.kind == FE5E_THROW_POTION);
    float pulse = 0.5f + 0.5f * sinf((float)(now % 60000LL) * 0.009f);

    float ox = g_throw_ui.orig_x, oz = g_throw_ui.orig_z;
    float tx = g_throw_ui.aim_x,  tz = g_throw_ui.aim_z;
    float oy = sample_overlay_ground_height(ctx, ox, oz) + 0.72f;
    float ty = sample_overlay_ground_height(ctx, tx, tz) + 0.08f;
    float dist = sqrtf((tx - ox) * (tx - ox) + (tz - oz) * (tz - oz));
    float apex = 1.25f + 0.16f * dist;

    if (g_throw_ui.phase == FE5E_THROW_UI_AIM) {
        /* 1. Outer throw range ring around thrower */
        uint32_t rng_ring = is_pot ? rgba_u32(0x48, 0xE8, 0xA8, 0x88) : rgba_u32(0xFF, 0xCA, 0x48, 0x88);
        uint32_t rng_fill = is_pot ? rgba_u32(0x30, 0xD8, 0x90, 0x0C) : rgba_u32(0xFF, 0xBE, 0x38, 0x0C);
        draw_3d_ground_ring(ctx, ox, oz, g_throw_ui.range_u - 0.055f, g_throw_ui.range_u + 0.025f, 0.044f, 44, rng_ring, rng_fill);

        /* 2. Splash impact circle + center pip */
        uint8_t sa = (uint8_t)(0xBC + (int)(pulse * 0x34));
        uint32_t spl_ring = is_pot ? rgba_u32(0x48, 0xFF, 0x98, sa) : rgba_u32(0xFF, 0xD8, 0x4C, sa);
        uint32_t spl_fill = is_pot ? rgba_u32(0x30, 0xF0, 0x80, 0x30) : rgba_u32(0xFF, 0xC8, 0x38, 0x2E);
        draw_3d_ground_ring(ctx, tx, tz, FE5E_THROW_SPLASH_RADIUS - 0.065f, FE5E_THROW_SPLASH_RADIUS + 0.025f, 0.062f, 36, spl_ring, spl_fill);
        draw_3d_ground_ring(ctx, tx, tz, 0.06f, 0.14f, 0.072f, 16, spl_ring, spl_ring);

        /* 3. Curved 3D parabolic arc from thrower to landing point */
        uint32_t arc_col = is_pot ? rgba_u32(0x70, 0xFF, 0xBC, 0xCC) : rgba_u32(0xFF, 0xE2, 0x70, 0xCC);
        draw_3d_throw_parabola(ctx, ox, oy, oz, tx, ty, tz, apex, 0.0f, 1.0f, 0.042f, arc_col);

        /* 4. Pulsing highlight rings under every ally currently inside the splash circle */
        uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
        if (pool_base >= 0x00100000u) {
            const float r  = FE5E_THROW_SPLASH_RADIUS + 0.15f;
            const float r2 = r * r;
            static const uint32_t facs[2] = { 0u, 2u };
            for (int fi = 0; fi < 2; ++fi) {
                uint32_t ally = rd32(ctx, pool_base + facs[fi] * 0x0Cu);
                int guard = 0;
                while (ally >= 0x00100000u && guard++ < 128) {
                    uint32_t fl = rd32(ctx, ally + 0x94u);
                    bool downed = fe5e_downed_is_downed(ally);
                    bool on_map = ((fl & (0xC0u | 0x20u | 0x04u)) == 0u) && (rd8(ctx, ally + 0x8Fu) > 0u || downed);
                    if (on_map && (is_pot || !downed)) {
                        float ux = (float)(int8_t)rd8(ctx, ally + 0x90u) + 0.5f;
                        float uz = (float)(int8_t)rd8(ctx, ally + 0x91u) + 0.5f;
                        fe5e_free_move_get_unit_world_pos(ctx, ally, &ux, &uz);
                        float ddx = ux - tx, ddz = uz - tz;
                        if (ddx * ddx + ddz * ddz <= r2) {
                            uint32_t hr = downed ? rgba_u32(0x60, 0xFF, 0xFF, 0xF0) : spl_ring;
                            uint32_t hf = downed ? rgba_u32(0x40, 0xFF, 0xD8, 0x44) : spl_fill;
                            draw_3d_ground_ring(ctx, ux, uz, 0.36f + 0.02f * pulse, 0.45f + 0.02f * pulse, 0.075f, 24, hr, hf);
                        }
                    }
                    ally = rd32(ctx, ally + 0x0Cu);
                }
            }
        }
    } else if (g_throw_ui.phase == FE5E_THROW_UI_FLIGHT) {
        float t = (float)(now - g_throw_ui.phase_start_ms) / 280.0f;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        float t0 = (t > 0.28f) ? (t - 0.28f) : 0.0f;

        uint32_t trail_col = is_pot ? rgba_u32(0x68, 0xFF, 0xB8, 0xC8) : rgba_u32(0xFF, 0xE0, 0x68, 0xC8);
        draw_3d_throw_parabola(ctx, ox, oy, oz, tx, ty, tz, apex, t0, t, 0.048f, trail_col);

        /* Glowing 3D bottle orb at current parabola position */
        float bx = ox + (tx - ox) * t;
        float bz = oz + (tz - oz) * t;
        float by = oy + (ty - oy) * t + 4.0f * apex * t * (1.0f - t);
        float s  = 0.16f;
        uint32_t orb_c = is_pot ? rgba_u32(0x88, 0xFF, 0xCC, 0xFF) : rgba_u32(0xFF, 0xEE, 0x88, 0xFF);
        emit_3d_quad_fm(ctx, bx - s, by, bz,  bx, by + s, bz,  bx, by - s, bz,  bx + s, by, bz, orb_c, orb_c, orb_c, orb_c);
        emit_3d_quad_fm(ctx, bx, by, bz - s,  bx, by + s, bz,  bx, by - s, bz,  bx, by, bz + s, orb_c, orb_c, orb_c, orb_c);

        uint32_t spl_ring = is_pot ? rgba_u32(0x48, 0xFF, 0x98, 0x70) : rgba_u32(0xFF, 0xD8, 0x4C, 0x70);
        draw_3d_ground_ring(ctx, tx, tz, FE5E_THROW_SPLASH_RADIUS - 0.05f, FE5E_THROW_SPLASH_RADIUS + 0.02f, 0.060f, 32, spl_ring, 0u);
    } else if (g_throw_ui.phase == FE5E_THROW_UI_SPLASH) {
        float u = (float)(now - g_throw_ui.phase_start_ms) / 380.0f;
        if (u >= 1.0f) {
            g_throw_ui.phase = FE5E_THROW_UI_NONE;
            return;
        }
        float inv = 1.0f - u;
        float r_cur = 0.25f + (FE5E_THROW_SPLASH_RADIUS + 0.30f) * (1.0f - inv * inv);
        uint8_t ra = (uint8_t)(235.0f * inv);
        uint8_t fa = (uint8_t)(72.0f * inv * inv);
        uint32_t ring_c = is_pot ? rgba_u32(0x64, 0xFF, 0xB8, ra) : rgba_u32(0xFF, 0xE2, 0x6C, ra);
        uint32_t fill_c = is_pot ? rgba_u32(0x40, 0xFF, 0x98, fa) : rgba_u32(0xFF, 0xCC, 0x44, fa);
        draw_3d_ground_ring(ctx, tx, tz, (r_cur > 0.14f) ? (r_cur - 0.14f) : 0.02f, r_cur, 0.068f, 36, ring_c, fill_c);
    }
}

void fe5e_free_move_post_map_render(Context *ctx) {
    /* Restore Quick-Info Card cursor/grid swap FIRST before reading cursor or rendering 3D overlays! */
    fm_cursor_grid_swap_end(ctx, &g_render_restore.quick_info_swap);

    bool global_on  = g_render_restore.global_danger_on;
    bool marked_on  = g_render_restore.marked_danger_on;
    uint32_t hov_u  = g_render_restore.hovered_unit;

    if (g_render_restore.active) {
        if (g_render_restore.addr_danger_global != 0u) {
            wr32(ctx, g_render_restore.addr_danger_global, g_render_restore.orig_danger_global);
        }
        if (g_render_restore.addr_marked_0 != 0u) {
            wr32(ctx, g_render_restore.addr_marked_0, g_render_restore.orig_marked_0);
        }
        if (g_render_restore.addr_marked_1 != 0u) {
            wr32(ctx, g_render_restore.addr_marked_1, g_render_restore.orig_marked_1);
        }
        if (g_render_restore.addr_hover_range != 0u) {
            wr32(ctx, g_render_restore.addr_hover_range, g_render_restore.orig_hover_range);
        }
    }
    memset(&g_render_restore, 0, sizeof(g_render_restore));

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || (!cfg->enable_free_movement && g_throw_ui.phase == FE5E_THROW_UI_NONE)) return;

    uint32_t mi        = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    uint32_t g2d       = rd32(ctx, FE_TOP2D_TARGET_GLOBAL);
    uint32_t white_tex = (g2d >= 0x00100000u) ? rd32(ctx, g2d + 0x1Cu) : 0u;
    if (mi < 0x00100000u || pool_base < 0x00100000u || white_tex < 0x00100000u) return;

    if (!cfg->enable_free_movement && g_throw_ui.phase != FE5E_THROW_UI_NONE) {
        fm_call_guest(ctx, 0x002F50E4u, f_002F50E4, 0u, 0u, 0u, 0u);
        fm_call_guest(ctx, 0x002F501Cu, f_002F501C, 0u, 0u, 0u, 0u);
        fm_call_guest(ctx, 0x002F4FF0u, f_002F4FF0, 0u, 0u, 0u, 0u);
        fm_call_guest(ctx, 0x002F4FB0u, f_002F4FB0, 0u, 0u, 0u, 0u);
        fm_call_guest(ctx, 0x002F4FC8u, f_002F4FC8, 0u, 0u, 0u, 0u);
        fm_call_guest(ctx, 0x002F4F84u, f_002F4F84, 1u, 0u, 0u, 0u);
        fm_call_guest(ctx, 0x002F4F9Cu, f_002F4F9C, white_tex, 0u, 0u, 0u);
        fm_call_guest(ctx, 0x002F4F4Cu, f_002F4F4C, 0u, 0u, 0u, 0u);
        draw_3d_throw_overlay(ctx);
        fm_call_guest(ctx, 0x002F4E70u, f_002F4E70, 0u, 0u, 0u, 0u);
        return;
    }

    /* Active phase & MapMind busy flags */
    uint32_t ms         = rd32(ctx, FE_MAP_STATUS_PTR_ADDR);
    uint8_t  active_fac = (ms >= 0x00100000u) ? rd8(ctx, ms + 0x08u) : 0u;
    bool     mind_busy  = (ms >= 0x00100000u) && ((rd32(ctx, ms + 0x04u) & 2u) != 0u);
    uint32_t mind       = rd32(ctx, mi + 0x0Cu);

    /* Check whether Awakening is actively selecting a Player Attack / Pair-Up / Trade / Staff target */
    uint32_t cursor     = rd32(ctx, mi + 0x18u);
    uint32_t cflags     = (cursor >= 0x00100000u) ? rd32(ctx, cursor + 0x38u) : 0u;
    uint32_t map_target = rd32(ctx, mi + 0x1Cu);
    int32_t  mt_count   = 0;
    int32_t  mt_sel     = -1;
    uint8_t  mt_mode    = 0u;
    bool draw_target_rings = false;
    if (fm_is_free_cursor_active(ctx) && active_fac == 0u && !g_ghost.active &&
        !fm_is_in_idle_browse(ctx) && !mind_busy && (cflags & 0x03u) != 0u &&
        map_target >= 0x00100000u) {
        mt_count = (int32_t)rd32(ctx, map_target + 0x608u);
        mt_sel   = (int32_t)rd32(ctx, map_target + 0x618u);
        mt_mode  = rd8(ctx, map_target + 0x06u);
        if (mt_count > 0 && mt_count <= 64 && mt_sel >= 0 && mt_sel < mt_count && mt_mode != 0u) {
            draw_target_rings = true;
        }
    }

    /* Expire Free-Placement Separate state ONLY if f_001FF178 actually stopped ticking
     * (never clear on transient !draw_target_rings / mt_sel frames, which would re-init
     * the drop reticle back to the default upper-right angle every single frame!). */
    if (g_sep.active) {
        uint32_t cur_f = rd32(ctx, FE_FRAME_COUNTER_ADDR);
        if ((cur_f - g_sep.last_frame) > 3u) {
            g_sep.active = false;
        }
    }

    /* Check whether we should draw our 3D Free Circular Cursor:
     * NEVER draw during Enemy/Ally AI Phase (active_fac != 0) or while MapSeqTargetSelect
     * is already drawing pulsing unit target reticles or the Separate placement ring! */
    bool draw_circle_cursor = false;
    float cur_x = 0.0f, cur_z = 0.0f;
    if (fm_is_free_cursor_active(ctx) && active_fac == 0u && !g_ghost.active &&
        !draw_target_rings && !g_sep.active && cursor >= 0x00100000u && (cflags & 0x03u) != 0u) {
        draw_circle_cursor = true;
        cur_x = rdf32(ctx, cursor + 0x04u);
        cur_z = rdf32(ctx, cursor + 0x08u);
    }

    /* Stationary Ready-to-Attack / Heal Player Unit (Command Menu open OR Attack/Staff Target Select):
     * Show the unit's exact Euclidean Attack & Healing Range Rings centered right where they stand! */
    uint32_t standing_atk_u = 0u;
    bool stand_has_atk = false, stand_has_staff = false;
    int  stand_staff_fe = 0;
    float stand_wx = 0.0f, stand_wz = 0.0f, stand_min_r = 0.0f, stand_max_r = 0.0f, stand_staff_r = 0.0f;
    bool is_staff_target = draw_target_rings && (mt_mode == 0x04u || mt_mode == 0x1Bu || mt_mode == 0x1Cu);
    if (fm_is_free_cursor_active(ctx) && active_fac == 0u && !g_ghost.active &&
        !fm_is_in_idle_browse(ctx) && !mind_busy && !g_walk.animating &&
        mind >= 0x00100000u && (!draw_target_rings || mt_mode == 0x03u || is_staff_target)) {
        uint32_t mu = fm_call_guest(ctx, 0x002EBEC8u, f_002EBEC8, mind, 0u, 0u, 0u);
        bool in_unit_cmd_or_tgt = (g_walk.armed && g_walk.unit_ptr == mu) ||
                                  (draw_target_rings && (mt_mode == 0x03u || is_staff_target));
        if (in_unit_cmd_or_tgt && mu >= 0x00100000u && get_unit_faction(ctx, mu) == 0u) {
            uint32_t ufl = rd32(ctx, mu + 0x94u);
            uint8_t  uhp = rd8(ctx, mu + 0x8Fu);
            if (uhp > 0u && (ufl & (0xC0u | 0x20u | 0x04u | 0x01u)) == 0u) {
                bool can_act = true, can_bns = true;
                fm_player_action_flags(ctx, mu, &can_act, &can_bns);
                if (!is_staff_target && can_act &&
                    fm_unit_attack_range_euclid(ctx, mu, &stand_min_r, &stand_max_r) &&
                    stand_max_r > 0.25f) {
                    stand_has_atk = true;
                }
                if ((!draw_target_rings || is_staff_target) &&
                    fm_unit_staff_range_euclid(ctx, mu, can_act, can_bns, &stand_staff_r, &stand_staff_fe) &&
                    stand_staff_r > 0.25f) {
                    stand_has_staff = true;
                }
                if (stand_has_atk || stand_has_staff) {
                    standing_atk_u = mu;
                    if (g_walk.armed && g_walk.unit_ptr == mu) {
                        stand_wx = g_walk.trail.ghost_x;
                        stand_wz = g_walk.trail.ghost_z;
                    } else {
                        fm_get_live_unit_pos(ctx, mu, &stand_wx, &stand_wz);
                    }
                }
            }
        }
    }

    /* Active AI Targeting Reticle (Enemy / Ally AI attacking or casting a staff):
     * Pin the pulsing target reticle DIRECTLY under the targeted character's live continuous feet! */
    uint32_t ai_target_u = 0u;
    bool ai_target_is_attack = true;
    float ai_twx = 0.0f, ai_twz = 0.0f;
    if (fm_is_free_cursor_active(ctx) && active_fac != 0u && mind >= 0x00100000u) {
        uint8_t mid = rd8(ctx, mind + 0x07u);
        if (mid == 0x03u || mid == 0x04u || mid == 0x1Bu || mid == 0x1Cu) {
            uint32_t mu = fm_call_guest(ctx, 0x002EBEC8u, f_002EBEC8, mind, 0u, 0u, 0u);
            uint32_t tu = fm_call_guest(ctx, 0x002EB2E8u, f_002EB2E8, mind, 0u, 0u, 0u);
            if (tu >= 0x00100000u && tu != mu) {
                uint32_t tfl = rd32(ctx, tu + 0x94u);
                uint8_t  thp = rd8(ctx, tu + 0x8Fu);
                if (thp > 0u && (tfl & (0xC0u | 0x20u)) == 0u) {
                    ai_target_u = tu;
                    ai_target_is_attack = (mid == 0x03u);
                    fm_get_live_unit_pos(ctx, tu, &ai_twx, &ai_twz);
                }
            }
        }
    }

    uint32_t hov_enemy = (hov_u >= 0x00100000u && get_unit_faction(ctx, hov_u) == 1u) ? hov_u : 0u;
    uint32_t hov_ally  = (hov_u >= 0x00100000u && get_unit_faction(ctx, hov_u) != 1u) ? hov_u : 0u;

    /* Collect all live enemy specs (checking individually marked 0x8000 too!) */
    FmDangerEnemySpec all_enemies[64];
    int n_all = 0;
    bool any_marked = false;

    uint32_t u = rd32(ctx, pool_base + 1u * 0x0Cu);
    int guard = 0;
    while (u >= 0x00100000u && guard++ < 64 && n_all < 64) {
        uint32_t fl = rd32(ctx, u + 0x94u);
        uint8_t  hp = rd8(ctx, u + 0x8Fu);
        if (hp > 0u && (fl & (0xC0u | 0x20u | 0x04u)) == 0u) {
            float min_r = 0.0f, max_r = 0.0f;
            if (!fm_unit_attack_range_euclid(ctx, u, &min_r, &max_r) || max_r <= 0.25f) {
                u = rd32(ctx, u + 0x0Cu);
                continue;
            }
            int mov = fm_is_unit_immobile_boss(ctx, u)
                    ? 0
                    : (int)fm_call_guest(ctx, 0x002CD408u, f_002CD408, u, 3u, 0u, 0u);
            if (mov < 0) mov = 0;

            int8_t tx = (int8_t)rd8(ctx, u + 0x90u);
            int8_t tz = (int8_t)rd8(ctx, u + 0x91u);
            float wx = 0.0f, wz = 0.0f;
            fe5e_fpos_sync_or_get(&g_fpos, u, tx, tz, &wx, &wz);

            bool is_marked  = ((fl & 0x00008000u) != 0u);
            bool is_hovered = (u == hov_enemy);
            if (is_marked) any_marked = true;

            all_enemies[n_all].unit_ptr   = u;
            all_enemies[n_all].wx         = wx;
            all_enemies[n_all].wz         = wz;
            all_enemies[n_all].mov        = (float)mov;
            all_enemies[n_all].min_reach  = min_r;
            all_enemies[n_all].max_reach  = max_r;
            all_enemies[n_all].is_marked  = is_marked;
            all_enemies[n_all].is_hovered = is_hovered;
            n_all++;
        }
        u = rd32(ctx, u + 0x0Cu);
    }

    bool in_prep = fm_is_in_battle_prep(ctx);
    FmPrepSlot prep_slots[48];
    int n_prep_slots = in_prep ? fm_collect_prep_slots(ctx, prep_slots, 48) : 0;
    if (!in_prep) {
        g_prep_pick_unit  = 0u;
        g_prep_drop_valid = false;
    } else if (g_prep_pick_unit != 0u && draw_circle_cursor) {
        uint32_t hov_p = (hov_u >= 0x00100000u && get_unit_faction(ctx, hov_u) == 0u) ? hov_u : 0u;
        g_prep_drop_valid = (hov_p != 0u && !fm_prep_is_unit_locked(ctx, hov_p)) ||
                            fm_prep_can_place_at(ctx, g_prep_pick_unit, cur_x, cur_z, prep_slots, n_prep_slots);
    }

    bool draw_throw  = (g_throw_ui.phase != FE5E_THROW_UI_NONE);
    if (g_throw_ui.phase == FE5E_THROW_UI_AIM || g_throw_ui.phase == FE5E_THROW_UI_FLIGHT) {
        draw_circle_cursor = false;
        hov_ally = 0u;
    }
    bool draw_danger = (n_all > 0) && (global_on || marked_on || any_marked || hov_enemy != 0u);
    if (!draw_danger && !draw_circle_cursor && !draw_target_rings && !g_sep.active &&
        hov_ally == 0u && standing_atk_u == 0u && ai_target_u == 0u && n_prep_slots == 0 &&
        !draw_throw) {
        return;
    }

    fm_call_guest(ctx, 0x002F50E4u, f_002F50E4, 0u, 0u, 0u, 0u); /* PushState */
    fm_call_guest(ctx, 0x002F501Cu, f_002F501C, 0u, 0u, 0u, 0u); /* BeginNewBatch */
    fm_call_guest(ctx, 0x002F4FF0u, f_002F4FF0, 0u, 0u, 0u, 0u); /* SetPass(0 = TOP_3D_WORLD) */
    fm_call_guest(ctx, 0x002F4FB0u, f_002F4FB0, 0u, 0u, 0u, 0u); /* SetLayer(0 = Ground 3D) */
    fm_call_guest(ctx, 0x002F4FC8u, f_002F4FC8, 0u, 0u, 0u, 0u); /* SetDepthTest(0 = OFF) */
    fm_call_guest(ctx, 0x002F4F84u, f_002F4F84, 1u, 0u, 0u, 0u); /* SetBlend(1 = ALPHA) */
    fm_call_guest(ctx, 0x002F4F9Cu, f_002F4F9C, white_tex, 0u, 0u, 0u);
    fm_call_guest(ctx, 0x002F4F4Cu, f_002F4F4C, 0u, 0u, 0u, 0u); /* CommitBatch */

    /* 0. Battle Prep Gridless Deployment Zone (ONE smooth glowing cyan-blue area covering old prep tiles!) */
    if (n_prep_slots > 0) {
        int64_t now_ms = fm_now_ms();
        float p_pulse = 0.5f + 0.5f * sinf((float)(now_ms % 60000LL) * 0.007f);
        draw_prep_deployment_zone(ctx, prep_slots, n_prep_slots, g_prep_pick_unit != 0u, p_pulse);

        if (g_prep_pick_unit != 0u) {
            /* Highlight picked-up unit's anchor spot */
            float pwx = 0.0f, pwz = 0.0f;
            fm_get_live_unit_pos(ctx, g_prep_pick_unit, &pwx, &pwz);
            draw_3d_ground_ring(
                ctx, pwx, pwz,
                0.36f + 0.016f * p_pulse, 0.44f + 0.016f * p_pulse,
                0.068f, 24,
                rgba_u32(0x64, 0xF0, 0xFF, 0xE8),
                rgba_u32(0x30, 0xC8, 0xFF, 0x30)
            );
            /* Preview carried unit's Movement + Attack/Heal reach live from cursor! */
            if (draw_circle_cursor && g_prep_drop_valid) {
                float mr = (float)(int)fm_call_guest(ctx, 0x002CD408u, f_002CD408, g_prep_pick_unit, 3u, 0u, 0u);
                if (mr > 0.25f) {
                    draw_3d_ground_ring(
                        ctx, cur_x, cur_z, mr - 0.05f, mr + 0.02f, 0.044f, 44,
                        rgba_u32(0x52, 0xC8, 0xFF, 0x86), rgba_u32(0x28, 0x98, 0xF0, 0x12)
                    );
                }
                float amin = 0.0f, amax = 0.0f, smax = 0.0f;
                if (fm_unit_attack_range_euclid(ctx, g_prep_pick_unit, &amin, &amax) && amax > 0.25f) {
                    float R = mr + amax;
                    draw_3d_ground_ring(
                        ctx, cur_x, cur_z, R - 0.055f, R + 0.02f, 0.042f, (R >= 6.0f) ? 52 : 44,
                        rgba_u32(0xFF, 0x4C, 0x5C, 0x88), rgba_u32(0x00, 0x00, 0x00, 0x00)
                    );
                }
                if (fm_unit_staff_range_euclid(ctx, g_prep_pick_unit, true, true, &smax, NULL) && smax > 0.25f) {
                    float R = mr + smax;
                    draw_3d_ground_ring(
                        ctx, cur_x, cur_z, R - 0.055f, R + 0.02f, 0.043f, (R >= 6.0f) ? 52 : 44,
                        rgba_u32(0x46, 0xF2, 0x8E, 0x8C), rgba_u32(0x00, 0x00, 0x00, 0x00)
                    );
                }
            }
        }
    }

    /* Collect all live map unit blockers for real-time obstacle-wrapping Danger Zones!
     * Player/Ally units (is_hostile=true) body-block enemy paths; friendly Enemies (is_hostile=false)
     * can be passed through but cannot be stood on. Crucially, while steering a unit's shadow
     * (g_ghost.active) or carrying a unit in Battle Prep (g_prep_pick_unit), substitute its LIVE
     * shadow/cursor coordinates so the danger field morphs & wraps around your shadow in real time! */
    Fe5eMoveObstacle dg_obs[128];
    int n_dg_obs = 0;
    float dg_min_x = 0.0f, dg_min_z = 0.0f, dg_max_x = 32.0f, dg_max_z = 32.0f;
    if (draw_danger) {
        get_map_playable_bounds(ctx, &dg_min_x, &dg_min_z, &dg_max_x, &dg_max_z);
        for (uint32_t fac = 0u; fac < 3u; ++fac) {
            uint32_t bu = rd32(ctx, pool_base + fac * 0x0Cu);
            int bguard = 0;
            while (bu >= 0x00100000u && bguard++ < 128 && n_dg_obs < 128) {
                uint32_t bfl = rd32(ctx, bu + 0x94u);
                uint8_t  bhp = rd8(ctx, bu + 0x8Fu);
                if (bhp > 0u && (bfl & (0xC0u | 0x20u | 0x04u)) == 0u) {
                    float bwx = 0.0f, bwz = 0.0f;
                    if (g_ghost.active && bu == g_ghost.unit_ptr) {
                        bwx = g_ghost.ghost_x;
                        bwz = g_ghost.ghost_z;
                    } else if (in_prep && g_prep_pick_unit == bu && draw_circle_cursor && g_prep_drop_valid) {
                        bwx = cur_x;
                        bwz = cur_z;
                    } else {
                        int8_t btx = (int8_t)rd8(ctx, bu + 0x90u);
                        int8_t btz = (int8_t)rd8(ctx, bu + 0x91u);
                        fe5e_fpos_sync_or_get(&g_fpos, bu, btx, btz, &bwx, &bwz);
                    }
                    dg_obs[n_dg_obs].unit_ptr   = bu;
                    dg_obs[n_dg_obs].wx         = bwx;
                    dg_obs[n_dg_obs].wz         = bwz;
                    dg_obs[n_dg_obs].is_hostile = (fac != 1u) && !fe5e_downed_is_downed(bu);
                    n_dg_obs++;
                }
                bu = rd32(ctx, bu + 0x0Cu);
            }
        }
    }

    /* 1. Global Danger Zone (X): ONE unified obstacle- & blocker-wrapping purple-magenta field! */
    if (draw_danger && global_on) {
        fm_danger_cache_update(
            ctx, &g_danger_global_cache, mi,
            dg_min_x, dg_min_z, dg_max_x, dg_max_z,
            all_enemies, n_all, false, dg_obs, n_dg_obs
        );
        draw_danger_field_sdf(
            ctx, &g_danger_global_cache.field, g_danger_global_cache.field.atk_sdf,
            rgba_u32(0xB8, 0x24, 0x7A, 0x28),
            rgba_u32(0xFF, 0x3E, 0x8A, 0xC8),
            0.032f, 0.042f, 0.068f, 0.025f
        );
    }

    /* 2. Individually Clicked/Marked (A -> 0x8000) or Hovered Enemy:
     *    Exact obstacle-wrapping amber movement contour + crimson attack danger field! */
    if (draw_danger && (any_marked || hov_enemy != 0u)) {
        fm_danger_cache_update(
            ctx, &g_danger_focus_cache, mi,
            dg_min_x, dg_min_z, dg_max_x, dg_max_z,
            all_enemies, n_all, true, dg_obs, n_dg_obs
        );
        /* Crisp inner amber contour showing where focused enemy(s) can physically walk */
        draw_danger_field_sdf(
            ctx, &g_danger_focus_cache.field, g_danger_focus_cache.field.move_sdf,
            0u,
            rgba_u32(0xFF, 0xAA, 0x48, 0xA8),
            0.036f, 0.046f, 0.048f, 0.018f
        );
        /* Bright crimson attack-reach fill & outer perimeter where focused enemy(s) can deal damage */
        draw_danger_field_sdf(
            ctx, &g_danger_focus_cache.field, g_danger_focus_cache.field.atk_sdf,
            rgba_u32(0xE8, 0x24, 0x44, 0x24),
            rgba_u32(0xFF, 0x36, 0x4E, 0xEA),
            0.038f, 0.050f, 0.072f, 0.026f
        );
    }

    /* 3. Hovered Ally / Player Unit in Idle Browse: Movement Ring + Outer Max Attack Reach Ring!
     *    Never draw movement/attack range rings when hovering a BG3 Downed unit! */
    if (hov_ally >= 0x00100000u && !fe5e_downed_is_downed(hov_ally) && !g_ghost.active && g_prep_pick_unit == 0u) {
        float wx = 0.0f, wz = 0.0f;
        fm_get_live_unit_pos(ctx, hov_ally, &wx, &wz);

        uint32_t ufl = rd32(ctx, hov_ally + 0x94u);
        bool is_player    = (get_unit_faction(ctx, hov_ally) == 0u);
        bool ready_player = (is_player && (ufl & 1u) == 0u);
        float mr = ready_player
                 ? fe5e_actions_get_remaining_mov_f(ctx, hov_ally)
                 : (float)(int)fm_call_guest(ctx, 0x002CD408u, f_002CD408, hov_ally, 3u, 0u, 0u);
        if (mr > 0.25f) {
            uint32_t ring_col = ready_player ? rgba_u32(0x52, 0xC8, 0xFF, 0x9E)
                                             : rgba_u32(0x88, 0xB4, 0xD8, 0x6A);
            uint32_t fill_col = ready_player ? rgba_u32(0x28, 0x98, 0xF0, 0x1A)
                                             : rgba_u32(0x50, 0x78, 0xA8, 0x10);
            draw_3d_ground_ring(ctx, wx, wz, mr - 0.055f, mr + 0.025f, 0.044f, 44, ring_col, fill_col);
        }

        /* Show Max Attack & Healing Reach Rings (rem_mov + weapon/staff reach) — or Standing Ring if 0 mov! */
        bool h_act = true, h_bns = true;
        if (is_player) {
            if (ready_player) fm_player_action_flags(ctx, hov_ally, &h_act, &h_bns);
            else { h_act = false; h_bns = false; }
        }
        float atk_min_r = 0.0f, atk_max_r = 0.0f;
        if ((!is_player || h_act) && fm_unit_attack_range_euclid(ctx, hov_ally, &atk_min_r, &atk_max_r) && atk_max_r > 0.25f) {
            if (mr > 0.25f) {
                float R_atk = mr + atk_max_r;
                int segs = (R_atk >= 6.0f) ? 52 : 44;
                uint32_t atk_col  = ready_player ? rgba_u32(0xFF, 0x4C, 0x5C, 0xAA)
                                                 : rgba_u32(0xE0, 0x5A, 0x6C, 0x72);
                uint32_t atk_fill = ready_player ? rgba_u32(0xE8, 0x2E, 0x42, 0x10)
                                                 : rgba_u32(0x00, 0x00, 0x00, 0x00);
                draw_3d_ground_ring(ctx, wx, wz, R_atk - 0.058f, R_atk + 0.022f, 0.042f, segs, atk_col, atk_fill);
            } else {
                draw_standing_attack_rings(
                    ctx, wx, wz, atk_min_r, atk_max_r,
                    rgba_u32(0xFF, 0x44, 0x54, 0xC8),
                    rgba_u32(0xFF, 0x2E, 0x40, 0x16)
                );
            }
        }
        float stf_max_r = 0.0f;
        if (fm_unit_staff_range_euclid(ctx, hov_ally, !is_player || h_act, !is_player || h_bns, &stf_max_r, NULL) && stf_max_r > 0.25f) {
            if (mr > 0.25f) {
                float R_stf = mr + stf_max_r;
                int segs = (R_stf >= 6.0f) ? 52 : 44;
                uint32_t stf_col  = ready_player ? rgba_u32(0x46, 0xF2, 0x8E, 0xAE)
                                                 : rgba_u32(0x52, 0xC8, 0x88, 0x72);
                uint32_t stf_fill = ready_player ? rgba_u32(0x28, 0xE0, 0x70, 0x10)
                                                 : rgba_u32(0x00, 0x00, 0x00, 0x00);
                draw_3d_ground_ring(ctx, wx, wz, R_stf - 0.058f, R_stf + 0.022f, 0.043f, segs, stf_col, stf_fill);
            } else {
                draw_standing_attack_rings(
                    ctx, wx, wz, 0.0f, stf_max_r,
                    rgba_u32(0x44, 0xF4, 0x8A, 0xCC),
                    rgba_u32(0x28, 0xE6, 0x74, 0x16)
                );
            }
        }
    }

    /* 3b. Stationary Ready-to-Attack / Heal Rings + In-Range Target Indicators (Unit Command Menu / Target Select) */
    if (standing_atk_u >= 0x00100000u) {
        int64_t now_ms = fm_now_ms();
        float pulse = 0.5f + 0.5f * sinf((float)(now_ms % 60000LL) * 0.008f);
        uint8_t a_out = (uint8_t)(0xB4 + (int)(pulse * 0x28));
        if (stand_has_atk) {
            draw_standing_attack_rings(
                ctx, stand_wx, stand_wz, stand_min_r, stand_max_r,
                rgba_u32(0xFF, 0x42, 0x52, a_out),
                rgba_u32(0xFF, 0x2C, 0x3E, 0x14)
            );
        }
        if (stand_has_staff) {
            draw_standing_attack_rings(
                ctx, stand_wx, stand_wz, 0.0f, stand_staff_r,
                rgba_u32(0x44, 0xF4, 0x8A, a_out),
                rgba_u32(0x28, 0xE4, 0x74, 0x14)
            );
        }
        if (!draw_target_rings) {
            draw_in_range_target_indicators(
                ctx, standing_atk_u, stand_wx, stand_wz,
                stand_has_atk, stand_has_staff, stand_staff_fe,
                pulse
            );
        }
    }

    /* 4. Gridless 3D Terrain-Hugging Circular Cursor (replaces Awakening's square brackets & glove!) */
    if (draw_circle_cursor) {
        int64_t now_ms = fm_now_ms();
        float pulse = 0.5f + 0.5f * sinf((float)(now_ms % 60000LL) * 0.007f);
        float r_p   = 0.014f * pulse;

        uint32_t outer_col, fill_col, pip_col;
        if (in_prep && g_prep_pick_unit != 0u) {
            if (g_prep_drop_valid) {
                outer_col = rgba_u32(0x64, 0xF6, 0xFF, (uint8_t)(0xD4 + (int)(pulse * 0x26)));
                fill_col  = rgba_u32(0x30, 0xD8, 0xFF, 0x36);
                pip_col   = rgba_u32(0xE0, 0xFE, 0xFF, 0xEC);
            } else {
                outer_col = rgba_u32(0xFF, 0x48, 0x52, 0xE8);
                fill_col  = rgba_u32(0xFF, 0x24, 0x30, 0x38);
                pip_col   = rgba_u32(0xFF, 0xB8, 0xBC, 0xE0);
            }
        } else if (hov_enemy >= 0x00100000u) {
            outer_col = rgba_u32(0xFF, 0x52, 0x64, (uint8_t)(0xD0 + (int)(pulse * 0x28)));
            fill_col  = rgba_u32(0xFF, 0x2E, 0x42, 0x30);
            pip_col   = rgba_u32(0xFF, 0xB8, 0xC0, 0xE0);
        } else if (hov_ally >= 0x00100000u) {
            uint32_t ufl = rd32(ctx, hov_ally + 0x94u);
            bool ready_p = (get_unit_faction(ctx, hov_ally) == 0u && (ufl & 1u) == 0u);
            if (ready_p) {
                outer_col = rgba_u32(0x78, 0xF2, 0xFF, (uint8_t)(0xD0 + (int)(pulse * 0x28)));
                fill_col  = rgba_u32(0x38, 0xCC, 0xFF, 0x30);
                pip_col   = rgba_u32(0xD8, 0xFC, 0xFF, 0xE6);
            } else {
                outer_col = rgba_u32(0xA4, 0xCA, 0xF0, 0xC8);
                fill_col  = rgba_u32(0x68, 0x9C, 0xD8, 0x22);
                pip_col   = rgba_u32(0xDC, 0xEC, 0xFF, 0xB8);
            }
        } else {
            outer_col = rgba_u32(0xFF, 0xF2, 0xCE, (uint8_t)(0xBE + (int)(pulse * 0x30)));
            fill_col  = rgba_u32(0xFF, 0xE8, 0xA8, 0x1C);
            pip_col   = rgba_u32(0xFF, 0xFA, 0xE6, 0xD8);
        }

        /* Crisp outer cursor ring */
        draw_3d_ground_ring(
            ctx, cur_x, cur_z,
            0.35f + r_p, 0.42f + r_p,
            0.072f, 28, outer_col, fill_col
        );
        /* Subtle center reticle dot for pinpoint precision */
        draw_3d_ground_ring(
            ctx, cur_x, cur_z,
            0.0f, 0.055f,
            0.078f, 12, pip_col, rgba_u32(0, 0, 0, 0)
        );
    }

    /* 5. 3D Glowing Target Circles during Attack / Pair Up / Trade / Staff / Dance / Separate
     *    (cleanly replaces Awakening's green & red square target tiles!) */
    if (g_sep.active) {
        int64_t now_ms = fm_now_ms();
        float pulse = 0.5f + 0.5f * sinf((float)(now_ms % 60000LL) * 0.009f);

        /* Free-Placement Separate Circle: smooth outer cyan placement ring + live drop reticle */
        uint32_t outer_c = rgba_u32(0x58, 0xE0, 0xFF, 0xDC);
        uint32_t outer_f = rgba_u32(0x28, 0xB4, 0xFF, 0x16);
        draw_3d_ground_ring(
            ctx, g_sep.lead_wx, g_sep.lead_wz,
            FE5E_SEPARATE_MAX_R - 0.045f, FE5E_SEPARATE_MAX_R + 0.015f,
            0.064f, 64, outer_c, outer_f
        );

        float r_p = 0.018f * pulse;
        uint32_t ret_c = g_sep.valid
                       ? rgba_u32(0x68, 0xF2, 0xFF, (uint8_t)(0xD8 + (int)(pulse * 0x24)))
                       : rgba_u32(0xFF, 0x44, 0x48, (uint8_t)(0xD8 + (int)(pulse * 0x24)));
        uint32_t ret_f = g_sep.valid
                       ? rgba_u32(0x30, 0xC4, 0xFF, 0x36)
                       : rgba_u32(0xFF, 0x24, 0x28, 0x34);
        uint32_t dot_c = g_sep.valid
                       ? rgba_u32(0xC0, 0xFA, 0xFF, 0xF0)
                       : rgba_u32(0xFF, 0x90, 0x90, 0xF0);
        draw_3d_ground_ring(
            ctx, g_sep.drop_wx, g_sep.drop_wz,
            0.35f + r_p, 0.43f + r_p,
            0.074f, 28, ret_c, ret_f
        );
        draw_3d_ground_ring(
            ctx, g_sep.drop_wx, g_sep.drop_wz,
            0.0f, 0.055f,
            0.078f, 12, dot_c, rgba_u32(0, 0, 0, 0)
        );
    } else if (draw_target_rings) {
        int64_t now_ms = fm_now_ms();
        float pulse = 0.5f + 0.5f * sinf((float)(now_ms % 60000LL) * 0.009f);
        bool is_attack   = (mt_mode == 0x03u);
        bool is_separate = (mt_mode == 0x13u);

        /* Resolve which target entry is currently selected by matching Awakening's cursor target
         * (cursor + 0x14 / 0x18), which tracks Left/Right target cycling in f_001FF178 accurately! */
        float c_tx = (cursor >= 0x00100000u) ? rdf32(ctx, cursor + 0x14u) : -999.0f;
        float c_tz = (cursor >= 0x00100000u) ? rdf32(ctx, cursor + 0x18u) : -999.0f;
        int32_t active_sel = mt_sel;
        float best_d2 = 1.0f; /* Within 1.0u of cursor target */

        float tgt_wx[64], tgt_wz[64];
        for (int32_t ti = 0; ti < mt_count; ++ti) {
            uint32_t entry = map_target + 0x08u + (uint32_t)ti * 12u;
            uint32_t tu = rd32(ctx, entry + 0x00u);
            float tx_w = 0.0f, tz_w = 0.0f;
            if (tu >= 0x00100000u) {
                fm_get_live_unit_pos(ctx, tu, &tx_w, &tz_w);
            } else {
                tx_w = (float)(int8_t)rd8(ctx, entry + 0x05u) + 0.5f;
                tz_w = (float)(int8_t)rd8(ctx, entry + 0x06u) + 0.5f;
            }
            tgt_wx[ti] = tx_w;
            tgt_wz[ti] = tz_w;
            float ddx = tx_w - c_tx;
            float ddz = tz_w - c_tz;
            float d2  = ddx * ddx + ddz * ddz;
            if (d2 < best_d2) {
                best_d2 = d2;
                active_sel = ti;
            }
        }

        for (int32_t ti = 0; ti < mt_count; ++ti) {
            float tx_w = tgt_wx[ti];
            float tz_w = tgt_wz[ti];
            bool selected = (ti == active_sel);
            float r_in  = selected ? (0.37f + 0.020f * pulse) : 0.34f;
            float r_out = selected ? (0.45f + 0.020f * pulse) : 0.39f;

            uint32_t ring_c, fill_c;
            if (is_attack) {
                ring_c = selected ? rgba_u32(0xFF, 0x3E, 0x4E, (uint8_t)(0xD8 + (int)(pulse * 0x24)))
                                  : rgba_u32(0xFF, 0x3A, 0x48, 0x74);
                fill_c = selected ? rgba_u32(0xFF, 0x24, 0x38, 0x38)
                                  : rgba_u32(0xFF, 0x24, 0x38, 0x14);
            } else if (is_separate) {
                ring_c = selected ? rgba_u32(0x64, 0xE8, 0xFF, (uint8_t)(0xD4 + (int)(pulse * 0x24)))
                                  : rgba_u32(0x48, 0xB8, 0xFF, 0x6E);
                fill_c = selected ? rgba_u32(0x30, 0xB8, 0xFF, 0x34)
                                  : rgba_u32(0x30, 0xA0, 0xFF, 0x14);
            } else {
                ring_c = selected ? rgba_u32(0x48, 0xF4, 0x84, (uint8_t)(0xD8 + (int)(pulse * 0x24)))
                                  : rgba_u32(0x38, 0xD8, 0x70, 0x74);
                fill_c = selected ? rgba_u32(0x28, 0xE0, 0x68, 0x38)
                                  : rgba_u32(0x28, 0xD0, 0x60, 0x14);
            }

            draw_3d_ground_ring(ctx, tx_w, tz_w, r_in, r_out, 0.074f, 28, ring_c, fill_c);
        }
    }

    /* 6. Enemy / Ally AI Active Target Reticle:
     *    Locked directly under the targeted character's live continuous feet (ZERO tile snapping!) */
    if (ai_target_u >= 0x00100000u) {
        int64_t now_ms = fm_now_ms();
        float pulse = 0.5f + 0.5f * sinf((float)(now_ms % 60000LL) * 0.011f);
        float r_in  = 0.37f + 0.022f * pulse;
        float r_out = 0.45f + 0.022f * pulse;
        uint32_t ring_c = ai_target_is_attack
                        ? rgba_u32(0xFF, 0x38, 0x48, (uint8_t)(0xD4 + (int)(pulse * 0x28)))
                        : rgba_u32(0x48, 0xF4, 0x84, (uint8_t)(0xD4 + (int)(pulse * 0x28)));
        uint32_t fill_c = ai_target_is_attack
                        ? rgba_u32(0xFF, 0x20, 0x34, 0x34)
                        : rgba_u32(0x28, 0xE0, 0x68, 0x30);
        draw_3d_ground_ring(ctx, ai_twx, ai_twz, r_in, r_out, 0.074f, 28, ring_c, fill_c);
    }

    /* 7. BG3 Item Throwing 3D Parabolic Arc, Range Ring, Splash Circle, Flying Bottle & Burst */
    if (draw_throw) {
        draw_3d_throw_overlay(ctx);
    }

    /* Never call f_002F501C before PopState — f_002F501C begins a new uncommitted batch! */
    fm_call_guest(ctx, 0x002F4E70u, f_002F4E70, 0u, 0u, 0u, 0u); /* PopState */
}

/* ============================================================================
 * Hook #107: f_0027244C — Map::FindAdjacentSupportPartner(Unit *u, int x, int y)
 *
 * Replaces Awakening's 4-cardinal Manhattan tile check with continuous Euclidean
 * world-space ring adjacency (<= FE5E_REACH_MELEE_STD = 1.50u) so adjacent
 * Dual-Strike / Dual-Guard / Support partner selection works on diagonals and
 * continuous Free-Movement rings.
 * ============================================================================ */
void f_0027244C(Context *ctx) {
    if (ctx->r[15] != 0x0027244Cu) {
        __orig_f_0027244C(ctx);
        return;
    }
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_movement) {
        __orig_f_0027244C(ctx);
        return;
    }

    uint32_t u = ctx->r[0];
    int x = (int)(int32_t)ctx->r[1];
    int y = (int)(int32_t)ctx->r[2];
    if (u < 0x00100000u || rd32(ctx, u + 0x70u) != 0u) {
        __orig_f_0027244C(ctx);
        return;
    }

    uint32_t force = rd32(ctx, u + 0x6Cu);
    uint8_t fac = (force >= 0x00100000u) ? rd8(ctx, force + 0x08u) : 0xFFu;
    if (fac >= 3u) {
        ctx->r[0] = 0u;
        ctx->r[15] = ctx->r[14];
        return;
    }
    if (fac != 0u) {
        /* Preserve Awakening's Enemy/Ally Dual-Strike enable flag (*(uint*)(*DAT_00272658 + 4) & 1) */
        uint32_t gptr = rd32(ctx, 0x00272658u);
        uint32_t gval = (gptr >= 0x00100000u) ? rd32(ctx, gptr) : 0u;
        if (gval < 0x00100000u || (rd32(ctx, gval + 4u) & 1u) == 0u) {
            ctx->r[0] = 0u;
            ctx->r[15] = ctx->r[14];
            return;
        }
    }

    float ux = (float)x + 0.5f;
    float uz = (float)y + 0.5f;
    int8_t utx = (int8_t)rd8(ctx, u + 0x90u);
    int8_t utz = (int8_t)rd8(ctx, u + 0x91u);
    if (g_ghost.active && g_ghost.unit_ptr == u &&
        (int)floorf(g_ghost.ghost_x) == x && (int)floorf(g_ghost.ghost_z) == y) {
        ux = g_ghost.ghost_x;
        uz = g_ghost.ghost_z;
    } else if ((int)utx == x && (int)utz == y) {
        fe5e_fpos_sync_or_get(&g_fpos, u, x, y, &ux, &uz);
    }

    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (pool_base < 0x00100000u) {
        ctx->r[0] = 0u;
        ctx->r[15] = ctx->r[14];
        return;
    }

    const float adj_r2 = (FE5E_REACH_MELEE_STD + 0.001f) * (FE5E_REACH_MELEE_STD + 0.001f);
    uint32_t best = 0u;
    int32_t best_score = -1;
    int32_t best_tie = 0;

    uint32_t ally = rd32(ctx, pool_base + (uint32_t)fac * 0x0Cu);
    int guard = 0;
    while (ally >= 0x00100000u && guard++ < 128) {
        if (ally != u && rd32(ctx, ally + 0x70u) == 0u) {
            uint32_t fl = rd32(ctx, ally + 0x94u);
            uint8_t hp = rd8(ctx, ally + 0x8Fu);
            if (hp > 0u && (fl & (0xC0u | 0x20u | 0x08u | 0x04u)) == 0u && !fe5e_downed_is_downed(ally)) {
                int8_t atx = (int8_t)rd8(ctx, ally + 0x90u);
                int8_t atz = (int8_t)rd8(ctx, ally + 0x91u);
                if (atx >= 0 && atx < 32 && atz >= 0 && atz < 32) {
                    float ax = 0.0f, az = 0.0f;
                    fe5e_fpos_sync_or_get(&g_fpos, ally, atx, atz, &ax, &az);
                    float dx = ax - ux;
                    float dz = az - uz;
                    if (dx * dx + dz * dz <= adj_r2) {
                        int32_t sc = (int32_t)fm_call_guest(ctx, 0x004149ECu, f_004149EC, u, ally, 0u, 0u);
                        int32_t tie = (int32_t)rd32(ctx, ally + 0x80u);
                        if (sc > best_score || (sc == best_score && (best == 0u || tie > best_tie))) {
                            best = ally;
                            best_score = sc;
                            best_tie = tie;
                        }
                    }
                }
            }
        }
        ally = rd32(ctx, ally + 0x0Cu);
    }

    ctx->r[0] = best;
    ctx->r[15] = ctx->r[14];
}

/* ============================================================================
 * Hook #108: f_002AECCC — BattleAura::EvalNearbyUnit(aura_ctx, other, dist, ...)
 *
 * Converts vanilla Awakening's integer Manhattan aura distance (r2) into the
 * continuous Euclidean world-space ring distance (fe5e_euclidean_to_fe_range):
 *   <= 1.50u -> 1 (Solidarity / Hex activate on diagonal & continuous rings!)
 *   <= 2.50u -> 2
 *   <= 3.50u -> 3 (Charm / Demoiselle / Anathema / Tantivy / Focus)
 *   >  3.50u -> early return (out of ring)
 * Leaves dist == 0 (Pair-Up backline partner) untouched.
 * ============================================================================ */
void f_002AECCC(Context *ctx) {
    if (ctx->r[15] == 0x002AECCCu) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_movement) {
            uint32_t aura_ctx = ctx->r[0];
            uint32_t other    = ctx->r[1];
            int32_t  dist     = (int32_t)ctx->r[2];
            if (dist > 0 && aura_ctx >= 0x00100000u && other >= 0x00100000u) {
                uint32_t self_u = rd32(ctx, aura_ctx + 0x00u);
                int32_t  ax_t   = (int32_t)rd32(ctx, aura_ctx + 0x0Cu);
                int32_t  az_t   = (int32_t)rd32(ctx, aura_ctx + 0x10u);
                float sx = (float)ax_t + 0.5f;
                float sz = (float)az_t + 0.5f;
                if (self_u >= 0x00100000u) {
                    int8_t utx = (int8_t)rd8(ctx, self_u + 0x90u);
                    int8_t utz = (int8_t)rd8(ctx, self_u + 0x91u);
                    if (g_ghost.active && g_ghost.unit_ptr == self_u &&
                        (int)floorf(g_ghost.ghost_x) == ax_t && (int)floorf(g_ghost.ghost_z) == az_t) {
                        sx = g_ghost.ghost_x;
                        sz = g_ghost.ghost_z;
                    } else if ((int)utx == ax_t && (int)utz == az_t) {
                        fe5e_fpos_sync_or_get(&g_fpos, self_u, ax_t, az_t, &sx, &sz);
                    }
                }

                uint32_t pos_other = other;
                uint32_t ofl = rd32(ctx, other + 0x94u);
                if ((ofl & 0x04u) != 0u) {
                    uint32_t lead = rd32(ctx, other + 0x70u);
                    if (lead >= 0x00100000u) pos_other = lead;
                }
                int8_t otx = (int8_t)rd8(ctx, pos_other + 0x90u);
                int8_t otz = (int8_t)rd8(ctx, pos_other + 0x91u);
                float ox = (float)otx + 0.5f;
                float oz = (float)otz + 0.5f;
                if (otx >= 0 && otx < 32 && otz >= 0 && otz < 32) {
                    fe5e_fpos_sync_or_get(&g_fpos, pos_other, otx, otz, &ox, &oz);
                }

                float euclid = sqrtf((ox - sx) * (ox - sx) + (oz - sz) * (oz - sz));
                int ring_dist = fe5e_euclidean_to_fe_range(euclid);
                if (ring_dist > 3) {
                    ctx->r[15] = ctx->r[14];
                    return;
                }
                ctx->r[2] = (uint32_t)ring_dist;
            }
        }
    }
    __orig_f_002AECCC(ctx);
}
