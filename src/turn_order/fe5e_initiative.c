#include "fe5e_hooks.h"
#include "fe5e_initiative.h"

#include <string.h>

void fe5e_initiative_init(void) {
#if FE5E_ENABLE_INITIATIVE_ORDER
    fe5e_log("TURN", "Initiative turn-order subsystem active");
#endif
}

static uint8_t faction_tiebreak_prio(uint8_t faction) {
    /* Player (0) wins ties over Ally (2) over Enemy (1), just like BG3 */
    if (faction == 0u) return 2u;
    if (faction == 2u) return 1u;
    return 0u;
}

typedef struct Fe5eChapterRound1PrioRule {
    const char *chapter_cid;
    const char *person_pid;
    uint8_t     priority;
} Fe5eChapterRound1PrioRule;

/*
 * Per-chapter Round-1 opening priority table:
 * Gives vulnerable starting/joining Player units 1 guaranteed turn at the top of
 * Round 1 before any enemy can act, then returns them to normal Initiative on Round 2+.
 */
static const Fe5eChapterRound1PrioRule k_chapter_round1_prio_rules[] = {
    /* Chapter 5 (The Exalt and the King): Ricken & Maribelle start isolated on the ridge */
    { "CID_005", "PID_\x83\x8a\x83\x71\x83\x67",             1u }, /* Ricken    (PID_リヒト) */
    { "CID_005", "PID_\x83\x7d\x83\x8a\x83\x41\x83\x78\x83\x8b", 1u }, /* Maribelle (PID_マリアベル) */
};

uint8_t fe5e_init_chapter_round1_priority(const char *chapter_cid, const char *person_pid) {
    if (!chapter_cid || !chapter_cid[0] || !person_pid || !person_pid[0]) return 0u;
    size_t count = sizeof(k_chapter_round1_prio_rules) / sizeof(k_chapter_round1_prio_rules[0]);
    for (size_t i = 0u; i < count; ++i) {
        if (strcmp(chapter_cid, k_chapter_round1_prio_rules[i].chapter_cid) == 0 &&
            strcmp(person_pid,  k_chapter_round1_prio_rules[i].person_pid)  == 0) {
            return k_chapter_round1_prio_rules[i].priority;
        }
    }
    return 0u;
}

bool fe5e_init_chapter_has_round1_priority(const char *chapter_cid) {
    if (!chapter_cid || !chapter_cid[0]) return false;
    size_t count = sizeof(k_chapter_round1_prio_rules) / sizeof(k_chapter_round1_prio_rules[0]);
    for (size_t i = 0u; i < count; ++i) {
        if (strcmp(chapter_cid, k_chapter_round1_prio_rules[i].chapter_cid) == 0) {
            return true;
        }
    }
    return false;
}

bool fe5e_init_should_defer_aggro_probe(
    const Fe5eInitQueue *q,
    const char *chapter_cid,
    bool advancing_active_group
) {
    if (!q || !q->initialized) {
        return fe5e_init_chapter_has_round1_priority(chapter_cid);
    }
    if (q->round > 1u) {
        return false;
    }
    for (uint32_t i = 0u; i < q->count; ++i) {
        if (q->entries[i].round1_priority > 0u && !q->entries[i].acted) {
            if (advancing_active_group && q->entries[i].in_active_group) {
                continue; /* This priority unit is finishing its opening turn right now */
            }
            return true;
        }
    }
    return false;
}

static bool entry_comes_before(const Fe5eInitEntry *a, const Fe5eInitEntry *b) {
    if (a->round1_priority != b->round1_priority) {
        return a->round1_priority > b->round1_priority;
    }
    if (a->score != b->score) return a->score > b->score;
    if (a->dex_stat != b->dex_stat) return a->dex_stat > b->dex_stat;
    uint8_t pa = faction_tiebreak_prio(a->faction);
    uint8_t pb = faction_tiebreak_prio(b->faction);
    if (pa != pb) return pa > pb;
    return a->unit_ptr < b->unit_ptr;
}

