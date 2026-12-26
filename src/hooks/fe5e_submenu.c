#include "fe5e_submenu.h"
#include "fe5e_log.h"

#include <math.h>
#include <string.h>
#include <time.h>

/* Verified Awakening Menu / 2D UI vtables, scripts & globals */
#define FE_VTABLE_MAP_SUB_MENU    0x0049F614u /* mapItemSubMenu::MapItemSubMenu */
#define FE_VTABLE_CMD_CHEER       0x004A01ACu /* mapUnitCommand::Cheer (reused for custom items) */
#define FE_PROC_SCRIPT_MENU       0x005078F8u /* Native Menu proc script */
#define FE_FINGER_TEX_GLOBAL_ADDR 0x004D5658u /* Global ptr -> +0x08 = UI finger cursor texture */
#define FE_FINGER_BOB_TABLE_ADDR  0x004D5688u /* 32-byte native finger bounce offset table */

/* Native Awakening helper functions */
extern void __orig_f_003D745C(Context *ctx); /* Menu::DrawFingerCursor(menu, x, y, anim_t) */
extern void __orig_f_003D73CC(Context *ctx); /* Menu::DrawWindow(menu, x, y, w, h) */
extern void __orig_f_002E1CF8(Context *ctx); /* MapMenu::Draw(menu) */
extern void __orig_f_003DFC08(Context *ctx); /* Menu::Draw(menu) */
extern void __orig_f_001F4290(Context *ctx); /* StatusScreen::TickHelp(ss) -> HelpManager at ss+0x13C */
extern void __orig_f_002DF200(Context *ctx); /* HelpManager::Draw(hm) */
extern bool fe5e_actions_is_pending_menu_restore(uint32_t menu_proc);
extern void recomp_call(Context *ctx);       /* Indirect guest call dispatcher */
extern void f_0031521C(Context *ctx); /* Heap::Alloc(size) -> void* */
extern void f_00313EDC(Context *ctx); /* MemZero(ptr, size) */
extern void f_002FFC28(Context *ctx); /* Menu::Ctor(menu) -> menu */
extern void f_003124C4(Context *ctx); /* Proc::CreateChild(proc, script, name, flags, parent) */
extern void __orig_f_0030071C(Context *ctx); /* Menu::InitItems(menu, item_arr) */
extern void f_002DD354(Context *ctx); /* MapUnitCommandItem::Ctor(obj) -> obj */
extern void f_001DB8D4(Context *ctx); /* MapUnitCommandItem::GetWidth(item) -> px */
extern void f_0030FCA8(Context *ctx); /* Proc::Break(proc) */

/* Native 2D sprite batch helpers (exact same sequence as f_002B00C8 DrawFingerCursor) */
extern void f_002F50E4(Context *ctx); /* G2D::PushState */
extern void f_002F501C(Context *ctx); /* G2D::BeginNewBatch */
extern void f_002F4FF0(Context *ctx); /* G2D::SetPass(3 = BOTTOM_2D_UI) */
extern void f_002F4FC8(Context *ctx); /* G2D::SetDepthTest(0 = OFF) */
extern void f_002F4F84(Context *ctx); /* G2D::SetBlend(mode, extra) */
extern void f_002F4F9C(Context *ctx); /* G2D::SetTexture(tex) */
extern void f_002EE944(Context *ctx); /* G2D::SetScissor(x, y, w, h) */
extern void f_002F4F4C(Context *ctx); /* G2D::CommitBatch */
extern void f_002FE75C(Context *ctx); /* G2D::DrawTexturedQuad(rgba_ptr, s0..s8) */
extern void f_002F4E70(Context *ctx); /* G2D::PopState */

/* Layout & animation tuning constants */
#define SUB_SCREEN_W          400
#define SUB_SCREEN_H          240
#define SUB_CONNECT_OFFSET_X   -9 /* Flush dropdown connection: overlaps 4px outer frame margins into 1 shared black border */
#define SUB_EDGE_MARGIN_X      40 /* Right cursor apex symmetry margin (right_limit = 360px) */
#define SUB_MIN_LEFT_X         14 /* Minimum left X for root menu when 3 menus cascade side-by-side */

#define SUB_OPEN_LEFT_MS      135.0f /* Smooth emerge+fade when ancestors stay in place */
#define SUB_SHIFT_PARENT_MS   175.0f /* Minimal right->left glide + fade dip duration */
#define SUB_SHIFT_SUB_DELAY   0.28f  /* Fraction of ancestor glide before submenu unfolds in */
#define SUB_SHIFT_TOTAL_MS    245.0f /* Total open choreography when shifting ancestors left */
#define SUB_CLOSE_RETURN_MS   180.0f /* Smooth return glide back right when pressing B */

typedef struct Fe5eSubMenuLayer {
    uint32_t             sub_menu;          /* Child MapItemSubMenu* */
    uint32_t             parent_menu;       /* Immediate owner Menu* (Main for L0, L0.sub for L1) */
    uint32_t             parent_item;       /* Clicked item* in parent_menu */
    uint32_t             clicked_item_obj;  /* Item* clicked in THIS layer (used if a deeper layer pushes on top) */

    int                  item_count;
    int                  initial_index;
    uint32_t             item_objs[FE5E_SUBMENU_MAX_ITEMS];
    bool                 item_enabled[FE5E_SUBMENU_MAX_ITEMS];
    uint32_t             str_name_addrs[FE5E_SUBMENU_MAX_ITEMS];
    uint32_t             str_help_addrs[FE5E_SUBMENU_MAX_ITEMS];
    Fe5eSubMenuDecideFn  on_decide;
    void                *user_data;
    uint32_t             decide_close_mask;

    /* Layout & animation choreography (relative push delta so stacked layers compose cleanly!) */
    bool                 shifted;           /* true if opening this layer pushed ancestors left */
    bool                 sub_first_tick;    /* true until this layer's first Menu::Tick runs */
    bool                 open_done;         /* true once this layer's open slide/fade animation completed */
    bool                 row_aligned;       /* true when submenu top row locked cleanly to parent row */
    int32_t              parent_orig_x;     /* Immediate parent X right before this layer opened */
    int32_t              root_orig_x;       /* Root menu X right before this layer opened */
    int32_t              push_target_dx;    /* Total horizontal push (<= 0) applied to all ancestors */
    int32_t              push_applied_dx;   /* Integer horizontal push applied so far to all ancestors */
    int32_t              sub_target_x;      /* Final settled X of this submenu */
    int32_t              sub_start_x;       /* Initial offset X of this submenu */
    int32_t              sub_cur_x;         /* Last applied integer X of this submenu */
    int32_t              sub_y;             /* Row-aligned Y of this submenu */
    int32_t              est_sw;            /* Estimated/exact pixel width of this submenu */
    float                sub_cursor_alpha;  /* 0..1 smooth fade-in on mirrored right cursor */
    int64_t              open_start_ms;
} Fe5eSubMenuLayer;

typedef struct Fe5eReturnAnim {
    bool     active;
    uint32_t wake_menu;       /* Menu that just regained focus (Main when L0 closed, L0.sub when L1 closed) */
    int      menu_count;      /* 1 (Main) or 2 (Main + L0.sub) */
    uint32_t menus[2];        /* All ancestor menus that glide back right together */
    int32_t  total_dx;        /* Positive horizontal return distance (-push_applied_dx) */
    int32_t  applied_dx;      /* Integer return delta applied so far */
    int64_t  start_ms;
} Fe5eReturnAnim;

static Fe5eSubMenuLayer g_stack[FE5E_SUBMENU_MAX_DEPTH];
static int              g_depth = 0;
static Fe5eReturnAnim   g_ret;
static uint32_t         g_deferred_break_menu = 0u;
static bool             g_breaking_deferred   = false;

/* Persistent guest heap pool: 6144B per layer * 2 layers = 12288B */
#define SUB_LAYER_SLICE_BYTES 6144u
#define SUB_POOL_SIZE         (SUB_LAYER_SLICE_BYTES * FE5E_SUBMENU_MAX_DEPTH)
static uint32_t g_sub_pool = 0u;

static uint32_t layer_arr_addr(int l)  { return g_sub_pool + (uint32_t)l * SUB_LAYER_SLICE_BYTES + 0u; }
static uint32_t layer_name_asc(int l)  { return g_sub_pool + (uint32_t)l * SUB_LAYER_SLICE_BYTES + 64u; }
static uint32_t layer_rgba_addr(int l) { return g_sub_pool + (uint32_t)l * SUB_LAYER_SLICE_BYTES + 96u; }
static uint32_t layer_str_base(int l)  { return g_sub_pool + (uint32_t)l * SUB_LAYER_SLICE_BYTES + 128u; }

