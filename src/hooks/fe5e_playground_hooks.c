#include "recomp.h"
#include "fe5e_creative.h"
#include "fe5e_debug.h"
#include "fe5e_hooks.h"
#include "fe5e_log.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/*
 * MainSeq & ChapterSeq hooks for instant Playground Creative Mode:
 *   f_003DCB54 (code138.c) — MainSeq Label 1 (Opening Movie)
 *   f_001925F4 (code026.c) — MainSeq Label 2 (Pre-TitleSeq stub)
 *   f_00153A90 (code015.c) — ChapterSeq::Create (skip all story/cutscenes/prep + mute BGM)
 *   f_0015318C (code015.c) — ChapterSeq::InitMapUnits (flatten terrain to plain & prepare empty sandbox)
 *   f_002D997C (code088.c) — Sound::LookupSoundPlayer (tracks the 4 BGM channel objects)
 *   f_002EEE3C (code092.c) — Sound::SetBGMVolume (forces BGM volume to 0 while keeping SFX at 100%)
 */
extern void __orig_f_003DCB54(Context *ctx);
extern void __orig_f_001925F4(Context *ctx);
extern void __orig_f_003CFA78(Context *ctx);
extern void __orig_f_002E8898(Context *ctx);
extern void __orig_f_00153A90(Context *ctx);
extern void __orig_f_0015318C(Context *ctx);
extern void __orig_f_00153504(Context *ctx);
extern void __orig_f_00153628(Context *ctx);
extern void __orig_f_00315C2C(Context *ctx);
extern void __orig_f_002D997C(Context *ctx);
extern void __orig_f_002EEE3C(Context *ctx);

extern void f_003CFC2C(Context *ctx);
extern void f_001641C0(Context *ctx);
extern void f_00164BA0(Context *ctx);

/* BGM-only player channel names (verified in .rodata 0x00463854..0x00463880) */
static uint32_t g_bgm_player_ptrs[8] = {0};
static int      g_bgm_player_count   = 0;
/* SE/SysSE player channel pointers (kept at >=1.0f so cursor clicks & battle SFX ALWAYS play!) */
static uint32_t g_se_player_ptrs[8]  = {0};
static int      g_se_player_count    = 0;

static bool is_bgm_name_addr(uint32_t addr) {
    return addr == 0x00463870u /* PLAYER_STRM1 */    ||
           addr == 0x00463864u /* PLAYER_FF1 */      ||
           addr == 0x00463854u /* PLAYER_BGMFADE1 */ ||
           addr == 0x00463880u /* PLAYER_BGM_DL1 */;
}

static bool is_se_name_addr(uint32_t addr) {
    return addr == 0x00463800u /* PLAYER_SYS1 (cursor & menu clicks!) */ ||
           addr == 0x00463844u /* PLAYER_EFFECT1 */   ||
           addr == 0x00463830u /* PLAYER_MAP_UNIT1 */ ||
           addr == 0x00463824u /* PLAYER_BTL1 */      ||
           addr == 0x00463818u /* PLAYER_ENV1 */      ||
           addr == 0x0046380Cu /* PLAYER_EVT1 */;
}

static bool is_tracked_bgm_player(uint32_t ptr) {
    if (!ptr) return false;
    for (int i = 0; i < g_bgm_player_count; ++i) {
        if (g_bgm_player_ptrs[i] == ptr) return true;
    }
    return false;
}

static bool is_tracked_se_player(uint32_t ptr) {
    if (!ptr) return false;
    for (int i = 0; i < g_se_player_count; ++i) {
        if (g_se_player_ptrs[i] == ptr) return true;
    }
    return false;
}

#define FE5E_BSS_SCRATCH_ITEM 0x00523E00u
#define FE_GAME_USER_DATA_PTR 0x004D5E2Cu /* +0x3C = phase/skip state */
#define FE_GAME_CONFIG_PTR    0x004D5E0Cu /* +0x0C GridOpacity, +0x0D BGM, +0x0E SE, +0x0F SysSE, +0x10 Voice */
#define FE_UNIT_POOL_PTR      0x004D1104u
#define FE_MAP_INFO_PTR       0x004D1120u
#define FE_MAP_RENDER_FLAGS   0x004D5670u /* +0x10 hide Layer0 terrain, +0x12 hide grid, +0x16 hide units/cursor */
#define FE_INPUT_PTR          0x004BDD74u /* +0x08 held, +0x10 triggered (0x08 = START) */