static void sort_queue(Fe5eInitQueue *q) {
    /* Stable insertion sort (N <= 128, fast and deterministic) */
    for (uint32_t i = 1; i < q->count; ++i) {
        Fe5eInitEntry key = q->entries[i];
        uint32_t j = i;
        while (j > 0 && entry_comes_before(&key, &q->entries[j - 1])) {
            q->entries[j] = q->entries[j - 1];
            j--;
        }
        q->entries[j] = key;
    }
}

void fe5e_init_reset(Fe5eInitQueue *q, uint8_t die_sides) {
    if (!q) return;
    memset(q, 0, sizeof(*q));
    q->die_sides = (die_sides == 20u) ? 20u : 4u; /* Default: BG3 1d4 + DEX Mod */
    q->round = 1u;
}

void fe5e_init_recompute_ranks(Fe5eInitQueue *q) {
    if (!q) return;
    /* Assign 1..K to all units still to act (active group first, then remaining queue order). */
    uint8_t rank = 1u;
    for (uint32_t i = 0; i < q->count; ++i) {
        if (q->entries[i].in_active_group) {
            q->entries[i].display_rank = rank++;
        } else {
            q->entries[i].display_rank = 0u;
        }
    }
    for (uint32_t i = 0; i < q->count; ++i) {
        if (!q->entries[i].in_active_group && !q->entries[i].acted) {
            q->entries[i].display_rank = rank++;
        }
    }
}

