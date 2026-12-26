#include "fe5e_downed.h"
#include <string.h>

static Fe5eDownedEntry g_downed[FE5E_MAX_DOWNED_SLOTS];
static uint32_t        g_revived_bonus_only[FE5E_MAX_DOWNED_SLOTS];

void fe5e_downed_reset_map(void) {
    memset(g_downed, 0, sizeof(g_downed));
    memset(g_revived_bonus_only, 0, sizeof(g_revived_bonus_only));
}

static Fe5eDownedEntry *find_mut(uint32_t unit_ptr) {
    if (unit_ptr == 0u) return NULL;
    for (uint32_t i = 0u; i < FE5E_MAX_DOWNED_SLOTS; ++i) {
        if (g_downed[i].active && g_downed[i].unit_ptr == unit_ptr) {
            return &g_downed[i];
        }
    }
    return NULL;
}

bool fe5e_downed_is_downed(uint32_t unit_ptr) {
    return find_mut(unit_ptr) != NULL;
}

bool fe5e_downed_is_stabilized(uint32_t unit_ptr) {
    Fe5eDownedEntry *e = find_mut(unit_ptr);
    return (e != NULL && e->stabilized);
}

const Fe5eDownedEntry *fe5e_downed_get(uint32_t unit_ptr) {
    return find_mut(unit_ptr);
}

uint32_t fe5e_downed_count(void) {
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < FE5E_MAX_DOWNED_SLOTS; ++i) {
        if (g_downed[i].active) n++;
    }
    return n;
}

bool fe5e_downed_enter(uint32_t unit_ptr) {
    if (unit_ptr == 0u) return false;
    if (find_mut(unit_ptr) != NULL) return false;
    for (uint32_t i = 0u; i < FE5E_MAX_DOWNED_SLOTS; ++i) {
        if (!g_downed[i].active) {
            memset(&g_downed[i], 0, sizeof(g_downed[i]));
            g_downed[i].unit_ptr = unit_ptr;
            g_downed[i].active   = true;
            /* Clear any stale revived_bonus_only flag if knocked down again */
            fe5e_downed_consume_revived_bonus_only(unit_ptr);
            return true;
        }
    }
    return false;
}

bool fe5e_downed_clear(uint32_t unit_ptr) {
    Fe5eDownedEntry *e = find_mut(unit_ptr);
    if (!e) return false;
    memset(e, 0, sizeof(*e));
    return true;
}

bool fe5e_downed_needs_save_this_round(uint32_t unit_ptr, uint32_t round) {
    Fe5eDownedEntry *e = find_mut(unit_ptr);
    if (!e || e->stabilized) return false;
    if (round != 0u && e->last_roll_round == round) return false;
    return true;
}

Fe5eDeathSaveResult fe5e_downed_roll_save(
    Fe5eRng *rng,
    uint32_t unit_ptr,
    uint8_t  forced_d20,
    uint32_t round
) {
    Fe5eDeathSaveResult r;
    memset(&r, 0, sizeof(r));

    Fe5eDownedEntry *e = find_mut(unit_ptr);
    if (!e) {
        r.outcome = FE5E_DSAVE_NONE;
        return r;
    }
    if (e->stabilized) {
        r.outcome   = FE5E_DSAVE_STABILIZED;
        r.successes = e->successes;
        r.failures  = e->failures;
        return r;
    }

    uint8_t die = 10u;
    if (forced_d20 >= 1u && forced_d20 <= 20u) {
        die = forced_d20;
    } else if (rng) {
        die = fe5e_rng_roll_die(rng, 20u);
    }

    r.die = die;
    e->last_roll_round = round;

    if (die == 20u) {
        r.outcome   = FE5E_DSAVE_NAT20_UP;
        r.successes = 3u;
        r.failures  = e->failures;
        memset(e, 0, sizeof(*e));
        return r;
    }

    if (die == 1u) {
        e->failures = (uint8_t)(e->failures + 2u);
        if (e->failures > 3u) e->failures = 3u;
        r.successes = e->successes;
        r.failures  = e->failures;
        if (e->failures >= 3u) {
            r.outcome = FE5E_DSAVE_DEAD;
            memset(e, 0, sizeof(*e));
        } else {
            r.outcome = FE5E_DSAVE_CRIT_FAIL;
        }
        return r;
    }

    if (die >= 10u) {
        if (e->successes < 3u) e->successes++;
        r.successes = e->successes;
        r.failures  = e->failures;
        if (e->successes >= 3u) {
            e->stabilized = true;
            r.outcome = FE5E_DSAVE_STABILIZED;
        } else {
            r.outcome = FE5E_DSAVE_SUCCESS;
        }
        return r;
    }

    /* 2..9 -> +1 Failure */
    if (e->failures < 3u) e->failures++;
    r.successes = e->successes;
    r.failures  = e->failures;
    if (e->failures >= 3u) {
        r.outcome = FE5E_DSAVE_DEAD;
        memset(e, 0, sizeof(*e));
    } else {
        r.outcome = FE5E_DSAVE_FAIL;
    }
    return r;
}

