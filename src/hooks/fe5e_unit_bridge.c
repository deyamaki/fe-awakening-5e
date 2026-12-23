#include "recomp.h"
#include "fe5e_creative.h"
#include "fe5e_debug.h"
#include "fe5e_hooks.h"
#include "fe5e_log.h"
#include "fe5e_rules.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/*
 * Hooked MapSeqHuman frame tick (0x00175E24, code021.c).
 * High-speed, thread-safe live bridge between the running game and the
 * high-resolution GTK 4.0 Creative Mode & Character Creator:
 *   1. Exports live map dimensions, 3D cursor tile, and all unit states
 *      (exact Person/Job indices, true effective stats, gear+durability,
 *      skills, 5e AC/Atk) -> work/live_units.json (~150ms + instant on edit).
 *   2. Polls & executes live Creative Mode commands from work/unit_commands.txt
 *      every ~20ms (MOVE, CURSOR, DELETE, HEAL, FLATTEN, RESET1V1, APPLY).
 *   3. Leaves Awakening's 3DS screens, Top UI (Fight/Wait), 3D cursor, grid,
 *      and native bottom screen 100% untouched!
 */
extern void __orig_f_00175E24(Context *ctx);

#define FE_UNIT_POOL_PTR_ADDR 0x004D1104u
#define FE_MAP_INFO_PTR_ADDR  0x004D1120u
#define FE_PERSON_STRIDE      0x238u
#define FE_JOB_STRIDE         0x80u
#define FE_MAX_PERSONS        57u
#define FE_MAX_JOBS           83u

static long            g_last_export_ms     = 0;
static long            g_last_cmd_ms        = 0;
static long            g_last_cfg_ms        = 0;
static struct timespec g_last_cmd_mtim      = {0, 0};
static char            g_live_units_path[512] = "";
static char            g_unit_cmd_path[512]   = "";
static uint32_t        g_person_table_base  = 0;
static uint32_t        g_job_table_base     = 0;

static long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static bool readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages) return false;
    return ctx->read_pages[addr >> 12] != NULL &&
           ctx->read_pages[(addr + len - 1u) >> 12] != NULL;
}

static bool writable(Context *ctx, uint32_t addr, uint32_t len) {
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
    return readable(ctx, a, 1) ? mem_read8(ctx, a) : 0;
}

static uint16_t rd16(Context *ctx, uint32_t a) {
    return readable(ctx, a, 2) ? mem_read16(ctx, a) : 0;
}

static uint32_t rd32(Context *ctx, uint32_t a) {
    return readable(ctx, a, 4) ? mem_read32(ctx, a) : 0;
}

static float rdf32(Context *ctx, uint32_t a) {
    uint32_t bits = rd32(ctx, a);
    float f;
    memcpy(&f, &bits, 4);
    return f;
}

static void wr8(Context *ctx, uint32_t a, uint8_t v) {
    if (writable(ctx, a, 1)) mem_write8(ctx, a, v);
}

static void wr16(Context *ctx, uint32_t a, uint16_t v) {
    if (writable(ctx, a, 2)) mem_write16(ctx, a, v);
}

static void wr32(Context *ctx, uint32_t a, uint32_t v) {
    if (writable(ctx, a, 4)) mem_write32(ctx, a, v);
}

static void wrf32(Context *ctx, uint32_t a, float f) {
    uint32_t bits;
    memcpy(&bits, &f, 4);
    wr32(ctx, a, bits);
}

static void read_cstr(Context *ctx, uint32_t addr, char *buf, size_t maxlen) {
    if (!addr || maxlen == 0) { if (maxlen) buf[0] = '\0'; return; }
    size_t i = 0;
    for (; i + 1 < maxlen; ++i) {
        if (!readable(ctx, addr + (uint32_t)i, 1)) break;
        uint8_t c = mem_read8(ctx, addr + (uint32_t)i);
        buf[i] = (char)c;
        if (c == 0) return;
    }
    buf[i] = '\0';
}

