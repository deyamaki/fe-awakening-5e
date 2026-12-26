#include "fe5e_actions.h"
#include <string.h>

void fe5e_actions_reset_all(Fe5eActionTable *t) {
    if (!t) return;
    memset(t, 0, sizeof(*t));
}

Fe5eUnitActionState *fe5e_actions_find(Fe5eActionTable *t, uint32_t unit_ptr) {
    if (!t || unit_ptr == 0u) return NULL;
    for (uint32_t i = 0; i < t->count; ++i) {
        if (t->entries[i].unit_ptr == unit_ptr) {
            return &t->entries[i];
        }
    }
    return NULL;
}

const Fe5eUnitActionState *fe5e_actions_find_const(const Fe5eActionTable *t, uint32_t unit_ptr) {
    if (!t || unit_ptr == 0u) return NULL;
    for (uint32_t i = 0; i < t->count; ++i) {
        if (t->entries[i].unit_ptr == unit_ptr) {
            return &t->entries[i];
        }
    }
    return NULL;
}

Fe5eUnitActionState *fe5e_actions_begin_turn_ex(Fe5eActionTable *t, uint32_t unit_ptr, int8_t max_mov, uint8_t max_actions) {
    if (!t || unit_ptr == 0u) return NULL;
    if (max_actions < 1u) max_actions = 1u;
    if (max_actions > 2u) max_actions = 2u;
    Fe5eUnitActionState *s = fe5e_actions_find(t, unit_ptr);
    if (!s) {
        if (t->count >= FE5E_MAX_ACTION_UNITS) {
            /* Overwrite oldest entry if ever saturated */
            s = &t->entries[0];
        } else {
            s = &t->entries[t->count++];
        }
    }
    s->unit_ptr           = unit_ptr;
    s->actions_max        = max_actions;
    s->actions_left       = max_actions;
    s->bonus_actions_left = 1u;
    s->reactions_left     = 1u;
    s->mov_spent          = 0;
    s->mov_spent_f        = 0.0f;
    s->mov_bonus          = 0;
    s->max_mov            = (max_mov >= 0) ? max_mov : 0;
    s->acted_this_turn    = 0u;
    s->dashed             = 0u;
    s->dash_pending       = 0u;
    s->dash_pending_bonus = 0;
    s->disengaged         = 0u;
    s->ai_kited           = 0u;
    s->used_free_mask     = 0u;
    s->paired_this_turn   = 0u;
    s->switch_bns_pending = 0u;
    s->switch_orig_lead   = 0u;
    return s;
}

Fe5eUnitActionState *fe5e_actions_begin_turn(Fe5eActionTable *t, uint32_t unit_ptr, int8_t max_mov) {
    return fe5e_actions_begin_turn_ex(t, unit_ptr, max_mov, 1u);
}

Fe5eUnitActionState *fe5e_actions_get_or_init_ex(Fe5eActionTable *t, uint32_t unit_ptr, int8_t max_mov, uint8_t max_actions) {
    if (max_actions < 1u) max_actions = 1u;
    if (max_actions > 2u) max_actions = 2u;
    Fe5eUnitActionState *s = fe5e_actions_find(t, unit_ptr);
    if (s) {
        if (max_mov > 0) s->max_mov = max_mov;
        fe5e_actions_sync_max_actions(s, max_actions);
        return s;
    }
    return fe5e_actions_begin_turn_ex(t, unit_ptr, max_mov, max_actions);
}

Fe5eUnitActionState *fe5e_actions_get_or_init(Fe5eActionTable *t, uint32_t unit_ptr, int8_t max_mov) {
    return fe5e_actions_get_or_init_ex(t, unit_ptr, max_mov, 1u);
}

void fe5e_actions_sync_max_actions(Fe5eUnitActionState *s, uint8_t live_max_actions) {
    if (!s) return;
    if (live_max_actions < 1u) live_max_actions = 1u;
    if (live_max_actions > 2u) live_max_actions = 2u;
    if (s->actions_max == 0u) s->actions_max = 1u;
    if (live_max_actions > s->actions_max) {
        /* Promoted mid-turn (e.g. Master Seal used on the battlefield) -> immediately grant extra Action! */
        uint8_t delta = (uint8_t)(live_max_actions - s->actions_max);
        s->actions_max   = live_max_actions;
        s->actions_left  = (uint8_t)(s->actions_left + delta);
        if (s->actions_left > live_max_actions) s->actions_left = live_max_actions;
    } else if (live_max_actions < s->actions_max) {
        s->actions_max = live_max_actions;
        if (s->actions_left > live_max_actions) s->actions_left = live_max_actions;
    }
}