uint32_t fe5e_init_sync_units_ex(
    Fe5eInitQueue *q,
    Fe5eRng *rng,
    const Fe5eInitUnitInput *live_units,
    uint32_t live_count,
    Fe5eInitEntry *out_joined,
    uint32_t max_out_joined
) {
    if (!q) return 0u;
    if (q->die_sides != 4u && q->die_sides != 20u) {
        q->die_sides = 4u;
    }

    /* Snapshot previous queue so Pair-Up Switch & Separate preserve 1-Turn-Per-Pair economy */
    Fe5eInitEntry prev[FE5E_MAX_INIT_UNITS];
    uint32_t prev_count = q->count;
    if (prev_count > 0u) {
        memcpy(prev, q->entries, prev_count * sizeof(Fe5eInitEntry));
    }

    /* Resolve current-turn reference entry for the 5e/BG3 mid-round Slot Rule */
    bool has_ref = false;
    Fe5eInitEntry active_ref;
    memset(&active_ref, 0, sizeof(active_ref));
    if (q->initialized) {
        for (uint32_t i = 0u; i < prev_count; ++i) {
            if (prev[i].in_active_group) {
                active_ref = prev[i];
                has_ref = true;
                break;
            }
        }
        if (!has_ref && q->has_active_ref) {
            active_ref = q->last_active_ref;
            has_ref = true;
        }
    }

    /* 1. Keep live entries, or transfer a Pair Lead's slot to its partner on Pair-Up Switch */
    uint32_t dst = 0u;
    for (uint32_t i = 0; i < prev_count; ++i) {
        uint32_t uptr = prev[i].unit_ptr;
        int found = -1;
        for (uint32_t k = 0; k < live_count; ++k) {
            if (live_units[k].unit_ptr == uptr) {
                found = (int)k;
                break;
            }
        }
        if (found >= 0) {
            Fe5eInitEntry e = prev[i];
            e.partner_ptr     = live_units[found].partner_ptr;
            e.faction         = live_units[found].faction;
            e.dex_stat        = live_units[found].dex_stat;
            e.dex_mod         = (int8_t)fe5e_stat_to_mod(e.dex_stat);
            e.score           = (int16_t)e.die_roll + (int16_t)e.dex_mod;
            e.round1_priority = (q->round <= 1u) ? live_units[found].round1_priority : 0u;
            q->entries[dst++] = e;
            continue;
        }

        /*
         * Option 1 (1 Turn Per Pair Per Round — Switch Continuity):
         * If prev[i] moved to the Back of a Pair-Up (partner_ptr of a live Lead) AND that
         * new Lead was NOT already a solo unit in prev[], this was a Pair-Up Switch!
         * Transfer prev[i]'s exact queue slot (die_roll + acted + in_active_group) to the
         * new Lead so Switch -> Wait/Attack NEVER grants a second move in the same Round.
         */
        int switched_k = -1;
        for (uint32_t k = 0; k < live_count; ++k) {
            if (live_units[k].partner_ptr == uptr && live_units[k].unit_ptr != 0u) {
                bool lead_had_entry = false;
                for (uint32_t p = 0; p < prev_count; ++p) {
                    if (prev[p].unit_ptr == live_units[k].unit_ptr) {
                        lead_had_entry = true;
                        break;
                    }
                }
                if (!lead_had_entry) {
                    switched_k = (int)k;
                }
                break;
            }
        }
        if (switched_k >= 0) {
            Fe5eInitEntry e = prev[i];
            e.unit_ptr        = live_units[switched_k].unit_ptr;
            e.partner_ptr     = live_units[switched_k].partner_ptr;
            e.faction         = live_units[switched_k].faction;
            e.dex_stat        = live_units[switched_k].dex_stat;
            e.dex_mod         = (int8_t)fe5e_stat_to_mod(e.dex_stat);
            e.score           = (int16_t)e.die_roll + (int16_t)e.dex_mod;
            e.round1_priority = (q->round <= 1u) ? live_units[switched_k].round1_priority : 0u;
            q->entries[dst++] = e;
        }
    }
    q->count = dst;

    /* 2. Add any newly deployed / reinforcement / newly aggroed / separated units */
    uint32_t joined_count = 0u;
    for (uint32_t k = 0; k < live_count; ++k) {
        uint32_t uptr = live_units[k].unit_ptr;
        if (uptr == 0u) continue;
        bool exists = false;
        for (uint32_t i = 0; i < q->count; ++i) {
            if (q->entries[i].unit_ptr == uptr) {
                exists = true;
                break;
            }
        }
        if (!exists && q->count < FE5E_MAX_INIT_UNITS) {
            /* Rule A: If unit was just Separated/Dropped from an already-acted Pair Lead, mark acted=1 this Round */
            bool was_separated_acted = false;
            for (uint32_t p = 0; p < prev_count; ++p) {
                if (prev[p].partner_ptr == uptr && (prev[p].acted || prev[p].in_active_group)) {
                    was_separated_acted = true;
                    break;
                }
            }
            Fe5eInitEntry e;
            memset(&e, 0, sizeof(e));
            e.unit_ptr        = uptr;
            e.partner_ptr     = live_units[k].partner_ptr;
            e.faction         = live_units[k].faction;
            e.dex_stat        = live_units[k].dex_stat;
            e.dex_mod         = (int8_t)fe5e_stat_to_mod(e.dex_stat);
            e.die_roll        = rng ? fe5e_rng_roll_die(rng, q->die_sides) : 1u;
            e.score           = (int16_t)e.die_roll + (int16_t)e.dex_mod;
            e.round1_priority = (q->round <= 1u) ? live_units[k].round1_priority : 0u;
            e.in_active_group = 0u;

            if (was_separated_acted) {
                e.acted = 1u;
            } else if (q->initialized && has_ref) {
                if (e.faction == 0u) {
                    /* Player Fairness: arriving Player reinforcements can always act on arrival (e.g. Dash to safety!) */
                    e.acted = 0u;
                } else {
                    /* 5e / BG3 Mid-Round Slot Rule for Enemy/Ally reinforcements & newly aggroed packs:
                     * - Rolled HIGHER than current turn -> already missed its slot this round (acted=1, goes top of next round).
                     * - Rolled LOWER/AFTER current turn -> slots into this round later with visible turn order! */
                    e.acted = entry_comes_before(&e, &active_ref) ? 1u : 0u;
                }
            } else {
                e.acted = 0u;
            }

            q->entries[q->count++] = e;
            if (out_joined && joined_count < max_out_joined) {
                out_joined[joined_count] = e;
            }
            joined_count++;
        }
    }

    sort_queue(q);
    fe5e_init_recompute_ranks(q);
    return joined_count;
}