static int  g_playground_stage   = 0; /* 0=idle, 1=init_done, 2=warped */
static bool g_in_chapter_boot    = false;
static bool g_sandbox_applied    = false;
static bool g_skip_worldmap_once = false;
static int  g_skip_pulse_frame   = 0;

static bool p_readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages) return false;
    return ctx->read_pages[addr >> 12] != NULL &&
           ctx->read_pages[(addr + len - 1u) >> 12] != NULL;
}

static bool p_writable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x004B6000u || !ctx || len == 0u || (addr + len - 1u) < addr) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    if (ctx->write_pages && ctx->write_pages[p0] != NULL && ctx->write_pages[p1] != NULL) {
        return true;
    }
    return ctx->read_pages && ctx->host != NULL &&
           ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static uint32_t p_rd32(Context *ctx, uint32_t a) {
    return p_readable(ctx, a, 4) ? mem_read32(ctx, a) : 0;
}

static void p_wr8(Context *ctx, uint32_t a, uint8_t v) {
    if (p_writable(ctx, a, 1)) mem_write8(ctx, a, v);
}

static void p_wr32(Context *ctx, uint32_t a, uint32_t v) {
    if (p_writable(ctx, a, 4)) mem_write32(ctx, a, v);
}

static void p_wrf32(Context *ctx, uint32_t a, float f) {
    uint32_t bits;
    memcpy(&bits, &f, 4);
    p_wr32(ctx, a, bits);
}

/* Enforce SFX-only audio (mute BGM in GameConfig + tracked BGM players, keep SE & SysSE at 100%!) */
static int g_last_mute_bgm = -1;

void fe5e_apply_bgm_mute(Context *ctx) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    uint32_t gcfg = p_rd32(ctx, FE_GAME_CONFIG_PTR);
    if (gcfg) {
        /* Grid Opacity: 0x00 (completely hidden) in Pillar 3 Free Movement, 0xFF in legacy grid mode */
        p_wr8(ctx, gcfg + 0x0Cu, cfg->enable_free_movement ? 0x00u : 0xFFu);
        p_wr8(ctx, gcfg + 0x0Eu, 0xFFu); /* VolumeSE     = 255 (battle & unit SFX) */
        p_wr8(ctx, gcfg + 0x0Fu, 0xFFu); /* VolumeSysSE  = 255 (cursor & menu clicking SFX!) */
        p_wr8(ctx, gcfg + 0x10u, 0xFFu); /* VolumeVoice  = 255 */
    }
    for (int i = 0; i < g_se_player_count; ++i) {
        if (g_se_player_ptrs[i]) {
            uint32_t cur_vol = p_rd32(ctx, g_se_player_ptrs[i] + 0x2Cu);
            if (cur_vol == 0u) {
                p_wrf32(ctx, g_se_player_ptrs[i] + 0x2Cu, 1.0f);
            }
        }
    }
    if (cfg->mute_bgm) {
        if (gcfg) {
            p_wr8(ctx, gcfg + 0x0Du, 0u); /* VolumeBGM = 0 (silent) */
        }
        for (int i = 0; i < g_bgm_player_count; ++i) {
            if (g_bgm_player_ptrs[i]) {
                p_wr32(ctx, g_bgm_player_ptrs[i] + 0x2Cu, 0u); /* 0.0f */
            }
        }
        g_last_mute_bgm = 1;
    } else if (g_last_mute_bgm != 0 && gcfg) {
        /* Restore full BGM volume on boot (even if a prior muted session saved VolumeBGM=0)
         * and whenever mute_bgm is toggled off via hot-reload. */
        p_wr8(ctx, gcfg + 0x0Du, 0xFFu);
        for (int i = 0; i < g_bgm_player_count; ++i) {
            if (g_bgm_player_ptrs[i]) {
                p_wrf32(ctx, g_bgm_player_ptrs[i] + 0x2Cu, 1.0f);
            }
        }
        g_last_mute_bgm = 0;
    }

    /* Guarantee Top-Screen Grid, 3D Tile Cursor, Range Tiles, and Units remain 100% visible! */
    uint32_t rflags = p_rd32(ctx, FE_MAP_RENDER_FLAGS);
    if (rflags && p_writable(ctx, rflags, 0x20u)) {
        p_wr8(ctx, rflags + 0x10u, 0u); /* Keep ground plane visible so grid & cursor have clear contrast */
        p_wr8(ctx, rflags + 0x11u, 0u); /* Layer 1 overlays visible */
        p_wr8(ctx, rflags + 0x12u, 0u); /* Tactical grid lines ALWAYS visible */
        p_wr8(ctx, rflags + 0x16u, 0u); /* Units, cursor square & move/attack ranges ALWAYS visible */
        p_wr8(ctx, rflags + 0x17u, 0u); /* Map render ALWAYS active */
    }
}