void fe5e_actions_transfer_switch_ex(Fe5eActionTable *t, uint32_t old_lead, uint32_t new_lead, int8_t new_max_mov, uint8_t new_max_actions) {
    if (!t || old_lead == 0u || new_lead == 0u || old_lead == new_lead) return;
    if (new_max_actions < 1u) new_max_actions = 1u;
    if (new_max_actions > 2u) new_max_actions = 2u;
    Fe5eUnitActionState *old_s = fe5e_actions_find(t, old_lead);
    if (!old_s) return;

    Fe5eUnitActionState saved = *old_s;
    /* Preserve how many Actions were already spent this turn so switching between a Master Class (2)
     * and Base Class (1) neither grants free infinite actions nor erases the Master Class's 2nd Action! */
    uint8_t old_max   = (saved.actions_max >= 1u) ? saved.actions_max : 1u;
    uint8_t act_spent = (old_max > saved.actions_left) ? (uint8_t)(old_max - saved.actions_left) : 0u;
    uint8_t new_left  = (new_max_actions > act_spent) ? (uint8_t)(new_max_actions - act_spent) : 0u;

    /* Remove any stale entry for new_lead first to prevent duplicates */
    fe5e_actions_clear_unit(t, new_lead);
    old_s = fe5e_actions_find(t, old_lead);
    if (!old_s) return;

    int8_t eff_max = (new_max_mov >= 0) ? new_max_mov : saved.max_mov;
    /* Once any movement has been spent this turn, switching from a lower-Mov unit to a
     * higher-Mov partner (e.g. Chrom -> Frederick) must NEVER grant extra free movement! */
    if (saved.mov_spent_f > 0.05f || saved.mov_spent > 0) {
        float old_rem = fe5e_actions_remaining_mov_f(&saved, saved.max_mov);
        float new_tot = (float)(eff_max + saved.mov_bonus);
        float min_spent_f = new_tot - old_rem;
        if (min_spent_f > saved.mov_spent_f) {
            saved.mov_spent_f = min_spent_f;
            int ispent = (int)(min_spent_f + 0.001f);
            if (ispent > 30) ispent = 30;
            saved.mov_spent = (int8_t)ispent;
        }
    }

    /* Temporary BNS reserve on Switch:
     *   - Initiating a Switch from orig_lead temporarily reserves 1 BNS (blocks other Bonus Actions).
     *   - Switching BACK to switch_orig_lead clears the reserve and refunds BNS immediately! */
    if (saved.switch_bns_pending == 0u) {
        if (saved.bonus_actions_left > 0u) {
            saved.switch_bns_pending = 1u;
            saved.switch_orig_lead   = old_lead;
        }
    } else if (new_lead == saved.switch_orig_lead) {
        saved.switch_bns_pending = 0u;
        saved.switch_orig_lead   = 0u;
    }

    old_s->unit_ptr           = new_lead;
    old_s->actions_max        = new_max_actions;
    old_s->actions_left       = new_left;
    old_s->bonus_actions_left = saved.bonus_actions_left;
    old_s->reactions_left     = saved.reactions_left;
    old_s->mov_spent          = saved.mov_spent;
    old_s->mov_spent_f        = saved.mov_spent_f;
    old_s->mov_bonus          = saved.mov_bonus;
    old_s->max_mov            = eff_max;
    old_s->acted_this_turn    = saved.acted_this_turn;
    old_s->dashed             = saved.dashed;
    old_s->dash_pending       = saved.dash_pending;
    old_s->dash_pending_bonus = saved.dash_pending_bonus;
    old_s->disengaged         = saved.disengaged;
    old_s->ai_kited           = saved.ai_kited;
    old_s->used_free_mask     = saved.used_free_mask;
    old_s->paired_this_turn   = saved.paired_this_turn;
    old_s->switch_bns_pending = saved.switch_bns_pending;
    old_s->switch_orig_lead   = saved.switch_orig_lead;
}