static void init_bridge_paths(void) {
    if (g_live_units_path[0]) return;
    const char *lu = getenv("FE5E_LIVE_UNITS_FILE");
    if (lu && *lu) {
        strncpy(g_live_units_path, lu, sizeof(g_live_units_path) - 1);
    }
    const char *uc = getenv("FE5E_UNIT_CMD_FILE");
    if (uc && *uc) {
        strncpy(g_unit_cmd_path, uc, sizeof(g_unit_cmd_path) - 1);
    }
}

/* Auto-discover exact PersonData[0] and JobData[0] base addresses from live Player units */
static void discover_data_tables(Context *ctx) {
    if (g_person_table_base && g_job_table_base) return;
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (!pool_base) return;

    uint32_t u = rd32(ctx, pool_base);
    int guard = 0;
    while (u && guard++ < 64) {
        if (!g_person_table_base) {
            uint32_t pp = rd32(ctx, u + 0x64u);
            if (pp) {
                char pid[32];
                read_cstr(ctx, rd32(ctx, pp + 0x08u), pid, sizeof(pid));
                /* PID_プレイヤー男 (index 0) or PID_クロム (index 3) */
                if (strcmp(pid, "PID_\x83\x76\x83\x8c\x83\x43\x83\x84\x81\x5b\x92\x6a") == 0) {
                    g_person_table_base = pp;
                } else if (strcmp(pid, "PID_\x83\x4e\x83\x8d\x83\x80") == 0) {
                    g_person_table_base = pp - 3u * FE_PERSON_STRIDE;
                }
            }
        }
        if (!g_job_table_base) {
            uint32_t jp = rd32(ctx, u + 0x68u);
            if (jp) {
                char jid[32];
                read_cstr(ctx, rd32(ctx, jp + 0x08u), jid, sizeof(jid));
                /* JID_ロード男 (Lord M, index 0) */
                if (strcmp(jid, "JID_\x83\x8d\x81\x5b\x83\x68\x92\x6a") == 0) {
                    g_job_table_base = jp;
                }
            }
        }
        u = rd32(ctx, u + 0x0Cu);
    }

    if (g_person_table_base || g_job_table_base) {
        fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_UNIT,
            "Discovered live tables: PersonData[0]=0x%08X, JobData[0]=0x%08X",
            g_person_table_base, g_job_table_base);
    }
}

static int ptr_to_person_idx(uint32_t ptr) {
    if (!g_person_table_base || ptr < g_person_table_base) return -1;
    uint32_t diff = ptr - g_person_table_base;
    if ((diff % FE_PERSON_STRIDE) != 0) return -1;
    uint32_t idx = diff / FE_PERSON_STRIDE;
    return (idx < FE_MAX_PERSONS) ? (int)idx : -1;
}

static int ptr_to_job_idx(uint32_t ptr) {
    if (!g_job_table_base || ptr < g_job_table_base) return -1;
    uint32_t diff = ptr - g_job_table_base;
    if ((diff % FE_JOB_STRIDE) != 0) return -1;
    uint32_t idx = diff / FE_JOB_STRIDE;
    return (idx < FE_MAX_JOBS) ? (int)idx : -1;
}

int fe5e_job_ptr_to_idx(Context *ctx, uint32_t job_ptr) {
    if (!job_ptr) return -1;
    if (!g_job_table_base && ctx) {
        discover_data_tables(ctx);
    }
    return ptr_to_job_idx(job_ptr);
}

/* Compute true effective stats = JobData(+0x18..0x1F) + PersonData(+0x1C..0x23) + Unit(+0x84..0x8B) */
static void compute_effective_stats(Context *ctx, uint32_t u, int eff[8]) {
    uint32_t pp = rd32(ctx, u + 0x64u);
    uint32_t jp = rd32(ctx, u + 0x68u);
    for (int i = 0; i < 8; ++i) {
        int pb = pp ? (int)(int8_t)rd8(ctx, pp + 0x1Cu + (uint32_t)i) : 0;
        int jb = jp ? (int)(int8_t)rd8(ctx, jp + 0x18u + (uint32_t)i) : 0;
        int ud = (int)(int8_t)rd8(ctx, u + 0x84u + (uint32_t)i);
        int val = pb + jb + ud;
        if (val < 0) val = 0;
        if (val > 99) val = 99;
        eff[i] = val;
    }
}