static void apply_bgm_mute(Context *ctx) {
    fe5e_apply_bgm_mute(ctx);
}

/* Flatten every tile on the active map to Plain (0x01) — zero obstacles, zero walls, zero bonuses.
 * Verified from 0x002B5920: MapTerrain is embedded INLINE at MapInfo + 0x854 (and backup at +0xC54),
 * with map_width at MapInfo + 0x1054 and map_height at MapInfo + 0x1058! */
void fe5e_flatten_map_terrain(Context *ctx) {
    uint32_t map_info = p_rd32(ctx, FE_MAP_INFO_PTR);
    if (!map_info || !p_writable(ctx, map_info + 0x854u, 0x808u)) return;

    uint32_t grid_a = map_info + 0x854u; /* Active 32x32 terrain ID grid */
    uint32_t grid_b = map_info + 0xC54u; /* Backup 32x32 terrain ID grid */
    for (uint32_t i = 0; i < 0x400u; ++i) {
        p_wr8(ctx, grid_a + i, 0x01u); /* 0x01 = TID_平地 (walkable flat plain) */
        p_wr8(ctx, grid_b + i, 0x01u);
    }
    uint32_t mw = p_rd32(ctx, map_info + 0x1054u);
    uint32_t mh = p_rd32(ctx, map_info + 0x1058u);
    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_MOVE,
        "Flattened %ux%u terrain grids @ 0x%08X (+0x854/+0xC54) to uniform walkable Plain (0x01)",
        mw, mh, map_info);
}

/* Sync a single unit's 3D world position & map tile coordinates */
static void place_unit_tile(Context *ctx, uint32_t u, int x, int y, bool visible) {
    if (!u || !p_writable(ctx, u, 0xA0u)) return;
    p_wr8(ctx, u + 0x90u, (uint8_t)(int8_t)x);
    p_wr8(ctx, u + 0x91u, (uint8_t)(int8_t)y);
    uint32_t flags = p_rd32(ctx, u + 0x94u);
    if (visible) {
        flags &= ~(0x20u | 0x02u); /* clear hidden & acted flags */
    } else {
        flags |= 0x20u;            /* hide/remove from map */
    }
    p_wr32(ctx, u + 0x94u, flags);

    /* Update 3D map actor world position if spawned (unit + 0x7C -> +0x04=X, +0x08=Y, +0x0C=Z) */
    uint32_t actor = p_rd32(ctx, u + 0x7Cu);
    if (actor && p_writable(ctx, actor, 0x14u)) {
        if (visible) {
            p_wrf32(ctx, actor + 0x04u, (float)x + 0.5f);
            p_wrf32(ctx, actor + 0x08u, 0.0f);
            p_wrf32(ctx, actor + 0x0Cu, (float)y + 0.5f);
        } else {
            p_wrf32(ctx, actor + 0x04u, -50.0f);
            p_wrf32(ctx, actor + 0x08u, -50.0f);
            p_wrf32(ctx, actor + 0x0Cu, -50.0f);
        }
    }
}

