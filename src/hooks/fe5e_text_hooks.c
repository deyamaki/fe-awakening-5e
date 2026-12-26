#include "recomp.h"
#include "fe5e_debug.h"
#include "fe5e_rules.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern void __orig_f_00303060(Context *ctx); /* Mess::Find(const char *key) -> const uint16_t* */
extern void f_0031521C(Context *ctx);        /* Global heap allocator: void* Alloc(uint32_t size) */
extern int  fe5e_status_tooltip_slot_for_key(const char *key);
extern bool fe5e_format_status_tooltip_slot(Context *ctx, int slot_id, char *out, uint32_t out_sz);

/*
 * Permanent guest UTF-16LE string pool:
 *   Slots 0..19  = dedicated fixed slots for Bottom-Screen Unit Stat Sheet tooltips
 *                  (0=Atk, 1=Bns/Hit, 2=Crit, 3=AC/Avo, 4=Mov, 5..11=Str/Mag/Skl/Spd/Lck/Def/Res,
 *                   12..17=Sword/Lance/Axe/Bow/Tome/Staff Weapon Proficiency '+' mastery tooltips)
 *                  — NEVER overwritten by item text!
 *   Slots 20..67 = 48-slot rotating ring buffer for weapon/potion descriptions (MIID_H_*).
 */
#define FE5E_TEXT_RESERVED_SLOTS 20u
#define FE5E_TEXT_RING_SLOTS     48u
#define FE5E_TEXT_SLOTS          (FE5E_TEXT_RESERVED_SLOTS + FE5E_TEXT_RING_SLOTS)
#define FE5E_TEXT_SLOT_BYTES     256u
#define FE5E_TEXT_POOL_BYTES     (FE5E_TEXT_SLOTS * FE5E_TEXT_SLOT_BYTES)

static uint32_t g_text_pool_addr = 0u;
static uint32_t g_text_slot_idx  = 0u;
static char     g_last_fixed_text[FE5E_TEXT_RESERVED_SLOTS][128];

static bool text_readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages || len == 0u) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    return ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static bool text_writable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x004B6000u || !ctx || len == 0u || (addr + len - 1u) < addr) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    if (ctx->write_pages && ctx->write_pages[p0] != NULL && ctx->write_pages[p1] != NULL) {
        return true;
    }
    return ctx->read_pages && ctx->host != NULL &&
           ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static uint32_t ensure_guest_text_pool(Context *ctx) {
    if (g_text_pool_addr != 0u && text_writable(ctx, g_text_pool_addr, FE5E_TEXT_POOL_BYTES)) {
        return g_text_pool_addr;
    }

    /* Save full caller register/VFP/budget state and allocate permanent 8KB guest ring buffer once */
    uint32_t sr0 = ctx->r[0], sr1 = ctx->r[1], sr2 = ctx->r[2], sr3 = ctx->r[3];
    uint32_t sr12 = ctx->r[12], sr13 = ctx->r[13], sr14 = ctx->r[14], sr15 = ctx->r[15];
    uint32_t svfp[16];
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v;
    int32_t saved_budget = ctx->budget;
    uint32_t saved_exit  = ctx->exit;

    ctx->budget = 200000;
    ctx->exit   = EXIT_NONE;
    ctx->r[0]   = FE5E_TEXT_POOL_BYTES;
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x0031521Cu;
    f_0031521C(ctx);
    uint32_t ptr = ctx->r[0];

    ctx->r[0] = sr0; ctx->r[1] = sr1; ctx->r[2] = sr2; ctx->r[3] = sr3;
    ctx->r[12] = sr12; ctx->r[13] = sr13; ctx->r[14] = sr14; ctx->r[15] = sr15;
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv;
    ctx->budget = saved_budget;
    ctx->exit   = saved_exit;

    if (ptr >= 0x00100000u && text_writable(ctx, ptr, FE5E_TEXT_POOL_BYTES)) {
        g_text_pool_addr = ptr;
    }
    return g_text_pool_addr;
}

static void write_utf16_into_slot(Context *ctx, uint32_t slot_addr, const char *desc) {
    size_t n = strlen(desc);
    if (n > 125u) n = 125u;
    for (size_t i = 0; i < n; ++i) {
        mem_write16(ctx, slot_addr + (uint32_t)(i * 2u), (uint16_t)(uint8_t)desc[i]);
    }
    mem_write16(ctx, slot_addr + (uint32_t)(n * 2u), 0u);
}

