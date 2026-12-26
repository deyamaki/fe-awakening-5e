#include "recomp.h"
#include "fe5e_actions.h"
#include "fe5e_config.h"
#include "fe5e_debug.h"
#include "fe5e_downed.h"
#include "fe5e_free_move.h"
#include "fe5e_hooks.h"
#include "fe5e_log.h"
#include "fe5e_reactions.h"
#include "fe5e_rules.h"
#include "fe5e_submenu.h"
#include "fe5e_throw.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

extern bool  fe5e_free_move_get_unit_world_pos(Context *ctx, uint32_t unit_ptr, float *out_wx, float *out_wz);
extern void  fe5e_free_move_set_visual_world_pos(Context *ctx, uint32_t unit_ptr, float wx, float wz);
extern float fe5e_free_move_sample_ground_y(Context *ctx, float wx, float wz);
extern bool  fe5e_free_move_find_safe_drop_spot(
    Context *ctx, uint32_t lead_u, uint32_t partner_u,
    int8_t *out_tx, int8_t *out_tz, float *out_wx, float *out_wz
);
extern void  fe5e_actions_on_unit_revived(Context *ctx, uint32_t revived_u);
extern bool  fe5e_reactions_is_oa_battle_active(void);
extern void  fe5e_hud_push_action_toast(uint32_t unit_ptr, const char *label, uint32_t rgba, bool is_ai);
extern bool  fe5e_actions_get_pairup_preview_cost(
    Context *ctx,
    uint32_t lead_ptr,
    uint32_t partner_ptr,
    Fe5ePairUpLeadCost *out_applied_mode,
    bool *out_lead_done,
    float *out_half_mov_m
);

/* Original recompiled functions renamed by scripts/build_mod.py */
extern void __orig_f_002B49A4(Context *ctx); /* BattleCalc::GetDamage */
extern void __orig_f_002B3510(Context *ctx); /* Unit::GetHealPower (Staves) */
extern void __orig_f_002EBEF4(Context *ctx); /* MapSeqItem::ApplyHealPotion (Vulnerary/Concoction/Elixir on map) */
extern void __orig_f_002EC198(Context *ctx); /* Unit::ApplyItemEffect (Vulnerary/Concoction/Elixir in menus) */
extern void __orig_f_002B4CF0(Context *ctx); /* BattleCalc::GetHit */
extern void __orig_f_002B4DA4(Context *ctx); /* BattleCalc::GetCrit */
extern void __orig_f_003EEA6C(Context *ctx); /* BattleInfo::FinalizeForecast */
extern void __orig_f_003EEEE0(Context *ctx); /* BattleInfo::CalcDualRates */
extern void __orig_f_002F3AC0(Context *ctx); /* Unit::GetMaxHp */
extern void __orig_f_001FD9B0(Context *ctx); /* Top-Screen Battle Forecast card builder */
extern void __orig_f_001FE5B8(Context *ctx); /* Pair-Up Preview card builder */
extern void __orig_f_002E169C(Context *ctx); /* Bottom-Screen Battle Forecast DMG drawer */
extern void __orig_f_001F1428(Context *ctx); /* Bottom-Screen Unit Stat Sheet drawer */
extern void __orig_f_002E0818(Context *ctx); /* Native right-aligned number drawer */
extern void __orig_f_002E23B8(Context *ctx); /* Native UI sprite drawer (used for x2 / x4 follow-up icon & forecast cards) */
extern void __orig_f_002E12C4(Context *ctx); /* Portrait::Draw (hides right-side enemy portrait in Full Forecast) */
extern void __orig_f_002DFD98(Context *ctx); /* Nameplate::Draw (hides right-side enemy name pills in Full Forecast) */
extern void __orig_f_0041670C(Context *ctx); /* BattleForecast::DrawWeaponBar (hides right-side enemy weapon bar) */
extern void __orig_f_002B7948(Context *ctx); /* Font::DrawIntCentered (hides right-side enemy HP in Full Forecast) */
extern void __orig_f_002E0778(Context *ctx); /* Font::DrawDashes (hides right-side enemy '-' dashes in Full Forecast) */
extern void __orig_f_0026B890(Context *ctx); /* RefineMenu::EditParam::Draw (captures Forge row & live weapon/pips) */
extern void __orig_f_003E10F0(Context *ctx); /* RefineMenu::EditPower::GetMaxPips (caps Mt forge to 3 pips) */
extern void __orig_f_003E0708(Context *ctx); /* RefineMenu::EditHit::GetMaxPips (caps Hit/DC forge to 2 pips) */
extern void __orig_f_003DFE20(Context *ctx); /* RefineMenu::EditCritical::GetMaxPips (caps Crit forge to 2 pips / 0 Save) */
extern void __orig_f_003E0E80(Context *ctx); /* RefineMenu::EditParam::OnTick (enforces 4-pip total Forge cap) */
extern void __orig_f_0026BCE0(Context *ctx); /* Refine::CalcCost (scales Forge gold costs by 3x) */
extern void __orig_f_002681E0(Context *ctx); /* BattleCalc::ResolveStrikeSimple */
extern void __orig_f_002687E0(Context *ctx); /* BattleCalc::ResolveStrikeMain */
extern void __orig_f_0019757C(Context *ctx); /* MapSeqBattle::PostDeathUnpair (Downed auto-Separate & TPK check) */
extern void __orig_f_002F1164(Context *ctx); /* Random::GetValue(rng_state, max) */
extern void __orig_f_003CDCD4(Context *ctx); /* ExpProc::ApplyLeadWeaponExp (+ 0x002CEED8 Unit::AddWeaponExp entry!) */
extern void __orig_f_003CE188(Context *ctx); /* ExpProc::ApplySupportWeaponExp */
extern void __orig_f_001F27A8(Context *ctx); /* StatusScreen::DrawWeaponRankPill (draws '+' badge & bar notch) */
extern void __orig_f_0020B678(Context *ctx); /* sortieRelianceMenu::RelianceMenuItem::Draw (Support EXP progress bar) */
extern void __orig_f_002764DC(Context *ctx); /* Unit::GetMapSupportHearts (2x Family support pacing) */
extern void __orig_f_002DD940(Context *ctx); /* Unit::CreateFromDispos (sync PersonData/JobData WEXP before spawn) */
extern void __orig_f_002CF66C(Context *ctx); /* Unit::InitFromPerson (sync PersonData/JobData WEXP before init) */
extern void __orig_f_002EDEF4(Context *ctx); /* Unit::GetStat (applies BG3 thrown half-tonic splash buffs) */
extern void __orig_f_003CE670(Context *ctx); /* ExpProc::Init (Pair-Up 50% EXP Share) */
extern void __orig_f_00153EA8(Context *ctx); /* ChapterSeq::OnChapterClear (Camp Catch-Up floor log) */
extern void __orig_f_00192728(Context *ctx); /* MenuItem::OnYButton (Manual Camp Catch-Up Level-Up) */
extern void __orig_f_003D7D8C(Context *ctx); /* Menu::Tick (Chains native ExpProc Level-Up screens) */

/* Native Awakening UTF-16LE font, support, roster & ExpProc primitives */
extern void f_00302408(Context *ctx);        /* Measure UTF-16LE string width in pixels (r0=utf16_ptr -> r0=width) */
extern void f_002F0854(Context *ctx);        /* Draw UTF-16LE string left-aligned (r0=rgba_ptr, r1=utf16_ptr, s0=x, s1=y, s2=z) */
extern void f_00302690(Context *ctx);        /* Font::SetStyle(id): 0=System, 1=UI_L, 2=UI_M, 3=UI_S, 4=ank */
extern void f_002F1008(Context *ctx);        /* Font::GetStyle() -> r0=current style id (0..4) */
extern void f_002DE238(Context *ctx);        /* Unit::GetSupportLevel(u1, u2) -> 0=None, 1=C, 2=B, 3=A, 4=S */
extern void f_002EBEC8(Context *ctx);        /* MapTarget::GetSelectedUnit(target_mgr) -> Unit* */
extern void f_002F731C(Context *ctx);        /* UnitPool::GetForceHead(force_idx) -> Unit** */
extern void f_002D0AD8(Context *ctx);        /* JobData::GetMaxLevel(job_ptr) -> int (20 or 30) */
extern void f_002EAFA4(Context *ctx);        /* ExpProc::Create(parent_proc) -> ExpProc* (full native Level-Up UI!) */
extern void f_002B11EC(Context *ctx);        /* ProcPropertyMenu::Refresh(prop_menu) */
extern void f_002F3AC0(Context *ctx);        /* Unit::GetMaxHp(unit, flags) -> int (hooked: 5e 60% HP!) */
extern void f_002F50E4(Context *ctx);        /* Render::PushState */
extern void f_002F501C(Context *ctx);        /* Render::BeginNewBatch */
extern void f_002F4F9C(Context *ctx);        /* Render::SetTexture (0 = untextured solid quad) */
extern void f_002F4F4C(Context *ctx);        /* Render::CommitBatch */
extern void f_002F4E70(Context *ctx);        /* Render::PopState */
extern void f_002F0CC8(Context *ctx);        /* Draw 2D solid rectangle (r0=rgba_ptr, s0=x, s1=y, s2=z, s3=w, s4=h) */
extern void f_002F4480(Context *ctx);        /* Proc::Find(proc_desc) -> Proc* (used to locate live RefineProc / ProcRelianceMenu) */
extern void f_002AFF34(Context *ctx);        /* PersonData::FindSupportEntry(personA, personB, &out_slot) -> SupportData* */
extern void f_002D9DAC(Context *ctx);        /* Unit::GetParentChildRelation(uA, uB) -> child Unit* or 0 */
extern void f_002B5B50(Context *ctx);        /* Unit::AreSiblings(uA, uB) -> bool */
extern void f_0027D230(Context *ctx);        /* Unit::GetGrowthRate(unit, stat_idx) -> total growth % */
extern void f_002C48F8(Context *ctx);        /* Unit::GetStatCap(unit, stat_idx) -> stat cap */
extern void f_002D0F14(Context *ctx);        /* JobData::GetLearnSkill(job_ptr, level) -> skill_id */
extern void f_002EBA08(Context *ctx);        /* Unit::HasSkill(unit, skill_id) -> bool */
extern void f_002D0DE8(Context *ctx);        /* Unit::AddSkill(unit, skill_id) -> bool */
extern void f_002D0DD0(Context *ctx);        /* Unit::AddLearnedSkillBit(unit+0x1F, skill_id) */
extern void f_002EB77C(Context *ctx);        /* Unit::Unpair(lead_unit) */
extern void f_002EB53C(Context *ctx);        /* MapGrid::SetUnit(grid, unit, flag, x, y) */
extern void f_002ECB44(Context *ctx);        /* TerrainData::GetMoveCost(terrain, move_type) -> int (-1=impassable) */
extern void f_002F729C(Context *ctx);        /* MapActor::SyncPosFromUnit(actor, sync_partner) */
extern void f_00397D64(Context *ctx);        /* MapStatus::SetGameOver(ms) */
extern void fe5e_text_refresh_status_tooltips(Context *ctx);

/* Verified return addresses inside Top/Bottom Battle Forecast & Unit Status drawers */
#define LR_TOP_FC_DMG             0x00416D10u
#define LR_TOP_FC_X2              0x00416D60u
#define LR_TOP_FC_X4              0x00416DB4u
#define LR_TOP_FC_HIT             0x00416E1Cu
#define LR_TOP_FC_CRIT            0x00416EB0u
#define LR_TOP_FC_ENEMY_PORTRAIT  0x001FDB30u
#define LR_TOP_FC_ENEMY_PAIR_NAME 0x001FDF48u
#define LR_TOP_FC_ENEMY_NAME      0x001FDF98u
#define LR_TOP_FC_ENEMY_CARD1     0x00416AB8u
#define LR_TOP_FC_ENEMY_CARD2     0x00416AFCu
#define LR_TOP_FC_ENEMY_WPNBG     0x00416B40u
#define LR_TOP_FC_WPN_BAR         0x00416BA8u
#define LR_TOP_FC_HP              0x00416C84u
#define LR_TOP_FC_DASH_DMG        0x00416DE4u
#define LR_TOP_FC_DASH_HIT        0x00416E78u
#define LR_TOP_FC_DASH_CRIT       0x00416F0Cu
#define LR_BOT_FC_DMG             0x002E1750u
#define LR_STATUS_CUR_HP    0x001F17F4u
#define LR_STATUS_MOV       0x001F19D8u
#define LR_STATUS_ATK       0x001F1A48u
#define LR_STATUS_HIT       0x001F1AD4u
#define LR_STATUS_CRIT      0x001F1B5Cu
#define LR_STATUS_AVO       0x001F1BDCu
#define LR_PAIRUP_NUM1      0x001FE994u
#define LR_PAIRUP_NUM2      0x001FEA84u
#define LR_FORGE_ARROW_R    0x0026BB08u
#define LR_FORGE_VAL_BASE   0x0026BBD0u
#define LR_FORGE_VAL_MOD    0x0026BC78u

/* Verified return addresses inside ResolveStrikeSimple (f_002681E0) & ResolveStrikeMain (f_002687E0) */
#define LR_SIMPLE_GET_DMG   0x0026825Cu
#define LR_SIMPLE_GET_HIT   0x0026829Cu
#define LR_SIMPLE_GET_CRIT  0x002682E4u
#define LR_SIMPLE_HIT_RN1   0x00268300u
#define LR_SIMPLE_HIT_RN2   0x00268310u
#define LR_SIMPLE_CRIT_RN   0x0026832Cu

#define LR_MAIN_GET_DMG     0x00268B58u
#define LR_MAIN_GET_HIT     0x00268B98u
#define LR_MAIN_GET_CRIT    0x00268BE0u
#define LR_MAIN_HIT_RN1     0x00268D98u
#define LR_MAIN_HIT_RN2     0x00268DA8u
#define LR_MAIN_CRIT_RN     0x00268DC4u

/* Verified Dual Guard & Dual Strike RNG call sites inside BattleCalc::ResolveRound (f_003EFED0) */
#define LR_ROUND_DUAL_GUARD  0x003F04CCu
#define LR_ROUND_DUAL_STRIKE 0x003F0A64u

/* ============================================================================
 * Safe Guest RAM Readers (never fault on NULL or unmapped guest addresses)
 * ============================================================================ */

static bool guest_page_readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages) {
        return false;
    }
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    return ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static bool safe_read8(Context *ctx, uint32_t addr, uint8_t *out) {
    if (!guest_page_readable(ctx, addr, 1)) return false;
    *out = mem_read8(ctx, addr);
    return true;
}

static bool safe_read32(Context *ctx, uint32_t addr, uint32_t *out) {
    if (!guest_page_readable(ctx, addr, 4)) return false;
    *out = mem_read32(ctx, addr);
    return true;
}

static bool guest_span_writable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x004B6000u || !ctx || len == 0u || (addr + len - 1u) < addr) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    if (ctx->write_pages && ctx->write_pages[p0] != NULL && ctx->write_pages[p1] != NULL) {
        return true;
    }
    return ctx->read_pages && ctx->host != NULL &&
           ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static bool safe_write32(Context *ctx, uint32_t addr, uint32_t val) {
    if (!guest_span_writable(ctx, addr, 4u)) return false;
    mem_write32(ctx, addr, val);
    return true;
}

static uint32_t float_to_u32(float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

static float u32_to_float(uint32_t u) {
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static uint32_t pack_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

/*
 * Draw arbitrary ASCII text in Awakening's active native font (f_00302690) at (x, y).
 * Safely uses guest stack scratch space below SP, gives the draw call a full non-yielding
 * budget so it never aborts mid-glyph, and restores all caller registers identically.
 */
static void draw_native_text(Context *ctx, bool right_align, float x, float y, uint32_t z_bits, uint32_t rgba, const char *text) {
    if (!ctx || !text || !text[0]) return;
    uint32_t orig_sp = ctx->r[13];
    uint32_t scratch = (orig_sp - 0x120u) & ~7u;
    if (!guest_span_writable(ctx, scratch, 0x100u)) return;

    /* Save caller-visible GPRs, VFP s0..s15, flags, budget, and exit status */
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    mem_write32(ctx, scratch + 0x00u, rgba);
    uint32_t str_addr = scratch + 0x10u;
    size_t len = strlen(text);
    if (len > 90) len = 90;
    for (size_t i = 0; i < len; ++i) {
        mem_write16(ctx, str_addr + (uint32_t)(i * 2u), (uint16_t)(uint8_t)text[i]);
    }
    mem_write16(ctx, str_addr + (uint32_t)(len * 2u), 0u);

    /* Ensure measure + draw never hit EXIT_BUDGET mid-call (which caused flickering!) */
    ctx->budget = 1000000;
    ctx->exit   = EXIT_NONE;

    /* If right-aligned, measure exact pixel width via f_00302408(utf16_ptr) just like f_002E0818! */
    float draw_x = x;
    if (right_align) {
        ctx->r[13] = scratch;
        ctx->r[0]  = str_addr;
        ctx->r[14] = 0u;
        ctx->r[15] = 0x00302408u;
        f_00302408(ctx);
        int32_t text_w = (int32_t)ctx->r[0];
        if (text_w > 0 && text_w < 400) {
            draw_x = x - (float)text_w;
        }
        ctx->budget = 1000000;
        ctx->exit   = EXIT_NONE;
    }

    ctx->r[13]  = scratch;
    ctx->r[0]   = scratch + 0x00u;
    ctx->r[1]   = str_addr;
    ctx->vfp[0] = float_to_u32(draw_x);
    ctx->vfp[1] = float_to_u32(y);
    ctx->vfp[2] = z_bits;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x002F0854u;
    f_002F0854(ctx);

    /* Restore caller state identically */
    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = orig_sp; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
}

static uint32_t call_font_get_style(Context *ctx) {
    if (!ctx) return 2u;
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x002F1008u;
    f_002F1008(ctx);
    uint32_t style = ctx->r[0] & 0xFFu;

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[14] = sr14; ctx->r[15] = sr15;
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
    return (style < 5u) ? style : 2u;
}

static void call_font_set_style(Context *ctx, uint32_t style_id) {
    if (!ctx) return;
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->r[0]   = style_id;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x00302690u;
    f_00302690(ctx);

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
}

static void draw_native_text_shadow(Context *ctx, bool right_align, float x, float y, uint32_t z_bits, uint32_t rgba, const char *text) {
    if (!text || !text[0]) return;
    draw_native_text(ctx, right_align, x + 1.0f, y + 1.0f, z_bits, pack_rgba(0x00, 0x00, 0x00, 0xE8), text);
    draw_native_text(ctx, right_align, x, y, z_bits, rgba, text);
}

static void draw_native_rect(Context *ctx, float x, float y, float w, float h, uint32_t rgba) {
    if (!ctx || w <= 0.0f || h <= 0.0f) return;
    uint32_t orig_sp = ctx->r[13];
    uint32_t scratch = (orig_sp - 0x60u) & ~7u;
    if (!guest_span_writable(ctx, scratch, 0x40u)) return;

    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    mem_write32(ctx, scratch + 0x00u, rgba);

    ctx->budget = 500000; ctx->exit = EXIT_NONE; ctx->r[13] = scratch;
    ctx->r[14] = 0u; ctx->r[15] = 0x002F50E4u; f_002F50E4(ctx); /* Render::PushState */

    ctx->budget = 500000; ctx->exit = EXIT_NONE; ctx->r[13] = scratch;
    ctx->r[14] = 0u; ctx->r[15] = 0x002F501Cu; f_002F501C(ctx); /* Render::BeginNewBatch */

    ctx->budget = 500000; ctx->exit = EXIT_NONE; ctx->r[13] = scratch;
    ctx->r[0] = 0u; ctx->r[14] = 0u; ctx->r[15] = 0x002F4F9Cu; f_002F4F9C(ctx); /* Render::SetTexture(0) */

    ctx->budget = 500000; ctx->exit = EXIT_NONE; ctx->r[13] = scratch;
    ctx->r[14] = 0u; ctx->r[15] = 0x002F4F4Cu; f_002F4F4C(ctx); /* Render::CommitBatch */

    ctx->budget = 500000; ctx->exit = EXIT_NONE; ctx->r[13] = scratch;
    ctx->r[0] = scratch + 0x00u;
    ctx->vfp[0] = float_to_u32(x);
    ctx->vfp[1] = float_to_u32(y);
    ctx->vfp[2] = 0u;
    ctx->vfp[3] = float_to_u32(w);
    ctx->vfp[4] = float_to_u32(h);
    ctx->r[14] = 0u; ctx->r[15] = 0x002F0CC8u; f_002F0CC8(ctx); /* DrawSolidRect */

    ctx->budget = 500000; ctx->exit = EXIT_NONE; ctx->r[13] = scratch;
    ctx->r[14] = 0u; ctx->r[15] = 0x002F4E70u; f_002F4E70(ctx); /* Render::PopState */

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = orig_sp; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
}

static int measure_native_text(Context *ctx, const char *text) {
    if (!ctx || !text || !text[0]) return 0;
    uint32_t orig_sp = ctx->r[13];
    uint32_t scratch = (orig_sp - 0x120u) & ~7u;
    if (!guest_span_writable(ctx, scratch, 0x100u)) return 0;

    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    uint32_t str_addr = scratch + 0x10u;
    size_t len = strlen(text);
    if (len > 60u) len = 60u;
    for (size_t i = 0; i < len; ++i) {
        mem_write16(ctx, str_addr + (uint32_t)(i * 2u), (uint16_t)(uint8_t)text[i]);
    }
    mem_write16(ctx, str_addr + (uint32_t)(len * 2u), 0u);

    ctx->budget = 1000000;
    ctx->exit   = EXIT_NONE;
    ctx->r[13]  = scratch;
    ctx->r[0]   = str_addr;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x00302408u;
    f_00302408(ctx);
    int w = (int32_t)ctx->r[0];

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = orig_sp; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
    return (w > 0 && w < 400) ? w : 0;
}

/*
 * Draw "min-max" with pixel-symmetric hyphen spacing!
 * Awakening's UI_M '-' glyph sits on the left half of its 8px cell (4px stroke + 4px trailing air),
 * which made naive "8-19" render as "8- 19". Drawing min, '-', and max separately fixes it to a clean "8-19".
 */
static void draw_native_range(Context *ctx, float right_x, float y, uint32_t z_bits, uint32_t rgba, int min_v, int max_v) {
    char min_s[16], max_s[16];
    snprintf(min_s, sizeof(min_s), "%d", min_v);
    snprintf(max_s, sizeof(max_s), "%d", max_v);

    int w_min = measure_native_text(ctx, min_s);
    int w_max = measure_native_text(ctx, max_s);
    if (w_min <= 0 || w_max <= 0) {
        char fallback[24];
        snprintf(fallback, sizeof(fallback), "%d-%d", min_v, max_v);
        draw_native_text(ctx, true, right_x, y, z_bits, rgba, fallback);
        return;
    }

    float x_max  = right_x - (float)w_max;
    float x_dash = x_max - 6.0f;                 /* 4px dash stroke + 2px right air before max */
    float x_min  = x_dash - 1.0f - (float)w_min; /* 1px digit padding + 1px extra = 2px left air */

    draw_native_text(ctx, false, x_min,  y, z_bits, rgba, min_s);
    draw_native_text(ctx, false, x_dash, y, z_bits, rgba, "-");
    draw_native_text(ctx, false, x_max,  y, z_bits, rgba, max_s);
}

/*
 * Safely query Awakening's native Support Rank (0=None, 1=C, 2=B, 3=A, 4=S) via f_002DE238(u1, u2),
 * honoring Studio Tab 2's force_support_rank override (1=None..5=S) for fast playtesting!
 */
static uint8_t query_support_rank(Context *ctx, const Fe5eDebugConfig *cfg, uint32_t u1, uint32_t u2) {
    if (cfg && cfg->force_support_rank >= 1 && cfg->force_support_rank <= 5) {
        return (uint8_t)(cfg->force_support_rank - 1);
    }
    if (!ctx || u1 < 0x00100000u || u2 < 0x00100000u) return 0u;

    uint32_t orig_sp = ctx->r[13];
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 200000;
    ctx->exit   = EXIT_NONE;
    ctx->r[0]   = u1;
    ctx->r[1]   = u2;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x002DE238u;
    f_002DE238(ctx);
    uint32_t rank = ctx->r[0];

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = orig_sp; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;

    return (rank <= 4u) ? (uint8_t)rank : 0u;
}

static const char *support_rank_str(uint8_t rank) {
    static const char *k[5] = { "None", "C", "B", "A", "S" };
    return (rank <= 4u) ? k[rank] : "None";
}

/* Read raw base+personal effective stats[0..7] for any Unit* */
/*
 * Resolve canonical 5e weapon_id (1..197) from a live Awakening ItemData* pointer.
 * Forged weapons live in IID_REFINE_* slots (>= 198, e.g. 202), which sit outside
 * g_fe5e_weapon_defaults[198] but preserve the base weapon's MIID_H_* help key pointer
 * at ItemData+0x10. Resolving via fe5e_find_weapon_by_hkey() ensures forged weapons keep
 * their exact 5e dice, damage type, Finesse/Crit properties, and Save Spell type everywhere!
 */
static uint16_t resolve_weapon_id_from_item_ptr(Context *ctx, uint32_t item_ptr, uint16_t raw_id) {
    if (item_ptr >= 0x00100000u) {
        uint8_t id_lo = 0u, id_hi = 0u;
        if (safe_read8(ctx, item_ptr + 0x14u, &id_lo) &&
            safe_read8(ctx, item_ptr + 0x15u, &id_hi)) {
            uint16_t table_id = (uint16_t)(id_lo | ((uint16_t)id_hi << 8));
            if (table_id > 0u) raw_id = table_id;
        }
        if (!fe5e_weapon_lookup(raw_id).valid) {
            uint32_t hkey_ptr = 0u;
            if (safe_read32(ctx, item_ptr + 0x10u, &hkey_ptr) && hkey_ptr >= 0x00100000u) {
                char hkey_buf[64];
                uint32_t klen = 0u;
                while (klen < sizeof(hkey_buf) - 1u) {
                    uint8_t c = 0u;
                    if (!safe_read8(ctx, hkey_ptr + klen, &c)) break;
                    hkey_buf[klen] = (char)c;
                    if (c == 0u) break;
                    klen++;
                }
                hkey_buf[sizeof(hkey_buf) - 1u] = '\0';
                const Fe5eWeaponHelpKey *hk = fe5e_find_weapon_by_hkey(hkey_buf);
                if (hk != NULL && hk->item_id > 0u) {
                    return hk->item_id;
                }
            }
        }
    }
    return raw_id;
}

/*
 * Populate a Fe5eUnitSnapshot's weapon fields from a live Awakening ItemData* pointer.
 * Resolves forged weapons (IID_REFINE_* >= 198) back to their base weapon_id via MIID_H_*,
 * extracts exact Mt/Hit/Crit forge pips against the base ItemData entry, and stores base
 * weapon_might/hit/crit so enchantment and crit-threshold checks never double-count forges!
 */
static uint8_t read_effective_weapon_wexp(Context *ctx, uint32_t unit_ptr, uint8_t wtype) {
    if (unit_ptr < 0x00100000u || wtype >= 6u) return 0u;
    uint8_t bonus_wexp = 0u;
    safe_read8(ctx, unit_ptr + 0xBEu + (uint32_t)wtype, &bonus_wexp);
    uint32_t job_ptr = 0u;
    uint8_t  base_wexp = 0u;
    if (safe_read32(ctx, unit_ptr + 0x68u, &job_ptr) && job_ptr >= 0x00100000u &&
        safe_read8(ctx, job_ptr + 0x54u + (uint32_t)wtype, &base_wexp)) {
        if (base_wexp == 0u) return 0u;
        uint32_t total = (uint32_t)base_wexp + (uint32_t)bonus_wexp;
        return (total > 255u) ? 255u : (uint8_t)total;
    }
    return bonus_wexp;
}

static void populate_snapshot_weapon_from_item_ptr(
    Context *ctx,
    uint32_t item_ptr,
    uint16_t raw_id,
    Fe5eUnitSnapshot *snap
) {
    if (!ctx || !snap || item_ptr < 0x00100000u) return;
    uint16_t base_id = resolve_weapon_id_from_item_ptr(ctx, item_ptr, raw_id);
    snap->weapon_id = base_id;
    safe_read8(ctx, item_ptr + 0x18u, &snap->weapon_type);
    safe_read8(ctx, item_ptr + 0x1Cu, &snap->weapon_wexp);
    safe_read8(ctx, item_ptr + 0x20u, &snap->weapon_might);
    safe_read8(ctx, item_ptr + 0x21u, &snap->weapon_hit);
    safe_read8(ctx, item_ptr + 0x22u, &snap->weapon_crit);
    safe_read8(ctx, item_ptr + 0x30u, &snap->weapon_eff_mask);
    snap->forge_mt_pips   = 0u;
    snap->forge_hit_pips  = 0u;
    snap->forge_crit_pips = 0u;

    /* Compare forged ItemData against its base ItemData entry to extract exact 0..5 forge pips */
    uint32_t tbl_ptr_addr = 0u, item_table = 0u;
    if (base_id > 0u && base_id < 198u &&
        safe_read32(ctx, 0x002F55ACu, &tbl_ptr_addr) && tbl_ptr_addr >= 0x00100000u &&
        safe_read32(ctx, tbl_ptr_addr, &item_table) && item_table >= 0x00100000u) {
        uint32_t base_ptr = item_table + (uint32_t)base_id * 0x38u;
        if (base_ptr != item_ptr) {
            uint8_t b_mt = snap->weapon_might, b_hit = snap->weapon_hit, b_crit = snap->weapon_crit;
            safe_read8(ctx, base_ptr + 0x20u, &b_mt);
            safe_read8(ctx, base_ptr + 0x21u, &b_hit);
            safe_read8(ctx, base_ptr + 0x22u, &b_crit);
            if (snap->weapon_might > b_mt) {
                uint8_t dm = (uint8_t)(snap->weapon_might - b_mt);
                snap->forge_mt_pips = (dm > 5u) ? 5u : dm;
            }
            if (snap->weapon_hit > b_hit) {
                uint8_t dh = (uint8_t)((snap->weapon_hit - b_hit + 2u) / 5u);
                snap->forge_hit_pips = (dh > 5u) ? 5u : dh;
            }
            if (snap->weapon_crit > b_crit) {
                uint8_t dc = (uint8_t)((snap->weapon_crit - b_crit + 1u) / 3u);
                snap->forge_crit_pips = (dc > 5u) ? 5u : dc;
            }
            /* Store base weapon stats so enchant/crit thresholds never double-count forged deltas */
            snap->weapon_might = b_mt;
            snap->weapon_hit   = b_hit;
            snap->weapon_crit  = b_crit;
        }
    }
}

static void read_unit_base_stats(Context *ctx, uint32_t unit_ptr, uint8_t out[8], uint32_t *out_jp) {
    uint32_t pp = 0, jp = 0;
    safe_read32(ctx, unit_ptr + 0x64u, &pp);
    safe_read32(ctx, unit_ptr + 0x68u, &jp);
    if (out_jp) *out_jp = jp;
    for (uint32_t i = 0; i < 8; ++i) {
        uint8_t pb = 0, jb = 0, ud = 0;
        if (pp) safe_read8(ctx, pp + 0x1Cu + i, &pb);
        if (jp) safe_read8(ctx, jp + 0x18u + i, &jb);
        safe_read8(ctx, unit_ptr + 0x84u + i, &ud);
        int32_t eff = (int32_t)(int8_t)pb + (int32_t)(int8_t)jb + (int32_t)(int8_t)ud
                    + (int32_t)fe5e_throw_global_tonic_bonus(unit_ptr, (uint8_t)i);
        if (eff < 0) eff = 0;
        if (eff > 99) eff = 99;
        out[i] = (uint8_t)eff;
    }
}

/* ============================================================================
 * BattleSide + Unit Snapshot Extraction (verified effective stat formula)
 * ============================================================================ */

typedef struct GuestBattleSide {
    bool     valid;
    uint32_t side_ptr;
    uint32_t unit_ptr;
    uint32_t item_ptr;
    uint32_t terrain_ptr;
    uint32_t flags;
    int32_t  atk;
    int32_t  def;
    int32_t  hit;
    int32_t  avo;
    int32_t  crit;
    int32_t  ddg;
    Fe5eUnitSnapshot snap;
} GuestBattleSide;

static GuestBattleSide read_battle_side(Context *ctx, uint32_t side_ptr) {
    GuestBattleSide s;
    memset(&s, 0, sizeof(s));
    s.side_ptr = side_ptr;
    s.snap.weapon_type = 0xFFu; /* Unarmed sentinel so unarmed defenders don't match 0=Sword! */

    uint32_t u32 = 0;
    if (!safe_read32(ctx, side_ptr + 0x00u, &s.unit_ptr)) return s;
    safe_read32(ctx, side_ptr + 0x0Cu, &s.item_ptr);
    safe_read32(ctx, side_ptr + 0x18u, &s.terrain_ptr);
    safe_read32(ctx, side_ptr + 0x1Cu, &s.flags);
    if (safe_read32(ctx, side_ptr + 0x30u, &u32)) s.atk  = (int32_t)u32;
    if (safe_read32(ctx, side_ptr + 0x34u, &u32)) s.def  = (int32_t)u32;
    if (safe_read32(ctx, side_ptr + 0x38u, &u32)) s.hit  = (int32_t)u32;
    if (safe_read32(ctx, side_ptr + 0x3Cu, &u32)) s.avo  = (int32_t)u32;
    if (safe_read32(ctx, side_ptr + 0x40u, &u32)) s.crit = (int32_t)u32;
    if (safe_read32(ctx, side_ptr + 0x44u, &u32)) s.ddg  = (int32_t)u32;

    if (s.unit_ptr != 0) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t jp = 0;
        uint8_t stats[8] = {0};
        read_unit_base_stats(ctx, s.unit_ptr, stats, &jp);

        /*
         * Slice 1.5b: Live Pair-Up Detection (Unit+0x70 = Pair-Up Partner, Unit+0x94 & 0x02 = Pair Lead).
         * Strictly applies ONLY when physically Paired Up (NOT adjacent allies!).
         * Adds Awakening's exact Pair-Up stat bonuses (verified at f_002B2C8C: partner stat tier +
         * partner JobData+0x38 + support bonus) so Awakening's stat-buff DNA feeds directly into 5e AC & Atk!
         */
        uint32_t u_flags = 0, pair_ptr = 0;
        safe_read32(ctx, s.unit_ptr + 0x94u, &u_flags);
        safe_read32(ctx, s.unit_ptr + 0x70u, &pair_ptr);
        if ((u_flags & 0x02u) != 0 && pair_ptr >= 0x00100000u) {
            uint8_t p_stats[8] = {0};
            uint32_t p_jp = 0;
            read_unit_base_stats(ctx, pair_ptr, p_stats, &p_jp);
            uint8_t sup_rank = query_support_rank(ctx, cfg, s.unit_ptr, pair_ptr);

            /* Awakening Pair-Up stat boosts for STR..RES (indices 1..7) */
            for (uint32_t i = 1; i < 8; ++i) {
                int32_t tier = (p_stats[i] >= 30u) ? 3 : (p_stats[i] >= 20u) ? 2 : (p_stats[i] >= 10u) ? 1 : 0;
                int32_t jb = 0;
                if (p_jp) {
                    uint8_t jb_raw = 0;
                    if (safe_read8(ctx, p_jp + 0x38u + i, &jb_raw)) {
                        jb = (int32_t)(int8_t)jb_raw;
                    }
                }
                int32_t bonus = tier + jb + ((jb != 0) ? (int32_t)((sup_rank + 1u) / 2u) : 0);
                int32_t total = (int32_t)stats[i] + bonus;
                if (total < 0)  total = 0;
                if (total > 99) total = 99;
                stats[i] = (uint8_t)total;
            }

            if (cfg && cfg->enable_5e_pairup) {
                int pjidx = fe5e_job_ptr_to_idx(ctx, p_jp);
                s.snap.pair_active       = true;
                s.snap.pair_job_idx      = (pjidx >= 0) ? (uint8_t)pjidx : 0u;
                s.snap.pair_support_rank = sup_rank;
            }
        }

        s.snap.hp_max  = stats[0];
        s.snap.fe_str  = stats[1];
        s.snap.fe_mag  = stats[2];
        s.snap.fe_skl  = stats[3];
        s.snap.fe_spd  = stats[4];
        s.snap.fe_lck  = stats[5];
        s.snap.fe_def  = stats[6];
        s.snap.fe_res  = stats[7];
        s.snap.is_downed = fe5e_downed_is_downed(s.unit_ptr);
        int jidx = fe5e_job_ptr_to_idx(ctx, jp);
        s.snap.class_id = (jidx >= 0) ? (uint8_t)jidx : 0u;
        s.snap.is_promoted = fe5e_job_is_promoted(s.snap.class_id) ? 1u : 0u;
        if (jp) {
            safe_read8(ctx, jp + 0x5Au, &s.snap.unit_type_mask);
        }
        /* Awakening tags all Risen (Ch.1/2/13/Skirmishes/Risen Chiefs) with PersonData + 0x44 == 9 (Risen Army in RAM!) */
        uint32_t pp = 0;
        if (safe_read32(ctx, s.unit_ptr + 0x64u, &pp) && pp >= 0x00100000u) {
            uint8_t army_id = 0;
            if (safe_read8(ctx, pp + 0x44u, &army_id) && army_id == 9u) {
                s.snap.unit_type_mask |= FE5E_EFF_MONSTER;
            }
        }
        safe_read8(ctx, s.unit_ptr + 0x8Du, &s.snap.level);
        if (s.snap.level == 0) s.snap.level = 1;
        safe_read8(ctx, s.unit_ptr + 0x8Fu, &s.snap.hp_current);
        s.snap.is_magic = (s.flags & 0x02u) != 0;

        /* Terrain Cover -> 5e AC bonus (+2 Half Cover for Forest, up to +5 Three-Quarters Cover) */
        if (s.terrain_ptr != 0) {
            uint32_t tdef_ptr = 0;
            uint8_t tdef_raw = 0;
            if (safe_read32(ctx, s.terrain_ptr + 0x08u, &tdef_ptr) &&
                safe_read8(ctx, tdef_ptr, &tdef_raw)) {
                int32_t tdef = (int32_t)(int8_t)tdef_raw;
                if (tdef > 0) {
                    int32_t ac_cover = tdef * 2;
                    if (ac_cover > 5) ac_cover = 5;
                    s.snap.terrain_ac_bonus = (int8_t)ac_cover;
                }
            }
        }

        /* Verified ItemData offsets from GameData.bin.lz (resolves forged IID_REFINE_* slots & forge pips) */
        if (s.item_ptr != 0) {
            populate_snapshot_weapon_from_item_ptr(ctx, s.item_ptr, 0u, &s.snap);
            if (s.snap.weapon_type < 6u) {
                s.snap.unit_weapon_wexp = read_effective_weapon_wexp(ctx, s.unit_ptr, s.snap.weapon_type);
            }
        } else {
            s.snap.weapon_might = 5;
        }
    }

    s.valid = true;
    return s;
}

static bool side_can_attack(const GuestBattleSide *atk, const GuestBattleSide *def) {
    return atk->valid && def->valid && atk->item_ptr != 0 && ((atk->flags & 0x04u) == 0);
}

extern bool fe5e_reactions_is_attack_threatened(
    Context *ctx,
    uint32_t atk_unit_ptr,
    uint32_t def_unit_ptr,
    uint8_t atk_weapon_type
);

static Fe5eMatchupModifiers resolve_matchup_mods(
    const Fe5eDebugConfig *cfg,
    const Fe5eUnitSnapshot *atk,
    const Fe5eUnitSnapshot *def
) {
    Fe5eWtMode wt_mode = (cfg->weapon_triangle_mode >= 0 && cfg->weapon_triangle_mode <= 2)
                       ? (Fe5eWtMode)cfg->weapon_triangle_mode
                       : FE5E_WT_ADV_DIS;
    return fe5e_compute_matchup_modifiers(
        atk, def, cfg->enable_5e_advantage != 0, wt_mode, cfg->force_roll_mode
    );
}

static bool read_unit_pos_for_combat(Context *ctx, uint32_t unit_ptr, float *out_wx, float *out_wz) {
    if (unit_ptr < 0x00100000u) return false;
    if (fe5e_free_move_get_unit_world_pos(ctx, unit_ptr, out_wx, out_wz)) {
        return true;
    }
    uint8_t ux = 0u, uz = 0u;
    if (!safe_read8(ctx, unit_ptr + 0x90u, &ux) || !safe_read8(ctx, unit_ptr + 0x91u, &uz)) {
        return false;
    }
    if (out_wx) *out_wx = (float)(int8_t)ux + 0.5f;
    if (out_wz) *out_wz = (float)(int8_t)uz + 0.5f;
    return true;
}

#define FE_COMBAT_UNIT_POOL_PTR_ADDR 0x004D1104u

static bool fill_ring_aura_unit(
    Context *ctx,
    uint32_t unit_ptr,
    float wx,
    float wz,
    Fe5eRingAuraUnit *out
) {
    if (!out || unit_ptr < 0x00100000u) return false;
    uint32_t force_ptr = 0u;
    uint8_t fac = 0u;
    if (!safe_read32(ctx, unit_ptr + 0x6Cu, &force_ptr) || force_ptr < 0x00100000u) return false;
    if (!safe_read8(ctx, force_ptr + 0x08u, &fac) || fac >= 3u) return false;
    out->unit_ptr = unit_ptr;
    out->faction  = fac;
    out->wx       = wx;
    out->wz       = wz;
    for (int i = 0; i < 5; ++i) {
        uint8_t lo = 0u, hi = 0u;
        uint32_t addr = unit_ptr + 0xB4u + (uint32_t)(i * 2);
        safe_read8(ctx, addr, &lo);
        safe_read8(ctx, addr + 1u, &hi);
        out->skills[i] = (uint16_t)lo | ((uint16_t)hi << 8);
    }
    return true;
}

static int collect_live_ring_aura_units(Context *ctx, Fe5eRingAuraUnit *out_arr, int max_units) {
    if (!out_arr || max_units <= 0) return 0;
    uint32_t pool_base = 0u;
    if (!safe_read32(ctx, FE_COMBAT_UNIT_POOL_PTR_ADDR, &pool_base) || pool_base < 0x00100000u) {
        return 0;
    }
    int count = 0;
    for (uint32_t fac = 0u; fac < 3u && count < max_units; ++fac) {
        uint32_t u = 0u;
        if (!safe_read32(ctx, pool_base + fac * 0x0Cu, &u)) continue;
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 128 && count < max_units) {
            uint32_t fl = 0u;
            uint8_t hp = 0u;
            safe_read32(ctx, u + 0x94u, &fl);
            safe_read8(ctx, u + 0x8Fu, &hp);
            if (hp > 0u && (fl & (0xC0u | 0x20u | 0x08u)) == 0u && !fe5e_downed_is_downed(u)) {
                uint32_t pos_u = u;
                if ((fl & 0x04u) != 0u) {
                    /* Stowed Pair-Up backline partner: inherit Lead's continuous position */
                    uint32_t lead = 0u;
                    safe_read32(ctx, u + 0x70u, &lead);
                    uint32_t lfl = 0u;
                    uint8_t lhp = 0u;
                    if (lead >= 0x00100000u &&
                        safe_read32(ctx, lead + 0x94u, &lfl) &&
                        safe_read8(ctx, lead + 0x8Fu, &lhp) &&
                        lhp > 0u && (lfl & (0xC0u | 0x20u | 0x08u | 0x04u)) == 0u) {
                        pos_u = lead;
                    } else {
                        pos_u = 0u;
                    }
                }
                if (pos_u >= 0x00100000u) {
                    float wx = 0.0f, wz = 0.0f;
                    if (read_unit_pos_for_combat(ctx, pos_u, &wx, &wz)) {
                        if (fill_ring_aura_unit(ctx, u, wx, wz, &out_arr[count])) {
                            count++;
                        }
                    }
                }
            }
            uint32_t next_u = 0u;
            if (!safe_read32(ctx, u + 0x0Cu, &next_u)) break;
            u = next_u;
        }
    }
    return count;
}

static void read_unit_equipped_skills(Context *ctx, uint32_t unit_ptr, uint16_t out[5]) {
    for (int i = 0; i < 5; ++i) {
        out[i] = 0u;
        if (unit_ptr < 0x00100000u) continue;
        uint8_t lo = 0u, hi = 0u;
        uint32_t addr = unit_ptr + 0xB4u + (uint32_t)(i * 2);
        safe_read8(ctx, addr, &lo);
        safe_read8(ctx, addr + 1u, &hi);
        out[i] = (uint16_t)lo | ((uint16_t)hi << 8);
    }
}

static uint8_t snapshot_eff_level(const Fe5eUnitSnapshot *snap) {
    if (!snap) return 1u;
    bool promoted = (snap->is_promoted != 0u) || fe5e_job_is_promoted(snap->class_id);
    uint32_t lv = (uint32_t)snap->level + (promoted ? 20u : 0u);
    return (lv > 255u) ? 255u : (uint8_t)lv;
}

static void apply_standalone_auras_and_skills(Context *ctx, uint32_t unit_ptr, Fe5eUnitSnapshot *snap) {
    if (!snap || unit_ptr < 0x00100000u) return;
    snap->aura_atk_mod         = 0;
    snap->aura_ac_mod          = 0;
    snap->aura_crit_bonus      = 0u;
    snap->skill_atk_mod        = 0;
    snap->skill_ac_mod         = 0;
    snap->skill_dmg_mod        = 0;
    snap->skill_crit_bonus     = 0u;
    snap->skill_dmg_dice_count = 0u;
    snap->skill_dmg_dice_sides = 0u;
    snap->skill_adv_breaker    = false;
    snap->skill_dis_breaker    = false;

    int8_t indoor_state = fe5e_initiative_get_indoor_state(ctx);

    /* Live Ring Auras for any unit actively deployed on the chapter map (Player, Ally, or Enemy) */
    if (indoor_state >= 0) {
        uint32_t u_flags = 0u;
        uint8_t u_hp = 0u;
        safe_read32(ctx, unit_ptr + 0x94u, &u_flags);
        safe_read8(ctx, unit_ptr + 0x8Fu, &u_hp);
        if (u_hp > 0u && (u_flags & 0x20u) == 0u) {
            float ux = 0.0f, uz = 0.0f;
            if (read_unit_pos_for_combat(ctx, unit_ptr, &ux, &uz) &&
                ux >= 0.0f && ux < 64.0f && uz >= 0.0f && uz < 64.0f) {
                Fe5eRingAuraUnit pool_units[96];
                int n_units = collect_live_ring_aura_units(ctx, pool_units, 96);
                Fe5eRingAuraUnit self_u;
                if (n_units > 0 && fill_ring_aura_unit(ctx, unit_ptr, ux, uz, &self_u)) {
                    Fe5eRingAuraBonuses ab = fe5e_compute_ring_auras(&self_u, pool_units, n_units);
                    snap->aura_atk_mod    = ab.atk_mod;
                    snap->aura_ac_mod     = ab.ac_mod;
                    snap->aura_crit_bonus = ab.crit_bonus;
                }
            }
        }
    }

    /* Live 5e Combat Passive Skills (unconditional / round / HP / map / Faire / Gamble / Zeal / Wrath) */
    Fe5ePassiveSkillContext sc;
    memset(&sc, 0, sizeof(sc));
    read_unit_equipped_skills(ctx, unit_ptr, sc.skills);
    sc.weapon_type     = snap->weapon_type;
    sc.hp_current      = snap->hp_current;
    sc.hp_max          = snap->hp_max;
    sc.eff_level       = snapshot_eff_level(snap);
    sc.round           = fe5e_initiative_get_round();
    sc.indoor_state    = indoor_state;
    sc.in_combat       = false;
    sc.has_foe         = false;
    sc.foe_weapon_type = 0xFFu;

    Fe5ePassiveSkillBonuses sb = fe5e_compute_passive_skills(&sc);
    snap->skill_atk_mod        = sb.atk_mod;
    snap->skill_ac_mod         = sb.ac_mod;
    snap->skill_dmg_mod        = sb.dmg_mod;
    snap->skill_crit_bonus     = sb.crit_bonus;
    snap->skill_dmg_dice_count = sb.dmg_dice_count;
    snap->skill_dmg_dice_sides = sb.dmg_dice_sides;
}

static void apply_bg3_positional_mods(
    Context *ctx,
    const Fe5eDebugConfig *cfg,
    GuestBattleSide *atk,
    GuestBattleSide *def
) {
    if (!atk || !def || !side_can_attack(atk, def)) return;

    /* Continuous World-Space Ring Auras (Solidarity/Charm/Demoiselle/Hex/Anathema/Tantivy/Focus) */
    atk->snap.aura_atk_mod    = 0;
    atk->snap.aura_ac_mod     = 0;
    atk->snap.aura_crit_bonus = 0u;
    def->snap.aura_atk_mod    = 0;
    def->snap.aura_ac_mod     = 0;
    def->snap.aura_crit_bonus = 0u;
    {
        float ax = 0.0f, az = 0.0f, dx = 0.0f, dz = 0.0f;
        bool has_a = read_unit_pos_for_combat(ctx, atk->unit_ptr, &ax, &az);
        bool has_d = read_unit_pos_for_combat(ctx, def->unit_ptr, &dx, &dz);
        if (has_a || has_d) {
            Fe5eRingAuraUnit pool_units[96];
            int n_units = collect_live_ring_aura_units(ctx, pool_units, 96);
            if (n_units > 0) {
                Fe5eRingAuraUnit self_u;
                if (has_a && fill_ring_aura_unit(ctx, atk->unit_ptr, ax, az, &self_u)) {
                    Fe5eRingAuraBonuses ab = fe5e_compute_ring_auras(&self_u, pool_units, n_units);
                    atk->snap.aura_atk_mod    = ab.atk_mod;
                    atk->snap.aura_ac_mod     = ab.ac_mod;
                    atk->snap.aura_crit_bonus = ab.crit_bonus;
                }
                if (has_d && fill_ring_aura_unit(ctx, def->unit_ptr, dx, dz, &self_u)) {
                    Fe5eRingAuraBonuses db = fe5e_compute_ring_auras(&self_u, pool_units, n_units);
                    def->snap.aura_atk_mod    = db.atk_mod;
                    def->snap.aura_ac_mod     = db.ac_mod;
                    def->snap.aura_crit_bonus = db.crit_bonus;
                }
            }
        }
    }

    /* 5e Combat Passive Skills (25 Awakening skills: Gamble, Faires, Breakers, Rhythm, Burn, Outdoor/Indoor, Patience/Prescience, Underdog, Zeal/Wrath) */
    {
        uint16_t atk_skills[5], def_skills[5];
        read_unit_equipped_skills(ctx, atk->unit_ptr, atk_skills);
        read_unit_equipped_skills(ctx, def->unit_ptr, def_skills);
        uint32_t round        = fe5e_initiative_get_round();
        int8_t   indoor_state = fe5e_initiative_get_indoor_state(ctx);
        uint8_t  atk_elv      = snapshot_eff_level(&atk->snap);
        uint8_t  def_elv      = snapshot_eff_level(&def->snap);
        /* In Awakening BattleInfo, side 0 (lower addr) is always the initiator, side 1 is defender */
        bool atk_initiating   = (atk->side_ptr < def->side_ptr);

        Fe5ePassiveSkillContext asc;
        memset(&asc, 0, sizeof(asc));
        memcpy(asc.skills, atk_skills, sizeof(asc.skills));
        memcpy(asc.foe_skills, def_skills, sizeof(asc.foe_skills));
        asc.weapon_type     = atk->snap.weapon_type;
        asc.hp_current      = atk->snap.hp_current;
        asc.hp_max          = atk->snap.hp_max;
        asc.eff_level       = atk_elv;
        asc.round           = round;
        asc.indoor_state    = indoor_state;
        asc.in_combat       = true;
        asc.is_initiating   = atk_initiating;
        asc.has_foe         = true;
        asc.foe_weapon_type = def->snap.weapon_type;
        asc.foe_eff_level   = def_elv;

        Fe5ePassiveSkillBonuses asb = fe5e_compute_passive_skills(&asc);
        atk->snap.skill_atk_mod        = asb.atk_mod;
        atk->snap.skill_ac_mod         = asb.ac_mod;
        atk->snap.skill_dmg_mod        = asb.dmg_mod;
        atk->snap.skill_crit_bonus     = asb.crit_bonus;
        atk->snap.skill_dmg_dice_count = asb.dmg_dice_count;
        atk->snap.skill_dmg_dice_sides = asb.dmg_dice_sides;
        atk->snap.skill_adv_breaker    = asb.adv_breaker;
        atk->snap.skill_dis_breaker    = asb.dis_breaker;

        Fe5ePassiveSkillContext dsc;
        memset(&dsc, 0, sizeof(dsc));
        memcpy(dsc.skills, def_skills, sizeof(dsc.skills));
        memcpy(dsc.foe_skills, atk_skills, sizeof(dsc.foe_skills));
        dsc.weapon_type     = def->snap.weapon_type;
        dsc.hp_current      = def->snap.hp_current;
        dsc.hp_max          = def->snap.hp_max;
        dsc.eff_level       = def_elv;
        dsc.round           = round;
        dsc.indoor_state    = indoor_state;
        dsc.in_combat       = true;
        dsc.is_initiating   = !atk_initiating;
        dsc.has_foe         = true;
        dsc.foe_weapon_type = atk->snap.weapon_type;
        dsc.foe_eff_level   = atk_elv;

        Fe5ePassiveSkillBonuses dsb = fe5e_compute_passive_skills(&dsc);
        def->snap.skill_atk_mod        = dsb.atk_mod;
        def->snap.skill_ac_mod         = dsb.ac_mod;
        def->snap.skill_dmg_mod        = dsb.dmg_mod;
        def->snap.skill_crit_bonus     = dsb.crit_bonus;
        def->snap.skill_dmg_dice_count = dsb.dmg_dice_count;
        def->snap.skill_dmg_dice_sides = dsb.dmg_dice_sides;
        def->snap.skill_adv_breaker    = dsb.adv_breaker;
        def->snap.skill_dis_breaker    = dsb.dis_breaker;
    }

    if (fe5e_reactions_is_oa_battle_active()) {
        /* Opportunity Attacks are unconditionally melee reaction swings at 1.50u reach:
         * never apply ranged Threatened DIS or ranged High/Low Ground elevation mods. */
        atk->snap.is_threatened_ranged = false;
        atk->snap.elevation_atk_mod = 0;
        return;
    }
    atk->snap.is_threatened_ranged = fe5e_reactions_is_attack_threatened(
        ctx, atk->unit_ptr, def->unit_ptr, atk->snap.weapon_type
    );
    atk->snap.elevation_atk_mod = 0;
    if (cfg && cfg->enable_5e_high_ground &&
        fe5e_weapon_save_type(atk->snap.weapon_id) == FE5E_SAVE_NONE) {
        float ax = 0.0f, az = 0.0f, dx = 0.0f, dz = 0.0f;
        if (read_unit_pos_for_combat(ctx, atk->unit_ptr, &ax, &az) &&
            read_unit_pos_for_combat(ctx, def->unit_ptr, &dx, &dz)) {
            bool is_ranged = fe5e_reactions_is_ranged_attack(atk->snap.weapon_type, ax, az, dx, dz);
            if (is_ranged) {
                float ay = fe5e_free_move_sample_ground_y(ctx, ax, az);
                float dy = fe5e_free_move_sample_ground_y(ctx, dx, dz);
                atk->snap.elevation_atk_mod = fe5e_compute_elevation_mod(ay, dy, true);
            }
        }
    }
}

/* Called by patched code067.c to skip vanilla FE's 3x crit multiplier when Slice 1.3 is active */
int fe5e_skip_vanilla_crit_triple(void) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    return (cfg && cfg->enable_5e_damage_rolls) ? 1 : 0;
}

static const char *roll_mode_str(Fe5eRollMode m) {
    if (m == FE5E_ROLL_ADVANTAGE)    return "ADV";
    if (m == FE5E_ROLL_DISADVANTAGE) return "DIS";
    return "NORM";
}

static const char *affinity_str(Fe5eDmgAffinity a) {
    if (a == FE5E_AFFINITY_VULNERABLE) return "VULN";
    if (a == FE5E_AFFINITY_RESISTANT)  return "RES";
    return "NORM";
}

/* ============================================================================
 * Per-Strike 5e 1d20 State (Slice 1.2)
 * ============================================================================ */

typedef struct Active5eStrike {
    bool             active;
    bool             has_sides;
    bool             rolled;
    bool             heavy_deflect; /* Non-Nat-1 miss vs Heavy Armor -> plays 0-dmg Clang/Tink animation! */
    bool             is_dual_guard;
    bool             downed_clamped; /* Lethal hit clamped to 1 HP proxy internally; patch visual event to raw dmg & 0 HP! */
    int32_t          downed_raw_dmg;
    uint32_t         skill_id;
    uint32_t         side_idx;
    uint32_t         calc_ptr;
    int32_t          def_calc_hp;
    GuestBattleSide  atk;
    GuestBattleSide  def;
    Fe5eAttackResult res;
} Active5eStrike;

static Active5eStrike g_strike;
static uint32_t       g_downed_calc_ptr           = 0u;
static uint32_t       g_downed_calc_unit          = 0u;
static uint32_t       g_pending_downed_toast_unit = 0u;
static Fe5eRng        g_5e_rng;
static bool           g_5e_rng_ready = false;

static void ensure_5e_rng_seeded(uint32_t entropy) {
    if (!g_5e_rng_ready) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        uint32_t seed = (uint32_t)ts.tv_nsec ^ ((uint32_t)ts.tv_sec * 2654435761u) ^ (entropy * 40503u) ^ 0x5E20D20u;
        fe5e_rng_seed(&g_5e_rng, seed);
        g_5e_rng_ready = true;
    }
}

static void execute_strike_5e_roll(const Fe5eDebugConfig *cfg, uint32_t entropy) {
    if (g_strike.rolled || !g_strike.active || !g_strike.has_sides || g_strike.is_dual_guard) {
        return;
    }
    ensure_5e_rng_seeded(entropy);
    Fe5eMatchupModifiers mods = resolve_matchup_mods(cfg, &g_strike.atk.snap, &g_strike.def.snap);
    uint8_t forced = (cfg->force_d20 >= 1 && cfg->force_d20 <= 20) ? (uint8_t)cfg->force_d20 : 0u;
    g_strike.res = fe5e_resolve_attack_with_mods(
        &g_5e_rng, &g_strike.atk.snap, &g_strike.def.snap,
        &mods, FE5E_CRIT_NAT_ROLL, forced
    );
    g_strike.rolled = true;

    /*
     * Heavy Armor visual polish: when a non-Nat-1 roll fails to beat a Heavy Armor
     * unit's AC (and no offensive proc skill like Lethality is active), drive Awakening
     * down the Hit(0 damage) path so it plays the metallic CLANG / "No Damage!" deflect
     * animation instead of making a 400-lb General do a nimble dodge backflip!
     */
    Fe5eArmorTier def_tier = fe5e_job_armor_tier(g_strike.def.snap.class_id);
    g_strike.heavy_deflect = (!g_strike.res.is_save_spell &&
                              !g_strike.def.snap.is_downed &&
                              !g_strike.res.is_hit &&
                              !g_strike.res.is_fumble &&
                              def_tier == FE5E_ARMOR_HEAVY &&
                              g_strike.skill_id == 0u);

    const Fe5eAttackResult *r = &g_strike.res;
    const Fe5eDamageProfile *dp = &r->dmg_profile;
    const char *aff_note = (dp->affinity == FE5E_AFFINITY_VULNERABLE) ? " [2x VULN]"
                         : (dp->affinity == FE5E_AFFINITY_RESISTANT)  ? " [0.5x RES]"
                                                                      : "";

    if (r->is_save_spell) {
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E SAVE] Side%u | %s Save: 1d20(%u%s) %+d = %d vs DC %d => %s | Dmg=%d (%ud%u%s%+d%s)",
            g_strike.side_idx,
            fe5e_save_type_name(r->save_type),
            (unsigned)r->chosen_die, forced ? " FORCED" : "",
            (int)r->save_mod, r->total_roll, (int)r->save_dc,
            r->target_saved ? "SAVED (HALF DMG!)" : "FAILED (FULL DMG!)",
            r->damage, (unsigned)dp->base_dice.count, (unsigned)dp->base_dice.sides,
            dp->slayer_dice_count ? "+3d6" : "",
            (int)dp->base_dice.bonus, aff_note
        );
    } else {
        const char *outcome = r->is_fumble           ? "CRITICAL MISS! (NAT 1)"
                            : g_strike.heavy_deflect ? "CLANG! DEFLECTED BY HEAVY ARMOR (0 dmg)"
                            : r->is_crit             ? "CRITICAL HIT!"
                            : r->is_hit              ? "HIT"
                                                     : "MISS";

        uint8_t mult = r->is_crit ? 2u : 1u;
        if (r->mode == FE5E_ROLL_NORMAL) {
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E D20] Side%u | 1d20(%s%u%s) %+d = %d vs AC %d [%s] => %s | Dmg=%d (%ud%u%s%+d%s)",
                g_strike.side_idx,
                r->lucky_reroll ? "1->LUCK:" : "",
                (unsigned)r->chosen_die, forced ? " FORCED" : "",
                r->attack_bonus, r->total_roll, r->target_ac,
                fe5e_armor_tier_name(def_tier), outcome,
                r->damage, (unsigned)(dp->base_dice.count * mult), (unsigned)dp->base_dice.sides,
                dp->slayer_dice_count ? (r->is_crit ? "+6d6" : "+3d6") : "",
                (int)dp->base_dice.bonus, aff_note
            );
        } else {
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E D20] Side%u | 2d20[%s](%u,%u -> %s%u%s) %+d = %d vs AC %d [%s] => %s | Dmg=%d (%ud%u%s%+d%s)",
                g_strike.side_idx,
                roll_mode_str(r->mode), (unsigned)r->die1, (unsigned)r->die2,
                r->lucky_reroll ? "LUCK:" : "",
                (unsigned)r->chosen_die, forced ? " FORCED" : "",
                r->attack_bonus, r->total_roll, r->target_ac,
                fe5e_armor_tier_name(def_tier), outcome,
                r->damage, (unsigned)(dp->base_dice.count * mult), (unsigned)dp->base_dice.sides,
                dp->slayer_dice_count ? (r->is_crit ? "+6d6" : "+3d6") : "",
                (int)dp->base_dice.bonus, aff_note
            );
        }
    }

    uint8_t jmult = r->is_crit ? 2u : 1u;
    fe5e_trace_json(
        FE5E_CAT_COMBAT, "attack_roll_5e",
        "\"side\":%u,\"atk_unit\":\"0x%08X\",\"def_unit\":\"0x%08X\","
        "\"is_save_spell\":%d,\"save_type\":\"%s\",\"save_dc\":%d,\"save_mod\":%d,\"target_saved\":%d,\"affinity\":\"%s\","
        "\"mode\":\"%s\",\"die1\":%u,\"die2\":%u,\"chosen_die\":%u,\"forced\":%d,"
        "\"lucky_reroll\":%d,\"heavy_deflect\":%d,\"armor\":\"%s\","
        "\"wpn_ench\":%d,\"rank_atk\":%d,\"rank_dmg\":%d,\"armor_pierce\":%d,"
        "\"eff_adv\":%d,\"wt_dir\":%d,\"wt_atk_mod\":%d,\"elev_mod\":%d,\"threatened\":%d,\"bless_die\":%u,\"bless_roll\":%u,\"canceled\":%d,\"slayer_dice\":%u,\"crit_thr\":%u,"
        "\"pair_active\":%d,\"pair_role\":\"%s\",\"pair_rank\":\"%s\","
        "\"attack_bonus\":%d,\"total\":%d,\"target_ac\":%d,"
        "\"dmg_5e_active\":%d,\"damage\":%d,\"dmg_type\":\"%s\",\"used_dex\":%d,\"dice_count\":%u,\"dice_sides\":%u,\"dice_bonus\":%d,"
        "\"is_hit\":%d,\"is_crit\":%d,\"is_fumble\":%d",
        g_strike.side_idx, g_strike.atk.unit_ptr, g_strike.def.unit_ptr,
        r->is_save_spell ? 1 : 0, fe5e_save_type_name(r->save_type),
        (int)r->save_dc, (int)r->save_mod, r->target_saved ? 1 : 0, affinity_str(dp->affinity),
        roll_mode_str(r->mode), (unsigned)r->die1, (unsigned)r->die2,
        (unsigned)r->chosen_die, forced ? 1 : 0,
        r->lucky_reroll ? 1 : 0, g_strike.heavy_deflect ? 1 : 0,
        fe5e_armor_tier_name(def_tier),
        (int)r->weapon_ench_bonus, (int)r->rank_atk_bonus, (int)r->rank_dmg_bonus,
        (int)r->armor_pierce, r->effective_advantage ? 1 : 0,
        (int)r->wt_dir, (int)r->wt_atk_mod, (int)r->elev_atk_mod, mods.threatened_disadv ? 1 : 0, (unsigned)r->bless_die, (unsigned)r->bless_roll, r->canceled ? 1 : 0,
        (unsigned)(dp->slayer_dice_count * jmult), (unsigned)r->crit_threshold,
        g_strike.atk.snap.pair_active ? 1 : 0,
        g_strike.atk.snap.pair_active ? fe5e_partner_role_name(fe5e_partner_role(g_strike.atk.snap.pair_job_idx)) : "None",
        g_strike.atk.snap.pair_active ? support_rank_str(g_strike.atk.snap.pair_support_rank) : "None",
        r->attack_bonus, r->total_roll, r->target_ac,
        cfg->enable_5e_damage_rolls ? 1 : 0, r->damage,
        fe5e_damage_type_name(dp->damage_type), dp->used_dex ? 1 : 0,
        (unsigned)(dp->base_dice.count * jmult), (unsigned)dp->base_dice.sides, (int)dp->base_dice.bonus,
        r->is_hit ? 1 : 0, r->is_crit ? 1 : 0, r->is_fumble ? 1 : 0
    );
}

/* Simple forecast deduplication so 60 FPS forecast redraws don't flood the console */
static uint64_t g_last_hit_sig  = 0;
static uint64_t g_last_crit_sig = 0;
static uint64_t g_last_dmg_sig  = 0;

static uint64_t mix_sig(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    uint64_t h = 0xCBF29CE484222325ULL;
    uint32_t vals[4] = {a, b, c, d};
    for (int i = 0; i < 4; ++i) {
        h ^= (uint64_t)vals[i];
        h *= 0x100000001B3ULL;
    }
    return h;
}

/* ============================================================================
 * Hook 1: f_002B4CF0 — BattleCalc::GetHit(atk_side, def_side)
 * ============================================================================ */
void f_002B4CF0(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002B4CF0u);
    uint32_t atk_ptr = 0, def_ptr = 0, caller_lr = 0;
    if (is_entry) {
        fe5e_debug_poll();
        atk_ptr   = ctx->r[0];
        def_ptr   = ctx->r[1];
        caller_lr = ctx->r[14];
    }

    __orig_f_002B4CF0(ctx);

    if (!is_entry || ctx->exit != EXIT_NONE) return;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    int32_t vanilla_hit = (int32_t)ctx->r[0];
    bool in_strike_hit = (caller_lr == LR_SIMPLE_GET_HIT || caller_lr == LR_MAIN_GET_HIT);

    GuestBattleSide atk = read_battle_side(ctx, atk_ptr);
    GuestBattleSide def = read_battle_side(ctx, def_ptr);
    bool can_atk = side_can_attack(&atk, &def);
    if (can_atk) apply_bg3_positional_mods(ctx, cfg, &atk, &def);

    /* Capture exact attacker/defender snapshot for Slice 1.2 1d20 strike execution */
    if (in_strike_hit && g_strike.active) {
        g_strike.atk = atk;
        g_strike.def = def;
        g_strike.has_sides = can_atk;
    }

    Fe5eMatchupModifiers mods = resolve_matchup_mods(cfg, can_atk ? &atk.snap : NULL, can_atk ? &def.snap : NULL);
    Fe5eRollMode mode = mods.mode;
    int32_t atk_bonus = 0, target_ac = 10, wpn_ench = 0, armor_pierce = 0, rank_atk = 0;
    uint8_t hit_5e = (uint8_t)vanilla_hit;
    bool applied_5e = false;

    if (can_atk) {
        Fe5eSaveType st = fe5e_weapon_save_type(atk.snap.weapon_id);
        if (st != FE5E_SAVE_NONE) {
            int32_t save_dc  = fe5e_compute_spell_save_dc(&atk.snap);
            int32_t save_mod = fe5e_compute_save_mod(&def.snap, st);
            atk_bonus = save_mod;
            target_ac = save_dc;
            hit_5e    = fe5e_calc_save_fail_pct(save_dc, save_mod);
            if (in_strike_hit && g_strike.active) {
                /* Keep in [1..99] so Awakening always invokes our 5e roll hook (save-for-half always connects!) */
                ctx->r[0] = 50u;
                applied_5e = true;
            } else if (cfg->enable_5e_hit_forecast) {
                ctx->r[0] = (uint32_t)hit_5e;
                applied_5e = true;
            }
        } else {
            bool has_luck = fe5e_has_halfling_luck(atk.snap.fe_lck);
            Fe5ePairUpBonus pu = fe5e_compute_pairup_bonus(&atk.snap);
            uint8_t eff_match = mods.eff_mask;
            uint8_t req_wexp = fe5e_weapon_effective_req_wexp(atk.snap.weapon_id, atk.snap.weapon_wexp);
            wpn_ench     = fe5e_weapon_enchant_bonus(atk.snap.weapon_wexp, atk.snap.weapon_might);
            rank_atk     = fe5e_rank_atk_bonus_ex(atk.snap.unit_weapon_wexp, req_wexp);
            armor_pierce = fe5e_effective_ac_pierce(eff_match);
            atk_bonus    = fe5e_compute_effective_attack_bonus(&atk.snap, &def.snap) + (int32_t)mods.wt_atk_mod + (int32_t)mods.elev_atk_mod;
            target_ac    = def.snap.is_downed ? 0 : fe5e_compute_effective_ac(&atk.snap, &def.snap);
            hit_5e       = def.snap.is_downed
                         ? 100u
                         : fe5e_calc_hit_chance_pct_bless(atk_bonus, target_ac, mode, has_luck, pu.bless_die);

            /*
             * Slice 1.1: Override Battle Forecast Hit% with exact 5e (1d20 + AtkBonus >= AC) odds.
             * Also ensure GetHit returns [5..99] inside a Slice 1.2 strike so 0 < hit and !(100 < hit).
             */
            if (cfg->enable_5e_hit_forecast || (in_strike_hit && g_strike.active)) {
                ctx->r[0] = (uint32_t)hit_5e;
                applied_5e = true;
            }
        }
    }

    if (!cfg->trace_forecast && !cfg->shadow_5e) return;

    uint64_t sig = mix_sig(
        atk.unit_ptr, def.unit_ptr,
        (uint32_t)vanilla_hit ^ ((uint32_t)hit_5e << 8) ^ ((uint32_t)mode << 16),
        (uint32_t)((target_ac & 0xFF) ^ ((atk_bonus & 0xFF) << 8) ^ (applied_5e ? 0x10000u : 0u))
    );
    if (cfg->dedupe_forecast && fe5e_combat_scope_depth() == 0 && sig == g_last_hit_sig) {
        return;
    }
    g_last_hit_sig = sig;

    if (can_atk && (cfg->shadow_5e || applied_5e)) {
        const char *armor_name = fe5e_armor_tier_name(fe5e_job_armor_tier(def.snap.class_id));
        bool has_luck = fe5e_has_halfling_luck(atk.snap.fe_lck);
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_FORECAST,
            "GetHit [%s] | U1=0x%08X(Lv%u LCK%u%s) -> U2=0x%08X(%s DEF%u SPD%u Cover+%d) | "
            "5e: %+d vs AC %d (%s) => %u%% (Vanilla: %d%%)",
            applied_5e ? "5E ACTIVE" : "SHADOW",
            atk.unit_ptr, atk.snap.level, atk.snap.fe_lck, has_luck ? " LUCKY" : "",
            def.unit_ptr, armor_name, def.snap.fe_def, def.snap.fe_spd, (int)def.snap.terrain_ac_bonus,
            atk_bonus, target_ac, roll_mode_str(mode), hit_5e, vanilla_hit
        );
        fe5e_trace_json(
            FE5E_CAT_FORECAST, "get_hit",
            "\"active_5e\":%d,\"atk_unit\":\"0x%08X\",\"def_unit\":\"0x%08X\",\"vanilla_hit\":%d,"
            "\"fe5e_atk_bonus\":%d,\"fe5e_ac\":%d,\"fe5e_armor\":\"%s\",\"fe5e_lucky\":%d,"
            "\"wpn_ench\":%d,\"rank_atk\":%d,\"armor_pierce\":%d,"
            "\"fe5e_cover\":%d,\"fe5e_mode\":\"%s\",\"fe5e_hit_pct\":%u",
            applied_5e ? 1 : 0, atk.unit_ptr, def.unit_ptr, vanilla_hit,
            atk_bonus, target_ac, armor_name, has_luck ? 1 : 0,
            wpn_ench, rank_atk, armor_pierce,
            (int)def.snap.terrain_ac_bonus, roll_mode_str(mode), hit_5e
        );
    } else if (cfg->trace_forecast) {
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_FORECAST,
            "GetHit | side0=0x%08X side1=0x%08X => %d%%",
            atk_ptr, def_ptr, vanilla_hit
        );
    }
}

/* ============================================================================
 * Hook 2: f_002B4DA4 — BattleCalc::GetCrit(atk_side, def_side)
 * ============================================================================ */
void f_002B4DA4(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002B4DA4u);
    uint32_t atk_ptr = 0, def_ptr = 0, caller_lr = 0;
    if (is_entry) {
        atk_ptr   = ctx->r[0];
        def_ptr   = ctx->r[1];
        caller_lr = ctx->r[14];
    }

    __orig_f_002B4DA4(ctx);

    if (!is_entry || ctx->exit != EXIT_NONE) return;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    int32_t vanilla_crit = (int32_t)ctx->r[0];
    bool in_strike_crit = (caller_lr == LR_SIMPLE_GET_CRIT || caller_lr == LR_MAIN_GET_CRIT);

    GuestBattleSide atk = read_battle_side(ctx, atk_ptr);
    GuestBattleSide def = read_battle_side(ctx, def_ptr);
    bool can_atk = side_can_attack(&atk, &def);
    if (can_atk) apply_bg3_positional_mods(ctx, cfg, &atk, &def);

    Fe5eMatchupModifiers mods = resolve_matchup_mods(cfg, can_atk ? &atk.snap : NULL, can_atk ? &def.snap : NULL);
    Fe5eRollMode mode = mods.mode;
    bool has_luck = can_atk && fe5e_has_halfling_luck(atk.snap.fe_lck);
    uint8_t crit_thr = can_atk ? fe5e_effective_crit_threshold(&atk.snap) : FE5E_CRIT_NAT_ROLL;
    uint8_t crit_5e = (can_atk && def.snap.is_downed)
                    ? 100u
                    : fe5e_calc_crit_chance_pct_ex(crit_thr, mode, has_luck);
    bool applied_5e = false;

    if (can_atk) {
        bool is_save = (fe5e_weapon_save_type(atk.snap.weapon_id) != FE5E_SAVE_NONE);
        if (is_save) {
            crit_5e = 0u;
            if ((in_strike_crit && g_strike.active) || cfg->enable_5e_hit_forecast) {
                ctx->r[0] = 0u; /* Saving Throw spells cannot Crit in 5e/BG3 */
                applied_5e = true;
            }
        } else if (in_strike_crit && g_strike.active) {
            /* Guarantee >= 1 inside strike execution so even Disadvantage double-20 triggers Crit! */
            ctx->r[0] = (uint32_t)(crit_5e > 0 ? crit_5e : 1u);
            applied_5e = true;
        } else if (cfg->enable_5e_hit_forecast) {
            ctx->r[0] = (uint32_t)crit_5e;
            applied_5e = true;
        }
    }

    if (!cfg->trace_forecast) return;

    uint64_t sig = mix_sig(atk.unit_ptr, def.unit_ptr, (uint32_t)vanilla_crit, (uint32_t)(crit_5e ^ (applied_5e << 8)));
    if (cfg->dedupe_forecast && fe5e_combat_scope_depth() == 0 && sig == g_last_crit_sig) {
        return;
    }
    g_last_crit_sig = sig;

    fe5e_log_cat(
        FE5E_LVL_TRACE, FE5E_CAT_FORECAST,
        "GetCrit [%s] | U1=0x%08X -> U2=0x%08X | 5e: %u%% (Vanilla: %d%%)",
        applied_5e ? "5E ACTIVE" : "SHADOW",
        atk.unit_ptr, def.unit_ptr, crit_5e, vanilla_crit
    );
    fe5e_trace_json(
        FE5E_CAT_FORECAST, "get_crit",
        "\"active_5e\":%d,\"atk_unit\":\"0x%08X\",\"def_unit\":\"0x%08X\",\"vanilla_crit\":%d,\"fe5e_crit_pct\":%u",
        applied_5e ? 1 : 0, atk.unit_ptr, def.unit_ptr, vanilla_crit, crit_5e
    );
}

/* ============================================================================
 * Hook 3: f_002B49A4 — BattleCalc::GetDamage(atk_side, def_side, flags, skill, extra)
 * ============================================================================ */
void f_002B49A4(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002B49A4u);
    uint32_t atk_ptr = 0, def_ptr = 0, skill_id = 0, caller_lr = 0;
    if (is_entry) {
        atk_ptr   = ctx->r[0];
        def_ptr   = ctx->r[1];
        skill_id  = ctx->r[3];
        caller_lr = ctx->r[14];
    }

    __orig_f_002B49A4(ctx);

    if (!is_entry || ctx->exit != EXIT_NONE) return;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    int32_t vanilla_dmg = (int32_t)ctx->r[0];
    GuestBattleSide atk = read_battle_side(ctx, atk_ptr);
    GuestBattleSide def = read_battle_side(ctx, def_ptr);

    /*
     * Inside ResolveStrikeSimple/Main, roll the 5e 1d20 + damage dice right here (Step 1):
     *   - Heavy Armor AC deflections zero damage -> metallic CLANG animation!
     *   - Slice 1.3 (enable_5e_damage_rolls) writes the exact rolled weapon dice + Slayer dice
     *     (already doubled on Crit; code067's 3x crit triple is bypassed via fe5e_skip_vanilla_crit_triple).
     */
    bool in_strike_dmg = (caller_lr == LR_SIMPLE_GET_DMG || caller_lr == LR_MAIN_GET_DMG);
    bool can_atk = side_can_attack(&atk, &def);
    if (can_atk) apply_bg3_positional_mods(ctx, cfg, &atk, &def);
    Fe5eDamageProfile prof = fe5e_compute_damage_profile(&atk.snap, &def.snap);

    if (in_strike_dmg && g_strike.active && !g_strike.is_dual_guard) {
        g_strike.atk = atk;
        g_strike.def = def;
        g_strike.has_sides = can_atk;
        execute_strike_5e_roll(cfg, (uint32_t)(atk.unit_ptr ^ def.unit_ptr ^ (uint32_t)vanilla_dmg));
        if (g_strike.heavy_deflect) {
            ctx->r[0] = 0u; /* Forces 0-damage CLANG / "No Damage!" deflect animation on Heavy Armor! */
        } else if (cfg->enable_5e_damage_rolls && g_strike.rolled && g_strike.res.is_hit) {
            int32_t applied_dmg = g_strike.res.damage;
            if (cfg->enable_5e_death_saves && def.unit_ptr >= 0x00100000u) {
                uint32_t def_force = 0u;
                uint8_t  def_fac   = 0xFFu;
                if (safe_read32(ctx, def.unit_ptr + 0x6Cu, &def_force) && def_force >= 0x00100000u) {
                    safe_read8(ctx, def_force + 0x08u, &def_fac);
                }
                int32_t clamped = 0;
                if (fe5e_downed_should_clamp_lethal(
                        true, def_fac, def.unit_ptr, g_strike.def_calc_hp, applied_dmg, &clamped)) {
                    int32_t raw_lethal = applied_dmg;
                    applied_dmg = clamped;
                    fe5e_downed_enter(def.unit_ptr);
                    g_strike.downed_clamped     = true;
                    g_strike.downed_raw_dmg     = (raw_lethal > 0) ? raw_lethal : 1;
                    g_downed_calc_ptr           = g_strike.calc_ptr;
                    g_downed_calc_unit          = def.unit_ptr;
                    g_pending_downed_toast_unit = def.unit_ptr; /* Fire toast post-battle in f_0019757C! */
                    fe5e_log_cat(
                        FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                        "[5E DOWN] Unit 0x%08X dropped to 0 HP -> DOWNED (1 HP proxy; dmg %d clamped to %d)",
                        def.unit_ptr, g_strike.res.damage, clamped
                    );
                    fe5e_trace_json(
                        FE5E_CAT_COMBAT, "unit_downed",
                        "\"unit\":\"0x%08X\",\"hp_before\":%d,\"raw_dmg\":%d,\"clamped_dmg\":%d",
                        def.unit_ptr, g_strike.def_calc_hp, g_strike.res.damage, clamped
                    );
                } else if (fe5e_downed_is_downed(def.unit_ptr) && applied_dmg < 1) {
                    /* Coup-de-Grace on an already-Downed unit ALWAYS deals at least 1 damage! */
                    applied_dmg = 1;
                }
            }
            ctx->r[0] = (uint32_t)(applied_dmg > 0 ? applied_dmg : 0);
        }
    } else if (!in_strike_dmg && cfg->enable_5e_damage_rolls && can_atk) {
        /* Forecast & AI callers receive expected average 5e dice damage */
        ctx->r[0] = (uint32_t)prof.avg_dmg;
    }

    if (!cfg->trace_forecast) return;

    uint64_t sig = mix_sig(atk.unit_ptr, def.unit_ptr, (uint32_t)vanilla_dmg, skill_id ^ ((uint32_t)prof.avg_dmg << 16));
    if (cfg->dedupe_forecast && fe5e_combat_scope_depth() == 0 && sig == g_last_dmg_sig) {
        return;
    }
    g_last_dmg_sig = sig;

    fe5e_log_cat(
        FE5E_LVL_INFO, FE5E_CAT_FORECAST,
        "GetDamage [%s] | U1=0x%08X -> U2=0x%08X | 5e: %ud%u%s%+d [%d-%d, avg %d] (Vanilla: %d)",
        cfg->enable_5e_damage_rolls ? "5E ACTIVE" : "SHADOW",
        atk.unit_ptr, def.unit_ptr,
        prof.base_dice.count, prof.base_dice.sides,
        prof.slayer_dice_count ? "+3d6" : "",
        (int)prof.base_dice.bonus, prof.min_dmg, prof.max_dmg, prof.avg_dmg, vanilla_dmg
    );
    fe5e_trace_json(
        FE5E_CAT_FORECAST, "get_damage",
        "\"active_5e\":%d,\"atk_unit\":\"0x%08X\",\"def_unit\":\"0x%08X\",\"vanilla_dmg\":%d,"
        "\"fe5e_dice\":\"%ud%u%s%+d\",\"min_dmg\":%d,\"max_dmg\":%d,\"avg_dmg\":%d",
        cfg->enable_5e_damage_rolls ? 1 : 0, atk.unit_ptr, def.unit_ptr, vanilla_dmg,
        prof.base_dice.count, prof.base_dice.sides,
        prof.slayer_dice_count ? "+3d6" : "", (int)prof.base_dice.bonus,
        prof.min_dmg, prof.max_dmg, prof.avg_dmg
    );
}

/* ============================================================================
 * Hook 3b: f_003EEA6C — BattleInfo::FinalizeForecast(BattleInfo *info)
 *
 * Awakening's compiler inlined GetHit (atk->hit - def->avo -> side+0x24) and
 * GetCrit (atk->crit - def->ddg -> side+0x28) inside this function for the
 * top-screen Battle Forecast UI! Overwriting side+0x24 and side+0x28 here makes
 * the in-game forecast display exact 5e Hit% and Crit% for both sides.
 * ============================================================================ */
static uint64_t g_last_forecast_sig = 0;
static uint32_t g_eea6c_info_ptr    = 0;

void f_003EEA6C(Context *ctx) {
    if (ctx->r[15] == 0x003EEA6Cu) {
        fe5e_debug_poll();
        uint32_t info_ptr = ctx->r[0];
        g_eea6c_info_ptr = info_ptr;
        const Fe5eDebugConfig *pre_cfg = fe5e_debug_get();

        bool is_oa_battle = fe5e_reactions_is_oa_battle_active();

        /*
         * Pillar 3 (Continuous Euclidean Combat Distance — Unified Player & AI):
         * Awakening's f_003EECE4 sets BattleInfo + 0x178 using integer Manhattan distance
         * (|x0-x1| + |y0-y1|), which rejects diagonal melee (Manhattan 2 vs 1.41u) and
         * diagonal 2-range Tomes/Hand Axes (Manhattan 3 vs 2.22u), causing f_003EEA6C to
         * set strike_count (+0x2C) = 0 ("- / - / -" in Forecast and 0 strikes in BattleCalc!).
         * Because BOTH Player targeting (f_002DD5D4) AND Continuous AI (fe5e_ai_free_move.c)
         * operate strictly in continuous Euclidean space, overwrite BattleInfo + 0x178 using
         * fe5e_euclidean_to_fe_range() for ALL real map combats (both Player and AI!).
         * Skip only bflags & 0x05 (distance-less battles & f_002E6628 abstract AI sims where
         * bx0/by0 hold pre-move coordinates while BattleInfo+0x178 holds the simulated range)
         * and Opportunity Attacks (which unconditionally force melee range 1 below).
         */
        if (!is_oa_battle && pre_cfg && pre_cfg->enable_free_movement && info_ptr >= 0x00100000u) {
            uint32_t bflags = 0u, orig_dist_u = 0u;
            uint32_t u0 = 0u, u1 = 0u;
            uint32_t bx0_u = 0u, by0_u = 0u, bx1_u = 0u, by1_u = 0u;
            if (safe_read32(ctx, info_ptr + 0x180u, &bflags) &&
                (bflags & 0x05u) == 0u &&
                safe_read32(ctx, info_ptr + 0x178u, &orig_dist_u) &&
                (int32_t)orig_dist_u > 0 &&
                safe_read32(ctx, info_ptr + 0x00u, &u0) && u0 >= 0x00100000u &&
                safe_read32(ctx, info_ptr + 0xBCu, &u1) && u1 >= 0x00100000u &&
                safe_read32(ctx, info_ptr + 0x10u, &bx0_u) &&
                safe_read32(ctx, info_ptr + 0x14u, &by0_u) &&
                safe_read32(ctx, info_ptr + 0xCCu, &bx1_u) &&
                safe_read32(ctx, info_ptr + 0xD0u, &by1_u)) {
                int32_t bx0 = (int32_t)bx0_u, by0 = (int32_t)by0_u;
                int32_t bx1 = (int32_t)bx1_u, by1 = (int32_t)by1_u;
                float wx0 = (float)bx0 + 0.5f, wz0 = (float)by0 + 0.5f;
                float wx1 = (float)bx1 + 0.5f, wz1 = (float)by1 + 0.5f;
                uint8_t u0tx = 0u, u0tz = 0u, u1tx = 0u, u1tz = 0u;
                if (safe_read8(ctx, u0 + 0x90u, &u0tx) && safe_read8(ctx, u0 + 0x91u, &u0tz) &&
                    bx0 == (int32_t)(int8_t)u0tx && by0 == (int32_t)(int8_t)u0tz) {
                    fe5e_free_move_get_unit_world_pos(ctx, u0, &wx0, &wz0);
                }
                if (safe_read8(ctx, u1 + 0x90u, &u1tx) && safe_read8(ctx, u1 + 0x91u, &u1tz) &&
                    bx1 == (int32_t)(int8_t)u1tx && by1 == (int32_t)(int8_t)u1tz) {
                    fe5e_free_move_get_unit_world_pos(ctx, u1, &wx1, &wz1);
                }
                float euclid = hypotf(wx1 - wx0, wz1 - wz0);
                int32_t eff_range = fe5e_euclidean_to_fe_range(euclid);
                if (eff_range > 0 && eff_range != (int32_t)orig_dist_u) {
                    safe_write32(ctx, info_ptr + 0x178u, (uint32_t)eff_range);
                    fe5e_trace_json(
                        FE5E_CAT_COMBAT, "euclid_battle_dist",
                        "\"u0\":\"0x%08X\",\"u1\":\"0x%08X\",\"p0\":[%.2f,%.2f],\"p1\":[%.2f,%.2f],"
                        "\"euclid\":%.2f,\"manhattan\":%d,\"eff_range\":%d",
                        u0, u1, wx0, wz0, wx1, wz1, euclid, (int)orig_dist_u, (int)eff_range
                    );
                }
            }
        }

        if (is_oa_battle && info_ptr >= 0x00100000u) {
            /* Opportunity Attack: always melee range 1 with zero counterattack! */
            safe_write32(ctx, info_ptr + 0x178u, 1u);
            uint32_t bflags = 0u, def_flags = 0u;
            if (safe_read32(ctx, info_ptr + 0x180u, &bflags)) {
                safe_write32(ctx, info_ptr + 0x180u, bflags | 0x100u);
            }
            if (safe_read32(ctx, info_ptr + 0xBCu + 0x1Cu, &def_flags)) {
                safe_write32(ctx, info_ptr + 0xBCu + 0x1Cu, def_flags | 0x08u);
            }
        }

        /*
         * Pillar 4 (BG3 Combat): Disable automatic counterattacks globally!
         * Verified in code141.c (f_003EEA6C @ 0x003EEC64/0x003EEC7C and f_003EFED0 @ 0x003F03D4):
         *   - BattleSide + 0x1C bit 0x08 = CANNOT_COUNTER (jumps to L_003EEC84 -> times=0 AND skips Side 1 strike!)
         *   - BattleInfo + 0x180 bit 0x100 = NO_COUNTERATTACK battle flag (also jumps to L_003EEC84 -> times=0!)
         *   (Note: bit 0x04 only prevented doubling; bit 0x08 + 0x100 completely skips counterattack, animation, and durability loss!)
         */
        if (pre_cfg && pre_cfg->disable_counterattacks && info_ptr >= 0x00100000u) {
            uint32_t bflags = 0, def_flags = 0;
            if (safe_read32(ctx, info_ptr + 0x180u, &bflags) && (bflags & 0x80u) == 0u) {
                safe_write32(ctx, info_ptr + 0x180u, bflags | 0x100u);
                if (safe_read32(ctx, info_ptr + 0xBCu + 0x1Cu, &def_flags)) {
                    safe_write32(ctx, info_ptr + 0xBCu + 0x1Cu, def_flags | 0x08u);
                }
            }
        }
    }

    __orig_f_003EEA6C(ctx);

    if (ctx->exit != EXIT_NONE || g_eea6c_info_ptr == 0u) return;
    uint32_t info_ptr = g_eea6c_info_ptr;
    g_eea6c_info_ptr = 0u;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    uint32_t battle_flags = 0;
    safe_read32(ctx, info_ptr + 0x180u, &battle_flags);
    if ((battle_flags & 0x80u) != 0) return; /* Staff / non-combat preview */

    bool is_oa_battle = fe5e_reactions_is_oa_battle_active();
    if (cfg->disable_counterattacks || is_oa_battle) {
        /* Guarantee Side 1 has 0 attacks and CANNOT_COUNTER set so no strike/animation/durability loss occurs */
        uint32_t def_flags = 0;
        if (safe_read32(ctx, info_ptr + 0xBCu + 0x1Cu, &def_flags)) {
            safe_write32(ctx, info_ptr + 0xBCu + 0x1Cu, (def_flags | 0x08u) & ~0x40u);
        }
        safe_write32(ctx, info_ptr + 0xBCu + 0x2Cu, 0u);
    }
    if (is_oa_battle) {
        /* Opportunity Attack is strictly 1 single reaction swing by Side 0 (no Brave double, no follow-up!) */
        uint32_t atk_flags = 0;
        if (safe_read32(ctx, info_ptr + 0x1Cu, &atk_flags)) {
            safe_write32(ctx, info_ptr + 0x1Cu, atk_flags & ~0x100u);
        }
        safe_write32(ctx, info_ptr + 0x2Cu, 1u);
    }

    for (uint32_t s = 0; s < 2; ++s) {
        uint32_t atk_ptr = info_ptr + s * 0xBCu;
        uint32_t def_ptr = info_ptr + (1u - s) * 0xBCu;

        GuestBattleSide atk = read_battle_side(ctx, atk_ptr);
        GuestBattleSide def = read_battle_side(ctx, def_ptr);
        if (!side_can_attack(&atk, &def)) continue;
        apply_bg3_positional_mods(ctx, cfg, &atk, &def);

        uint32_t vanilla_hit_u = 0, vanilla_crit_u = 0;
        safe_read32(ctx, atk_ptr + 0x24u, &vanilla_hit_u);
        safe_read32(ctx, atk_ptr + 0x28u, &vanilla_crit_u);

        Fe5eMatchupModifiers mods = resolve_matchup_mods(cfg, &atk.snap, &def.snap);
        Fe5ePairUpBonus atk_pu = fe5e_compute_pairup_bonus(&atk.snap);
        Fe5eRollMode mode    = mods.mode;
        bool has_luck        = fe5e_has_halfling_luck(atk.snap.fe_lck);
        const char *armor    = fe5e_armor_tier_name(fe5e_job_armor_tier(def.snap.class_id));
        uint8_t eff_match    = mods.eff_mask;
        uint8_t req_wexp     = fe5e_weapon_effective_req_wexp(atk.snap.weapon_id, atk.snap.weapon_wexp);
        int32_t wpn_ench     = fe5e_weapon_enchant_bonus(atk.snap.weapon_wexp, atk.snap.weapon_might);
        int32_t rank_atk     = fe5e_rank_atk_bonus_ex(atk.snap.unit_weapon_wexp, req_wexp);
        int32_t rank_dmg     = fe5e_rank_dmg_bonus_ex(atk.snap.unit_weapon_wexp, req_wexp);
        int32_t armor_pierce = fe5e_effective_ac_pierce(eff_match);
        uint8_t crit_thr     = fe5e_effective_crit_threshold(&atk.snap);
        int32_t atk_bonus    = fe5e_compute_effective_attack_bonus(&atk.snap, &def.snap) + (int32_t)mods.wt_atk_mod + (int32_t)mods.elev_atk_mod;
        int32_t target_ac    = fe5e_compute_effective_ac(&atk.snap, &def.snap);
        uint8_t hit_5e       = fe5e_calc_hit_chance_pct_bless(atk_bonus, target_ac, mode, has_luck, atk_pu.bless_die);
        uint8_t crit_5e      = fe5e_calc_crit_chance_pct_ex(crit_thr, mode, has_luck);
        Fe5eDamageProfile dp = fe5e_compute_damage_profile(&atk.snap, &def.snap);
        int32_t save_mod     = (dp.save_type != FE5E_SAVE_NONE) ? fe5e_compute_save_mod(&def.snap, dp.save_type) : 0;
        if (dp.save_type != FE5E_SAVE_NONE) {
            hit_5e   = fe5e_calc_save_fail_pct(dp.save_dc, save_mod);
            crit_5e  = 0u;
            crit_thr = FE5E_CRIT_NAT_ROLL;
            mode     = FE5E_ROLL_NORMAL;
        }

        bool applied = false;
        if (cfg->enable_5e_hit_forecast) {
            safe_write32(ctx, atk_ptr + 0x24u, (uint32_t)hit_5e);
            safe_write32(ctx, atk_ptr + 0x28u, (uint32_t)crit_5e);
            applied = true;
        }
        if (cfg->enable_5e_damage_rolls) {
            safe_write32(ctx, atk_ptr + 0x20u, (uint32_t)dp.avg_dmg);
        }

        /*
         * Slice 1.9: Disable Awakening's SPD >= +5 Follow-Up doubling (leaving Brave weapons intact).
         * BattleSide + 0x2C stores follow-up strike count (0=can't attack, 1=single, 2=double)
         * and BattleSide + 0x1C bit 0x40 marks the SPD follow-up flag for both UI and BattleCalc.
         */
        if (cfg->disable_spd_double) {
            uint32_t times = 0, sflags = 0;
            if (safe_read32(ctx, atk_ptr + 0x2Cu, &times) && times > 1u) {
                safe_write32(ctx, atk_ptr + 0x2Cu, 1u);
            }
            if (safe_read32(ctx, atk_ptr + 0x1Cu, &sflags) && (sflags & 0x40u) != 0u) {
                safe_write32(ctx, atk_ptr + 0x1Cu, sflags & ~0x40u);
            }
        }

        if (s == 0 && (cfg->trace_forecast || cfg->shadow_5e)) {
            uint64_t sig = mix_sig(
                atk.unit_ptr, def.unit_ptr,
                vanilla_hit_u ^ ((uint32_t)hit_5e << 8) ^ ((uint32_t)mode << 16) ^ ((uint32_t)dp.avg_dmg << 24),
                (uint32_t)((target_ac & 0xFF) ^ ((atk_bonus & 0xFF) << 8) ^ (applied ? 0x10000u : 0u) ^ ((uint32_t)eff_match << 18) ^ ((uint32_t)(mods.wt_dir + 1) << 24) ^ ((uint32_t)dp.save_type << 28) ^ ((uint32_t)dp.affinity << 30))
            );
            if (!cfg->dedupe_forecast || sig != g_last_forecast_sig) {
                g_last_forecast_sig = sig;
                if (dp.save_type != FE5E_SAVE_NONE) {
                    fe5e_log_cat(
                        FE5E_LVL_INFO, FE5E_CAT_FORECAST,
                        "Forecast [%s] | U1=0x%08X -> U2=0x%08X | "
                        "5e %s SAVE DC %d vs %+d => Fail %u%% (Half on Save) | Dmg %ud%u%+d [%d-%d, %s %s]",
                        applied ? "5E UI" : "SHADOW",
                        atk.unit_ptr, def.unit_ptr,
                        fe5e_save_type_name(dp.save_type), (int)dp.save_dc, save_mod, hit_5e,
                        dp.base_dice.count, dp.base_dice.sides, (int)dp.base_dice.bonus,
                        dp.min_dmg, dp.max_dmg, fe5e_damage_type_name(dp.damage_type), affinity_str(dp.affinity)
                    );
                } else {
                    fe5e_log_cat(
                        FE5E_LVL_INFO, FE5E_CAT_FORECAST,
                        "Forecast [%s] | U1=0x%08X(Wpn+%d Rank+%d/%+d%s) -> U2=0x%08X(%s%s) | "
                        "5e: %+d vs AC %d (%s%s) => Hit %u%% Crit %u%% | Dmg %ud%u%s%+d [%d-%d, avg %d] (%s)",
                        applied ? "5E UI" : "SHADOW",
                        atk.unit_ptr, wpn_ench, rank_atk, rank_dmg, has_luck ? " LUCKY" : "",
                        def.unit_ptr, armor, armor_pierce ? " PIERCE-4AC" : (eff_match ? " SLAYER" : ""),
                        atk_bonus, target_ac, roll_mode_str(mode), mods.canceled ? "/CXL" : "", hit_5e, crit_5e,
                        dp.base_dice.count, dp.base_dice.sides,
                        dp.slayer_dice_count ? "+3d6" : "", (int)dp.base_dice.bonus,
                        dp.min_dmg, dp.max_dmg, dp.avg_dmg, affinity_str(dp.affinity)
                    );
                }
                fe5e_trace_json(
                    FE5E_CAT_FORECAST, "get_hit",
                    "\"active_5e\":%d,\"atk_unit\":\"0x%08X\",\"def_unit\":\"0x%08X\",\"vanilla_hit\":%u,"
                    "\"is_save_spell\":%d,\"save_type\":\"%s\",\"save_dc\":%d,\"save_mod\":%d,\"affinity\":\"%s\","
                    "\"fe5e_atk_bonus\":%d,\"fe5e_ac\":%d,\"fe5e_armor\":\"%s\",\"fe5e_lucky\":%d,"
                    "\"wpn_ench\":%d,\"rank_atk\":%d,\"rank_dmg\":%d,\"armor_pierce\":%d,"
                    "\"eff_adv\":%d,\"wt_dir\":%d,\"wt_atk_mod\":%d,\"elev_mod\":%d,\"threatened\":%d,\"bless_die\":%u,\"canceled\":%d,\"slayer_dice\":%u,\"crit_thr\":%u,"
                    "\"pair_active\":%d,\"pair_role\":\"%s\",\"pair_rank\":\"%s\","
                    "\"dmg_expr\":\"%ud%u%s%+d\",\"dmg_type\":\"%s\",\"used_dex\":%d,\"min_dmg\":%d,\"max_dmg\":%d,\"avg_dmg\":%d,"
                    "\"fe5e_cover\":%d,\"fe5e_mode\":\"%s\",\"fe5e_hit_pct\":%u,\"fe5e_crit_pct\":%u",
                    applied ? 1 : 0, atk.unit_ptr, def.unit_ptr, vanilla_hit_u,
                    (dp.save_type != FE5E_SAVE_NONE) ? 1 : 0, fe5e_save_type_name(dp.save_type),
                    (int)dp.save_dc, save_mod, affinity_str(dp.affinity),
                    atk_bonus, target_ac, armor, has_luck ? 1 : 0,
                    wpn_ench, rank_atk, rank_dmg, armor_pierce,
                    (eff_match && cfg->enable_5e_advantage) ? 1 : 0,
                    (int)mods.wt_dir, (int)mods.wt_atk_mod, (int)mods.elev_atk_mod, mods.threatened_disadv ? 1 : 0, (unsigned)atk_pu.bless_die, mods.canceled ? 1 : 0,
                    (unsigned)dp.slayer_dice_count, (unsigned)crit_thr,
                    atk_pu.active ? 1 : 0,
                    atk_pu.active ? fe5e_partner_role_name(atk_pu.role) : "None",
                    atk_pu.active ? support_rank_str(atk_pu.support_rank) : "None",
                    dp.base_dice.count, dp.base_dice.sides,
                    dp.slayer_dice_count ? "+3d6" : "", (int)dp.base_dice.bonus,
                    fe5e_damage_type_name(dp.damage_type), dp.used_dex ? 1 : 0,
                    dp.min_dmg, dp.max_dmg, dp.avg_dmg,
                    (int)def.snap.terrain_ac_bonus, roll_mode_str(mode), hit_5e, crit_5e
                );
            }
        }
    }
}

/* ============================================================================
 * Hook 3c-dual: f_003EEEE0 — BattleInfo::CalcDualRates(side, opp, info)
 *
 * Slice 1.5b: Replaces Awakening's opaque Dual Strike% (side+0x54) and
 * Dual Guard% (side+0x58) with our support-scaled 5e 1d20 Support DCs:
 *   Dual Strike: None=20% (DC17), C=30% (DC15), B=40% (DC13), A=50% (DC11), S=60% (DC9)
 *   Dual Guard:  None=5%  (DC20), C=10% (DC19), B=15% (DC18), A=20% (DC17), S=25% (DC16)
 *                (Heavy Armor partners gain -1 DC / +5% Guard!)
 * ============================================================================ */
void f_003EEEE0(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x003EEEE0u);
    uint32_t side_ptr = 0;
    if (is_entry) {
        fe5e_debug_poll();
        side_ptr = ctx->r[0];
    }

    __orig_f_003EEEE0(ctx);

    if (!is_entry || ctx->exit != EXIT_NONE || side_ptr < 0x00100000u) return;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg->enable_5e_pairup) return;

    uint32_t lead_ptr = 0, partner_ptr = 0;
    safe_read32(ctx, side_ptr + 0x00u, &lead_ptr);
    safe_read32(ctx, side_ptr + 0x4Cu, &partner_ptr);
    if (lead_ptr < 0x00100000u || partner_ptr < 0x00100000u) return;

    uint32_t lead_flags = 0, lead_pair = 0, partner_jp = 0;
    safe_read32(ctx, lead_ptr + 0x94u, &lead_flags);
    safe_read32(ctx, lead_ptr + 0x70u, &lead_pair);
    safe_read32(ctx, partner_ptr + 0x68u, &partner_jp);
    bool is_paired_up = ((lead_flags & 0x02u) != 0 && lead_pair == partner_ptr);

    int pjidx = fe5e_job_ptr_to_idx(ctx, partner_jp);
    uint8_t sup_rank = query_support_rank(ctx, cfg, lead_ptr, partner_ptr);
    Fe5ePairUpBonus pu = fe5e_compute_pairup_bonus_raw(
        (pjidx >= 0) ? (uint8_t)pjidx : 0u, sup_rank, is_paired_up
    );

    uint32_t van_strike = 0, van_guard = 0;
    safe_read32(ctx, side_ptr + 0x54u, &van_strike);
    safe_read32(ctx, side_ptr + 0x58u, &van_guard);

    if (fe5e_reactions_is_oa_battle_active()) {
        /* Opportunity Attack is strictly 1 single reaction swing (no Dual Strike; Pair-Up EXP Share stays intact!) */
        safe_write32(ctx, side_ptr + 0x54u, 0u);
        return;
    }

    if (van_strike > 0u) {
        safe_write32(ctx, side_ptr + 0x54u, (uint32_t)fe5e_dual_dc_to_pct(pu.dual_strike_dc));
    }
    if (is_paired_up) {
        safe_write32(ctx, side_ptr + 0x58u, (uint32_t)fe5e_dual_dc_to_pct(pu.dual_guard_dc));
    } else {
        /* Adjacent allies (not Paired Up) get NO Dual Guard (0%) — Dual Guard is Pair-Up exclusive! */
        safe_write32(ctx, side_ptr + 0x58u, 0u);
    }
}

/* ============================================================================
 * Hook 3c-hp: f_002F3AC0 — Unit::GetMaxHp(Unit *unit, bool include_bonus)
 *
 * Slice 1.9: Scales Awakening's inflated Max HP pools to BG3-proportioned values
 * (default 60%, e.g. 20 HP -> 12 HP, 24 HP -> 14 HP, 80 HP -> 48 HP) and clamps
 * Unit + 0x8F (Current HP) if an existing save/unit exceeds the new scaled Max HP.
 * Reversible cleanly on the fly (never mutates permanent Unit+0x84 HP growth deltas).
 * ============================================================================ */
void f_002F3AC0(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002F3AC0u);
    uint32_t unit_ptr = 0;
    uint32_t hp_flags = 0;
    if (is_entry) {
        unit_ptr = ctx->r[0];
        hp_flags = ctx->r[1];
    }

    __orig_f_002F3AC0(ctx);

    if (!is_entry || ctx->exit != EXIT_NONE) return;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || cfg->hp_scale_pct <= 0 || cfg->hp_scale_pct >= 100) return;

    int32_t vanilla_max = (int32_t)ctx->r[0];
    if (vanilla_max <= 0 || vanilla_max > 99) return;

    int32_t scaled_max;
    if ((hp_flags & 0x02u) != 0u && unit_ptr >= 0x00100000u) {
        /*
         * Scale ONLY base Max HP and preserve skill/tonic HP bonuses (like Vaike's HP+5 or HP Tonic)
         * at their exact full unscaled value (+5 stays +5 so icons & skill descriptions stay 100% accurate!).
         */
        uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
        uint32_t sr12 = ctx->r[12], sr13 = ctx->r[13], sr14 = ctx->r[14], sr15 = ctx->r[15];
        uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
        int32_t saved_budget = ctx->budget;
        uint32_t saved_exit  = ctx->exit;

        ctx->budget = 200000;
        ctx->exit   = EXIT_NONE;
        ctx->r[0]   = unit_ptr;
        ctx->r[1]   = hp_flags & ~0x02u;
        ctx->r[14]  = 0u;
        ctx->r[15]  = 0x002F3AC0u;
        __orig_f_002F3AC0(ctx);
        int32_t vanilla_base = (int32_t)ctx->r[0];

        ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
        ctx->r[12] = sr12; ctx->r[13] = sr13; ctx->r[14] = sr14; ctx->r[15] = sr15;
        ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
        ctx->budget = saved_budget;
        ctx->exit   = saved_exit;

        int32_t bonus_hp = (vanilla_base > 0 && vanilla_base <= vanilla_max)
                         ? (vanilla_max - vanilla_base) : 0;
        bonus_hp += (int32_t)fe5e_throw_global_tonic_bonus(unit_ptr, 0u);
        scaled_max = fe5e_scale_max_hp(vanilla_base > 0 ? vanilla_base : vanilla_max, cfg->hp_scale_pct) + bonus_hp;
        if (scaled_max > 80) scaled_max = 80;
    } else {
        scaled_max = fe5e_scale_max_hp(vanilla_max, cfg->hp_scale_pct);
    }

    ctx->r[0] = (uint32_t)scaled_max;

    /*
     * Only clamp live current HP (Unit + 0x8F) when bit 0x02 of r1 is set (full Max HP
     * INCLUDING HP+5 skill & HP Tonic, verified at 0x002F3B3C).
     */
    if ((hp_flags & 0x02u) != 0u &&
        unit_ptr >= 0x00100000u && guest_span_writable(ctx, unit_ptr + 0x8Fu, 1u)) {
        uint8_t cur_hp = 0;
        if (safe_read8(ctx, unit_ptr + 0x8Fu, &cur_hp) && cur_hp > (uint8_t)scaled_max && cur_hp <= 99u) {
            mem_write8(ctx, unit_ptr + 0x8Fu, (uint8_t)scaled_max);
        }
    }
}

/* Hook: f_002EDEF4 — Unit::GetStat(unit, stat_idx, flags)
 * Adds half-strength thrown Stat Tonic bonuses (+1 Str..Res) whenever flags != 0
 * (effective stat queries for Stat Sheet / combat) without affecting base stat cap checks (flags == 0). */
void f_002EDEF4(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002EDEF4u);
    uint32_t u = is_entry ? ctx->r[0] : 0u;
    uint32_t si = is_entry ? ctx->r[1] : 0u;
    uint32_t fl = is_entry ? ctx->r[2] : 0u;
    __orig_f_002EDEF4(ctx);
    if (is_entry && ctx->exit == EXIT_NONE && fl != 0u && si >= 1u && si <= 7u && u >= 0x00100000u) {
        int8_t tb = fe5e_throw_global_tonic_bonus(u, (uint8_t)si);
        if (tb > 0) {
            ctx->r[0] = (uint32_t)((int32_t)ctx->r[0] + (int32_t)tb);
        }
    }
}

/* ============================================================================
 * Hook 3c-heal: f_002B3510 — Unit::GetHealPower(Unit *unit, ItemData *item)
 *
 * Slice 1.10: Replaces Awakening's static Staff & Potion heal amounts with
 * authentic BG3/5e healing dice rolls (Cure Wounds 1d8+MAG, Mend 2d8+MAG,
 * Physic 1d6+MAG, Recover 3d8+MAG, Fortify 2d6+MAG, Vulnerary 2d4+2, Concoction 4d4+4).
 * Forecast / AI callers receive expected average; live casts roll real 5e dice!
 * ============================================================================ */
void f_002B3510(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002B3510u);
    uint32_t unit_ptr = 0, item_ptr = 0, caller_lr = 0;
    if (is_entry) {
        fe5e_debug_poll();
        unit_ptr  = ctx->r[0];
        item_ptr  = ctx->r[1];
        caller_lr = ctx->r[14];
    }

    __orig_f_002B3510(ctx);

    if (!is_entry || ctx->exit != EXIT_NONE) return;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_healing || item_ptr < 0x00100000u) return;

    uint8_t id_lo = 0, id_hi = 0;
    if (!safe_read8(ctx, item_ptr + 0x14u, &id_lo) || !safe_read8(ctx, item_ptr + 0x15u, &id_hi)) {
        return;
    }
    uint16_t item_id = (uint16_t)(id_lo | ((uint16_t)id_hi << 8));

    uint8_t caster_mag = 6u;
    if (unit_ptr >= 0x00100000u) {
        uint8_t stats[8] = {0};
        read_unit_base_stats(ctx, unit_ptr, stats, NULL);
        caster_mag = stats[2]; /* MAG */
    }

    Fe5eHealProfile hp = fe5e_compute_heal_profile(item_id, caster_mag);
    if (!hp.valid) return;

    /* Preview/Forecast (f_001FC840 = 0x001FCCA8) & AI (0x003CA000..0x003CC000) get avg; live casts roll dice! */
    bool is_preview = (caller_lr == 0x001FCCA8u ||
                       (caller_lr >= 0x003CA000u && caller_lr <= 0x003CC000u));
    if (is_preview) {
        ctx->r[0] = (uint32_t)hp.avg_heal;
        return;
    }

    int32_t vanilla_heal = (int32_t)ctx->r[0];
    ensure_5e_rng_seeded(unit_ptr ^ item_ptr ^ (uint32_t)vanilla_heal ^ caller_lr);
    int32_t rolled = fe5e_roll_heal_profile(&g_5e_rng, &hp);

    /* If healing a BG3 Downed unit (sitting on 1 HP proxy = 0 HP), adjust by -1 so final HP == rolled! */
    if (cfg->enable_5e_death_saves && fe5e_downed_count() > 0u) {
        uint32_t mi = 0u, mind = 0u, pool = 0u;
        if (safe_read32(ctx, 0x004D1120u, &mi) && mi >= 0x00100000u &&
            safe_read32(ctx, mi + 0x0Cu, &mind) && mind >= 0x00100000u &&
            safe_read32(ctx, 0x004D1104u, &pool) && pool >= 0x00100000u) {
            uint8_t mid = 0u, tgt_slot = 0u;
            safe_read8(ctx, mind + 0x07u, &mid);
            safe_read8(ctx, mind + 0x09u, &tgt_slot);
            if (mid == FE5E_MIND_STAFF && tgt_slot > 0u) {
                uint32_t u = 0u;
                safe_read32(ctx, pool + 0x00u, &u);
                int guard = 0;
                while (u >= 0x00100000u && guard++ < 128) {
                    uint8_t sid = 0u;
                    safe_read8(ctx, u + 0x8Cu, &sid);
                    if (sid == tgt_slot) {
                        if (fe5e_downed_is_downed(u)) {
                            int32_t adj = fe5e_downed_adjust_heal_amount(u, rolled);
                            fe5e_downed_clear(u);
                            fe5e_actions_on_unit_revived(ctx, u);
                            fe5e_hud_push_action_toast(
                                u, "REVIVED! (BNS)", pack_rgba(0x50, 0xFF, 0x98, 0xFF), false
                            );
                            fe5e_log_cat(
                                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                                "[5E DOWN] Unit 0x%08X revived by %s (+%d HP, proxy adj %d, BNS+MOV ready!)",
                                u, hp.label, rolled, adj
                            );
                            rolled = adj;
                        }
                        break;
                    }
                    uint32_t next_u = 0u;
                    if (!safe_read32(ctx, u + 0x0Cu, &next_u)) break;
                    u = next_u;
                }
            }
        }
    }

    ctx->r[0] = (uint32_t)rolled;

    if (hp.is_full_heal) {
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E HEAL] %s | Full Heal (80 HP)", hp.label
        );
    } else {
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E HEAL] %s | Rolled %d HP (%ud%u%+d, range %d-%d | Vanilla: %d)",
            hp.label, rolled, (unsigned)hp.dice_count, (unsigned)hp.dice_sides,
            (int)hp.flat_bonus, hp.min_heal, hp.max_heal, vanilla_heal
        );
    }
    fe5e_trace_json(
        FE5E_CAT_COMBAT, "heal_roll_5e",
        "\"unit\":\"0x%08X\",\"item_id\":%u,\"label\":\"%s\",\"is_full\":%d,"
        "\"dice_count\":%u,\"dice_sides\":%u,\"flat_bonus\":%d,"
        "\"min_heal\":%d,\"max_heal\":%d,\"rolled\":%d,\"vanilla\":%d",
        unit_ptr, (unsigned)item_id, hp.label, hp.is_full_heal ? 1 : 0,
        (unsigned)hp.dice_count, (unsigned)hp.dice_sides, (int)hp.flat_bonus,
        hp.min_heal, hp.max_heal, rolled, vanilla_heal
    );
}

/*
 * Shared helper for Consumable Healing Potions (Vulnerary 2d4+2, Concoction 4d4+4, Elixir Full).
 * Awakening's MapSeqItem (f_002EBEF4) and Unit::ApplyItemEffect (f_002EC198) read ItemData+0x28
 * directly instead of calling f_002B3510. Temporarily overriding ItemData+0x28 with the live
 * 5e dice roll makes the popup, HP gauge fill, and Unit+0x8F HP writeback all use the exact roll!
 */
static bool potion_roll_begin(
    Context *ctx, uint32_t unit_ptr, uint32_t item_ptr, uint32_t entropy,
    uint8_t *out_saved_pow
) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_healing || item_ptr < 0x00100000u) return false;
    if (!guest_span_writable(ctx, item_ptr + 0x28u, 1u)) return false;

    uint8_t id_lo = 0, id_hi = 0;
    if (!safe_read8(ctx, item_ptr + 0x14u, &id_lo) || !safe_read8(ctx, item_ptr + 0x15u, &id_hi)) {
        return false;
    }
    uint16_t item_id = (uint16_t)(id_lo | ((uint16_t)id_hi << 8));
    Fe5eHealProfile hp = fe5e_compute_heal_profile(item_id, 0u);
    if (!hp.valid || hp.uses_mag) return false; /* Potions only (Vulnerary/Concoction/Elixir) */

    uint8_t orig_pow = 0;
    if (!safe_read8(ctx, item_ptr + 0x28u, &orig_pow)) return false;
    *out_saved_pow = orig_pow;

    ensure_5e_rng_seeded(unit_ptr ^ item_ptr ^ entropy);
    int32_t rolled = fe5e_roll_heal_profile(&g_5e_rng, &hp);
    if (rolled < 1) rolled = 1;
    if (rolled > 127) rolled = 127; /* ItemData+0x28 is signed int8 */
    mem_write8(ctx, item_ptr + 0x28u, (uint8_t)rolled);

    if (hp.is_full_heal) {
        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT, "[5E HEAL] %s | Full Heal (80 HP)", hp.label);
    } else {
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E HEAL] %s | Rolled %d HP (%ud%u%+d, range %d-%d | Vanilla: %u)",
            hp.label, rolled, (unsigned)hp.dice_count, (unsigned)hp.dice_sides,
            (int)hp.flat_bonus, hp.min_heal, hp.max_heal, (unsigned)orig_pow
        );
    }
    fe5e_trace_json(
        FE5E_CAT_COMBAT, "heal_roll_5e",
        "\"unit\":\"0x%08X\",\"item_id\":%u,\"label\":\"%s\",\"is_full\":%d,"
        "\"dice_count\":%u,\"dice_sides\":%u,\"flat_bonus\":%d,"
        "\"min_heal\":%d,\"max_heal\":%d,\"rolled\":%d,\"vanilla\":%u",
        unit_ptr, (unsigned)item_id, hp.label, hp.is_full_heal ? 1 : 0,
        (unsigned)hp.dice_count, (unsigned)hp.dice_sides, (int)hp.flat_bonus,
        hp.min_heal, hp.max_heal, rolled, (unsigned)orig_pow
    );
    return true;
}

/* Persistent yield-safe state across f_002EBEF4 (MapSeqItem::ApplyHealPotion) & f_002EC198 */
static uint32_t g_ebef4_item_ptr  = 0u;
static uint8_t  g_ebef4_saved_pow = 0u;
static bool     g_ebef4_patched   = false;

static uint32_t g_ec198_item_ptr  = 0u;
static uint8_t  g_ec198_saved_pow = 0u;
static bool     g_ec198_patched   = false;

void f_002EBEF4(Context *ctx) {
    if (ctx->r[15] == 0x002EBEF4u) {
        fe5e_debug_poll();
        g_ebef4_patched   = false;
        g_ebef4_item_ptr  = 0u;
        g_ebef4_saved_pow = 0u;
        uint32_t proc_ptr = ctx->r[0];
        uint32_t unit_ptr = 0u;
        uint32_t item_ptr = 0u;
        /* Verified in code091.c: f_002EBEF4(proc) loads Unit* from proc+0x2C and ItemData* from proc+0x30! */
        if (proc_ptr >= 0x00100000u) {
            safe_read32(ctx, proc_ptr + 0x2Cu, &unit_ptr);
            safe_read32(ctx, proc_ptr + 0x30u, &item_ptr);
        }
        g_ebef4_item_ptr = item_ptr;
        g_ebef4_patched  = potion_roll_begin(ctx, unit_ptr, item_ptr, ctx->r[14] ^ 0x2EBEF4u, &g_ebef4_saved_pow);
    }

    __orig_f_002EBEF4(ctx);

    if (ctx->exit == EXIT_NONE && g_ebef4_patched) {
        if (guest_span_writable(ctx, g_ebef4_item_ptr + 0x28u, 1u)) {
            mem_write8(ctx, g_ebef4_item_ptr + 0x28u, g_ebef4_saved_pow);
        }
        g_ebef4_patched = false;
    }
}

void f_002EC198(Context *ctx) {
    if (ctx->r[15] == 0x002EC198u) {
        fe5e_debug_poll();
        g_ec198_patched   = false;
        g_ec198_item_ptr  = ctx->r[1];
        g_ec198_saved_pow = 0u;
        uint32_t unit_ptr = ctx->r[0];
        g_ec198_patched   = potion_roll_begin(ctx, unit_ptr, g_ec198_item_ptr, ctx->r[14] ^ 0x2EC198u, &g_ec198_saved_pow);
    }

    __orig_f_002EC198(ctx);

    if (ctx->exit == EXIT_NONE && g_ec198_patched) {
        if (guest_span_writable(ctx, g_ec198_item_ptr + 0x28u, 1u)) {
            mem_write8(ctx, g_ec198_item_ptr + 0x28u, g_ec198_saved_pow);
        }
        g_ec198_patched = false;
    }
}

/* ============================================================================
 * Slice 1.4: In-Game Battle Forecast Dice Range, ADV/DIS & Modifiers UI Hooks
 *
 *   f_001FD9B0 -> Top-Screen Battle Forecast card builder (captures both sides)
 *   f_002E169C -> Bottom-Screen Battle Forecast DMG drawer (captures active side)
 *   f_002E0818 -> Native right-aligned number drawer (substitutes "min-max" for
 *                 DMG and appends ADV/DIS, dice formula, AC, and modifier tags)
 * ============================================================================ */

typedef struct ForecastSideUi5e {
    bool                 valid;
    Fe5eDamageProfile    dp;
    Fe5eMatchupModifiers mods;
    Fe5ePairUpBonus      pu;
    Fe5eRollMode         mode;
    int32_t              atk_bonus;
    int32_t              target_ac;
    int32_t              save_mod;
    int32_t              wpn_ench;
    int32_t              wpn_acc;
    int32_t              forge_hit;
    int32_t              forge_dmg;
    uint8_t              forge_crit;
    int32_t              rank_atk;
    int32_t              rank_dmg;
    Fe5eWeaponRankTier   mastery_tier;
    int32_t              armor_pierce;
    int8_t               atk_aura_atk;
    int8_t               def_aura_ac;
    uint8_t              atk_aura_crit;
    int8_t               atk_skill_atk;
    int8_t               atk_skill_dmg;
    uint8_t              atk_skill_crit;
    uint8_t              atk_skill_dice_c;
    uint8_t              atk_skill_dice_s;
    int8_t               def_skill_ac;
    uint8_t              crit_thr;
    uint8_t              unit_wexp;
    uint8_t              hit_pct;
    uint8_t              crit_pct;
    bool                 has_luck;
    int                  wt_mode;
} ForecastSideUi5e;

static ForecastSideUi5e g_top_fc[2];
static ForecastSideUi5e g_bot_fc;
static bool             g_in_bot_fc = false;
static uint32_t         g_status_unit_ptr = 0;
static int32_t          g_status_unit_mov = 0;
static uint32_t         g_status_proc = 0u;

/* Live Forge Menu UI state (captured in f_0026B890 for f_002E0818 & f_002E23B8) */
typedef struct ForgeUiState {
    bool     valid;
    int      row_kind;   /* 0=Mt, 1=Hit, 2=Crit */
    uint16_t base_id;
    uint8_t  base_wexp;
    uint8_t  base_might;
    uint8_t  base_crit;
    int32_t  mt_pips;
    int32_t  hit_pips;
    int32_t  crit_pips;
} ForgeUiState;
static ForgeUiState     g_forge_ui;

/* Live Pair-Up Preview yield-safe pre-hook state for f_001FE5B8 */
static bool             g_pu_active = false;
static uint32_t         g_pu_proc = 0u;
static uint32_t         g_pu_saved_lr = 0u;

/* Format clean BG3-style dice expression (e.g. "1d8+2", "1d8", "1d8+3d6+2", "1d8-1") */
static void format_dice_expr(const Fe5eDamageProfile *dp, char *out, size_t out_sz) {
    if (!dp || !out || out_sz < 8u) return;
    size_t pos = (size_t)snprintf(out, out_sz, "%ud%u",
                                  (unsigned)dp->base_dice.count, (unsigned)dp->base_dice.sides);
    if (dp->slayer_dice_count > 0 && pos + 8u < out_sz) {
        pos += (size_t)snprintf(out + pos, out_sz - pos, "+%ud%u",
                                (unsigned)dp->slayer_dice_count, (unsigned)dp->slayer_dice_sides);
    }
    if (dp->pair_dice_count > 0 && pos + 8u < out_sz) {
        pos += (size_t)snprintf(out + pos, out_sz - pos, "+%ud%u",
                                (unsigned)dp->pair_dice_count, (unsigned)dp->pair_dice_sides);
    }
    if (dp->skill_dice_count > 0 && pos + 8u < out_sz) {
        pos += (size_t)snprintf(out + pos, out_sz - pos, "+%ud%u",
                                (unsigned)dp->skill_dice_count, (unsigned)dp->skill_dice_sides);
    }
    int net_bonus = (int)dp->base_dice.bonus - (int)dp->dmg_reduction;
    if (net_bonus != 0 && pos + 6u < out_sz) {
        snprintf(out + pos, out_sz - pos, "%+d", net_bonus);
    }
}

/* Build a standalone Fe5eUnitSnapshot directly from a Unit* (for Bottom-Screen Unit Stat Sheet Atk) */
static bool build_unit_status_snapshot(Context *ctx, uint32_t unit_ptr, Fe5eUnitSnapshot *out) {
    memset(out, 0, sizeof(*out));
    out->weapon_type = 0xFFu;
    if (unit_ptr < 0x00100000u) return false;

    /* Find equipped combat weapon slot (Unit + 0xA0..+0xB3, bit 0x10 = equipped) */
    uint16_t eq_item_id = 0u;
    uint16_t first_item_id = 0u;
    for (uint32_t i = 0; i < 5u; ++i) {
        uint32_t slot = unit_ptr + 0xA0u + i * 4u;
        uint8_t lo = 0, hi = 0, flg = 0;
        if (!safe_read8(ctx, slot + 0u, &lo) || !safe_read8(ctx, slot + 1u, &hi)) continue;
        uint16_t iid = (uint16_t)(lo | ((uint16_t)hi << 8));
        if (iid == 0u) continue;
        if (first_item_id == 0u) first_item_id = iid;
        safe_read8(ctx, slot + 3u, &flg);
        if (flg & 0x10u) { eq_item_id = iid; break; }
    }
    if (eq_item_id == 0u) eq_item_id = first_item_id;
    if (eq_item_id == 0u) return false;

    /* Resolve ItemData* via Awakening's native pointer table at 0x002F55AC (stride 0x38, verified in f_002F5594) */
    uint32_t tbl_ptr_addr = 0, item_table = 0;
    if (!safe_read32(ctx, 0x002F55ACu, &tbl_ptr_addr) ||
        !safe_read32(ctx, tbl_ptr_addr, &item_table) ||
        item_table < 0x00100000u) {
        return false;
    }
    uint32_t item_ptr = item_table + (uint32_t)eq_item_id * 0x38u;
    uint8_t wtype = 0xFFu;
    if (!safe_read8(ctx, item_ptr + 0x18u, &wtype)) return false;
    if (wtype >= 5u && wtype != 6u && wtype != 7u && wtype != 8u) {
        /* Staff (5) or consumable/non-weapon (9+): let vanilla display "--"; keep Stones (6/7) & Monster Claws (8)! */
        return false;
    }

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    uint32_t jp = 0;
    uint8_t stats[8] = {0};
    read_unit_base_stats(ctx, unit_ptr, stats, &jp);

    /* Include Awakening Pair-Up stat boosts + 5e partner role bonus if physically Paired Up */
    uint32_t u_flags = 0, pair_ptr = 0;
    safe_read32(ctx, unit_ptr + 0x94u, &u_flags);
    safe_read32(ctx, unit_ptr + 0x70u, &pair_ptr);
    if ((u_flags & 0x02u) != 0 && pair_ptr >= 0x00100000u) {
        uint8_t p_stats[8] = {0};
        uint32_t p_jp = 0;
        read_unit_base_stats(ctx, pair_ptr, p_stats, &p_jp);
        uint8_t sup_rank = query_support_rank(ctx, cfg, unit_ptr, pair_ptr);
        for (uint32_t i = 1; i < 8; ++i) {
            int32_t tier = (p_stats[i] >= 30u) ? 3 : (p_stats[i] >= 20u) ? 2 : (p_stats[i] >= 10u) ? 1 : 0;
            int32_t jb = 0;
            if (p_jp) {
                uint8_t jb_raw = 0;
                if (safe_read8(ctx, p_jp + 0x38u + i, &jb_raw)) jb = (int32_t)(int8_t)jb_raw;
            }
            int32_t bonus = tier + jb + ((jb != 0) ? (int32_t)((sup_rank + 1u) / 2u) : 0);
            int32_t total = (int32_t)stats[i] + bonus;
            if (total < 0) total = 0;
            if (total > 99) total = 99;
            stats[i] = (uint8_t)total;
        }
        if (cfg && cfg->enable_5e_pairup) {
            int pjidx = fe5e_job_ptr_to_idx(ctx, p_jp);
            out->pair_active       = true;
            out->pair_job_idx      = (pjidx >= 0) ? (uint8_t)pjidx : 0u;
            out->pair_support_rank = sup_rank;
        }
    }

    out->hp_max      = stats[0];
    out->fe_str      = stats[1];
    out->fe_mag      = stats[2];
    out->fe_skl      = stats[3];
    out->fe_spd      = stats[4];
    out->fe_lck      = stats[5];
    out->fe_def      = stats[6];
    out->fe_res      = stats[7];
    int jidx = fe5e_job_ptr_to_idx(ctx, jp);
    out->class_id    = (jidx >= 0) ? (uint8_t)jidx : 0u;
    out->is_promoted = fe5e_job_is_promoted(out->class_id) ? 1u : 0u;
    safe_read8(ctx, unit_ptr + 0x8Du, &out->level);
    if (out->level == 0) out->level = 1;
    safe_read8(ctx, unit_ptr + 0x8Fu, &out->hp_current);
    populate_snapshot_weapon_from_item_ptr(ctx, item_ptr, eq_item_id, out);
    out->weapon_type = wtype;
    out->is_magic    = (wtype == 4u); /* Tome */
    if (wtype < 6u) {
        out->unit_weapon_wexp = read_effective_weapon_wexp(ctx, unit_ptr, wtype);
    }
    apply_standalone_auras_and_skills(ctx, unit_ptr, out);
    return true;
}

static char wexp_to_rank_char(uint8_t wexp) {
    if (wexp >= FE5E_WEXP_A) return 'A';
    if (wexp >= FE5E_WEXP_B) return 'B';
    if (wexp >= FE5E_WEXP_C) return 'C';
    if (wexp >= FE5E_WEXP_D) return 'D';
    if (wexp >= FE5E_WEXP_E) return 'E';
    return '-';
}

static void populate_forecast_side_ui(
    Context *ctx,
    const Fe5eDebugConfig *cfg,
    uint32_t atk_ptr,
    uint32_t def_ptr,
    ForecastSideUi5e *out
) {
    memset(out, 0, sizeof(*out));
    GuestBattleSide atk = read_battle_side(ctx, atk_ptr);
    GuestBattleSide def = read_battle_side(ctx, def_ptr);
    if (!side_can_attack(&atk, &def)) return;
    apply_bg3_positional_mods(ctx, cfg, &atk, &def);

    Fe5eMatchupModifiers mods = resolve_matchup_mods(cfg, &atk.snap, &def.snap);
    Fe5ePairUpBonus pu = fe5e_compute_pairup_bonus(&atk.snap);
    bool has_luck = fe5e_has_halfling_luck(atk.snap.fe_lck);
    uint8_t crit_thr = fe5e_effective_crit_threshold(&atk.snap);
    int32_t atk_bonus = fe5e_compute_effective_attack_bonus(&atk.snap, &def.snap) + (int32_t)mods.wt_atk_mod + (int32_t)mods.elev_atk_mod;
    int32_t target_ac = fe5e_compute_effective_ac(&atk.snap, &def.snap);

    out->valid        = true;
    out->dp           = fe5e_compute_damage_profile(&atk.snap, &def.snap);
    out->mods         = mods;
    out->pu           = pu;
    out->mode         = mods.mode;
    out->atk_bonus    = atk_bonus;
    out->target_ac    = target_ac;
    out->wpn_ench     = fe5e_weapon_enchant_bonus(atk.snap.weapon_wexp, atk.snap.weapon_might);
    out->wpn_acc      = fe5e_weapon_acc_bonus(atk.snap.weapon_id);
    out->forge_hit    = fe5e_forge_hit_bonus(atk.snap.forge_hit_pips);
    out->forge_dmg    = fe5e_forge_dmg_bonus(atk.snap.forge_mt_pips);
    out->forge_crit   = fe5e_forge_crit_bonus(atk.snap.forge_crit_pips);
    uint8_t req_wexp  = fe5e_weapon_effective_req_wexp(atk.snap.weapon_id, atk.snap.weapon_wexp);
    out->rank_atk     = fe5e_rank_atk_bonus_ex(atk.snap.unit_weapon_wexp, req_wexp);
    out->rank_dmg     = fe5e_rank_dmg_bonus_ex(atk.snap.unit_weapon_wexp, req_wexp);
    out->mastery_tier = fe5e_weapon_mastery_tier(atk.snap.unit_weapon_wexp, req_wexp);
    out->armor_pierce = fe5e_effective_ac_pierce(mods.eff_mask);
    out->atk_aura_atk  = atk.snap.aura_atk_mod;
    out->def_aura_ac   = def.snap.aura_ac_mod;
    out->atk_aura_crit = atk.snap.aura_crit_bonus;
    out->atk_skill_atk    = atk.snap.skill_atk_mod;
    out->atk_skill_dmg    = atk.snap.skill_dmg_mod;
    out->atk_skill_crit   = atk.snap.skill_crit_bonus;
    out->atk_skill_dice_c = out->dp.skill_dice_count;
    out->atk_skill_dice_s = out->dp.skill_dice_sides;
    out->def_skill_ac     = def.snap.skill_ac_mod;
    out->crit_thr      = crit_thr;
    out->unit_wexp    = atk.snap.unit_weapon_wexp;
    out->hit_pct      = fe5e_calc_hit_chance_pct_bless(atk_bonus, target_ac, mods.mode, has_luck, pu.bless_die);
    out->crit_pct     = fe5e_calc_crit_chance_pct_ex(crit_thr, mods.mode, has_luck);
    out->has_luck     = has_luck;
    out->wt_mode      = cfg->weapon_triangle_mode;

    if (out->dp.save_type != FE5E_SAVE_NONE) {
        out->save_mod      = fe5e_compute_save_mod(&def.snap, out->dp.save_type);
        out->hit_pct       = fe5e_calc_save_fail_pct(out->dp.save_dc, out->save_mod);
        out->crit_pct      = 0u;
        out->crit_thr      = FE5E_CRIT_NAT_ROLL;
        out->mode          = FE5E_ROLL_NORMAL;
        out->mods.canceled = false;
    }

    /* Live hot-reload sync: update BattleSide Hit% & Crit% so WT flip-flop updates on screen immediately! */
    if (cfg->enable_5e_hit_forecast) {
        safe_write32(ctx, atk_ptr + 0x24u, (uint32_t)out->hit_pct);
        safe_write32(ctx, atk_ptr + 0x28u, (uint32_t)out->crit_pct);
    }
}

void f_001FD9B0(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x001FD9B0u);
    if (is_entry) {
        fe5e_debug_poll();
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t proc = ctx->r[0];
        if (cfg->enable_5e_forecast_ui && proc >= 0x00100000u) {
            ForecastSideUi5e tmp[2];
            populate_forecast_side_ui(ctx, cfg, proc + 0x350u, proc + 0x40Cu, &tmp[0]);
            populate_forecast_side_ui(ctx, cfg, proc + 0x40Cu, proc + 0x350u, &tmp[1]);
            /*
             * Preserve last valid forecast across the final closing/fade-out frame when entering combat
             * (when Awakening tears down proc+0x350 before the last f_00416854 draw) so static numbers never flash!
             */
            if (tmp[0].valid || tmp[1].valid) {
                g_top_fc[0] = tmp[0];
                g_top_fc[1] = tmp[1];
            }
        }
    }

    __orig_f_001FD9B0(ctx);
}

void f_002E169C(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002E169Cu);
    if (is_entry) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t info_ptr = ctx->r[2];
        uint32_t side_idx = ctx->r[3];
        if (cfg->enable_5e_forecast_ui && info_ptr >= 0x00100000u && side_idx < 2u) {
            uint32_t atk_ptr = info_ptr + side_idx * 0xBCu;
            uint32_t def_ptr = info_ptr + (1u - side_idx) * 0xBCu;
            ForecastSideUi5e tmp;
            populate_forecast_side_ui(ctx, cfg, atk_ptr, def_ptr, &tmp);
            if (tmp.valid) {
                g_bot_fc = tmp;
                g_in_bot_fc = true;
            }
        } else {
            g_in_bot_fc = false;
        }
    }

    __orig_f_002E169C(ctx);

    if (ctx->exit == EXIT_NONE && is_entry) {
        g_in_bot_fc = false;
    }
}

static bool is_unit_camp_trainable(Context *ctx, uint32_t unit_ptr, int *out_disp_target, int *out_floor_ilv);
static bool is_outside_active_battle(Context *ctx);

static uint32_t g_bow_table_base  = 0u;
static int      g_bow_applied     = -1;
static uint8_t  g_bow_orig_min[256];
static uint8_t  g_bow_orig_max[256];
static bool     g_bow_is_bow[256];

static uint32_t g_wexp_wld_base          = 0u;
static uint32_t g_wexp_items_base        = 0u;
static uint32_t g_wexp_jobs_base         = 0u;
static uint32_t g_wexp_person_hdrs[4]    = { 0u, 0u, 0u, 0u };
static uint32_t g_wexp_person_cnts[4]    = { 0u, 0u, 0u, 0u };
static uint32_t g_wexp_person_hashes[4]  = { 0u, 0u, 0u, 0u };
static uint32_t g_sup_person_hdr         = 0u;

static uint32_t hash_person_table_wexp(Context *ctx, uint32_t pbase, uint32_t pcnt) {
    uint32_t h = 2166136261u;
    for (uint32_t i = 0u; i < pcnt; ++i) {
        uint32_t pp = pbase + i * 0x238u;
        for (uint32_t wt = 0u; wt < 6u; ++wt) {
            uint8_t pw = 0u;
            if (!safe_read8(ctx, pp + 0x3Eu + wt, &pw)) return 0u;
            h ^= (uint32_t)pw;
            h *= 16777619u;
        }
    }
    return (h == 0u) ? 1u : h;
}

static bool fe5e_person_ptr_table_synced(uint32_t pp) {
    if (pp < 0x00100000u) return false;
    for (int s = 0; s < 4; ++s) {
        if (g_wexp_person_hdrs[s] < 0x00100000u || g_wexp_person_cnts[s] == 0u) continue;
        uint32_t pbase = g_wexp_person_hdrs[s] + 8u;
        uint32_t pend  = pbase + g_wexp_person_cnts[s] * 0x238u;
        if (pp >= pbase && pp < pend) return true;
    }
    return false;
}

/* Guarantee a unit's effective WEXP is never below its own patched PersonData+0x3E starting rank
 * (heals already-recruited units in existing saves like Lon'qu C Sword as well as first-spawn units). */
static void fe5e_enforce_unit_min_person_wexp(Context *ctx, uint32_t u) {
    if (!ctx || u < 0x00100000u || g_wexp_jobs_base == 0u) return;
    uint32_t pp = 0u, jp = 0u;
    if (!safe_read32(ctx, u + 0x64u, &pp) || !fe5e_person_ptr_table_synced(pp)) return;
    if (!safe_read32(ctx, u + 0x68u, &jp) || jp < 0x00100000u) return;

    int fixed = 0;
    for (uint32_t wt = 0u; wt < 6u; ++wt) {
        uint8_t pw = 0u, jw = 0u, ub = 0u;
        if (!safe_read8(ctx, pp + 0x3Eu + wt, &pw) || pw == 0u) continue;
        if (!safe_read8(ctx, jp + 0x54u + wt, &jw)) continue;
        if (!safe_read8(ctx, u + 0xBEu + wt, &ub)) continue;
        if (jw > 0u) {
            uint32_t eff = (uint32_t)jw + (uint32_t)ub;
            if (eff < (uint32_t)pw && guest_span_writable(ctx, u + 0xBEu + wt, 1u)) {
                mem_write8(ctx, u + 0xBEu + wt, (uint8_t)(pw - jw));
                fixed++;
            }
        } else if (pw > 1u) {
            uint8_t min_off = (uint8_t)(pw - 1u);
            if (ub < min_off && guest_span_writable(ctx, u + 0xBEu + wt, 1u)) {
                mem_write8(ctx, u + 0xBEu + wt, min_off);
                fixed++;
            }
        }
    }
    if (fixed > 0) {
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_CORE,
            "[5E WEXP] Restored %d starting weapon rank(s) on unit 0x%08X to match PersonData+0x3E",
            fixed, u
        );
    }
}

static void fe5e_enforce_all_units_min_person_wexp(Context *ctx) {
    if (!ctx || g_wexp_jobs_base == 0u) return;
    uint32_t pool_base = 0u;
    if (!safe_read32(ctx, 0x004D1104u, &pool_base) || pool_base < 0x00100000u) return;
    for (uint32_t fac = 0u; fac < 4u; ++fac) {
        uint32_t u = 0u;
        if (!safe_read32(ctx, pool_base + fac * 0x0Cu, &u)) continue;
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 128) {
            fe5e_enforce_unit_min_person_wexp(ctx, u);
            uint32_t nxt = 0u;
            if (!safe_read32(ctx, u + 0x0Cu, &nxt) || nxt == u) break;
            u = nxt;
        }
    }
}

/*
 * Patch Awakening's live RAM tables once per GameData load for:
 *   1. Padded 201-WEXP Weapon Proficiency Track:
 *        - WeaponLevelData (*0x004D0C18): { 166, 106, 56, 16, 1 } (A, B, C, D, E)
 *        - ItemData + 0x1C (req_wexp for wtype 0..5): 1/16/36/61/91 -> 1/16/56/106/166
 *        - JobData  + 0x54[0..5] (class starting WEXP): 1/16/36/61/91 -> 1/16/56/106/166
 *        - PersonData[0..3] + 0x3E[0..5] (character starting WEXP): vanilla -> padded rank
 *   2. 2x Support Requirement Nerf:
 *        - PersonData + 0x88 + slot*8 + {4..7} (C/B/A/S thresholds): exact 2x points per rank
 */
static void fe5e_sync_wexp_and_support_tables_ex(Context *ctx, bool force_person_recheck, uint32_t hint_job_ptr) {
    if (!ctx) return;
    bool newly_synced_wexp = false;

    /* 1a. Patch WeaponLevelData (*0x004D0C18, 5 bytes: [0]=A, [1]=B, [2]=C, [3]=D, [4]=E) */
    uint32_t wld = 0u;
    if (safe_read32(ctx, 0x004D0C18u, &wld) && wld >= 0x00100000u && wld != g_wexp_wld_base) {
        uint8_t b0 = 0u, b4 = 0u;
        if (safe_read8(ctx, wld + 0u, &b0) && safe_read8(ctx, wld + 4u, &b4) &&
            b0 >= 80u && b4 == 1u && guest_span_writable(ctx, wld, 5u)) {
            mem_write8(ctx, wld + 0u, FE5E_WEXP_A); /* 166 */
            mem_write8(ctx, wld + 1u, FE5E_WEXP_B); /* 106 */
            mem_write8(ctx, wld + 2u, FE5E_WEXP_C); /*  56 */
            mem_write8(ctx, wld + 3u, FE5E_WEXP_D); /*  16 */
            mem_write8(ctx, wld + 4u, FE5E_WEXP_E); /*   1 */
            g_wexp_wld_base = wld;
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_CORE,
                "[5E WEXP] Patched WeaponLevelData @ 0x%08X (was A=%u -> E=1, D=16, D+=36, C=56, C+=81, B=106, B+=136, A=166, A+=201)",
                wld, (unsigned)b0
            );
        }
    }

    /* 1b. Patch ItemData + 0x1C (required weapon rank WEXP for wtype 0..5) */
    uint32_t tbl_ptr_addr = 0u, item_table = 0u;
    if (safe_read32(ctx, 0x002F55ACu, &tbl_ptr_addr) && tbl_ptr_addr >= 0x00100000u &&
        safe_read32(ctx, tbl_ptr_addr, &item_table) && item_table >= 0x004B6000u &&
        item_table != g_wexp_items_base) {
        int ipatched = 0;
        for (uint32_t i = 0u; i < 220u; ++i) {
            uint32_t ip = item_table + i * 0x38u;
            uint8_t wtype = 0xFFu, req = 0u;
            if (!safe_read8(ctx, ip + 0x18u, &wtype)) break;
            if (wtype <= 5u && safe_read8(ctx, ip + 0x1Cu, &req) && req > 0u) {
                uint8_t mapped = fe5e_remap_vanilla_wexp_threshold(req);
                if (mapped != req && guest_span_writable(ctx, ip + 0x1Cu, 1u)) {
                    mem_write8(ctx, ip + 0x1Cu, mapped);
                    ipatched++;
                }
            }
        }
        g_wexp_items_base = item_table;
        if (ipatched > 0) {
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_CORE,
                "[5E WEXP] Remapped %d ItemData req_wexp entries to padded 201-WEXP track",
                ipatched
            );
        }
    }

    /* 1c. Patch JobData + 0x54[0..5] (class starting base WEXP so Great Knight B Lance stays B, etc.) */
    if (g_wexp_jobs_base == 0u) {
        uint32_t any_jp = (hint_job_ptr >= 0x00100000u) ? hint_job_ptr : 0u;
        if (any_jp < 0x00100000u && g_status_unit_ptr >= 0x00100000u) {
            safe_read32(ctx, g_status_unit_ptr + 0x68u, &any_jp);
        }
        if (any_jp < 0x00100000u) {
            uint32_t pool_base = 0u;
            if (safe_read32(ctx, 0x004D1104u, &pool_base) && pool_base >= 0x00100000u) {
                for (uint32_t fac = 0u; fac < 4u && any_jp < 0x00100000u; ++fac) {
                    uint32_t u = 0u;
                    if (safe_read32(ctx, pool_base + fac * 0x0Cu, &u) && u >= 0x00100000u) {
                        safe_read32(ctx, u + 0x68u, &any_jp);
                    }
                }
            }
        }
        if (any_jp >= 0x00100000u) {
            /* Walk backwards in 0x80 stride (max 83 jobs) to locate JobData[0] = JID_ロード男 */
            uint32_t job_base = 0u;
            for (uint32_t step = 0u; step < 84u; ++step) {
                uint32_t cand = any_jp - step * 0x80u;
                if (cand < 0x00100000u) break;
                uint32_t jid_ptr = 0u;
                if (!safe_read32(ctx, cand + 0x08u, &jid_ptr) || jid_ptr < 0x00100000u) continue;
                char jid[20];
                bool ok = true;
                for (uint32_t k = 0u; k < sizeof(jid) - 1u; ++k) {
                    uint8_t ch = 0u;
                    if (!safe_read8(ctx, jid_ptr + k, &ch)) { ok = false; break; }
                    jid[k] = (char)ch;
                    if (ch == 0u) break;
                }
                jid[sizeof(jid) - 1u] = '\0';
                if (ok && strcmp(jid, "JID_\x83\x8d\x81\x5b\x83\x68\x92\x6a") == 0) {
                    job_base = cand;
                    break;
                }
            }
            if (job_base >= 0x00100000u) {
                int jpatched = 0;
                for (uint32_t j = 0u; j < 83u; ++j) {
                    uint32_t jp = job_base + j * 0x80u;
                    for (uint32_t wt = 0u; wt < 6u; ++wt) {
                        uint8_t bw = 0u;
                        if (safe_read8(ctx, jp + 0x54u + wt, &bw) && bw > 0u) {
                            uint8_t mapped = fe5e_remap_vanilla_wexp_threshold(bw);
                            if (mapped != bw && guest_span_writable(ctx, jp + 0x54u + wt, 1u)) {
                                mem_write8(ctx, jp + 0x54u + wt, mapped);
                                jpatched++;
                            }
                        }
                    }
                }
                g_wexp_jobs_base = job_base;
                newly_synced_wexp = true;
                fe5e_log_cat(
                    FE5E_LVL_INFO, FE5E_CAT_CORE,
                    "[5E WEXP] Remapped %d JobData starting WEXP entries (JobData[0]=0x%08X)",
                    jpatched, job_base
                );
            }
        }
    }

    /* 1d. Patch PersonData[0..3] + 0x3E[0..5] (character starting weapon ranks across static.bin +
     * chapter/DLC PersonData tables) so every recruit (Lon'qu C Sword, Frederick B Lance, Say'ri A, etc.)
     * spawns with their exact original developer weapon rank and can wield their default weapons!
     * Post-patch FNV-1a checksum guarantees chapter reloads at reused heap addresses re-patch cleanly
     * while already-patched tables are NEVER double-patched. */
    for (uint32_t slot = 0u; slot < 4u; ++slot) {
        uint32_t phdr = 0u;
        if (!safe_read32(ctx, 0x00502738u + slot * 4u, &phdr) || phdr < 0x00100000u) {
            g_wexp_person_hdrs[slot]   = 0u;
            g_wexp_person_cnts[slot]   = 0u;
            g_wexp_person_hashes[slot] = 0u;
            continue;
        }
        uint32_t pcnt = 0u;
        if (!safe_read32(ctx, phdr + 4u, &pcnt) || pcnt == 0u || pcnt > 512u) continue;
        uint32_t pbase = phdr + 8u;

        bool same_meta = (phdr == g_wexp_person_hdrs[slot] && pcnt == g_wexp_person_cnts[slot]);
        if (same_meta && !force_person_recheck) continue;
        if (same_meta) {
            uint32_t cur_h = hash_person_table_wexp(ctx, pbase, pcnt);
            if (cur_h != 0u && cur_h == g_wexp_person_hashes[slot]) continue;
        }

        int ppatched = 0;
        for (uint32_t i = 0u; i < pcnt; ++i) {
            uint32_t pp = pbase + i * 0x238u;
            for (uint32_t wt = 0u; wt < 6u; ++wt) {
                uint8_t pw = 0u;
                if (safe_read8(ctx, pp + 0x3Eu + wt, &pw) && pw > 0u) {
                    uint8_t mapped = fe5e_remap_vanilla_person_wexp(pw);
                    if (mapped != pw && guest_span_writable(ctx, pp + 0x3Eu + wt, 1u)) {
                        mem_write8(ctx, pp + 0x3Eu + wt, mapped);
                        ppatched++;
                    }
                }
            }
        }
        g_wexp_person_hdrs[slot]   = phdr;
        g_wexp_person_cnts[slot]   = pcnt;
        g_wexp_person_hashes[slot] = hash_person_table_wexp(ctx, pbase, pcnt);
        newly_synced_wexp = true;
        if (ppatched > 0) {
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_CORE,
                "[5E WEXP] Remapped %d PersonData[%u] starting WEXP entries (%u characters @ 0x%08X)",
                ppatched, slot, pcnt, phdr
            );
        }
    }

    if (newly_synced_wexp && g_wexp_jobs_base != 0u) {
        fe5e_enforce_all_units_min_person_wexp(ctx);
    }

    /* 2. Patch PersonData Support thresholds (*0x00502738) for exact 2x Support pacing */
    uint32_t person_hdr = 0u;
    if (safe_read32(ctx, 0x00502738u, &person_hdr) && person_hdr >= 0x00100000u &&
        person_hdr != g_sup_person_hdr) {
        uint32_t pcnt = 0u;
        if (safe_read32(ctx, person_hdr + 4u, &pcnt) && pcnt > 0u && pcnt <= 256u) {
            int sp_patched = 0;
            uint32_t pbase = person_hdr + 8u;
            for (uint32_t i = 0u; i < pcnt; ++i) {
                uint32_t pp = pbase + i * 0x238u;
                for (uint32_t s = 0u; s < 52u; ++s) {
                    uint32_t ent = pp + 0x88u + s * 8u;
                    uint32_t pid_ptr = 0u;
                    if (!safe_read32(ctx, ent, &pid_ptr) || pid_ptr == 0u) continue;
                    for (int k = 0; k < 4; ++k) {
                        uint8_t thr = 0u;
                        if (safe_read8(ctx, ent + 4u + (uint32_t)k, &thr) && thr > 0u && thr < 99u) {
                            uint8_t doubled = fe5e_double_support_threshold(thr, k);
                            if (doubled != thr && guest_span_writable(ctx, ent + 4u + (uint32_t)k, 1u)) {
                                mem_write8(ctx, ent + 4u + (uint32_t)k, doubled);
                                sp_patched++;
                            }
                        }
                    }
                }
            }
            g_sup_person_hdr = person_hdr;
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_CORE,
                "[5E SUP] Doubled %d Support rank thresholds across %u PersonData entries (2x pacing)",
                sp_patched, pcnt
            );
        }
    }
}

static void fe5e_sync_wexp_and_support_tables(Context *ctx) {
    fe5e_sync_wexp_and_support_tables_ex(ctx, false, 0u);
}

/* Yield-safe hooks on Unit::CreateFromDispos (f_002DD940) and Unit::InitFromPerson (f_002CF66C):
 * guarantee PersonData+0x3E, JobData+0x54, and WeaponLevelData are synced BEFORE any new recruit,
 * child, boss, or enemy computes Unit+0xBE, and verify min PersonData WEXP on exit! */
static uint32_t g_dispos_init_unit = 0u;
static uint32_t g_person_init_unit = 0u;

void f_002DD940(Context *ctx) {
    if (ctx->r[15] == 0x002DD940u) {
        g_dispos_init_unit = ctx->r[0];
        fe5e_sync_wexp_and_support_tables_ex(ctx, true, 0u);
    }
    __orig_f_002DD940(ctx);
    if (ctx->exit == EXIT_NONE && g_dispos_init_unit >= 0x00100000u) {
        uint32_t u = g_dispos_init_unit;
        g_dispos_init_unit = 0u;
        uint32_t jp = 0u;
        if (g_wexp_jobs_base == 0u && safe_read32(ctx, u + 0x68u, &jp) && jp >= 0x00100000u) {
            fe5e_sync_wexp_and_support_tables_ex(ctx, false, jp);
        }
        fe5e_enforce_unit_min_person_wexp(ctx, u);
    }
}

void f_002CF66C(Context *ctx) {
    if (ctx->r[15] == 0x002CF66Cu) {
        g_person_init_unit = ctx->r[0];
        fe5e_sync_wexp_and_support_tables_ex(ctx, true, 0u);
    }
    __orig_f_002CF66C(ctx);
    if (ctx->exit == EXIT_NONE && g_person_init_unit >= 0x00100000u) {
        uint32_t u = g_person_init_unit;
        g_person_init_unit = 0u;
        uint32_t jp = 0u;
        if (g_wexp_jobs_base == 0u && safe_read32(ctx, u + 0x68u, &jp) && jp >= 0x00100000u) {
            fe5e_sync_wexp_and_support_tables_ex(ctx, false, jp);
        }
        fe5e_enforce_unit_min_person_wexp(ctx, u);
    }
}

/*
 * Patch Awakening's live ItemData table (*(*0x002F55AC), stride 0x38) so Bows (wtype == 3)
 * use BG3 tactical ranges:
 *   - Standard Bows (vanilla 2-2) -> 1-3 range (point-blank allowed with Threatened DIS!)
 *   - Long-Range Bows (vanilla 2-3: Longbow, Double Bow, Towering Bow) -> 1-4 range
 * Hot-toggleable via `enable_5e_bow_range`; Tomes remain untouched for now.
 */
void fe5e_sync_bow_ranges(Context *ctx) {
    fe5e_sync_wexp_and_support_tables_ex(ctx, false, 0u);
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    int desired = (cfg && cfg->enable_5e_bow_range) ? 1 : 0;

    uint32_t tbl_ptr_addr = 0u, item_table = 0u;
    if (!safe_read32(ctx, 0x002F55ACu, &tbl_ptr_addr) || tbl_ptr_addr < 0x00100000u) return;
    if (!safe_read32(ctx, tbl_ptr_addr, &item_table) || item_table < 0x004B6000u) return;

    if (item_table != g_bow_table_base) {
        memset(g_bow_is_bow, 0, sizeof(g_bow_is_bow));
        int uses_patched = 0;
        for (uint32_t i = 0u; i < 220u; ++i) {
            uint32_t ip = item_table + i * 0x38u;
            uint8_t wtype = 0xFFu, rmin = 0u, rmax = 0u;
            if (!safe_read8(ctx, ip + 0x18u, &wtype)) break;
            if (wtype == 3u && safe_read8(ctx, ip + 0x23u, &rmin) && safe_read8(ctx, ip + 0x24u, &rmax)) {
                if (rmin >= 2u && rmax >= 2u && rmax <= 6u) {
                    g_bow_is_bow[i]   = true;
                    g_bow_orig_min[i] = rmin;
                    g_bow_orig_max[i] = rmax;
                }
            }
            /* Patch 5e max-uses overrides (ItemData+0x1F): Potions (2/1/1) & Arc spells (20) */
            uint8_t id_lo = 0u, id_hi = 0u;
            if (safe_read8(ctx, ip + 0x14u, &id_lo) && safe_read8(ctx, ip + 0x15u, &id_hi)) {
                uint16_t iid = (uint16_t)(id_lo | ((uint16_t)id_hi << 8));
                uint8_t want_uses = fe5e_get_item_max_uses_override(iid);
                if (want_uses > 0u && guest_span_writable(ctx, ip + 0x1Fu, 1u)) {
                    mem_write8(ctx, ip + 0x1Fu, want_uses);
                    uses_patched++;
                }
            }
        }
        g_bow_table_base = item_table;
        if (uses_patched > 0) {
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_CORE,
                "[5E ITEMS] Patched %d ItemData max_uses entries (Potions 2/1/1, Arc spells 20)",
                uses_patched
            );
        }
    }

    /* Clamp live unit inventory slot uses down to 5e max_uses overrides (so existing saves match!) */
    uint32_t pool_base = 0u;
    if (safe_read32(ctx, 0x004D1104u, &pool_base) && pool_base >= 0x00100000u) {
        for (uint32_t fac = 0u; fac < 3u; ++fac) {
            uint32_t u = 0u;
            if (!safe_read32(ctx, pool_base + fac * 0x0Cu, &u)) continue;
            int guard = 0;
            while (u >= 0x00100000u && guard++ < 128) {
                for (uint32_t s = 0u; s < 5u; ++s) {
                    uint32_t sa = u + 0xA0u + s * 4u;
                    uint8_t ilo = 0u, ihi = 0u, cur_u = 0u;
                    if (!safe_read8(ctx, sa, &ilo) || !safe_read8(ctx, sa + 1u, &ihi) ||
                        !safe_read8(ctx, sa + 2u, &cur_u)) continue;
                    uint16_t iid = (uint16_t)(ilo | ((uint16_t)ihi << 8));
                    uint8_t cap = fe5e_get_item_max_uses_override(iid);
                    if (cap > 0u && cur_u > cap && guest_span_writable(ctx, sa + 2u, 1u)) {
                        mem_write8(ctx, sa + 2u, cap);
                    }
                }
                uint32_t next_u = 0u;
                if (!safe_read32(ctx, u + 0x0Cu, &next_u)) break;
                u = next_u;
            }
        }
    }

    if (item_table == g_bow_table_base && desired == g_bow_applied) return;

    int patched = 0;
    for (uint32_t i = 0u; i < 220u; ++i) {
        if (!g_bow_is_bow[i]) continue;
        uint32_t ip = item_table + i * 0x38u;
        uint8_t new_min = desired ? 1u : g_bow_orig_min[i];
        uint8_t new_max = desired ? (uint8_t)(g_bow_orig_max[i] + 1u) : g_bow_orig_max[i];
        if (guest_span_writable(ctx, ip + 0x23u, 2u)) {
            mem_write8(ctx, ip + 0x23u, new_min);
            mem_write8(ctx, ip + 0x24u, new_max);
            patched++;
        }
    }
    g_bow_applied = desired;
    if (patched > 0) {
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_CORE,
            "[5E BOWS] %s %d bow ItemData entries (1-3 Standard / 1-4 Longbow)",
            desired ? "Patched" : "Restored vanilla", patched
        );
    }
}

/* Capture displayed Unit* and panel proc for Bottom-Screen Unit Stat Sheet */
static uint32_t g_status_hp_restore_unit = 0u;
static uint8_t  g_status_hp_restore_val  = 0u;

void f_001F1428(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x001F1428u);
    if (is_entry) {
        g_status_hp_restore_unit = 0u;
        uint32_t obj = ctx->r[0];
        uint32_t uptr = 0;
        if (obj >= 0x00100000u && safe_read32(ctx, obj + 0x08u, &uptr) && uptr >= 0x00100000u) {
            g_status_unit_ptr = uptr;
            g_status_proc     = obj;
        }
        fe5e_sync_bow_ranges(ctx);
        if (uptr >= 0x00100000u) {
            fe5e_enforce_unit_min_person_wexp(ctx, uptr);
            /* Temporarily display true 0 HP so Bottom-Screen HP bar renders completely empty! */
            if (fe5e_downed_is_downed(uptr) && guest_span_writable(ctx, uptr + 0x8Fu, 1u)) {
                uint8_t cur_hp = 0u;
                if (safe_read8(ctx, uptr + 0x8Fu, &cur_hp) && cur_hp > 0u) {
                    g_status_hp_restore_unit = uptr;
                    g_status_hp_restore_val  = cur_hp;
                    mem_write8(ctx, uptr + 0x8Fu, 0u);
                }
            }
        }
    }
    __orig_f_001F1428(ctx);
    if (ctx->exit == EXIT_NONE && g_status_hp_restore_unit >= 0x00100000u) {
        if (guest_span_writable(ctx, g_status_hp_restore_unit + 0x8Fu, 1u)) {
            mem_write8(ctx, g_status_hp_restore_unit + 0x8Fu, g_status_hp_restore_val);
        }
        g_status_hp_restore_unit = 0u;
        g_status_hp_restore_val  = 0u;
    }
}

static uint32_t query_pairup_target_unit(Context *ctx) {
    uint32_t p1 = 0, p2 = 0, p3 = 0;
    if (!safe_read32(ctx, 0x001FE9A4u, &p1) || p1 < 0x00100000u) return 0u;
    if (!safe_read32(ctx, p1, &p2) || p2 < 0x00100000u) return 0u;
    if (!safe_read32(ctx, p2 + 0x0Cu, &p3) || p3 < 0x00100000u) return 0u;

    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr13 = ctx->r[13], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 200000;
    ctx->exit   = EXIT_NONE;
    ctx->r[0]   = p3;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x002EBEC8u;
    f_002EBEC8(ctx);
    uint32_t res = ctx->r[0];

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = sr13; ctx->r[14] = sr14; ctx->r[15] = sr15;
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
    return res;
}

static void format_pairup_effect_short(const Fe5ePairUpBonus *pu, char *out, size_t sz) {
    if (!pu || !pu->active) { snprintf(out, sz, "None"); return; }
    if (pu->bless_die > 0u && pu->ac_bonus > 0)
        snprintf(out, sz, "+1d%u Bless, +%dAC", (unsigned)pu->bless_die, (int)pu->ac_bonus);
    else if (pu->bless_die > 0u)
        snprintf(out, sz, "+1d%u Bless", (unsigned)pu->bless_die);
    else if (pu->ac_bonus > 0 && pu->dmg_reduction > 0)
        snprintf(out, sz, "+%dAC, -%d Dmg", (int)pu->ac_bonus, (int)pu->dmg_reduction);
    else if (pu->ac_bonus > 0)
        snprintf(out, sz, "+%d AC", (int)pu->ac_bonus);
    else if (pu->crit_threshold < 20u && pu->atk_bonus > 0)
        snprintf(out, sz, "Crit %u+, +%d Atk", (unsigned)pu->crit_threshold, (int)pu->atk_bonus);
    else if (pu->crit_threshold < 20u)
        snprintf(out, sz, "Crit %u-20", (unsigned)pu->crit_threshold);
    else if (pu->dmg_dice_count > 0u && pu->atk_bonus > 0)
        snprintf(out, sz, "+%ud%u Dmg, +%d Atk", (unsigned)pu->dmg_dice_count, (unsigned)pu->dmg_dice_sides, (int)pu->atk_bonus);
    else if (pu->dmg_dice_count > 0u)
        snprintf(out, sz, "+%ud%u Dmg", (unsigned)pu->dmg_dice_count, (unsigned)pu->dmg_dice_sides);
    else if (pu->dmg_bonus > 0)
        snprintf(out, sz, "+%d Dmg", (int)pu->dmg_bonus);
    else if (pu->atk_bonus > 0)
        snprintf(out, sz, "+%d Atk", (int)pu->atk_bonus);
    else
        snprintf(out, sz, "Support");
}

/*
 * Pair-Up Preview Hook (f_001FE5B8): renders a clean, shadowed top-left 5e Pair-Up breakdown
 * in Awakening's small UI font (UI_S = Style 3) showing Partner Role, Passive Bonus,
 * Damage, Hit Roll, AC, and Dual Strike/Guard % BEFORE committing to Pair Up!
 */
void f_001FE5B8(Context *ctx) {
    if (ctx->r[15] == 0x001FE5B8u) {
        fe5e_debug_poll();
        g_pu_active   = true;
        g_pu_proc     = ctx->r[0];
        g_pu_saved_lr = ctx->r[14];
    }

    __orig_f_001FE5B8(ctx);

    /* Wait until f_001FE5B8 truly returns to its caller (safe across EXIT_BUDGET yields & indirect calls) */
    if (ctx->exit != EXIT_NONE || !g_pu_active || ctx->r[15] != g_pu_saved_lr) return;
    g_pu_active = false;
    uint32_t proc = g_pu_proc;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_pairup || !cfg->enable_5e_forecast_ui || proc < 0x00100000u) return;

    uint32_t holder = 0, lead_ptr = 0;
    if (!safe_read32(ctx, proc + 0x344u, &holder) || holder < 0x00100000u) return;
    if (!safe_read32(ctx, holder, &lead_ptr) || lead_ptr < 0x00100000u) return;
    uint32_t partner_ptr = query_pairup_target_unit(ctx);
    if (partner_ptr < 0x00100000u) return;

    /* Note: Awakening's f_001FE5B8 previews the hovered ally as Lead (receiving partner's stat boosts) */
    uint8_t l_stats[8] = {0}, p_stats[8] = {0};
    uint32_t l_jp = 0, p_jp = 0;
    read_unit_base_stats(ctx, lead_ptr, l_stats, &l_jp);
    read_unit_base_stats(ctx, partner_ptr, p_stats, &p_jp);
    uint8_t sup_rank = query_support_rank(ctx, cfg, lead_ptr, partner_ptr);

    int ljidx = fe5e_job_ptr_to_idx(ctx, l_jp);
    int pjidx = fe5e_job_ptr_to_idx(ctx, p_jp);
    uint8_t l_cid = (ljidx >= 0) ? (uint8_t)ljidx : 0u;
    uint8_t p_cid = (pjidx >= 0) ? (uint8_t)pjidx : 0u;

    /* Build Lead unit's exact before vs after 5e snapshots (including equipped weapon!) */
    Fe5eUnitSnapshot before_s, after_s;
    bool has_wpn = build_unit_status_snapshot(ctx, lead_ptr, &before_s);
    if (!has_wpn) {
        memset(&before_s, 0, sizeof(before_s));
        before_s.class_id    = l_cid;
        before_s.is_promoted = fe5e_job_is_promoted(l_cid) ? 1u : 0u;
        before_s.fe_str      = l_stats[1];
        before_s.fe_mag      = l_stats[2];
        before_s.fe_skl      = l_stats[3];
        before_s.fe_spd      = l_stats[4];
        before_s.fe_lck      = l_stats[5];
        before_s.fe_def      = l_stats[6];
        before_s.fe_res      = l_stats[7];
    }
    before_s.pair_active = false;
    int32_t ac_before  = fe5e_compute_ac(&before_s);
    int32_t hit_before = has_wpn ? fe5e_compute_attack_bonus(&before_s) : 0;

    uint8_t boosted[8];
    memcpy(boosted, l_stats, sizeof(boosted));
    for (uint32_t i = 1; i < 8; ++i) {
        int32_t tier = (p_stats[i] >= 30u) ? 3 : (p_stats[i] >= 20u) ? 2 : (p_stats[i] >= 10u) ? 1 : 0;
        int32_t jb = 0;
        if (p_jp) {
            uint8_t jb_raw = 0;
            if (safe_read8(ctx, p_jp + 0x38u + i, &jb_raw)) jb = (int32_t)(int8_t)jb_raw;
        }
        int32_t tot = (int32_t)boosted[i] + tier + jb + ((jb != 0) ? (int32_t)((sup_rank + 1u) / 2u) : 0);
        if (tot < 0) tot = 0;
        if (tot > 99) tot = 99;
        boosted[i] = (uint8_t)tot;
    }
    after_s = before_s;
    after_s.fe_str = boosted[1];
    after_s.fe_mag = boosted[2];
    after_s.fe_skl = boosted[3];
    after_s.fe_spd = boosted[4];
    after_s.fe_lck = boosted[5];
    after_s.fe_def = boosted[6];
    after_s.fe_res = boosted[7];
    after_s.pair_active       = true;
    after_s.pair_job_idx      = p_cid;
    after_s.pair_support_rank = sup_rank;

    int32_t ac_after  = fe5e_compute_ac(&after_s);
    int32_t hit_after = has_wpn ? fe5e_compute_attack_bonus(&after_s) : 0;
    Fe5eDamageProfile dp_before = has_wpn ? fe5e_compute_damage_profile(&before_s, NULL) : (Fe5eDamageProfile){0};
    Fe5eDamageProfile dp_after  = has_wpn ? fe5e_compute_damage_profile(&after_s, NULL) : (Fe5eDamageProfile){0};
    Fe5ePairUpBonus pu = fe5e_compute_pairup_bonus_raw(p_cid, sup_rank, true);

    char eff_s[32];
    format_pairup_effect_short(&pu, eff_s, sizeof(eff_s));

    const float lx = 6.0f;
    const float row_step = 12.0f;
    float y = 8.0f;
    const uint32_t col_role = pack_rgba(0xFF, 0xE2, 0x6A, 0xFF);
    const uint32_t col_off  = pack_rgba(0xA6, 0xFF, 0xA6, 0xFF);
    const uint32_t col_def  = pack_rgba(0x9A, 0xE6, 0xFF, 0xFF);

    char buf[64];
    uint32_t prev_style = call_font_get_style(ctx);
    call_font_set_style(ctx, 3u); /* Font::SetStyle(3 = UI_S, matches Action HUD & Top-Right Forecast) */

    snprintf(buf, sizeof(buf), "[%s %s] %s",
             fe5e_partner_role_name(pu.role), support_rank_str(sup_rank), eff_s);
    draw_native_text_shadow(ctx, false, lx, y, 0u, col_role, buf);
    y += row_step;

    if (has_wpn) {
        char dmg_b[24], dmg_a[24];
        format_dice_expr(&dp_before, dmg_b, sizeof(dmg_b));
        format_dice_expr(&dp_after, dmg_a, sizeof(dmg_a));
        if (strcmp(dmg_b, dmg_a) != 0) {
            snprintf(buf, sizeof(buf), "Dmg: %s -> %s", dmg_b, dmg_a);
        } else {
            snprintf(buf, sizeof(buf), "Dmg: %s", dmg_a);
        }
        draw_native_text_shadow(ctx, false, lx, y, 0u, col_off, buf);
        y += row_step;

        if (pu.bless_die > 0u) {
            snprintf(buf, sizeof(buf), "Hit: %+d -> %+d +1d%u",
                     (int)hit_before, (int)hit_after, (unsigned)pu.bless_die);
        } else if (hit_after != hit_before) {
            snprintf(buf, sizeof(buf), "Hit: %+d -> %+d",
                     (int)hit_before, (int)hit_after);
        } else {
            snprintf(buf, sizeof(buf), "Hit: %+d", (int)hit_after);
        }
        draw_native_text_shadow(ctx, false, lx, y, 0u, col_off, buf);
        y += row_step;
    }

    if (ac_after != ac_before) {
        snprintf(buf, sizeof(buf), "AC: %d -> %d", (int)ac_before, (int)ac_after);
    } else {
        snprintf(buf, sizeof(buf), "AC: %d", (int)ac_after);
    }
    draw_native_text_shadow(ctx, false, lx, y, 0u, col_def, buf);
    y += row_step;

    snprintf(buf, sizeof(buf), "DS %u%%  DG %u%%",
             (unsigned)fe5e_dual_dc_to_pct(pu.dual_strike_dc),
             (unsigned)fe5e_dual_dc_to_pct(pu.dual_guard_dc));
    draw_native_text_shadow(ctx, false, lx, y, 0u, col_def, buf);

    if (cfg->enable_5e_actions) {
        Fe5ePairUpLeadCost pu_mode = FE5E_PAIRUP_COST_HALF_MOV;
        bool lead_done = false;
        float half_mov_m = 0.0f;
        if (fe5e_actions_get_pairup_preview_cost(ctx, lead_ptr, partner_ptr, &pu_mode, &lead_done, &half_mov_m)) {
            y += row_step;
            uint32_t col_cost;
            if (lead_done) {
                snprintf(buf, sizeof(buf), "Lead: Done (0 cost)");
                col_cost = pack_rgba(0xB8, 0xBC, 0xC8, 0xFF);
            } else if (pu_mode == FE5E_PAIRUP_COST_BONUS) {
                snprintf(buf, sizeof(buf), "Lead: -1 BNS (keeps Mov)");
                col_cost = pack_rgba(0xFF, 0xB8, 0x52, 0xFF);
            } else {
                snprintf(buf, sizeof(buf), "Lead: -%.1fm (keeps BNS)", half_mov_m);
                col_cost = pack_rgba(0x78, 0xDC, 0xFF, 0xFF);
            }
            draw_native_text_shadow(ctx, false, lx, y, 0u, col_cost, buf);
        }
    }

    call_font_set_style(ctx, prev_style);
}

static bool should_hide_top_fc_enemy_side(const Fe5eDebugConfig *cfg) {
    /* All call sites are already strictly gated by exact return addresses inside f_001FD9B0 / f_00416854;
     * never gate on transient g_in_top_fc state, which clears early if f_001FD9B0 does an indirect call
     * (RETURN_TO with EXIT_NONE) during target switches and causes a 1-frame right-side pop-in! */
    return cfg && cfg->enable_5e_forecast_ui;
}

static void draw_top_forecast_5e_panel(Context *ctx, uint32_t z_bits, const ForecastSideUi5e *fc) {
    if (!fc || !fc->valid) return;

    /*
     * Clean, descriptive 5e Roll Breakdown in Awakening's small UI font (UI_S = Style 3)
     * anchored to the top-right corner where the unused Enemy forecast card used to sit,
     * stepped row by row in logical groups (Roll -> Damage -> Active Modifiers).
     */
    const float rx        = 394.0f;
    const float row_step  = 12.0f;
    const float group_gap = 4.0f;
    float y = 8.0f;

    const uint32_t col_head   = pack_rgba(0xF8, 0xF4, 0xE0, 0xFF);
    const uint32_t col_good   = pack_rgba(0x68, 0xFF, 0x88, 0xFF);
    const uint32_t col_bad    = pack_rgba(0xFF, 0x70, 0x70, 0xFF);
    const uint32_t col_amber  = pack_rgba(0xFF, 0xCC, 0x52, 0xFF);
    const uint32_t col_gold   = pack_rgba(0xFF, 0xE2, 0x62, 0xFF);
    const uint32_t col_cyan   = pack_rgba(0x8E, 0xE2, 0xFF, 0xFF);
    const uint32_t col_violet = pack_rgba(0xDC, 0xA8, 0xFF, 0xFF);
    const uint32_t col_res    = pack_rgba(0x8C, 0xC6, 0xFF, 0xFF);

    const Fe5eDamageProfile *dp = &fc->dp;
    char buf[72];

    call_font_set_style(ctx, 3u); /* Font::SetStyle(3 = UI_S, matches bottom-right Action HUD) */

    /* ---- Group 1: Roll / Save Summary ---- */
    if (dp->save_type != FE5E_SAVE_NONE) {
        snprintf(buf, sizeof(buf), "%s Save DC %d (Half Dmg)",
                 fe5e_save_type_name(dp->save_type), (int)dp->save_dc);
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_violet, buf);
        y += row_step;

        snprintf(buf, sizeof(buf), "Target Save Mod: %+d", (int)fc->save_mod);
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_head, buf);
        y += row_step;
    } else {
        if (fc->pu.active && fc->pu.bless_die > 0u) {
            snprintf(buf, sizeof(buf), "Roll: 1d20 %+d +1d%u vs AC %d",
                     (int)fc->atk_bonus, (unsigned)fc->pu.bless_die, (int)fc->target_ac);
        } else {
            snprintf(buf, sizeof(buf), "Roll: 1d20 %+d vs AC %d",
                     (int)fc->atk_bonus, (int)fc->target_ac);
        }
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_head, buf);
        y += row_step;

        if (fc->mode == FE5E_ROLL_ADVANTAGE || fc->mode == FE5E_ROLL_DISADVANTAGE || fc->mods.canceled) {
            char adv_r[40], dis_r[40];
            adv_r[0] = '\0'; dis_r[0] = '\0';
            size_t ap = 0, dp_pos = 0;
            if (fc->mods.eff_mask != 0u) {
                ap += (size_t)snprintf(adv_r + ap, sizeof(adv_r) - ap, "Effective");
            }
            if (fc->wt_mode == FE5E_WT_ADV_DIS && fc->mods.wt_dir > 0) {
                ap += (size_t)snprintf(adv_r + ap, sizeof(adv_r) - ap, "%sWpn Tri", ap ? ", " : "");
            }
            if (fc->mods.breaker_adv) {
                ap += (size_t)snprintf(adv_r + ap, sizeof(adv_r) - ap, "%sBreaker", ap ? ", " : "");
            }
            if (fc->mods.downed_adv) {
                snprintf(adv_r + ap, sizeof(adv_r) - ap, "%sDowned", ap ? ", " : "");
            }
            if (fc->mods.threatened_disadv) {
                dp_pos += (size_t)snprintf(dis_r + dp_pos, sizeof(dis_r) - dp_pos, "Threatened");
            }
            if (fc->wt_mode == FE5E_WT_ADV_DIS && fc->mods.wt_dir < 0) {
                dp_pos += (size_t)snprintf(dis_r + dp_pos, sizeof(dis_r) - dp_pos, "%sWpn Tri", dp_pos ? ", " : "");
            }
            if (fc->mods.breaker_dis) {
                snprintf(dis_r + dp_pos, sizeof(dis_r) - dp_pos, "%sEnemy Breaker", dp_pos ? ", " : "");
            }

            if (fc->mods.downed_adv) {
                snprintf(buf, sizeof(buf), "Coup-de-Grace (Downed)");
                draw_native_text_shadow(ctx, true, rx, y, z_bits, col_good, buf);
                y += row_step;
            } else if (fc->mode == FE5E_ROLL_ADVANTAGE) {
                if (adv_r[0]) snprintf(buf, sizeof(buf), "Advantage (%s)", adv_r);
                else          snprintf(buf, sizeof(buf), "Advantage");
                draw_native_text_shadow(ctx, true, rx, y, z_bits, col_good, buf);
                y += row_step;
            } else if (fc->mode == FE5E_ROLL_DISADVANTAGE) {
                if (dis_r[0]) snprintf(buf, sizeof(buf), "Disadvantage (%s)", dis_r);
                else          snprintf(buf, sizeof(buf), "Disadvantage");
                draw_native_text_shadow(ctx, true, rx, y, z_bits, col_bad, buf);
                y += row_step;
            } else if (fc->mods.canceled) {
                if (adv_r[0] && dis_r[0]) snprintf(buf, sizeof(buf), "Canceled (%s / %s)", adv_r, dis_r);
                else                      snprintf(buf, sizeof(buf), "Adv/Dis Canceled");
                draw_native_text_shadow(ctx, true, rx, y, z_bits, col_amber, buf);
                y += row_step;
            }
        }
    }

    /* ---- Group 2: Damage & Crit ---- */
    y += group_gap;
    {
        char dice_s[36];
        format_dice_expr(dp, dice_s, sizeof(dice_s));
        snprintf(buf, sizeof(buf), "Damage: %s", dice_s);
        uint32_t col_dmg = (dp->slayer_dice_count > 0 || dp->affinity == FE5E_AFFINITY_VULNERABLE) ? col_gold
                         : (dp->affinity == FE5E_AFFINITY_RESISTANT) ? col_res
                                                                     : col_head;
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_dmg, buf);
        y += row_step;

        if (dp->affinity == FE5E_AFFINITY_VULNERABLE) {
            draw_native_text_shadow(ctx, true, rx, y, z_bits, col_gold, "Weakness: 2x Damage");
            y += row_step;
        } else if (dp->affinity == FE5E_AFFINITY_RESISTANT) {
            draw_native_text_shadow(ctx, true, rx, y, z_bits, col_res, "Resistant: 1/2 Damage");
            y += row_step;
        }

        if (dp->save_type == FE5E_SAVE_NONE && fc->crit_thr < FE5E_CRIT_NAT_ROLL) {
            snprintf(buf, sizeof(buf), "Crit Range: %u-20 (2x Dice)", (unsigned)fc->crit_thr);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, col_amber, buf);
            y += row_step;
        }
    }

    /* ---- Group 3: Active Modifiers ---- */
    y += group_gap;

    /* Weapon Triangle (flat Hit mod only; Adv/Dis mode is already shown in the Roll line above) */
    if (fc->mods.wt_dir != 0 && fc->wt_mode == FE5E_WT_PLUS_MINUS_2) {
        uint32_t wt_col = (fc->mods.wt_dir > 0) ? col_good : col_bad;
        snprintf(buf, sizeof(buf), "Weapon Triangle: %+d Hit", (int)fc->mods.wt_atk_mod);
        draw_native_text_shadow(ctx, true, rx, y, z_bits, wt_col, buf);
        y += row_step;
    }

    /* Effective / Slayer Bonus Dice & Armor Pierce (Advantage already listed in Roll line above) */
    if (fc->mods.eff_mask != 0u) {
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_gold, "Effective: +3d6 Dmg");
        y += row_step;
    }
    if (fc->armor_pierce > 0) {
        snprintf(buf, sizeof(buf), "Armor Pierce: -%d Target AC", (int)fc->armor_pierce);
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_gold, buf);
        y += row_step;
    }

    /* High / Low Ground */
    if (dp->save_type == FE5E_SAVE_NONE && fc->mods.elev_atk_mod != 0) {
        if (fc->mods.elev_atk_mod > 0) {
            snprintf(buf, sizeof(buf), "High Ground: +%d Hit", (int)fc->mods.elev_atk_mod);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, col_good, buf);
        } else {
            snprintf(buf, sizeof(buf), "Low Ground: %d Hit", (int)fc->mods.elev_atk_mod);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, col_bad, buf);
        }
        y += row_step;
    }

    /* Weapon Enchantment & Accuracy Bonus */
    if (fc->wpn_ench > 0 || fc->wpn_acc > 0) {
        int32_t w_hit = fc->wpn_ench + fc->wpn_acc;
        int32_t w_dmg = fc->wpn_ench;
        if (w_hit > 0 && w_dmg > 0 && w_hit == w_dmg) {
            snprintf(buf, sizeof(buf), "Weapon Bonus: +%d Hit/Dmg", (int)w_hit);
        } else if (w_hit > 0 && w_dmg > 0) {
            snprintf(buf, sizeof(buf), "Weapon Bonus: +%d Hit +%d Dmg", (int)w_hit, (int)w_dmg);
        } else {
            snprintf(buf, sizeof(buf), "Weapon Bonus: +%d Hit", (int)w_hit);
        }
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_cyan, buf);
        y += row_step;
    }

    /* Bounded 5e Forge Bonus (Mt +0..+3 Dmg, Hit +0..+2 Hit/DC, Crit -0..-2 Range) */
    if (fc->forge_dmg > 0 || fc->forge_hit > 0 || fc->forge_crit > 0u) {
        char f_parts[48];
        f_parts[0] = '\0';
        size_t fp = 0;
        if (fc->forge_dmg > 0) {
            fp += (size_t)snprintf(f_parts + fp, sizeof(f_parts) - fp, "+%d Dmg", (int)fc->forge_dmg);
        }
        if (fc->forge_hit > 0) {
            const char *hlbl = (dp->save_type != FE5E_SAVE_NONE) ? "DC" : "Hit";
            fp += (size_t)snprintf(f_parts + fp, sizeof(f_parts) - fp, "%s+%d %s", fp ? ", " : "", (int)fc->forge_hit, hlbl);
        }
        if (fc->forge_crit > 0u && dp->save_type == FE5E_SAVE_NONE) {
            snprintf(f_parts + fp, sizeof(f_parts) - fp, "%s+%u Crit Range", fp ? ", " : "", (unsigned)fc->forge_crit);
        }
        if (f_parts[0] != '\0') {
            snprintf(buf, sizeof(buf), "Forge: %s", f_parts);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, col_cyan, buf);
            y += row_step;
        }
    }

    /* Weapon Rank '+' Mastery Bonus (Tier-Matched 5e Proficiency) */
    if (fc->rank_atk > 0 || fc->rank_dmg > 0) {
        const char *rlbl = fe5e_rank_tier_label(fc->mastery_tier);
        if (fc->rank_atk > 0 && fc->rank_dmg > 0) {
            if (fc->rank_atk == fc->rank_dmg) {
                snprintf(buf, sizeof(buf), "Rank %s Mastery: +%d Hit/Dmg", rlbl, (int)fc->rank_atk);
            } else {
                snprintf(buf, sizeof(buf), "Rank %s Mastery: +%d Hit +%d Dmg", rlbl, (int)fc->rank_atk, (int)fc->rank_dmg);
            }
        } else if (fc->rank_atk > 0) {
            snprintf(buf, sizeof(buf), "Rank %s Mastery: +%d Hit", rlbl, (int)fc->rank_atk);
        } else {
            snprintf(buf, sizeof(buf), "Rank %s Mastery: +%d Dmg", rlbl, (int)fc->rank_dmg);
        }
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_cyan, buf);
        y += row_step;
    }

    /* Pair-Up Passive Bonus */
    if (fc->pu.active) {
        char p_eff[48];
        p_eff[0] = '\0';
        size_t p = 0;
        if (fc->pu.bless_die > 0u) {
            p += (size_t)snprintf(p_eff + p, sizeof(p_eff) - p, "+1d%u Hit", (unsigned)fc->pu.bless_die);
        }
        if (fc->pu.atk_bonus > 0) {
            p += (size_t)snprintf(p_eff + p, sizeof(p_eff) - p, "%s+%d Hit", p ? ", " : "", (int)fc->pu.atk_bonus);
        }
        if (fc->pu.dmg_dice_count > 0u) {
            p += (size_t)snprintf(p_eff + p, sizeof(p_eff) - p, "%s+%ud%u Dmg",
                                  p ? ", " : "", (unsigned)fc->pu.dmg_dice_count, (unsigned)fc->pu.dmg_dice_sides);
        }
        if (fc->pu.dmg_bonus > 0) {
            p += (size_t)snprintf(p_eff + p, sizeof(p_eff) - p, "%s+%d Dmg", p ? ", " : "", (int)fc->pu.dmg_bonus);
        }
        if (fc->pu.crit_threshold < FE5E_CRIT_NAT_ROLL) {
            p += (size_t)snprintf(p_eff + p, sizeof(p_eff) - p, "%sCrit %u+", p ? ", " : "", (unsigned)fc->pu.crit_threshold);
        }
        if (fc->pu.ac_bonus > 0) {
            p += (size_t)snprintf(p_eff + p, sizeof(p_eff) - p, "%s+%d AC", p ? ", " : "", (int)fc->pu.ac_bonus);
        }
        if (fc->pu.dmg_reduction > 0) {
            p += (size_t)snprintf(p_eff + p, sizeof(p_eff) - p, "%s-%d Taken", p ? ", " : "", (int)fc->pu.dmg_reduction);
        }
        if (p_eff[0] != '\0') {
            snprintf(buf, sizeof(buf), "Pair-Up: %s", p_eff);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, col_cyan, buf);
            y += row_step;
        }
    }

    /* Ring Aura Skills (Solidarity / Charm / Demoiselle / Hex / Anathema / Tantivy / Focus + future stacking auras) */
    if (dp->save_type == FE5E_SAVE_NONE && (fc->atk_aura_atk != 0 || fc->atk_aura_crit > 0u)) {
        if (fc->atk_aura_atk != 0 && fc->atk_aura_crit > 0u) {
            snprintf(buf, sizeof(buf), "Aura: %+d Hit, +%u Crit Range", (int)fc->atk_aura_atk, (unsigned)fc->atk_aura_crit);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, fc->atk_aura_atk > 0 ? col_good : col_amber, buf);
        } else if (fc->atk_aura_atk != 0) {
            snprintf(buf, sizeof(buf), "Aura: %+d Hit", (int)fc->atk_aura_atk);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, fc->atk_aura_atk > 0 ? col_good : col_bad, buf);
        } else {
            snprintf(buf, sizeof(buf), "Aura: Crit Range +%u", (unsigned)fc->atk_aura_crit);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, col_good, buf);
        }
        y += row_step;
    }
    if (fc->def_aura_ac < 0 && dp->save_type == FE5E_SAVE_NONE) {
        snprintf(buf, sizeof(buf), "Aura Debuff: %d Target AC", (int)fc->def_aura_ac);
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_good, buf);
        y += row_step;
    } else if (fc->def_aura_ac > 0 && dp->save_type == FE5E_SAVE_NONE) {
        snprintf(buf, sizeof(buf), "Enemy Aura: +%d Target AC", (int)fc->def_aura_ac);
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_bad, buf);
        y += row_step;
    }

    /* 5e Combat Passive Skills (Gamble, Faires, Rhythm, Burn, Outdoor/Indoor, Patience/Prescience, Underdog, Zeal/Wrath) */
    {
        int8_t  sk_hit  = (dp->save_type == FE5E_SAVE_NONE) ? fc->atk_skill_atk : 0;
        int8_t  sk_dmg  = fc->atk_skill_dmg;
        uint8_t sk_cr   = (dp->save_type == FE5E_SAVE_NONE) ? fc->atk_skill_crit : 0u;
        uint8_t sk_dc   = (dp->save_type == FE5E_SAVE_NONE) ? fc->atk_skill_dice_c : 0u;
        uint8_t sk_ds   = fc->atk_skill_dice_s;
        if (sk_hit != 0 || sk_dmg != 0 || sk_dc > 0u || sk_cr > 0u) {
            char sp[56];
            sp[0] = '\0';
            size_t p = 0;
            if (sk_hit != 0) {
                p += (size_t)snprintf(sp + p, sizeof(sp) - p, "%+d Hit", (int)sk_hit);
            }
            if (sk_dc > 0u) {
                p += (size_t)snprintf(sp + p, sizeof(sp) - p, "%s+%ud%u Dmg",
                                      p ? ", " : "", (unsigned)sk_dc, (unsigned)sk_ds);
            }
            if (sk_dmg != 0) {
                p += (size_t)snprintf(sp + p, sizeof(sp) - p, "%s%+d Dmg", p ? ", " : "", (int)sk_dmg);
            }
            if (sk_cr > 0u) {
                snprintf(sp + p, sizeof(sp) - p, "%sCrit +%u", p ? ", " : "", (unsigned)sk_cr);
            }
            bool has_pos = (sk_hit > 0 || sk_dmg > 0 || sk_dc > 0u || sk_cr > 0u);
            bool has_neg = (sk_hit < 0 || sk_dmg < 0);
            uint32_t sk_col = (has_pos && has_neg) ? col_amber : (has_neg ? col_bad : col_good);
            snprintf(buf, sizeof(buf), "Skills: %s", sp);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, sk_col, buf);
            y += row_step;
        }
        if (dp->save_type == FE5E_SAVE_NONE && fc->def_skill_ac != 0) {
            snprintf(buf, sizeof(buf), "Enemy Skills: %+d Target AC", (int)fc->def_skill_ac);
            draw_native_text_shadow(ctx, true, rx, y, z_bits, fc->def_skill_ac > 0 ? col_bad : col_good, buf);
            y += row_step;
        }
    }

    /* Defender Heavy Armor Damage Reduction */
    if (dp->dmg_reduction > 0) {
        snprintf(buf, sizeof(buf), "Enemy Guard: -%d Damage", (int)dp->dmg_reduction);
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_bad, buf);
        y += row_step;
    }

    /* Finesse & Halfling Luck */
    if (dp->used_dex) {
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_cyan, "Finesse: Uses Spd Mod");
        y += row_step;
    }
    if (fc->has_luck && dp->save_type == FE5E_SAVE_NONE) {
        draw_native_text_shadow(ctx, true, rx, y, z_bits, col_amber, "Lucky: Reroll Nat 1");
        y += row_step;
    }

    call_font_set_style(ctx, 2u); /* Restore Font::SetStyle(2 = UI_M) for native forecast "%" suffix */
}

typedef struct {
    bool     active;
    uint32_t caller_lr;
    uint32_t z_bits;
    float    x;
    float    y;
} PendingForecastOverlay;

static PendingForecastOverlay g_pending_fc = {0};

void f_002E0818(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002E0818u);
    uint32_t caller_lr = 0, color_ptr = 0, z_bits = 0;
    float x = 0.0f, y = 0.0f;
    if (is_entry) {
        caller_lr = ctx->r[14];
        color_ptr = ctx->r[0];
        x = u32_to_float(ctx->vfp[0]);
        y = u32_to_float(ctx->vfp[1]);
        z_bits = ctx->vfp[2];
    }

    const Fe5eDebugConfig *cfg = fe5e_debug_get();

    /* Hide right-side Enemy Atk/Hit/Crit numbers in Full Battle Forecast (replaced by top-right 5e breakdown) */
    if (is_entry && should_hide_top_fc_enemy_side(cfg) && x >= 200.0f &&
        (caller_lr == LR_TOP_FC_DMG || caller_lr == LR_TOP_FC_HIT || caller_lr == LR_TOP_FC_CRIT)) {
        g_pending_fc.active = false;
        ctx->r[15] = caller_lr;
        return;
    }

    /* Replace static DMG/Atk integers with 5e dice ranges (Top Forecast) & dice rolls (Bottom Forecast & Unit Stats)! */
    if (is_entry && cfg->enable_5e_forecast_ui && cfg->enable_5e_damage_rolls) {
        if (caller_lr == LR_TOP_FC_DMG) {
            int side = (x < 200.0f) ? 0 : 1;
            const ForecastSideUi5e *fc = g_top_fc[side].valid ? &g_top_fc[side] : NULL;
            if (fc != NULL) {
                uint32_t rgba = pack_rgba(0x40, 0x28, 0x10, 0xFF);
                safe_read32(ctx, color_ptr, &rgba);
                if (fc->dp.slayer_dice_count > 0 || fc->dp.affinity == FE5E_AFFINITY_VULNERABLE) {
                    rgba = pack_rgba(0xB8, 0x20, 0x10, 0xFF); /* Bold crimson on parchment for Slayer / 2x VULN! */
                } else if (fc->dp.affinity == FE5E_AFFINITY_RESISTANT) {
                    rgba = pack_rgba(0x28, 0x58, 0x98, 0xFF); /* Cool slate-blue on parchment for 0.5x RES! */
                }
                /* Right-align flush with the '%' column below so "1-15" / "12-24" sits cleanly inside the Atk box */
                float adj_x = x + 11.0f;
                if (fc->dp.min_dmg == fc->dp.max_dmg) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%d", fc->dp.min_dmg);
                    draw_native_text(ctx, true, adj_x, y, z_bits, rgba, buf);
                } else {
                    draw_native_range(ctx, adj_x, y, z_bits, rgba, fc->dp.min_dmg, fc->dp.max_dmg);
                }
                g_pending_fc.active = false;
                ctx->r[15] = caller_lr; /* Emulate ARM `bx lr` return cleanly */
                return;
            }
        } else if (caller_lr == LR_BOT_FC_DMG && g_bot_fc.valid) {
            /* Bottom-Screen Battle Forecast (both Player & Enemy): render exact 5e dice roll (e.g. "1d8+2")! */
            uint32_t rgba = pack_rgba(0x40, 0x28, 0x10, 0xFF);
            safe_read32(ctx, color_ptr, &rgba);
            if (g_bot_fc.dp.slayer_dice_count > 0 || g_bot_fc.dp.affinity == FE5E_AFFINITY_VULNERABLE) {
                rgba = pack_rgba(0xB8, 0x20, 0x10, 0xFF);
            } else if (g_bot_fc.dp.affinity == FE5E_AFFINITY_RESISTANT) {
                rgba = pack_rgba(0x28, 0x58, 0x98, 0xFF);
            }
            char dice_buf[32];
            format_dice_expr(&g_bot_fc.dp, dice_buf, sizeof(dice_buf));
            draw_native_text(ctx, true, x + 6.0f, y, z_bits, rgba, dice_buf);
            g_pending_fc.active = false;
            ctx->r[15] = caller_lr;
            return;
        } else if ((caller_lr == LR_FORGE_VAL_BASE || caller_lr == LR_FORGE_VAL_MOD) && g_forge_ui.valid) {
            /* Forge Menu (Mt / Hit / Crit): display live bounded 5e dice, attack bonus/DC, and Crit% */
            uint32_t rgba = pack_rgba(0x40, 0x28, 0x10, 0xFF);
            safe_read32(ctx, color_ptr, &rgba);
            Fe5eWeaponProfile wp = fe5e_weapon_lookup(g_forge_ui.base_id);
            Fe5eSaveType st = fe5e_weapon_save_type(g_forge_ui.base_id);
            int32_t base_ench = fe5e_weapon_enchant_bonus(g_forge_ui.base_wexp, g_forge_ui.base_might);
            char fbuf[20];
            fbuf[0] = '\0';

            if (g_forge_ui.row_kind == 0) {
                int32_t fdmg = fe5e_forge_dmg_bonus((uint8_t)(g_forge_ui.mt_pips > 0 ? g_forge_ui.mt_pips : 0));
                int32_t tot_b = base_ench + fdmg;
                uint8_t dc = wp.valid ? wp.dice_count : 1u;
                uint8_t ds = wp.valid ? wp.dice_sides : fe5e_weapon_to_dice(g_forge_ui.base_might, 0).sides;
                if (tot_b > 0) {
                    snprintf(fbuf, sizeof(fbuf), "%ud%u+%d", (unsigned)dc, (unsigned)ds, (int)tot_b);
                } else {
                    snprintf(fbuf, sizeof(fbuf), "%ud%u", (unsigned)dc, (unsigned)ds);
                }
            } else if (g_forge_ui.row_kind == 1) {
                int32_t fhit = fe5e_forge_hit_bonus((uint8_t)(g_forge_ui.hit_pips > 0 ? g_forge_ui.hit_pips : 0));
                if (st != FE5E_SAVE_NONE) {
                    snprintf(fbuf, sizeof(fbuf), "DC+%d", (int)(base_ench + fhit));
                } else {
                    int32_t tot_h = base_ench + fe5e_weapon_acc_bonus(g_forge_ui.base_id) + fhit;
                    snprintf(fbuf, sizeof(fbuf), "+%d", (int)tot_h);
                }
            } else {
                if (st != FE5E_SAVE_NONE) {
                    snprintf(fbuf, sizeof(fbuf), "0%%");
                } else {
                    uint8_t thr = fe5e_weapon_crit_threshold(g_forge_ui.base_crit);
                    if (wp.valid && wp.crit_threshold >= 2u && wp.crit_threshold < thr) {
                        thr = wp.crit_threshold;
                    }
                    uint8_t fc = fe5e_forge_crit_bonus((uint8_t)(g_forge_ui.crit_pips > 0 ? g_forge_ui.crit_pips : 0));
                    thr = (thr > fc) ? (uint8_t)(thr - fc) : 17u;
                    if (thr < 17u) thr = 17u;
                    uint8_t pct = fe5e_calc_crit_chance_pct_ex(thr, FE5E_ROLL_NORMAL, false);
                    snprintf(fbuf, sizeof(fbuf), "%u%%", (unsigned)pct);
                }
            }
            if (measure_native_text(ctx, fbuf) > 36) {
                uint32_t prev_style = call_font_get_style(ctx);
                call_font_set_style(ctx, 3u);
                draw_native_text(ctx, true, x, y + 1.0f, z_bits, rgba, fbuf);
                call_font_set_style(ctx, prev_style);
            } else {
                draw_native_text(ctx, true, x, y, z_bits, rgba, fbuf);
            }
            g_pending_fc.active = false;
            ctx->r[15] = caller_lr;
            return;
        } else if (caller_lr == LR_STATUS_CUR_HP && g_status_unit_ptr >= 0x00100000u &&
                   fe5e_downed_is_downed(g_status_unit_ptr)) {
            /* BG3 Downed 1 HP Proxy Illusion: display 0 HP in crimson on bottom-screen Stat Sheet! */
            uint32_t crim = pack_rgba(0xE0, 0x28, 0x20, 0xFF);
            draw_native_text(ctx, true, x, y, z_bits, crim, "0");
            g_pending_fc.active = false;
            ctx->r[15] = caller_lr;
            return;
        } else if (caller_lr == LR_STATUS_ATK && g_status_unit_ptr >= 0x00100000u) {
            /* Bottom-Screen Unit Stat Sheet Atk: equipped weapon dice (auto-fits 4-char "1d10"/"1d12" in UI_S) */
            Fe5eUnitSnapshot snap;
            if (build_unit_status_snapshot(ctx, g_status_unit_ptr, &snap)) {
                Fe5eDamageProfile dp = fe5e_compute_damage_profile(&snap, NULL);
                uint32_t rgba = pack_rgba(0x40, 0x28, 0x10, 0xFF);
                safe_read32(ctx, color_ptr, &rgba);
                if (snap.skill_dmg_mod > 0 || dp.skill_dice_count > 0u) {
                    rgba = pack_rgba(0x14, 0x5A, 0xB8, 0xFF); /* Blue tint when boosted by Faire / Gamble */
                }
                char base_buf[16];
                snprintf(base_buf, sizeof(base_buf), "%ud%u",
                         (unsigned)dp.base_dice.count, (unsigned)dp.base_dice.sides);
                if (measure_native_text(ctx, base_buf) > 27) {
                    uint32_t prev_style = call_font_get_style(ctx);
                    call_font_set_style(ctx, 3u); /* UI_S fits 1d10/1d12 cleanly inside 28px cream cell */
                    draw_native_text(ctx, true, x, y + 1.0f, z_bits, rgba, base_buf);
                    call_font_set_style(ctx, prev_style);
                } else {
                    draw_native_text(ctx, true, x, y, z_bits, rgba, base_buf);
                }
                g_pending_fc.active = false;
                ctx->r[15] = caller_lr;
                return;
            }
        } else if (caller_lr == LR_STATUS_HIT && g_status_unit_ptr >= 0x00100000u) {
            /* Bottom-Screen Unit Stat Sheet Bns: 5e Attack Roll Bonus ("+5") or Spell Save DC ("DC14") */
            Fe5eUnitSnapshot snap;
            if (build_unit_status_snapshot(ctx, g_status_unit_ptr, &snap)) {
                uint32_t rgba = pack_rgba(0x40, 0x28, 0x10, 0xFF);
                safe_read32(ctx, color_ptr, &rgba);
                char buf[16];
                Fe5eSaveType st = fe5e_weapon_save_type(snap.weapon_id);
                if (st != FE5E_SAVE_NONE) {
                    rgba = pack_rgba(0x6E, 0x20, 0xA8, 0xFF); /* Arcane violet for Save DC */
                    snprintf(buf, sizeof(buf), "DC%d", (int)fe5e_compute_spell_save_dc(&snap));
                } else {
                    int32_t net_mod = (int32_t)snap.aura_atk_mod + (int32_t)snap.skill_atk_mod;
                    if (net_mod > 0)      rgba = pack_rgba(0x14, 0x5A, 0xB8, 0xFF);
                    else if (net_mod < 0) rgba = pack_rgba(0xB8, 0x24, 0x24, 0xFF);
                    snprintf(buf, sizeof(buf), "%+d", (int)fe5e_compute_attack_bonus(&snap));
                }
                if (measure_native_text(ctx, buf) > 27) {
                    uint32_t prev_style = call_font_get_style(ctx);
                    call_font_set_style(ctx, 3u); /* UI_S fits DC14/+10 cleanly inside 28px cream cell */
                    draw_native_text(ctx, true, x, y + 1.0f, z_bits, rgba, buf);
                    call_font_set_style(ctx, prev_style);
                } else {
                    draw_native_text(ctx, true, x, y, z_bits, rgba, buf);
                }
                g_pending_fc.active = false;
                ctx->r[15] = caller_lr;
                return;
            }
        } else if (caller_lr == LR_STATUS_CRIT && g_status_unit_ptr >= 0x00100000u) {
            /* Bottom-Screen Unit Stat Sheet Crit: exact 5e Crit% ("5%", "10%", "15%", or "0%" for Save Spells) */
            Fe5eUnitSnapshot snap;
            if (build_unit_status_snapshot(ctx, g_status_unit_ptr, &snap)) {
                uint32_t rgba = pack_rgba(0x40, 0x28, 0x10, 0xFF);
                safe_read32(ctx, color_ptr, &rgba);
                char buf[16];
                if (fe5e_weapon_save_type(snap.weapon_id) != FE5E_SAVE_NONE) {
                    snprintf(buf, sizeof(buf), "0%%");
                } else {
                    uint8_t thr = fe5e_effective_crit_threshold(&snap);
                    bool lucky  = fe5e_has_halfling_luck(snap.fe_lck);
                    uint8_t pct = fe5e_calc_crit_chance_pct_ex(thr, FE5E_ROLL_NORMAL, lucky);
                    if (snap.aura_crit_bonus > 0u || snap.skill_crit_bonus > 0u) {
                        rgba = pack_rgba(0x14, 0x5A, 0xB8, 0xFF);
                    }
                    snprintf(buf, sizeof(buf), "%u%%", (unsigned)pct);
                }
                if (measure_native_text(ctx, buf) > 27) {
                    uint32_t prev_style = call_font_get_style(ctx);
                    call_font_set_style(ctx, 3u);
                    draw_native_text(ctx, true, x, y + 1.0f, z_bits, rgba, buf);
                    call_font_set_style(ctx, prev_style);
                } else {
                    draw_native_text(ctx, true, x, y, z_bits, rgba, buf);
                }
                g_pending_fc.active = false;
                ctx->r[15] = caller_lr;
                return;
            }
        } else if (caller_lr == LR_STATUS_AVO && g_status_unit_ptr >= 0x00100000u) {
            /* Bottom-Screen Unit Stat Sheet Avo: show exact live 5e Armor Class (works even when unarmed/staff)! */
            Fe5eUnitSnapshot snap;
            if (!build_unit_status_snapshot(ctx, g_status_unit_ptr, &snap)) {
                uint32_t jp = 0;
                uint8_t stats[8] = {0};
                read_unit_base_stats(ctx, g_status_unit_ptr, stats, &jp);
                snap.hp_max = stats[0];
                snap.fe_spd = stats[4];
                snap.fe_def = stats[6];
                int jidx = fe5e_job_ptr_to_idx(ctx, jp);
                snap.class_id = (jidx >= 0) ? (uint8_t)jidx : 0u;
                snap.is_promoted = fe5e_job_is_promoted(snap.class_id) ? 1u : 0u;
                safe_read8(ctx, g_status_unit_ptr + 0x8Du, &snap.level);
                if (snap.level == 0) snap.level = 1;
                safe_read8(ctx, g_status_unit_ptr + 0x8Fu, &snap.hp_current);
                /* Still apply live Pair-Up AC bonus for unarmed/staff units */
                uint32_t u_flags = 0, pair_ptr = 0;
                safe_read32(ctx, g_status_unit_ptr + 0x94u, &u_flags);
                safe_read32(ctx, g_status_unit_ptr + 0x70u, &pair_ptr);
                if ((u_flags & 0x02u) != 0 && pair_ptr >= 0x00100000u && cfg->enable_5e_pairup) {
                    uint32_t p_jp = 0;
                    uint8_t p_stats[8] = {0};
                    read_unit_base_stats(ctx, pair_ptr, p_stats, &p_jp);
                    int pjidx = fe5e_job_ptr_to_idx(ctx, p_jp);
                    snap.pair_active = true;
                    snap.pair_job_idx = (pjidx >= 0) ? (uint8_t)pjidx : 0u;
                    snap.pair_support_rank = query_support_rank(ctx, cfg, g_status_unit_ptr, pair_ptr);
                }
                apply_standalone_auras_and_skills(ctx, g_status_unit_ptr, &snap);
            }
            uint32_t rgba = pack_rgba(0x40, 0x28, 0x10, 0xFF);
            safe_read32(ctx, color_ptr, &rgba);
            Fe5ePairUpBonus pu = fe5e_compute_pairup_bonus(&snap);
            int32_t ac_delta = (pu.active ? (int32_t)pu.ac_bonus : 0)
                             + (int32_t)snap.aura_ac_mod + (int32_t)snap.skill_ac_mod;
            if (ac_delta > 0) {
                rgba = pack_rgba(0x14, 0x5A, 0xB8, 0xFF); /* Blue tint when AC is boosted */
            } else if (ac_delta < 0) {
                rgba = pack_rgba(0xB8, 0x24, 0x24, 0xFF); /* Red tint when AC is debuffed (Hex/Anathema) */
            }
            /* Relabel baked "Hit" -> "Bns" and "Avo" -> "AC" synchronously inside LR_STATUS_AVO
             * (runs on 100% of frames for armed & unarmed Player/Ally/Enemy units with zero flicker!) */
            float bx = x - 249.0f;
            float by = y - 60.0f;
            {
                uint32_t bx_u = 0, by_u = 0;
                if (g_status_proc >= 0x00100000u &&
                    safe_read32(ctx, g_status_proc + 0x128u, &bx_u) &&
                    safe_read32(ctx, g_status_proc + 0x12Cu, &by_u)) {
                    bx = (float)(int32_t)bx_u;
                    by = (float)(int32_t)by_u;
                }
                uint32_t bg_brown = pack_rgba(0x44, 0x2B, 0x10, 0xFF);
                uint32_t fg_cream = pack_rgba(0xFF, 0xE5, 0xB4, 0xFF);

                draw_native_rect(ctx, bx + 191.5f, by + 22.5f, 29.5f, 15.5f, bg_brown);
                draw_native_rect(ctx, bx + 191.5f, by + 58.5f, 29.5f, 15.0f, bg_brown);

                uint32_t prev_style = call_font_get_style(ctx);
                call_font_set_style(ctx, 0u); /* System font matches Awakening's native Atk/Crit labels */
                int w_bns = measure_native_text(ctx, "Bns");
                int w_ac  = measure_native_text(ctx, "AC");
                float cx  = bx + 206.5f;
                draw_native_text(ctx, false, cx - (float)w_bns * 0.5f, by + 21.0f, z_bits, fg_cream, "Bns");
                draw_native_text(ctx, false, cx - (float)w_ac  * 0.5f, by + 57.0f, z_bits, fg_cream, "AC");
                call_font_set_style(ctx, prev_style);

                /* Refresh all 5 dedicated tooltip slots in-place (after LR_STATUS_MOV captured mov_tiles) */
                fe5e_text_refresh_status_tooltips(ctx);
            }
            char buf[16];
            snprintf(buf, sizeof(buf), "%d", (int)fe5e_compute_ac(&snap));
            draw_native_text(ctx, true, x, y, z_bits, rgba, buf);
            if (cfg->enable_camp_catchup_exp && is_outside_active_battle(ctx)) {
                int disp_target = 0;
                if (is_unit_camp_trainable(ctx, g_status_unit_ptr, &disp_target, NULL)) {
                    const char *line1 = "Press [Y]: Level Up";
                    char line2[32];
                    snprintf(line2, sizeof(line2), "Train to Lv. %d", disp_target);

                    uint32_t prev_style = call_font_get_style(ctx);
                    call_font_set_style(ctx, 3u); /* Font::SetStyle(3 = UI_S, matches BG3 Action HUD) */
                    /* Inventory box starts at bx+101 and skill icons start at bx+224 (123px clear span).
                     * Centering at cx = bx+156 places Line 1 (~108px) at [102..210] and Line 2 (~80px)
                     * at [116..196] — strictly under Inventory with 14px+ clearance from skills & ranks! */
                    int w1 = measure_native_text(ctx, line1);
                    int w2 = measure_native_text(ctx, line2);
                    float cx = bx + 156.0f;
                    uint32_t col_green = pack_rgba(0x34, 0xE6, 0x72, 0xFF);
                    draw_native_text_shadow(ctx, false, cx - (float)w1 * 0.5f, by + 195.0f, z_bits, col_green, line1);
                    draw_native_text_shadow(ctx, false, cx - (float)w2 * 0.5f, by + 209.0f, z_bits, col_green, line2);
                    call_font_set_style(ctx, prev_style);
                }
            }
            g_pending_fc.active = false;
            ctx->r[15] = caller_lr;
            return;
        }
    }

    if (is_entry) {
        if (cfg->enable_5e_forecast_ui &&
            (caller_lr == LR_TOP_FC_HIT || caller_lr == LR_TOP_FC_CRIT)) {
            int side = (x < 200.0f) ? 0 : 1;
            if (cfg->enable_5e_hit_forecast && g_top_fc[side].valid) {
                /* Live-sync Hit% & Crit% every frame so Studio hot-reload toggles update immediately! */
                ctx->r[1] = (caller_lr == LR_TOP_FC_HIT)
                          ? (uint32_t)g_top_fc[side].hit_pct
                          : (uint32_t)g_top_fc[side].crit_pct;
            }
            g_pending_fc.active    = true;
            g_pending_fc.caller_lr = caller_lr;
            g_pending_fc.z_bits    = z_bits;
            g_pending_fc.x         = x;
            g_pending_fc.y         = y;
        } else {
            g_pending_fc.active = false;
        }
    }

    __orig_f_002E0818(ctx);

    /* Wait until __orig_f_002E0818 truly finishes (handles mid-call EXIT_BUDGET yields without flicker) */
    if (ctx->exit != EXIT_NONE || !g_pending_fc.active || !cfg->enable_5e_forecast_ui) {
        return;
    }

    uint32_t done_lr = g_pending_fc.caller_lr;
    uint32_t done_z  = g_pending_fc.z_bits;
    float    done_x  = g_pending_fc.x;
    float    done_y  = g_pending_fc.y;
    g_pending_fc.active = false;

    /* Append DEX/WIS Save or ADV/DIS/CXL badge next to HIT%, and draw the top-right 5e Breakdown panel on CRIT% */
    if (done_lr == LR_TOP_FC_HIT) {
        int side = (done_x < 200.0f) ? 0 : 1;
        const ForecastSideUi5e *fc = &g_top_fc[side];
        if (fc->valid && fc->dp.save_type != FE5E_SAVE_NONE) {
            const char *badge = fe5e_save_type_name(fc->dp.save_type);
            uint32_t col = pack_rgba(0x6E, 0x20, 0xA8, 0xFF); /* Rich arcane violet on parchment */
            if (side == 0) {
                draw_native_text(ctx, false, done_x + 14.0f, done_y, done_z, col, badge);
            } else {
                draw_native_text(ctx, true, done_x - 24.0f, done_y, done_z, col, badge);
            }
        } else if (fc->valid && (fc->mode != FE5E_ROLL_NORMAL || fc->mods.canceled)) {
            const char *badge = (fc->mode == FE5E_ROLL_ADVANTAGE)    ? "ADV"
                              : (fc->mode == FE5E_ROLL_DISADVANTAGE) ? "DIS"
                                                                     : "CXL";
            uint32_t col = (fc->mode == FE5E_ROLL_ADVANTAGE)    ? pack_rgba(0x14, 0x7A, 0x24, 0xFF)
                         : (fc->mode == FE5E_ROLL_DISADVANTAGE) ? pack_rgba(0xC0, 0x1E, 0x1E, 0xFF)
                                                                : pack_rgba(0xB8, 0x62, 0x00, 0xFF);
            if (side == 0) {
                draw_native_text(ctx, false, done_x + 14.0f, done_y, done_z, col, badge);
            } else {
                draw_native_text(ctx, true, done_x - 24.0f, done_y, done_z, col, badge);
            }
        }
    } else if (done_lr == LR_TOP_FC_CRIT) {
        int side = (done_x < 200.0f) ? 0 : 1;
        const ForecastSideUi5e *fc = &g_top_fc[side];
        if (fc->valid && side == 0) {
            draw_top_forecast_5e_panel(ctx, done_z, fc);
        }
    }
}

/*
 * Map Awakening's Shift-JIS MID_H_INFO_* touch-tooltip keys to dedicated fixed pool slots (0..4).
 * Verified Shift-JIS bytes from Menu.bin.lz (octal escapes avoid \x greed).
 */
int fe5e_status_tooltip_slot_for_key(const char *key) {
    if (!key) return -1;
    if (strcmp(key, "MID_H_INFO_\215U\214\202") == 0) return 0; /* Atk */
    if (strcmp(key, "MID_H_INFO_\226\275\222\206") == 0) return 1; /* Hit -> Bns */
    if (strcmp(key, "MID_H_INFO_\225K\216E") == 0)     return 2; /* Crit */
    if (strcmp(key, "MID_H_INFO_\211\361\224\360") == 0) return 3;  /* Avo -> AC */
    if (strcmp(key, "MID_H_INFO_\210\332\223\256") == 0) return 4;  /* Mov */
    if (strcmp(key, "MID_H_INFO_\227\315") == 0)         return 5;  /* Str */
    if (strcmp(key, "MID_H_INFO_\226\202\227\315") == 0) return 6;  /* Mag */
    if (strcmp(key, "MID_H_INFO_\213\132") == 0)         return 7;  /* Skl */
    if (strcmp(key, "MID_H_INFO_\221\254\202\263") == 0) return 8;  /* Spd */
    if (strcmp(key, "MID_H_INFO_\215\113\211\136") == 0) return 9;  /* Lck */
    if (strcmp(key, "MID_H_INFO_\216\347\224\365") == 0) return 10; /* Def */
    if (strcmp(key, "MID_H_INFO_\226\202\226\150") == 0) return 11; /* Res */
    if (strcmp(key, "MID_H_INFO_\214\225") == 0)         return 12; /* Sword */
    if (strcmp(key, "MID_H_INFO_\221\204") == 0)         return 13; /* Lance */
    if (strcmp(key, "MID_H_INFO_\225\200") == 0)         return 14; /* Axe */
    if (strcmp(key, "MID_H_INFO_\213|") == 0)            return 15; /* Bow */
    if (strcmp(key, "MID_H_INFO_\226\202\223\271\217\221") == 0) return 16; /* Tome */
    if (strcmp(key, "MID_H_INFO_\217\361") == 0)         return 17; /* Staff */
    return -1;
}

/*
 * Live 5e Tooltip Breakdown for Bottom-Screen Unit Stat Sheet (slots 0..17).
 * Slots 0..4 are live per-unit combat/move breakdowns; slots 5..11 are 5e base stats;
 * slots 12..17 are live Weapon Proficiency '+' sub-tier mastery descriptions.
 */
bool fe5e_format_status_tooltip_slot(Context *ctx, int slot_id, char *out, uint32_t out_sz) {
    if (!ctx || !out || out_sz < 48u || slot_id < 0 || slot_id > 17) return false;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();

    if (slot_id >= 12 && slot_id <= 17) {
        static const char *const wnames[6] = { "Sword", "Lance", "Axe", "Bow", "Tome", "Staff" };
        int wt = slot_id - 12;
        const char *wn = wnames[wt];
        if (g_status_unit_ptr < 0x00100000u) {
            snprintf(out, out_sz, "%s Mastery: '+' sub-tiers grant\nbonus Hit/Dmg for matching rank.", wn);
            return true;
        }
        uint8_t wexp = read_effective_weapon_wexp(ctx, g_status_unit_ptr, (uint8_t)wt);
        if (wexp == 0u) {
            snprintf(out, out_sz, "%s Rank: --\nThis class cannot use %ss.", wn, wn);
            return true;
        }
        Fe5eWeaponRankTier r = fe5e_wexp_to_rank_tier(wexp);
        const char *rname = fe5e_rank_tier_label(r);
        if (wt == 5) {
            /* Staves unlock higher healing/utility tiers rather than attack/damage mastery */
            static const uint8_t next_tbl[10] = {
                FE5E_WEXP_E, FE5E_WEXP_D, FE5E_WEXP_D_PLUS, FE5E_WEXP_C, FE5E_WEXP_C_PLUS,
                FE5E_WEXP_B, FE5E_WEXP_B_PLUS, FE5E_WEXP_A, FE5E_WEXP_MAX_A_PLUS, 0u
            };
            uint8_t next_t = ((int)r >= 0 && (int)r < 10) ? next_tbl[(int)r] : 0u;
            if (next_t == 0u) {
                snprintf(out, out_sz, "Staff Mastery: A+ (MAX)\nCan wield all Healing & Utility staves.");
            } else {
                snprintf(out, out_sz, "Staff Rank: %s (%u/%u WEXP)\nUnlocks higher Healing & Utility staves.",
                         rname, (unsigned)wexp, (unsigned)next_t);
            }
            return true;
        }
        switch (r) {
            case FE5E_WRANK_A_PLUS:
                snprintf(out, out_sz, "%s Mastery: A+ (MAX)\nBuff: +1 Hit, +3 Dmg.", wn);
                return true;
            case FE5E_WRANK_A:
                snprintf(out, out_sz, "%s Rank: A (%u/%u WEXP to A+)\nA+ Buff: +1 Hit, +3 Dmg.",
                         wn, (unsigned)wexp, (unsigned)FE5E_WEXP_MAX_A_PLUS);
                return true;
            case FE5E_WRANK_B_PLUS:
                snprintf(out, out_sz, "%s Mastery: B+ (%u/%u WEXP to A)\nBuff: +1 Hit, +2 Dmg.",
                         wn, (unsigned)wexp, (unsigned)FE5E_WEXP_A);
                return true;
            case FE5E_WRANK_B:
                snprintf(out, out_sz, "%s Rank: B (%u/%u WEXP to B+)\nB+ Buff: +1 Hit, +2 Dmg.",
                         wn, (unsigned)wexp, (unsigned)FE5E_WEXP_B_PLUS);
                return true;
            case FE5E_WRANK_C_PLUS:
                snprintf(out, out_sz, "%s Mastery: C+ (%u/%u WEXP to B)\nBuff: +2 Dmg.",
                         wn, (unsigned)wexp, (unsigned)FE5E_WEXP_B);
                return true;
            case FE5E_WRANK_C:
                snprintf(out, out_sz, "%s Rank: C (%u/%u WEXP to C+)\nC+ Buff: +2 Dmg.",
                         wn, (unsigned)wexp, (unsigned)FE5E_WEXP_C_PLUS);
                return true;
            case FE5E_WRANK_D_PLUS:
                snprintf(out, out_sz, "%s Mastery: D+ (%u/%u WEXP to C)\nBuff: +1 Dmg.",
                         wn, (unsigned)wexp, (unsigned)FE5E_WEXP_C);
                return true;
            case FE5E_WRANK_D:
                snprintf(out, out_sz, "%s Rank: D (%u/%u WEXP to D+)\nD+ Buff: +1 Dmg.",
                         wn, (unsigned)wexp, (unsigned)FE5E_WEXP_D_PLUS);
                return true;
            default:
                snprintf(out, out_sz, "%s Rank: E (%u/%u WEXP to D)\nCan equip E-rank %ss.",
                         wn, (unsigned)wexp, (unsigned)FE5E_WEXP_D, wn);
                return true;
        }
    }

    switch (slot_id) {
        case 5:
            snprintf(out, out_sz, "Strength: adds to melee Attack and\nDamage rolls (non-Finesse & Thrown).");
            return true;
        case 6:
            snprintf(out, out_sz, "Magic: adds to Spell Attack, Damage,\nSpell Save DC, and Staff healing.");
            return true;
        case 7:
            snprintf(out, out_sz, "Skill: +1 Attack Bonus at 15/30/45 SKL.\nAlso raises proc-skill trigger rates.");
            return true;
        case 8:
            snprintf(out, out_sz, "Speed: adds to Initiative, DEX Saves,\nLight/Med AC, and Bow/Finesse rolls.");
            return true;
        case 9:
            snprintf(out, out_sz, "Luck: grants Halfling Luck at LCK %u+\n(automatically rerolls Nat 1 attacks).",
                     (unsigned)FE5E_LUCKY_THRESHOLD);
            return true;
        case 10:
            snprintf(out, out_sz, "Defense: scales Armor Class (AC) for\nMedium, Heavy, and Barbarian classes.");
            return true;
        case 11:
            snprintf(out, out_sz, "Resistance: adds to WIS Saving Throws\nagainst hostile Save Spells.");
            return true;
        default:
            break;
    }

    if (slot_id == 4) {
        if (!cfg || !cfg->enable_free_movement) return false;
        if (g_status_unit_mov > 0) {
            float max_m = (float)g_status_unit_mov * 1.5f;
            snprintf(out, out_sz, "Max Move: %.1fm per turn\nDash adds +%.1fm (uses Action)",
                     max_m, max_m);
        } else {
            snprintf(out, out_sz, "Max Move distance per turn (meters).\nDash adds +base Move (uses Action).");
        }
        return true;
    }

    if (g_status_unit_ptr < 0x00100000u) {
        switch (slot_id) {
            case 0: snprintf(out, out_sz, "Equipped weapon damage dice and modifiers."); return true;
            case 1: snprintf(out, out_sz, "5e Attack Roll bonus (1d20 + Bonus vs AC)."); return true;
            case 2: snprintf(out, out_sz, "Critical hit chance (rolls damage dice twice)."); return true;
            case 3: snprintf(out, out_sz, "Armor Class (AC): target roll enemies need to hit."); return true;
            default: return false;
        }
    }

    Fe5eUnitSnapshot snap;
    bool has_wpn = build_unit_status_snapshot(ctx, g_status_unit_ptr, &snap);
    if (!has_wpn) {
        if (slot_id == 0) {
            snprintf(out, out_sz, "Damage: Unarmed\nNo attacking weapon equipped.");
            return true;
        }
        if (slot_id == 1) {
            snprintf(out, out_sz, "Attack Bonus: --\nNo attacking weapon equipped.");
            return true;
        }
        if (slot_id == 2) {
            snprintf(out, out_sz, "Crit: 0%%\nNo attacking weapon equipped.");
            return true;
        }
        /* slot_id == 3 (AC): still compute full live AC including Pair-Up, Skills, and Ring Auras! */
        uint32_t jp = 0;
        uint8_t stats[8] = {0};
        read_unit_base_stats(ctx, g_status_unit_ptr, stats, &jp);
        snap.hp_max = stats[0];
        snap.fe_spd = stats[4];
        snap.fe_def = stats[6];
        int jidx = fe5e_job_ptr_to_idx(ctx, jp);
        snap.class_id = (jidx >= 0) ? (uint8_t)jidx : 0u;
        snap.is_promoted = fe5e_job_is_promoted(snap.class_id) ? 1u : 0u;
        safe_read8(ctx, g_status_unit_ptr + 0x8Du, &snap.level);
        if (snap.level == 0) snap.level = 1;
        safe_read8(ctx, g_status_unit_ptr + 0x8Fu, &snap.hp_current);
        uint32_t u_flags = 0, pair_ptr = 0;
        safe_read32(ctx, g_status_unit_ptr + 0x94u, &u_flags);
        safe_read32(ctx, g_status_unit_ptr + 0x70u, &pair_ptr);
        if ((u_flags & 0x02u) != 0 && pair_ptr >= 0x00100000u && cfg && cfg->enable_5e_pairup) {
            uint32_t p_jp = 0;
            uint8_t p_stats[8] = {0};
            read_unit_base_stats(ctx, pair_ptr, p_stats, &p_jp);
            int pjidx = fe5e_job_ptr_to_idx(ctx, p_jp);
            snap.pair_active = true;
            snap.pair_job_idx = (pjidx >= 0) ? (uint8_t)pjidx : 0u;
            snap.pair_support_rank = query_support_rank(ctx, cfg, g_status_unit_ptr, pair_ptr);
        }
        apply_standalone_auras_and_skills(ctx, g_status_unit_ptr, &snap);
    }

    Fe5ePairUpBonus pu = fe5e_compute_pairup_bonus(&snap);

    if (slot_id == 3) {
        int32_t ac = fe5e_compute_ac(&snap);
        Fe5eArmorTier atier = fe5e_job_armor_tier(snap.class_id);
        const char *tier = fe5e_armor_tier_name(atier);
        bool promoted = (snap.is_promoted != 0) || fe5e_job_is_promoted(snap.class_id);
        int32_t base_ac = 10, def_b = 0, spd_b = 0;
        switch (atier) {
            case FE5E_ARMOR_HEAVY: {
                int32_t d = (int32_t)snap.fe_def;
                base_ac = 14;
                def_b = (d <= 20) ? (d > 8 ? (d - 8) / 3 : 0) : (4 + (d - 20) / 5);
                break;
            }
            case FE5E_ARMOR_MEDIUM: {
                int32_t d = (int32_t)snap.fe_def;
                base_ac = 12;
                def_b = (d > 6 ? (d - 6) / 4 : 0);
                if (def_b > 5) def_b = 5;
                spd_b = fe5e_stat_to_mod(snap.fe_spd);
                if (spd_b < 0) spd_b = 0;
                if (spd_b > 2) spd_b = 2;
                break;
            }
            case FE5E_ARMOR_LIGHT:
                base_ac = promoted ? 12 : 11;
                spd_b = fe5e_stat_to_mod(snap.fe_spd);
                break;
            case FE5E_ARMOR_UNARMORED:
                base_ac = 10;
                spd_b = fe5e_stat_to_mod(snap.fe_spd);
                break;
            case FE5E_ARMOR_UNARMORED_DEF:
                base_ac = 10;
                spd_b = fe5e_stat_to_mod(snap.fe_spd);
                if (spd_b < 0) spd_b = 0;
                def_b = fe5e_stat_to_mod(snap.fe_def);
                if (def_b < 0) def_b = 0;
                break;
        }
        uint32_t pos = (uint32_t)snprintf(out, out_sz, "Armor Class: %d (%s)\nBase %d",
                                          (int)ac, tier, (int)base_ac);
        if (def_b != 0 && pos + 10u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", DEF %+d", (int)def_b);
        }
        if (spd_b != 0 && pos + 10u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", SPD %+d", (int)spd_b);
        }
        if (pu.active && pu.ac_bonus > 0 && pos + 10u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Pair +%d", (int)pu.ac_bonus);
        }
        if (snap.skill_ac_mod != 0 && pos + 12u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Skill %+d", (int)snap.skill_ac_mod);
        }
        if (snap.aura_ac_mod != 0 && pos + 11u < out_sz) {
            snprintf(out + pos, out_sz - pos, ", Aura %+d", (int)snap.aura_ac_mod);
        }
        return true;
    }

    Fe5eDamageProfile dp = fe5e_compute_damage_profile(&snap, NULL);

    if (slot_id == 0) {
        char expr[32];
        format_dice_expr(&dp, expr, sizeof(expr));
        bool used_dex = false;
        uint8_t pstat = fe5e_primary_attack_stat(&snap, &used_dex);
        int32_t smod  = fe5e_stat_to_mod(pstat);
        int32_t ench  = fe5e_weapon_enchant_bonus(snap.weapon_wexp, snap.weapon_might);
        int32_t fdmg  = fe5e_forge_dmg_bonus(snap.forge_mt_pips);
        uint8_t req_w = fe5e_weapon_effective_req_wexp(snap.weapon_id, snap.weapon_wexp);
        int32_t rdmg  = fe5e_rank_dmg_bonus_ex(snap.unit_weapon_wexp, req_w);
        Fe5eWeaponRankTier mt = fe5e_weapon_mastery_tier(snap.unit_weapon_wexp, req_w);
        const char *slbl = (snap.is_magic || (dp.weapon_props & FE5E_WPROP_MAGIC)) ? "MAG"
                         : used_dex ? "DEX" : "STR";

        uint32_t pos = (uint32_t)snprintf(
            out, out_sz, "Damage: %s (%d-%d) %s\n%s %+d",
            expr, dp.min_dmg, dp.max_dmg, fe5e_damage_type_name(dp.damage_type),
            slbl, (int)smod
        );
        if (ench > 0 && pos + 10u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Wpn +%d", (int)ench);
        }
        if (fdmg > 0 && pos + 12u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Forge +%d", (int)fdmg);
        }
        if (rdmg > 0 && pos + 14u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", %s +%d", fe5e_rank_tier_label(mt), (int)rdmg);
        }
        if (pu.active && pu.dmg_dice_count > 0 && pos + 12u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Pair +%ud%u",
                                      (unsigned)pu.dmg_dice_count, (unsigned)pu.dmg_dice_sides);
        } else if (pu.active && pu.dmg_bonus > 0 && pos + 12u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Pair +%d", (int)pu.dmg_bonus);
        }
        if (dp.skill_dice_count > 0u && pos + 14u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Skill +%ud%u",
                                      (unsigned)dp.skill_dice_count, (unsigned)dp.skill_dice_sides);
        }
        if (snap.skill_dmg_mod != 0 && pos + 12u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Skill %+d", (int)snap.skill_dmg_mod);
        }
        if (dp.save_type != FE5E_SAVE_NONE && pos + 16u < out_sz) {
            snprintf(out + pos, out_sz - pos, ", %s DC%d", fe5e_save_type_name(dp.save_type), (int)dp.save_dc);
        }
        return true;
    }

    if (slot_id == 1) {
        if (dp.save_type != FE5E_SAVE_NONE) {
            bool promoted = (snap.is_promoted != 0) || fe5e_job_is_promoted(snap.class_id);
            int32_t prof  = fe5e_proficiency_bonus(snap.level, promoted);
            int32_t mmod  = fe5e_stat_to_mod(snap.fe_mag);
            int32_t ench  = fe5e_weapon_enchant_bonus(snap.weapon_wexp, snap.weapon_might);
            int32_t fhit  = fe5e_forge_hit_bonus(snap.forge_hit_pips);
            uint32_t pos = (uint32_t)snprintf(
                out, out_sz, "Spell Save: %s DC %d (Half on Save)\n8 + Prof +%d, MAG %+d",
                fe5e_save_type_name(dp.save_type), (int)dp.save_dc, (int)prof, (int)mmod
            );
            if (ench > 0 && pos + 10u < out_sz) {
                pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Wpn +%d", (int)ench);
            }
            if (fhit > 0 && pos + 12u < out_sz) {
                snprintf(out + pos, out_sz - pos, ", Forge +%d", (int)fhit);
            }
            return true;
        }
        int32_t atk_b = fe5e_compute_attack_bonus(&snap);
        bool promoted = (snap.is_promoted != 0) || fe5e_job_is_promoted(snap.class_id);
        int32_t prof  = fe5e_proficiency_bonus(snap.level, promoted);
        bool used_dex = false;
        int32_t smod  = fe5e_stat_to_mod(fe5e_primary_attack_stat(&snap, &used_dex));
        int32_t skl_b = fe5e_stat_to_mod(snap.fe_skl) / 3;
        int32_t ench  = fe5e_weapon_enchant_bonus(snap.weapon_wexp, snap.weapon_might)
                      + fe5e_weapon_acc_bonus(snap.weapon_id);
        int32_t fhit  = fe5e_forge_hit_bonus(snap.forge_hit_pips);
        uint8_t req_w = fe5e_weapon_effective_req_wexp(snap.weapon_id, snap.weapon_wexp);
        int32_t ratk  = fe5e_rank_atk_bonus_ex(snap.unit_weapon_wexp, req_w);
        Fe5eWeaponRankTier mt = fe5e_weapon_mastery_tier(snap.unit_weapon_wexp, req_w);
        const char *slbl = (snap.is_magic || (dp.weapon_props & FE5E_WPROP_MAGIC)) ? "MAG"
                         : used_dex ? "DEX" : "STR";
        uint32_t pos;
        if (pu.active && pu.bless_die > 0u) {
            pos = (uint32_t)snprintf(out, out_sz, "Attack Bonus: 1d20 %+d +1d%u vs AC\nProf +%d, %s %+d",
                                     (int)atk_b, (unsigned)pu.bless_die, (int)prof, slbl, (int)smod);
        } else {
            pos = (uint32_t)snprintf(out, out_sz, "Attack Bonus: 1d20 %+d vs AC\nProf +%d, %s %+d",
                                     (int)atk_b, (int)prof, slbl, (int)smod);
        }
        if (skl_b != 0 && pos + 10u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", SKL %+d", (int)skl_b);
        }
        if (ench > 0 && pos + 10u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Wpn +%d", (int)ench);
        }
        if (fhit > 0 && pos + 12u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Forge +%d", (int)fhit);
        }
        if (ratk > 0 && pos + 14u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", %s +%d", fe5e_rank_tier_label(mt), (int)ratk);
        }
        if (pu.active && pu.atk_bonus > 0 && pos + 12u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Pair +%d", (int)pu.atk_bonus);
        }
        if (snap.skill_atk_mod != 0 && pos + 12u < out_sz) {
            pos += (uint32_t)snprintf(out + pos, out_sz - pos, ", Skill %+d", (int)snap.skill_atk_mod);
        }
        if (snap.aura_atk_mod != 0 && pos + 11u < out_sz) {
            snprintf(out + pos, out_sz - pos, ", Aura %+d", (int)snap.aura_atk_mod);
        }
        return true;
    }

    /* slot_id == 2: Crit */
    if (dp.save_type != FE5E_SAVE_NONE) {
        snprintf(out, out_sz, "Crit: 0%% (Save Spell)\nSaving Throw spells cannot Crit.");
    } else {
        uint8_t thr = fe5e_effective_crit_threshold(&snap);
        bool lucky  = fe5e_has_halfling_luck(snap.fe_lck);
        uint8_t pct = fe5e_calc_crit_chance_pct_ex(thr, FE5E_ROLL_NORMAL, lucky);
        uint32_t pos;
        if (thr < 20u) {
            pos = (uint32_t)snprintf(out, out_sz, "Crit: %u-20 (%u%%, 2x Dice)\n", (unsigned)thr, (unsigned)pct);
        } else {
            pos = (uint32_t)snprintf(out, out_sz, "Crit: Nat 20 (%u%%, 2x Dice)\n", (unsigned)pct);
        }
        if (snap.skill_crit_bonus > 0u || snap.aura_crit_bonus > 0u) {
            bool first = true;
            if (snap.skill_crit_bonus > 0u && pos + 18u < out_sz) {
                pos += (uint32_t)snprintf(out + pos, out_sz - pos, "Skill +%u Crit", (unsigned)snap.skill_crit_bonus);
                first = false;
            }
            if (snap.aura_crit_bonus > 0u && pos + 18u < out_sz) {
                pos += (uint32_t)snprintf(out + pos, out_sz - pos, "%sAura +%u Crit", first ? "" : ", ", (unsigned)snap.aura_crit_bonus);
                first = false;
            }
            if (lucky && pos + 16u < out_sz) {
                snprintf(out + pos, out_sz - pos, ", Halfling Luck");
            }
        } else {
            snprintf(out + pos, out_sz - pos, "Halfling Luck (LCK %u+): %s",
                     (unsigned)FE5E_LUCKY_THRESHOLD, lucky ? "Active" : "Inactive");
        }
    }
    return true;
}

/*
 * Hook 3d: f_002E23B8 — Native UI sprite drawer
 *  - Hides right-side Enemy card/label/weapon-bar sprites in Top-Screen Full Battle Forecast
 *  - Moves Player "x2" / "x4" follow-up badge OUTSIDE the parchment card so it never clips over "min-max"
 */
void f_002E23B8(Context *ctx) {
    if (ctx->r[15] == 0x002E23B8u) {
        uint32_t lr = ctx->r[14];
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (should_hide_top_fc_enemy_side(cfg) &&
            (lr == LR_TOP_FC_ENEMY_CARD1 || lr == LR_TOP_FC_ENEMY_CARD2 || lr == LR_TOP_FC_ENEMY_WPNBG)) {
            ctx->r[15] = lr;
            return;
        }
        if (lr == LR_FORGE_ARROW_R && g_forge_ui.valid && cfg && cfg->enable_5e_forecast_ui) {
            int32_t tot = (g_forge_ui.mt_pips < 0 ? -g_forge_ui.mt_pips : g_forge_ui.mt_pips)
                        + (g_forge_ui.hit_pips < 0 ? -g_forge_ui.hit_pips : g_forge_ui.hit_pips)
                        + (g_forge_ui.crit_pips < 0 ? -g_forge_ui.crit_pips : g_forge_ui.crit_pips);
            if (tot >= (int32_t)FE5E_FORGE_MAX_TOTAL_PIPS) {
                ctx->r[15] = lr;
                return;
            }
        }
        if (cfg->enable_5e_forecast_ui && cfg->enable_5e_damage_rolls &&
            (lr == LR_TOP_FC_X2 || lr == LR_TOP_FC_X4)) {
            float sx = u32_to_float(ctx->vfp[0]);
            if (sx >= 200.0f && should_hide_top_fc_enemy_side(cfg)) {
                ctx->r[15] = lr;
                return;
            }
            /* side 0 (Player, left card): snug flush against right gold border */
            if (sx < 200.0f) {
                sx += 41.0f;
            } else {
                sx -= 68.0f;
            }
            ctx->vfp[0] = float_to_u32(sx);
        }
    }
    __orig_f_002E23B8(ctx);
}

/*
 * Hooks 3e..3i: Suppress right-side Enemy portrait, name pills, weapon bar, HP, and '-' dashes
 * in Top-Screen Full Battle Forecast (f_001FD9B0 / f_00416854) so the top-right 5e Roll Breakdown
 * renders cleanly with zero clutter (enemy stats remain visible on the bottom screen).
 */
void f_002E12C4(Context *ctx) {
    if (ctx->r[15] == 0x002E12C4u && ctx->r[14] == LR_TOP_FC_ENEMY_PORTRAIT) {
        if (should_hide_top_fc_enemy_side(fe5e_debug_get())) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_002E12C4(ctx);
}

void f_002DFD98(Context *ctx) {
    if (ctx->r[15] == 0x002DFD98u &&
        (ctx->r[14] == LR_TOP_FC_ENEMY_PAIR_NAME || ctx->r[14] == LR_TOP_FC_ENEMY_NAME)) {
        if (should_hide_top_fc_enemy_side(fe5e_debug_get())) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_002DFD98(ctx);
}

void f_0041670C(Context *ctx) {
    if (ctx->r[15] == 0x0041670Cu && ctx->r[14] == LR_TOP_FC_WPN_BAR && (int32_t)ctx->r[1] >= 200) {
        if (should_hide_top_fc_enemy_side(fe5e_debug_get())) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_0041670C(ctx);
}

void f_002B7948(Context *ctx) {
    if (ctx->r[15] == 0x002B7948u) {
        uint32_t lr = ctx->r[14];
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (lr == LR_TOP_FC_HP && u32_to_float(ctx->vfp[0]) >= 200.0f) {
            if (should_hide_top_fc_enemy_side(cfg)) {
                ctx->r[15] = lr;
                return;
            }
        } else if (lr == LR_STATUS_MOV) {
            int32_t mov_tiles = (int32_t)ctx->r[1];
            g_status_unit_mov = mov_tiles;
            if (cfg && cfg->enable_free_movement && mov_tiles > 0) {
                uint32_t color_ptr = ctx->r[0];
                float cx = u32_to_float(ctx->vfp[0]);
                float cy = u32_to_float(ctx->vfp[1]);
                uint32_t z_bits = ctx->vfp[2];
                uint32_t rgba = pack_rgba(0x40, 0x28, 0x10, 0xFF);
                safe_read32(ctx, color_ptr, &rgba);
                char mov_buf[16];
                snprintf(mov_buf, sizeof(mov_buf), "%.1fm", (float)mov_tiles * 1.5f);
                uint32_t prev_style = call_font_get_style(ctx);
                call_font_set_style(ctx, 3u); /* UI_S fits "10.5m" cleanly under boot icon */
                int w = measure_native_text(ctx, mov_buf);
                draw_native_text(ctx, false, cx - (float)w * 0.5f, cy + 1.0f, z_bits, rgba, mov_buf);
                call_font_set_style(ctx, prev_style);
                ctx->r[15] = lr;
                return;
            }
        }
    }
    __orig_f_002B7948(ctx);
}

void f_002E0778(Context *ctx) {
    if (ctx->r[15] == 0x002E0778u && u32_to_float(ctx->vfp[0]) >= 200.0f &&
        (ctx->r[14] == LR_TOP_FC_DASH_DMG || ctx->r[14] == LR_TOP_FC_DASH_HIT || ctx->r[14] == LR_TOP_FC_DASH_CRIT)) {
        if (should_hide_top_fc_enemy_side(fe5e_debug_get())) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_002E0778(ctx);
}

/* ============================================================================
 * Bounded 5e Forging Hooks (f_0026B890, f_003E10F0, f_003E0708, f_003DFE20, f_003E0E80)
 *   - Caps Forge pips to 5e bounded accuracy:
 *       Mt   : max 3 pips (+1 Dmg each, max +3)
 *       Hit  : max 2 pips (+1 Attack Roll or +1 Save DC each, max +2)
 *       Crit : max 2 pips (-1 Crit Threshold each, floor 17-20; 0 on Save Spells)
 *       Total: max 4 pips across all 3 rows (down from vanilla's 8)
 *   - Captures live Forge row & weapon state so f_002E0818 displays live 5e dice/bonus/Crit%!
 * ============================================================================ */

static uint32_t find_refine_proc(Context *ctx) {
    if (!ctx) return 0u;
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->r[0]   = 0x00507B28u; /* RefineProc descriptor (verified at DAT_0026bc00 / DAT_003e0fd4) */
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x002F4480u;
    f_002F4480(ctx);
    uint32_t proc = ctx->r[0];

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[14] = sr14; ctx->r[15] = sr15;
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
    return (proc >= 0x00100000u) ? proc : 0u;
}

static bool resolve_refine_weapon(
    Context *ctx,
    uint32_t proc,
    uint16_t *out_base_id,
    uint8_t  *out_base_wexp,
    uint8_t  *out_base_might,
    uint8_t  *out_base_crit
) {
    if (!ctx || proc < 0x00100000u) return false;
    uint32_t tbl_ptr_addr = 0u, item_table = 0u;
    if (!safe_read32(ctx, 0x002F55ACu, &tbl_ptr_addr) || tbl_ptr_addr < 0x00100000u ||
        !safe_read32(ctx, tbl_ptr_addr, &item_table) || item_table < 0x00100000u) {
        return false;
    }

    uint32_t unit_ptr = 0u;
    uint16_t raw_id   = 0u;
    safe_read32(ctx, proc + 0x3Cu, &unit_ptr);
    if (unit_ptr >= 0x00100000u) {
        uint32_t slot_u = 0u;
        safe_read32(ctx, proc + 0x40u, &slot_u);
        if (slot_u < 5u) {
            uint8_t lo = 0u, hi = 0u;
            if (safe_read8(ctx, unit_ptr + 0xA0u + slot_u * 4u, &lo) &&
                safe_read8(ctx, unit_ptr + 0xA1u + slot_u * 4u, &hi)) {
                raw_id = (uint16_t)(lo | ((uint16_t)hi << 8));
            }
        }
    } else {
        uint8_t lo = 0u, hi = 0u;
        if (safe_read8(ctx, proc + 0x44u, &lo) && safe_read8(ctx, proc + 0x45u, &hi)) {
            raw_id = (uint16_t)(lo | ((uint16_t)hi << 8));
        }
    }
    if (raw_id == 0u) return false;

    uint32_t item_ptr = item_table + (uint32_t)raw_id * 0x38u;
    uint16_t base_id  = resolve_weapon_id_from_item_ptr(ctx, item_ptr, raw_id);
    uint32_t base_ptr = (base_id > 0u && base_id < 198u)
                      ? (item_table + (uint32_t)base_id * 0x38u)
                      : item_ptr;

    if (out_base_id)    *out_base_id    = base_id;
    if (out_base_wexp)  { *out_base_wexp  = 0u; safe_read8(ctx, base_ptr + 0x1Cu, out_base_wexp); }
    if (out_base_might) { *out_base_might = 5u; safe_read8(ctx, base_ptr + 0x20u, out_base_might); }
    if (out_base_crit)  { *out_base_crit  = 0u; safe_read8(ctx, base_ptr + 0x22u, out_base_crit); }
    return true;
}

void f_0026B890(Context *ctx) {
    if (ctx->r[15] == 0x0026B890u) {
        g_forge_ui.valid = false;
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t item_obj = ctx->r[0];
        if (cfg && cfg->enable_5e_forecast_ui && item_obj >= 0x00100000u) {
            uint32_t vtbl = 0u;
            if (safe_read32(ctx, item_obj, &vtbl)) {
                int kind = -1;
                if (vtbl == 0x004AA4D4u)      kind = 0; /* EditPower    (Mt)   */
                else if (vtbl == 0x004AA32Cu) kind = 1; /* EditHit      (Hit)  */
                else if (vtbl == 0x004AA1E8u) kind = 2; /* EditCritical (Crit) */
                if (kind >= 0) {
                    uint32_t proc = find_refine_proc(ctx);
                    uint16_t base_id = 0u;
                    uint8_t  b_wexp = 0u, b_mt = 5u, b_crit = 0u;
                    if (proc != 0u && resolve_refine_weapon(ctx, proc, &base_id, &b_wexp, &b_mt, &b_crit)) {
                        uint32_t mp = 0u, hp = 0u, cp = 0u;
                        safe_read32(ctx, proc + 0x50u, &mp);
                        safe_read32(ctx, proc + 0x54u, &hp);
                        safe_read32(ctx, proc + 0x58u, &cp);
                        g_forge_ui.valid      = true;
                        g_forge_ui.row_kind   = kind;
                        g_forge_ui.base_id    = base_id;
                        g_forge_ui.base_wexp  = b_wexp;
                        g_forge_ui.base_might = b_mt;
                        g_forge_ui.base_crit  = b_crit;
                        g_forge_ui.mt_pips    = (int32_t)mp;
                        g_forge_ui.hit_pips   = (int32_t)hp;
                        g_forge_ui.crit_pips  = (int32_t)cp;
                    }
                }
            }
        }
    }
    __orig_f_0026B890(ctx);
}

void f_003E10F0(Context *ctx) {
    if (ctx->r[15] == 0x003E10F0u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_forecast_ui) {
            uint32_t proc = find_refine_proc(ctx);
            int32_t min_p = 0;
            if (proc != 0u) {
                uint32_t raw = 0u;
                if (safe_read32(ctx, proc + 0x5Cu, &raw)) min_p = (int32_t)raw;
            }
            int32_t cap = (int32_t)FE5E_FORGE_MAX_MT_PIPS;
            if (min_p > cap) cap = min_p;
            if (cap > 5) cap = 5;
            ctx->r[0]  = (uint32_t)cap;
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003E10F0(ctx);
}

void f_003E0708(Context *ctx) {
    if (ctx->r[15] == 0x003E0708u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_forecast_ui) {
            uint32_t proc = find_refine_proc(ctx);
            int32_t min_p = 0;
            if (proc != 0u) {
                uint32_t raw = 0u;
                if (safe_read32(ctx, proc + 0x60u, &raw)) min_p = (int32_t)raw;
            }
            int32_t cap = (int32_t)FE5E_FORGE_MAX_HIT_PIPS;
            if (min_p > cap) cap = min_p;
            if (cap > 5) cap = 5;
            ctx->r[0]  = (uint32_t)cap;
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003E0708(ctx);
}

void f_003DFE20(Context *ctx) {
    if (ctx->r[15] == 0x003DFE20u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_forecast_ui) {
            uint32_t proc = find_refine_proc(ctx);
            int32_t min_p = 0;
            int32_t cap = (int32_t)FE5E_FORGE_MAX_CRIT_PIPS;
            if (proc != 0u) {
                uint32_t raw = 0u;
                if (safe_read32(ctx, proc + 0x64u, &raw)) min_p = (int32_t)raw;
                uint16_t base_id = 0u;
                uint8_t  b_crit = 0u;
                if (resolve_refine_weapon(ctx, proc, &base_id, NULL, NULL, &b_crit)) {
                    if (fe5e_weapon_save_type(base_id) != FE5E_SAVE_NONE) {
                        cap = 0; /* Save Spells cannot Crit in 5e/BG3 */
                    } else {
                        uint8_t thr = fe5e_weapon_crit_threshold(b_crit);
                        Fe5eWeaponProfile wp = fe5e_weapon_lookup(base_id);
                        if (wp.valid && wp.crit_threshold >= 2u && wp.crit_threshold < thr) {
                            thr = wp.crit_threshold;
                        }
                        int32_t headroom = (thr > 17u) ? (int32_t)(thr - 17u) : 0;
                        if (headroom < cap) cap = headroom;
                    }
                }
            }
            if (min_p > cap) cap = min_p;
            if (cap > 5) cap = 5;
            ctx->r[0]  = (uint32_t)cap;
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003DFE20(ctx);
}

void f_003E0E80(Context *ctx) {
    if (ctx->r[15] == 0x003E0E80u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_forecast_ui) {
            uint32_t pad_ptr = 0u, pad_bits = 0u;
            if (safe_read32(ctx, 0x004BDD74u, &pad_ptr) && pad_ptr >= 0x00100000u &&
                safe_read32(ctx, pad_ptr + 0x18u, &pad_bits)) {
                bool press_left  = (pad_bits & 0x02000000u) != 0u;
                bool press_right = (pad_bits & 0x01000000u) != 0u;
                if (press_right && !press_left) {
                    uint32_t proc = find_refine_proc(ctx);
                    if (proc != 0u) {
                        uint32_t mp_u = 0u, hp_u = 0u, cp_u = 0u;
                        safe_read32(ctx, proc + 0x50u, &mp_u);
                        safe_read32(ctx, proc + 0x54u, &hp_u);
                        safe_read32(ctx, proc + 0x58u, &cp_u);
                        int32_t mp = (int32_t)mp_u, hp = (int32_t)hp_u, cp = (int32_t)cp_u;
                        int32_t tot = (mp < 0 ? -mp : mp) + (hp < 0 ? -hp : hp) + (cp < 0 ? -cp : cp);
                        if (tot >= (int32_t)FE5E_FORGE_MAX_TOTAL_PIPS) {
                            ctx->r[0]  = 0u;
                            ctx->r[15] = ctx->r[14];
                            return;
                        }
                    }
                }
            }
        }
    }
    __orig_f_003E0E80(ctx);
}

void f_0026BCE0(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x0026BCE0u);
    __orig_f_0026BCE0(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_forecast_ui) {
            int32_t cost = (int32_t)ctx->r[0];
            if (cost > 0) {
                int64_t scaled = (int64_t)cost * (int64_t)FE5E_FORGE_COST_MULT;
                if (scaled > 999999) scaled = 999999;
                ctx->r[0] = (uint32_t)(int32_t)scaled;
            }
        }
    }
}

/* Patch the BattleCalc strike event node just appended by f_002681E0 / f_002687E0
 * whenever a lethal hit knocked an upright Player unit into BG3 Downed state:
 *   - Writes TRUE rolled damage to event+0x28+def_side*4 (fixes "No Damage!" at 1 HP & clamped damage!)
 *   - Writes visual hp_after = 0 to event+0x38+def_side*4 so Battle HP Bar drains completely empty!
 *   - Sets hit_dealt_dmg flag even when clamped_dmg == 0 (1 HP -> Downed).
 * Internal calc->hp[def_side] stays 1 so Awakening emits NO 0x0B DIE opcode (no death quote/vanish),
 * and f_0019757C restores Unit+0x8F = 1 proxy cleanly right when battle ends! */
static void patch_downed_strike_event_node(Context *ctx, uint32_t calc_ptr, uint32_t side_idx, int32_t raw_dmg) {
    if (calc_ptr < 0x00100000u || raw_dmg < 1) return;
    uint32_t tail = 0u;
    if (!safe_read32(ctx, calc_ptr + 0x38u, &tail) || tail < 0x00100000u) return;
    uint8_t ev_type = 0u;
    if (!safe_read8(ctx, tail + 0x04u, &ev_type) || ev_type != 1u) return;

    uint32_t def_side = 1u - (side_idx & 1u);
    if (guest_span_writable(ctx, tail + 0x28u + def_side * 4u, 4u)) {
        mem_write32(ctx, tail + 0x28u + def_side * 4u, (uint32_t)raw_dmg);
    }
    if (guest_span_writable(ctx, tail + 0x38u + def_side * 4u, 4u)) {
        mem_write32(ctx, tail + 0x38u + def_side * 4u, 0u);
    }
    uint32_t fl_addr = calc_ptr + 0x2Cu + side_idx * 2u;
    uint8_t sfl_lo = 0u;
    if (safe_read8(ctx, fl_addr, &sfl_lo) && guest_span_writable(ctx, fl_addr, 1u)) {
        mem_write8(ctx, fl_addr, (uint8_t)(sfl_lo | 1u));
    }
}

/* ============================================================================
 * Hook 4: f_002681E0 — BattleCalc::ResolveStrikeSimple(calc, side_idx)
 * ============================================================================ */
void f_002681E0(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002681E0u);
    static uint32_t s_calc_ptr = 0, s_side_idx = 0;
    static uint32_t s_hp0_before = 0, s_hp1_before = 0;
    static uint32_t s_def_unit = 0;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();

    if (is_entry) {
        fe5e_debug_poll();
        cfg = fe5e_debug_get();
        s_calc_ptr = ctx->r[0];
        s_side_idx = ctx->r[1];
        s_hp0_before = 0u; s_hp1_before = 0u; s_def_unit = 0u;
        safe_read32(ctx, s_calc_ptr + 0x0Cu, &s_hp0_before);
        safe_read32(ctx, s_calc_ptr + 0x10u, &s_hp1_before);

        uint32_t info_ptr = 0u, atk_u = 0u, def_u = 0u;
        uint32_t a_idx = (s_side_idx & 1u);
        uint32_t d_idx = 1u - a_idx;
        if (safe_read32(ctx, s_calc_ptr + 0x00u, &info_ptr) && info_ptr >= 0x00100000u) {
            safe_read32(ctx, info_ptr + a_idx * 0xBCu, &atk_u);
            safe_read32(ctx, info_ptr + d_idx * 0xBCu, &def_u);
        }
        s_def_unit = def_u;

        /* Unconscious units cannot strike/counterattack; skip same-exchange follow-ups on newly Downed unit */
        if (cfg->enable_5e_death_saves) {
            if (fe5e_downed_is_downed(atk_u) ||
                (s_calc_ptr == g_downed_calc_ptr && def_u != 0u && def_u == g_downed_calc_unit)) {
                ctx->r[0]  = 0u;
                ctx->r[15] = ctx->r[14];
                return;
            }
        }

        memset(&g_strike, 0, sizeof(g_strike));
        g_strike.active        = (cfg->enable_5e_attack_rolls != 0);
        g_strike.side_idx      = s_side_idx;
        g_strike.calc_ptr      = s_calc_ptr;
        g_strike.def_calc_hp   = (d_idx == 0u) ? (int32_t)s_hp0_before : (int32_t)s_hp1_before;
        g_strike.skill_id      = 0u;
        g_strike.is_dual_guard = false;

        if (cfg->trace_strikes) {
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "==> ResolveStrikeSimple(calc=0x%08X, side=%u) | HP before: side0=%u side1=%u",
                s_calc_ptr, s_side_idx, s_hp0_before, s_hp1_before
            );
            fe5e_trace_json(
                FE5E_CAT_COMBAT, "strike_simple_enter",
                "\"calc\":\"0x%08X\",\"side\":%u,\"hp0\":%u,\"hp1\":%u",
                s_calc_ptr, s_side_idx, s_hp0_before, s_hp1_before
            );
        }
        fe5e_combat_scope_push();
    }

    __orig_f_002681E0(ctx);

    if (is_entry) {
        bool was_downed_clamped = g_strike.downed_clamped;
        int32_t downed_raw_dmg  = g_strike.downed_raw_dmg;
        g_strike.active = false;
        g_strike.has_sides = false;
        g_strike.rolled = false;
        g_strike.downed_clamped = false;
        fe5e_combat_scope_pop();
        if (ctx->exit == EXIT_NONE) {
            if (was_downed_clamped) {
                patch_downed_strike_event_node(ctx, s_calc_ptr, s_side_idx, downed_raw_dmg);
            }
            uint32_t hp0_after = 0, hp1_after = 0;
            safe_read32(ctx, s_calc_ptr + 0x0Cu, &hp0_after);
            safe_read32(ctx, s_calc_ptr + 0x10u, &hp1_after);
            uint32_t def_hp_after = ((s_side_idx & 1u) == 0u) ? hp1_after : hp0_after;
            if (def_hp_after == 0u && s_def_unit >= 0x00100000u && fe5e_downed_is_downed(s_def_unit)) {
                fe5e_downed_clear(s_def_unit);
                fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                    "[5E DOWN] Coup-de-grace killed Downed unit 0x%08X!", s_def_unit);
            }
            if (cfg->trace_strikes) {
                fe5e_log_cat(
                    FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                    "<== ResolveStrikeSimple(side=%u) ret=%u | HP after: side0=%u(%+d) side1=%u(%+d)",
                    s_side_idx, ctx->r[0],
                    hp0_after, (int32_t)hp0_after - (int32_t)s_hp0_before,
                    hp1_after, (int32_t)hp1_after - (int32_t)s_hp1_before
                );
                fe5e_trace_json(
                    FE5E_CAT_COMBAT, "strike_simple_exit",
                    "\"calc\":\"0x%08X\",\"side\":%u,\"ret\":%u,\"hp0_before\":%u,\"hp0_after\":%u,"
                    "\"hp1_before\":%u,\"hp1_after\":%u",
                    s_calc_ptr, s_side_idx, ctx->r[0], s_hp0_before, hp0_after, s_hp1_before, hp1_after
                );
            }
        }
    }
}

/* ============================================================================
 * Hook 5: f_002687E0 — BattleCalc::ResolveStrikeMain(calc, side_idx, ...)
 * ============================================================================ */
void f_002687E0(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002687E0u);
    static uint32_t s_calc_ptr = 0, s_side_idx = 0;
    static uint32_t s_hp0_before = 0, s_hp1_before = 0;
    static uint32_t s_def_unit = 0;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();

    if (is_entry) {
        fe5e_debug_poll();
        cfg = fe5e_debug_get();
        s_calc_ptr = ctx->r[0];
        s_side_idx = ctx->r[1];
        s_hp0_before = 0u; s_hp1_before = 0u; s_def_unit = 0u;
        safe_read32(ctx, s_calc_ptr + 0x0Cu, &s_hp0_before);
        safe_read32(ctx, s_calc_ptr + 0x10u, &s_hp1_before);

        uint32_t info_ptr = 0u, atk_u = 0u, def_u = 0u;
        uint32_t a_idx = (s_side_idx & 1u);
        uint32_t d_idx = 1u - a_idx;
        if (safe_read32(ctx, s_calc_ptr + 0x00u, &info_ptr) && info_ptr >= 0x00100000u) {
            safe_read32(ctx, info_ptr + a_idx * 0xBCu, &atk_u);
            safe_read32(ctx, info_ptr + d_idx * 0xBCu, &def_u);
        }
        s_def_unit = def_u;

        if (cfg->enable_5e_death_saves) {
            if (fe5e_downed_is_downed(atk_u) ||
                (s_calc_ptr == g_downed_calc_ptr && def_u != 0u && def_u == g_downed_calc_unit)) {
                ctx->r[0]  = 0u;
                ctx->r[15] = ctx->r[14];
                return;
            }
        }

        memset(&g_strike, 0, sizeof(g_strike));
        g_strike.active        = (cfg->enable_5e_attack_rolls != 0);
        g_strike.side_idx      = s_side_idx;
        g_strike.calc_ptr      = s_calc_ptr;
        g_strike.def_calc_hp   = (d_idx == 0u) ? (int32_t)s_hp0_before : (int32_t)s_hp1_before;
        g_strike.skill_id      = ctx->r[2];
        g_strike.is_dual_guard = (ctx->r[3] != 0);

        if (cfg->trace_strikes) {
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "==> ResolveStrikeMain(calc=0x%08X, side=%u) | HP before: side0=%u side1=%u",
                s_calc_ptr, s_side_idx, s_hp0_before, s_hp1_before
            );
            fe5e_trace_json(
                FE5E_CAT_COMBAT, "strike_main_enter",
                "\"calc\":\"0x%08X\",\"side\":%u,\"hp0\":%u,\"hp1\":%u",
                s_calc_ptr, s_side_idx, s_hp0_before, s_hp1_before
            );
        }
        fe5e_combat_scope_push();
    }

    __orig_f_002687E0(ctx);

    if (is_entry) {
        bool was_downed_clamped = g_strike.downed_clamped;
        int32_t downed_raw_dmg  = g_strike.downed_raw_dmg;
        g_strike.active = false;
        g_strike.has_sides = false;
        g_strike.rolled = false;
        g_strike.downed_clamped = false;
        fe5e_combat_scope_pop();
        if (ctx->exit == EXIT_NONE) {
            if (was_downed_clamped) {
                patch_downed_strike_event_node(ctx, s_calc_ptr, s_side_idx, downed_raw_dmg);
            }
            uint32_t hp0_after = 0, hp1_after = 0;
            safe_read32(ctx, s_calc_ptr + 0x0Cu, &hp0_after);
            safe_read32(ctx, s_calc_ptr + 0x10u, &hp1_after);
            uint32_t def_hp_after = ((s_side_idx & 1u) == 0u) ? hp1_after : hp0_after;
            if (def_hp_after == 0u && s_def_unit >= 0x00100000u && fe5e_downed_is_downed(s_def_unit)) {
                fe5e_downed_clear(s_def_unit);
                fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                    "[5E DOWN] Coup-de-grace killed Downed unit 0x%08X!", s_def_unit);
            }
            if (cfg->trace_strikes) {
                fe5e_log_cat(
                    FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                    "<== ResolveStrikeMain(side=%u) ret=%u | HP after: side0=%u(%+d) side1=%u(%+d)",
                    s_side_idx, ctx->r[0],
                    hp0_after, (int32_t)hp0_after - (int32_t)s_hp0_before,
                    hp1_after, (int32_t)hp1_after - (int32_t)s_hp1_before
                );
                fe5e_trace_json(
                    FE5E_CAT_COMBAT, "strike_main_exit",
                    "\"calc\":\"0x%08X\",\"side\":%u,\"ret\":%u,\"hp0_before\":%u,\"hp0_after\":%u,"
                    "\"hp1_before\":%u,\"hp1_after\":%u",
                    s_calc_ptr, s_side_idx, ctx->r[0], s_hp0_before, hp0_after, s_hp1_before, hp1_after
                );
            }
        }
    }
}

/* ============================================================================
 * Hook 6: f_002F1164 — Random::GetValue(rng_state, max)
 *
 * Slice 1.2: Intercepts ONLY the verified 2RN Hit + 1RN Crit roll sites inside
 * ResolveStrikeSimple/Main and drives them from a single authentic 5e 1d20 roll!
 * All other RNG calls (Pavise/Aegis/Miracle/growths/etc.) pass through untouched.
 * ============================================================================ */
void f_002F1164(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002F1164u);
    uint32_t rng_ptr = 0, max_val = 0, caller_lr = 0;
    if (is_entry) {
        rng_ptr   = ctx->r[0];
        max_val   = ctx->r[1];
        caller_lr = ctx->r[14];
    }

    __orig_f_002F1164(ctx);

    if (!is_entry || ctx->exit != EXIT_NONE) return;

    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    uint32_t orig_roll = ctx->r[0];

    /* Slice 1.5b: Replace Dual Guard & Dual Strike % rolls in f_003EFED0 with real 1d20 Support DC checks! */
    if (cfg->enable_5e_pairup && max_val == 100u &&
        (caller_lr == LR_ROUND_DUAL_GUARD || caller_lr == LR_ROUND_DUAL_STRIKE)) {
        bool is_guard = (caller_lr == LR_ROUND_DUAL_GUARD);
        uint32_t dual_ptr = is_guard ? ctx->r[5] : ctx->r[4];
        uint32_t rate_pct = 0;
        if (dual_ptr >= 0x00100000u &&
            safe_read32(ctx, dual_ptr + (is_guard ? 0x0Cu : 0x08u), &rate_pct) &&
            rate_pct > 0u) {
            ensure_5e_rng_seeded(orig_roll ^ dual_ptr);
            int32_t dc = 21 - (int32_t)(rate_pct / 5u);
            if (dc < 2)  dc = 2;
            if (dc > 20) dc = 20;
            uint8_t d20 = (cfg->force_d20 >= 1 && cfg->force_d20 <= 20)
                        ? (uint8_t)cfg->force_d20
                        : fe5e_rng_roll_die(&g_5e_rng, 20);
            bool passed = ((int32_t)d20 >= dc);
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E %s] 1d20(%u) vs DC %d (%u%%) => %s",
                is_guard ? "DUAL GUARD" : "DUAL STRIKE",
                (unsigned)d20, dc, rate_pct,
                passed ? (is_guard ? "GUARDED!" : "PARTNER STRIKES!") : "NO PROC"
            );
            fe5e_trace_json(
                FE5E_CAT_COMBAT, is_guard ? "dual_guard_5e" : "dual_strike_5e",
                "\"die\":%u,\"dc\":%d,\"rate_pct\":%u,\"passed\":%d",
                (unsigned)d20, dc, rate_pct, passed ? 1 : 0
            );
            ctx->r[0] = passed ? 0u : 100u;
            return;
        }
    }

    /* Slice 1.2: Replace 2RN Hit & 1RN Crit calls with live 1d20 + AtkMod vs AC */
    if (g_strike.active && g_strike.has_sides && max_val == 100u) {
        bool is_hit_rn1 = (caller_lr == LR_SIMPLE_HIT_RN1 || caller_lr == LR_MAIN_HIT_RN1);
        bool is_hit_rn2 = (caller_lr == LR_SIMPLE_HIT_RN2 || caller_lr == LR_MAIN_HIT_RN2);
        bool is_crit_rn = (caller_lr == LR_SIMPLE_CRIT_RN || caller_lr == LR_MAIN_CRIT_RN);

        if (is_hit_rn1) {
            /* Fallback roll if GetDamage wasn't hit first; normally already rolled in f_002B49A4 */
            execute_strike_5e_roll(cfg, orig_roll);
            bool enter_hit_branch = g_strike.res.is_hit || g_strike.heavy_deflect;
            ctx->r[0] = enter_hit_branch ? 0u : 100u;
            return;
        }
        if (is_hit_rn2 && g_strike.rolled) {
            bool enter_hit_branch = g_strike.res.is_hit || g_strike.heavy_deflect;
            ctx->r[0] = enter_hit_branch ? 0u : 100u;
            return;
        }
        if (is_crit_rn && g_strike.rolled) {
            bool enter_crit_branch = g_strike.res.is_crit && !g_strike.heavy_deflect;
            ctx->r[0] = enter_crit_branch ? 0u : 100u;
            return;
        }
    }

    bool in_combat = fe5e_combat_scope_depth() > 0;
    bool should_log = (cfg->trace_rng == FE5E_RNG_TRACE_ALL) ||
                      (cfg->trace_rng == FE5E_RNG_TRACE_COMBAT_ONLY && in_combat);
    if (!should_log) return;

    fe5e_log_cat(
        in_combat ? FE5E_LVL_INFO : FE5E_LVL_TRACE,
        FE5E_CAT_RNG,
        "Random::GetValue(bank=0x%08X, max=%u) => %u (caller=0x%08X)",
        rng_ptr, max_val, orig_roll, caller_lr
    );
    fe5e_trace_json(
        FE5E_CAT_RNG, "rng_roll",
        "\"bank\":\"0x%08X\",\"max\":%u,\"result\":%u,\"caller\":\"0x%08X\",\"in_combat\":%d",
        rng_ptr, max_val, orig_roll, caller_lr, in_combat ? 1 : 0
    );
}

/* ============================================================================
 * Hooks 7 & 8: f_003CDCD4 (ExpProc::ApplyLeadWeaponExp) &
 *              f_003CE188 (ExpProc::ApplySupportWeaponExp)
 *
 * Tunes combat weapon proficiency pacing for 5e multi-engagement combat:
 *   - Staves (type 5): keep vanilla WEXP (+2, or +4 with Discipline) at all ranks
 *   - Weapons (0..4) at E-rank (< D threshold 15): keep +2 (no E-rank hell!)
 *   - Weapons (0..4) at D-rank and above (>= 15): halve (+1, or +2 with Discipline)
 * Arms Scrolls, Barracks, and Event Tiles bypass ExpProc and remain vanilla!
 * ============================================================================ */
static void scale_exp_proc_wexp(Context *ctx, uint32_t proc_ptr, uint32_t unit_off, uint32_t wtype_off, uint32_t gain_off, const char *role) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_attack_rolls || proc_ptr < 0x00100000u) return;

    uint32_t gain_u = 0u, unit_ptr = 0u;
    uint8_t  wtype_b = 0xFFu;
    if (!safe_read32(ctx, proc_ptr + gain_off, &gain_u) ||
        !safe_read32(ctx, proc_ptr + unit_off, &unit_ptr) ||
        !safe_read8(ctx, proc_ptr + wtype_off, &wtype_b)) {
        return;
    }

    int32_t gain = (int32_t)gain_u;
    int     wtype = (int)(int8_t)wtype_b;
    if (gain <= 0 || wtype < 0 || wtype >= 6 || unit_ptr < 0x00100000u) return;

    /* Read D-rank threshold from WeaponLevelData (*0x004D0C18 + 3 -> 15 in Awakening) */
    int d_thr = 15;
    uint32_t wld_ptr = 0u;
    uint8_t  wld_d = 0u;
    if (safe_read32(ctx, 0x004D0C18u, &wld_ptr) && wld_ptr >= 0x00100000u &&
        safe_read8(ctx, wld_ptr + 3u, &wld_d) && wld_d > 0u) {
        d_thr = (int)wld_d;
    }

    /* Compute effective total WEXP (matches native Unit::GetWeaponExp f_002D0B60) */
    uint32_t job_ptr = 0u;
    uint8_t  base_wexp = 0u, bonus_wexp = 0u;
    int total_wexp = 0;
    if (safe_read32(ctx, unit_ptr + 0x68u, &job_ptr) && job_ptr >= 0x00100000u &&
        safe_read8(ctx, job_ptr + 0x54u + (uint32_t)wtype, &base_wexp) &&
        safe_read8(ctx, unit_ptr + 0xBEu + (uint32_t)wtype, &bonus_wexp)) {
        total_wexp = (base_wexp == 0u) ? 0 : ((int)base_wexp + (int)bonus_wexp);
    }

    int32_t scaled = fe5e_scale_weapon_exp(wtype, total_wexp, d_thr, gain);
    if (scaled != gain && guest_span_writable(ctx, proc_ptr + gain_off, 4u)) {
        mem_write32(ctx, proc_ptr + gain_off, (uint32_t)scaled);
    }

    /* Fire celebratory gold overworld toast whenever crossing into a '+' Weapon Mastery sub-tier! */
    if (total_wexp > 0 && scaled > 0) {
        int after_wexp = total_wexp + (int)scaled;
        if (after_wexp > (int)FE5E_WEXP_MAX_A_PLUS) after_wexp = (int)FE5E_WEXP_MAX_A_PLUS;
        Fe5eWeaponRankTier before_t = fe5e_wexp_to_rank_tier((uint8_t)total_wexp);
        Fe5eWeaponRankTier after_t  = fe5e_wexp_to_rank_tier((uint8_t)after_wexp);
        if (!fe5e_rank_tier_is_plus(before_t) && fe5e_rank_tier_is_plus(after_t)) {
            static const char *const k_wtype_names[6] = {
                "SWORD", "LANCE", "AXE", "BOW", "TOME", "STAFF"
            };
            const char *wn = (wtype >= 0 && wtype < 6) ? k_wtype_names[wtype] : "WPN";
            const char *tl = fe5e_rank_tier_label(after_t);
            const char *bdesc = (after_t == FE5E_WRANK_D_PLUS) ? "+1 Dmg"
                              : (after_t == FE5E_WRANK_C_PLUS) ? "+2 Dmg"
                              : (after_t == FE5E_WRANK_B_PLUS) ? "+1/+2"
                              : "+1/+3";
            char tmsg[36];
            if (wtype == 5) {
                snprintf(tmsg, sizeof(tmsg), "%s RANK %s!", wn, tl);
            } else {
                snprintf(tmsg, sizeof(tmsg), "%s %s! (%s)", wn, tl, bdesc);
            }
            fe5e_hud_push_action_toast(unit_ptr, tmsg, pack_rgba(0xFF, 0xDF, 0x48, 0xFF), false);
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E WEXP] PLUS RANK UP! %s 0x%08X %s %s -> %s (%s)",
                role, unit_ptr, wn, fe5e_rank_tier_label(before_t), tl, bdesc
            );
        }
    }

    fe5e_log_cat(
        FE5E_LVL_INFO, FE5E_CAT_COMBAT,
        "[5E WEXP] %s 0x%08X type=%d cur=%d (D=%d): +%d -> +%d",
        role, unit_ptr, wtype, total_wexp, d_thr, (int)gain, (int)scaled
    );
}

static void add_weapon_exp_capped_max(Context *ctx, uint32_t unit_ptr, int32_t wtype, int32_t amount) {
    if (unit_ptr < 0x00100000u || wtype < 0 || wtype >= 6 || amount <= 0) return;
    uint32_t jp = 0u;
    uint8_t base_w = 0u, bonus_w = 0u;
    if (safe_read32(ctx, unit_ptr + 0x68u, &jp) && jp >= 0x00100000u &&
        safe_read8(ctx, jp + 0x54u + (uint32_t)wtype, &base_w) &&
        safe_read8(ctx, unit_ptr + 0xBEu + (uint32_t)wtype, &bonus_w)) {
        if (base_w == 0u) return;
        int32_t cur_total = (int32_t)base_w + (int32_t)bonus_w;
        int32_t room = (int32_t)FE5E_WEXP_MAX_A_PLUS - cur_total;
        if (room < 0) room = 0;
        int32_t add = (amount > room) ? room : amount;
        if (add > 0) {
            int32_t next_b = (int32_t)bonus_w + add;
            if (next_b > 255) next_b = 255;
            if (guest_span_writable(ctx, unit_ptr + 0xBEu + (uint32_t)wtype, 1u)) {
                mem_write8(ctx, unit_ptr + 0xBEu + (uint32_t)wtype, (uint8_t)next_b);
            }
        }
    }
}

void f_003CDCD4(Context *ctx) {
    /* 0x002CEED8 (Unit::AddWeaponExp) is a shared entry inside f_003CDCD4 (used by Support WEXP,
     * Arms Scrolls, Barracks & Events): raise its effective WEXP cap from A (166) to A+ (201)! */
    if (ctx->r[15] == 0x002CEED8u) {
        fe5e_sync_wexp_and_support_tables(ctx);
        add_weapon_exp_capped_max(ctx, ctx->r[0], (int32_t)ctx->r[1], (int32_t)ctx->r[2]);
        ctx->r[15] = ctx->r[14];
        return;
    }

    bool is_entry = (ctx->r[15] == 0x003CDCD4u);
    static uint32_t s_lead_unit = 0u;
    static int32_t  s_lead_wtype = -1;
    static int32_t  s_lead_desired = 0;
    if (is_entry) {
        fe5e_sync_wexp_and_support_tables(ctx);
        uint32_t proc_ptr = ctx->r[0];
        scale_exp_proc_wexp(ctx, proc_ptr, 0x30u, 0x4Cu, 0x50u, "Lead");
        /* Snapshot desired post-combat WEXP (capped at 201) so A -> A+ isn't clamped at 166 by internal L_002CEED8! */
        s_lead_unit = 0u; s_lead_wtype = -1; s_lead_desired = 0;
        uint32_t u = 0u, g = 0u;
        uint8_t wt = 0xFFu;
        if (proc_ptr >= 0x00100000u &&
            safe_read32(ctx, proc_ptr + 0x30u, &u) && u >= 0x00100000u &&
            safe_read8(ctx, proc_ptr + 0x4Cu, &wt) && wt < 6u &&
            safe_read32(ctx, proc_ptr + 0x50u, &g) && (int32_t)g > 0) {
            uint8_t cur = read_effective_weapon_wexp(ctx, u, wt);
            if (cur > 0u) {
                int32_t want = (int32_t)cur + (int32_t)g;
                if (want > (int32_t)FE5E_WEXP_MAX_A_PLUS) want = (int32_t)FE5E_WEXP_MAX_A_PLUS;
                if (want > (int32_t)FE5E_WEXP_A) {
                    s_lead_unit    = u;
                    s_lead_wtype   = (int32_t)wt;
                    s_lead_desired = want;
                }
            }
        }
    }

    __orig_f_003CDCD4(ctx);

    if (ctx->exit == EXIT_NONE && s_lead_unit >= 0x00100000u && s_lead_wtype >= 0) {
        uint8_t actual = read_effective_weapon_wexp(ctx, s_lead_unit, (uint8_t)s_lead_wtype);
        if ((int32_t)actual < s_lead_desired) {
            add_weapon_exp_capped_max(ctx, s_lead_unit, s_lead_wtype, s_lead_desired - (int32_t)actual);
        }
        s_lead_unit = 0u;
        s_lead_wtype = -1;
    }
}

void f_003CE188(Context *ctx) {
    if (ctx->r[15] == 0x003CE188u) {
        fe5e_sync_wexp_and_support_tables(ctx);
        scale_exp_proc_wexp(ctx, ctx->r[0], 0x34u, 0x58u, 0x5Cu, "Support");
    }
    __orig_f_003CE188(ctx);
}

/* Hook: f_001F27A8 — StatusScreen::DrawWeaponRankPill(status_proc, x, y, wtype)
 * Post-hook overlays:
 *   - Crisp gold '+' badge beside the rank letter (D+, C+, B+, A+)
 *   - 1px exact 50% midpoint notch on D / C / B WEXP bars showing D+(36), C+(81), B+(136)
 *   - Gold A -> A+ progress bar (166..201) underneath A-rank pills */
void f_001F27A8(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x001F27A8u);
    static uint32_t s_proc = 0u;
    static int32_t  s_x = 0, s_y = 0, s_wtype = -1;
    if (is_entry) {
        fe5e_sync_wexp_and_support_tables(ctx);
        s_proc  = ctx->r[0];
        s_x     = (int32_t)ctx->r[1];
        s_y     = (int32_t)ctx->r[2];
        s_wtype = (int32_t)ctx->r[3];
    }

    __orig_f_001F27A8(ctx);

    if (ctx->exit == EXIT_NONE && s_proc >= 0x00100000u && s_wtype >= 0 && s_wtype < 6) {
        uint32_t proc_done = s_proc;
        int32_t  x_done    = s_x;
        int32_t  y_done    = s_y;
        int32_t  wt_done   = s_wtype;
        s_proc = 0u;
        s_wtype = -1;

        uint32_t uptr = 0u;
        if (safe_read32(ctx, proc_done + 0x08u, &uptr) && uptr >= 0x00100000u) {
            uint8_t eff_wexp = read_effective_weapon_wexp(ctx, uptr, (uint8_t)wt_done);
            if (eff_wexp >= 1u) {
                Fe5eWeaponRankTier tier = fe5e_wexp_to_rank_tier(eff_wexp);
                float fx = (float)x_done;
                float fy = (float)y_done;

                /* 1. 1px exact 50% midpoint notch on D(16..56), C(56..106), B(106..166) bars */
                float notch_frac = -1.0f;
                if (tier == FE5E_WRANK_D || tier == FE5E_WRANK_D_PLUS)      notch_frac = 0.50f; /* 36 in [16..56] */
                else if (tier == FE5E_WRANK_C || tier == FE5E_WRANK_C_PLUS) notch_frac = 0.50f; /* 81 in [56..106] */
                else if (tier == FE5E_WRANK_B || tier == FE5E_WRANK_B_PLUS) notch_frac = 0.50f; /* 136 in [106..166] */
                if (notch_frac > 0.0f) {
                    float nx = fx + 2.0f + 26.9f * notch_frac;
                    draw_native_rect(ctx, nx, fy + 17.0f, 1.0f, 4.0f, pack_rgba(0x40, 0x26, 0x0C, 0xE8));
                }

                /* 2. Gold A -> A+ progress bar (166..201) underneath A-rank pills */
                if (tier == FE5E_WRANK_A || tier == FE5E_WRANK_A_PLUS) {
                    float a_frac = (eff_wexp >= FE5E_WEXP_MAX_A_PLUS)
                                 ? 1.0f
                                 : ((float)(eff_wexp - FE5E_WEXP_A) / (float)(FE5E_WEXP_MAX_A_PLUS - FE5E_WEXP_A));
                    draw_native_rect(ctx, fx + 1.0f, fy + 17.0f, 29.0f, 4.0f, pack_rgba(0x38, 0x24, 0x10, 0xFF));
                    if (a_frac > 0.01f) {
                        uint32_t fill_c = (tier == FE5E_WRANK_A_PLUS)
                                        ? pack_rgba(0xFF, 0xD8, 0x40, 0xFF)
                                        : pack_rgba(0xE8, 0xA8, 0x28, 0xFF);
                        draw_native_rect(ctx, fx + 2.0f, fy + 18.0f, 26.9f * a_frac, 2.0f, fill_c);
                    }
                }

                /* 3. Crisp gold '+' glyph right beside D / C / B / A rank letter */
                if (fe5e_rank_tier_is_plus(tier)) {
                    uint32_t prev_style = call_font_get_style(ctx);
                    call_font_set_style(ctx, 3u); /* UI_S */
                    draw_native_text_shadow(
                        ctx, false, fx + 23.0f, fy + 0.0f, 0u,
                        pack_rgba(0xFF, 0xDA, 0x38, 0xFF), "+"
                    );
                    call_font_set_style(ctx, prev_style);
                }
            }
        }
    }
}

/* Safe non-yielding helper for calling a 3-arg native Support/Proc query function */
static uint32_t sup_call_guest3(Context *ctx, uint32_t addr, void (*fn)(Context *), uint32_t r0, uint32_t r1, uint32_t r2) {
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr13 = ctx->r[13], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->r[0]   = r0;
    ctx->r[1]   = r1;
    ctx->r[2]   = r2;
    ctx->r[14]  = 0u;
    ctx->r[15]  = addr;
    fn(ctx);
    uint32_t ret = ctx->r[0];

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = sr13; ctx->r[14] = sr14; ctx->r[15] = sr15;
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;
    return ret;
}

/*
 * Hook: f_002764DC — Unit::GetMapSupportHearts(unitA, unitB) -> 0..3
 * Partner supports already have exact 2x doubled thresholds in PersonData+0x88.
 * Hardcoded Family supports (Parent-Child / Siblings: C=1, B=6, A=16) cannot be table-patched,
 * so halve their end-of-map heart increments here (3->1, 2->1, 1->alternating 0/1) for matching 2x pacing!
 */
void f_002764DC(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002764DCu);
    static uint32_t s_uA = 0u, s_uB = 0u;
    static uint32_t s_family_half_toggle = 0u;
    if (is_entry) {
        fe5e_sync_wexp_and_support_tables(ctx);
        s_uA = ctx->r[0];
        s_uB = ctx->r[1];
    }

    __orig_f_002764DC(ctx);

    if (ctx->exit == EXIT_NONE && s_uA >= 0x00100000u && s_uB >= 0x00100000u) {
        uint32_t uA = s_uA, uB = s_uB;
        s_uA = 0u; s_uB = 0u;
        int32_t hearts = (int32_t)ctx->r[0];
        if (hearts > 0) {
            bool is_family = (sup_call_guest3(ctx, 0x002D9DACu, f_002D9DAC, uA, uB, 0u) != 0u) ||
                             (sup_call_guest3(ctx, 0x002B5B50u, f_002B5B50, uA, uB, 0u) != 0u);
            if (is_family) {
                int32_t nerfed = hearts / 2;
                if (hearts == 1) {
                    s_family_half_toggle ^= 1u;
                    nerfed = (int32_t)s_family_half_toggle;
                }
                ctx->r[0] = (uint32_t)nerfed;
            }
        }
    }
}

/*
 * Hook: f_0020B678 — sortieRelianceMenu::RelianceMenuItem::Draw(item)
 * Renders a crisp visual Support EXP progress bar right beneath the C / B / A / S badges
 * on every recruited row in the Support Menu so players can see exact progress to the next rank:
 *   - Rose-Pink fill (#FF68B0): building toward next Support conversation
 *   - Bright Gold full bar (#FFE048): next Support conversation is READY!
 *   - Sky-Cyan full bar (#50D8FF): Support MAXED (A or S reached)
 */
void f_0020B678(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x0020B678u);
    static uint32_t s_item = 0u;
    if (is_entry) {
        fe5e_sync_wexp_and_support_tables(ctx);
        s_item = ctx->r[0];
    }

    __orig_f_0020B678(ctx);

    if (ctx->exit != EXIT_NONE || s_item < 0x00100000u) return;
    uint32_t item = s_item;
    s_item = 0u;

    /* item+0x44 == partner Unit* (0 means unrecruited '???' row — skip progress bar) */
    uint32_t partner_unit = 0u, partner_person = 0u;
    int32_t  rx = 0, ry = 0, row_h = 0;
    if (!safe_read32(ctx, item + 0x44u, &partner_unit) || partner_unit < 0x00100000u) return;
    if (!safe_read32(ctx, item + 0x40u, &partner_person) || partner_person < 0x00100000u) return;
    uint32_t rx_u = 0u, ry_u = 0u, rh_u = 0u;
    if (!safe_read32(ctx, item + 0x10u, &rx_u) ||
        !safe_read32(ctx, item + 0x14u, &ry_u) ||
        !safe_read32(ctx, item + 0x24u, &rh_u)) return;
    rx = (int32_t)rx_u;
    ry = (int32_t)ry_u;
    row_h = (int32_t)rh_u;
    if (row_h < 14 || row_h > 48) row_h = 24;

    /* Locate active ProcRelianceMenu* via Proc::Find(0x0050BFC4) -> selected Unit* at +0x30 */
    uint32_t proc = sup_call_guest3(ctx, 0x002F4480u, f_002F4480, 0x0050BFC4u, 0u, 0u);
    if (proc < 0x00100000u) return;
    uint32_t sel_unit = 0u, sel_person = 0u;
    if (!safe_read32(ctx, proc + 0x30u, &sel_unit) || sel_unit < 0x00100000u) return;
    if (!safe_read32(ctx, sel_unit + 0x64u, &sel_person) || sel_person < 0x00100000u) return;

    uint8_t cur_pts = 0u;
    uint8_t thr[4]  = { 99u, 99u, 99u, 99u };
    bool    have_sup = false;

    /* Check Parent-Child, Sibling, or standard Partner support entry */
    uint32_t child_u = sup_call_guest3(ctx, 0x002D9DACu, f_002D9DAC, sel_unit, partner_unit, 0u);
    if (child_u >= 0x00100000u) {
        uint32_t other_u = (child_u == sel_unit) ? partner_unit : sel_unit;
        uint32_t other_p = 0u, rel = 0u;
        if (safe_read32(ctx, other_u + 0x64u, &other_p) &&
            safe_read32(ctx, child_u + 0x78u, &rel) && rel >= 0x00100000u) {
            uint32_t p0 = 0u, p7 = 0u;
            safe_read32(ctx, rel + 0x00u, &p0);
            safe_read32(ctx, rel + 0x1Cu, &p7);
            uint32_t entry_ptr = (p0 == other_p) ? rel : ((p7 == other_p) ? (rel + 0x1Cu) : 0u);
            if (entry_ptr >= 0x00100000u && safe_read8(ctx, entry_ptr + 0x18u, &cur_pts)) {
                thr[0] = 1u; thr[1] = 6u; thr[2] = 16u; thr[3] = 99u;
                have_sup = true;
            }
        }
    } else if (sup_call_guest3(ctx, 0x002B5B50u, f_002B5B50, sel_unit, partner_unit, 0u) != 0u) {
        uint32_t relA = 0u, relB = 0u;
        uint8_t  ptsA = 0u, ptsB = 0u;
        if (safe_read32(ctx, sel_unit + 0x78u, &relA) && relA >= 0x00100000u &&
            safe_read32(ctx, partner_unit + 0x78u, &relB) && relB >= 0x00100000u &&
            safe_read8(ctx, relA + 0x38u, &ptsA) && safe_read8(ctx, relB + 0x38u, &ptsB)) {
            cur_pts = (ptsA < ptsB) ? ptsA : ptsB;
            thr[0] = 1u; thr[1] = 6u; thr[2] = 16u; thr[3] = 99u;
            have_sup = true;
        }
    } else {
        uint32_t orig_sp = ctx->r[13];
        uint32_t slot_scratch = (orig_sp - 0x40u) & ~7u;
        if (guest_span_writable(ctx, slot_scratch, 8u)) {
            mem_write32(ctx, slot_scratch, 0u);
            uint32_t sup_ent = sup_call_guest3(ctx, 0x002AFF34u, f_002AFF34, sel_person, partner_person, slot_scratch);
            uint32_t slot_idx = 0u;
            if (sup_ent >= 0x00100000u && safe_read32(ctx, slot_scratch, &slot_idx) && slot_idx < 52u) {
                if (safe_read8(ctx, sel_unit + 0xC4u + slot_idx, &cur_pts) &&
                    safe_read8(ctx, sup_ent + 4u, &thr[0]) &&
                    safe_read8(ctx, sup_ent + 5u, &thr[1]) &&
                    safe_read8(ctx, sup_ent + 6u, &thr[2]) &&
                    safe_read8(ctx, sup_ent + 7u, &thr[3])) {
                    have_sup = true;
                }
            }
        }
    }

    if (!have_sup) return;

    int cur_rank = 0, max_rank = 0, num = 0, den = 1;
    bool ready = false;
    if (!fe5e_support_bar_progress(cur_pts, thr, &cur_rank, &max_rank, &num, &den, &ready) || max_rank <= 0) {
        return;
    }

    /* Draw sleek native-style progress bar cleanly beneath the C / B / A / S badges:
     * Rank icons live at (rx + 120 + i*24), spanning width (max_rank * 24 - 10). */
    float bar_x = (float)rx + 120.0f;
    float bar_y = (float)ry + (float)row_h - 4.0f;
    float bar_w = (float)(max_rank * 24 - 10);
    if (bar_w < 24.0f) bar_w = 24.0f;

    /* Outer dark espresso frame + inner trough */
    draw_native_rect(ctx, bar_x,        bar_y,        bar_w,        4.0f, pack_rgba(0x26, 0x16, 0x0A, 0xF0));
    draw_native_rect(ctx, bar_x + 1.0f, bar_y + 1.0f, bar_w - 2.0f, 2.0f, pack_rgba(0x44, 0x2C, 0x18, 0xE0));

    float inner_w = bar_w - 2.0f;
    if (cur_rank >= max_rank) {
        /* MAX rank reached: full sky-cyan bar */
        draw_native_rect(ctx, bar_x + 1.0f, bar_y + 1.0f, inner_w, 2.0f, pack_rgba(0x50, 0xD8, 0xFF, 0xFF));
    } else if (ready) {
        /* Next Support conversation READY: full glowing gold bar */
        draw_native_rect(ctx, bar_x + 1.0f, bar_y + 1.0f, inner_w, 2.0f, pack_rgba(0xFF, 0xE0, 0x48, 0xFF));
    } else if (num > 0 && den > 0) {
        /* Partial progress toward next rank: rose-pink fill */
        float frac = (float)num / (float)den;
        if (frac > 1.0f) frac = 1.0f;
        float fill_w = inner_w * frac;
        if (fill_w < 2.0f) fill_w = 2.0f;
        draw_native_rect(ctx, bar_x + 1.0f, bar_y + 1.0f, fill_w, 2.0f, pack_rgba(0xFF, 0x68, 0xB0, 0xFF));
    }
}

/* ============================================================================
 * Hooks 9 & 10: Pair-Up 50% Shared EXP (f_003CE670) &
 *               Chapter-Clear Camp Catch-Up EXP (f_00153EA8)
 * ============================================================================ */
static uint32_t exp_call_guest(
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

static int get_unit_internal_level(Context *ctx, uint32_t unit_ptr) {
    uint8_t disp_lv = 1u, cum_lv = 0u;
    uint32_t job_ptr = 0u, job_flags = 0u;
    if (!safe_read8(ctx, unit_ptr + 0x8Du, &disp_lv)) return 1;
    safe_read8(ctx, unit_ptr + 0xFCu, &cum_lv);
    if (safe_read32(ctx, unit_ptr + 0x68u, &job_ptr) && job_ptr >= 0x00100000u) {
        safe_read32(ctx, job_ptr, &job_flags);
    }
    bool is_promoted = ((job_flags & 0x08u) != 0u); /* Verified ID_上級職 bit 3 in GameData JobData+0x00 */
    return (int)disp_lv + (is_promoted ? 20 : 0) + (int)cum_lv;
}

static uint8_t get_unit_faction_exp(Context *ctx, uint32_t unit_ptr) {
    uint32_t force_ptr = 0u;
    uint8_t fac = 0xFFu;
    if (safe_read32(ctx, unit_ptr + 0x6Cu, &force_ptr) && force_ptr >= 0x00100000u) {
        safe_read8(ctx, force_ptr + 0x08u, &fac);
    }
    return fac;
}

/* Hook 9: f_003CE670 — ExpProc::Init
 * Grants Paired-Up backline partners 50% of the Lead's earned EXP (scaled down
 * if the partner's internal level exceeds the Lead's, and taking max() with
 * any native Dual Strike EXP so there is no double-dipping). Because this runs
 * right before ExpProc::Init clones the partner & clamps via f_00277A54,
 * Awakening natively animates BOTH EXP bars and Partner Level-Ups! */
/* Forward declaration for batch Camp Catch-Up multi-level application inside ExpProc::Init */
static void apply_camp_batch_extra_levels_if_pending(Context *ctx, uint32_t proc);

static bool     g_ce670_active   = false;
static uint32_t g_ce670_proc     = 0u;
static uint32_t g_ce670_saved_lr = 0u;

void f_003CE670(Context *ctx) {
    if (ctx->r[15] == 0x003CE670u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t proc = ctx->r[0];
        g_ce670_active   = (proc >= 0x00100000u);
        g_ce670_proc     = proc;
        g_ce670_saved_lr = ctx->r[14];
        if (cfg && cfg->enable_pairup_exp_share && proc >= 0x00100000u) {
            uint32_t lead = 0u, partner = 0u, promo_job = 0u, lead_exp_u = 0u, part_exp_u = 0u;
            if (safe_read32(ctx, proc + 0x30u, &lead) &&
                safe_read32(ctx, proc + 0x34u, &partner) &&
                safe_read32(ctx, proc + 0x60u, &promo_job) &&
                safe_read32(ctx, proc + 0x44u, &lead_exp_u) &&
                safe_read32(ctx, proc + 0x54u, &part_exp_u) &&
                lead >= 0x00100000u && promo_job == 0u && (int32_t)lead_exp_u > 0) {

                uint32_t lead_flags = 0u, paired_ptr = 0u;
                safe_read32(ctx, lead + 0x94u, &lead_flags);
                safe_read32(ctx, lead + 0x70u, &paired_ptr);

                /* Strictly require an actual Pair-Up partner (not an adjacent standing ally!) */
                if ((lead_flags & 0x02u) != 0u && paired_ptr >= 0x00100000u &&
                    (partner == 0u || partner == paired_ptr)) {
                    uint32_t part_flags = 0u;
                    uint8_t  part_hp = 0u;
                    safe_read32(ctx, paired_ptr + 0x94u, &part_flags);
                    safe_read8(ctx, paired_ptr + 0x8Fu, &part_hp);

                    if (get_unit_faction_exp(ctx, lead) == 0u &&
                        get_unit_faction_exp(ctx, paired_ptr) == 0u &&
                        part_hp > 0u &&
                        (part_flags & 0x04u) != 0u &&
                        (part_flags & 0xC0u) == 0u) {

                        int lead_ilv = get_unit_internal_level(ctx, lead);
                        int part_ilv = get_unit_internal_level(ctx, paired_ptr);
                        int32_t shared = fe5e_calc_pairup_shared_exp((int)(int32_t)lead_exp_u, lead_ilv, part_ilv);
                        int32_t cur_part_exp = (int32_t)part_exp_u;
                        if (shared > cur_part_exp &&
                            guest_span_writable(ctx, proc + 0x34u, 4u) &&
                            guest_span_writable(ctx, proc + 0x54u, 4u)) {
                            if (partner == 0u) {
                                mem_write32(ctx, proc + 0x34u, paired_ptr);
                            }
                            mem_write32(ctx, proc + 0x54u, (uint32_t)shared);
                            fe5e_log_cat(
                                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                                "[5E EXP] Pair-Up share: Lead 0x%08X (iLv %d, +%d) -> Partner 0x%08X (iLv %d): +%d -> +%d EXP",
                                lead, lead_ilv, (int)(int32_t)lead_exp_u,
                                paired_ptr, part_ilv, (int)cur_part_exp, (int)shared
                            );
                            fe5e_trace_json(
                                FE5E_CAT_COMBAT, "pairup_exp_share",
                                "\"lead\":\"0x%08X\",\"lead_ilv\":%d,\"lead_exp\":%d,"
                                "\"partner\":\"0x%08X\",\"partner_ilv\":%d,\"orig_exp\":%d,\"shared_exp\":%d",
                                lead, lead_ilv, (int)(int32_t)lead_exp_u,
                                paired_ptr, part_ilv, (int)cur_part_exp, (int)shared
                            );
                        }
                    }
                }
            }
        }
    }
    __orig_f_003CE670(ctx);

    if (ctx->exit == EXIT_NONE && g_ce670_active && ctx->r[15] == g_ce670_saved_lr) {
        g_ce670_active = false;
        apply_camp_batch_extra_levels_if_pending(ctx, g_ce670_proc);
    }
}

/* ============================================================================
 * Manual Camp Catch-Up Training ([Y] in Battle Prep / World Map Inventory,
 * Pick Units, or Units List -> Chained Native ExpProc Level-Up Screens!)
 * ============================================================================ */
#define FE_VT_UNIT_SELECT_ITEM    0x004A1AFCu /* sortieUnitSelect::UnitSelectMenuItem (Pick Units: item+0x38=Unit*) */
#define FE_VT_PROPERTY_ITEM       0x004A1F00u /* sortiePropertyMenu::PropertyMenuItem (Inventory: (*0x004D63E0)+0x2C=Unit*) */
#define FE_VT_STOCK_UNIT_ITEM     0x004A21E4u /* sortiePropertyMenu::StockMenuItemUnitItem (Give/Take: item+0x3C=Unit*) */
#define FE_VT_UNIT_LIST_ITEM      0x0049D1ECu /* unitListMenu::UnitListSortieMenuItem (Units List: item+0x40=Unit*) */
#define FE_PROP_MENU_GLOBAL_ADDR  0x004D63E0u /* ProcPropertyMenu* (+0x2A==1 in-battle convoy, +0x2C=Unit*, +0xE1=submode) */
#define FE_EXP_PROC_GLOBAL_ADDR   0x004BDFE4u /* ExpProc* stored by f_002EAFA4 */
#define FE_MAP_INFO_GLOBAL_ADDR   0x004D1120u /* MapInfo* (NULL on World Map) */
#define FE_MAP_SEQ_ST_GLOBAL_ADDR 0x004D5E2Cu /* MapSeq state ptr (+0x3C == 3 during Battle Prep) */

typedef struct Fe5eCampTrainState {
    bool     active;
    bool     is_prop_menu;
    uint32_t unit_ptr;
    uint32_t menu_proc;
    int      target_ilv;
    int      extra_levels; /* (N - 1) intermediate levels applied inside ExpProc::Init before final level-up */
    int      steps_done;
} Fe5eCampTrainState;

static Fe5eCampTrainState g_camp_train;
static uint32_t           g_current_ticking_menu = 0u;

/*
 * Apply (N - 1) intermediate level-ups directly onto the live Unit* right AFTER ExpProc::Init
 * snapshots the "before" unit clone (proc+0x38). Rolls Awakening's exact per-stat growth rates
 * (f_0027D230: Character + Class + Avatar + Child + Aptitude), respects exact stat caps
 * (f_002EDEF4 / f_002C48F8), and grants EVERY class skill unlocked at intermediate levels
 * (f_002D0F14 -> f_002D0DE8 active slot + f_002D0DD0 permanent Skill Pool) so zero skills are
 * ever skipped! ExpProc then performs the final level-up and shows ONE combined Level-Up screen!
 */
static void apply_camp_batch_extra_levels_if_pending(Context *ctx, uint32_t proc) {
    if (!ctx || !g_camp_train.active || g_camp_train.extra_levels <= 0 || proc < 0x00100000u) return;
    uint32_t lead = 0u;
    if (!safe_read32(ctx, proc + 0x30u, &lead) || lead != g_camp_train.unit_ptr) return;

    int extra = g_camp_train.extra_levels;
    g_camp_train.extra_levels = 0;

    uint32_t job_ptr = 0u;
    uint8_t disp_lv = 1u;
    safe_read32(ctx, lead + 0x68u, &job_ptr);
    safe_read8(ctx, lead + 0x8Du, &disp_lv);
    if (job_ptr < 0x00100000u || !guest_span_writable(ctx, lead + 0x84u, 0x10u)) return;

    int max_lv = (int)(int32_t)exp_call_guest(ctx, 0x002D0AD8u, f_002D0AD8, job_ptr, 0u, 0u);
    if (max_lv < 10 || max_lv > 99) max_lv = 20;

    int gains[8] = {0};
    int skills_learned = 0;
    uint8_t start_lv = disp_lv;

    for (int step = 0; step < extra && (int)disp_lv + 1 < max_lv; ++step) {
        disp_lv++;
        mem_write8(ctx, lead + 0x8Du, disp_lv);

        for (uint32_t si = 0u; si < 8u; ++si) {
            int growth = (int)(int32_t)exp_call_guest(ctx, 0x0027D230u, f_0027D230, lead, si, 0u);
            if (growth <= 0) continue;
            int cur_stat = (int)(int32_t)exp_call_guest(ctx, 0x002EDEF4u, __orig_f_002EDEF4, lead, si, 0u);
            int cap      = (int)(int32_t)exp_call_guest(ctx, 0x002C48F8u, f_002C48F8, lead, si, 0u);
            uint8_t raw_u = 0u;
            safe_read8(ctx, lead + 0x84u + si, &raw_u);
            int8_t raw = (int8_t)raw_u;
            int inc = 0;

            while (growth >= 100 && cur_stat < cap && raw < 127) {
                raw++; cur_stat++; inc++;
                growth -= 100;
            }
            if (growth > 0 && cur_stat < cap && raw < 127) {
                ensure_5e_rng_seeded(lead ^ ((uint32_t)disp_lv * 2654435761u) ^ (si * 97u));
                uint32_t roll = (uint32_t)(fe5e_rng_roll_die(&g_5e_rng, 100u) - 1u);
                if ((int)roll < growth) {
                    raw++; cur_stat++; inc++;
                }
            }
            if (inc > 0) {
                mem_write8(ctx, lead + 0x84u + si, (uint8_t)raw);
                gains[si] += inc;
            }
        }

        /* Never skip class skills unlocked at intermediate levels (e.g. Lv 1, Lv 5, Lv 10, Lv 15)! */
        uint32_t skill_id = exp_call_guest(ctx, 0x002D0F14u, f_002D0F14, job_ptr, (uint32_t)disp_lv, 0u);
        if (skill_id != 0u && skill_id < 256u) {
            uint32_t has = exp_call_guest(ctx, 0x002EBA08u, f_002EBA08, lead, skill_id, 0u);
            if (has == 0u) {
                exp_call_guest(ctx, 0x002D0DE8u, f_002D0DE8, lead, skill_id, 0u);        /* Active slot if free */
                exp_call_guest(ctx, 0x002D0DD0u, f_002D0DD0, lead + 0x1Fu, skill_id, 0u); /* Permanent Skill Pool */
                skills_learned++;
            }
        }
    }

    fe5e_log_cat(
        FE5E_LVL_INFO, FE5E_CAT_COMBAT,
        "[5E CAMP] Batch pre-leveled 0x%08X Lv %u -> %u (+%d levels before final ExpProc): "
        "HP+%d Str+%d Mag+%d Skl+%d Spd+%d Lck+%d Def+%d Res+%d, skills+%d",
        lead, (unsigned)start_lv, (unsigned)disp_lv, (int)(disp_lv - start_lv),
        gains[0], gains[1], gains[2], gains[3], gains[4], gains[5], gains[6], gains[7], skills_learned
    );
}

static bool is_outside_active_battle(Context *ctx) {
    uint32_t mi = 0u;
    safe_read32(ctx, FE_MAP_INFO_GLOBAL_ADDR, &mi);
    if (mi < 0x00100000u) return true; /* World Map (no active map) */
    uint32_t seq_st = 0u;
    uint8_t mode = 0u;
    if (safe_read32(ctx, FE_MAP_SEQ_ST_GLOBAL_ADDR, &seq_st) && seq_st >= 0x00100000u &&
        safe_read8(ctx, seq_st + 0x3Cu, &mode) && mode == 3u) {
        return true; /* Battle Preparations */
    }
    return false;
}

static int compute_live_camp_floor(Context *ctx) {
    uint32_t seen[64];
    int ilvs[64];
    int n = 0;

    static const uint32_t forces[2] = { 0u, 3u }; /* Force 0 (Deployed/Selected) + Force 3 (Bench/Camp Roster) */
    for (int f = 0; f < 2; ++f) {
        uint32_t head_slot = exp_call_guest(ctx, 0x002F731Cu, f_002F731C, forces[f], 0u, 0u);
        uint32_t u = 0u;
        if (head_slot < 0x00100000u || !safe_read32(ctx, head_slot, &u)) continue;
        int guard = 0;
        while (u >= 0x00100000u && guard++ < 64 && n < 64) {
            bool dup = false;
            for (int i = 0; i < n; ++i) {
                if (seen[i] == u) { dup = true; break; }
            }
            if (!dup) {
                uint32_t fl = 0u;
                safe_read32(ctx, u + 0x94u, &fl);
                if ((fl & 0xC0u) == 0u) {
                    seen[n] = u;
                    ilvs[n] = get_unit_internal_level(ctx, u);
                    n++;
                }
            }
            uint32_t next_u = 0u;
            if (!safe_read32(ctx, u + 0x0Cu, &next_u)) break;
            u = next_u;
        }
    }
    return (int)fe5e_calc_camp_train_floor(ilvs, n);
}

static bool is_unit_camp_trainable(Context *ctx, uint32_t unit_ptr, int *out_disp_target, int *out_floor_ilv) {
    if (unit_ptr < 0x00100000u) return false;
    uint8_t fac = get_unit_faction_exp(ctx, unit_ptr);
    if (fac != 0u && fac != 3u) return false; /* Only living Player units (Force 0 or Force 3) */

    uint32_t fl = 0u, job_ptr = 0u;
    uint8_t disp_lv = 1u;
    safe_read32(ctx, unit_ptr + 0x94u, &fl);
    safe_read32(ctx, unit_ptr + 0x68u, &job_ptr);
    safe_read8(ctx, unit_ptr + 0x8Du, &disp_lv);
    if ((fl & 0xC0u) != 0u || job_ptr < 0x00100000u) return false;

    int max_lv = (int)(int32_t)exp_call_guest(ctx, 0x002D0AD8u, f_002D0AD8, job_ptr, 0u, 0u);
    if (max_lv < 10 || max_lv > 99) max_lv = 20;
    if ((int)disp_lv >= max_lv) return false; /* Already at class max level; never auto-promotes */

    int floor_ilv = compute_live_camp_floor(ctx);
    int cur_ilv = get_unit_internal_level(ctx, unit_ptr);
    if (floor_ilv < 2 || cur_ilv >= floor_ilv) return false;

    if (out_floor_ilv) *out_floor_ilv = floor_ilv;
    if (out_disp_target) {
        int dt = (int)disp_lv + (floor_ilv - cur_ilv);
        if (dt > max_lv) dt = max_lv;
        *out_disp_target = dt;
    }
    return true;
}

static bool spawn_next_camp_exp_proc(Context *ctx) {
    uint32_t u = g_camp_train.unit_ptr;
    uint32_t parent = g_camp_train.menu_proc;
    if (u < 0x00100000u || parent < 0x00100000u || g_camp_train.steps_done >= 20) return false;

    uint32_t job_ptr = 0u;
    uint8_t disp_lv = 1u, cur_exp = 0u;
    safe_read32(ctx, u + 0x68u, &job_ptr);
    safe_read8(ctx, u + 0x8Du, &disp_lv);
    safe_read8(ctx, u + 0x8Eu, &cur_exp);
    if (job_ptr < 0x00100000u) return false;

    int max_lv = (int)(int32_t)exp_call_guest(ctx, 0x002D0AD8u, f_002D0AD8, job_ptr, 0u, 0u);
    if (max_lv < 10 || max_lv > 99) max_lv = 20;
    int cur_ilv = get_unit_internal_level(ctx, u);
    if ((int)disp_lv >= max_lv || cur_ilv >= g_camp_train.target_ilv) return false;

    int total_levels = g_camp_train.target_ilv - cur_ilv;
    int cap_levels   = max_lv - (int)disp_lv;
    if (total_levels > cap_levels) total_levels = cap_levels;
    if (total_levels < 1) return false;

    /* Apply (total_levels - 1) intermediate levels inside ExpProc::Init right after snapshot
     * cloning so ONE single native ExpProc screen grants all levels & skills at once! */
    g_camp_train.extra_levels = total_levels - 1;

    int gain = 100 - (int)cur_exp;
    if (gain < 1) gain = 1;
    if (gain > 100) gain = 100;

    uint32_t exp_proc = exp_call_guest(ctx, 0x002EAFA4u, f_002EAFA4, parent, 0u, 0u);
    if (exp_proc < 0x00100000u) {
        safe_read32(ctx, FE_EXP_PROC_GLOBAL_ADDR, &exp_proc);
    }
    if (exp_proc < 0x00100000u || !guest_span_writable(ctx, exp_proc + 0x30u, 0x20u)) {
        g_camp_train.extra_levels = 0;
        return false;
    }

    mem_write32(ctx, exp_proc + 0x30u, u);
    mem_write32(ctx, exp_proc + 0x44u, (uint32_t)gain);
    g_camp_train.steps_done++;

    fe5e_log_cat(
        FE5E_LVL_INFO, FE5E_CAT_COMBAT,
        "[5E CAMP] Training 0x%08X Lv %u (iLv %d -> target iLv %d, +%d levels in 1 batch): spawning native ExpProc",
        u, (unsigned)disp_lv, cur_ilv, g_camp_train.target_ilv, total_levels
    );
    fe5e_trace_json(
        FE5E_CAT_COMBAT, "camp_train_step",
        "\"unit\":\"0x%08X\",\"disp_lv\":%u,\"ilv\":%d,\"target_ilv\":%d,\"exp_gain\":%d,\"step\":%d",
        u, (unsigned)disp_lv, cur_ilv, g_camp_train.target_ilv, gain, g_camp_train.steps_done
    );
    return true;
}

extern void fe5e_initiative_on_map_start(void);

/* Helper: check whether tile (tx, tz) is inside playable map bounds, unoccupied, and passable for partner. */
static bool downed_is_tile_free_for_partner(Context *ctx, uint32_t mi, uint32_t partner, int tx, int tz) {
    uint8_t min_x = 0u, min_z = 0u, max_x = 32u, max_z = 32u;
    safe_read8(ctx, mi + 0x4Eu, &min_x);
    safe_read8(ctx, mi + 0x4Fu, &min_z);
    safe_read8(ctx, mi + 0x50u, &max_x);
    safe_read8(ctx, mi + 0x51u, &max_z);
    if (tx < (int)min_x || tx >= (int)max_x || tz < (int)min_z || tz >= (int)max_z) return false;
    uint32_t idx = (uint32_t)tx | ((uint32_t)tz << 5);
    uint8_t occ0 = 1u, occ1 = 1u;
    safe_read8(ctx, mi + 0x52u + idx, &occ0);
    safe_read8(ctx, mi + 0x452u + idx, &occ1);
    if (occ0 != 0u || occ1 != 0u) return false;

    /* Check terrain passability via TerrainData::GetMoveCost (f_002ECB44) */
    uint32_t jp = 0u;
    uint8_t mtype = 0u, tid = 0u;
    uint32_t ttbl_ptr = 0u, ttbl = 0u;
    if (safe_read32(ctx, partner + 0x68u, &jp) && jp >= 0x00100000u &&
        safe_read8(ctx, jp + 0x50u, &mtype) &&
        safe_read8(ctx, mi + 0x854u + idx, &tid) &&
        safe_read32(ctx, 0x002ECB40u, &ttbl_ptr) && ttbl_ptr >= 0x00100000u &&
        safe_read32(ctx, ttbl_ptr, &ttbl) && ttbl >= 0x00100000u) {
        uint32_t terr = 0u;
        if (safe_read32(ctx, ttbl + (uint32_t)tid * 0x1Cu + 8u, &terr) && terr >= 0x00100000u) {
            int32_t cost = (int32_t)exp_call_guest(ctx, 0x002ECB44u, f_002ECB44, terr, (uint32_t)mtype, 0u);
            if (cost < 0) return false;
        }
    }
    return true;
}

/* Auto-Separate a Pair-Up partner when their Lead drops into BG3 Downed state! */
static void downed_auto_separate_partner(Context *ctx, uint32_t lead) {
    uint32_t partner = 0u, lflags = 0u;
    if (!safe_read32(ctx, lead + 0x70u, &partner) || partner < 0x00100000u) return;
    if (!safe_read32(ctx, lead + 0x94u, &lflags) || (lflags & 0x02u) == 0u) return;

    uint32_t mi = 0u;
    if (!safe_read32(ctx, FE_MAP_INFO_GLOBAL_ADDR, &mi) || mi < 0x00100000u) return;

    uint8_t ltx_b = 0u, ltz_b = 0u;
    safe_read8(ctx, lead + 0x90u, &ltx_b);
    safe_read8(ctx, lead + 0x91u, &ltz_b);
    int ltx = (int)(int8_t)ltx_b;
    int ltz = (int)(int8_t)ltz_b;

    /* Native Unit::Unpair(lead): clears partner pointers & Pair-Up/stowed flags cleanly */
    exp_call_guest(ctx, 0x002EB77Cu, f_002EB77C, lead, 0u, 0u);

    /* Find nearest guaranteed-unique unoccupied passable tile around lead
     * (checks MapInfo+0x52, MapInfo+0x452, ALL live UnitPool units including mid-attack enemies,
     * AND continuous body-disc separation!) */
    int8_t safe_tx = (int8_t)ltx, safe_tz = (int8_t)ltz;
    float  safe_wx = (float)ltx + 0.5f, safe_wz = (float)ltz + 0.5f;
    bool found = fe5e_free_move_find_safe_drop_spot(
        ctx, lead, partner, &safe_tx, &safe_tz, &safe_wx, &safe_wz
    );
    int best_x = (int)safe_tx;
    int best_z = (int)safe_tz;
    if (!found) {
        for (int rad = 1; rad <= 6 && !found; ++rad) {
            for (int dz = -rad; dz <= rad && !found; ++dz) {
                for (int dx = -rad; dx <= rad && !found; ++dx) {
                    int adx = (dx < 0) ? -dx : dx;
                    int adz = (dz < 0) ? -dz : dz;
                    if (adx + adz != rad) continue;
                    if (downed_is_tile_free_for_partner(ctx, mi, partner, ltx + dx, ltz + dz)) {
                        best_x = ltx + dx;
                        best_z = ltz + dz;
                        safe_wx = (float)best_x + 0.5f;
                        safe_wz = (float)best_z + 0.5f;
                        found = true;
                    }
                }
            }
        }
    }

    if (guest_span_writable(ctx, partner + 0x90u, 8u)) {
        mem_write8(ctx, partner + 0x90u, (uint8_t)(int8_t)best_x);
        mem_write8(ctx, partner + 0x91u, (uint8_t)(int8_t)best_z);
        uint32_t pfl = 0u;
        safe_read32(ctx, partner + 0x94u, &pfl);
        mem_write32(ctx, partner + 0x94u, pfl & ~0x04u); /* Unhide partner */
    }
    /* Place partner on Awakening's MapInfo occupancy grids */
    if (best_x >= 0 && best_x < 32 && best_z >= 0 && best_z < 32) {
        uint8_t pslot = 0u;
        safe_read8(ctx, partner + 0x8Cu, &pslot);
        uint32_t pidx = (uint32_t)best_x | ((uint32_t)best_z << 5);
        if (guest_span_writable(ctx, mi + 0x52u + pidx, 1u))  mem_write8(ctx, mi + 0x52u + pidx, pslot);
        if (guest_span_writable(ctx, mi + 0x452u + pidx, 1u)) mem_write8(ctx, mi + 0x452u + pidx, pslot);
    }

    /* Sync both continuous world positions & MapActors */
    fe5e_free_move_set_visual_world_pos(ctx, partner, safe_wx, safe_wz);
    float lwx = (float)ltx + 0.5f, lwz = (float)ltz + 0.5f;
    fe5e_free_move_get_unit_world_pos(ctx, lead, &lwx, &lwz);
    fe5e_free_move_set_visual_world_pos(ctx, lead, lwx, lwz);

    uint32_t pactor = 0u, lactor = 0u;
    if (safe_read32(ctx, partner + 0x7Cu, &pactor) && pactor >= 0x00100000u) {
        if (guest_span_writable(ctx, pactor + 0x2Eu, 1u)) mem_write8(ctx, pactor + 0x2Eu, 0xFFu);
        exp_call_guest(ctx, 0x002F729Cu, f_002F729C, pactor, 0u, 0u);
    }
    if (safe_read32(ctx, lead + 0x7Cu, &lactor) && lactor >= 0x00100000u) {
        exp_call_guest(ctx, 0x002F729Cu, f_002F729C, lactor, 0u, 0u);
    }

    fe5e_hud_push_action_toast(partner, "SEPARATED!", pack_rgba(0x78, 0xE8, 0xFF, 0xFF), false);
    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
        "[5E DOWN] Auto-Separated partner 0x%08X from Downed lead 0x%08X -> (%d,%d)",
        partner, lead, best_x, best_z);
}

/* Check Total Party Kill (every living Blue Player unit is Downed) -> trigger native Game Over! */
void fe5e_downed_trigger_tpk_check(Context *ctx) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_death_saves || fe5e_downed_count() == 0u) return;

    uint32_t pool = 0u;
    if (!safe_read32(ctx, FE_COMBAT_UNIT_POOL_PTR_ADDR, &pool) || pool < 0x00100000u) return;
    uint32_t u = 0u;
    if (!safe_read32(ctx, pool + 0x00u, &u)) return;

    uint32_t living[64];
    uint32_t n = 0u;
    int guard = 0;
    while (u >= 0x00100000u && guard++ < 128 && n < 64u) {
        uint32_t fl = 0u;
        uint8_t hp = 0u;
        safe_read32(ctx, u + 0x94u, &fl);
        safe_read8(ctx, u + 0x8Fu, &hp);
        if (hp > 0u && (fl & (0xC0u | 0x20u | 0x08u)) == 0u) {
            living[n++] = u;
        }
        uint32_t next_u = 0u;
        if (!safe_read32(ctx, u + 0x0Cu, &next_u)) break;
        u = next_u;
    }

    if (fe5e_downed_check_tpk(living, n)) {
        fe5e_hud_push_action_toast(
            living[0], "PARTY DOWNED! GAME OVER", pack_rgba(0xFF, 0x28, 0x28, 0xFF), false
        );
        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
            "[5E DOWN] TPK! All %u living Player units are Downed -> triggering Game Over!", n);
        uint32_t ms = 0u;
        safe_read32(ctx, 0x004D1128u, &ms);
        exp_call_guest(ctx, 0x00397D64u, f_00397D64, ms, 0u, 0u);
    }
}

/* Hook: f_0019757C — MapSeqBattle::PostDeathUnpair(battle_proc)
 * Runs at the end of every battle (3D, Overworld, and OA):
 *   1. Auto-Separates any Pair-Up partner attached to a newly Downed Lead.
 *   2. Clears Downed state on any unit that actually died (Coup-de-Grace).
 *   3. Triggers native Game Over on full-party TPK! */
void f_0019757C(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x0019757Cu);
    static uint32_t s_proc = 0u;
    if (is_entry) {
        s_proc = ctx->r[0];
    }

    __orig_f_0019757C(ctx);

    if (is_entry && ctx->exit == EXIT_NONE) {
        g_downed_calc_ptr  = 0u;
        g_downed_calc_unit = 0u;
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_5e_death_saves && s_proc >= 0x00100000u) {
            uint32_t info_ptr = 0u;
            if (safe_read32(ctx, s_proc + 0x2Cu, &info_ptr) && info_ptr >= 0x00100000u) {
                for (uint32_t s = 0u; s < 2u; ++s) {
                    uint32_t u = 0u;
                    if (!safe_read32(ctx, info_ptr + s * 0xBCu, &u) || u < 0x00100000u) continue;
                    uint8_t hp = 0u;
                    uint32_t fl = 0u;
                    safe_read8(ctx, u + 0x8Fu, &hp);
                    safe_read32(ctx, u + 0x94u, &fl);
                    if ((fl & 0x48u) != 0u) {
                        /* Genuine death (Coup-de-Grace emitted 0x0B DIE opcode -> DEAD bit 0x08 set) */
                        fe5e_downed_clear(u);
                        if (g_pending_downed_toast_unit == u) g_pending_downed_toast_unit = 0u;
                    } else if (fe5e_downed_is_downed(u)) {
                        /* Battle HP gauge drained visually to 0: restore 1 HP proxy so unit stays alive on map! */
                        if (hp == 0u && guest_span_writable(ctx, u + 0x8Fu, 1u)) {
                            mem_write8(ctx, u + 0x8Fu, 1u);
                        }
                        if (g_pending_downed_toast_unit == u) {
                            g_pending_downed_toast_unit = 0u;
                            fe5e_hud_push_action_toast(
                                u, "DOWNED! (Death Saves)",
                                pack_rgba(0xFF, 0x48, 0x38, 0xFF), false
                            );
                        }
                        downed_auto_separate_partner(ctx, u);
                    } else if (hp == 0u) {
                        fe5e_downed_clear(u);
                    }
                }
            }
            if (g_pending_downed_toast_unit >= 0x00100000u && fe5e_downed_is_downed(g_pending_downed_toast_unit)) {
                fe5e_hud_push_action_toast(
                    g_pending_downed_toast_unit, "DOWNED! (Death Saves)",
                    pack_rgba(0xFF, 0x48, 0x38, 0xFF), false
                );
            }
            g_pending_downed_toast_unit = 0u;
            fe5e_downed_trigger_tpk_check(ctx);
        }
        s_proc = 0u;
    }
}

/* Hook 10: f_00153EA8 — ChapterSeq::OnChapterClear (Label 6 Victory)
 * Does NOT silently auto-level units; resets battle Initiative/Action state so
 * stale rolls never leak into the next chapter's Battle Prep, and logs the
 * updated Camp Catch-Up Floor for manual [Y] training! */
void f_00153EA8(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x00153EA8u);
    if (is_entry) {
        g_pending_downed_toast_unit = 0u;
        fe5e_downed_reset_map();
        fe5e_initiative_on_map_start();
    }
    __orig_f_00153EA8(ctx);
    if (is_entry && ctx->exit == EXIT_NONE) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_camp_catchup_exp && cfg->boot_mode != FE5E_BOOT_PLAYGROUND) {
            int floor_ilv = compute_live_camp_floor(ctx);
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E CAMP] Chapter cleared -> Manual Camp Catch-Up Floor is iLv %d (press [Y] in Inventory / Pick Units / Units)",
                floor_ilv
            );
        }
    }
}

/* Hook 11: f_00192728 — MenuItem::OnYButton (default unused slot 15)
 * In Battle Prep Pick Units, Battle Prep / World Map Inventory, or Units List,
 * pressing [Y] on any lagging unit below the Camp Floor chains Awakening's
 * authentic native ExpProc Level-Up screens until they reach the floor! */
void f_00192728(Context *ctx) {
    if (ctx->r[15] == 0x00192728u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t item = ctx->r[0];
        if (cfg && cfg->enable_camp_catchup_exp && !g_camp_train.active &&
            item >= 0x00100000u && g_current_ticking_menu >= 0x00100000u &&
            is_outside_active_battle(ctx)) {

            uint32_t vt = 0u, slot33 = 0u;
            safe_read32(ctx, item, &vt);
            if (vt >= 0x00100000u) {
                safe_read32(ctx, vt + 0x84u, &slot33);
            }

            uint32_t unit = 0u;
            bool recognized = false;
            bool is_prop = false;

            if (slot33 == 0x0019FBC0u) {
                /* Covers ALL UnitSelectMenuItem screens outside battle:
                 * - Battle Prep -> Pick Units          (sortieUnitSelect::UnitSelectMenuItem, 0x004A1AFC)
                 * - Battle Prep / World Map Inventory  (sortiePropertyArrange::UnitSelectMenuItem, 0x004A3D9C)
                 * - Battle Prep / World Map Skills     (sortieSkillArrange::UnitSelectMenuItem, 0x004A3754)
                 * - Shop / MyTeam / etc. Unit Select   (all store Unit* at item + 0x38!) */
                recognized = true;
                safe_read32(ctx, item + 0x38u, &unit);
            } else if (slot33 == 0x001BCACCu) {
                /* Covers ALL unitListMenu::UnitList*MenuItem screens (Units List on World Map & Battle Prep: item + 0x40 = Unit*) */
                recognized = true;
                safe_read32(ctx, item + 0x40u, &unit);
            } else if (vt == FE_VT_PROPERTY_ITEM || slot33 == 0x00206F84u) {
                /* Inside a unit's Inventory item list (only outside in-battle Convoy!) */
                uint32_t pm = 0u;
                uint8_t in_convoy = 1u, submode = 1u;
                if (safe_read32(ctx, FE_PROP_MENU_GLOBAL_ADDR, &pm) && pm >= 0x00100000u) {
                    safe_read8(ctx, pm + 0x2Au, &in_convoy);
                    safe_read8(ctx, pm + 0xE1u, &submode);
                    if (in_convoy != 1u && submode == 0u) {
                        recognized = true;
                        is_prop = true;
                        safe_read32(ctx, pm + 0x2Cu, &unit);
                    }
                }
            } else if (vt == FE_VT_STOCK_UNIT_ITEM || slot33 == 0x00207650u) {
                /* Inventory Give/Take unit item list (outside in-battle Convoy!) */
                uint32_t pm = 0u;
                uint8_t in_convoy = 1u;
                if (safe_read32(ctx, FE_PROP_MENU_GLOBAL_ADDR, &pm) && pm >= 0x00100000u) {
                    safe_read8(ctx, pm + 0x2Au, &in_convoy);
                    if (in_convoy != 1u) {
                        recognized = true;
                        is_prop = true;
                        safe_read32(ctx, item + 0x3Cu, &unit);
                    }
                }
            }

            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E CAMP] Y pressed: item=0x%08X vt=0x%08X slot33=0x%08X menu=0x%08X rec=%d unit=0x%08X",
                item, vt, slot33, g_current_ticking_menu, recognized ? 1 : 0, unit
            );

            if (recognized && unit >= 0x00100000u) {
                int disp_target = 0, floor_ilv = 0;
                if (is_unit_camp_trainable(ctx, unit, &disp_target, &floor_ilv)) {
                    g_camp_train.active       = true;
                    g_camp_train.is_prop_menu = is_prop;
                    g_camp_train.unit_ptr     = unit;
                    g_camp_train.menu_proc    = g_current_ticking_menu;
                    g_camp_train.target_ilv   = floor_ilv;
                    g_camp_train.steps_done   = 0;

                    if (spawn_next_camp_exp_proc(ctx)) {
                        ctx->r[0]  = 0x100u; /* Decide SFX, keep menu open while ExpProc runs */
                        ctx->r[15] = ctx->r[14];
                        return;
                    }
                    g_camp_train.active = false;
                }
                /* Unit is already at or above the Camp Catch-Up floor (or at Lv 20 cap) */
                ctx->r[0]  = 0x400u; /* Subtle invalid buzzer SFX */
                ctx->r[15] = ctx->r[14];
                return;
            }
        }
    }
    __orig_f_00192728(ctx);
}

/* Hook 12: f_003D7D8C — Menu::Tick
 * Tracks the currently ticking Menu* proc so OnYButton can parent ExpProc to it,
 * and seamlessly chains the next native ExpProc Level-Up screen the moment the
 * previous one finishes until the unit reaches the Camp Catch-Up floor! */
extern void fe5e_actions_on_menu_tick(Context *ctx, uint32_t menu_proc);

void f_003D7D8C(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x003D7D8Cu);
    uint32_t entry_menu = is_entry ? ctx->r[0] : 0u;
    uint32_t prev_menu = g_current_ticking_menu;

    if (is_entry) {
        uint32_t menu = entry_menu;
        if (fe5e_submenu_on_menu_tick_pre(ctx, menu)) {
            ctx->r[15] = ctx->r[14];
            return;
        }
        if (g_camp_train.active && menu == g_camp_train.menu_proc) {
            /* Previous native ExpProc just finished! Keep chaining if more levels remain */
            if (spawn_next_camp_exp_proc(ctx)) {
                ctx->r[15] = ctx->r[14];
                return;
            }
            /* Done catching up! Sync current HP to updated Max HP and refresh Inventory UI */
            uint32_t u = g_camp_train.unit_ptr;
            bool refresh_prop = g_camp_train.is_prop_menu;
            g_camp_train.active = false;
            if (u >= 0x00100000u && guest_span_writable(ctx, u + 0x8Fu, 1u)) {
                uint32_t max_hp = exp_call_guest(ctx, 0x002F3AC0u, f_002F3AC0, u, 3u, 0u);
                if (max_hp > 0u && max_hp <= 255u) {
                    mem_write8(ctx, u + 0x8Fu, (uint8_t)max_hp);
                }
            }
            if (refresh_prop) {
                uint32_t pm = 0u;
                if (safe_read32(ctx, FE_PROP_MENU_GLOBAL_ADDR, &pm) && pm >= 0x00100000u) {
                    exp_call_guest(ctx, 0x002B11ECu, f_002B11EC, pm, 0u, 0u);
                }
            }
        }
        g_current_ticking_menu = menu;
    }

    __orig_f_003D7D8C(ctx);

    if (is_entry) {
        if (ctx->exit == EXIT_NONE) {
            fe5e_submenu_on_menu_tick(ctx, entry_menu);
            fe5e_actions_on_menu_tick(ctx, entry_menu);
        }
        g_current_ticking_menu = prev_menu;
    }
}