/* Clear clutter on the flat plane: leave 1 Player starter + 1 Enemy dummy (prevents instant Rout win!) */
void fe5e_clear_map_to_sandbox(Context *ctx) {
    uint32_t pool_base = p_rd32(ctx, FE_UNIT_POOL_PTR);
    uint32_t map_info  = p_rd32(ctx, FE_MAP_INFO_PTR);
    if (!pool_base || !map_info) return;

    int kept_p = 0, kept_e = 0, hidden = 0;
    for (uint32_t faction = 0; faction < 3; ++faction) {
        uint32_t u = p_rd32(ctx, pool_base + faction * 0x0Cu);
        int guard = 0;
        while (u && guard++ < 128) {
            if (faction == 0 && kept_p == 0) {
                place_unit_tile(ctx, u, 7, 9, true);
                kept_p++;
            } else if (faction == 1 && kept_e == 0) {
                place_unit_tile(ctx, u, 7, 6, true);
                kept_e++;
            } else {
                place_unit_tile(ctx, u, 0, 0, false);
                hidden++;
            }
            u = p_rd32(ctx, u + 0x0Cu);
        }
    }

    /* Rebuild 32x32 unit occupancy grids */
    uint32_t grid0 = map_info + 0x52u;
    if (p_writable(ctx, grid0, 0x800u)) {
        for (uint32_t i = 0; i < 0x800u; ++i) p_wr8(ctx, grid0 + i, 0);
        for (uint32_t faction = 0; faction < 2; ++faction) {
            uint32_t u = p_rd32(ctx, pool_base + faction * 0x0Cu);
            if (u) {
                int8_t ux = (int8_t)(p_readable(ctx, u + 0x90u, 1) ? mem_read8(ctx, u + 0x90u) : 0);
                int8_t uy = (int8_t)(p_readable(ctx, u + 0x91u, 1) ? mem_read8(ctx, u + 0x91u) : 0);
                uint8_t slot_id = p_readable(ctx, u + 0x8Cu, 1) ? mem_read8(ctx, u + 0x8Cu) : 0;
                if (ux >= 0 && ux < 32 && uy >= 0 && uy < 32 && slot_id) {
                    uint32_t idx = ((uint32_t)ux) | (((uint32_t)uy) << 5);
                    p_wr8(ctx, grid0 + idx, slot_id);
                    p_wr8(ctx, grid0 + 0x400u + idx, slot_id);
                }
            }
        }
    }
    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_UNIT,
        "Prepared clean flat sandbox: kept %d Player @ (7,9) + %d Enemy @ (7,6), stowed %d units for Creative spawning",
        kept_p, kept_e, hidden);
}

extern void fe5e_initiative_on_map_start(void);
extern void fe5e_initiative_resync_live(Context *ctx);

/* One-shot flat-plane + 1v1 sandbox setup on the very first frame of Player Phase (f_00175E24) */
void fe5e_sandbox_on_first_map_frame(Context *ctx) {
    if (g_sandbox_applied) return;
    g_sandbox_applied = true;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (cfg->boot_mode == FE5E_BOOT_PLAYGROUND && cfg->flat_empty_map) {
        fe5e_flatten_map_terrain(ctx);
        fe5e_clear_map_to_sandbox(ctx);
        fe5e_initiative_resync_live(ctx);
        /* Center 3D camera/cursor on the Player unit at (7,9) and ensure cursor is visible! */
        uint32_t map_info = p_rd32(ctx, FE_MAP_INFO_PTR);
        if (map_info) {
            uint32_t cursor = p_rd32(ctx, map_info + 0x18u);
            if (cursor && p_writable(ctx, cursor, 0x60u)) {
                p_wrf32(ctx, cursor + 0x04u, 7.5f);
                p_wrf32(ctx, cursor + 0x08u, 9.5f);
                p_wrf32(ctx, cursor + 0x0Cu, 7.5f);
                p_wrf32(ctx, cursor + 0x10u, 9.5f);
                p_wrf32(ctx, cursor + 0x14u, 7.5f);
                p_wrf32(ctx, cursor + 0x18u, 9.5f);
                uint32_t cflags = p_rd32(ctx, cursor + 0x38u);
                p_wr32(ctx, cursor + 0x38u, cflags | 0x02u); /* Ensure 3D tile cursor square is visible */
                fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
                    "MapCursor ready @ 0x%08X (model=0x%08X flags=0x%08X) | SE channels=%d BGM channels=%d",
                    cursor, p_rd32(ctx, cursor + 0x54u), cflags | 0x02u, g_se_player_count, g_bgm_player_count);
            }
        }
        apply_bgm_mute(ctx);
    }
}