static bool write_utf16_ring_and_return(Context *ctx, const char *desc) {
    uint32_t pool = ensure_guest_text_pool(ctx);
    if (pool == 0u) return false;
    uint32_t slot_idx = FE5E_TEXT_RESERVED_SLOTS + (g_text_slot_idx % FE5E_TEXT_RING_SLOTS);
    g_text_slot_idx++;
    uint32_t slot = pool + slot_idx * FE5E_TEXT_SLOT_BYTES;
    write_utf16_into_slot(ctx, slot, desc);
    ctx->r[0]  = slot;
    ctx->r[15] = ctx->r[14]; /* Emulate ARM bx lr cleanly */
    return true;
}

static bool write_utf16_fixed_and_return(Context *ctx, int fixed_slot, const char *desc) {
    if (fixed_slot < 0 || (uint32_t)fixed_slot >= FE5E_TEXT_RESERVED_SLOTS) return false;
    uint32_t pool = ensure_guest_text_pool(ctx);
    if (pool == 0u) return false;
    uint32_t slot = pool + (uint32_t)fixed_slot * FE5E_TEXT_SLOT_BYTES;
    write_utf16_into_slot(ctx, slot, desc);
    snprintf(g_last_fixed_text[fixed_slot], sizeof(g_last_fixed_text[fixed_slot]), "%s", desc);
    ctx->r[0]  = slot;
    ctx->r[15] = ctx->r[14]; /* Emulate ARM bx lr cleanly */
    return true;
}

/*
 * Live-refresh fixed bottom-screen Unit Stat Sheet tooltip slots (0..4) in-place whenever
 * f_001F1428 renders a unit (Player, Ally, or Enemy). Because Awakening's f_002B7890 stores
 * the returned UTF-16 pointer in widget[6] once on unit-hover, updating these fixed buffers
 * in-place guarantees every tap shows the exact live unit's stats with zero stale data!
 */
void fe5e_text_refresh_status_tooltips(Context *ctx) {
    if (!ctx || g_text_pool_addr == 0u) return;
    if (!text_writable(ctx, g_text_pool_addr, FE5E_TEXT_RESERVED_SLOTS * FE5E_TEXT_SLOT_BYTES)) return;
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_5e_item_text || !cfg->enable_5e_forecast_ui) return;

    char desc[124];
    static const int live_slots[] = { 0, 1, 2, 3, 4, 12, 13, 14, 15, 16, 17 };
    for (size_t i = 0; i < sizeof(live_slots) / sizeof(live_slots[0]); ++i) {
        int s = live_slots[i];
        if (fe5e_format_status_tooltip_slot(ctx, s, desc, sizeof(desc))) {
            if (strcmp(g_last_fixed_text[s], desc) != 0) {
                uint32_t slot = g_text_pool_addr + (uint32_t)s * FE5E_TEXT_SLOT_BYTES;
                write_utf16_into_slot(ctx, slot, desc);
                snprintf(g_last_fixed_text[s], sizeof(g_last_fixed_text[s]), "%s", desc);
            }
        }
    }
}

/*
 * Exact 5e descriptions for continuous Ring Aura skills (1.50u = 2.25m, 3.50u = 5.25m)
 * and Movement skills (1.5m/tile). Verified Shift-JIS MRSID_H_* keys from GameData.bin.lz.
 */