static void set_unit_pos_and_actor(Context *ctx, uint32_t u, int x, int y, bool visible) {
    if (!u || !writable(ctx, u, 0xA0u)) return;
    wr8(ctx, u + 0x90u, (uint8_t)(int8_t)x);
    wr8(ctx, u + 0x91u, (uint8_t)(int8_t)y);
    uint32_t flags = rd32(ctx, u + 0x94u);
    if (visible) {
        flags &= ~(0x20u | 0x02u);
    } else {
        flags |= 0x20u;
    }
    wr32(ctx, u + 0x94u, flags);

    uint32_t actor = rd32(ctx, u + 0x7Cu);
    if (actor && writable(ctx, actor, 0x14u)) {
        if (visible) {
            wrf32(ctx, actor + 0x04u, (float)x + 0.5f);
            wrf32(ctx, actor + 0x08u, 0.0f);
            wrf32(ctx, actor + 0x0Cu, (float)y + 0.5f);
        } else {
            wrf32(ctx, actor + 0x04u, -50.0f);
            wrf32(ctx, actor + 0x08u, -50.0f);
            wrf32(ctx, actor + 0x0Cu, -50.0f);
        }
    }
}

static void move_map_cursor(Context *ctx, int tx, int ty) {
    uint32_t map_info = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (!map_info) return;
    uint32_t cursor = rd32(ctx, map_info + 0x18u);
    if (!cursor || !writable(ctx, cursor, 0x40u)) return;
    float fx = (float)tx + 0.5f;
    float fy = (float)ty + 0.5f;
    wrf32(ctx, cursor + 0x14u, fx);
    wrf32(ctx, cursor + 0x18u, fy);
    wrf32(ctx, cursor + 0x04u, fx);
    wrf32(ctx, cursor + 0x08u, fy);
    wr32(ctx, cursor + 0x38u, rd32(ctx, cursor + 0x38u) | 0x02u);
}

static void sync_map_unit_grid(Context *ctx) {
    uint32_t map_info  = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (!map_info || !pool_base) return;

    uint32_t grid0 = map_info + 0x52u;
    uint32_t grid1 = grid0 + 0x400u;
    if (!writable(ctx, grid0, 0x800u)) return;

    for (uint32_t i = 0; i < 0x800u; ++i) wr8(ctx, grid0 + i, 0);

    for (uint32_t faction = 0; faction < 3; ++faction) {
        uint32_t u = rd32(ctx, pool_base + faction * 0x0Cu);
        int guard = 0;
        while (u && guard++ < 128) {
            uint32_t flags = rd32(ctx, u + 0x94u);
            int8_t ux = (int8_t)rd8(ctx, u + 0x90u);
            int8_t uy = (int8_t)rd8(ctx, u + 0x91u);
            uint8_t slot_id = rd8(ctx, u + 0x8Cu);
            if ((flags & 0x20u) == 0 && ux >= 0 && ux < 32 && uy >= 0 && uy < 32 && slot_id != 0) {
                uint32_t idx = ((uint32_t)ux) | (((uint32_t)uy) << 5);
                wr8(ctx, grid0 + idx, slot_id);
                wr8(ctx, grid1 + idx, slot_id);
            }
            u = rd32(ctx, u + 0x0Cu);
        }
    }
}

static int count_visible_faction(Context *ctx, uint32_t faction) {
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (!pool_base || faction >= 3) return 0;
    int cnt = 0;
    uint32_t u = rd32(ctx, pool_base + faction * 0x0Cu);
    int guard = 0;
    while (u && guard++ < 128) {
        if ((rd32(ctx, u + 0x94u) & 0x20u) == 0) cnt++;
        u = rd32(ctx, u + 0x0Cu);
    }
    return cnt;
}

