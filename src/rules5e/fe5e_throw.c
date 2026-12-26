#include "fe5e_throw.h"
#include <string.h>

static Fe5eThrownTonicTable g_thrown_tonics;

Fe5eThrowItemInfo fe5e_throw_classify_item(uint16_t item_id, uint8_t uses) {
    Fe5eThrowItemInfo info;
    memset(&info, 0, sizeof(info));
    info.item_id = item_id;
    uint8_t n = (uses == 0u) ? 1u : uses;
    if (n > 10u) n = 10u; /* Safety cap against malformed durability */

    /* Healing Potions (whole-bottle throw: scales dice & flat bonus by remaining uses N!) */
    if (item_id >= 152u && item_id <= 154u) {
        uint8_t base_dice = 2u;
        int16_t base_flat = 2;
        const char *name  = "Vulnerary";
        if (item_id == 153u) {
            base_dice = 4u;
            base_flat = 4;
            name      = "Concoction";
        } else if (item_id == 154u) {
            base_dice = 8u;
            base_flat = 8;
            name      = "Elixir";
        }
        info.kind       = FE5E_THROW_POTION;
        info.uses       = n;
        info.dice_count = (uint8_t)(n * base_dice);
        info.dice_sides = 4u;
        info.flat_bonus = (int16_t)(n * base_flat);
        info.min_heal   = (int16_t)(info.dice_count + info.flat_bonus);
        info.max_heal   = (int16_t)(info.dice_count * info.dice_sides + info.flat_bonus);
        info.short_name = name;
        info.stat_abbr  = "HP";
        return info;
    }

    /* Stat Tonics (156..163): halved bonus on splash throw so group buffing isn't abusive */
    if (item_id >= 156u && item_id <= 163u) {
        static const char *const k_tonic_names[8] = {
            "HP Tonic", "Str Tonic", "Mag Tonic", "Skl Tonic",
            "Spd Tonic", "Lck Tonic", "Def Tonic", "Res Tonic"
        };
        static const char *const k_stat_abbrs[8] = {
            "HP", "STR", "MAG", "SKL", "SPD", "LCK", "DEF", "RES"
        };
        uint8_t st = (uint8_t)(item_id - 156u);
        info.kind        = FE5E_THROW_TONIC;
        info.uses        = 1u;
        info.tonic_stat  = st;
        info.tonic_bonus = (st == 0u) ? 2 : 1; /* Half of vanilla +5 HP -> +2; half of +2 stat -> +1 */
        info.short_name  = k_tonic_names[st];
        info.stat_abbr   = k_stat_abbrs[st];
        return info;
    }

    return info;
}

float fe5e_throw_calc_range(int str_stat) {
    if (str_stat < 0) str_stat = 0;
    float r = 3.50f + 0.12f * (float)str_stat;
    if (r < FE5E_THROW_MIN_RANGE) r = FE5E_THROW_MIN_RANGE;
    if (r > FE5E_THROW_MAX_RANGE) r = FE5E_THROW_MAX_RANGE;
    return r;
}

int32_t fe5e_throw_roll_potion(Fe5eRng *rng, const Fe5eThrowItemInfo *info) {
    if (!info || info->kind != FE5E_THROW_POTION) return 0;
    int32_t total = info->flat_bonus;
    if (!rng) {
        /* Deterministic expected average fallback if rng is NULL */
        total += ((int32_t)info->dice_count * ((int32_t)info->dice_sides + 1)) / 2;
        return total;
    }
    for (uint8_t i = 0u; i < info->dice_count; ++i) {
        total += (int32_t)fe5e_rng_roll_die(rng, info->dice_sides);
    }
    return (total < 1) ? 1 : total;
}

void fe5e_throw_tonics_reset(Fe5eThrownTonicTable *t) {
    if (!t) return;
    memset(t, 0, sizeof(*t));
}

bool fe5e_throw_tonic_apply(Fe5eThrownTonicTable *t, uint32_t unit_ptr, uint8_t stat_idx) {
    if (!t || unit_ptr == 0u || stat_idx >= 8u) return false;
    uint8_t bit = (uint8_t)(1u << stat_idx);
    for (uint32_t i = 0u; i < t->count; ++i) {
        if (t->entries[i].unit_ptr == unit_ptr) {
            if ((t->entries[i].stat_mask & bit) != 0u) return false;
            t->entries[i].stat_mask |= bit;
            return true;
        }
    }
    if (t->count >= FE5E_MAX_TONIC_UNITS) return false;
    t->entries[t->count].unit_ptr  = unit_ptr;
    t->entries[t->count].stat_mask = bit;
    t->count++;
    return true;
}

int8_t fe5e_throw_tonic_bonus(const Fe5eThrownTonicTable *t, uint32_t unit_ptr, uint8_t stat_idx) {
    if (!t || unit_ptr == 0u || stat_idx >= 8u) return 0;
    uint8_t bit = (uint8_t)(1u << stat_idx);
    for (uint32_t i = 0u; i < t->count; ++i) {
        if (t->entries[i].unit_ptr == unit_ptr) {
            if ((t->entries[i].stat_mask & bit) != 0u) {
                return (stat_idx == 0u) ? 2 : 1;
            }
            return 0;
        }
    }
    return 0;
}

Fe5eThrownTonicTable *fe5e_throw_global_tonics(void) {
    return &g_thrown_tonics;
}

void fe5e_throw_global_tonics_reset(void) {
    fe5e_throw_tonics_reset(&g_thrown_tonics);
}

int8_t fe5e_throw_global_tonic_bonus(uint32_t unit_ptr, uint8_t stat_idx) {
    return fe5e_throw_tonic_bonus(&g_thrown_tonics, unit_ptr, stat_idx);
}