void fe5e_actions_transfer_switch(Fe5eActionTable *t, uint32_t old_lead, uint32_t new_lead, int8_t new_max_mov) {
    Fe5eUnitActionState *old_s = fe5e_actions_find(t, old_lead);
    uint8_t fallback_max = (old_s && old_s->actions_max >= 1u) ? old_s->actions_max : 1u;
    fe5e_actions_transfer_switch_ex(t, old_lead, new_lead, new_max_mov, fallback_max);
}

void fe5e_actions_clear_unit(Fe5eActionTable *t, uint32_t unit_ptr) {
    if (!t || unit_ptr == 0u) return;
    for (uint32_t i = 0; i < t->count; ++i) {
        if (t->entries[i].unit_ptr == unit_ptr) {
            for (uint32_t j = i; j + 1u < t->count; ++j) {
                t->entries[j] = t->entries[j + 1u];
            }
            t->count--;
            return;
        }
    }
}

Fe5eActionCost fe5e_actions_classify_staff(uint16_t item_id) {
    if (item_id == FE5E_ITEM_PHYSIC) {
        return FE5E_COST_BONUS; /* Physic = 5e Healing Word (Bonus Action) */
    }
    return FE5E_COST_ACTION;
}

Fe5eActionCost fe5e_actions_classify_mind(uint8_t mind_id, uint16_t item_id, bool separate_is_bonus) {
    switch (mind_id) {
    case FE5E_MIND_WAIT:
    case FE5E_MIND_MOVE_WAIT:
        return FE5E_COST_END_TURN;

    case FE5E_MIND_SEPARATE:
        return separate_is_bonus ? FE5E_COST_BONUS : FE5E_COST_END_TURN;

    case FE5E_MIND_ATTACK:
    case FE5E_MIND_DANCE:
    case FE5E_MIND_PAIR_UP:
    case FE5E_MIND_HELP:
        return FE5E_COST_ACTION;

    case FE5E_MIND_STAFF:
        return fe5e_actions_classify_staff(item_id);

    case FE5E_MIND_ITEM_USE:
    case FE5E_MIND_RALLY:
    case FE5E_MIND_DOOR:
    case FE5E_MIND_CHEST:
    case FE5E_MIND_VISIT_1:
    case FE5E_MIND_VISIT_2:
        return FE5E_COST_BONUS;

    case FE5E_MIND_TALK:
    case FE5E_MIND_TRADE:
    case FE5E_MIND_SWITCH:
    case FE5E_MIND_TRANSFER:
        return FE5E_COST_FREE;

    default:
        return FE5E_COST_END_TURN;
    }
}

uint8_t fe5e_actions_effective_actions_left(const Fe5eUnitActionState *s) {
    if (!s) return 1u;
    if (s->dash_pending != 0u) {
        return (s->actions_left > 0u) ? (uint8_t)(s->actions_left - 1u) : 0u;
    }
    return s->actions_left;
}

uint8_t fe5e_actions_effective_bonus_left(const Fe5eUnitActionState *s) {
    if (!s) return 1u;
    if (s->switch_bns_pending != 0u) {
        return (s->bonus_actions_left > 0u) ? (uint8_t)(s->bonus_actions_left - 1u) : 0u;
    }
    return s->bonus_actions_left;
}

bool fe5e_actions_can_switch(const Fe5eUnitActionState *s) {
    if (s && s->paired_this_turn != 0u) return false;
    if (!fe5e_actions_can_pay(s, FE5E_COST_ACTION)) return false;
    if (s && s->switch_bns_pending != 0u) return true; /* Always allow switching BACK to original lead */
    return fe5e_actions_effective_bonus_left(s) > 0u;
}

bool fe5e_actions_commit_switch_bns(Fe5eUnitActionState *s) {
    if (!s || s->switch_bns_pending == 0u) return false;
    if (s->bonus_actions_left > 0u) {
        s->bonus_actions_left--;
    }
    s->switch_bns_pending = 0u;
    s->switch_orig_lead   = 0u;
    return true;
}

bool fe5e_actions_lead_can_pay_pairup(
    const Fe5eUnitActionState *lead_st,
    int8_t lead_full_mov,
    Fe5ePairUpLeadCost mode,
    bool lead_already_done
) {
    if (lead_already_done) return true;
    if (mode == FE5E_PAIRUP_COST_BONUS) {
        return fe5e_actions_effective_bonus_left(lead_st) > 0u;
    }
    /* FE5E_PAIRUP_COST_HALF_MOV: Lead must have >= 50% of max movement left (or 0 ACT left) */
    if (!lead_st) return (lead_full_mov > 0);
    if (lead_st->actions_left == 0u) return true;
    float half_mov = 0.5f * (float)(lead_full_mov > 0 ? lead_full_mov : 0);
    return fe5e_actions_remaining_mov_f(lead_st, lead_full_mov) + 0.05f >= half_mov;
}