static int find_unit_faction(Context *ctx, uint32_t target_u) {
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (!pool_base || !target_u) return -1;
    for (int f = 0; f < 3; ++f) {
        uint32_t u = rd32(ctx, pool_base + (uint32_t)f * 0x0Cu);
        int guard = 0;
        while (u && guard++ < 128) {
            if (u == target_u) return f;
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    return -1;
}

static uint32_t find_unit_for_spawn(Context *ctx, uint32_t faction, uint32_t preferred_ptr) {
    if (preferred_ptr && writable(ctx, preferred_ptr, 0x100u)) {
        return preferred_ptr;
    }
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    if (!pool_base || faction >= 3) return 0;

    uint32_t u = rd32(ctx, pool_base + faction * 0x0Cu);
    uint32_t fallback = 0;
    int guard = 0;
    while (u && guard++ < 128) {
        if ((rd32(ctx, u + 0x94u) & 0x20u) != 0) return u;
        fallback = u;
        u = rd32(ctx, u + 0x0Cu);
    }
    return fallback;
}

/* Export live map state & units -> work/live_units.json */
static void export_live_units(Context *ctx) {
    if (!g_live_units_path[0]) return;
    uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
    uint32_t map_info  = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    if (!pool_base) return;

    int mw = 32, mh = 32, cx = -1, cy = -1;
    if (map_info) {
        uint32_t w = rd32(ctx, map_info + 0x1054u);
        uint32_t h = rd32(ctx, map_info + 0x1058u);
        if (w >= 6 && w <= 32) mw = (int)w;
        if (h >= 6 && h <= 32) mh = (int)h;
        uint32_t cursor = rd32(ctx, map_info + 0x18u);
        if (cursor && readable(ctx, cursor, 0x20u)) {
            cx = (int)rdf32(ctx, cursor + 0x14u);
            cy = (int)rdf32(ctx, cursor + 0x18u);
        }
    }

    char tmp_path[520];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", g_live_units_path);
    FILE *fp = fopen(tmp_path, "w");
    if (!fp) return;

    fprintf(fp, "{\"map_w\":%d,\"map_h\":%d,\"cursor_x\":%d,\"cursor_y\":%d,\"units\":[\n",
            mw, mh, cx, cy);
    bool first = true;
    for (uint32_t faction = 0; faction < 3; ++faction) {
        uint32_t u = rd32(ctx, pool_base + faction * 0x0Cu);
        int guard = 0;
        while (u && guard++ < 128) {
            uint32_t person_ptr = rd32(ctx, u + 0x64u);
            uint32_t job_ptr    = rd32(ctx, u + 0x68u);
            int person_idx      = ptr_to_person_idx(person_ptr);
            int job_idx         = ptr_to_job_idx(job_ptr);
            uint16_t person_id  = person_ptr ? rd16(ctx, person_ptr + 0x44u) : 0;
            uint16_t job_id     = job_ptr    ? rd16(ctx, job_ptr + 0x14u) : 0;

            int eff[8];
            compute_effective_stats(ctx, u, eff);
            uint8_t slot_id = rd8(ctx, u + 0x8Cu);
            uint8_t level   = rd8(ctx, u + 0x8Du);
            uint8_t hp_cur  = rd8(ctx, u + 0x8Fu);
            int8_t  ux      = (int8_t)rd8(ctx, u + 0x90u);
            int8_t  uy      = (int8_t)rd8(ctx, u + 0x91u);
            uint32_t flags  = rd32(ctx, u + 0x94u);

            uint16_t items[5];
            uint8_t  uses[5];
            int      equipped_slot = -1;
            for (int i = 0; i < 5; ++i) {
                uint32_t slot_addr = u + 0xA0u + (uint32_t)(i * 4);
                items[i] = rd16(ctx, slot_addr);
                uses[i]  = rd8(ctx, slot_addr + 2u);
                if (items[i] != 0 && (rd8(ctx, slot_addr + 3u) & 0x10u) != 0 && equipped_slot < 0) {
                    equipped_slot = i;
                }
            }
            uint16_t skills[5];
            for (int i = 0; i < 5; ++i) {
                skills[i] = rd16(ctx, u + 0xB4u + (uint32_t)(i * 2));
            }
            uint8_t wranks[6];
            for (int i = 0; i < 6; ++i) {
                wranks[i] = rd8(ctx, u + 0xBEu + (uint32_t)i);
            }

            Fe5eUnitSnapshot snap;
            memset(&snap, 0, sizeof(snap));
            snap.level = level;
            snap.class_id = (job_idx >= 0) ? (uint8_t)job_idx : 0u;
            snap.is_promoted = fe5e_job_is_promoted(snap.class_id) ? 1u : 0u;
            snap.hp_max = (uint8_t)eff[0];
            snap.hp_current = hp_cur;
            snap.fe_str = (uint8_t)eff[1]; snap.fe_mag = (uint8_t)eff[2];
            snap.fe_skl = (uint8_t)eff[3]; snap.fe_spd = (uint8_t)eff[4];
            snap.fe_lck = (uint8_t)eff[5]; snap.fe_def = (uint8_t)eff[6];
            snap.fe_res = (uint8_t)eff[7];
            int32_t ac = fe5e_compute_ac(&snap);
            int32_t atk_bonus = fe5e_compute_attack_bonus(&snap);

            if (!first) fputs(",\n", fp);
            first = false;
            fprintf(
                fp,
                "{\"ptr\":\"0x%08X\",\"faction\":%u,\"slot_id\":%u,"
                "\"person_idx\":%d,\"job_idx\":%d,\"person_id\":%u,\"job_id\":%u,"
                "\"level\":%u,\"hp\":%u,\"x\":%d,\"y\":%d,\"flags\":\"0x%08X\",\"visible\":%s,"
                "\"stats\":[%d,%d,%d,%d,%d,%d,%d,%d],"
                "\"items\":[%u,%u,%u,%u,%u],\"uses\":[%u,%u,%u,%u,%u],\"equipped_slot\":%d,"
                "\"skills\":[%u,%u,%u,%u,%u],"
                "\"wranks\":[%u,%u,%u,%u,%u,%u],"
                "\"fe5e_ac\":%d,\"fe5e_atk\":%d}",
                u, faction, slot_id, person_idx, job_idx, person_id, job_id,
                level, hp_cur, (int)ux, (int)uy, flags, ((flags & 0x20u) == 0) ? "true" : "false",
                eff[0], eff[1], eff[2], eff[3], eff[4], eff[5], eff[6], eff[7],
                items[0], items[1], items[2], items[3], items[4],
                uses[0], uses[1], uses[2], uses[3], uses[4], equipped_slot,
                skills[0], skills[1], skills[2], skills[3], skills[4],
                wranks[0], wranks[1], wranks[2], wranks[3], wranks[4], wranks[5],
                ac, atk_bonus
            );
            u = rd32(ctx, u + 0x0Cu);
        }
    }
    fputs("\n]}\n", fp);
    fclose(fp);
    rename(tmp_path, g_live_units_path);
}

static void process_unit_commands(Context *ctx) {
    if (!g_unit_cmd_path[0]) return;
    /* Never replay Creative Mode debug commands during normal story play! */
    if (fe5e_debug_get()->boot_mode != FE5E_BOOT_PLAYGROUND) return;
    struct stat st;
    if (stat(g_unit_cmd_path, &st) != 0) return;
    if (g_last_cmd_mtim.tv_sec == 0 && g_last_cmd_mtim.tv_nsec == 0) {
        /* Skip any stale command file left over from a previous session on first tick */
        g_last_cmd_mtim = st.st_mtim;
        return;
    }
    if (st.st_mtim.tv_sec == g_last_cmd_mtim.tv_sec &&
        st.st_mtim.tv_nsec == g_last_cmd_mtim.tv_nsec) {
        return;
    }
    g_last_cmd_mtim = st.st_mtim;

    FILE *fp = fopen(g_unit_cmd_path, "r");
    if (!fp) return;

    bool changed = false;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;

        unsigned int ptr_u = 0;
        int x = 0, y = 0;

        if (strncmp(line, "MOVE ", 5) == 0 && sscanf(line + 5, "%x %d %d", &ptr_u, &x, &y) == 3) {
            uint32_t u = (uint32_t)ptr_u;
            if (u && writable(ctx, u, 0xA0u) && x >= 0 && x < 32 && y >= 0 && y < 32) {
                set_unit_pos_and_actor(ctx, u, x, y, true);
                move_map_cursor(ctx, x, y);
                changed = true;
            }
            continue;
        }
        if (strncmp(line, "CURSOR ", 7) == 0 && sscanf(line + 7, "%d %d", &x, &y) == 2) {
            if (x >= 0 && x < 32 && y >= 0 && y < 32) {
                move_map_cursor(ctx, x, y);
                changed = true;
            }
            continue;
        }
        if (strncmp(line, "DELETE ", 7) == 0 && sscanf(line + 7, "%x", &ptr_u) == 1) {
            uint32_t u = (uint32_t)ptr_u;
            int fac = find_unit_faction(ctx, u);
            if (fac >= 0) {
                if ((fac == 0 || fac == 1) && count_visible_faction(ctx, (uint32_t)fac) <= 1) {
                    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_UNIT,
                        "Skipped DELETE on last remaining unit in faction %d (prevents instant Rout)", fac);
                } else {
                    set_unit_pos_and_actor(ctx, u, 0, 0, false);
                    changed = true;
                    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_UNIT, "Creative DELETE stowed unit 0x%08X", u);
                }
            }
            continue;
        }
        if (strncmp(line, "HEAL ", 5) == 0 && sscanf(line + 5, "%x", &ptr_u) == 1) {
            uint32_t pool_base = rd32(ctx, FE_UNIT_POOL_PTR_ADDR);
            if (ptr_u == 0 && pool_base) {
                for (uint32_t f = 0; f < 3; ++f) {
                    uint32_t u = rd32(ctx, pool_base + f * 0x0Cu);
                    int g = 0;
                    while (u && g++ < 128) {
                        uint32_t fl = rd32(ctx, u + 0x94u);
                        if ((fl & 0x20u) == 0) {
                            int eff[8];
                            compute_effective_stats(ctx, u, eff);
                            wr8(ctx, u + 0x8Fu, (uint8_t)(eff[0] > 0 ? eff[0] : 20));
                            wr32(ctx, u + 0x94u, fl & ~0x01u);
                        }
                        u = rd32(ctx, u + 0x0Cu);
                    }
                }
                changed = true;
            } else if (ptr_u && writable(ctx, ptr_u, 0xA0u)) {
                int eff[8];
                compute_effective_stats(ctx, ptr_u, eff);
                wr8(ctx, ptr_u + 0x8Fu, (uint8_t)(eff[0] > 0 ? eff[0] : 20));
                wr32(ctx, ptr_u + 0x94u, rd32(ctx, ptr_u + 0x94u) & ~0x01u);
                changed = true;
            }
            continue;
        }
        if (strncmp(line, "FLATTEN", 7) == 0) {
            fe5e_flatten_map_terrain(ctx);
            changed = true;
            continue;
        }
        if (strncmp(line, "RESET1V1", 8) == 0) {
            fe5e_clear_map_to_sandbox(ctx);
            changed = true;
            continue;
        }
        int eq_slot_cmd = -1;
        if (strncmp(line, "EQUIP ", 6) == 0 && sscanf(line + 6, "%x %d", &ptr_u, &eq_slot_cmd) == 2) {
            uint32_t u = (uint32_t)ptr_u;
            if (u && writable(ctx, u + 0xA0u, 20u)) {
                for (int i = 0; i < 5; ++i) {
                    uint32_t slot = u + 0xA0u + (uint32_t)(i * 4);
                    uint16_t iid  = rd16(ctx, slot);
                    uint8_t  fl   = (uint8_t)(rd8(ctx, slot + 3u) & ~0x10u);
                    if (iid != 0 && i == eq_slot_cmd) {
                        fl |= 0x10u; /* Awakening UnitItem equipped bit (verified at f_002F226C) */
                    }
                    wr8(ctx, slot + 3u, fl);
                }
                changed = true;
                fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_UNIT,
                    "Creative EQUIP -> Unit=0x%08X slot=%d", u, eq_slot_cmd);
            }
            continue;
        }

        /*
         * Full Character Creator APPLY command:
         *   APPLY ptr faction person_idx job_idx lv hp s0..s7 x y it0..4 u0..4 sk0..4 [wr0..5 [equip_slot]]
         */
        unsigned int faction = 0, lv = 1, hp = 20;
        int person_idx = -1, job_idx = -1, equip_slot = 0;
        int s[8] = {0};
        unsigned int it[5] = {0}, us[5] = {0}, sk[5] = {0};
        unsigned int wr[6] = {91, 91, 91, 91, 91, 91};
        int parsed = sscanf(
            line,
            "APPLY %x %u %d %d %u %u %d %d %d %d %d %d %d %d %d %d "
            "%u %u %u %u %u %u %u %u %u %u %u %u %u %u %u "
            "%u %u %u %u %u %u %d",
            &ptr_u, &faction, &person_idx, &job_idx, &lv, &hp,
            &s[0], &s[1], &s[2], &s[3], &s[4], &s[5], &s[6], &s[7],
            &x, &y,
            &it[0], &it[1], &it[2], &it[3], &it[4],
            &us[0], &us[1], &us[2], &us[3], &us[4],
            &sk[0], &sk[1], &sk[2], &sk[3], &sk[4],
            &wr[0], &wr[1], &wr[2], &wr[3], &wr[4], &wr[5],
            &equip_slot
        );
        if (parsed == 31 || parsed == 37 || parsed == 38) {
            if (parsed < 38) {
                /* Legacy callers without explicit equip_slot: auto-equip first non-empty item */
                equip_slot = -1;
                for (int i = 0; i < 5; ++i) {
                    if (it[i] != 0) { equip_slot = i; break; }
                }
            }
            uint32_t u = find_unit_for_spawn(ctx, faction, (uint32_t)ptr_u);
            if (!u) {
                fe5e_log_cat(FE5E_LVL_ERROR, FE5E_CAT_UNIT,
                    "APPLY failed: no unit slot available for faction %u", faction);
                continue;
            }

            /* Optionally swap live PersonData* (character/portrait) and JobData* (class) */
            if (person_idx >= 0 && (uint32_t)person_idx < FE_MAX_PERSONS && g_person_table_base) {
                uint32_t new_pp = g_person_table_base + (uint32_t)person_idx * FE_PERSON_STRIDE;
                if (readable(ctx, new_pp, FE_PERSON_STRIDE)) {
                    wr32(ctx, u + 0x64u, new_pp);
                }
            }
            if (job_idx >= 0 && (uint32_t)job_idx < FE_MAX_JOBS && g_job_table_base) {
                uint32_t new_jp = g_job_table_base + (uint32_t)job_idx * FE_JOB_STRIDE;
                if (readable(ctx, new_jp, FE_JOB_STRIDE)) {
                    wr32(ctx, u + 0x68u, new_jp);
                }
            }

            /* Compute exact stat deltas so effective stats match target sliders to the integer! */
            uint32_t pp = rd32(ctx, u + 0x64u);
            uint32_t jp = rd32(ctx, u + 0x68u);
            for (int i = 0; i < 8; ++i) {
                int pb = pp ? (int)(int8_t)rd8(ctx, pp + 0x1Cu + (uint32_t)i) : 0;
                int jb = jp ? (int)(int8_t)rd8(ctx, jp + 0x18u + (uint32_t)i) : 0;
                int delta = s[i] - pb - jb;
                if (delta < -127) delta = -127;
                if (delta > 127)  delta = 127;
                wr8(ctx, u + 0x84u + (uint32_t)i, (uint8_t)(int8_t)delta);
            }

            wr8(ctx, u + 0x8Du, (uint8_t)lv);
            wr8(ctx, u + 0x8Fu, (uint8_t)hp);
            if (x >= 0 && x < 32 && y >= 0 && y < 32) {
                set_unit_pos_and_actor(ctx, u, x, y, true);
                move_map_cursor(ctx, x, y);
            } else {
                wr32(ctx, u + 0x94u, rd32(ctx, u + 0x94u) & ~(0x20u | 0x02u));
            }

            for (int i = 0; i < 5; ++i) {
                wr16(ctx, u + 0xB4u + (uint32_t)(i * 2), (uint16_t)sk[i]);
                if (sk[i] != 0 && sk[i] < 256) {
                    uint32_t b_addr = u + 0x1Fu + (sk[i] >> 3);
                    wr8(ctx, b_addr, (uint8_t)(rd8(ctx, b_addr) | (1u << (sk[i] & 7u))));
                }
            }
            for (int i = 0; i < 5; ++i) {
                uint32_t slot = u + 0xA0u + (uint32_t)(i * 4);
                wr16(ctx, slot, (uint16_t)it[i]);
                wr8(ctx, slot + 2u, it[i] ? (uint8_t)us[i] : 0u);
                /* Set Awakening's native equipped bit (0x10 at Unit+0xA3+i*4, verified at f_002F226C) */
                wr8(ctx, slot + 3u, (it[i] != 0 && i == equip_slot) ? 0x10u : 0u);
            }
            /* Weapon proficiency ranks (Sword, Lance, Axe, Bow, Tome, Staff) at Unit+0xBE..+0xC3 */
            if (parsed >= 37) {
                for (int i = 0; i < 6; ++i) {
                    uint8_t wv = (wr[i] > 255u) ? 255u : (uint8_t)wr[i];
                    wr8(ctx, u + 0xBEu + (uint32_t)i, wv);
                }
            }

            changed = true;
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_UNIT,
                "Creative APPLY -> Unit=0x%08X fac=%u pidx=%d jidx=%d @ (%d,%d) Lv%u HP%u/%d Stats=[%d,%d,%d,%d,%d,%d,%d]",
                u, faction, person_idx, job_idx, x, y, lv, hp, s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7]
            );
            fe5e_trace_json(
                FE5E_CAT_UNIT, "unit_apply",
                "\"unit\":\"0x%08X\",\"faction\":%u,\"person_idx\":%d,\"job_idx\":%d,\"x\":%d,\"y\":%d,\"lv\":%u,\"hp\":%u",
                u, faction, person_idx, job_idx, x, y, lv, hp
            );
        }
    }
    fclose(fp);

    if (changed) {
        sync_map_unit_grid(ctx);
        fe5e_initiative_resync_live(ctx);
        export_live_units(ctx);
    }
}

void f_00175E24(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x00175E24u);
    if (is_entry) {
        init_bridge_paths();
        discover_data_tables(ctx);
        fe5e_sandbox_on_first_map_frame(ctx);
        long ms = now_ms();
        if (ms - g_last_cmd_ms >= 20) {
            g_last_cmd_ms = ms;
            process_unit_commands(ctx);
        }
        if (ms - g_last_cfg_ms >= 120) {
            g_last_cfg_ms = ms;
            fe5e_debug_poll();
            fe5e_apply_bgm_mute(ctx);
        }
        if (ms - g_last_export_ms >= 150) {
            g_last_export_ms = ms;
            export_live_units(ctx);
        }
    }
    __orig_f_00175E24(ctx);
}