void fe5e_downed_mark_revived_bonus_only(uint32_t unit_ptr) {
    if (unit_ptr == 0u) return;
    for (uint32_t i = 0u; i < FE5E_MAX_DOWNED_SLOTS; ++i) {
        if (g_revived_bonus_only[i] == unit_ptr) return;
    }
    for (uint32_t i = 0u; i < FE5E_MAX_DOWNED_SLOTS; ++i) {
        if (g_revived_bonus_only[i] == 0u) {
            g_revived_bonus_only[i] = unit_ptr;
            return;
        }
    }
}

bool fe5e_downed_has_revived_bonus_only(uint32_t unit_ptr) {
    if (unit_ptr == 0u) return false;
    for (uint32_t i = 0u; i < FE5E_MAX_DOWNED_SLOTS; ++i) {
        if (g_revived_bonus_only[i] == unit_ptr) return true;
    }
    return false;
}

bool fe5e_downed_consume_revived_bonus_only(uint32_t unit_ptr) {
    if (unit_ptr == 0u) return false;
    for (uint32_t i = 0u; i < FE5E_MAX_DOWNED_SLOTS; ++i) {
        if (g_revived_bonus_only[i] == unit_ptr) {
            g_revived_bonus_only[i] = 0u;
            return true;
        }
    }
    return false;
}

bool fe5e_downed_should_clamp_lethal(
    bool     enabled,
    uint8_t  defender_faction,
    uint32_t defender_unit_ptr,
    int32_t  hp_before,
    int32_t  dmg,
    int32_t *out_clamped_dmg
) {
    if (!enabled) return false;
    if (defender_faction != 0u) return false; /* Blue Player units only */
    if (defender_unit_ptr == 0u) return false;
    if (fe5e_downed_is_downed(defender_unit_ptr)) return false; /* Already Downed -> Coup-de-Grace! */
    if (hp_before < 1 || dmg < hp_before) return false;

    if (out_clamped_dmg) {
        *out_clamped_dmg = hp_before - 1;
    }
    return true;
}

int32_t fe5e_downed_adjust_heal_amount(uint32_t unit_ptr, int32_t rolled_heal) {
    if (!fe5e_downed_is_downed(unit_ptr)) return rolled_heal;
    /* Downed unit sits at 1 HP proxy (= 0 HP). Adding (rolled_heal - 1) lands HP cleanly at rolled_heal! */
    if (rolled_heal <= 1) return 0;
    return rolled_heal - 1;
}

bool fe5e_downed_check_tpk(const uint32_t *living_player_units, uint32_t living_count) {
    if (!living_player_units || living_count == 0u) return false;
    for (uint32_t i = 0u; i < living_count; ++i) {
        if (living_player_units[i] == 0u) continue;
        if (!fe5e_downed_is_downed(living_player_units[i])) {
            return false;
        }
    }
    return true;
}