Fe5ePairUpLeadCost fe5e_actions_apply_pairup_lead_cost(
    Fe5eUnitActionState *lead_st,
    int8_t lead_full_mov,
    Fe5ePairUpLeadCost preferred_mode,
    bool lead_already_done
) {
    if (!lead_st) return preferred_mode;
    lead_st->paired_this_turn = 1u;
    if (lead_already_done) return preferred_mode;

    Fe5ePairUpLeadCost mode = preferred_mode;
    if (!fe5e_actions_lead_can_pay_pairup(lead_st, lead_full_mov, mode, false)) {
        Fe5ePairUpLeadCost alt = (mode == FE5E_PAIRUP_COST_BONUS)
                               ? FE5E_PAIRUP_COST_HALF_MOV
                               : FE5E_PAIRUP_COST_BONUS;
        if (fe5e_actions_lead_can_pay_pairup(lead_st, lead_full_mov, alt, false)) {
            mode = alt;
        } else {
            /* Exhausted lead (0 BNS & < 50% Mov): drain remaining mov to 0 cleanly */
            mode = FE5E_PAIRUP_COST_HALF_MOV;
        }
    }

    if (mode == FE5E_PAIRUP_COST_BONUS) {
        if (lead_st->bonus_actions_left > 0u) {
            lead_st->bonus_actions_left--;
        }
        lead_st->switch_bns_pending = 0u;
        lead_st->switch_orig_lead   = 0u;
    } else {
        float half_mov = 0.5f * (float)(lead_full_mov > 0 ? lead_full_mov : 0);
        if (half_mov > 0.0f) {
            fe5e_actions_spend_mov_f(lead_st, half_mov, lead_full_mov);
        }
    }
    return mode;
}

bool fe5e_actions_can_pay(const Fe5eUnitActionState *s, Fe5eActionCost cost) {
    if (!s) return true;
    switch (cost) {
    case FE5E_COST_FREE:
    case FE5E_COST_END_TURN:
        return true;
    case FE5E_COST_ACTION:
        return fe5e_actions_effective_actions_left(s) > 0u;
    case FE5E_COST_BONUS:
        return fe5e_actions_effective_bonus_left(s) > 0u;
    default:
        return true;
    }
}

int8_t fe5e_actions_total_mov(const Fe5eUnitActionState *s, int8_t live_full_mov) {
    int base = (live_full_mov >= 0) ? (int)live_full_mov : (s ? (int)s->max_mov : 0);
    int bonus = s ? (int)s->mov_bonus : 0;
    if (base < 0) base = 0;
    if (bonus < 0) bonus = 0;
    int tot = base + bonus;
    if (tot > 30) tot = 30;
    return (int8_t)tot;
}

int8_t fe5e_actions_remaining_mov(const Fe5eUnitActionState *s, int8_t live_full_mov) {
    int tot = (int)fe5e_actions_total_mov(s, live_full_mov);
    int spent = s ? (int)s->mov_spent : 0;
    if (spent < 0) spent = 0;
    int rem = tot - spent;
    if (rem < 0) rem = 0;
    if (rem > 30) rem = 30;
    return (int8_t)rem;
}

float fe5e_actions_remaining_mov_f(const Fe5eUnitActionState *s, int8_t live_full_mov) {
    float tot = (float)fe5e_actions_total_mov(s, live_full_mov);
    float spent = 0.0f;
    if (s) {
        spent = (s->mov_spent_f > (float)s->mov_spent) ? s->mov_spent_f : (float)s->mov_spent;
        if (spent < 0.0f) spent = 0.0f;
    }
    float rem = tot - spent;
    if (rem < 0.0f) rem = 0.0f;
    if (rem > 30.0f) rem = 30.0f;
    return rem;
}

