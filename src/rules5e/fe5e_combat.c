#include "fe5e_rules.h"
#include "fe5e_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Slice 1.6: Per-Weapon 5e Table (Compiled Defaults + Editable data/weapons_5e.json)
 * ============================================================================ */

static bool              g_weapon_table_enabled = true;
static bool              g_saves_enabled        = true;
static bool              g_healing_enabled      = true;
static Fe5eWeaponProfile g_weapon_runtime[256];
static bool              g_weapon_runtime_init  = false;

static void ensure_weapon_runtime_init(void) {
    if (g_weapon_runtime_init) return;
    memset(g_weapon_runtime, 0, sizeof(g_weapon_runtime));
    uint32_t n = g_fe5e_weapon_defaults_count;
    if (n > 256u) n = 256u;
    memcpy(g_weapon_runtime, g_fe5e_weapon_defaults, n * sizeof(Fe5eWeaponProfile));
    g_weapon_runtime_init = true;
}

void fe5e_weapons_set_enabled(bool enabled) {
    g_weapon_table_enabled = enabled;
}

bool fe5e_weapons_is_enabled(void) {
    return g_weapon_table_enabled;
}

const char *fe5e_damage_type_name(Fe5eDamageType dt) {
    switch (dt) {
    case FE5E_DMG_SLASHING:    return "Slashing";
    case FE5E_DMG_PIERCING:    return "Piercing";
    case FE5E_DMG_BLUDGEONING: return "Bludgeoning";
    case FE5E_DMG_FIRE:        return "Fire";
    case FE5E_DMG_LIGHTNING:   return "Lightning";
    case FE5E_DMG_COLD:        return "Cold";
    case FE5E_DMG_FORCE:       return "Force";
    case FE5E_DMG_RADIANT:     return "Radiant";
    case FE5E_DMG_NECROTIC:    return "Necrotic";
    default:                   return "None";
    }
}

static Fe5eDamageType parse_dmg_type_str(const char *s, size_t len) {
    if (len == 8 && strncmp(s, "Slashing", 8) == 0)    return FE5E_DMG_SLASHING;
    if (len == 8 && strncmp(s, "Piercing", 8) == 0)    return FE5E_DMG_PIERCING;
    if (len == 11 && strncmp(s, "Bludgeoning", 11) == 0) return FE5E_DMG_BLUDGEONING;
    if (len == 4 && strncmp(s, "Fire", 4) == 0)        return FE5E_DMG_FIRE;
    if (len == 9 && strncmp(s, "Lightning", 9) == 0)   return FE5E_DMG_LIGHTNING;
    if (len == 4 && strncmp(s, "Cold", 4) == 0)        return FE5E_DMG_COLD;
    if (len == 5 && strncmp(s, "Force", 5) == 0)       return FE5E_DMG_FORCE;
    if (len == 7 && strncmp(s, "Radiant", 7) == 0)     return FE5E_DMG_RADIANT;
    if (len == 8 && strncmp(s, "Necrotic", 8) == 0)    return FE5E_DMG_NECROTIC;
    return FE5E_DMG_NONE;
}

bool fe5e_weapons_reload_json(const char *path) {
    ensure_weapon_runtime_init();
    if (!path || !path[0]) return false;
    FILE *fp = fopen(path, "r");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(fp); return false; }
    fseek(fp, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return false; }
    size_t nr = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[nr] = '\0';

    const char *p = strstr(buf, "\"weapons\"");
    if (!p) { free(buf); return false; }
    while ((p = strstr(p, "\"item_id\"")) != NULL) {
        const char *obj_end = strchr(p, '}');
        if (!obj_end) break;
        const char *colon = strchr(p, ':');
        if (!colon || colon > obj_end) { p = obj_end + 1; continue; }
        int iid = atoi(colon + 1);
        if (iid > 0 && iid < 256) {
            Fe5eWeaponProfile wp = g_weapon_runtime[iid];
            const char *f;
            if ((f = strstr(p, "\"dice_count\"")) && f < obj_end && (f = strchr(f, ':')))
                wp.dice_count = (uint8_t)atoi(f + 1);
            if ((f = strstr(p, "\"dice_sides\"")) && f < obj_end && (f = strchr(f, ':')))
                wp.dice_sides = (uint8_t)atoi(f + 1);
            if ((f = strstr(p, "\"crit_threshold\"")) && f < obj_end && (f = strchr(f, ':')))
                wp.crit_threshold = (uint8_t)atoi(f + 1);
            if ((f = strstr(p, "\"damage_type\"")) && f < obj_end && (f = strchr(f, ':'))) {
                const char *q1 = strchr(f, '"');
                const char *q2 = (q1 && q1 < obj_end) ? strchr(q1 + 1, '"') : NULL;
                if (q1 && q2 && q2 < obj_end) {
                    wp.damage_type = parse_dmg_type_str(q1 + 1, (size_t)(q2 - q1 - 1));
                }
            }
            if ((f = strstr(p, "\"props\"")) && f < obj_end) {
                const char *lb = strchr(f, '[');
                const char *rb = (lb && lb < obj_end) ? strchr(lb, ']') : NULL;
                if (lb && rb && rb < obj_end) {
                    uint16_t mask = 0u;
                    if (strstr(lb, "\"finesse\"")    && strstr(lb, "\"finesse\"")    < rb) mask |= FE5E_WPROP_FINESSE;
                    if (strstr(lb, "\"ranged_dex\"") && strstr(lb, "\"ranged_dex\"") < rb) mask |= FE5E_WPROP_RANGED_DEX;
                    if (strstr(lb, "\"heavy\"")      && strstr(lb, "\"heavy\"")      < rb) mask |= FE5E_WPROP_HEAVY;
                    if (strstr(lb, "\"light\"")      && strstr(lb, "\"light\"")      < rb) mask |= FE5E_WPROP_LIGHT;
                    if (strstr(lb, "\"versatile\"")  && strstr(lb, "\"versatile\"")  < rb) mask |= FE5E_WPROP_VERSATILE;
                    if (strstr(lb, "\"reach\"")      && strstr(lb, "\"reach\"")      < rb) mask |= FE5E_WPROP_REACH;
                    if (strstr(lb, "\"thrown\"")     && strstr(lb, "\"thrown\"")     < rb) mask |= FE5E_WPROP_THROWN;
                    if (strstr(lb, "\"magic\"")      && strstr(lb, "\"magic\"")      < rb) mask |= FE5E_WPROP_MAGIC;
                    if (strstr(lb, "\"brave\"")      && strstr(lb, "\"brave\"")      < rb) mask |= FE5E_WPROP_BRAVE;
                    if (strstr(lb, "\"drain\"")      && strstr(lb, "\"drain\"")      < rb) mask |= FE5E_WPROP_DRAIN;
                    wp.props = mask;
                }
            }
            wp.valid = (wp.dice_count > 0u && wp.dice_sides > 0u) ? 1u : 0u;
            g_weapon_runtime[iid] = wp;
        }
        p = obj_end + 1;
    }
    free(buf);
    return true;
}

Fe5eWeaponProfile fe5e_weapon_lookup(uint16_t weapon_id) {
    Fe5eWeaponProfile empty = { 0, 0, 0, FE5E_DMG_NONE, FE5E_CRIT_NAT_ROLL, 0u };
    if (!g_weapon_table_enabled || weapon_id == 0u || weapon_id >= 256u) {
        return empty;
    }
    ensure_weapon_runtime_init();
    return g_weapon_runtime[weapon_id];
}

uint8_t fe5e_primary_attack_stat(const Fe5eUnitSnapshot *attacker, bool *out_used_dex) {
    if (out_used_dex) *out_used_dex = false;
    if (!attacker) return 0u;
    Fe5eWeaponProfile wp = fe5e_weapon_lookup(attacker->weapon_id);
    if (attacker->is_magic || (wp.valid && (wp.props & FE5E_WPROP_MAGIC))) {
        return attacker->fe_mag;
    }
    if (wp.valid && (wp.props & FE5E_WPROP_RANGED_DEX)) {
        if (out_used_dex) *out_used_dex = true;
        return attacker->fe_spd;
    }
    if (wp.valid && (wp.props & FE5E_WPROP_FINESSE)) {
        if (attacker->fe_spd > attacker->fe_str) {
            if (out_used_dex) *out_used_dex = true;
            return attacker->fe_spd;
        }
        return attacker->fe_str;
    }
    return attacker->fe_str;
}

const Fe5eWeaponHelpKey *fe5e_find_weapon_by_hkey(const char *hkey) {
    if (!hkey || strncmp(hkey, "MIID_H_", 7) != 0) return NULL;
    for (uint32_t i = 0; i < g_fe5e_weapon_hkeys_count; ++i) {
        if (strcmp(g_fe5e_weapon_hkeys[i].hkey, hkey) == 0) {
            return &g_fe5e_weapon_hkeys[i];
        }
    }
    return NULL;
}

bool fe5e_format_weapon_description(const Fe5eWeaponHelpKey *hk, char *out_buf, uint32_t buf_size) {
    if (!hk || !out_buf || buf_size < 32u) return false;
    Fe5eWeaponProfile wp = fe5e_weapon_lookup(hk->item_id);
    if (!wp.valid) return false;

    int32_t ench = fe5e_weapon_enchant_bonus(hk->wexp, hk->might);
    int32_t acc  = fe5e_weapon_acc_bonus(hk->item_id);
    uint32_t pos = 0u;
    pos += (uint32_t)snprintf(
        out_buf + pos, buf_size - pos, "%ud%u %s",
        (unsigned)wp.dice_count, (unsigned)wp.dice_sides,
        fe5e_damage_type_name(wp.damage_type)
    );
    if (ench > 0 && acc > 0 && pos + 18u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | +%d Hit/+%d Dmg", (int)(ench + acc), (int)ench);
    } else if (ench > 0 && pos + 8u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | +%d", (int)ench);
    } else if (acc > 0 && pos + 12u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | +%d Hit", (int)acc);
    }
    if ((wp.props & FE5E_WPROP_FINESSE) && pos + 12u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | Finesse");
    } else if ((wp.props & FE5E_WPROP_RANGED_DEX) && pos + 10u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | DEX");
    } else if ((wp.props & FE5E_WPROP_MAGIC) && pos + 10u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | MAG");
    } else if ((wp.props & FE5E_WPROP_HEAVY) && pos + 10u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | Heavy");
    }
    if ((wp.props & FE5E_WPROP_THROWN) && pos + 10u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | Thrown");
    }
    if (wp.crit_threshold < FE5E_CRIT_NAT_ROLL && pos + 14u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | Crit %u-20", (unsigned)wp.crit_threshold);
    }
    Fe5eSaveType st = fe5e_weapon_save_type(hk->item_id);
    if (st != FE5E_SAVE_NONE && pos + 18u < buf_size) {
        pos += (uint32_t)snprintf(out_buf + pos, buf_size - pos, " | %s Save (Half)", fe5e_save_type_name(st));
    }

    /* Second line for Slayer / Anti-Armor / Brave / Drain effects */
    char line2[96];
    line2[0] = '\0';
    size_t l2 = 0u;
    if (hk->eff_mask & FE5E_EFF_ARMORED) {
        l2 += (size_t)snprintf(line2 + l2, sizeof(line2) - l2, "Anti-Armor (-4AC, +3d6, ADV)");
    } else if (hk->eff_mask != 0u) {
        const char *tgt = (hk->eff_mask & FE5E_EFF_DRAGON)  ? "Dragon"
                        : (hk->eff_mask & FE5E_EFF_FLIER)   ? "Flier"
                        : (hk->eff_mask & FE5E_EFF_BEAST)   ? "Beast"
                        : "Monster";
        l2 += (size_t)snprintf(line2 + l2, sizeof(line2) - l2, "%s Slayer (+3d6, ADV)", tgt);
    }
    if ((wp.props & FE5E_WPROP_BRAVE) && l2 + 16u < sizeof(line2)) {
        l2 += (size_t)snprintf(line2 + l2, sizeof(line2) - l2, "%sTwin-Strike", l2 ? " | " : "");
    }
    if ((wp.props & FE5E_WPROP_DRAIN) && l2 + 14u < sizeof(line2)) {
        l2 += (size_t)snprintf(line2 + l2, sizeof(line2) - l2, "%sDrains HP", l2 ? " | " : "");
    }
    if (line2[0] != '\0' && pos + l2 + 2u < buf_size) {
        snprintf(out_buf + pos, buf_size - pos, "\n%s", line2);
    }
    return true;
}

static uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    if (x == 0) {
        x = 0x9E3779B9u;
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

void fe5e_rng_seed(Fe5eRng *rng, uint32_t seed) {
    rng->state = seed ? seed : 0xCAFEBABEu;
}

uint8_t fe5e_rng_roll_die(Fe5eRng *rng, uint8_t sides) {
    if (sides <= 1) {
        return 1;
    }
    /* Rejection sampling avoids modulo bias */
    uint32_t limit = (0xFFFFFFFFu / sides) * sides;
    uint32_t r;
    do {
        r = xorshift32(&rng->state);
    } while (r >= limit);
    return (uint8_t)((r % sides) + 1u);
}

/* ============================================================================
 * Authentic BG3 Class Armor Tiers & Promotion Table (All 83 Awakening Classes)
 * ============================================================================ */

Fe5eArmorTier fe5e_job_armor_tier(uint8_t job_idx) {
    switch (job_idx) {
    /* Heavy Armor: Knight, Paladin, Great Knight, General, Conqueror, Grima */
    case 10: case 11: /* Knight (M/F) */
    case 12: case 13: /* Paladin (M/F) */
    case 14: case 15: /* Great Knight (M/F) */
    case 16: case 17: /* General (M/F) */
    case 76:          /* Conqueror (Walhart) */
    case 78:          /* Grima */
        return FE5E_ARMOR_HEAVY;

    /* Unarmored Defense (BG3 Barbarian / Beastkin): 10 + Dex + Con(DEF) */
    case 18:          /* Barbarian */
    case 24:          /* Berserker */
    case 68:          /* Manakete */
    case 69: case 70: /* Taguel (M/F) */
        return FE5E_ARMOR_UNARMORED_DEF;

    /* Light Armor: Archer, Sniper, Myrmidon, Swordmaster, Thief, Assassin, Trickster, Troubadour, Valkyrie, Dancer, Lodestar */
    case 22: case 23: /* Archer (M/F) */
    case 30: case 31: /* Sniper (M/F) */
    case 32: case 33: /* Myrmidon (M/F) */
    case 34: case 35: /* Thief (M/F) */
    case 36: case 37: /* Swordmaster (M/F) */
    case 38: case 39: /* Assassin (M/F) */
    case 40: case 41: /* Trickster (M/F) */
    case 51:          /* Troubadour */
    case 58:          /* Valkyrie */
    case 67:          /* Dancer */
    case 77:          /* Lodestar */
        return FE5E_ARMOR_LIGHT;

    /* Unarmored / Robes: Priest, Cleric, Mage, Dark Mage, Sage, Sorcerer */
    case 52: case 53: /* Priest / Cleric */
    case 54: case 55: /* Mage (M/F) */
    case 56: case 57: /* Dark Mage (M/F) */
    case 61: case 62: /* Sage (M/F) */
    case 65: case 66: /* Sorcerer (M/F) */
        return FE5E_ARMOR_UNARMORED;

    /* Medium Armor: Lord, Tactician, Cavalier, Fighter, Merc, Hero, Fliers, War Monk/Cleric, Dark Knight, etc. */
    default:
        return FE5E_ARMOR_MEDIUM;
    }
}

bool fe5e_job_is_promoted(uint8_t job_idx) {
    switch (job_idx) {
    case 2: case 3:   /* Great Lord */
    case 6: case 7:   /* Grandmaster */
    case 12: case 13: /* Paladin */
    case 14: case 15: /* Great Knight */
    case 16: case 17: /* General */
    case 24: case 25: /* Berserker / Warrior */
    case 26: case 27: /* Hero */
    case 28: case 29: /* Bow Knight */
    case 30: case 31: /* Sniper */
    case 36: case 37: /* Swordmaster */
    case 38: case 39: /* Assassin */
    case 40: case 41: /* Trickster */
    case 43: case 44: /* Falcon Knight / Dark Flier */
    case 47: case 48: /* Wyvern Lord */
    case 49: case 50: /* Griffon Rider */
    case 58: case 59: case 60: /* Valkyrie / War Monk / War Cleric */
    case 61: case 62: /* Sage */
    case 63: case 64: /* Dark Knight */
    case 65: case 66: /* Sorcerer */
    case 75: case 76: case 78: /* Entombed / Conqueror / Grima */
        return true;
    default:
        return false;
    }
}

const char *fe5e_armor_tier_name(Fe5eArmorTier tier) {
    switch (tier) {
    case FE5E_ARMOR_UNARMORED:     return "Robes";
    case FE5E_ARMOR_LIGHT:         return "Light";
    case FE5E_ARMOR_MEDIUM:        return "Medium";
    case FE5E_ARMOR_HEAVY:         return "Heavy";
    case FE5E_ARMOR_UNARMORED_DEF: return "UnarmoredDef";
    default:                       return "Medium";
    }
}

bool fe5e_has_halfling_luck(uint8_t fe_lck) {
    return fe_lck >= FE5E_LUCKY_THRESHOLD;
}

/* ============================================================================
 * Slice 1.5b: Class-Role 5e Pair-Up Passives & d20 Dual Strike / Dual Guard
 * ============================================================================ */

Fe5ePartnerRole fe5e_partner_role(uint8_t job_idx) {
    switch (job_idx) {
    /* Healer / Support: Priest, Cleric, Troubadour, Valkyrie, War Monk/Cleric, Dancer */
    case 51:          /* Troubadour */
    case 52: case 53: /* Priest / Cleric */
    case 58:          /* Valkyrie */
    case 59: case 60: /* War Monk / War Cleric */
    case 67:          /* Dancer */
        return FE5E_PARTNER_HEALER;

    /* Heavy Armor: Knight, Paladin, Great Knight, General, Conqueror, Grima */
    case 10: case 11:
    case 12: case 13:
    case 14: case 15:
    case 16: case 17:
    case 76:
    case 78:
        return FE5E_PARTNER_HEAVY;

    /* Arcane Caster: Mage, Dark Mage, Sage, Sorcerer */
    case 54: case 55:
    case 56: case 57:
    case 61: case 62:
    case 65: case 66:
        return FE5E_PARTNER_ARCANE;

    /* Feral / Barbarian: Barbarian, Berserker, Manakete, Taguel */
    case 18:
    case 24:
    case 68:
    case 69: case 70:
        return FE5E_PARTNER_FERAL;

    /* Light / Striker: Archer, Sniper, Myrmidon, Swordmaster, Thief, Assassin, Trickster, Lodestar */
    case 22: case 23:
    case 30: case 31:
    case 32: case 33:
    case 34: case 35:
    case 36: case 37:
    case 38: case 39:
    case 40: case 41:
    case 77:
        return FE5E_PARTNER_STRIKER;

    /* Medium / Vanguard: Lord, Tactician, Cavalier, Merc, Hero, Fighter, Warrior, Fliers, Dark/Bow Knight, etc. */
    default:
        return FE5E_PARTNER_VANGUARD;
    }
}

const char *fe5e_partner_role_name(Fe5ePartnerRole role) {
    switch (role) {
    case FE5E_PARTNER_HEALER:   return "Healer";
    case FE5E_PARTNER_HEAVY:    return "Heavy";
    case FE5E_PARTNER_VANGUARD: return "Vanguard";
    case FE5E_PARTNER_STRIKER:  return "Striker";
    case FE5E_PARTNER_ARCANE:   return "Arcane";
    case FE5E_PARTNER_FERAL:    return "Feral";
    default:                    return "None";
    }
}

uint8_t fe5e_dual_dc_to_pct(uint8_t dc) {
    if (dc <= 1u)  return 100u;
    if (dc > 20u)  return 0u;
    return (uint8_t)((21u - dc) * 5u);
}

Fe5ePairUpBonus fe5e_compute_pairup_bonus_raw(uint8_t partner_job_idx, uint8_t support_rank, bool is_paired_up) {
    Fe5ePairUpBonus b;
    b.active         = is_paired_up;
    b.role           = is_paired_up ? fe5e_partner_role(partner_job_idx) : FE5E_PARTNER_NONE;
    b.support_rank   = (support_rank > 4u) ? 4u : support_rank;
    b.atk_bonus      = 0;
    b.bless_die      = 0;
    b.ac_bonus       = 0;
    b.dmg_reduction  = 0;
    b.dmg_bonus      = 0;
    b.dmg_dice_count = 0;
    b.dmg_dice_sides = 0;
    b.crit_threshold = FE5E_CRIT_NAT_ROLL;

    /*
     * Support-scaled 1d20 Dual Strike & Dual Guard DCs:
     *   Paired Up:
     *     Dual Strike: None=DC17 (20%), C=DC15 (30%), B=DC13 (40%), A=DC11 (50%), S=DC9  (60%)
     *     Dual Guard:  None=DC20 (5%),  C=DC19 (10%), B=DC18 (15%), A=DC17 (20%), S=DC16 (25%)
     *                  (Heavy Armor partners gain -1 Dual Guard DC / +5%!)
     *   Adjacent (NOT Paired Up — Option A):
     *     Dual Strike: +2 harder DC (-10%): None=DC19 (10%), C=DC17 (20%), B=DC15 (30%), A=DC13 (40%), S=DC11 (50%)
     *     Dual Guard:  DISABLED (DC 21 => 0% — Dual Guard is exclusive to Pair-Up!)
     *     Stat boosts & Class-Role 5e passives: NONE (exclusive to Pair-Up!)
     */
    static const uint8_t k_strike_dc[5] = { 17u, 15u, 13u, 11u,  9u };
    static const uint8_t k_guard_dc[5]  = { 20u, 19u, 18u, 17u, 16u };
    Fe5ePartnerRole r_any = fe5e_partner_role(partner_job_idx);
    if (!is_paired_up) {
        b.dual_strike_dc = (uint8_t)(k_strike_dc[b.support_rank] + 2u);
        b.dual_guard_dc  = 21u; /* 0% — no Dual Guard when standing separate */
        return b;
    }

    b.dual_strike_dc = k_strike_dc[b.support_rank];
    b.dual_guard_dc  = k_guard_dc[b.support_rank];
    if (r_any == FE5E_PARTNER_HEAVY && b.dual_guard_dc > 2u) {
        b.dual_guard_dc--;
    }

    /* Class-Role 5e Passives (strictly when Paired Up, scaling at None / C-B / A-S) */
    switch (b.role) {
    case FE5E_PARTNER_HEALER:
        if (b.support_rank == 0u) {
            b.atk_bonus = 1;                       /* None: +1 Atk */
        } else if (b.support_rank <= 2u) {
            b.bless_die = 4u;                      /* C/B: BG3 Bless (+1d4 Atk) */
        } else {
            b.bless_die = 4u;                      /* A/S: Bless (+1d4 Atk) + Shield of Faith (+1 AC) */
            b.ac_bonus  = 1;
        }
        break;

    case FE5E_PARTNER_HEAVY:
        if (b.support_rank == 0u) {
            b.ac_bonus = 1;                        /* None: +1 AC (Protection) */
        } else if (b.support_rank <= 2u) {
            b.ac_bonus = 2;                        /* C/B: +2 AC (Shield Wall) */
        } else {
            b.ac_bonus = 2;                        /* A/S: +2 AC + -1 dmg taken (Heavy Armor Master) */
            b.dmg_reduction = 1;
        }
        break;

    case FE5E_PARTNER_VANGUARD:
        if (b.support_rank == 0u) {
            b.dmg_bonus = 1;                       /* None: +1 Dmg */
        } else if (b.support_rank <= 2u) {
            b.dmg_dice_count = 1u;                 /* C/B: +1d4 Dmg (Coordinated Strike) */
            b.dmg_dice_sides = 4u;
        } else {
            b.dmg_dice_count = 1u;                 /* A/S: +1d6 Dmg (Battle Master) */
            b.dmg_dice_sides = 6u;
        }
        break;

    case FE5E_PARTNER_STRIKER:
        if (b.support_rank == 0u) {
            b.atk_bonus = 1;                       /* None: +1 Atk (Spotter) */
        } else if (b.support_rank <= 2u) {
            b.crit_threshold = 19u;                /* C/B: Crit 19-20 (Spot Weakness) */
        } else {
            b.crit_threshold = 19u;                /* A/S: Crit 19-20 + +1 Atk (Keen Precision) */
            b.atk_bonus = 1;
        }
        break;

    case FE5E_PARTNER_ARCANE:
        if (b.support_rank == 0u) {
            b.dmg_bonus = 1;                       /* None: +1 Dmg */
        } else if (b.support_rank <= 2u) {
            b.dmg_dice_count = 1u;                 /* C/B: +1d4 Dmg (Arcane Dip) */
            b.dmg_dice_sides = 4u;
        } else {
            b.dmg_dice_count = 1u;                 /* A/S: +1d4 Dmg + +1 Atk (Elemental Blade) */
            b.dmg_dice_sides = 4u;
            b.atk_bonus = 1;
        }
        break;

    case FE5E_PARTNER_FERAL:
        if (b.support_rank == 0u)      b.dmg_bonus = 2; /* None: +2 Dmg (Rage Echo) */
        else if (b.support_rank <= 2u) b.dmg_bonus = 3; /* C/B:  +3 Dmg (Brutal Partner) */
        else                           b.dmg_bonus = 4; /* A/S:  +4 Dmg (Savage Fury) */
        break;

    default:
        break;
    }

    return b;
}

Fe5ePairUpBonus fe5e_compute_pairup_bonus(const Fe5eUnitSnapshot *unit) {
    if (!unit || !unit->pair_active) {
        Fe5ePairUpBonus none;
        none.active         = false;
        none.role           = FE5E_PARTNER_NONE;
        none.support_rank   = 0u;
        none.atk_bonus      = 0;
        none.bless_die      = 0u;
        none.ac_bonus       = 0;
        none.dmg_reduction  = 0;
        none.dmg_bonus      = 0;
        none.dmg_dice_count = 0u;
        none.dmg_dice_sides = 0u;
        none.crit_threshold = FE5E_CRIT_NAT_ROLL;
        none.dual_strike_dc = 20u;
        none.dual_guard_dc  = 20u;
        return none;
    }
    return fe5e_compute_pairup_bonus_raw(unit->pair_job_idx, unit->pair_support_rank, true);
}

uint8_t fe5e_effective_crit_threshold(const Fe5eUnitSnapshot *attacker) {
    if (!attacker) return FE5E_CRIT_NAT_ROLL;
    uint8_t thr = fe5e_weapon_crit_threshold(attacker->weapon_crit);
    Fe5eWeaponProfile wp = fe5e_weapon_lookup(attacker->weapon_id);
    if (wp.valid && wp.crit_threshold >= 2u && wp.crit_threshold < thr) {
        thr = wp.crit_threshold;
    }
    Fe5ePairUpBonus pu = fe5e_compute_pairup_bonus(attacker);
    if (pu.active && pu.crit_threshold < thr) {
        thr = pu.crit_threshold;
    }
    if (attacker->aura_crit_bonus > 0u) {
        uint8_t dec = attacker->aura_crit_bonus;
        thr = (thr > dec) ? (uint8_t)(thr - dec) : 17u;
        if (thr < 17u) thr = 17u;
    }
    if (attacker->skill_crit_bonus > 0u) {
        uint8_t dec = attacker->skill_crit_bonus;
        thr = (thr > dec) ? (uint8_t)(thr - dec) : 17u;
        if (thr < 17u) thr = 17u;
    }
    uint8_t forge_crit = fe5e_forge_crit_bonus(attacker->forge_crit_pips);
    if (forge_crit > 0u) {
        thr = (thr > forge_crit) ? (uint8_t)(thr - forge_crit) : 17u;
        if (thr < 17u) thr = 17u;
    }
    return thr;
}

/*
 * Map FE: Awakening stat (typical range 0..50) to a bounded-accuracy 5e modifier.
 *   0..3   -> -2..-1
 *   4..8   ->  0
 *   9..20  -> +1..+4
 *   21..50 -> +4..+10 (compressed beyond 20 to preserve 5e bounded accuracy)
 */
int32_t fe5e_stat_to_mod(uint8_t fe_stat) {
    if (fe_stat <= 20) {
        return ((int32_t)fe_stat - 6) / 3;
    }
    return 4 + ((int32_t)fe_stat - 20) / 5;
}

/*
 * BG3-aligned Proficiency Bonus (+2 -> +4) so equal-level promoted units stay inside
 * 5e bounded accuracy (55-75% Normal, 80-93% Adv, 30-56% Dis) while overleveled units
 * still dominate lower-tier foes through higher stats, dice, Rank mastery & Crits.
 */
int32_t fe5e_proficiency_bonus(uint8_t level, bool is_promoted) {
    if (!is_promoted) {
        return (level >= 11u) ? 3 : 2;
    }
    return (level >= 11u) ? 4 : 3;
}

/*
 * Authentic BG3 / 5e Armor Class based on Class Armor Tier:
 *   - Heavy:        14..24 scaling from DEF, completely ignores low SPD!
 *   - Medium:       12..17 scaling from DEF + clamp(DexMod, 0, +2)
 *   - Light:        11 (base) / 12 (promoted) + full DexMod (uncapped)
 *   - Unarmored:    10 + full DexMod
 *   - UnarmoredDef: 10 + max(0, DexMod) + max(0, Con/DefMod) (BG3 Barbarian)
 * Plus Terrain Cover (+2 Forest, +4/+5 Fort/Throne), clamped [8..30].
 */
int32_t fe5e_compute_ac(const Fe5eUnitSnapshot *defender) {
    Fe5eArmorTier tier = fe5e_job_armor_tier(defender->class_id);
    int32_t dex_mod = fe5e_stat_to_mod(defender->fe_spd);
    int32_t def_mod = fe5e_stat_to_mod(defender->fe_def);
    bool promoted = (defender->is_promoted != 0) || fe5e_job_is_promoted(defender->class_id);
    int32_t ac = FE5E_BASE_UNARMORED_AC;

    switch (tier) {
    case FE5E_ARMOR_HEAVY: {
        /* Ring Mail (14) -> Chain (16) -> Splint (17) -> Plate (18) -> Magic Plate + Shield (20..24) */
        int32_t d = (int32_t)defender->fe_def;
        if (d <= 20) {
            ac = 14 + (d > 8 ? (d - 8) / 3 : 0);
        } else {
            ac = 18 + (d - 20) / 5;
        }
        break;
    }
    case FE5E_ARMOR_MEDIUM: {
        /* Hide (12) -> Chain Shirt (13) -> Scale (14) -> Half Plate (15..17) + Dex capped at +2 */
        int32_t d = (int32_t)defender->fe_def;
        int32_t arm_base = 12 + (d > 6 ? (d - 6) / 4 : 0);
        if (arm_base > 17) arm_base = 17;
        int32_t dex_cap = dex_mod;
        if (dex_cap < 0) dex_cap = 0;
        if (dex_cap > 2) dex_cap = 2;
        ac = arm_base + dex_cap;
        break;
    }
    case FE5E_ARMOR_LIGHT: {
        /* Leather (11) / Studded Leather (12) + full Dex */
        ac = (promoted ? 12 : 11) + dex_mod;
        break;
    }
    case FE5E_ARMOR_UNARMORED: {
        /* Robes: 10 + full Dex */
        ac = FE5E_BASE_UNARMORED_AC + dex_mod;
        break;
    }
    case FE5E_ARMOR_UNARMORED_DEF: {
        /* BG3 Barbarian / Beastkin: 10 + Dex + Con(DEF) */
        ac = FE5E_BASE_UNARMORED_AC + (dex_mod > 0 ? dex_mod : 0) + (def_mod > 0 ? def_mod : 0);
        break;
    }
    }

    ac += defender->terrain_ac_bonus;
    if (defender->pair_active) {
        Fe5ePairUpBonus pu = fe5e_compute_pairup_bonus(defender);
        ac += (int32_t)pu.ac_bonus;
    }
    ac += (int32_t)defender->aura_ac_mod;
    ac += (int32_t)defender->skill_ac_mod;
    if (ac < 8)  ac = 8;
    if (ac > 30) ac = 30;
    return ac;
}

uint8_t fe5e_remap_vanilla_wexp_threshold(uint8_t raw_wexp) {
    /* Disjoint idempotent mapping between vanilla (1/16/36/61/91) and padded (1/16/56/106/166) */
    if (raw_wexp == 0u) return 0u;
    if (raw_wexp >= FE5E_WEXP_A) return FE5E_WEXP_A;
    if (raw_wexp >= FE5E_WEXP_B) return FE5E_WEXP_B;
    if (raw_wexp >= 90u && raw_wexp <= 91u) return FE5E_WEXP_A; /* Vanilla A -> 166 */
    if (raw_wexp >= 60u && raw_wexp <= 61u) return FE5E_WEXP_B; /* Vanilla B -> 106 */
    if (raw_wexp >= FE5E_WEXP_C) return FE5E_WEXP_C;
    if (raw_wexp >= 35u && raw_wexp <= 36u) return FE5E_WEXP_C; /* Vanilla C -> 56  */
    if (raw_wexp >= 15u) return FE5E_WEXP_D;                    /* Vanilla/Padded D -> 16 */
    return FE5E_WEXP_E;
}

uint8_t fe5e_remap_vanilla_person_wexp(uint8_t vanilla_wexp) {
    /* Map vanilla Awakening PersonData+0x3E starting WEXP (0..91) onto the padded
     * 201-WEXP track so newly recruited units (e.g. Lon'qu C Sword = 36 -> 56,
     * Frederick B Lance = 61 -> 106, Say'ri A Sword = 91 -> 166) keep their exact
     * developer-intended weapon ranks and can wield their default weapons immediately. */
    if (vanilla_wexp == 0u) return 0u;
    if (vanilla_wexp < 16u) return vanilla_wexp;                                    /* E (1..15) -> E (1..15) */
    if (vanilla_wexp < 36u) return (uint8_t)(FE5E_WEXP_D + (vanilla_wexp - 16u));   /* D (16..35) -> D (16..35) */
    if (vanilla_wexp < 61u) return (uint8_t)(FE5E_WEXP_C + (vanilla_wexp - 36u));   /* C (36..60) -> C (56..80) */
    if (vanilla_wexp < 91u) return (uint8_t)(FE5E_WEXP_B + (vanilla_wexp - 61u));   /* B (61..90) -> B (106..135) */
    return FE5E_WEXP_A;                                                             /* A (91+)    -> A (166) */
}

int32_t fe5e_weapon_enchant_bonus(uint8_t weapon_wexp, uint8_t weapon_might) {
    /*
     * BG3 Weapon Enhancement Tiers (+0 / +1 / +2 / +3):
     *   Bronze/Iron (E/D)                          -> +0 (Common)
     *   Steel/Killer (C: padded 56 / vanilla 36)   -> +1 (Uncommon)
     *   Silver/High (B: padded 106 / vanilla 61)   -> +2 (Rare)
     *   Brave/Regalia (A: padded 166 / vanilla 91 or Prf mt>=13) -> +3 (Very Rare / Legendary)
     */
    uint8_t norm = fe5e_remap_vanilla_wexp_threshold(weapon_wexp);
    if (norm >= FE5E_WEXP_A) return 3;
    if (norm >= FE5E_WEXP_B) return 2;
    if (norm >= FE5E_WEXP_C) return 1;
    if (weapon_wexp <= 1u && weapon_might >= 13u) return 3;
    return 0;
}

int32_t fe5e_weapon_acc_bonus(uint16_t weapon_id) {
    switch (weapon_id) {
    case 103u: /* Elfire     (+1 Hit) */
    case 108u: /* Elthunder  (+1 Hit) */
    case 113u: /* Elwind     (+1 Hit) */
    case 104u: /* Arcfire    (+1 Hit on top of C-rank +1 enchant = +2 Hit / +1 Dmg) */
    case 109u: /* Arcthunder (+1 Hit on top of C-rank +1 enchant = +2 Hit / +1 Dmg) */
    case 114u: /* Arcwind    (+1 Hit on top of C-rank +1 enchant = +2 Hit / +1 Dmg) */
        return 1;
    default:
        return 0;
    }
}

Fe5eWeaponRankTier fe5e_wexp_to_rank_tier(uint8_t effective_wexp) {
    /* Padded 9-tier progression (no E+):
     * E(1..15), D(16..35), D+(36..55), C(56..80), C+(81..105),
     * B(106..135), B+(136..165), A(166..200), A+(201+) */
    if (effective_wexp >= FE5E_WEXP_MAX_A_PLUS) return FE5E_WRANK_A_PLUS;
    if (effective_wexp >= FE5E_WEXP_A)          return FE5E_WRANK_A;
    if (effective_wexp >= FE5E_WEXP_B_PLUS)     return FE5E_WRANK_B_PLUS;
    if (effective_wexp >= FE5E_WEXP_B)          return FE5E_WRANK_B;
    if (effective_wexp >= FE5E_WEXP_C_PLUS)     return FE5E_WRANK_C_PLUS;
    if (effective_wexp >= FE5E_WEXP_C)          return FE5E_WRANK_C;
    if (effective_wexp >= FE5E_WEXP_D_PLUS)     return FE5E_WRANK_D_PLUS;
    if (effective_wexp >= FE5E_WEXP_D)          return FE5E_WRANK_D;
    if (effective_wexp >= FE5E_WEXP_E)          return FE5E_WRANK_E;
    return FE5E_WRANK_NONE;
}

const char *fe5e_rank_tier_label(Fe5eWeaponRankTier tier) {
    switch (tier) {
    case FE5E_WRANK_E:      return "E";
    case FE5E_WRANK_D:      return "D";
    case FE5E_WRANK_D_PLUS: return "D+";
    case FE5E_WRANK_C:      return "C";
    case FE5E_WRANK_C_PLUS: return "C+";
    case FE5E_WRANK_B:      return "B";
    case FE5E_WRANK_B_PLUS: return "B+";
    case FE5E_WRANK_A:      return "A";
    case FE5E_WRANK_A_PLUS: return "A+";
    default:                return "-";
    }
}

bool fe5e_rank_tier_is_plus(Fe5eWeaponRankTier tier) {
    return tier == FE5E_WRANK_D_PLUS ||
           tier == FE5E_WRANK_C_PLUS ||
           tier == FE5E_WRANK_B_PLUS ||
           tier == FE5E_WRANK_A_PLUS;
}

uint8_t fe5e_weapon_effective_req_wexp(uint16_t weapon_id, uint8_t weapon_wexp) {
    if (weapon_wexp >= FE5E_WEXP_D) return fe5e_remap_vanilla_wexp_threshold(weapon_wexp);
    /* Signature Prf weapons with wexp=1 so Lords can equip them early still map to their true tier */
    switch (weapon_id) {
    case 16u: return FE5E_WEXP_A; /* Exalted Falchion  -> A-tier (A+ mastery) */
    case 17u: return FE5E_WEXP_B; /* Parallel Falchion -> B-tier (B+ mastery) */
    case 10u:                     /* Rapier            -> D-tier (D+ mastery) */
    case 15u: return FE5E_WEXP_D; /* Falchion          -> D-tier (D+ mastery) */
    default:  return weapon_wexp;
    }
}

Fe5eWeaponRankTier fe5e_weapon_mastery_tier(uint8_t unit_weapon_wexp, uint8_t weapon_req_wexp) {
    /* Tier-Matched 5e Proficiency: base letter unlocks equipping that weapon tier (+0 mastery);
     * reaching that weapon's own '+' sub-tier (or higher) unlocks its mastery bonus! */
    uint8_t req = fe5e_remap_vanilla_wexp_threshold(weapon_req_wexp);
    if (req >= FE5E_WEXP_A) {
        return (unit_weapon_wexp >= FE5E_WEXP_MAX_A_PLUS) ? FE5E_WRANK_A_PLUS : FE5E_WRANK_NONE;
    }
    if (req >= FE5E_WEXP_B) {
        return (unit_weapon_wexp >= FE5E_WEXP_B_PLUS) ? FE5E_WRANK_B_PLUS : FE5E_WRANK_NONE;
    }
    if (req >= FE5E_WEXP_C) {
        return (unit_weapon_wexp >= FE5E_WEXP_C_PLUS) ? FE5E_WRANK_C_PLUS : FE5E_WRANK_NONE;
    }
    if (req >= FE5E_WEXP_D) {
        return (unit_weapon_wexp >= FE5E_WEXP_D_PLUS) ? FE5E_WRANK_D_PLUS : FE5E_WRANK_NONE;
    }
    return FE5E_WRANK_NONE; /* E-rank weapons (Bronze / basic): no E+ tier */
}

int32_t fe5e_rank_atk_bonus_ex(uint8_t unit_weapon_wexp, uint8_t weapon_req_wexp) {
    /* Bounded Hit cap (max +1 Hit): B+ and A+ mastery grant +1 Attack Roll */
    Fe5eWeaponRankTier mt = fe5e_weapon_mastery_tier(unit_weapon_wexp, weapon_req_wexp);
    if (mt == FE5E_WRANK_A_PLUS || mt == FE5E_WRANK_B_PLUS) return 1;
    return 0;
}

int32_t fe5e_rank_dmg_bonus_ex(uint8_t unit_weapon_wexp, uint8_t weapon_req_wexp) {
    /* Damage-focused '+' mastery curve: D+:+1, C+:+2, B+:+2, A+:+3 */
    Fe5eWeaponRankTier mt = fe5e_weapon_mastery_tier(unit_weapon_wexp, weapon_req_wexp);
    switch (mt) {
    case FE5E_WRANK_A_PLUS: return 3;
    case FE5E_WRANK_B_PLUS: return 2;
    case FE5E_WRANK_C_PLUS: return 2;
    case FE5E_WRANK_D_PLUS: return 1;
    default:                return 0;
    }
}

int32_t fe5e_rank_atk_bonus(uint8_t unit_weapon_wexp) {
    /* Highest unlocked '+' Hit bonus for unit's current WEXP (B+/A+: +1) */
    if (unit_weapon_wexp >= FE5E_WEXP_B_PLUS) return 1;
    return 0;
}

int32_t fe5e_rank_dmg_bonus(uint8_t unit_weapon_wexp) {
    /* Highest unlocked '+' Dmg bonus for unit's current WEXP (D+:+1, C+/B+:+2, A+:+3) */
    if (unit_weapon_wexp >= FE5E_WEXP_MAX_A_PLUS) return 3;
    if (unit_weapon_wexp >= FE5E_WEXP_C_PLUS)     return 2;
    if (unit_weapon_wexp >= FE5E_WEXP_D_PLUS)     return 1;
    return 0;
}

int32_t fe5e_forge_dmg_bonus(uint8_t forge_mt_pips) {
    /* Bounded 5e Forging: +1 flat damage per Mt pip, capped at +3 */
    return (forge_mt_pips > FE5E_FORGE_MAX_MT_PIPS) ? (int32_t)FE5E_FORGE_MAX_MT_PIPS : (int32_t)forge_mt_pips;
}

int32_t fe5e_forge_hit_bonus(uint8_t forge_hit_pips) {
    /* Bounded 5e Forging: +1 Attack Roll (or +1 Save DC) per Hit pip, capped at +2 */
    return (forge_hit_pips > FE5E_FORGE_MAX_HIT_PIPS) ? (int32_t)FE5E_FORGE_MAX_HIT_PIPS : (int32_t)forge_hit_pips;
}

uint8_t fe5e_forge_crit_bonus(uint8_t forge_crit_pips) {
    /* Bounded 5e Forging: -1 Crit Threshold per Crit pip, capped at -2 (global floor 17-20) */
    return (forge_crit_pips > FE5E_FORGE_MAX_CRIT_PIPS) ? (uint8_t)FE5E_FORGE_MAX_CRIT_PIPS : forge_crit_pips;
}

uint8_t fe5e_weapon_crit_threshold(uint8_t weapon_crit) {
    /* Killer weapons / Ruin (native FE crit >= 25) -> BG3 Champion / Undermountain Crit on 19-20 */
    return (weapon_crit >= 25u) ? 19u : FE5E_CRIT_NAT_ROLL;
}

uint8_t fe5e_effective_match_mask(const Fe5eUnitSnapshot *attacker, const Fe5eUnitSnapshot *defender) {
    if (!attacker || !defender) return 0u;
    return (uint8_t)(attacker->weapon_eff_mask & defender->unit_type_mask);
}

int32_t fe5e_effective_ac_pierce(uint8_t eff_match_mask) {
    /* Anti-Armor (Armorslayer, Hammer, Heavy Spear, Rapier vs Armored) pierces -4 AC */
    return (eff_match_mask & FE5E_EFF_ARMORED) ? 4 : 0;
}

int32_t fe5e_effective_slayer_atk_bonus(uint8_t eff_match_mask) {
    /* Effective weapons grant Advantage (2d20) + 2d6 Slayer Dice rather than a flat +2 hit bonus */
    (void)eff_match_mask;
    return 0;
}

int32_t fe5e_compute_effective_ac(const Fe5eUnitSnapshot *attacker, const Fe5eUnitSnapshot *defender) {
    int32_t ac = fe5e_compute_ac(defender);
    uint8_t match = fe5e_effective_match_mask(attacker, defender);
    ac -= fe5e_effective_ac_pierce(match);
    if (ac < 8) ac = 8;
    return ac;
}

int32_t fe5e_compute_attack_bonus(const Fe5eUnitSnapshot *attacker) {
    bool promoted = (attacker->is_promoted != 0) || fe5e_job_is_promoted(attacker->class_id);
    int32_t prof = fe5e_proficiency_bonus(attacker->level, promoted);
    uint8_t primary_stat = fe5e_primary_attack_stat(attacker, NULL);
    int32_t primary_mod = fe5e_stat_to_mod(primary_stat);
    /* Precision bonus from SKL: +1 at SKL 15-29, +2 at SKL 30-44, +3 at SKL 45+ */
    int32_t skl_bonus = fe5e_stat_to_mod(attacker->fe_skl) / 3;
    int32_t ench = fe5e_weapon_enchant_bonus(attacker->weapon_wexp, attacker->weapon_might);
    int32_t wpn_acc = fe5e_weapon_acc_bonus(attacker->weapon_id);
    int32_t forge_hit = fe5e_forge_hit_bonus(attacker->forge_hit_pips);
    uint8_t req_wexp  = fe5e_weapon_effective_req_wexp(attacker->weapon_id, attacker->weapon_wexp);
    int32_t rank_atk  = fe5e_rank_atk_bonus_ex(attacker->unit_weapon_wexp, req_wexp);
    int32_t pair_atk = attacker->pair_active ? (int32_t)fe5e_compute_pairup_bonus(attacker).atk_bonus : 0;
    return prof + primary_mod + skl_bonus + ench + wpn_acc + forge_hit + rank_atk + pair_atk
         + (int32_t)attacker->aura_atk_mod + (int32_t)attacker->skill_atk_mod;
}

int32_t fe5e_compute_effective_attack_bonus(const Fe5eUnitSnapshot *attacker, const Fe5eUnitSnapshot *defender) {
    (void)defender;
    return fe5e_compute_attack_bonus(attacker);
}

Fe5eRollMode fe5e_resolve_roll_mode(int advantage_sources, int disadvantage_sources) {
    if (advantage_sources > 0 && disadvantage_sources > 0) {
        return FE5E_ROLL_NORMAL;
    }
    if (advantage_sources > 0) {
        return FE5E_ROLL_ADVANTAGE;
    }
    if (disadvantage_sources > 0) {
        return FE5E_ROLL_DISADVANTAGE;
    }
    return FE5E_ROLL_NORMAL;
}

/*
 * Awakening ItemData + 0x18 weapon_type:
 *   0 = Sword, 1 = Lance, 2 = Axe (3=Bow, 4=Tome, 5=Staff, 0xFF=Unarmed)
 * Fire Emblem Weapon Triangle: Sword > Axe > Lance > Sword.
 */
int8_t fe5e_weapon_triangle_dir(uint8_t atk_weapon_type, uint8_t def_weapon_type) {
    if (atk_weapon_type > 2u || def_weapon_type > 2u) {
        return 0;
    }
    if ((atk_weapon_type == 0u && def_weapon_type == 2u) || /* Sword > Axe */
        (atk_weapon_type == 2u && def_weapon_type == 1u) || /* Axe > Lance */
        (atk_weapon_type == 1u && def_weapon_type == 0u)) { /* Lance > Sword */
        return 1;
    }
    if ((atk_weapon_type == 2u && def_weapon_type == 0u) || /* Axe < Sword */
        (atk_weapon_type == 1u && def_weapon_type == 2u) || /* Lance < Axe */
        (atk_weapon_type == 0u && def_weapon_type == 1u)) { /* Sword < Lance */
        return -1;
    }
    return 0;
}

int8_t fe5e_compute_elevation_mod(float atk_ground_y, float def_ground_y, bool is_ranged) {
    if (!is_ranged) return 0;
    float dy = atk_ground_y - def_ground_y;
    if (dy >= FE5E_HIGH_GROUND_THRESHOLD)  return  FE5E_HIGH_GROUND_ATK_BONUS;
    if (dy <= -FE5E_HIGH_GROUND_THRESHOLD) return -FE5E_HIGH_GROUND_ATK_BONUS;
    return 0;
}

Fe5eMatchupModifiers fe5e_compute_matchup_modifiers(
    const Fe5eUnitSnapshot *attacker,
    const Fe5eUnitSnapshot *defender,
    bool enable_adv,
    Fe5eWtMode wt_mode,
    int force_roll_mode
) {
    Fe5eMatchupModifiers m;
    memset(&m, 0, sizeof(m));
    m.mode = FE5E_ROLL_NORMAL;

    if (attacker && defender) {
        m.eff_mask = fe5e_effective_match_mask(attacker, defender);
        /* An unconscious/Downed target cannot actively parry or enforce Weapon Triangle disadvantage */
        m.wt_dir   = defender->is_downed
                   ? 0
                   : fe5e_weapon_triangle_dir(attacker->weapon_type, defender->weapon_type);
    }

    if (wt_mode == FE5E_WT_PLUS_MINUS_2 && m.wt_dir != 0) {
        m.wt_atk_mod = (int8_t)(m.wt_dir * 2);
    }
    if (attacker) {
        m.elev_atk_mod = attacker->elevation_atk_mod;
    }

    if (force_roll_mode == 1) { /* FE5E_FORCE_MODE_NORMAL */
        m.mode = FE5E_ROLL_NORMAL;
        return m;
    }

    if (enable_adv) {
        if (defender && defender->is_downed) {
            /* BG3 / Coup-de-Grace: unconscious targets cannot impose Breaker/WT disadvantage */
            m.adv_sources++;
            m.downed_adv = true;
            m.mode = FE5E_ROLL_ADVANTAGE;
            m.canceled = false;
            return m;
        }
        if (m.eff_mask != 0u) {
            m.adv_sources++;
        }
        if (wt_mode == FE5E_WT_ADV_DIS) {
            if (m.wt_dir > 0)      m.adv_sources++;
            else if (m.wt_dir < 0) m.dis_sources++;
        }
        /* BG3 / 5e PHB Threatened: ranged attacks while within a hostile's melee reach have Disadvantage */
        if (attacker && attacker->is_threatened_ranged) {
            m.dis_sources++;
            m.threatened_disadv = true;
        }
        /* 5e Weapon Breakers: Advantage vs matched weapon; enemy Breaker imposes Disadvantage */
        if (attacker && attacker->skill_adv_breaker) {
            m.adv_sources++;
            m.breaker_adv = true;
        }
        if (attacker && attacker->skill_dis_breaker) {
            m.dis_sources++;
            m.breaker_dis = true;
        }
    }

    if (force_roll_mode == 2) m.adv_sources++; /* FE5E_FORCE_MODE_ADVANTAGE */
    if (force_roll_mode == 3) m.dis_sources++; /* FE5E_FORCE_MODE_DISADVANTAGE */

    m.canceled = (m.adv_sources > 0u && m.dis_sources > 0u);
    m.mode     = fe5e_resolve_roll_mode((int)m.adv_sources, (int)m.dis_sources);
    return m;
}

static uint8_t calc_d20_success_pct(int32_t successes, Fe5eRollMode mode, bool has_luck) {
    if (successes < 1)  successes = 1;
    if (successes > 19) successes = 19;

    /*
     * Single-die probability (out of 400):
     *   Normal: p = 20 * successes / 400
     *   Lucky (reroll Nat 1 once): p = (20 * successes + successes) / 400 = 21 * successes / 400
     */
    int64_t p400 = (int64_t)successes * (has_luck ? 21 : 20);
    int64_t q400 = 400 - p400;
    int64_t pct;

    if (mode == FE5E_ROLL_NORMAL) {
        pct = (p400 * 100 + 200) / 400;
    } else if (mode == FE5E_ROLL_ADVANTAGE) {
        /* 1 - (q/400)^2 */
        int64_t num = 160000 - q400 * q400;
        pct = (num * 100 + 80000) / 160000;
    } else {
        /* (p/400)^2 */
        int64_t num = p400 * p400;
        pct = (num * 100 + 80000) / 160000;
    }

    /* Cap at 99% since even double-1 with Halfling Luck can still miss (0.25%) */
    if (pct > 99) pct = 99;
    if (pct < 0)  pct = 0;
    return (uint8_t)pct;
}

uint8_t fe5e_calc_hit_chance_pct_ex(int32_t attack_bonus, int32_t target_ac, Fe5eRollMode mode, bool has_luck) {
    /* Need die >= needed. Nat 1 always misses, Nat 20 always hits => successes in [1..19]. */
    int32_t needed = target_ac - attack_bonus;
    int32_t successes;
    if (needed <= 2) {
        successes = 19; /* only Nat 1 misses */
    } else if (needed >= 20) {
        successes = 1;  /* only Nat 20 hits */
    } else {
        successes = 21 - needed;
    }
    return calc_d20_success_pct(successes, mode, has_luck);
}

uint8_t fe5e_calc_hit_chance_pct(int32_t attack_bonus, int32_t target_ac, Fe5eRollMode mode) {
    return fe5e_calc_hit_chance_pct_ex(attack_bonus, target_ac, mode, false);
}

uint8_t fe5e_calc_hit_chance_pct_bless(int32_t attack_bonus, int32_t target_ac, Fe5eRollMode mode, bool has_luck, uint8_t bless_die) {
    if (bless_die <= 1u) {
        return fe5e_calc_hit_chance_pct_ex(attack_bonus, target_ac, mode, has_luck);
    }
    int32_t sum = 0;
    for (int32_t b = 1; b <= (int32_t)bless_die; ++b) {
        sum += (int32_t)fe5e_calc_hit_chance_pct_ex(attack_bonus + b, target_ac, mode, has_luck);
    }
    int32_t avg = (sum + (int32_t)bless_die / 2) / (int32_t)bless_die;
    if (avg > 99) avg = 99;
    if (avg < 0)  avg = 0;
    return (uint8_t)avg;
}

uint8_t fe5e_calc_crit_chance_pct_ex(uint8_t crit_threshold, Fe5eRollMode mode, bool has_luck) {
    if (crit_threshold < 2)  crit_threshold = 2;
    if (crit_threshold > 20) crit_threshold = 20;
    int32_t successes = 21 - (int32_t)crit_threshold;
    return calc_d20_success_pct(successes, mode, has_luck);
}

uint8_t fe5e_calc_crit_chance_pct(uint8_t crit_threshold, Fe5eRollMode mode) {
    return fe5e_calc_crit_chance_pct_ex(crit_threshold, mode, false);
}

Fe5eDice fe5e_weapon_to_dice(uint8_t weapon_might, int32_t stat_mod) {
    Fe5eDice d;
    d.bonus = (int8_t)stat_mod;
    if (weapon_might <= 4) {
        d.count = 1; d.sides = 4;
    } else if (weapon_might <= 6) {
        d.count = 1; d.sides = 6;
    } else if (weapon_might <= 9) {
        d.count = 1; d.sides = 8;
    } else if (weapon_might <= 12) {
        d.count = 1; d.sides = 10;
    } else if (weapon_might <= 15) {
        d.count = 1; d.sides = 12;
    } else {
        d.count = 2; d.sides = 8;
    }
    return d;
}

int32_t fe5e_roll_damage(Fe5eRng *rng, Fe5eDice dice, bool is_crit) {
    uint8_t rolls = is_crit ? (uint8_t)(dice.count * 2) : dice.count;
    int32_t total = dice.bonus;
    for (uint8_t i = 0; i < rolls; ++i) {
        total += (int32_t)fe5e_rng_roll_die(rng, dice.sides);
    }
    return total < 1 ? 1 : total;
}

/* ============================================================================
 * Slice 1.8: Spell Saving Throws (DEX/WIS vs Spell Save DC) & Damage Affinities
 * ============================================================================ */

void fe5e_saves_set_enabled(bool enabled) {
    g_saves_enabled = enabled;
}

bool fe5e_saves_is_enabled(void) {
    return g_saves_enabled;
}

Fe5eSaveType fe5e_weapon_save_type(uint16_t weapon_id) {
    if (!g_saves_enabled) return FE5E_SAVE_NONE;
    switch (weapon_id) {
    /* DEX Save Spells (AoE / Elemental Blasts / Bolts / Gales — Half Damage on Save) */
    case 104: /* Arcfire */
    case 105: /* Bolganone */
    case 106: /* Valflame */
    case 109: /* Arcthunder */
    case 110: /* Thoron */
    case 111: /* Mjolnir */
    case 114: /* Arcwind */
    case 115: /* Rexcalibur */
    case 116: /* Forseti */
    case 117: /* Excalibur */
    case 126: /* Dying Blaze */
    case 127: /* Micaiah's Pyre */
    case 128: /* Superior Jolt */
    case 129: /* Katarina's Bolt */
    case 130: /* Wilderwind */
    case 131: /* Celica's Gale */
        return FE5E_SAVE_DEX;

    /* WIS Save Spells (Divine Judgment / Eldritch Curses / Psychic Dread — Half Damage on Save) */
    case 118: /* Book of Naga */
    case 123: /* Goetia */
    case 124: /* Grima's Truth */
    case 125: /* Mire */
    case 132: /* Aversa's Night */
    case 151: /* Expiration */
        return FE5E_SAVE_WIS;

    default:
        return FE5E_SAVE_NONE;
    }
}

const char *fe5e_save_type_name(Fe5eSaveType st) {
    if (st == FE5E_SAVE_DEX) return "DEX";
    if (st == FE5E_SAVE_WIS) return "WIS";
    return "NONE";
}

static bool job_is_save_proficient(uint8_t job_idx, Fe5eSaveType st) {
    if (st == FE5E_SAVE_DEX) {
        if (fe5e_job_armor_tier(job_idx) == FE5E_ARMOR_LIGHT) return true;
        switch (job_idx) {
        case 28: case 29:             /* Bow Knight */
        case 42: case 43: case 44:    /* Pegasus / Falcon / Dark Flier */
        case 49: case 50:             /* Griffon Rider */
            return true;
        default:
            return false;
        }
    }
    if (st == FE5E_SAVE_WIS) {
        if (fe5e_job_armor_tier(job_idx) == FE5E_ARMOR_UNARMORED) return true;
        switch (job_idx) {
        case 6:  case 7:              /* Grandmaster */
        case 42: case 43: case 44:    /* Pegasus / Falcon / Dark Flier */
        case 51: case 58:             /* Troubadour / Valkyrie */
        case 59: case 60:             /* War Monk / War Cleric */
        case 63: case 64:             /* Dark Knight */
            return true;
        default:
            return false;
        }
    }
    return false;
}

int32_t fe5e_compute_spell_save_dc(const Fe5eUnitSnapshot *caster) {
    if (!caster) return 10;
    bool promoted = (caster->is_promoted != 0) || fe5e_job_is_promoted(caster->class_id);
    int32_t prof  = fe5e_proficiency_bonus(caster->level, promoted);
    int32_t mag_m = fe5e_stat_to_mod(caster->fe_mag);
    int32_t ench  = fe5e_weapon_enchant_bonus(caster->weapon_wexp, caster->weapon_might);
    int32_t fhit  = fe5e_forge_hit_bonus(caster->forge_hit_pips);
    int32_t dc    = 8 + prof + mag_m + ench + fhit;
    if (dc < 8)  dc = 8;
    if (dc > 30) dc = 30;
    return dc;
}

int32_t fe5e_compute_save_mod(const Fe5eUnitSnapshot *target, Fe5eSaveType st) {
    if (!target || st == FE5E_SAVE_NONE) return 0;
    int32_t mod = (st == FE5E_SAVE_DEX)
                ? fe5e_stat_to_mod(target->fe_spd)
                : fe5e_stat_to_mod(target->fe_res);
    if (job_is_save_proficient(target->class_id, st)) {
        bool promoted = (target->is_promoted != 0) || fe5e_job_is_promoted(target->class_id);
        mod += fe5e_proficiency_bonus(target->level, promoted);
    }
    if (st == FE5E_SAVE_DEX && target->terrain_ac_bonus > 0) {
        /* 5e Half/Three-Quarters Cover also adds its bonus to DEX Saving Throws! */
        mod += (int32_t)target->terrain_ac_bonus;
    }
    return mod;
}

uint8_t fe5e_calc_save_fail_pct(int32_t save_dc, int32_t save_mod) {
    /* Target fails if 1d20 + save_mod < save_dc  <=>  1d20 <= (save_dc - save_mod - 1) */
    int32_t fail_faces = save_dc - save_mod - 1;
    if (fail_faces < 0)  fail_faces = 0;
    if (fail_faces > 20) fail_faces = 20;
    return (uint8_t)(fail_faces * 5);
}

Fe5eDmgAffinity fe5e_damage_affinity(const Fe5eUnitSnapshot *defender, Fe5eDamageType dt) {
    if (!g_saves_enabled || !defender || dt == FE5E_DMG_NONE) {
        return FE5E_AFFINITY_NORMAL;
    }
    bool is_res  = false;
    bool is_vuln = false;
    uint8_t cid  = defender->class_id;
    uint8_t mask = defender->unit_type_mask;

    /* Armored (Knight, General, Great Knight, Conqueror): Vulnerable to Lightning, Resistant to Force */
    if (mask & FE5E_EFF_ARMORED) {
        if (dt == FE5E_DMG_LIGHTNING) is_vuln = true;
        if (dt == FE5E_DMG_FORCE)     is_res  = true;
    }

    /* Monsters / Risen & Dark Casters (Dark Mage, Sorcerer): Vulnerable to Radiant, Resistant to Necrotic */
    bool is_dark_caster = (cid == 56u || cid == 57u || cid == 65u || cid == 66u);
    if ((mask & FE5E_EFF_MONSTER) || is_dark_caster) {
        if (dt == FE5E_DMG_RADIANT)  is_vuln = true;
        if (dt == FE5E_DMG_NECROTIC) is_res  = true;
    }

    /* Dragons (Manakete, Wyvern, Grima): Resistant to Fire */
    if ((mask & FE5E_EFF_DRAGON) && dt == FE5E_DMG_FIRE) {
        is_res = true;
    }

    /* Pegasus / Falcon / Dark Flier: Resistant to Fire & Lightning */
    if ((cid == 42u || cid == 43u || cid == 44u) &&
        (dt == FE5E_DMG_FIRE || dt == FE5E_DMG_LIGHTNING)) {
        is_res = true;
    }

    /* Holy Casters (Troubadour, Priest, Cleric, Valkyrie, War Monk/Cleric, Sage): Resistant to Radiant & Necrotic */
    if ((cid == 51u || cid == 52u || cid == 53u || cid == 58u ||
         cid == 59u || cid == 60u || cid == 61u || cid == 62u) &&
        (dt == FE5E_DMG_RADIANT || dt == FE5E_DMG_NECROTIC)) {
        is_res = true;
    }

    /* Barbarian / Berserker (Rage physical toughness): Resistant to Bludgeoning */
    if ((cid == 18u || cid == 24u) && dt == FE5E_DMG_BLUDGEONING) {
        is_res = true;
    }

    if (is_vuln && !is_res) return FE5E_AFFINITY_VULNERABLE;
    if (is_res && !is_vuln) return FE5E_AFFINITY_RESISTANT;
    return FE5E_AFFINITY_NORMAL;
}

static int32_t apply_affinity_dmg(int32_t dmg, Fe5eDmgAffinity aff) {
    if (dmg < 1) dmg = 1;
    if (aff == FE5E_AFFINITY_VULNERABLE) return dmg * 2;
    if (aff == FE5E_AFFINITY_RESISTANT)  return (dmg / 2 < 1) ? 1 : (dmg / 2);
    return dmg;
}

/* ============================================================================
 * Slice 1.9: BG3-Proportional Max HP Scaling (e.g. 60% -> 20 HP becomes 12 HP)
 * ============================================================================ */

int32_t fe5e_scale_max_hp(int32_t vanilla_max_hp, int32_t scale_pct) {
    if (vanilla_max_hp <= 0) return vanilla_max_hp;
    if (scale_pct <= 0 || scale_pct >= 100) return vanilla_max_hp;
    int32_t scaled = (vanilla_max_hp * scale_pct + 50) / 100;
    if (scaled < 1)  scaled = 1;
    if (scaled > 80) scaled = 80;
    return scaled;
}

/* ============================================================================
 * Slice 1.10: BG3 / 5e Healing Staves & Potions (Cure Wounds / Potions)
 * ============================================================================ */

void fe5e_healing_set_enabled(bool enabled) {
    g_healing_enabled = enabled;
}

bool fe5e_healing_is_enabled(void) {
    return g_healing_enabled;
}

Fe5eHealProfile fe5e_compute_heal_profile(uint16_t item_id, uint8_t caster_mag) {
    Fe5eHealProfile hp;
    memset(&hp, 0, sizeof(hp));
    if (!g_healing_enabled) return hp;

    int32_t mag_mod = fe5e_stat_to_mod(caster_mag);
    switch (item_id) {
    case 133: /* Heal -> Cure Wounds (1d8 + MAG) */
        hp.valid = true; hp.uses_mag = true; hp.dice_count = 1; hp.dice_sides = 8;
        hp.flat_bonus = (int8_t)mag_mod; hp.label = "Heal (Cure Wounds)";
        break;
    case 134: /* Mend -> Upcast Cure Wounds (2d8 + MAG) */
        hp.valid = true; hp.uses_mag = true; hp.dice_count = 2; hp.dice_sides = 8;
        hp.flat_bonus = (int8_t)mag_mod; hp.label = "Mend (Cure Wounds II)";
        break;
    case 135: /* Physic -> Healing Word (1d6 + MAG, ranged) */
        hp.valid = true; hp.uses_mag = true; hp.dice_count = 1; hp.dice_sides = 6;
        hp.flat_bonus = (int8_t)mag_mod; hp.label = "Physic (Healing Word)";
        break;
    case 136: /* Recover -> Cure Wounds III (3d8 + MAG) */
        hp.valid = true; hp.uses_mag = true; hp.dice_count = 3; hp.dice_sides = 8;
        hp.flat_bonus = (int8_t)mag_mod; hp.label = "Recover (Cure Wounds III)";
        break;
    case 137: /* Fortify -> Mass Cure Wounds (2d6 + MAG AoE) */
        hp.valid = true; hp.uses_mag = true; hp.dice_count = 2; hp.dice_sides = 6;
        hp.flat_bonus = (int8_t)mag_mod; hp.label = "Fortify (Mass Cure)";
        break;
    case 138: /* Goddess Staff -> Full Party Heal */
        hp.valid = true; hp.is_full_heal = true; hp.label = "Goddess Staff (Full)";
        hp.min_heal = 80; hp.max_heal = 80; hp.avg_heal = 80;
        return hp;
    case 142: /* Kneader -> Minor Cure (1d4 + MAG) */
        hp.valid = true; hp.uses_mag = true; hp.dice_count = 1; hp.dice_sides = 4;
        hp.flat_bonus = (int8_t)mag_mod; hp.label = "Kneader (Minor Cure)";
        break;
    case 152: /* Vulnerary -> BG3 Potion of Healing (2d4 + 2 = 4-10 HP, 2 uses) */
        hp.valid = true; hp.dice_count = 2; hp.dice_sides = 4;
        hp.flat_bonus = 2; hp.label = "Vulnerary (Healing Potion)";
        break;
    case 153: /* Concoction -> BG3 Potion of Greater Healing (4d4 + 4 = 8-20 HP, 1 use) */
        hp.valid = true; hp.dice_count = 4; hp.dice_sides = 4;
        hp.flat_bonus = 4; hp.label = "Concoction (Greater Potion)";
        break;
    case 154: /* Elixir -> BG3 Potion of Superior Healing (8d4 + 8 = 16-40 HP, 1 use) */
        hp.valid = true; hp.dice_count = 8; hp.dice_sides = 4;
        hp.flat_bonus = 8; hp.label = "Elixir (Superior Potion)";
        break;
    default:
        return hp;
    }

    int32_t min_h = (int32_t)hp.dice_count + (int32_t)hp.flat_bonus;
    int32_t max_h = (int32_t)hp.dice_count * (int32_t)hp.dice_sides + (int32_t)hp.flat_bonus;
    int32_t avg_h = ((int32_t)hp.dice_count * ((int32_t)hp.dice_sides + 1) + (int32_t)hp.flat_bonus * 2 + 1) / 2;
    hp.min_heal = min_h < 1 ? 1 : min_h;
    hp.max_heal = max_h < 1 ? 1 : max_h;
    hp.avg_heal = avg_h < 1 ? 1 : avg_h;
    return hp;
}

int32_t fe5e_roll_heal_profile(Fe5eRng *rng, const Fe5eHealProfile *hp) {
    if (!hp || !hp->valid) return 0;
    if (hp->is_full_heal) return 80;
    int32_t total = (int32_t)hp->flat_bonus;
    for (uint8_t i = 0; i < hp->dice_count; ++i) {
        total += (int32_t)fe5e_rng_roll_die(rng, hp->dice_sides);
    }
    return total < 1 ? 1 : total;
}

bool fe5e_format_heal_description_by_hkey(const char *hkey, char *out_buf, uint32_t buf_size) {
    if (!g_healing_enabled || !hkey || !out_buf || buf_size < 32u) return false;
    static const struct { uint16_t id; const char *hkey; const char *desc; } k_heal_hkeys[] = {
        { 133u, "MIID_H_\203\211\203C\203u",                 "1d8+MAG Heal | Cure Wounds\nRestores an adjacent ally's HP." },
        { 134u, "MIID_H_\203\212\203\211\203C\203u",         "2d8+MAG Heal | Upcast Cure\nGreatly restores an adjacent ally." },
        { 135u, "MIID_H_\203\212\203u\203\215\201[",         "1d6+MAG Heal | Healing Word\nRestores a distant ally's HP." },
        { 136u, "MIID_H_\203\212\203J\203o\201[",            "3d8+MAG Heal | Greater Cure\nHeavily restores an adjacent ally." },
        { 137u, "MIID_H_\203\212\203U\201[\203u",            "2d6+MAG AoE | Mass Cure Wounds\nRestores all allies in range." },
        { 138u, "MIID_H_\217\227\220_\202\314\217\361",      "Full Heal AoE | Divine Restore\nFully restores all allies in range." },
        { 142u, "MIID_H_\214\250\202\275\202\275\202\253",   "1d4+MAG Heal | Minor Cure\nSlightly restores an adjacent ally." },
        { 152u, "MIID_H_\217\235\226\362",                   "2d4+2 Heal (4-10 HP) | 2 Uses\nBG3 Potion of Healing." },
        { 153u, "MIID_H_\222\262\215\207\226\362",           "4d4+4 Heal (8-20 HP) | 1 Use\nBG3 Potion of Greater Healing." },
        { 154u, "MIID_H_\223\301\214\370\226\362",           "8d4+8 Heal (16-40 HP) | 1 Use\nBG3 Potion of Superior Healing." },
    };
    for (size_t i = 0; i < sizeof(k_heal_hkeys) / sizeof(k_heal_hkeys[0]); ++i) {
        if (strcmp(k_heal_hkeys[i].hkey, hkey) == 0) {
            snprintf(out_buf, buf_size, "%s", k_heal_hkeys[i].desc);
            return true;
        }
    }
    return false;
}

uint8_t fe5e_get_item_max_uses_override(uint16_t item_id) {
    switch (item_id) {
    case 152u: return 2u;  /* Vulnerary  -> 2 uses (BG3 Potion of Healing, 2d4+2) */
    case 153u: return 1u;  /* Concoction -> 1 use  (BG3 Greater Healing,   4d4+4) */
    case 154u: return 1u;  /* Elixir     -> 1 use  (BG3 Superior Healing,  8d4+8) */
    case 104u:             /* Arcfire    -> 20 uses */
    case 109u:             /* Arcthunder -> 20 uses */
    case 114u:             /* Arcwind    -> 20 uses */
        return 20u;
    default:
        return 0u;
    }
}

static bool aura_unit_has_skill(const Fe5eRingAuraUnit *u, uint16_t skill_id) {
    if (!u || skill_id == 0u) return false;
    for (int i = 0; i < 5; ++i) {
        if (u->skills[i] == skill_id) return true;
    }
    return false;
}

static bool aura_factions_allied(uint8_t fac_a, uint8_t fac_b) {
    /* Player (0) and Ally (2) are allied; Enemy (1) is hostile to 0/2 */
    bool a_enemy = (fac_a == 1u);
    bool b_enemy = (fac_b == 1u);
    return (a_enemy == b_enemy);
}

Fe5eRingAuraBonuses fe5e_compute_ring_auras(
    const Fe5eRingAuraUnit *self,
    const Fe5eRingAuraUnit *units,
    int unit_count
) {
    Fe5eRingAuraBonuses out;
    memset(&out, 0, sizeof(out));
    if (!self) return out;

    const float adj_r2 = (FE5E_AURA_RANGE_ADJ + 0.001f) * (FE5E_AURA_RANGE_ADJ + 0.001f);
    const float r3_r2  = (FE5E_AURA_RANGE_3   + 0.001f) * (FE5E_AURA_RANGE_3   + 0.001f);
    bool any_ally_in_3 = false;

    if (units && unit_count > 0) {
        for (int i = 0; i < unit_count; ++i) {
            const Fe5eRingAuraUnit *other = &units[i];
            if (other->unit_ptr == self->unit_ptr && self->unit_ptr != 0u) continue;
            float dx = other->wx - self->wx;
            float dz = other->wz - self->wz;
            float d2 = dx * dx + dz * dz;
            if (d2 > r3_r2) continue;

            if (aura_factions_allied(self->faction, other->faction)) {
                any_ally_in_3 = true;
                if (d2 <= adj_r2 && aura_unit_has_skill(other, FE5E_SKILL_SOLIDARITY)) {
                    out.has_solidarity = true;
                }
                if (aura_unit_has_skill(other, FE5E_SKILL_CHARM)) {
                    out.has_charm = true;
                }
                if (aura_unit_has_skill(other, FE5E_SKILL_DEMOISELLE)) {
                    out.has_demoiselle = true;
                }
            } else {
                if (d2 <= adj_r2 && aura_unit_has_skill(other, FE5E_SKILL_HEX)) {
                    out.has_hex = true;
                }
                if (aura_unit_has_skill(other, FE5E_SKILL_ANATHEMA)) {
                    out.has_anathema = true;
                }
            }
        }
    }

    if (!any_ally_in_3) {
        if (aura_unit_has_skill(self, FE5E_SKILL_TANTIVY)) out.has_tantivy = true;
        if (aura_unit_has_skill(self, FE5E_SKILL_FOCUS))   out.has_focus   = true;
    }

    int atk = 0;
    int ac  = 0;
    int cr  = 0;
    if (out.has_solidarity) { cr += 1; ac += 1; }
    if (out.has_charm)      { atk += 1; ac += 1; }
    if (out.has_demoiselle) { ac += 1; }
    if (out.has_hex)        { ac -= 2; }
    if (out.has_anathema)   { ac -= 1; }
    if (out.has_tantivy)    { atk += 1; ac += 1; }
    if (out.has_focus)      { cr += 1; }

    if (cr > 2) cr = 2;
    out.atk_mod    = (int8_t)atk;
    out.ac_mod     = (int8_t)ac;
    out.crit_bonus = (uint8_t)cr;
    return out;
}

static bool skill_arr_has(const uint16_t skills[5], uint16_t id) {
    for (int i = 0; i < 5; ++i) {
        if (skills[i] == id) return true;
    }
    return false;
}

Fe5ePassiveSkillBonuses fe5e_compute_passive_skills(const Fe5ePassiveSkillContext *ctx) {
    Fe5ePassiveSkillBonuses out;
    memset(&out, 0, sizeof(out));
    if (!ctx) return out;

    int atk = 0, ac = 0, dmg = 0, cr = 0;

    if (skill_arr_has(ctx->skills, FE5E_SKILL_HIT_PLUS_20))   atk += 2;
    if (skill_arr_has(ctx->skills, FE5E_SKILL_AVOID_PLUS_10)) ac  += 1;

    if (ctx->round >= 1u) {
        if (skill_arr_has(ctx->skills, FE5E_SKILL_ODD_RHYTHM) && (ctx->round % 2u) == 1u) {
            atk += 1; ac += 1;
        }
        if (skill_arr_has(ctx->skills, FE5E_SKILL_EVEN_RHYTHM) && (ctx->round % 2u) == 0u) {
            atk += 1; ac += 1;
        }
        if (skill_arr_has(ctx->skills, FE5E_SKILL_LUCKY_SEVEN) && ctx->round <= 7u) {
            atk += 2; ac += 2;
        }
        if (skill_arr_has(ctx->skills, FE5E_SKILL_QUICK_BURN)) {
            if (ctx->round <= 4u)      { atk += 2; ac += 2; }
            else if (ctx->round <= 8u) { atk += 1; ac += 1; }
        }
        if (skill_arr_has(ctx->skills, FE5E_SKILL_SLOW_BURN)) {
            if (ctx->round >= 9u)      { atk += 2; ac += 2; }
            else if (ctx->round >= 5u) { atk += 1; ac += 1; }
        }
    }

    if (ctx->indoor_state == 0 && skill_arr_has(ctx->skills, FE5E_SKILL_OUTDOOR_FGTR)) {
        atk += 1; ac += 1;
    } else if (ctx->indoor_state == 1 && skill_arr_has(ctx->skills, FE5E_SKILL_INDOOR_FGTR)) {
        atk += 1; ac += 1;
    }

    if (skill_arr_has(ctx->skills, FE5E_SKILL_GAMBLE)) {
        atk -= 2;
        out.dmg_dice_count = 1u;
        out.dmg_dice_sides = 6u;
    }

    if (skill_arr_has(ctx->skills, FE5E_SKILL_ZEAL)) {
        cr += 1;
    }
    if (skill_arr_has(ctx->skills, FE5E_SKILL_WRATH) &&
        ctx->hp_max > 0u && (uint32_t)ctx->hp_current * 2u <= (uint32_t)ctx->hp_max) {
        cr += 1;
    }

    if (ctx->in_combat) {
        if (ctx->is_initiating && skill_arr_has(ctx->skills, FE5E_SKILL_PRESCIENCE)) {
            atk += 1; ac += 1;
        }
        if (!ctx->is_initiating && skill_arr_has(ctx->skills, FE5E_SKILL_PATIENCE)) {
            atk += 1; ac += 1;
        }
    }

    if (ctx->has_foe) {
        if (skill_arr_has(ctx->skills, FE5E_SKILL_UNDERDOG) && ctx->eff_level < ctx->foe_eff_level) {
            atk += 1; ac += 1;
        }
        if (ctx->foe_weapon_type < 5u &&
            skill_arr_has(ctx->skills, (uint16_t)(FE5E_SKILL_SWORDBREAKER + ctx->foe_weapon_type))) {
            out.adv_breaker = true;
        }
        if (ctx->weapon_type < 5u &&
            skill_arr_has(ctx->foe_skills, (uint16_t)(FE5E_SKILL_SWORDBREAKER + ctx->weapon_type))) {
            out.dis_breaker = true;
        }
    }

    if (ctx->weapon_type < 5u &&
        skill_arr_has(ctx->skills, (uint16_t)(FE5E_SKILL_SWORDFAIRE + ctx->weapon_type))) {
        dmg += 2;
    }

    if (atk < -12) atk = -12;
    if (atk > 12)  atk = 12;
    if (ac < -12)  ac = -12;
    if (ac > 12)   ac = 12;
    if (dmg < -12) dmg = -12;
    if (dmg > 12)  dmg = 12;
    if (cr > 3)    cr = 3;

    out.atk_mod    = (int8_t)atk;
    out.ac_mod     = (int8_t)ac;
    out.dmg_mod    = (int8_t)dmg;
    out.crit_bonus = (uint8_t)cr;
    return out;
}

Fe5eDamageProfile fe5e_compute_damage_profile(const Fe5eUnitSnapshot *attacker, const Fe5eUnitSnapshot *defender) {
    Fe5eDamageProfile p;
    Fe5ePairUpBonus atk_pu = fe5e_compute_pairup_bonus(attacker);
    Fe5ePairUpBonus def_pu = fe5e_compute_pairup_bonus(defender);
    Fe5eWeaponProfile wp   = fe5e_weapon_lookup(attacker->weapon_id);

    bool used_dex = false;
    uint8_t primary_stat = fe5e_primary_attack_stat(attacker, &used_dex);
    int32_t ability_mod = fe5e_stat_to_mod(primary_stat);
    int32_t ench_bonus  = fe5e_weapon_enchant_bonus(attacker->weapon_wexp, attacker->weapon_might);
    int32_t forge_dmg   = fe5e_forge_dmg_bonus(attacker->forge_mt_pips);
    uint8_t req_wexp    = fe5e_weapon_effective_req_wexp(attacker->weapon_id, attacker->weapon_wexp);
    int32_t rank_bonus  = fe5e_rank_dmg_bonus_ex(attacker->unit_weapon_wexp, req_wexp);
    int32_t total_bonus = ability_mod + ench_bonus + forge_dmg + rank_bonus
                        + (int32_t)atk_pu.dmg_bonus + (int32_t)attacker->skill_dmg_mod;
    if (total_bonus < -120) total_bonus = -120;
    if (total_bonus > 120)  total_bonus = 120;

    if (wp.valid) {
        p.base_dice.count = wp.dice_count;
        p.base_dice.sides = wp.dice_sides;
        p.base_dice.bonus = (int8_t)total_bonus;
        p.damage_type     = wp.damage_type;
        p.weapon_props    = wp.props;
    } else {
        p.base_dice    = fe5e_weapon_to_dice(attacker->weapon_might, total_bonus);
        p.damage_type  = attacker->is_magic ? FE5E_DMG_FORCE : FE5E_DMG_SLASHING;
        p.weapon_props = 0u;
    }
    p.used_dex  = used_dex;
    p.affinity  = fe5e_damage_affinity(defender, p.damage_type);
    p.save_type = fe5e_weapon_save_type(attacker->weapon_id);
    p.save_dc   = (p.save_type != FE5E_SAVE_NONE) ? (int8_t)fe5e_compute_spell_save_dc(attacker) : 0;

    uint8_t eff_match = fe5e_effective_match_mask(attacker, defender);
    p.slayer_dice_count = (eff_match != 0u) ? 3u : 0u; /* FE 3x Slayer feel: +3d6 (+6d6 on Crit!) */
    p.slayer_dice_sides = 6u;
    p.pair_dice_count   = atk_pu.dmg_dice_count;       /* Partner Coordinated Strike / Arcane Dip (+1d4/+1d6) */
    p.pair_dice_sides   = atk_pu.dmg_dice_sides;
    /* Gamble (+1d6 dmg, 2d6 on crit) applies only to Attack Roll weapons (Save Spells don't take -2 Hit) */
    p.skill_dice_count  = (p.save_type == FE5E_SAVE_NONE) ? attacker->skill_dmg_dice_count : 0u;
    p.skill_dice_sides  = (p.save_type == FE5E_SAVE_NONE) ? attacker->skill_dmg_dice_sides : 0u;
    p.dmg_reduction     = def_pu.dmg_reduction;        /* Defender Heavy Armor Master (-1 dmg taken at A/S) */

    int32_t min_d = (int32_t)p.base_dice.count
                  + (int32_t)p.slayer_dice_count
                  + (int32_t)p.pair_dice_count
                  + (int32_t)p.skill_dice_count
                  + total_bonus - (int32_t)p.dmg_reduction;
    int32_t max_d = (int32_t)p.base_dice.count * (int32_t)p.base_dice.sides
                  + (int32_t)p.slayer_dice_count * (int32_t)p.slayer_dice_sides
                  + (int32_t)p.pair_dice_count * (int32_t)p.pair_dice_sides
                  + (int32_t)p.skill_dice_count * (int32_t)p.skill_dice_sides
                  + total_bonus - (int32_t)p.dmg_reduction;
    int32_t avg_x2 = (int32_t)p.base_dice.count * ((int32_t)p.base_dice.sides + 1)
                   + (int32_t)p.slayer_dice_count * ((int32_t)p.slayer_dice_sides + 1)
                   + (int32_t)p.pair_dice_count * ((int32_t)p.pair_dice_sides + 1)
                   + (int32_t)p.skill_dice_count * ((int32_t)p.skill_dice_sides + 1)
                   + (total_bonus - (int32_t)p.dmg_reduction) * 2;
    int32_t avg_d = (avg_x2 + 1) / 2;

    p.min_dmg = apply_affinity_dmg(min_d, p.affinity);
    p.max_dmg = apply_affinity_dmg(max_d, p.affinity);
    p.avg_dmg = apply_affinity_dmg(avg_d, p.affinity);
    return p;
}

int32_t fe5e_roll_damage_profile(Fe5eRng *rng, const Fe5eDamageProfile *prof, bool is_crit) {
    uint8_t mult = is_crit ? 2u : 1u;
    int32_t total = prof->base_dice.bonus;
    uint8_t base_rolls = (uint8_t)(prof->base_dice.count * mult);
    for (uint8_t i = 0; i < base_rolls; ++i) {
        total += (int32_t)fe5e_rng_roll_die(rng, prof->base_dice.sides);
    }
    uint8_t slayer_rolls = (uint8_t)(prof->slayer_dice_count * mult);
    for (uint8_t i = 0; i < slayer_rolls; ++i) {
        total += (int32_t)fe5e_rng_roll_die(rng, prof->slayer_dice_sides);
    }
    uint8_t pair_rolls = (uint8_t)(prof->pair_dice_count * mult);
    for (uint8_t i = 0; i < pair_rolls; ++i) {
        total += (int32_t)fe5e_rng_roll_die(rng, prof->pair_dice_sides);
    }
    uint8_t skill_rolls = (uint8_t)(prof->skill_dice_count * mult);
    for (uint8_t i = 0; i < skill_rolls; ++i) {
        total += (int32_t)fe5e_rng_roll_die(rng, prof->skill_dice_sides);
    }
    total -= (int32_t)prof->dmg_reduction;
    return apply_affinity_dmg(total, prof->affinity);
}

Fe5eAttackResult fe5e_resolve_attack_with_mods(
    Fe5eRng *rng,
    const Fe5eUnitSnapshot *attacker,
    const Fe5eUnitSnapshot *defender,
    const Fe5eMatchupModifiers *mods,
    uint8_t crit_threshold,
    uint8_t forced_d20
) {
    Fe5eRollMode mode = mods ? mods->mode : FE5E_ROLL_NORMAL;
    int8_t wt_dir       = mods ? mods->wt_dir : 0;
    int8_t wt_atk_mod   = mods ? mods->wt_atk_mod : 0;
    int8_t elev_atk_mod = mods ? mods->elev_atk_mod : 0;
    bool   canceled   = mods ? mods->canceled : false;

    Fe5eAttackResult res;
    memset(&res, 0, sizeof(res));
    Fe5ePairUpBonus atk_pu = fe5e_compute_pairup_bonus(attacker);
    uint8_t eff_match = fe5e_effective_match_mask(attacker, defender);
    uint8_t wpn_crit_thr = fe5e_effective_crit_threshold(attacker);
    uint8_t eff_crit_thr = (crit_threshold < wpn_crit_thr) ? crit_threshold : wpn_crit_thr;

    uint8_t req_wexp        = fe5e_weapon_effective_req_wexp(attacker->weapon_id, attacker->weapon_wexp);
    res.dmg_profile         = fe5e_compute_damage_profile(attacker, defender);
    res.weapon_ench_bonus   = (int8_t)fe5e_weapon_enchant_bonus(attacker->weapon_wexp, attacker->weapon_might);
    res.rank_atk_bonus      = (int8_t)fe5e_rank_atk_bonus_ex(attacker->unit_weapon_wexp, req_wexp);
    res.rank_dmg_bonus      = (int8_t)fe5e_rank_dmg_bonus_ex(attacker->unit_weapon_wexp, req_wexp);
    res.eff_match_mask      = eff_match;

    /* Slice 1.8: Spell Saving Throw resolution (DEX/WIS Save vs Spell Save DC, Half Damage on Save, 0% Crit) */
    if (res.dmg_profile.save_type != FE5E_SAVE_NONE) {
        res.is_save_spell = true;
        res.save_type     = res.dmg_profile.save_type;
        res.save_dc       = res.dmg_profile.save_dc;
        res.save_mod      = (int8_t)fe5e_compute_save_mod(defender, res.save_type);
        res.mode          = FE5E_ROLL_NORMAL;
        res.crit_threshold = FE5E_CRIT_NAT_ROLL;
        res.attack_bonus  = (int32_t)res.save_mod;
        res.target_ac     = (int32_t)res.save_dc;

        uint8_t die = (forced_d20 >= 1 && forced_d20 <= 20) ? forced_d20 : fe5e_rng_roll_die(rng, 20);
        res.die1          = die;
        res.die2          = 0u;
        res.chosen_die    = die;
        res.total_roll    = (int32_t)die + (int32_t)res.save_mod;
        /* Unconscious/Downed targets automatically fail Saving Throws (no active defense) */
        res.target_saved  = (defender && defender->is_downed) ? false : (res.total_roll >= (int32_t)res.save_dc);
        res.is_hit        = true;  /* Save-for-half spells always connect! */
        res.is_crit       = false; /* Saving Throw spells cannot Crit in 5e/BG3 */
        res.is_fumble     = false;

        int32_t dmg = fe5e_roll_damage_profile(rng, &res.dmg_profile, false);
        if (res.target_saved) {
            dmg /= 2;
            if (dmg < 1) dmg = 1;
        }
        if (defender && defender->is_downed && dmg < 1) dmg = 1;
        res.damage = dmg;
        return res;
    }

    /* BG3 / Coup-de-Grace: attacks targeting an already-Downed (unconscious) unit bypass AC,
     * dodge, and Heavy Armor deflection — guaranteed auto-Crit execution dealing >= 1 damage! */
    if (defender && defender->is_downed) {
        res.mode                = FE5E_ROLL_ADVANTAGE;
        res.armor_pierce        = (int8_t)fe5e_effective_ac_pierce(eff_match);
        res.crit_threshold      = eff_crit_thr;
        res.attack_bonus        = fe5e_compute_effective_attack_bonus(attacker, defender) + (int32_t)elev_atk_mod;
        res.target_ac           = 0;
        res.die1                = 20u;
        res.die2                = 20u;
        res.chosen_die          = 20u;
        res.total_roll          = 20 + res.attack_bonus;
        res.is_hit              = true;
        res.is_crit             = true;
        res.is_fumble           = false;
        res.damage              = fe5e_roll_damage_profile(rng, &res.dmg_profile, true);
        if (res.damage < 1) res.damage = 1;
        return res;
    }

    res.mode                = mode;
    res.armor_pierce        = (int8_t)fe5e_effective_ac_pierce(eff_match);
    res.wt_dir              = wt_dir;
    res.wt_atk_mod          = wt_atk_mod;
    res.elev_atk_mod        = elev_atk_mod;
    res.bless_die           = atk_pu.bless_die;
    res.bless_roll          = (atk_pu.bless_die > 1u) ? fe5e_rng_roll_die(rng, atk_pu.bless_die) : 0u;
    res.canceled            = canceled;
    res.effective_advantage = (eff_match != 0u && mode == FE5E_ROLL_ADVANTAGE);
    res.crit_threshold      = eff_crit_thr;
    res.attack_bonus        = fe5e_compute_effective_attack_bonus(attacker, defender) + (int32_t)wt_atk_mod + (int32_t)elev_atk_mod;
    res.target_ac           = fe5e_compute_effective_ac(attacker, defender);
    res.orig_die_before_luck = 0;
    res.lucky_reroll        = false;

    bool has_luck = fe5e_has_halfling_luck(attacker->fe_lck);

    if (forced_d20 >= 1 && forced_d20 <= 20) {
        res.die1 = forced_d20;
        res.die2 = (mode == FE5E_ROLL_NORMAL) ? 0 : forced_d20;
        res.chosen_die = forced_d20;
    } else {
        res.die1 = fe5e_rng_roll_die(rng, 20);
        if (has_luck && res.die1 == FE5E_FUMBLE_NAT_ROLL) {
            res.orig_die_before_luck = 1;
            res.lucky_reroll = true;
            res.die1 = fe5e_rng_roll_die(rng, 20);
        }
        if (mode == FE5E_ROLL_ADVANTAGE) {
            res.die2 = fe5e_rng_roll_die(rng, 20);
            if (has_luck && res.die2 == FE5E_FUMBLE_NAT_ROLL) {
                res.orig_die_before_luck = 1;
                res.lucky_reroll = true;
                res.die2 = fe5e_rng_roll_die(rng, 20);
            }
            res.chosen_die = (res.die1 >= res.die2) ? res.die1 : res.die2;
        } else if (mode == FE5E_ROLL_DISADVANTAGE) {
            res.die2 = fe5e_rng_roll_die(rng, 20);
            if (has_luck && res.die2 == FE5E_FUMBLE_NAT_ROLL) {
                res.orig_die_before_luck = 1;
                res.lucky_reroll = true;
                res.die2 = fe5e_rng_roll_die(rng, 20);
            }
            res.chosen_die = (res.die1 <= res.die2) ? res.die1 : res.die2;
        } else {
            res.die2 = 0;
            res.chosen_die = res.die1;
        }
    }

    /* Even when Force d20 = 1 is used for testing, let LCK >= 20 showcase Halfling Luck live! */
    if (forced_d20 == FE5E_FUMBLE_NAT_ROLL && has_luck) {
        res.orig_die_before_luck = 1;
        res.lucky_reroll = true;
        res.chosen_die = fe5e_rng_roll_die(rng, 20);
        res.die1 = res.chosen_die;
    }

    res.total_roll = (int32_t)res.chosen_die + res.attack_bonus + (int32_t)res.bless_roll;
    res.is_fumble = (res.chosen_die == FE5E_FUMBLE_NAT_ROLL);
    res.is_crit = (!res.is_fumble && res.chosen_die >= eff_crit_thr);

    if (res.is_fumble) {
        res.is_hit = false;
    } else if (res.is_crit || res.chosen_die == FE5E_CRIT_NAT_ROLL) {
        res.is_hit = true;
    } else {
        res.is_hit = (res.total_roll >= res.target_ac);
    }

    if (res.is_hit) {
        res.damage = fe5e_roll_damage_profile(rng, &res.dmg_profile, res.is_crit);
    } else {
        res.damage = 0;
    }
    return res;
}

Fe5eAttackResult fe5e_resolve_attack_ex(
    Fe5eRng *rng,
    const Fe5eUnitSnapshot *attacker,
    const Fe5eUnitSnapshot *defender,
    Fe5eRollMode mode,
    uint8_t crit_threshold,
    uint8_t forced_d20
) {
    Fe5eMatchupModifiers mods;
    mods.wt_dir      = 0;
    mods.wt_atk_mod   = 0;
    mods.elev_atk_mod = attacker ? attacker->elevation_atk_mod : 0;
    mods.eff_mask    = fe5e_effective_match_mask(attacker, defender);
    mods.adv_sources = (mode == FE5E_ROLL_ADVANTAGE) ? 1u : 0u;
    mods.dis_sources = (mode == FE5E_ROLL_DISADVANTAGE) ? 1u : 0u;
    mods.canceled    = false;
    mods.mode        = mode;
    return fe5e_resolve_attack_with_mods(rng, attacker, defender, &mods, crit_threshold, forced_d20);
}

Fe5eAttackResult fe5e_resolve_attack(
    Fe5eRng *rng,
    const Fe5eUnitSnapshot *attacker,
    const Fe5eUnitSnapshot *defender,
    Fe5eRollMode mode,
    uint8_t crit_threshold
) {
    return fe5e_resolve_attack_ex(rng, attacker, defender, mode, crit_threshold, 0);
}

int32_t fe5e_scale_weapon_exp(int weapon_type, int current_total_wexp, int d_rank_threshold, int vanilla_gain) {
    if (vanilla_gain <= 0) return vanilla_gain;
    /* Keep Staves (type 5) at full vanilla WEXP (+2 / +4 w/ Discipline) so healers stay strong */
    if (weapon_type < 0 || weapon_type >= 5) return vanilla_gain;
    if (d_rank_threshold <= 0) d_rank_threshold = 15;
    /* Keep E -> D at full vanilla WEXP (+2) to avoid E-rank hell on fresh weapons / reclasses */
    if (current_total_wexp < d_rank_threshold) return vanilla_gain;
    /* D-rank and above (D -> C -> B -> A): halve combat WEXP (+2 -> +1, Discipline +4 -> +2) */
    int32_t scaled = (int32_t)(vanilla_gain / 2);
    return (scaled < 1) ? 1 : scaled;
}

int32_t fe5e_calc_pairup_shared_exp(int lead_exp, int lead_internal_lv, int partner_internal_lv) {
    if (lead_exp <= 0) return 0;
    int base_share = lead_exp / 2;
    if (base_share < 1) base_share = 1;

    int diff = partner_internal_lv - lead_internal_lv;
    if (diff <= 0) {
        return (int32_t)base_share;
    }

    /* Smooth downward scaling when partner is higher internal level than lead */
    int scaled = base_share;
    if (diff <= 2) {
        scaled = (base_share * 4) / 5;   /* 80% of 50% = 40% */
    } else if (diff <= 4) {
        scaled = (base_share * 3) / 5;   /* 60% of 50% = 30% */
    } else if (diff <= 7) {
        scaled = (base_share * 2) / 5;   /* 40% of 50% = 20% */
    } else if (diff <= 11) {
        scaled = base_share / 5;         /* 20% of 50% = 10% */
    } else {
        scaled = base_share / 10;        /* 10% of 50% =  5% (e.g., Frederick behind Chrom -> +1 EXP) */
    }
    if (scaled < 1) scaled = 1;
    return (int32_t)scaled;
}

int32_t fe5e_calc_squad_median_level(const int *internal_levels, int count) {
    if (!internal_levels || count <= 0) return 0;
    int buf[64];
    int n = (count > 64) ? 64 : count;
    for (int i = 0; i < n; ++i) buf[i] = internal_levels[i];
    /* Simple insertion sort (n <= 64) */
    for (int i = 1; i < n; ++i) {
        int key = buf[i];
        int j = i - 1;
        while (j >= 0 && buf[j] > key) {
            buf[j + 1] = buf[j];
            j--;
        }
        buf[j + 1] = key;
    }

    /* Exclude early promoted Jagen outliers (e.g., Frederick iLv 21 in an unpromoted squad)
     * whenever base-tier units are at least half the squad and the promoted unit is 10+ levels ahead */
    int base_count = 0;
    int prom_count = 0;
    for (int i = 0; i < n; ++i) {
        if (buf[i] <= 20) base_count++;
        else              prom_count++;
    }
    if (base_count > 0 && base_count >= prom_count) {
        int filtered[64];
        int fn = 0;
        int ref_lv = buf[0];
        for (int i = 0; i < n; ++i) {
            if (buf[i] > 20 && buf[i] >= ref_lv + 10) continue;
            filtered[fn++] = buf[i];
        }
        if (fn > 0) {
            if ((fn & 1) != 0) return (int32_t)filtered[fn / 2];
            return (int32_t)((filtered[fn / 2 - 1] + filtered[fn / 2]) / 2);
        }
    }

    if ((n & 1) != 0) {
        return (int32_t)buf[n / 2];
    }
    return (int32_t)((buf[n / 2 - 1] + buf[n / 2]) / 2);
}

int32_t fe5e_calc_camp_train_floor(const int *roster_ilvs, int count) {
    if (!roster_ilvs || count < 2) return 0;
    int buf[64];
    int n = (count > 64) ? 64 : count;
    for (int i = 0; i < n; ++i) buf[i] = roster_ilvs[i];
    for (int i = 1; i < n; ++i) {
        int key = buf[i];
        int j = i - 1;
        while (j >= 0 && buf[j] > key) {
            buf[j + 1] = buf[j];
            j--;
        }
        buf[j + 1] = key;
    }

    /* Filter out early promoted Jagen outliers (e.g., Frederick iLv 21) when base-tier units are >= half */
    int base_count = 0, prom_count = 0;
    for (int i = 0; i < n; ++i) {
        if (buf[i] <= 20) base_count++;
        else              prom_count++;
    }
    int active[64];
    int an = 0;
    if (base_count > 0 && base_count >= prom_count) {
        int ref_lv = buf[0];
        for (int i = 0; i < n; ++i) {
            if (buf[i] > 20 && buf[i] >= ref_lv + 10) continue;
            active[an++] = buf[i];
        }
    } else {
        for (int i = 0; i < n; ++i) active[an++] = buf[i];
    }
    if (an < 2) return 0;

    /* Use the active main-squad top slice: top min(8, max(4, (an + 1) / 2)) units,
     * so having a large bench of low-level units never drags down the catch-up floor,
     * and training benched units up to (median - 2) never alters the top slice! */
    int k = (an + 1) / 2;
    if (k < 4) k = 4;
    if (k > 8) k = 8;
    if (k > an) k = an;
    int start = an - k;

    int med;
    if ((k & 1) != 0) {
        med = active[start + k / 2];
    } else {
        med = (active[start + k / 2 - 1] + active[start + k / 2]) / 2;
    }
    int floor_lv = med - 2;
    return (floor_lv >= 2) ? (int32_t)floor_lv : 0;
}

int32_t fe5e_calc_camp_catchup_exp(int unit_internal_lv, int unit_cur_exp, int unit_displayed_lv, int unit_max_lv, int squad_median_lv) {
    if (unit_max_lv <= 0) unit_max_lv = 20;
    if (unit_displayed_lv >= unit_max_lv) return 0; /* Already capped; never auto-promotes */
    if (unit_cur_exp < 0) unit_cur_exp = 0;
    if (unit_cur_exp > 99) unit_cur_exp = 99;

    int floor_lv = squad_median_lv - 2;
    if (floor_lv <= 1 || unit_internal_lv >= floor_lv) return 0;

    int needed = (floor_lv - unit_internal_lv) * 100 - unit_cur_exp;
    if (needed <= 0) return 0;

    /* Never overshoot class max level cap */
    int cap_exp = (unit_max_lv - unit_displayed_lv) * 100 - unit_cur_exp;
    if (cap_exp <= 0) return 0;
    if (needed > cap_exp) needed = cap_exp;

    /* At most 100 EXP (1 level) per chapter clear for organic camp progression */
    if (needed > 100) needed = 100;
    return (int32_t)needed;
}

uint8_t fe5e_double_support_threshold(uint8_t vanilla_thr, int rank_idx) {
    /* Preserve unavailable sentinel (99+) and 0 */
    if (vanilla_thr == 0u || vanilla_thr >= 99u) return vanilla_thr;
    if (rank_idx < 0) rank_idx = 0;
    if (rank_idx > 3) rank_idx = 3;
    /* Exact 2.0x points needed per rank while preserving Awakening's +1 conversation-watch step:
     *   C (idx 0): 2*C - 1  (e.g. 2->3, 3->5, 4->7; instant-ready 1 stays 1)
     *   B (idx 1): 2*B - 2  (e.g. 5->8, 7->12, 9->16)
     *   A (idx 2): 2*A - 3  (e.g. 9->15, 12->21, 15->27)
     *   S (idx 3): 2*S - 4  (e.g. 14->24, 18->32, 22->40) */
    int doubled = 2 * (int)vanilla_thr - (rank_idx + 1);
    if (doubled < (int)vanilla_thr) doubled = (int)vanilla_thr;
    if (doubled > 98) doubled = 98; /* Strictly < 99 so sentinel checks never misfire */
    return (uint8_t)doubled;
}

bool fe5e_support_bar_progress(
    uint8_t cur_pts,
    const uint8_t thr[4],
    int *out_cur_rank,
    int *out_max_rank,
    int *out_num,
    int *out_den,
    bool *out_ready
) {
    if (!thr) return false;
    int max_r = 0;
    for (int i = 0; i < 4; ++i) {
        if (thr[i] > 0u && thr[i] < 99u) {
            max_r = i + 1;
        }
    }
    if (max_r <= 0) {
        if (out_cur_rank) *out_cur_rank = 0;
        if (out_max_rank) *out_max_rank = 0;
        if (out_num)      *out_num      = 0;
        if (out_den)      *out_den      = 0;
        if (out_ready)    *out_ready    = false;
        return false;
    }

    int cur_r = 0;
    for (int i = max_r - 1; i >= 0; --i) {
        if (cur_pts >= thr[i]) {
            cur_r = i + 1;
            break;
        }
    }

    int num = 0, den = 1;
    bool ready = false;
    if (cur_r >= max_r) {
        num = 1;
        den = 1;
        ready = false;
    } else {
        int base_pts  = (cur_r > 0) ? (int)thr[cur_r - 1] : 0;
        int ready_pts = (int)thr[cur_r] - 1;
        if (ready_pts <= base_pts) {
            /* Story / instant-ready rank (e.g. C = 1 with base 0 -> ready_pts = 0) */
            num   = 1;
            den   = 1;
            ready = true;
        } else {
            den = ready_pts - base_pts;
            num = (int)cur_pts - base_pts;
            if (num < 0) num = 0;
            if (num >= den) {
                num   = den;
                ready = true;
            }
        }
    }

    if (out_cur_rank) *out_cur_rank = cur_r;
    if (out_max_rank) *out_max_rank = max_r;
    if (out_num)      *out_num      = num;
    if (out_den)      *out_den      = den;
    if (out_ready)    *out_ready    = ready;
    return true;
}