/* ============================================================================
 * WorldMap Node Lookup Hook: f_002E8898 (WorldMap::FindNodeForChapter)
 * When jumping straight into ANY chapter (including Arena Ferox / Ch 4) from
 * Playground boot, return 0 once so f_001641C0 takes its native Label 5 path
 * directly to ChapterSeq::Create (f_00153A90) without entering the World Map!
 * ============================================================================ */
void f_002E8898(Context *ctx) {
    if (ctx->r[15] == 0x002E8898u && g_skip_worldmap_once) {
        g_skip_worldmap_once = false;
        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
            "BootMode=PLAYGROUND [2.5/3] -> Bypassed WorldMap node lookup (routing straight to ChapterSeq Label 5!)");
        ctx->r[0]  = 0u;
        ctx->r[15] = ctx->r[14];
        return;
    }
    __orig_f_002E8898(ctx);
}

/* ============================================================================
 * Skip-State Guard: f_003CFA78 (GameUserData::SetSkipState)
 * Keeps GameUserData+0x3C = 3 during Playground boot so pre-chapter cutscenes
 * skip while Opening Dispos still spawns all chapter units & 3D actors!
 * ============================================================================ */
void f_003CFA78(Context *ctx) {
    __orig_f_003CFA78(ctx);
}

/* ============================================================================
 * Skip Battle Prep Menu: f_00153504 (ChapterSeq::ShouldSkipBattlePrep)
 * Returns 1 in Playground mode so Battle Prep / Sortie menu is always skipped!
 * ============================================================================ */
void f_00153504(Context *ctx) {
    if (ctx->r[15] == 0x00153504u) {
        /* Entering a new chapter's Battle Prep -> wipe any previous chapter's Initiative/Action state! */
        fe5e_initiative_on_map_start();
    }
    if (ctx->r[15] == 0x00153504u && fe5e_debug_get()->boot_mode == FE5E_BOOT_PLAYGROUND) {
        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
            "BootMode=PLAYGROUND [4/5] -> Bypassing Battle Prep menu (f_00153504 = 1)");
        ctx->r[0]  = 1u;
        ctx->r[15] = ctx->r[14];
        return;
    }
    __orig_f_00153504(ctx);
}

/* ============================================================================
 * MapSeq::Create tracer: f_00153628
 * ============================================================================ */
void f_00153628(Context *ctx) {
    if (ctx->r[15] == 0x00153628u) {
        fe5e_initiative_on_map_start();
    }
    if (ctx->r[15] == 0x00153628u && fe5e_debug_get()->boot_mode == FE5E_BOOT_PLAYGROUND) {
        uint32_t pool = p_rd32(ctx, FE_UNIT_POOL_PTR);
        int cnt[3] = {0, 0, 0};
        if (pool) {
            for (int f = 0; f < 3; ++f) {
                uint32_t u = p_rd32(ctx, pool + (uint32_t)f * 0x0Cu);
                int g = 0;
                while (u && g++ < 128) { cnt[f]++; u = p_rd32(ctx, u + 0x0Cu); }
            }
        }
        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
            "BootMode=PLAYGROUND [5/5] -> Entering MapSeq (f_00153628) | units: P=%d E=%d A=%d",
            cnt[0], cnt[1], cnt[2]);
    }
    __orig_f_00153628(ctx);
}

/* ============================================================================
 * Per-Frame System Tick: f_00315C2C (APT / Main Loop)
 * While booting from ChapterSeq -> Player Phase in Playground mode, auto-pulses
 * START (0x08) to instantly skip any chapter opening story dialogue while still
 * executing all Dispos/Join unit spawns! Stops the instant Player Phase begins.
 * ============================================================================ */