void fe5e_actions_spend_mov_f(Fe5eUnitActionState *s, float move_cost_units, int8_t live_full_mov) {
    if (!s || move_cost_units <= 0.0f) return;
    if (live_full_mov >= 0) s->max_mov = live_full_mov;
    float tot = (float)fe5e_actions_total_mov(s, live_full_mov);
    float base_spent = (s->mov_spent_f > (float)s->mov_spent) ? s->mov_spent_f : (float)s->mov_spent;
    float ns = base_spent + move_cost_units;
    if (tot > 0.0f && ns > tot) ns = tot;
    if (ns < 0.0f) ns = 0.0f;
    s->mov_spent_f = ns;
    int ispent = (int)(ns + 0.001f);
    if (ispent > 30) ispent = 30;
    s->mov_spent = (int8_t)ispent;
}

bool fe5e_actions_apply_dash(Fe5eUnitActionState *s, int8_t move_cost, int8_t full_mov) {
    if (!s || s->actions_left == 0u || s->dashed != 0u) return false;
    if (full_mov >= 0) s->max_mov = full_mov;
    int base = (int)s->max_mov;
    if (base < 1) base = 1;

    /* Add +base Mov to this turn's movement pool FIRST, then deduct move_cost walked to menu */
    int nb = (int)s->mov_bonus + base;
    if (nb > 20) nb = 20;
    s->mov_bonus = (int8_t)nb;

    if (move_cost > 0) {
        int tot = (int)fe5e_actions_total_mov(s, full_mov);
        int ns = (int)s->mov_spent + (int)move_cost;
        if (ns > tot) ns = tot;
        s->mov_spent = (int8_t)ns;
    }
    s->actions_left--;
    fe5e_actions_commit_switch_bns(s);
    s->dashed = 1u;
    s->dash_pending = 0u;
    s->dash_pending_bonus = 0;
    if (s->acted_this_turn < 255u) s->acted_this_turn++;
    return true;
}

bool fe5e_actions_begin_dash_preview(Fe5eUnitActionState *s, int8_t move_cost, int8_t full_mov) {
    if (!s || s->actions_left == 0u || s->dashed != 0u || s->dash_pending != 0u) return false;
    if (full_mov >= 0) s->max_mov = full_mov;
    int base = (int)s->max_mov;
    if (base < 1) base = 1;

    int old_bonus = (int)s->mov_bonus;
    int nb = old_bonus + base;
    if (nb > 20) nb = 20;
    int added = nb - old_bonus;
    s->mov_bonus = (int8_t)nb;

    if (move_cost > 0) {
        int tot = (int)fe5e_actions_total_mov(s, full_mov);
        int ns = (int)s->mov_spent + (int)move_cost;
        if (ns > tot) ns = tot;
        s->mov_spent = (int8_t)ns;
    }
    s->dash_pending       = 1u;
    s->dash_pending_bonus = (int8_t)added;
    return true;
}

bool fe5e_actions_cancel_dash_preview(Fe5eUnitActionState *s) {
    if (!s || s->dash_pending == 0u) return false;
    int nb = (int)s->mov_bonus - (int)s->dash_pending_bonus;
    if (nb < 0) nb = 0;
    s->mov_bonus          = (int8_t)nb;
    s->dash_pending       = 0u;
    s->dash_pending_bonus = 0;
    return true;
}

bool fe5e_actions_commit_dash_preview(Fe5eUnitActionState *s) {
    if (!s || s->dash_pending == 0u) return false;
    if (s->actions_left > 0u) s->actions_left--;
    fe5e_actions_commit_switch_bns(s);
    s->dashed             = 1u;
    s->dash_pending       = 0u;
    s->dash_pending_bonus = 0;
    if (s->acted_this_turn < 255u) s->acted_this_turn++;
    return true;
}

int fe5e_actions_cancel_all_pending_dashes(Fe5eActionTable *t) {
    if (!t) return 0;
    int cancelled = 0;
    for (uint32_t i = 0u; i < t->count; ++i) {
        if (fe5e_actions_cancel_dash_preview(&t->entries[i])) {
            cancelled++;
        }
    }
    return cancelled;
}

bool fe5e_actions_apply_disengage(Fe5eUnitActionState *s, int8_t move_cost, int8_t full_mov) {
    if (!s || s->actions_left == 0u || s->disengaged != 0u) return false;
    if (full_mov >= 0) s->max_mov = full_mov;
    if (move_cost > 0) {
        int tot = (int)fe5e_actions_total_mov(s, full_mov);
        int ns = (int)s->mov_spent + (int)move_cost;
        if (ns > tot) ns = tot;
        s->mov_spent = (int8_t)ns;
    }
    s->actions_left--;
    fe5e_actions_commit_switch_bns(s);
    s->disengaged = 1u;
    if (s->acted_this_turn < 255u) s->acted_this_turn++;
    return true;
}