static const char *lookup_5e_skill_help(const char *key) {
    if (!key) return NULL;
    if (strcmp(key, "MRSID_H_\225\373\220\167") == 0)                 /* Solidarity */
        return "Allies within 2.25m gain +1 AC and\nCrit Range +1 (+5% Crit).";
    if (strcmp(key, "MRSID_H_\203\112\203\212\203\130\203\175") == 0) /* Charm */
        return "Allies within 5.25m gain +1 Attack\nRoll and +1 AC.";
    if (strcmp(key, "MRSID_H_\220\133\221\213\202\314\227\337\217\354") == 0) /* Demoiselle */
        return "Allies within 5.25m gain +1 AC.";
    if (strcmp(key, "MRSID_H_\216\364\202\242") == 0)                 /* Hex */
        return "Enemies within 2.25m suffer -2 AC.";
    if (strcmp(key, "MRSID_H_\220\324\202\314\216\364\202\242") == 0) /* Anathema */
        return "Enemies within 5.25m suffer -1 AC.";
    if (strcmp(key, "MRSID_H_\222\120\213\122\213\354\202\257") == 0) /* Tantivy */
        return "When no allies are within 5.25m,\ngain +1 Attack Roll and +1 AC.";
    if (strcmp(key, "MRSID_H_\217\127\222\206") == 0)                 /* Focus */
        return "When no allies are within 5.25m,\ngain Crit Range +1 (+5% Crit).";
    if (strcmp(key, "MRSID_H_\210\332\223\256\201\173\202\120") == 0) /* Movement +1 */
        return "Increases Max Move by +1.5m.";
    if (strcmp(key, "MRSID_H_\211\136\202\321\216\350") == 0)         /* Deliverer */
        return "Increases Max Move by +3.0m while\nPaired Up.";
    if (strcmp(key, "MRSID_H_\210\332\223\256\202\314\213\251\202\321") == 0) /* Rally Movement */
        return "Rally (Bonus): Allies within 4.5m\ngain +1.5m Move for 1 turn.";

    /* 25 Combat Passive Skills (5e bounded rules) */
    if (strcmp(key, "MRSID_H_\226\275\222\206\201\173\202\121\202\117") == 0) /* Hit Rate +20 */
        return "+2 Attack Roll.";
    if (strcmp(key, "MRSID_H_\211\361\224\360\201\173\202\120\202\117") == 0) /* Avoid +10 */
        return "+1 Armor Class (AC).";
    if (strcmp(key, "MRSID_H_\203\157\203\103\203\111\203\212\203\131\203\200\201\105\212\357\220\224") == 0) /* Odd Rhythm */
        return "+1 Attack Roll and +1 AC on\nOdd-numbered rounds.";
    if (strcmp(key, "MRSID_H_\203\157\203\103\203\111\203\212\203\131\203\200\201\105\213\364\220\224") == 0) /* Even Rhythm */
        return "+1 Attack Roll and +1 AC on\nEven-numbered rounds.";
    if (strcmp(key, "MRSID_H_\203\172\203\142\203\147\203\130\203\136\201\133\203\147") == 0) /* Quick Burn */
        return "+2 Attack Roll & AC (Rounds 1-4),\n+1 Attack Roll & AC (Rounds 5-8).";
    if (strcmp(key, "MRSID_H_\203\130\203\215\201\133\203\130\203\136\201\133\203\147") == 0) /* Slow Burn */
        return "+1 Attack Roll & AC (Rounds 5-8),\n+2 Attack Roll & AC (Round 9+).";
    if (strcmp(key, "MRSID_H_\203\211\203\142\203\114\201\133\202\126") == 0) /* Lucky Seven */
        return "+2 Attack Roll and +2 AC during\nRounds 1-7.";
    if (strcmp(key, "MRSID_H_\210\352\224\255\211\256") == 0) /* Gamble */
        return "-2 Attack Roll, +1d6 Damage\n(+2d6 on Crit).";
    if (strcmp(key, "MRSID_H_\211\256\212\117\220\355\223\254") == 0) /* Outdoor Fighter */
        return "+1 Attack Roll and +1 AC when\nfighting on outdoor maps.";
    if (strcmp(key, "MRSID_H_\211\256\223\340\220\355\223\254") == 0) /* Indoor Fighter */
        return "+1 Attack Roll and +1 AC when\nfighting on indoor maps.";
    if (strcmp(key, "MRSID_H_\224\115\202\242\220\123") == 0) /* Zeal */
        return "Crit Range +1 (+5% Crit).";
    if (strcmp(key, "MRSID_H_\223\173\202\350") == 0) /* Wrath */
        return "When HP is 50% or below,\nCrit Range +1 (+5% Crit).";
    if (strcmp(key, "MRSID_H_\220\346\202\314\220\346") == 0) /* Prescience */
        return "+1 Attack Roll and +1 AC when\ninitiating combat.";
    if (strcmp(key, "MRSID_H_\214\343\202\314\220\346") == 0) /* Patience */
        return "+1 Attack Roll and +1 AC when\ndefending against an attack.";
    if (strcmp(key, "MRSID_H_\211\272\231\216\217\343") == 0) /* Underdog */
        return "+1 Attack Roll and +1 AC against\nhigher-level foes.";
    if (strcmp(key, "MRSID_H_\214\225\202\314\222\102\220\154") == 0) /* Swordfaire */
        return "+2 Damage when wielding a Sword.";
    if (strcmp(key, "MRSID_H_\221\204\202\314\222\102\220\154") == 0) /* Lancefaire */
        return "+2 Damage when wielding a Lance.";
    if (strcmp(key, "MRSID_H_\225\200\202\314\222\102\220\154") == 0) /* Axefaire */
        return "+2 Damage when wielding an Axe.";
    if (strcmp(key, "MRSID_H_\213\174\202\314\222\102\220\154") == 0) /* Bowfaire */
        return "+2 Damage when wielding a Bow.";
    if (strcmp(key, "MRSID_H_\226\202\202\314\222\102\220\154") == 0) /* Tomefaire */
        return "+2 Damage when wielding a Tome.";
    if (strcmp(key, "MRSID_H_\214\225\216\105\202\265") == 0) /* Swordbreaker */
        return "Advantage vs. Sword foes; Sword\nfoes have Disadvantage vs. you.";
    if (strcmp(key, "MRSID_H_\221\204\216\105\202\265") == 0) /* Lancebreaker */
        return "Advantage vs. Lance foes; Lance\nfoes have Disadvantage vs. you.";
    if (strcmp(key, "MRSID_H_\225\200\216\105\202\265") == 0) /* Axebreaker */
        return "Advantage vs. Axe foes; Axe foes\nhave Disadvantage vs. you.";
    if (strcmp(key, "MRSID_H_\213\174\216\105\202\265") == 0) /* Bowbreaker */
        return "Advantage vs. Bow foes; Bow foes\nhave Disadvantage vs. you.";
    if (strcmp(key, "MRSID_H_\226\202\216\105\202\265") == 0) /* Tomebreaker */
        return "Advantage vs. Tome foes; Tome\nfoes have Disadvantage vs. you.";
    return NULL;
}