void f_00315C2C(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x00315C2Cu);
    __orig_f_00315C2C(ctx);
    if (is_entry && ctx->exit == EXIT_NONE && g_in_chapter_boot && !g_sandbox_applied &&
        fe5e_debug_get()->boot_mode == FE5E_BOOT_PLAYGROUND) {
        apply_bgm_mute(ctx);
        g_skip_pulse_frame++;
        if (g_skip_pulse_frame == 1) {
            fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
                "Auto-skip active in f_00315C2C (inp=0x%08X)", p_rd32(ctx, FE_INPUT_PTR));
        }
        if ((g_skip_pulse_frame & 3) == 0) {
            uint32_t inp = p_rd32(ctx, FE_INPUT_PTR);
            if (inp && p_writable(ctx, inp, 0x20u)) {
                uint32_t held = p_rd32(ctx, inp + 0x08u);
                uint32_t trig = p_rd32(ctx, inp + 0x10u);
                uint32_t mask = (g_skip_pulse_frame & 4) ? 0x0008u : 0x0001u;
                p_wr32(ctx, inp + 0x08u, held | mask);
                p_wr32(ctx, inp + 0x10u, trig | mask);
            }
        }
    }
}

/* ============================================================================
 * Stage 1 Hook: f_003DCB54 (MainSeq Label 1: Opening Movie)
 * ============================================================================ */
void f_003DCB54(Context *ctx) {
    if (ctx->r[15] != 0x003DCB54u) {
        __orig_f_003DCB54(ctx);
        return;
    }

    fe5e_debug_poll();
    apply_bgm_mute(ctx);
    const Fe5eDebugConfig *cfg = fe5e_debug_get();

    if (cfg->boot_mode == FE5E_BOOT_NORMAL || g_playground_stage != 0) {
        __orig_f_003DCB54(ctx);
        return;
    }

    if (cfg->boot_mode == FE5E_BOOT_DEV_MENU) {
        g_playground_stage = 2;
        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
            "BootMode=DEV_MENU -> Skipping intro/title, launching IS Debug Title Menu (f_00164BA0)");
        fe5e_trace_json(FE5E_CAT_DEBUG, "playground_boot", "\"mode\":\"dev_menu\"");
        ctx->r[15] = 0x00164BA0u;
        ctx->thumb = 0;
        f_00164BA0(ctx);
        return;
    }

    if (cfg->boot_mode == FE5E_BOOT_PLAYGROUND) {
        g_playground_stage = 1;
        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
            "BootMode=PLAYGROUND [1/3] -> Skipping intro movie, initializing GameUserData (f_003CFC2C)");
        ctx->r[15] = 0x003CFC2Cu;
        ctx->thumb = 0;
        f_003CFC2C(ctx);
        return;
    }

    __orig_f_003DCB54(ctx);
}

/* ============================================================================
 * Stage 2 Hook: f_001925F4 (MainSeq Label 2: Pre-TitleSeq stub)
 * ============================================================================ */
void f_001925F4(Context *ctx) {
    if (ctx->r[15] != 0x001925F4u || g_playground_stage != 1) {
        __orig_f_001925F4(ctx);
        return;
    }

    g_playground_stage = 2;
    apply_bgm_mute(ctx);
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    int ch   = cfg->playground_chapter;
    int diff = cfg->playground_difficulty;

    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
        "BootMode=PLAYGROUND [2/3] -> Jumping straight to Chapter %d (diff=%d, mute_bgm=%d, flat_empty=%d)",
        ch, diff, cfg->mute_bgm, cfg->flat_empty_map);
    fe5e_trace_json(FE5E_CAT_DEBUG, "playground_boot",
        "\"mode\":\"playground\",\"chapter\":%d,\"difficulty\":%d,\"mute_bgm\":%d,\"flat_empty\":%d",
        ch, diff, cfg->mute_bgm, cfg->flat_empty_map);

    for (uint32_t off = 0; off < 32u; off += 4u) {
        p_wr32(ctx, FE5E_BSS_SCRATCH_ITEM + off, 0u);
    }
    p_wr32(ctx, FE5E_BSS_SCRATCH_ITEM + 0x10u, (uint32_t)ch);
    p_wr32(ctx, FE5E_BSS_SCRATCH_ITEM + 0x14u, (uint32_t)diff);

    g_skip_worldmap_once = true;
    ctx->r[0]  = FE5E_BSS_SCRATCH_ITEM;
    ctx->r[15] = 0x001641C0u;
    ctx->thumb = 0;
    f_001641C0(ctx);
}

