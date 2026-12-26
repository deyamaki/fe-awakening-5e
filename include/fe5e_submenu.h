#ifndef FE5E_SUBMENU_H
#define FE5E_SUBMENU_H

#include "recomp.h"
#include <stdbool.h>
#include <stdint.h>

/* ============================================================================
 * Fire Emblem: Awakening 5e — Reusable Right-Side Biased Cascading Submenu Engine
 *
 * General-purpose native Awakening submenu framework for Unit Command Menu
 * sub-options (e.g., Pair-Up Lead Cost, future Shove/Jump/Spell submenus):
 *   - Left-side parent menu: dims parent in place, aligns top submenu option
 *     directly beside the triggering parent row, and draws a mirrored
 *     right-side finger cursor pointing left into the submenu.
 *   - Right-side parent menu: smoothly slides & fades the parent menu across
 *     to the left-side anchor while gliding & fading the submenu in directly
 *     beside the triggering row (and smoothly glides the parent right back on B!).
 * ============================================================================ */

#define FE5E_SUBMENU_MAX_ITEMS 12
#define FE5E_SUBMENU_MAX_DEPTH 2

typedef void (*Fe5eSubMenuDecideFn)(Context *ctx, int item_index, void *user_data);

typedef struct Fe5eSubMenuItemSpec {
    const char *label;          /* Menu row label (ASCII -> UTF-16LE, used if label_utf16_ptr == 0) */
    const char *help;           /* Bottom help bar tooltip (ASCII -> UTF-16LE, used if help_utf16_ptr == 0) */
    uint32_t    label_utf16_ptr;/* Optional existing guest UTF-16LE string pointer (for native commands) */
    uint32_t    help_utf16_ptr; /* Optional existing guest UTF-16LE help pointer (for native commands) */
    bool        enabled;        /* true = selectable, false = grayed out */
} Fe5eSubMenuItemSpec;

typedef struct Fe5eSubMenuSpec {
    uint32_t             parent_item_obj;      /* Clicked MapUnitCommandItem* */
    uint32_t             parent_menu_fallback; /* Optional fallback MapUnitCommand* */
    int                  item_count;           /* 1 .. FE5E_SUBMENU_MAX_ITEMS */
    int                  initial_index;        /* Optional initial cursor row (0..item_count-1; <=0 => default) */
    bool                 instant;              /* true = snap directly into settled stacked state (zero slide/unfold) */
    Fe5eSubMenuItemSpec  items[FE5E_SUBMENU_MAX_ITEMS];
    Fe5eSubMenuDecideFn  on_decide;            /* Callback when player confirms an item */
    void                *user_data;            /* Passed verbatim to on_decide */
    uint32_t             decide_close_mask;    /* 0 => default 0x0110 (close submenu + parent) */
} Fe5eSubMenuSpec;

/* Reset state on map/chapter start or when parent menu closes. */
void fe5e_submenu_on_map_start(void);
void fe5e_submenu_on_parent_menu_init(Context *ctx, uint32_t menu_proc);
void fe5e_submenu_on_parent_menu_close(uint32_t menu_proc);

/* Open a reusable cascading submenu attached to spec->parent_item_obj.
 * Returns true if spawned cleanly (caller should return 0x0100 from parent Decide). */
bool fe5e_submenu_open(Context *ctx, const Fe5eSubMenuSpec *spec);

/* Helpers for 2-layer instant B-cancel restoration & deferred-break detection. */
uint32_t fe5e_submenu_get_top_menu(void);
void     fe5e_submenu_set_top_clicked_item(int item_idx);
bool     fe5e_submenu_is_deferred_breaking(void);

/* Per-frame Menu::Tick drivers (called from f_003D7D8C for every ticking Menu*).
 * on_menu_tick_pre returns true if the menu was cleanly broken (caller skips __orig). */
bool fe5e_submenu_on_menu_tick_pre(Context *ctx, uint32_t menu_proc);
void fe5e_submenu_on_menu_tick(Context *ctx, uint32_t menu_proc);

/* Mirrored right-side finger cursor renderer (called from f_003D745C).
 * Returns true if handled (caller skips __orig_f_003D745C). */
bool fe5e_submenu_handle_draw_cursor(
    Context *ctx,
    uint32_t menu_proc,
    int32_t  cursor_x,
    int32_t  cursor_y,
    uint32_t anim_t
);

/* Item vtable interceptors (invoked from Cheer / Cancel hooks).
 * Each returns true if obj belongs to the active Fe5eSubMenu. */
bool fe5e_submenu_handle_usability(Context *ctx, uint32_t obj, uint32_t *out_ret);
bool fe5e_submenu_handle_get_name(Context *ctx, uint32_t obj, uint32_t *out_ptr);
bool fe5e_submenu_handle_get_help(Context *ctx, uint32_t obj, uint32_t *out_ptr);
bool fe5e_submenu_handle_decide(Context *ctx, uint32_t obj, uint32_t *out_ret);
bool fe5e_submenu_handle_cancel(Context *ctx, uint32_t obj, uint32_t *out_ret);

#endif /* FE5E_SUBMENU_H */