void fe5e_init_sync_units(
    Fe5eInitQueue *q,
    Fe5eRng *rng,
    const Fe5eInitUnitInput *live_units,
    uint32_t live_count
) {
    (void)fe5e_init_sync_units_ex(q, rng, live_units, live_count, NULL, 0u);
}

void fe5e_init_finish_active_group(Fe5eInitQueue *q) {
    if (!q) return;
    for (uint32_t i = 0; i < q->count; ++i) {
        if (q->entries[i].in_active_group) {
            q->entries[i].acted = 1u;
            q->entries[i].in_active_group = 0u;
        }
    }
    fe5e_init_recompute_ranks(q);
}

uint32_t fe5e_init_select_next_group(
    Fe5eInitQueue *q,
    bool linked_turns,
    bool *out_new_round
) {
    if (out_new_round) *out_new_round = false;
    if (!q || q->count == 0u) return 0u;

    for (uint32_t i = 0; i < q->count; ++i) {
        q->entries[i].in_active_group = 0u;
    }

    /* Find first un-acted entry in sorted Initiative order */
    int32_t start = -1;
    for (uint32_t i = 0; i < q->count; ++i) {
        if (!q->entries[i].acted) {
            start = (int32_t)i;
            break;
        }
    }

    /* Everyone acted this round -> start next Round! */
    if (start < 0) {
        q->round++;
        bool had_r1_prio = false;
        for (uint32_t i = 0; i < q->count; ++i) {
            q->entries[i].acted = 0u;
            if (q->entries[i].round1_priority != 0u) {
                q->entries[i].round1_priority = 0u;
                had_r1_prio = true;
            }
        }
        if (had_r1_prio) {
            /* Drop Round-1-only chapter priority and restore true rolled Initiative order for Round 2+ */
            sort_queue(q);
        }
        if (out_new_round) *out_new_round = true;
        start = 0;
    }

    uint8_t fac        = q->entries[start].faction;
    uint8_t start_prio = q->entries[start].round1_priority;
    q->active_faction  = fac;
    q->last_active_ref = q->entries[start];
    q->has_active_ref  = true;
    uint32_t selected  = 0u;

    for (uint32_t i = (uint32_t)start; i < q->count; ++i) {
        if (q->entries[i].acted) {
            continue;
        }
        if (q->entries[i].faction != fac) {
            break; /* Different faction interrupts BG3 Linked Turn! */
        }
        if (q->entries[i].round1_priority != start_prio) {
            break; /* Keep Round-1 chapter-priority opening group isolated from normal-priority units */
        }
        q->entries[i].in_active_group = 1u;
        selected++;
        if (!linked_turns) {
            break; /* Strict 1-unit-at-a-time mode */
        }
    }

    q->initialized = true;
    fe5e_init_recompute_ranks(q);
    return selected;
}

const Fe5eInitEntry *fe5e_init_find(const Fe5eInitQueue *q, uint32_t unit_ptr) {
    if (!q || unit_ptr == 0u) return NULL;
    for (uint32_t i = 0; i < q->count; ++i) {
        if (q->entries[i].unit_ptr == unit_ptr) {
            return &q->entries[i];
        }
    }
    return NULL;
}

uint32_t fe5e_init_active_lead_unit(const Fe5eInitQueue *q) {
    if (!q) return 0u;
    for (uint32_t i = 0; i < q->count; ++i) {
        if (q->entries[i].in_active_group) {
            return q->entries[i].unit_ptr;
        }
    }
    return 0u;
}

bool fe5e_init_is_unit_active(const Fe5eInitQueue *q, uint32_t unit_ptr) {
    const Fe5eInitEntry *e = fe5e_init_find(q, unit_ptr);
    return e != NULL && e->in_active_group != 0u;
}