bool fe5e_actions_apply_help(Fe5eUnitActionState *s, int8_t move_cost, int8_t full_mov) {
    if (!s || s->actions_left == 0u) return false;
    if (full_mov >= 0) s->max_mov = full_mov;
    if (move_cost > 0) {
        int tot = (int)fe5e_actions_total_mov(s, full_mov);
        int ns = (int)s->mov_spent + (int)move_cost;
        if (ns > tot) ns = tot;
        s->mov_spent = (int8_t)ns;
    }
    s->actions_left--;
    fe5e_actions_commit_switch_bns(s);
    if (s->acted_this_turn < 255u) s->acted_this_turn++;
    return true;
}

void fe5e_actions_apply_revived_bonus_only(Fe5eUnitActionState *s) {
    if (!s) return;
    s->actions_left       = 0u;
    s->bonus_actions_left = 1u;
    s->dash_pending       = 0u;
    s->dash_pending_bonus = 0;
}

void fe5e_actions_mark_free_used(Fe5eUnitActionState *s, uint8_t mask) {
    if (!s) return;
    s->used_free_mask |= (uint8_t)(mask & FE5E_FREE_ONCE_MASK);
}

bool fe5e_actions_has_used_free(const Fe5eUnitActionState *s, uint8_t bit) {
    return s != NULL && (s->used_free_mask & bit) != 0u;
}

bool fe5e_ai_should_dash(
    int8_t full_mov,
    int    nearest_hostile_dist,
    int    wpn_max_range,
    int    hp,
    int    max_hp,
    bool   has_attack_weapon
) {
    if (!has_attack_weapon) return false;
    if (full_mov < 2 || nearest_hostile_dist <= 0) return false;
    if (max_hp > 0 && hp * 2 <= max_hp) return false; /* Wounded enemies don't blindly Dash headfirst */

    int mov = (int)full_mov;
    int rng = (wpn_max_range >= 1) ? wpn_max_range : 1;

    if (rng <= 1) {
        /* Melee enemy: Dash when in the sweet spot where 2x Mov directly engages/pressures the party */
        return nearest_hostile_dist >= (mov + 2) && nearest_hostile_dist <= (2 * mov + 2);
    }

    /* Ranged enemy (Archer/Mage): only Dash if far outside normal shooting staging range */
    return nearest_hostile_dist >= (mov + rng + 4) && nearest_hostile_dist <= (2 * mov + rng + 2);
}