/* ============================================================================
 * Stage 3 Hook: f_00153A90 (ChapterSeq::Create)
 * In PLAYGROUND mode, sets GameUserData->skip_state (+0x3C) = 4 so ChapterSeq
 * bypasses ALL opening cutscenes, pre-battle dialogue, AND the Battle Prep menu,
 * dropping straight into Player Phase (MapSeqHuman)!
 * ============================================================================ */
void f_00153A90(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x00153A90u);
    if (is_entry) {
        fe5e_debug_poll();
        if (!fe5e_debug_get()->mute_bgm) {
            /* Re-arm one-shot BGM volume restore in case Global save load zeroed VolumeBGM */
            g_last_mute_bgm = -1;
        }
        apply_bgm_mute(ctx);
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg->boot_mode == FE5E_BOOT_PLAYGROUND) {
            g_in_chapter_boot = true;
            g_sandbox_applied = false;
            g_skip_pulse_frame = 0;
            fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
                "BootMode=PLAYGROUND [3/5] -> ChapterSeq::Create (auto-START dialogue skip active -> Player Phase!)");
        }
    }
    __orig_f_00153A90(ctx);
}

/* ============================================================================
 * Stage 4 Hook: f_0015318C (ChapterSeq::InitMapUnits)
 * Right after Awakening loads the map terrain and spawns chapter units,
 * flatten the entire 32x32 terrain grid to walkable Plain (0x01) and clear
 * map clutter into a clean sandbox if flat_empty_map=1!
 * ============================================================================ */
void f_0015318C(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x0015318Cu);
    __orig_f_0015318C(ctx);
    if (!is_entry || ctx->exit != EXIT_NONE) return;

    apply_bgm_mute(ctx);
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (cfg->boot_mode == FE5E_BOOT_PLAYGROUND && cfg->flat_empty_map) {
        fe5e_flatten_map_terrain(ctx);
    }
}

/* ============================================================================
 * Audio Hooks: f_002D997C (LookupSoundPlayer) + f_002EEE3C (Sound::SetBGMVolume)
 * Tracks ONLY the 4 BGM player channels and forces their volume to 0.0f when
 * mute_bgm=1, while explicitly tracking SE/SysSE channels to guarantee 100% SFX!
 * ============================================================================ */
void f_002D997C(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002D997Cu);
    uint32_t name_ptr = is_entry ? ctx->r[0] : 0;
    __orig_f_002D997C(ctx);
    if (!is_entry || ctx->exit != EXIT_NONE) return;

    if (is_bgm_name_addr(name_ptr) && ctx->r[0] != 0) {
        if (!is_tracked_bgm_player(ctx->r[0]) && g_bgm_player_count < 8) {
            g_bgm_player_ptrs[g_bgm_player_count++] = ctx->r[0];
            fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
                "Tracked BGM channel player=0x%08X (name=0x%08X, mute_bgm=%d)",
                ctx->r[0], name_ptr, fe5e_debug_get()->mute_bgm);
        }
        if (fe5e_debug_get()->mute_bgm) {
            p_wr32(ctx, ctx->r[0] + 0x2Cu, 0u); /* 0.0f */
        }
    } else if (is_se_name_addr(name_ptr) && ctx->r[0] != 0) {
        if (!is_tracked_se_player(ctx->r[0]) && g_se_player_count < 8) {
            g_se_player_ptrs[g_se_player_count++] = ctx->r[0];
            fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG,
                "Tracked SFX channel player=0x%08X (name=0x%08X, vol=0x%08X)",
                ctx->r[0], name_ptr, p_rd32(ctx, ctx->r[0] + 0x2Cu));
        }
    }
}

void f_002EEE3C(Context *ctx) {
    if (ctx->r[15] == 0x002EEE3Cu && fe5e_debug_get()->mute_bgm) {
        ctx->r[0] = 0u; /* Force BGM volume u8 = 0 -> 0.0f across all 4 BGM channels */
    }
    __orig_f_002EEE3C(ctx);
}
