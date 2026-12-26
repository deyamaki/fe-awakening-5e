#ifndef FE5E_THROW_H
#define FE5E_THROW_H

#include "fe5e_rules.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Fire Emblem: Awakening 5e — BG3 Item Throwing Rules & Half-Tonic Buff Table
 *
 * Pure C rules module (zero dependency on recomp.h / Context*), 100% unit-testable.
 *
 * Rules:
 *   - Cost: Main Action (`Action -> Throw -> [Item]`).
 *   - Healing Potions (Vulnerary 152, Concoction 153, Elixir 154):
 *       Throws the ENTIRE bottle (consumes all N remaining uses in the slot),
 *       scaling the healing dice by N:
 *         * Vulnerary  (N uses): N * (2d4 + 2)  -> e.g. 2 uses = 4d4 + 4
 *         * Concoction (N uses): N * (4d4 + 4)
 *         * Elixir     (N uses): N * (8d4 + 8)
 *       Splashes in a 1.65u (~2.5m) radius, healing all friendly units and
 *       reviving any BG3 Downed allies inside the splash (BNS + MOV ready!).
 *   - Stat Tonics (HP..Res Tonics, Item IDs 156..163):
 *       Splashes in a 1.65u radius at HALF strength (non-stacking per stat/map)
 *       so multi-ally tonic throwing cannot be abused:
 *         * HP Tonic  (156): +2 Max HP (+2 current HP if alive)
 *         * Str..Res  (157..163): +1 to that stat for the current map
 * ============================================================================ */

#define FE5E_THROW_SPLASH_RADIUS  1.65f /* Splash radius in world units (~2.5m) */
#define FE5E_THROW_MIN_RANGE      4.00f /* Minimum throw range (6.0m) */
#define FE5E_THROW_MAX_RANGE      7.50f /* Maximum throw range (11.25m) */
#define FE5E_MAX_TONIC_UNITS      128

typedef enum Fe5eThrowKind {
    FE5E_THROW_NONE   = 0,
    FE5E_THROW_POTION = 1, /* Whole-bottle splash heal + Downed revive */
    FE5E_THROW_TONIC  = 2, /* Half-strength splash stat tonic for the map */
} Fe5eThrowKind;

typedef struct Fe5eThrowItemInfo {
    Fe5eThrowKind kind;
    uint16_t      item_id;
    uint8_t       uses;        /* Remaining uses thrown (>= 1) */
    uint8_t       dice_count;  /* Total dice rolled for potions (uses * base_dice) */
    uint8_t       dice_sides;  /* 4 for BG3 healing potions */
    int16_t       flat_bonus;  /* Total flat bonus for potions (uses * base_flat) */
    int16_t       min_heal;
    int16_t       max_heal;
    uint8_t       tonic_stat;  /* 0=HP, 1=Str, 2=Mag, 3=Skl, 4=Spd, 5=Lck, 6=Def, 7=Res */
    int8_t        tonic_bonus; /* +2 for HP Tonic, +1 for Str..Res Tonics (half strength!) */
    const char   *short_name;  /* e.g. "Vulnerary", "Str Tonic" */
    const char   *stat_abbr;   /* e.g. "HP", "STR", "MAG", ... (or "HP" for potions) */
} Fe5eThrowItemInfo;

typedef struct Fe5eThrownTonicEntry {
    uint32_t unit_ptr;
    uint8_t  stat_mask; /* Bit (1u << stat_idx) for stat_idx 0..7 active this map */
} Fe5eThrownTonicEntry;

typedef struct Fe5eThrownTonicTable {
    uint32_t             count;
    Fe5eThrownTonicEntry entries[FE5E_MAX_TONIC_UNITS];
} Fe5eThrownTonicTable;

/* Classify an Awakening item_id + remaining uses into a BG3 throwable item.
 * Returns kind == FE5E_THROW_NONE if the item is not throwable in v1. */
Fe5eThrowItemInfo fe5e_throw_classify_item(uint16_t item_id, uint8_t uses);

/* Compute STR-scaled BG3 throw distance in world units (clamped 4.0u..7.5u). */
float fe5e_throw_calc_range(int str_stat);

/* Roll healing amount for a thrown whole-bottle potion (N * base dice). */
int32_t fe5e_throw_roll_potion(Fe5eRng *rng, const Fe5eThrowItemInfo *info);

/* ---- Per-Map Half-Strength Thrown Tonic Buff Table ---- */
void fe5e_throw_tonics_reset(Fe5eThrownTonicTable *t);

/* Apply half-strength thrown tonic for `stat_idx` (0..7) to `unit_ptr`.
 * Returns true if newly applied, false if unit already has this thrown tonic active. */
bool fe5e_throw_tonic_apply(Fe5eThrownTonicTable *t, uint32_t unit_ptr, uint8_t stat_idx);

/* Query active half-strength thrown tonic bonus (+2 for HP stat 0, +1 for stats 1..7, else 0). */
int8_t fe5e_throw_tonic_bonus(const Fe5eThrownTonicTable *t, uint32_t unit_ptr, uint8_t stat_idx);

/* Global runtime table (shared between Throw hooks and Unit::GetStat / GetMaxHp / 5e combat). */
Fe5eThrownTonicTable *fe5e_throw_global_tonics(void);
void   fe5e_throw_global_tonics_reset(void);
int8_t fe5e_throw_global_tonic_bonus(uint32_t unit_ptr, uint8_t stat_idx);

#ifdef __cplusplus
}
#endif

#endif /* FE5E_THROW_H */