static bool match_ci_prefix(const char *s, const char *word, size_t *out_len) {
    size_t i = 0;
    while (word[i] != '\0') {
        char a = s[i];
        char b = word[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (a != b) return false;
        i++;
    }
    /* Ensure whole-word boundary (not inside a longer word) */
    char next = s[i];
    if ((next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z')) return false;
    *out_len = i;
    return true;
}

/*
 * Dynamic meter-unit filter for remaining vanilla MRSID_H_* skill descriptions (Rallies,
 * Relief, Bond, etc.): converts "<N> tile(s)" or "<N> space(s)" -> "%.1fm" (N * 1.5m).
 */
static bool rewrite_tiles_to_meters_utf16(Context *ctx, uint32_t utf16_ptr, char *out, size_t out_sz) {
    if (!ctx || utf16_ptr < 0x00100000u || !out || out_sz < 32u) return false;
    char src[124];
    size_t slen = 0;
    while (slen < sizeof(src) - 1u && text_readable(ctx, utf16_ptr + (uint32_t)(slen * 2u), 2u)) {
        uint16_t ch = mem_read16(ctx, utf16_ptr + (uint32_t)(slen * 2u));
        if (ch == 0u) break;
        if (ch > 0x7Fu) return false; /* Leave non-ASCII/control strings untouched */
        src[slen++] = (char)ch;
    }
    src[slen] = '\0';
    if (slen == 0u) return false;

    bool changed = false;
    size_t i = 0, o = 0;
    while (i < slen && o + 1u < out_sz) {
        if (src[i] >= '1' && src[i] <= '9') {
            size_t j = i;
            int val = 0;
            while (j < slen && src[j] >= '0' && src[j] <= '9' && val < 99) {
                val = val * 10 + (src[j] - '0');
                j++;
            }
            if (j < slen && src[j] == ' ') {
                size_t wlen = 0;
                const char *rest = &src[j + 1u];
                if (match_ci_prefix(rest, "tiles", &wlen) ||
                    match_ci_prefix(rest, "tile", &wlen) ||
                    match_ci_prefix(rest, "spaces", &wlen) ||
                    match_ci_prefix(rest, "space", &wlen)) {
                    int written = snprintf(out + o, out_sz - o, "%.1fm", (float)val * 1.5f);
                    if (written > 0 && o + (size_t)written < out_sz) {
                        o += (size_t)written;
                        i = j + 1u + wlen;
                        changed = true;
                        continue;
                    }
                }
            }
        }
        out[o++] = src[i++];
    }
    out[o] = '\0';
    return changed;
}

/*
 * Slice 1.7 Hook: f_00303060 — Mess::Find(const char *key) -> const uint16_t *utf16
 *
 * Intercepts BOTH f_00300A10 (Mess::Get — 1400 callers, including MID_H_INFO_* stat tooltips
 * and MRSID_H_* skill descriptions) AND direct callers like f_002B3F04 (ItemData::GetHelp)!
 */
void f_00303060(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x00303060u);
    bool filter_skill_meters = false;

    if (is_entry) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t key_ptr = ctx->r[0];
        if (cfg->enable_5e_item_text && text_readable(ctx, key_ptr, 11u)) {
            uint8_t c0 = mem_read8(ctx, key_ptr + 0u);
            uint8_t c1 = mem_read8(ctx, key_ptr + 1u);
            if (c0 == 'M' && c1 == 'I') {
                bool is_item_help = (mem_read8(ctx, key_ptr + 2u) == 'I' &&
                                     mem_read8(ctx, key_ptr + 3u) == 'D' &&
                                     mem_read8(ctx, key_ptr + 4u) == '_' &&
                                     mem_read8(ctx, key_ptr + 5u) == 'H' &&
                                     mem_read8(ctx, key_ptr + 6u) == '_');
                bool is_stat_help = (!is_item_help &&
                                     mem_read8(ctx, key_ptr + 2u) == 'D' &&
                                     mem_read8(ctx, key_ptr + 3u) == '_' &&
                                     mem_read8(ctx, key_ptr + 4u) == 'H' &&
                                     mem_read8(ctx, key_ptr + 5u) == '_' &&
                                     mem_read8(ctx, key_ptr + 6u) == 'I' &&
                                     mem_read8(ctx, key_ptr + 7u) == 'N' &&
                                     mem_read8(ctx, key_ptr + 8u) == 'F' &&
                                     mem_read8(ctx, key_ptr + 9u) == 'O' &&
                                     mem_read8(ctx, key_ptr + 10u) == '_');
                if (is_item_help || is_stat_help) {
                    char key_buf[64];
                    uint32_t klen = 0u;
                    while (klen < sizeof(key_buf) - 1u && text_readable(ctx, key_ptr + klen, 1u)) {
                        uint8_t c = mem_read8(ctx, key_ptr + klen);
                        key_buf[klen] = (char)c;
                        if (c == 0u) break;
                        klen++;
                    }
                    key_buf[sizeof(key_buf) - 1u] = '\0';

                    char desc[124];
                    if (is_item_help) {
                        const Fe5eWeaponHelpKey *hk = fe5e_find_weapon_by_hkey(key_buf);
                        if (hk != NULL && fe5e_format_weapon_description(hk, desc, sizeof(desc))) {
                            if (write_utf16_ring_and_return(ctx, desc)) return;
                        } else if (fe5e_format_heal_description_by_hkey(key_buf, desc, sizeof(desc))) {
                            if (write_utf16_ring_and_return(ctx, desc)) return;
                        }
                    } else if (cfg->enable_5e_forecast_ui) {
                        int fslot = fe5e_status_tooltip_slot_for_key(key_buf);
                        if (fslot >= 0 && fe5e_format_status_tooltip_slot(ctx, fslot, desc, sizeof(desc))) {
                            if (write_utf16_fixed_and_return(ctx, fslot, desc)) return;
                        }
                    }
                }
            } else if (c0 == 'M' && c1 == 'R' && (cfg->enable_5e_item_text || cfg->enable_free_movement) &&
                       mem_read8(ctx, key_ptr + 2u) == 'S' &&
                       mem_read8(ctx, key_ptr + 3u) == 'I' &&
                       mem_read8(ctx, key_ptr + 4u) == 'D' &&
                       mem_read8(ctx, key_ptr + 5u) == '_' &&
                       mem_read8(ctx, key_ptr + 6u) == 'H' &&
                       mem_read8(ctx, key_ptr + 7u) == '_') {
                char key_buf[64];
                uint32_t klen = 0u;
                while (klen < sizeof(key_buf) - 1u && text_readable(ctx, key_ptr + klen, 1u)) {
                    uint8_t c = mem_read8(ctx, key_ptr + klen);
                    key_buf[klen] = (char)c;
                    if (c == 0u) break;
                    klen++;
                }
                key_buf[sizeof(key_buf) - 1u] = '\0';

                const char *skill_5e = lookup_5e_skill_help(key_buf);
                if (skill_5e != NULL) {
                    if (write_utf16_ring_and_return(ctx, skill_5e)) return;
                }
                if (cfg->enable_free_movement) {
                    filter_skill_meters = true;
                }
            }
        }
    }

    __orig_f_00303060(ctx);

    if (is_entry && filter_skill_meters && ctx->exit == EXIT_NONE && ctx->r[0] >= 0x00100000u) {
        char rewritten[124];
        if (rewrite_tiles_to_meters_utf16(ctx, ctx->r[0], rewritten, sizeof(rewritten))) {
            uint32_t pool = ensure_guest_text_pool(ctx);
            if (pool != 0u) {
                uint32_t slot_idx = FE5E_TEXT_RESERVED_SLOTS + (g_text_slot_idx % FE5E_TEXT_RING_SLOTS);
                g_text_slot_idx++;
                uint32_t slot = pool + slot_idx * FE5E_TEXT_SLOT_BYTES;
                write_utf16_into_slot(ctx, slot, rewritten);
                ctx->r[0] = slot;
            }
        }
    }
}