static int64_t sub_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static bool sub_readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages || len == 0u) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    return ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static bool sub_writable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x004B6000u || !ctx || len == 0u || (addr + len - 1u) < addr) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    if (ctx->write_pages && ctx->write_pages[p0] != NULL && ctx->write_pages[p1] != NULL) {
        return true;
    }
    return ctx->read_pages && ctx->host != NULL &&
           ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static uint8_t sub_rd8(Context *ctx, uint32_t a) {
    return sub_readable(ctx, a, 1u) ? mem_read8(ctx, a) : 0u;
}
static uint32_t sub_rd32(Context *ctx, uint32_t a) {
    return sub_readable(ctx, a, 4u) ? mem_read32(ctx, a) : 0u;
}
static void sub_wr8(Context *ctx, uint32_t a, uint8_t v) {
    if (sub_writable(ctx, a, 1u)) mem_write8(ctx, a, v);
}
static void sub_wr32(Context *ctx, uint32_t a, uint32_t v) {
    if (sub_writable(ctx, a, 4u)) mem_write32(ctx, a, v);
}
static uint32_t sub_f2u(float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}
static float sub_u2f(uint32_t u) {
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void sub_write_ascii(Context *ctx, uint32_t addr, const char *s, uint32_t max_bytes) {
    if (!sub_writable(ctx, addr, max_bytes)) return;
    uint32_t i = 0u;
    if (s) {
        while (s[i] != '\0' && i + 1u < max_bytes) {
            mem_write8(ctx, addr + i, (uint8_t)s[i]);
            i++;
        }
    }
    mem_write8(ctx, addr + i, 0u);
}

static void sub_write_utf16(Context *ctx, uint32_t addr, const char *s, uint32_t max_chars) {
    if (!sub_writable(ctx, addr, max_chars * 2u)) return;
    uint32_t i = 0u;
    if (s) {
        while (s[i] != '\0' && i + 1u < max_chars) {
            mem_write16(ctx, addr + i * 2u, (uint16_t)(uint8_t)s[i]);
            i++;
        }
    }
    mem_write16(ctx, addr + i * 2u, 0u);
}

static uint32_t sub_call(
    Context *ctx, uint32_t addr, void (*fn)(Context *),
    uint32_t r0, uint32_t r1, uint32_t r2
) {
    uint32_t sr[16], svfp[16];
    memcpy(sr, ctx->r, sizeof(sr));
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v, sthumb = ctx->thumb;
    int32_t sb = ctx->budget;
    uint32_t se = ctx->exit;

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
    ctx->budget = sb;
    ctx->exit   = se;
    return ret;
}

static uint32_t sub_call5(
    Context *ctx, uint32_t addr, void (*fn)(Context *),
    uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t stack0
) {
    uint32_t sr[16], svfp[16];
    memcpy(sr, ctx->r, sizeof(sr));
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v, sthumb = ctx->thumb;
    int32_t sb = ctx->budget;
    uint32_t se = ctx->exit;

    ctx->r[13] -= 8u;
    sub_wr32(ctx, ctx->r[13], stack0);
    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->thumb  = 0u;
    ctx->r[0]   = r0;
    ctx->r[1]   = r1;
    ctx->r[2]   = r2;
    ctx->r[3]   = r3;
    ctx->r[14]  = 0u;
    ctx->r[15]  = addr;
    fn(ctx);
    uint32_t ret = ctx->r[0];

    memcpy(ctx->r, sr, sizeof(sr));
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv; ctx->thumb = sthumb;
    ctx->budget = sb;
    ctx->exit   = se;
    return ret;
}

static void sub_draw_textured_quad(
    Context *ctx, uint32_t rgba_ptr,
    float x, float y, float z, float w, float h,
    float u0, float v0, float u1, float v1
) {
    uint32_t sr[16], svfp[16];
    memcpy(sr, ctx->r, sizeof(sr));
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v, sthumb = ctx->thumb;
    int32_t sb = ctx->budget;
    uint32_t se = ctx->exit;

    ctx->budget = 500000;
    ctx->exit   = EXIT_NONE;
    ctx->thumb  = 0u;
    ctx->r[0]   = rgba_ptr;
    ctx->vfp[0] = sub_f2u(x);
    ctx->vfp[1] = sub_f2u(y);
    ctx->vfp[2] = sub_f2u(z);
    ctx->vfp[3] = sub_f2u(w);
    ctx->vfp[4] = sub_f2u(h);
    ctx->vfp[5] = sub_f2u(u0);
    ctx->vfp[6] = sub_f2u(v0);
    ctx->vfp[7] = sub_f2u(u1);
    ctx->vfp[8] = sub_f2u(v1);
    ctx->r[14]  = 0u;
    ctx->r[15]  = 0x002FE75Cu;
    f_002FE75C(ctx);

    memcpy(ctx->r, sr, sizeof(sr));
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv; ctx->thumb = sthumb;
    ctx->budget = sb;
    ctx->exit   = se;
}

static bool sub_ensure_pool(Context *ctx) {
    if (g_sub_pool >= 0x00100000u && sub_writable(ctx, g_sub_pool, SUB_POOL_SIZE)) {
        return true;
    }
    uint32_t buf = sub_call(ctx, 0x0031521Cu, f_0031521C, SUB_POOL_SIZE, 0u, 0u);
    if (buf < 0x00100000u || !sub_writable(ctx, buf, SUB_POOL_SIZE)) return false;
    g_sub_pool = buf;
    sub_write_ascii(ctx, layer_name_asc(0), "Fe5eSubMenu0", 32u);
    sub_write_ascii(ctx, layer_name_asc(1), "Fe5eSubMenu1", 32u);
    return true;
}

/* Smooth ease-out cubic: brisk launch, gentle classy deceleration into final position */
static float ease_out_cubic(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

/* Translate a live Awakening Menu (window box + all item rects + finger cursor) by (dx, dy) px */
static void menu_translate_xy(Context *ctx, uint32_t menu, int32_t dx, int32_t dy) {
    if (menu < 0x00100000u || (dx == 0 && dy == 0)) return;
    if (dx != 0) {
        int32_t cur_x = (int32_t)sub_rd32(ctx, menu + 0x58u);
        sub_wr32(ctx, menu + 0x58u, (uint32_t)(cur_x + dx));
    }
    if (dy != 0) {
        int32_t cur_y = (int32_t)sub_rd32(ctx, menu + 0x5Cu);
        sub_wr32(ctx, menu + 0x5Cu, (uint32_t)(cur_y + dy));
    }

    /* Shift every item's screen (X, Y) so labels & selection highlight move in lockstep with the frame */
    uint32_t items_ptr = sub_rd32(ctx, menu + 0x30u);
    int32_t  item_cnt  = (int32_t)sub_rd32(ctx, menu + 0x34u);
    if (items_ptr >= 0x00100000u && item_cnt > 0 && item_cnt <= 32) {
        for (int32_t i = 0; i < item_cnt; ++i) {
            uint32_t it = sub_rd32(ctx, items_ptr + (uint32_t)i * 4u);
            if (it >= 0x00100000u) {
                if (dx != 0) {
                    int32_t ix = (int32_t)sub_rd32(ctx, it + 0x10u);
                    sub_wr32(ctx, it + 0x10u, (uint32_t)(ix + dx));
                }
                if (dy != 0) {
                    int32_t iy = (int32_t)sub_rd32(ctx, it + 0x14u);
                    sub_wr32(ctx, it + 0x14u, (uint32_t)(iy + dy));
                }
            }
        }
    }

    /* Shift cached finger cursor (X, Y) so dimmed ancestor cursors move smoothly together */
    if (dx != 0) {
        int32_t cx = (int32_t)sub_rd32(ctx, menu + 0xF0u);
        sub_wr32(ctx, menu + 0xF0u, (uint32_t)(cx + dx));
    }
    if (dy != 0) {
        int32_t cy = (int32_t)sub_rd32(ctx, menu + 0xF4u);
        sub_wr32(ctx, menu + 0xF4u, (uint32_t)(cy + dy));
    }
}

static void menu_translate_x(Context *ctx, uint32_t menu, int32_t dx) {
    menu_translate_xy(ctx, menu, dx, 0);
}

/* Translate all ancestor menus of layer `layer_idx` horizontally by dx px in lockstep */
static void translate_ancestors_x(Context *ctx, int layer_idx, int32_t dx) {
    if (dx == 0 || layer_idx < 0 || layer_idx >= g_depth) return;
    /* Always shift root menu (g_stack[0].parent_menu) */
    menu_translate_x(ctx, g_stack[0].parent_menu, dx);
    /* For deeper layers (e.g. L1), also shift all intermediate submenus (L0.sub) */
    for (int k = 0; k < layer_idx; ++k) {
        menu_translate_x(ctx, g_stack[k].sub_menu, dx);
        g_stack[k].sub_cur_x    += dx;
        g_stack[k].sub_target_x += dx;
    }
}

/* Search active submenu stack top-down for item `obj` */
static bool find_item_in_stack(uint32_t obj, int *out_layer, int *out_idx) {
    if (g_depth <= 0 || obj < 0x00100000u) return false;
    for (int l = g_depth - 1; l >= 0; --l) {
        for (int i = 0; i < g_stack[l].item_count; ++i) {
            if (g_stack[l].item_objs[i] == obj) {
                if (out_layer) *out_layer = l;
                if (out_idx)   *out_idx   = i;
                return true;
            }
        }
    }
    return false;
}

/* Search all stack slots (including a just-popped closing layer) for text labels so a closing
 * submenu never falls back to the reused Cheer vtable's "Rally" string during its close frame!
 * Verifies obj's owner menu (+0x0C) == g_stack[l].sub_menu so heap-reused item addresses in a
 * brand-new MapUnitCommand can NEVER collide with a stale popped submenu item! */
static bool find_item_in_stack_for_text(Context *ctx, uint32_t obj, int *out_layer, int *out_idx) {
    if (!ctx || obj < 0x00100000u) return false;
    uint32_t owner_menu = sub_rd32(ctx, obj + 0x0Cu);
    for (int l = FE5E_SUBMENU_MAX_DEPTH - 1; l >= 0; --l) {
        if (g_stack[l].sub_menu < 0x00100000u) continue;
        if (owner_menu >= 0x00100000u && owner_menu != g_stack[l].sub_menu) continue;
        for (int i = 0; i < g_stack[l].item_count; ++i) {
            if (g_stack[l].item_objs[i] == obj) {
                if (out_layer) *out_layer = l;
                if (out_idx)   *out_idx   = i;
                return true;
            }
        }
    }
    return false;
}

static int find_layer_by_menu(uint32_t menu_proc) {
    if (g_depth <= 0 || menu_proc < 0x00100000u) return -1;
    for (int l = g_depth - 1; l >= 0; --l) {
        if (g_stack[l].sub_menu == menu_proc) return l;
    }
    return -1;
}

/* Compute minimal left-push delta (<= 0) so a submenu of width `sw` connected flush to
 * `parent_orig_x + pw + SUB_CONNECT_OFFSET_X` fits inside `right_limit` without pushing
 * the root menu past `SUB_MIN_LEFT_X`. */
static int32_t compute_push_dx(int32_t root_orig_x, int32_t parent_orig_x, int32_t pw, int32_t sw) {
    int32_t right_limit   = SUB_SCREEN_W - SUB_EDGE_MARGIN_X;
    int32_t natural_sub_x = parent_orig_x + pw + SUB_CONNECT_OFFSET_X;
    int32_t overflow      = (natural_sub_x + sw) - right_limit;
    if (overflow <= 0) return 0;
    int32_t dx = -overflow;
    if (root_orig_x + dx < SUB_MIN_LEFT_X) {
        dx = SUB_MIN_LEFT_X - root_orig_x;
        if (dx > 0) dx = 0;
    }
    return dx;
}

/* ============================================================================
 * Public Lifecycle & API
 * ============================================================================ */

void fe5e_submenu_on_map_start(void) {
    memset(g_stack, 0, sizeof(g_stack));
    g_depth = 0;
    memset(&g_ret, 0, sizeof(g_ret));
    g_deferred_break_menu = 0u;
    g_breaking_deferred   = false;
}

void fe5e_submenu_on_parent_menu_init(Context *ctx, uint32_t menu_proc) {
    (void)ctx;
    if (menu_proc < 0x00100000u) return;
    /* Clear any stale submenu/return animation & old item pointers whenever a new MapUnitCommand opens */
    memset(g_stack, 0, sizeof(g_stack));
    g_depth      = 0;
    g_ret.active = false;
    g_deferred_break_menu = 0u;
    g_breaking_deferred   = false;
}

void fe5e_submenu_on_parent_menu_close(uint32_t menu_proc) {
    if (menu_proc == 0u ||
        (g_depth > 0 && menu_proc == g_stack[0].parent_menu) ||
        (g_ret.active && menu_proc == g_ret.wake_menu)) {
        memset(g_stack, 0, sizeof(g_stack));
        g_depth      = 0;
        g_ret.active = false;
        g_deferred_break_menu = 0u;
    }
}

uint32_t fe5e_submenu_get_top_menu(void) {
    return (g_depth > 0) ? g_stack[g_depth - 1].sub_menu : 0u;
}

void fe5e_submenu_set_top_clicked_item(int item_idx) {
    if (g_depth <= 0) return;
    Fe5eSubMenuLayer *L = &g_stack[g_depth - 1];
    if (item_idx >= 0 && item_idx < L->item_count) {
        L->clicked_item_obj = L->item_objs[item_idx];
    }
}

bool fe5e_submenu_is_deferred_breaking(void) {
    return g_breaking_deferred || (g_deferred_break_menu >= 0x00100000u);
}

bool fe5e_submenu_open(Context *ctx, const Fe5eSubMenuSpec *spec) {
    if (!ctx || !spec || spec->item_count <= 0 || spec->item_count > FE5E_SUBMENU_MAX_ITEMS) {
        return false;
    }
    if (g_depth >= FE5E_SUBMENU_MAX_DEPTH) return false;
    if (!sub_ensure_pool(ctx)) return false;

    /* Finish any in-flight return glide cleanly before pushing a new layer */
    if (g_ret.active) {
        int32_t rem = g_ret.total_dx - g_ret.applied_dx;
        if (rem != 0) {
            for (int i = 0; i < g_ret.menu_count; ++i) {
                menu_translate_x(ctx, g_ret.menus[i], rem);
            }
            if (g_depth > 0 && g_ret.menu_count >= 2) {
                g_stack[0].sub_cur_x    += rem;
                g_stack[0].sub_target_x += rem;
            }
        }
        sub_wr32(ctx, g_ret.wake_menu + 0xACu, 255u);
        g_ret.active = false;
    }

    int layer_idx = g_depth;
    uint32_t parent_menu = 0u;
    uint32_t parent_item = spec->parent_item_obj;
    g_deferred_break_menu = 0u;

    if (layer_idx > 0) {
        /* True cascading stack: finish any in-flight Layer 0 open animation first so rapid
         * A-A presses never misalign Layer 0 before attaching Layer 1 beside its clicked item! */
        Fe5eSubMenuLayer *prev = &g_stack[layer_idx - 1];
        if (!prev->open_done) {
            int32_t rem_push = prev->push_target_dx - prev->push_applied_dx;
            if (rem_push != 0) {
                translate_ancestors_x(ctx, layer_idx - 1, rem_push);
                prev->push_applied_dx = prev->push_target_dx;
            }
            int32_t rem_sx = prev->sub_target_x - prev->sub_cur_x;
            if (rem_sx != 0) {
                menu_translate_x(ctx, prev->sub_menu, rem_sx);
                prev->sub_cur_x = prev->sub_target_x;
            }
            sub_wr32(ctx, prev->sub_menu + 0xA8u, sub_f2u(1.0f));
            sub_wr32(ctx, prev->sub_menu + 0xACu, 255u);
            sub_wr32(ctx, prev->parent_menu + 0xACu, 144u);
            prev->sub_cursor_alpha = 1.0f;
            prev->open_done        = true;
        }
        parent_menu = prev->sub_menu;
        if (prev->clicked_item_obj >= 0x00100000u) {
            parent_item = prev->clicked_item_obj;
        }
    } else {
        if (spec->parent_item_obj >= 0x00100000u) {
            parent_menu = sub_rd32(ctx, spec->parent_item_obj + 0x0Cu);
        }
        if (parent_menu < 0x00100000u) parent_menu = spec->parent_menu_fallback;
    }
    if (parent_menu < 0x00100000u) return false;

    /* Allocate native MapItemSubMenu (0x12C bytes) + N Cheer-vtable command items (0x38 bytes each) */
    uint32_t sub = sub_call(ctx, 0x0031521Cu, f_0031521C, 0x12Cu, 0u, 0u);
    if (sub < 0x00100000u) return false;

    uint32_t objs[FE5E_SUBMENU_MAX_ITEMS];
    for (int i = 0; i < spec->item_count; ++i) {
        uint32_t o = sub_call(ctx, 0x0031521Cu, f_0031521C, 0x38u, 0u, 0u);
        if (o < 0x00100000u) return false;
        o = sub_call(ctx, 0x002DD354u, f_002DD354, o, 0u, 0u);
        sub_wr32(ctx, o, FE_VTABLE_CMD_CHEER);
        objs[i] = o;
    }

    sub_call(ctx, 0x00313EDCu, f_00313EDC, sub, 0x12Cu, 0u);
    /* Match vertical MapMenu layout (+0x78=0 vertical, +0xB8..+0xC0=0, +0xD0=-14) while
     * keeping MapItemSubMenu (0x12C) sentinel fields (+0x120=-1, +0x124=0xFF) valid! */
    sub_call(ctx, 0x002FFC28u, f_002FFC28, sub, 0u, 0u);
    sub_wr32(ctx, sub + 0x00u,  FE_VTABLE_MAP_SUB_MENU);
    sub_wr32(ctx, sub + 0x78u,  0u);
    sub_wr32(ctx, sub + 0xB8u,  0u);
    sub_wr32(ctx, sub + 0xBCu,  0u);
    sub_wr32(ctx, sub + 0xC0u,  0u);
    sub_wr32(ctx, sub + 0xD0u,  0xFFFFFFF2u);
    sub_wr32(ctx, sub + 0x120u, 0xFFFFFFFFu);
    sub_wr8 (ctx, sub + 0x124u, 0xFFu);

    /* Populate layer descriptor & UTF-16LE strings BEFORE InitItems queries GetName / CheckUsability */
    Fe5eSubMenuLayer *L = &g_stack[layer_idx];
    memset(L, 0, sizeof(*L));
    L->sub_menu          = sub;
    L->parent_menu       = parent_menu;
    L->parent_item       = parent_item;
    L->item_count        = spec->item_count;
    L->initial_index     = (spec->initial_index >= 0 && spec->initial_index < spec->item_count)
                         ? spec->initial_index : -1;
    L->on_decide         = spec->on_decide;
    L->user_data         = spec->user_data;
    L->decide_close_mask = (spec->decide_close_mask != 0u) ? spec->decide_close_mask : 0x0110u;

    uint32_t arr_addr = layer_arr_addr(layer_idx);
    uint32_t str_base = layer_str_base(layer_idx);
    for (int i = 0; i < spec->item_count; ++i) {
        uint32_t name_a = str_base + (uint32_t)i * 320u;
        uint32_t help_a = name_a + 64u;
        if (spec->items[i].label_utf16_ptr >= 0x00100000u) {
            L->str_name_addrs[i] = spec->items[i].label_utf16_ptr;
        } else {
            sub_write_utf16(ctx, name_a, spec->items[i].label, 31u);
            L->str_name_addrs[i] = name_a;
        }
        if (spec->items[i].help_utf16_ptr >= 0x00100000u) {
            L->str_help_addrs[i] = spec->items[i].help_utf16_ptr;
        } else {
            sub_write_utf16(ctx, help_a, spec->items[i].help, 126u);
            L->str_help_addrs[i] = help_a;
        }
        L->item_objs[i]    = objs[i];
        L->item_enabled[i] = spec->items[i].enabled;
        sub_wr32(ctx, arr_addr + (uint32_t)i * 4u, objs[i]);
    }
    sub_wr32(ctx, arr_addr + (uint32_t)spec->item_count * 4u, 0u);

    /* Push onto stack BEFORE InitItems so CheckUsability / GetName interceptors resolve this layer! */
    g_depth = layer_idx + 1;

    /* Attach as blocking child proc of parent_menu and initialize items */
    sub_call5(
        ctx, 0x003124C4u, f_003124C4,
        sub, FE_PROC_SCRIPT_MENU, layer_name_asc(layer_idx), 0u, parent_menu
    );
    sub_call(ctx, 0x0030071Cu, __orig_f_0030071C, sub, arr_addr, 0u);

    /* Increment parent child-lock count so parent dims & pauses behind child */
    uint32_t owner_p = sub_rd32(ctx, sub + 0x2Cu);
    if (owner_p >= 0x00100000u) {
        sub_wr32(ctx, owner_p + 0x44u, sub_rd32(ctx, owner_p + 0x44u) + 1u);
    }
    sub_wr32(ctx, sub + 0x4Cu, sub_rd32(ctx, sub + 0x4Cu) | 0x04000010u);
    sub_wr32(ctx, sub + 0x110u, 0u);

    /* Always invoke Awakening's native Menu::RebuildLayout (vtable[+0x30], the exact call
     * Menu::Tick executes at 0x003D7DD0 when bit 0x10000000 is set) synchronously on frame 0
     * while sub+0x58/+0x5C/+0x60/+0x64 are unset (-1). This guarantees exact matching window &
     * item widths (+0x60 vs item+0x18), zero detached Layer-1 gaps, and zero first-tick jumps
     * for BOTH normal animated open AND instant B-cancel restore! */
    int32_t est_sw = 0;
    int32_t exact_sh = 0;
    {
        uint32_t flags = sub_rd32(ctx, sub + 0x4Cu);
        uint32_t vt    = sub_rd32(ctx, sub + 0x00u);
        uint32_t fn    = (vt >= 0x00100000u) ? sub_rd32(ctx, vt + 0x30u) : 0u;
        if (fn >= 0x00100000u) {
            uint32_t arg1 = ((flags & 0x20000000u) != 0u) ? 1u : 0u;
            uint32_t arg2 = ((flags & 0x40000000u) != 0u) ? 1u : 0u;
            sub_call(ctx, fn, recomp_call, sub, arg1, arg2);
        }
        est_sw   = (int32_t)sub_rd32(ctx, sub + 0x60u);
        exact_sh = (int32_t)sub_rd32(ctx, sub + 0x64u);
    }
    bool has_exact_layout = (est_sw > 16);
    if (!has_exact_layout) {
        int32_t max_item_w = 0;
        for (int i = 0; i < spec->item_count; ++i) {
            int32_t w = (int32_t)sub_call(ctx, 0x001DB8D4u, f_001DB8D4, objs[i], 0u, 0u);
            if (w > max_item_w) max_item_w = w;
        }
        int32_t pad_x = (int32_t)sub_rd32(ctx, sub + 0xB8u);
        if (pad_x <= 0 || pad_x > 32) pad_x = 8;
        est_sw = max_item_w + pad_x * 2;
        if (est_sw < 92) est_sw = 92;
    }
    L->est_sw = est_sw;

    int32_t px = (int32_t)sub_rd32(ctx, parent_menu + 0x58u);
    int32_t py = (int32_t)sub_rd32(ctx, parent_menu + 0x5Cu);
    int32_t pw = (int32_t)sub_rd32(ctx, parent_menu + 0x60u);
    if (pw <= 0) pw = 88;
    int32_t root_x = (int32_t)sub_rd32(ctx, g_stack[0].parent_menu + 0x58u);

    /* Align top option of submenu PIXEL-FOR-PIXEL beside the triggering parent row! */
    int32_t pad_y = (int32_t)sub_rd32(ctx, parent_menu + 0xBCu);
    if (pad_y < 0 || pad_y > 24) pad_y = 6;
    int32_t sub_pad_y = (int32_t)sub_rd32(ctx, sub + 0xBCu);
    if (sub_pad_y < 0 || sub_pad_y > 24) sub_pad_y = pad_y;

    int32_t sy = py;
    bool row_aligned = false;
    if (parent_item >= 0x00100000u) {
        int32_t item_screen_y = (int32_t)sub_rd32(ctx, parent_item + 0x14u);
        if (item_screen_y > 0 && item_screen_y < SUB_SCREEN_H - 16) {
            sy = item_screen_y - sub_pad_y;
            row_aligned = true;
        } else {
            int32_t cur_idx = (int32_t)sub_rd32(ctx, parent_menu + 0x8Cu);
            if (cur_idx >= 0 && cur_idx < 16) {
                sy = py + cur_idx * 20;
                row_aligned = true;
            }
        }
    }
    int32_t est_sh = (exact_sh > 16) ? exact_sh : (spec->item_count * 20 + sub_pad_y * 2);
    if (sy < 6) { sy = 6; row_aligned = false; }
    if (sy + est_sh > SUB_SCREEN_H - 6) { sy = SUB_SCREEN_H - 6 - est_sh; row_aligned = false; }

    int32_t push_dx = compute_push_dx(root_x, px, pw, est_sw);
    L->parent_orig_x   = px;
    L->root_orig_x     = root_x;
    L->push_target_dx  = push_dx;
    L->push_applied_dx = 0;
    L->shifted         = (push_dx < 0);
    L->sub_target_x    = px + push_dx + pw + SUB_CONNECT_OFFSET_X;
    L->sub_y           = sy;
    L->sub_first_tick  = !has_exact_layout;
    L->row_aligned     = row_aligned;
    L->open_start_ms   = sub_now_ms();

    int32_t cur_x = (int32_t)sub_rd32(ctx, sub + 0x58u);
    int32_t cur_y = (int32_t)sub_rd32(ctx, sub + 0x5Cu);
    if (spec->instant) {
        /* Instant B-cancel restore: shift ancestors & move natively laid-out submenu directly to
         * its final connected (sub_target_x, sy) on frame 0 with 100% unfold & full brightness! */
        if (push_dx != 0) {
            translate_ancestors_x(ctx, layer_idx, push_dx);
            L->push_applied_dx = push_dx;
        }
        sub_wr32(ctx, parent_menu + 0xA8u, sub_f2u(1.0f));
        sub_wr32(ctx, parent_menu + 0xACu, 144u);
        L->sub_start_x      = L->sub_target_x;
        L->sub_cur_x        = L->sub_target_x;
        L->sub_cursor_alpha = 1.0f;
        L->open_done        = true;
        if (has_exact_layout) {
            menu_translate_xy(ctx, sub, L->sub_target_x - cur_x, sy - cur_y);
        } else {
            sub_wr32(ctx, sub + 0x58u, (uint32_t)L->sub_target_x);
            sub_wr32(ctx, sub + 0x5Cu, (uint32_t)sy);
        }
        sub_wr32(ctx, sub + 0xA8u, sub_f2u(1.0f));
        sub_wr32(ctx, sub + 0xACu, 255u);
    } else {
        L->sub_cursor_alpha = 0.0f;
        if (L->shifted) {
            L->sub_start_x = L->sub_target_x + 12; /* Cohesive leftward glide with ancestors */
            sub_wr32(ctx, sub + 0xA8u, sub_f2u(0.0f));
            sub_wr32(ctx, sub + 0xACu, 0u);
        } else {
            L->sub_start_x = L->sub_target_x - 8; /* Emerge smoothly outward from parent edge */
        }
        L->sub_cur_x = L->sub_start_x;
        if (has_exact_layout) {
            menu_translate_xy(ctx, sub, L->sub_start_x - cur_x, sy - cur_y);
        } else {
            sub_wr32(ctx, sub + 0x58u, (uint32_t)L->sub_start_x);
            sub_wr32(ctx, sub + 0x5Cu, (uint32_t)sy);
        }
    }

    fe5e_log_cat(
        FE5E_LVL_INFO, FE5E_CAT_COMBAT,
        "[5E UI] Submenu L%d opened (%d items, init=%d, instant=%d, push_dx=%d, px=%d, sub_x=%d, sy=%d, sw=%d)",
        layer_idx, spec->item_count, L->initial_index, spec->instant ? 1 : 0, (int)push_dx,
        (int)px, (int)L->sub_target_x, (int)sy, (int)est_sw
    );
    return true;
}

bool fe5e_submenu_on_menu_tick_pre(Context *ctx, uint32_t menu_proc) {
    if (!ctx || menu_proc < 0x00100000u) return false;
    if (g_deferred_break_menu >= 0x00100000u && menu_proc == g_deferred_break_menu) {
        g_deferred_break_menu = 0u;
        g_breaking_deferred   = true;
        sub_call(ctx, 0x0030FCA8u, f_0030FCA8, menu_proc, 0u, 0u);
        g_breaking_deferred   = false;
        return true;
    }
    return false;
}

void fe5e_submenu_on_menu_tick(Context *ctx, uint32_t menu_proc) {
    if (!ctx || menu_proc < 0x00100000u) return;

    /* 1. Smooth return-glide when pressing B popped a layer (MUST run BEFORE open animation
     *    because popping Layer 1 -> Layer 0 wakes g_stack[0].sub_menu!) */
    if (g_ret.active && menu_proc == g_ret.wake_menu) {
        int64_t elapsed_ms = sub_now_ms() - g_ret.start_ms;
        if (elapsed_ms < 0) elapsed_ms = 0;
        float tr = (float)elapsed_ms / SUB_CLOSE_RETURN_MS;
        if (tr > 1.0f) tr = 1.0f;
        float er = ease_out_cubic(tr);

        int32_t want_dx = (int32_t)lroundf((float)g_ret.total_dx * er);
        int32_t step_dx = want_dx - g_ret.applied_dx;
        if (step_dx != 0) {
            for (int i = 0; i < g_ret.menu_count; ++i) {
                menu_translate_x(ctx, g_ret.menus[i], step_dx);
            }
            if (g_depth > 0 && g_ret.menu_count >= 2) {
                g_stack[0].sub_cur_x    += step_dx;
                g_stack[0].sub_target_x += step_dx;
            }
            g_ret.applied_dx = want_dx;
        }
        /* Gentle brighten back to crisp full 255 on the newly active menu */
        float pb = 144.0f + (255.0f - 144.0f) * er;
        sub_wr32(ctx, g_ret.wake_menu + 0xACu, (uint32_t)(int32_t)lroundf(pb));

        if (tr >= 1.0f) {
            sub_wr32(ctx, g_ret.wake_menu + 0xACu, 255u);
            g_ret.active = false;
        }
        return;
    }

    /* 2. Active topmost cascading submenu open animation */
    if (g_depth > 0 && menu_proc == g_stack[g_depth - 1].sub_menu) {
        int l_idx = g_depth - 1;
        Fe5eSubMenuLayer *L = &g_stack[l_idx];

        /* On first tick after Awakening's Menu::CalcWidth computes the EXACT live_sw (+0x60),
         * lock exact connected targets so right-edge cursor apex symmetry is pixel-perfect! */
        if (L->sub_first_tick) {
            int32_t live_sw = (int32_t)sub_rd32(ctx, menu_proc + 0x60u);
            if (live_sw > 16) {
                L->sub_first_tick = false;
                L->est_sw         = live_sw;

                int32_t live_pw = (int32_t)sub_rd32(ctx, L->parent_menu + 0x60u);
                if (live_pw <= 16) live_pw = 88;
                int32_t push_dx = compute_push_dx(L->root_orig_x, L->parent_orig_x, live_pw, live_sw);
                L->push_target_dx = push_dx;
                L->shifted        = (push_dx < 0);
                L->sub_target_x   = L->parent_orig_x + push_dx + live_pw + SUB_CONNECT_OFFSET_X;

                if (L->open_done) {
                    /* Instant B-cancel restore: silently sync exact connected X without animating */
                    int32_t delta_push = push_dx - L->push_applied_dx;
                    if (delta_push != 0) {
                        translate_ancestors_x(ctx, l_idx, delta_push);
                        L->push_applied_dx = push_dx;
                    }
                    L->sub_start_x = L->sub_target_x;
                    int32_t cur_sx = (int32_t)sub_rd32(ctx, menu_proc + 0x58u);
                    if (cur_sx != L->sub_target_x) {
                        menu_translate_x(ctx, menu_proc, L->sub_target_x - cur_sx);
                    }
                    L->sub_cur_x = L->sub_target_x;
                } else {
                    L->sub_start_x = L->shifted ? (L->sub_target_x + 12) : (L->sub_target_x - 8);
                    int32_t cur_sx = (int32_t)sub_rd32(ctx, menu_proc + 0x58u);
                    if (cur_sx != L->sub_start_x) {
                        menu_translate_x(ctx, menu_proc, L->sub_start_x - cur_sx);
                    }
                    L->sub_cur_x = L->sub_start_x;
                }
            }
        }

        if (L->open_done) {
            /* Keep instant-restored submenu locked at 100% unfold/brightness (bypasses native 5-frame ramp) */
            sub_wr32(ctx, menu_proc + 0xA8u, sub_f2u(1.0f));
            sub_wr32(ctx, menu_proc + 0xACu, 255u);
            sub_wr32(ctx, L->parent_menu + 0xACu, 144u);
            return;
        }

        int64_t elapsed_ms = sub_now_ms() - L->open_start_ms;
        if (elapsed_ms < 0) elapsed_ms = 0;

        if (L->shifted) {
            /* Phase A: Glide ALL ancestors smoothly left in lockstep + dim immediate parent */
            float tp = (float)elapsed_ms / SUB_SHIFT_PARENT_MS;
            if (tp > 1.0f) tp = 1.0f;
            float ep = ease_out_cubic(tp);
            int32_t want_dx = (int32_t)lroundf((float)L->push_target_dx * ep);
            int32_t step_dx = want_dx - L->push_applied_dx;
            if (step_dx != 0) {
                translate_ancestors_x(ctx, l_idx, step_dx);
                L->push_applied_dx = want_dx;
            }
            /* Subtle brightness dip (255 -> 76 mid-glide -> 144 settled dim behind submenu) */
            float pb;
            if (tp < 0.45f) {
                float u = tp / 0.45f;
                pb = 255.0f + (76.0f - 255.0f) * u;
            } else {
                float u = (tp - 0.45f) / 0.55f;
                pb = 76.0f + (144.0f - 76.0f) * ease_out_cubic(u);
            }
            sub_wr32(ctx, L->parent_menu + 0xACu, (uint32_t)(int32_t)lroundf(pb));

            /* Phase B: Overlapping submenu unfold + smooth slide-in + fade-in */
            float sub_delay_ms = SUB_SHIFT_PARENT_MS * SUB_SHIFT_SUB_DELAY;
            float ts = ((float)elapsed_ms - sub_delay_ms) / (SUB_SHIFT_TOTAL_MS - sub_delay_ms);
            if (ts <= 0.0f) {
                sub_wr32(ctx, menu_proc + 0xA8u, sub_f2u(0.0f));
                sub_wr32(ctx, menu_proc + 0xACu, 0u);
                L->sub_cursor_alpha = 0.0f;
            } else {
                if (ts > 1.0f) ts = 1.0f;
                float es = ease_out_cubic(ts);
                int32_t want_sx = L->sub_start_x +
                    (int32_t)lroundf((float)(L->sub_target_x - L->sub_start_x) * es);
                int32_t dsx = want_sx - L->sub_cur_x;
                if (dsx != 0) {
                    menu_translate_x(ctx, menu_proc, dsx);
                    L->sub_cur_x = want_sx;
                }
                float unfold = ts / 0.45f;
                if (unfold > 1.0f) unfold = 1.0f;
                sub_wr32(ctx, menu_proc + 0xA8u, sub_f2u(unfold));
                float sb = 96.0f + (255.0f - 96.0f) * es;
                sub_wr32(ctx, menu_proc + 0xACu, (uint32_t)(int32_t)lroundf(sb));
                L->sub_cursor_alpha = (unfold >= 1.0f) ? es : 0.0f;
                if (tp >= 1.0f && ts >= 1.0f) {
                    L->open_done = true;
                }
            }
        } else {
            /* Ancestors stay in place: crisp 135ms slide-in & fade-in directly beside parent row */
            float ts = (float)elapsed_ms / SUB_OPEN_LEFT_MS;
            if (ts > 1.0f) ts = 1.0f;
            float es = ease_out_cubic(ts);
            int32_t want_sx = L->sub_start_x +
                (int32_t)lroundf((float)(L->sub_target_x - L->sub_start_x) * es);
            int32_t dsx = want_sx - L->sub_cur_x;
            if (dsx != 0) {
                menu_translate_x(ctx, menu_proc, dsx);
                L->sub_cur_x = want_sx;
            }
            float unfold = ts / 0.40f;
            if (unfold > 1.0f) unfold = 1.0f;
            sub_wr32(ctx, menu_proc + 0xA8u, sub_f2u(unfold));
            float sb = 120.0f + (255.0f - 120.0f) * es;
            sub_wr32(ctx, menu_proc + 0xACu, (uint32_t)(int32_t)lroundf(sb));
            /* Dim immediate parent cleanly behind this submenu */
            float pb = 255.0f + (144.0f - 255.0f) * es;
            sub_wr32(ctx, L->parent_menu + 0xACu, (uint32_t)(int32_t)lroundf(pb));
            L->sub_cursor_alpha = (unfold >= 1.0f) ? es : 0.0f;
            if (ts >= 1.0f) {
                L->open_done = true;
            }
        }
    }
}

bool fe5e_submenu_handle_draw_cursor(
    Context *ctx,
    uint32_t menu_proc,
    int32_t  cursor_x,
    int32_t  cursor_y,
    uint32_t anim_t
) {
    (void)cursor_x;
    int l_idx = find_layer_by_menu(menu_proc);
    if (!ctx || l_idx < 0) return false;
    if (!sub_ensure_pool(ctx)) return false;

    /* Hide intermediate layer's right-edge finger while a deeper layer is docked to its right edge! */
    if (l_idx < g_depth - 1) return true;

    Fe5eSubMenuLayer *L = &g_stack[l_idx];
    if (L->sub_cursor_alpha <= 0.02f) return true;

    uint32_t tex_holder = sub_rd32(ctx, FE_FINGER_TEX_GLOBAL_ADDR);
    uint32_t tex = (tex_holder >= 0x00100000u) ? sub_rd32(ctx, tex_holder + 0x08u) : 0u;
    if (tex < 0x00100000u) return false;

    /* Read Awakening's exact 32-frame finger bob table; bounce OUTWARD to the right! */
    float bob = (float)sub_rd8(ctx, FE_FINGER_BOB_TABLE_ADDR + (anim_t & 0x1Fu));
    int32_t mx = (int32_t)sub_rd32(ctx, menu_proc + 0x58u);
    int32_t mw = (int32_t)sub_rd32(ctx, menu_proc + 0x60u);
    if (mw <= 0) mw = L->est_sw;

    /* Position mirrored finger on the RIGHT edge of the submenu, fingertip pointing left into the row */
    float fx = (float)(mx + mw) - 8.0f + bob;
    float fy = (float)cursor_y - 8.0f;

    uint32_t rgba_a = layer_rgba_addr(l_idx);
    uint8_t a = (uint8_t)(int32_t)lroundf(255.0f * L->sub_cursor_alpha);
    sub_wr8(ctx, rgba_a + 0u, 0xFFu);
    sub_wr8(ctx, rgba_a + 1u, 0xFFu);
    sub_wr8(ctx, rgba_a + 2u, 0xFFu);
    sub_wr8(ctx, rgba_a + 3u, a);

    sub_call(ctx, 0x002F50E4u, f_002F50E4, 0u, 0u, 0u); /* PushState */
    sub_call(ctx, 0x002F501Cu, f_002F501C, 0u, 0u, 0u); /* BeginNewBatch */
    sub_call(ctx, 0x002F4F84u, f_002F4F84, 1u, 0u, 0u); /* SetBlend(ALPHA) */
    sub_call(ctx, 0x002F4F9Cu, f_002F4F9C, tex, 0u, 0u); /* SetTexture(finger) */
    sub_call(ctx, 0x002F4F4Cu, f_002F4F4C, 0u, 0u, 0u); /* CommitBatch */
    /* Horizontally mirrored UVs (u0=24 -> u1=0) flip the glove cleanly to point LEFT! */
    sub_draw_textured_quad(ctx, rgba_a, fx, fy, 0.0f, 24.0f, 24.0f, 24.0f, 24.0f, 0.0f, 48.0f);
    sub_call(ctx, 0x002F4E70u, f_002F4E70, 0u, 0u, 0u); /* PopState */
    return true;
}

/* ============================================================================
 * Reusable Item Vtable Interceptors (Cheer / Cancel hooks)
 * ============================================================================ */

bool fe5e_submenu_handle_usability(Context *ctx, uint32_t obj, uint32_t *out_ret) {
    (void)ctx;
    int l_idx = 0, idx = 0;
    if (!find_item_in_stack(obj, &l_idx, &idx)) return false;
    Fe5eSubMenuLayer *L = &g_stack[l_idx];
    uint32_t ret = L->item_enabled[idx] ? 1u : 2u;
    if (ret == 1u && idx == L->initial_index) {
        ret = 0x11u; /* Native default-selected row highlight! */
    }
    if (out_ret) *out_ret = ret;
    return true;
}

bool fe5e_submenu_handle_get_name(Context *ctx, uint32_t obj, uint32_t *out_ptr) {
    int l_idx = 0, idx = 0;
    if (!find_item_in_stack_for_text(ctx, obj, &l_idx, &idx)) return false;
    if (out_ptr) *out_ptr = g_stack[l_idx].str_name_addrs[idx];
    return true;
}

bool fe5e_submenu_handle_get_help(Context *ctx, uint32_t obj, uint32_t *out_ptr) {
    int l_idx = 0, idx = 0;
    if (!find_item_in_stack_for_text(ctx, obj, &l_idx, &idx)) return false;
    if (out_ptr) *out_ptr = g_stack[l_idx].str_help_addrs[idx];
    return true;
}

bool fe5e_submenu_handle_decide(Context *ctx, uint32_t obj, uint32_t *out_ret) {
    int l_idx = 0, idx = 0;
    if (!find_item_in_stack(obj, &l_idx, &idx)) return false;
    bool disabled = (sub_rd32(ctx, obj + 0x30u) & 2u) != 0u;
    if (disabled) {
        if (out_ret) *out_ret = 0x0400u; /* Native disabled buzz */
        return true;
    }

    Fe5eSubMenuLayer *L = &g_stack[l_idx];
    Fe5eSubMenuDecideFn cb = L->on_decide;
    void *ud               = L->user_data;
    uint32_t close_mask    = L->decide_close_mask;
    uint32_t sub0_menu     = g_stack[0].sub_menu;
    uint32_t root_parent   = g_stack[0].parent_menu;
    int depth_before       = g_depth;

    /* Record clicked proxy item so if cb opens a deeper stacked layer (e.g. Action -> Pair Up Cost),
     * fe5e_submenu_open aligns the new layer directly beside THIS row on THIS submenu! */
    L->clicked_item_obj = obj;

    if (cb) cb(ctx, idx, ud);

    if (g_depth > depth_before) {
        /* Callback pushed a deeper stacked submenu on top of THIS layer:
         * keep THIS layer visible, dimmed & paused behind the new layer! */
        if (out_ret) *out_ret = 0x0100u;
        return true;
    }

    /* Final command confirmed (entering Target Select / Weapon Select / Item / Dispatch):
     * If closing from Layer 1 (2 layers deep) with 0x10 (close tree), let f_003D7508 break
     * sub0 -> sub1 cleanly with 100% intact Proc->parent pointers, hide root_parent immediately
     * so zero flicker occurs, and defer Proc::Break(root_parent) to root_parent's very next Tick! */
    if (depth_before >= 2 && (close_mask & 0x10u) != 0u && root_parent >= 0x00100000u) {
        if (sub0_menu >= 0x00100000u) {
            sub_wr32(ctx, sub0_menu + 0x4Cu, sub_rd32(ctx, sub0_menu + 0x4Cu) & ~0x04000000u);
        }
        sub_wr32(ctx, root_parent + 0xA8u, sub_f2u(0.0f));
        sub_wr32(ctx, root_parent + 0xACu, 0u);
        g_deferred_break_menu = root_parent;
    }
    g_depth      = 0;
    g_ret.active = false;
    if (out_ret) *out_ret = close_mask;
    return true;
}

bool fe5e_submenu_handle_cancel(Context *ctx, uint32_t obj, uint32_t *out_ret) {
    (void)ctx;
    int l_idx = 0, idx = 0;
    if (!find_item_in_stack(obj, &l_idx, &idx)) return false;

    Fe5eSubMenuLayer *L = &g_stack[l_idx];

    /* Arm smooth return glide for ALL ancestors pushed left by this layer + brighten immediate parent! */
    memset(&g_ret, 0, sizeof(g_ret));
    if (L->parent_menu >= 0x00100000u) {
        g_ret.active     = true;
        g_ret.wake_menu  = L->parent_menu;
        g_ret.total_dx   = -L->push_applied_dx;
        g_ret.applied_dx = 0;
        g_ret.start_ms   = sub_now_ms();
        g_ret.menus[0]   = g_stack[0].parent_menu;
        g_ret.menu_count = 1;
        if (l_idx >= 1) {
            g_ret.menus[1]   = g_stack[0].sub_menu;
            g_ret.menu_count = 2;
        }
    }

    /* Pop ONLY this layer so parent (L0 submenu or Main menu) immediately regains focus! */
    g_depth = l_idx;
    if (out_ret) *out_ret = 0x0201u; /* Native cancel SFX + close ONLY this submenu */
    return true;
}

/* ============================================================================
 * Hook: f_003D73CC — Menu::DrawWindow(menu, x, y, w, h)
 * Trims ONLY the outer 9-slice parchment window's top (+0.80px) and bottom
 * (-1.59px) caps at sub-pixel float precision so outer black outlines lock
 * seamlessly onto the parent menu's row dividers across ALL stacked layers!
 * ============================================================================ */
static bool fe5e_submenu_handle_draw_window(
    Context *ctx, uint32_t menu_proc, int32_t x, int32_t y, int32_t w, int32_t h
) {
    int l_idx = find_layer_by_menu(menu_proc);
    if (!ctx || l_idx < 0 || !g_stack[l_idx].row_aligned) {
        return false;
    }
    if (!sub_ensure_pool(ctx)) return false;

    Fe5eSubMenuLayer *L = &g_stack[l_idx];
    uint32_t gptr = sub_rd32(ctx, 0x003D7444u);
    uint32_t holder = (gptr >= 0x00100000u) ? sub_rd32(ctx, gptr) : 0u;
    uint32_t tex = (holder >= 0x00100000u) ? sub_rd32(ctx, holder + 0x08u) : 0u;
    if (tex < 0x00100000u) return false;

    float unfold = sub_u2f(sub_rd32(ctx, menu_proc + 0xA8u));
    if (unfold < 0.0f) unfold = 0.0f;
    if (unfold > 1.0f) unfold = 1.0f;

    int32_t parent_idx = (int32_t)sub_rd32(ctx, L->parent_menu + 0x8Cu);
    int32_t parent_cnt = (int32_t)sub_rd32(ctx, L->parent_menu + 0x34u);
    float top_trim = (parent_idx > 0) ? (0.80f * unfold) : 0.0f;
    float bot_trim = (parent_idx + L->item_count < parent_cnt) ? (1.59f * unfold) : 0.0f;
    if (top_trim == 0.0f && bot_trim == 0.0f) return false;

    float fy = (float)y + top_trim;
    float fh = (float)h - top_trim - bot_trim;
    if (fh < 4.0f) return false;

    uint32_t rgba_a = layer_rgba_addr(l_idx);
    /* Respect menu brightness (+0xAC) so dimmed Layer 0 dims cleanly when Layer 1 is open! */
    uint32_t bright = sub_rd32(ctx, menu_proc + 0xACu);
    uint8_t  b = (bright > 255u) ? 255u : (uint8_t)bright;
    sub_wr8(ctx, rgba_a + 0u, b);
    sub_wr8(ctx, rgba_a + 1u, b);
    sub_wr8(ctx, rgba_a + 2u, b);
    sub_wr8(ctx, rgba_a + 3u, 0xFFu);

    uint32_t v0 = sub_rd32(ctx, 0x003D7458u);
    uint32_t v1 = sub_rd32(ctx, 0x003D7454u);
    uint32_t v2 = sub_rd32(ctx, 0x003D7450u);
    uint32_t v4 = sub_rd32(ctx, 0x003D744Cu);
    uint32_t v8 = sub_rd32(ctx, 0x003D7448u);

    uint32_t sr[16], svfp[32];
    memcpy(sr, ctx->r, sizeof(sr));
    memcpy(svfp, ctx->vfp, sizeof(svfp));
    uint8_t sn = ctx->n, sz = ctx->z, sc = ctx->c, sv = ctx->v, sthumb = ctx->thumb;
    int32_t sb = ctx->budget;
    uint32_t se = ctx->exit;

    ctx->budget  = 500000;
    ctx->exit    = EXIT_NONE;
    ctx->thumb   = 0u;
    ctx->r[0]    = tex;
    ctx->r[1]    = rgba_a;
    ctx->r[2]    = 1u;
    ctx->vfp[0]  = v0;
    ctx->vfp[1]  = v1;
    ctx->vfp[2]  = v2;
    ctx->vfp[3]  = v2;
    ctx->vfp[4]  = v4;
    ctx->vfp[5]  = v4;
    ctx->vfp[6]  = sub_f2u((float)x);
    ctx->vfp[7]  = sub_f2u(fy);
    ctx->vfp[8]  = v8;
    ctx->vfp[9]  = sub_f2u((float)w);
    ctx->vfp[10] = sub_f2u(fh);
    ctx->r[14]   = 0u;
    ctx->r[15]   = 0x002E021Cu;
    recomp_call(ctx);

    memcpy(ctx->r, sr, sizeof(sr));
    memcpy(ctx->vfp, svfp, sizeof(svfp));
    ctx->n = sn; ctx->z = sz; ctx->c = sc; ctx->v = sv; ctx->thumb = sthumb;
    ctx->budget = sb;
    ctx->exit   = se;
    return true;
}

void f_003D73CC(Context *ctx) {
    if (ctx->r[15] == 0x003D73CCu) {
        int32_t h = (int32_t)sub_rd32(ctx, ctx->r[13]);
        if (fe5e_submenu_handle_draw_window(
                ctx, ctx->r[0], (int32_t)ctx->r[1], (int32_t)ctx->r[2], (int32_t)ctx->r[3], h)) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003D73CC(ctx);
}

/* ============================================================================
 * Hook: f_003D745C — Menu::DrawFingerCursor(menu, cursor_x, cursor_y, anim_t)
 * Renders the horizontally mirrored right-side finger cursor for the topmost
 * active submenu layer, and hides intermediate layers' right-edge cursors!
 * ============================================================================ */
void f_003D745C(Context *ctx) {
    if (ctx->r[15] == 0x003D745Cu) {
        if (fe5e_submenu_handle_draw_cursor(
                ctx, ctx->r[0], (int32_t)ctx->r[1], (int32_t)ctx->r[2], ctx->r[3])) {
            ctx->r[15] = ctx->r[14];
            return;
        }
    }
    __orig_f_003D745C(ctx);
}

/* ============================================================================
 * Hooks: f_002E1CF8 (MapMenu::Draw) & f_003DFC08 (Menu::Draw)
 *
 * 1. While MapUnitCommand is still running its pre-Tick open frames before
 *    fe5e_actions_on_menu_tick restores the stacked submenu(s), suppress drawing
 *    so the unshifted/unfolding Main Menu never flashes on the right side!
 * 2. For any instant-restored submenu (L->open_done == true), force unfold (+0xA8)
 *    to 1.0f right before Draw reads it so Awakening's native 5-frame unfold ramp
 *    never draws thin empty slits on frame 0 — all layers appear static & crisp!
 * ============================================================================ */
static bool fe5e_submenu_on_menu_draw_pre(Context *ctx, uint32_t menu_proc) {
    if (!ctx || menu_proc < 0x00100000u) return false;
    if (fe5e_actions_is_pending_menu_restore(menu_proc)) {
        return true; /* Hide parent until instant B-cancel restore settles all stacked layers */
    }
    if (g_depth > 0 && menu_proc == g_stack[0].parent_menu && g_stack[0].open_done) {
        sub_wr32(ctx, menu_proc + 0xA8u, sub_f2u(1.0f));
        sub_wr32(ctx, menu_proc + 0xACu, 144u);
    }
    int l_idx = find_layer_by_menu(menu_proc);
    if (l_idx >= 0 && g_stack[l_idx].open_done) {
        sub_wr32(ctx, menu_proc + 0xA8u, sub_f2u(1.0f));
        if (!(g_ret.active && menu_proc == g_ret.wake_menu)) {
            sub_wr32(ctx, menu_proc + 0xACu, (l_idx == g_depth - 1) ? 255u : 144u);
        }
    }
    return false;
}

void f_002E1CF8(Context *ctx) {
    if (ctx->r[15] == 0x002E1CF8u && fe5e_submenu_on_menu_draw_pre(ctx, ctx->r[0])) {
        ctx->r[15] = ctx->r[14];
        return;
    }
    __orig_f_002E1CF8(ctx);
}

void f_003DFC08(Context *ctx) {
    if (ctx->r[15] == 0x003DFC08u && fe5e_submenu_on_menu_draw_pre(ctx, ctx->r[0])) {
        ctx->r[15] = ctx->r[14];
        return;
    }
    __orig_f_003DFC08(ctx);
}

/* ============================================================================
 * Hooks: f_002DF200 (HelpManager::Draw) & f_001F4290 (StatusScreen::TickHelp)
 *
 * 1. StatusScreen::Draw (f_001F3FC8) pops its G2D state BEFORE calling
 *    HelpManager::Draw (f_002DF200), and f_002DF200 itself only sets Layer
 *    without calling SetPass(3 = BOTTOM_2D_UI) or SetScissor(0,0,320,240).
 *    Guarding f_002DF200 with an explicit Bottom-Screen G2D pass/scissor/blend
 *    scope guarantees tooltips ALWAYS render cleanly on the Bottom Screen even
 *    if any prior menu/submenu/3D pass left a non-3 pass or tight scissor!
 * 2. Emits a lightweight event-only JSONL/log trace on pressed/active transitions.
 * ============================================================================ */
static uint32_t g_hm_draw_calls = 0u;
static uint32_t g_hm_last_draw_active = 0u;
static bool     g_hm_draw_pushed_state = false;

static uint32_t read_g2d_cur_pass(Context *ctx) {
    uint32_t g2d = sub_rd32(ctx, 0x004BDEA0u);
    uint32_t cur = (g2d >= 0x00100000u) ? sub_rd32(ctx, g2d) : 0u;
    return (cur >= 0x00100000u) ? ((sub_rd32(ctx, cur) >> 3) & 7u) : 0xFFu;
}

void f_002DF200(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x002DF200u);
    if (is_entry) {
        g_hm_draw_pushed_state = false;
        uint32_t hm = ctx->r[0];
        g_hm_draw_calls++;
        uint32_t hov = (hm >= 0x00100000u) ? sub_rd32(ctx, hm + 0x0Cu) : 0u;
        uint32_t act = (hm >= 0x00100000u) ? sub_rd32(ctx, hm + 0x10u) : 0u;
        uint32_t pre_pass = read_g2d_cur_pass(ctx);

        if (act != g_hm_last_draw_active) {
            g_hm_last_draw_active = act;
            if (act >= 0x00100000u) {
                uint32_t vt    = sub_rd32(ctx, act);
                uint32_t fade  = sub_rd32(ctx, hm + 0x14u);
                int32_t  ox    = (int32_t)sub_rd32(ctx, hm + 0x18u);
                int32_t  oy    = (int32_t)sub_rd32(ctx, hm + 0x1Cu);
                int16_t  layer = (int16_t)(sub_rd32(ctx, hm + 0x20u) & 0xFFFFu);
                fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                    "[5E HELP] Draw hm=0x%08X active=0x%08X vt=0x%08X fade=%u off=(%d,%d) layer=%d pre_pass=%u",
                    hm, act, vt, fade, (int)ox, (int)oy, (int)layer, pre_pass);
                fe5e_trace_json(FE5E_CAT_COMBAT, "help_draw",
                    "\"hm\":\"0x%08X\",\"active\":\"0x%08X\",\"vt\":\"0x%08X\",\"fade\":%u,\"layer\":%d,\"pre_pass\":%u",
                    hm, act, vt, fade, (int)layer, pre_pass);
            }
        }

        if (act >= 0x00100000u || hov >= 0x00100000u) {
            sub_call(ctx, 0x002F50E4u, f_002F50E4, 0u, 0u, 0u);          /* PushState */
            sub_call(ctx, 0x002F501Cu, f_002F501C, 0u, 0u, 0u);          /* BeginNewBatch */
            sub_call(ctx, 0x002F4FF0u, f_002F4FF0, 3u, 0u, 0u);          /* SetPass(3 = BOTTOM_2D_UI!) */
            sub_call(ctx, 0x002F4F84u, f_002F4F84, 1u, 0u, 0u);          /* SetBlend(ALPHA) */
            sub_call(ctx, 0x002F4FC8u, f_002F4FC8, 0u, 0u, 0u);          /* SetDepthTest(OFF) */
            sub_call5(ctx, 0x002EE944u, f_002EE944, 0u, 0u, 320u, 240u, 0u); /* Full Bottom-Screen scissor */
            sub_call(ctx, 0x002F4F4Cu, f_002F4F4C, 0u, 0u, 0u);          /* CommitBatch */
            g_hm_draw_pushed_state = true;
        }
    }
    __orig_f_002DF200(ctx);
    if (ctx->exit == EXIT_NONE && g_hm_draw_pushed_state) {
        g_hm_draw_pushed_state = false;
        sub_call(ctx, 0x002F4E70u, f_002F4E70, 0u, 0u, 0u); /* PopState */
    }
}

void f_001F4290(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x001F4290u);
    uint32_t ss = is_entry ? ctx->r[0] : 0u;
    uint32_t hm = (ss >= 0x00100000u) ? (ss + 0x13Cu) : 0u;
    uint32_t pre_p = (hm >= 0x00100000u) ? sub_rd32(ctx, hm + 0x08u) : 0u;
    uint32_t pre_a = (hm >= 0x00100000u) ? sub_rd32(ctx, hm + 0x10u) : 0u;
    __orig_f_001F4290(ctx);
    if (is_entry && ctx->exit == EXIT_NONE && hm >= 0x00100000u) {
        uint32_t post_p = sub_rd32(ctx, hm + 0x08u);
        uint32_t post_a = sub_rd32(ctx, hm + 0x10u);
        if (post_p != pre_p || post_a != pre_a) {
            uint32_t head  = sub_rd32(ctx, hm + 0x04u);
            uint32_t fade  = sub_rd32(ctx, hm + 0x14u);
            uint32_t hide  = sub_rd32(ctx, ss + 0x138u);
            int16_t  layer = (int16_t)(sub_rd32(ctx, hm + 0x20u) & 0xFFFFu);
            uint32_t draws = g_hm_draw_calls;
            g_hm_draw_calls = 0u;
            fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_COMBAT,
                "[5E HELP] Tick hm=0x%08X head=0x%08X p:0x%08X->0x%08X a:0x%08X->0x%08X fade=%u hide=%u layer=%d draws=%u sub=%d",
                hm, head, pre_p, post_p, pre_a, post_a, fade, hide, (int)layer, draws, g_depth);
            fe5e_trace_json(FE5E_CAT_COMBAT, "help_tick",
                "\"hm\":\"0x%08X\",\"p0\":\"0x%08X\",\"p1\":\"0x%08X\",\"a0\":\"0x%08X\",\"a1\":\"0x%08X\",\"fade\":%u,\"hide\":%u,\"draws\":%u,\"sub\":%d",
                hm, pre_p, post_p, pre_a, post_a, fade, hide, draws, g_depth);
        }
    }
}