bool fe5e_actions_ai_consume_v2(
    Fe5eUnitActionState *s,
    uint8_t mind_id,
    uint16_t item_id,
    bool was_ai_dash,
    bool was_ai_disengage,
    bool was_ai_kite,
    bool allow_post_attack_kite,
    int8_t move_cost,
    float fm_move_cost,
    int8_t full_mov,
    bool *out_triggered_bonus_item,
    bool *out_triggered_extra_action,
    bool *out_triggered_kite
) {
    if (out_triggered_bonus_item)   *out_triggered_bonus_item   = false;
    if (out_triggered_extra_action) *out_triggered_extra_action = false;
    if (out_triggered_kite)         *out_triggered_kite         = false;
    if (!s) return false;
    if (full_mov >= 0) s->max_mov = full_mov;

    /* Hard safety guard so an AI unit can never take more than 4 sub-steps in a single turn */
    if (s->acted_this_turn >= 4u) {
        s->actions_left = 0u;
        s->bonus_actions_left = 0u;
        return false;
    }

    /* 0. Post-attack Split Movement Kite pass: deduct movement and cleanly end turn! */
    if (was_ai_kite) {
        if (fm_move_cost > 0.0f) {
            fe5e_actions_spend_mov_f(s, fm_move_cost, full_mov);
        } else if (move_cost > 0) {
            fe5e_actions_spend_mov_f(s, (float)move_cost, full_mov);
        }
        s->ai_kited = 1u;
        s->acted_this_turn++;
        s->actions_left = 0u;
        s->bonus_actions_left = 0u;
        return false;
    }

    /* 1. Single-pass AI Dash (Action): doubles Mov pool and spends 1 Action.
     *    Master Classes (actions_max == 2) retain their 2nd Action to Attack immediately after Dashing! */
    if (was_ai_dash) {
        if (s->actions_left > 0u && s->dashed == 0u) {
            int base = (s->max_mov >= 1) ? (int)s->max_mov : 1;
            int nb = (int)s->mov_bonus + base;
            if (nb > 20) nb = 20;
            s->mov_bonus = (int8_t)nb;
            s->dashed = 1u;
            s->actions_left--;
        } else {
            s->actions_left = 0u;
        }
        if (fm_move_cost > 0.0f) {
            fe5e_actions_spend_mov_f(s, fm_move_cost, full_mov);
        } else if (move_cost > 0) {
            fe5e_actions_spend_mov_f(s, (float)move_cost, full_mov);
        }
        s->acted_this_turn++;
        if (s->actions_left > 0u) {
            if (out_triggered_extra_action) *out_triggered_extra_action = true;
            return true;
        }
        s->bonus_actions_left = 0u;
        return false;
    }

    /* 1b. BG3 AI Disengage (Action): marks disengaged=1 (immune to OAs!), spends 1 Action.
     *     Master Classes (actions_max == 2) keep active for their 2nd Action (Disengage -> Clean Shot!) */
    if (was_ai_disengage) {
        s->disengaged = 1u;
        if (s->actions_left > 0u) s->actions_left--;
        if (fm_move_cost > 0.0f) {
            fe5e_actions_spend_mov_f(s, fm_move_cost, full_mov);
        } else if (move_cost > 0) {
            fe5e_actions_spend_mov_f(s, (float)move_cost, full_mov);
        }
        s->acted_this_turn++;
        if (s->actions_left > 0u) {
            if (out_triggered_extra_action) *out_triggered_extra_action = true;
            return true;
        }
        s->bonus_actions_left = 0u;
        return false;
    }

    /* Deduct movement walked on this sub-action */
    if (fm_move_cost > 0.0f) {
        fe5e_actions_spend_mov_f(s, fm_move_cost, full_mov);
    } else if (move_cost > 0) {
        fe5e_actions_spend_mov_f(s, (float)move_cost, full_mov);
    }
    s->acted_this_turn++;

    /* 2. Consumable potion/item or Bonus-Action Physic -> keep Action(s) so AI can still Attack or Dash! */
    bool is_bonus_cmd = (mind_id == FE5E_MIND_ITEM_USE) ||
                        (mind_id == FE5E_MIND_STAFF && item_id == FE5E_ITEM_PHYSIC);
    if (is_bonus_cmd && s->bonus_actions_left > 0u && s->actions_left > 0u) {
        s->bonus_actions_left--;
        if (out_triggered_bonus_item) *out_triggered_bonus_item = true;
        return true;
    }

    /* 3. Main Action (Attack / Action Staff / Dance): Master Classes (actions_max == 2) keep active for 2nd Action! */
    if (mind_id == FE5E_MIND_ATTACK || mind_id == FE5E_MIND_STAFF || mind_id == FE5E_MIND_DANCE) {
        if (s->actions_left > 0u) s->actions_left--;
        if (s->actions_left > 0u) {
            if (out_triggered_extra_action) *out_triggered_extra_action = true;
            return true;
        }
        /* BG3 Post-Attack Split Movement Kite / Reposition (Marksman / Arcanist / Skirmisher / Support) */
        if (allow_post_attack_kite && s->ai_kited == 0u &&
            fe5e_actions_remaining_mov_f(s, full_mov) >= 1.25f) {
            s->ai_kited = 1u;
            if (out_triggered_kite) *out_triggered_kite = true;
            return true;
        }
        s->bonus_actions_left = 0u;
        return false;
    }

    /* 4. Wait / Move-only / other non-combat mission -> finish AI turn cleanly (never loops!) */
    s->actions_left = 0u;
    s->bonus_actions_left = 0u;
    return false;
}

bool fe5e_actions_ai_consume_ex(
    Fe5eUnitActionState *s,
    uint8_t mind_id,
    uint16_t item_id,
    bool was_ai_dash,
    int8_t move_cost,
    float fm_move_cost,
    int8_t full_mov,
    bool *out_triggered_bonus_item,
    bool *out_triggered_extra_action
) {
    return fe5e_actions_ai_consume_v2(
        s, mind_id, item_id, was_ai_dash, false, false, false,
        move_cost, fm_move_cost, full_mov,
        out_triggered_bonus_item, out_triggered_extra_action, NULL
    );
}

bool fe5e_actions_ai_consume(
    Fe5eUnitActionState *s,
    uint8_t mind_id,
    int8_t move_cost,
    int8_t full_mov,
    bool *out_triggered_bonus_item
) {
    return fe5e_actions_ai_consume_ex(
        s, mind_id, 0u, false, move_cost, 0.0f, full_mov, out_triggered_bonus_item, NULL
    );
}

bool fe5e_actions_consume(
    Fe5eUnitActionState *s,
    Fe5eActionCost cost,
    int8_t move_cost,
    int8_t full_mov,
    bool has_usable_bonus,
    bool manual_end_turn
) {
    if (!s) return true;

    if (full_mov >= 0) {
        s->max_mov = full_mov;
    }
    if (move_cost > 0) {
        int tot = (int)fe5e_actions_total_mov(s, full_mov);
        int new_spent = (int)s->mov_spent + (int)move_cost;
        if (new_spent > 127) new_spent = 127;
        if (tot > 0 && new_spent > tot) {
            new_spent = tot;
        }
        s->mov_spent = (int8_t)new_spent;
    }
    if (s->acted_this_turn < 255u) s->acted_this_turn++;

    if (cost == FE5E_COST_END_TURN) {
        s->actions_left = 0u;
        s->bonus_actions_left = 0u;
        s->switch_bns_pending = 0u;
        s->switch_orig_lead   = 0u;
        return true;
    }

    if (cost == FE5E_COST_ACTION) {
        if (s->actions_left > 0u) s->actions_left--;
        fe5e_actions_commit_switch_bns(s);
    } else if (cost == FE5E_COST_BONUS) {
        if (s->bonus_actions_left > 0u) s->bonus_actions_left--;
    }

    int8_t rem_mov = fe5e_actions_remaining_mov(s, full_mov);

    /* Free actions (e.g. Talk) never auto-end the turn if the unit still has Action, Bonus, or Mov */
    if (s->actions_left > 0u) {
        return false;
    }

    /* Action is spent (actions_left == 0) */
    if (fe5e_actions_effective_bonus_left(s) > 0u) {
        if (manual_end_turn) {
            return false;
        }
        /* Smart Auto-End: keep active if movement remains OR unit has a usable Bonus Action */
        if (rem_mov > 0 || has_usable_bonus) {
            return false;
        }
        return true;
    }

    /* Both Action and Bonus Action are spent */
    if (manual_end_turn && rem_mov > 0) {
        return false;
    }
    return true;
}

const char *fe5e_action_cost_name(Fe5eActionCost cost) {
    switch (cost) {
    case FE5E_COST_FREE:     return "FREE";
    case FE5E_COST_ACTION:   return "ACTION";
    case FE5E_COST_BONUS:    return "BONUS";
    case FE5E_COST_END_TURN: return "END_TURN";
    default:                 return "UNKNOWN";
    }
}

const char *fe5e_mind_name(uint8_t mind_id, uint16_t item_id) {
    switch (mind_id) {
    case FE5E_MIND_WAIT:
    case FE5E_MIND_MOVE_WAIT: return "Wait";
    case FE5E_MIND_TALK:      return "Talk";
    case FE5E_MIND_ATTACK:    return "Attack";
    case FE5E_MIND_STAFF:     return (item_id == FE5E_ITEM_PHYSIC) ? "Physic" : "Staff";
    case FE5E_MIND_ITEM_USE:  return "Use Item";
    case FE5E_MIND_TRADE:     return "Trade";
    case FE5E_MIND_VISIT_1:
    case FE5E_MIND_VISIT_2:   return "Visit";
    case FE5E_MIND_DANCE:     return "Dance";
    case FE5E_MIND_RALLY:     return "Rally";
    case FE5E_MIND_DOOR:      return "Door";
    case FE5E_MIND_CHEST:     return "Chest";
    case FE5E_MIND_PAIR_UP:   return "Pair Up";
    case FE5E_MIND_SWITCH:    return "Switch";
    case FE5E_MIND_TRANSFER:  return "Transfer";
    case FE5E_MIND_SEPARATE:  return "Separate";
    default:                  return "Command";
    }
}
