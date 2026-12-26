#ifndef FE5E_RULES_H
#define FE5E_RULES_H

#include "fe5e_types.h"

/* Deterministic PRNG wrapper (xorshift32; can also consume game RNG state) */
typedef struct Fe5eRng {
    uint32_t state;
} Fe5eRng;

void    fe5e_rng_seed(Fe5eRng *rng, uint32_t seed);
uint8_t fe5e_rng_roll_die(Fe5eRng *rng, uint8_t sides);

/* BG3 class armor tier & promotion lookup for Awakening JobData index (0..82) */
Fe5eArmorTier fe5e_job_armor_tier(uint8_t job_idx);
bool          fe5e_job_is_promoted(uint8_t job_idx);
const char   *fe5e_armor_tier_name(Fe5eArmorTier tier);
bool          fe5e_has_halfling_luck(uint8_t fe_lck);

/* Slice 1.5b: Class-role 5e Pair-Up passives & support-scaled d20 Dual Strike / Dual Guard DCs */
Fe5ePartnerRole fe5e_partner_role(uint8_t job_idx);
const char     *fe5e_partner_role_name(Fe5ePartnerRole role);
Fe5ePairUpBonus fe5e_compute_pairup_bonus(const Fe5eUnitSnapshot *unit);
Fe5ePairUpBonus fe5e_compute_pairup_bonus_raw(uint8_t partner_job_idx, uint8_t support_rank, bool is_paired_up);
uint8_t         fe5e_dual_dc_to_pct(uint8_t dc);
uint8_t         fe5e_effective_crit_threshold(const Fe5eUnitSnapshot *attacker);

/* FE: Awakening stat -> 5e ability modifier & proficiency bonus */
int32_t fe5e_stat_to_mod(uint8_t fe_stat);
int32_t fe5e_proficiency_bonus(uint8_t level, bool is_promoted);

/* BG3 weapon enhancement (+0/+1/+2/+3), per-weapon accuracy, unit weapon rank '+' mastery, crit threshold, and effective/slayer modifiers */
int32_t            fe5e_weapon_enchant_bonus(uint8_t weapon_wexp, uint8_t weapon_might);
int32_t            fe5e_weapon_acc_bonus(uint16_t weapon_id);
Fe5eWeaponRankTier fe5e_wexp_to_rank_tier(uint8_t effective_wexp);
const char        *fe5e_rank_tier_label(Fe5eWeaponRankTier tier);
bool               fe5e_rank_tier_is_plus(Fe5eWeaponRankTier tier);
uint8_t            fe5e_weapon_effective_req_wexp(uint16_t weapon_id, uint8_t weapon_wexp);
Fe5eWeaponRankTier fe5e_weapon_mastery_tier(uint8_t unit_weapon_wexp, uint8_t weapon_req_wexp);
int32_t            fe5e_rank_atk_bonus_ex(uint8_t unit_weapon_wexp, uint8_t weapon_req_wexp);
int32_t            fe5e_rank_dmg_bonus_ex(uint8_t unit_weapon_wexp, uint8_t weapon_req_wexp);
int32_t            fe5e_rank_atk_bonus(uint8_t unit_weapon_wexp);
int32_t            fe5e_rank_dmg_bonus(uint8_t unit_weapon_wexp);
int32_t fe5e_forge_dmg_bonus(uint8_t forge_mt_pips);
int32_t fe5e_forge_hit_bonus(uint8_t forge_hit_pips);
uint8_t fe5e_forge_crit_bonus(uint8_t forge_crit_pips);
uint8_t fe5e_weapon_crit_threshold(uint8_t weapon_crit);
uint8_t fe5e_effective_match_mask(const Fe5eUnitSnapshot *attacker, const Fe5eUnitSnapshot *defender);
int32_t fe5e_effective_ac_pierce(uint8_t eff_match_mask);
int32_t fe5e_effective_slayer_atk_bonus(uint8_t eff_match_mask);

/* Compute full 5e damage profile (base weapon dice + bonus + 2d6 Slayer dice, min/max/avg) */
Fe5eDamageProfile fe5e_compute_damage_profile(const Fe5eUnitSnapshot *attacker, const Fe5eUnitSnapshot *defender);
int32_t fe5e_roll_damage_profile(Fe5eRng *rng, const Fe5eDamageProfile *prof, bool is_crit);

/* Derive 5e Armor Class and Attack Bonus from FE unit snapshots (standalone & matchup-aware) */
int32_t fe5e_compute_ac(const Fe5eUnitSnapshot *defender);
int32_t fe5e_compute_effective_ac(const Fe5eUnitSnapshot *attacker, const Fe5eUnitSnapshot *defender);
int32_t fe5e_compute_attack_bonus(const Fe5eUnitSnapshot *attacker);
int32_t fe5e_compute_effective_attack_bonus(const Fe5eUnitSnapshot *attacker, const Fe5eUnitSnapshot *defender);

/* Combine advantage & disadvantage sources per 5e rules (any of both -> normal) */
Fe5eRollMode fe5e_resolve_roll_mode(int advantage_sources, int disadvantage_sources);

/* Slice 1.5: Weapon Triangle direction (+1 win, -1 loss, 0 neutral) & unified matchup modifier resolver */
int8_t fe5e_weapon_triangle_dir(uint8_t atk_weapon_type, uint8_t def_weapon_type);
Fe5eMatchupModifiers fe5e_compute_matchup_modifiers(
    const Fe5eUnitSnapshot *attacker,
    const Fe5eUnitSnapshot *defender,
    bool enable_adv,
    Fe5eWtMode wt_mode,
    int force_roll_mode
);

/* Exact 5e hit probability [0..100] for FE Battle Forecast display */
uint8_t fe5e_calc_hit_chance_pct(int32_t attack_bonus, int32_t target_ac, Fe5eRollMode mode);
uint8_t fe5e_calc_hit_chance_pct_ex(int32_t attack_bonus, int32_t target_ac, Fe5eRollMode mode, bool has_luck);
uint8_t fe5e_calc_hit_chance_pct_bless(int32_t attack_bonus, int32_t target_ac, Fe5eRollMode mode, bool has_luck, uint8_t bless_die);

/* Exact 5e crit probability [0..100] for FE Battle Forecast display */
uint8_t fe5e_calc_crit_chance_pct(uint8_t crit_threshold, Fe5eRollMode mode);
uint8_t fe5e_calc_crit_chance_pct_ex(uint8_t crit_threshold, Fe5eRollMode mode, bool has_luck);

/* Slice 1.6 & 1.7: Per-weapon 5e dice, Finesse/DEX scaling, properties, damage types & live item text */
extern const Fe5eWeaponProfile g_fe5e_weapon_defaults[];
extern const uint32_t          g_fe5e_weapon_defaults_count;
extern const Fe5eWeaponHelpKey g_fe5e_weapon_hkeys[];
extern const uint32_t          g_fe5e_weapon_hkeys_count;

void              fe5e_weapons_set_enabled(bool enabled);
bool              fe5e_weapons_is_enabled(void);
bool              fe5e_weapons_reload_json(const char *path);
Fe5eWeaponProfile fe5e_weapon_lookup(uint16_t weapon_id);
const char       *fe5e_damage_type_name(Fe5eDamageType dt);
uint8_t           fe5e_primary_attack_stat(const Fe5eUnitSnapshot *attacker, bool *out_used_dex);
const Fe5eWeaponHelpKey *fe5e_find_weapon_by_hkey(const char *hkey);
bool              fe5e_format_weapon_description(const Fe5eWeaponHelpKey *hk, char *out_buf, uint32_t buf_size);

/* Slice 1.8: Spell Saving Throws (DEX/WIS vs Spell Save DC) & Damage Type Resistance / Vulnerability */
void            fe5e_saves_set_enabled(bool enabled);
bool            fe5e_saves_is_enabled(void);
Fe5eSaveType    fe5e_weapon_save_type(uint16_t weapon_id);
const char     *fe5e_save_type_name(Fe5eSaveType st);
int32_t         fe5e_compute_spell_save_dc(const Fe5eUnitSnapshot *caster);
int32_t         fe5e_compute_save_mod(const Fe5eUnitSnapshot *target, Fe5eSaveType st);
uint8_t         fe5e_calc_save_fail_pct(int32_t save_dc, int32_t save_mod);
Fe5eDmgAffinity fe5e_damage_affinity(const Fe5eUnitSnapshot *defender, Fe5eDamageType dt);

/* Slice 1.9: BG3-proportional Max HP scaling (default 60% of Awakening HP) */
int32_t         fe5e_scale_max_hp(int32_t vanilla_max_hp, int32_t scale_pct);

/* Slice 1.10: BG3 / 5e Healing Staves & Potions (Cure Wounds, Healing Word, Potions of Healing) */
typedef struct Fe5eHealProfile {
    bool        valid;
    bool        is_full_heal;
    bool        uses_mag;
    uint8_t     dice_count;
    uint8_t     dice_sides;
    int8_t      flat_bonus;
    int32_t     min_heal;
    int32_t     max_heal;
    int32_t     avg_heal;
    const char *label;
} Fe5eHealProfile;

void            fe5e_healing_set_enabled(bool enabled);
bool            fe5e_healing_is_enabled(void);
Fe5eHealProfile fe5e_compute_heal_profile(uint16_t item_id, uint8_t caster_mag);
int32_t         fe5e_roll_heal_profile(Fe5eRng *rng, const Fe5eHealProfile *hp);
bool            fe5e_format_heal_description_by_hkey(const char *hkey, char *out_buf, uint32_t buf_size);

/* Map FE weapon might to a 5e damage dice expression (legacy fallback) */
Fe5eDice fe5e_weapon_to_dice(uint8_t weapon_might, int32_t stat_mod);

/* Roll damage dice (doubles dice count on critical hit per 5e PHB/BG3) */
int32_t fe5e_roll_damage(Fe5eRng *rng, Fe5eDice dice, bool is_crit);

/* Resolve a complete 1d20 attack roll vs target AC */
Fe5eAttackResult fe5e_resolve_attack(
    Fe5eRng *rng,
    const Fe5eUnitSnapshot *attacker,
    const Fe5eUnitSnapshot *defender,
    Fe5eRollMode mode,
    uint8_t crit_threshold
);

/* Resolve a 1d20 attack roll with an optional forced die value (0 = random, 1..20 = forced) */
Fe5eAttackResult fe5e_resolve_attack_ex(
    Fe5eRng *rng,
    const Fe5eUnitSnapshot *attacker,
    const Fe5eUnitSnapshot *defender,
    Fe5eRollMode mode,
    uint8_t crit_threshold,
    uint8_t forced_d20
);

/* Slice 1.5: Resolve a 1d20 attack roll using unified Fe5eMatchupModifiers (WT ±2 / ADV / DIS / CXL) */
Fe5eAttackResult fe5e_resolve_attack_with_mods(
    Fe5eRng *rng,
    const Fe5eUnitSnapshot *attacker,
    const Fe5eUnitSnapshot *defender,
    const Fe5eMatchupModifiers *mods,
    uint8_t crit_threshold,
    uint8_t forced_d20
);

/* BG3 High Ground (+2) / Low Ground (-2) ranged attack roll modifier from ground-layer elevation */
int8_t fe5e_compute_elevation_mod(float atk_ground_y, float def_ground_y, bool is_ranged);

/* 5e Item Max Uses overrides (returns 0 for vanilla default):
 * - Healing Potions: Vulnerary (152)=2, Concoction (153)=1, Elixir (154)=1
 * - Arc-tier Tomes : Arcfire (104)=20, Arcthunder (109)=20, Arcwind (114)=20 */
uint8_t fe5e_get_item_max_uses_override(uint16_t item_id);

/* Continuous World-Space Ring Aura Skills (replaces 4-cardinal tile / Manhattan aura checks) */
#define FE5E_SKILL_TANTIVY    29u /* 0x1D: No allies within 3.50u -> +1 Atk, +1 AC */
#define FE5E_SKILL_FOCUS      30u /* 0x1E: No allies within 3.50u -> -1 Crit threshold */
#define FE5E_SKILL_CHARM      36u /* 0x24: Allies within 3.50u -> +1 Atk, +1 AC */
#define FE5E_SKILL_SOLIDARITY 37u /* 0x25: Adjacent allies (<= 1.50u) -> -1 Crit threshold, +1 AC */
#define FE5E_SKILL_DEMOISELLE 38u /* 0x26: Allies within 3.50u -> +1 AC */
#define FE5E_SKILL_HEX        39u /* 0x27: Adjacent enemies (<= 1.50u) -> -2 AC */
#define FE5E_SKILL_ANATHEMA   40u /* 0x28: Enemies within 3.50u -> -1 AC */

#define FE5E_AURA_RANGE_ADJ   1.50f /* Adjacent ring (matches FE5E_REACH_MELEE_STD) */
#define FE5E_AURA_RANGE_3     3.50f /* 3-tile continuous aura ring */

typedef struct Fe5eRingAuraUnit {
    uint32_t unit_ptr;
    uint8_t  faction;     /* 0=Player, 1=Enemy, 2=Ally */
    float    wx;
    float    wz;
    uint16_t skills[5];   /* Unit + 0xB4..0xBD */
} Fe5eRingAuraUnit;

typedef struct Fe5eRingAuraBonuses {
    int8_t  atk_mod;
    int8_t  ac_mod;
    uint8_t crit_bonus;   /* Reduces effective crit threshold (e.g. 20 -> 19) */
    bool    has_solidarity;
    bool    has_charm;
    bool    has_demoiselle;
    bool    has_hex;
    bool    has_anathema;
    bool    has_tantivy;
    bool    has_focus;
} Fe5eRingAuraBonuses;

/* Compute ring-based aura bonuses for `self` against all live map units (including Pair-Up partners). */
Fe5eRingAuraBonuses fe5e_compute_ring_auras(
    const Fe5eRingAuraUnit *self,
    const Fe5eRingAuraUnit *units,
    int unit_count
);

/* 5e Combat Passive Skills (25 Awakening skills mapped to bounded 5e rules) */
#define FE5E_SKILL_HIT_PLUS_20     9u /* 0x09: +2 Attack Roll */
#define FE5E_SKILL_AVOID_PLUS_10  10u /* 0x0A: +1 AC */
#define FE5E_SKILL_ODD_RHYTHM     21u /* 0x15: +1 Atk, +1 AC on Odd rounds */
#define FE5E_SKILL_EVEN_RHYTHM    22u /* 0x16: +1 Atk, +1 AC on Even rounds */
#define FE5E_SKILL_QUICK_BURN     23u /* 0x17: +2 Atk/AC Rounds 1-4, +1 Rounds 5-8 */
#define FE5E_SKILL_SLOW_BURN      24u /* 0x18: +1 Atk/AC Rounds 5-8, +2 Rounds 9+ */
#define FE5E_SKILL_LUCKY_SEVEN    25u /* 0x19: +2 Atk, +2 AC during Rounds 1-7 */
#define FE5E_SKILL_GAMBLE         26u /* 0x1A: -2 Atk, +1d6 Dmg (2d6 on Crit) */
#define FE5E_SKILL_OUTDOOR_FGTR   27u /* 0x1B: +1 Atk, +1 AC on outdoor maps */
#define FE5E_SKILL_INDOOR_FGTR    28u /* 0x1C: +1 Atk, +1 AC on indoor maps */
#define FE5E_SKILL_ZEAL           31u /* 0x1F: Crit Range +1 */
#define FE5E_SKILL_WRATH          32u /* 0x20: Crit Range +1 when HP <= 50% */
#define FE5E_SKILL_PRESCIENCE     33u /* 0x21: +1 Atk, +1 AC when initiating combat */
#define FE5E_SKILL_PATIENCE       34u /* 0x22: +1 Atk, +1 AC when defending */
#define FE5E_SKILL_UNDERDOG       35u /* 0x23: +1 Atk, +1 AC when lower effective level than foe */
#define FE5E_SKILL_SWORDFAIRE     48u /* 0x30: +2 Dmg when wielding a Sword */
#define FE5E_SKILL_LANCEFAIRE     49u /* 0x31: +2 Dmg when wielding a Lance */
#define FE5E_SKILL_AXEFAIRE       50u /* 0x32: +2 Dmg when wielding an Axe */
#define FE5E_SKILL_BOWFAIRE       51u /* 0x33: +2 Dmg when wielding a Bow */
#define FE5E_SKILL_TOMEFAIRE      52u /* 0x34: +2 Dmg when wielding a Tome */
#define FE5E_SKILL_SWORDBREAKER   64u /* 0x40: Adv vs Sword; Sword foes have Disadv vs you */
#define FE5E_SKILL_LANCEBREAKER   65u /* 0x41: Adv vs Lance; Lance foes have Disadv vs you */
#define FE5E_SKILL_AXEBREAKER     66u /* 0x42: Adv vs Axe; Axe foes have Disadv vs you */
#define FE5E_SKILL_BOWBREAKER     67u /* 0x43: Adv vs Bow; Bow foes have Disadv vs you */
#define FE5E_SKILL_TOMEBREAKER    68u /* 0x44: Adv vs Tome; Tome foes have Disadv vs you */

typedef struct Fe5ePassiveSkillContext {
    uint16_t skills[5];       /* Self equipped skills (Unit + 0xB4..0xBD) */
    uint8_t  weapon_type;     /* Self weapon type (0..4, 6..7, or 0xFF if unarmed/staff) */
    uint8_t  hp_current;      /* Self current HP */
    uint8_t  hp_max;          /* Self max HP */
    uint8_t  eff_level;       /* Self effective level (level + (is_promoted ? 20 : 0)) */
    uint32_t round;           /* Current 1-based combat round (0 = outside active battle) */
    int8_t   indoor_state;    /* 1 = indoor map, 0 = outdoor map, -1 = not on a chapter map */
    bool     in_combat;       /* True during forecast/combat; false on standalone stat sheet */
    bool     is_initiating;   /* True when initiating combat (Prescience), false when defending (Patience) */
    bool     has_foe;         /* True when opponent context is available */
    uint8_t  foe_weapon_type; /* Opponent weapon type (0..4, or 0xFF) */
    uint8_t  foe_eff_level;   /* Opponent effective level */
    uint16_t foe_skills[5];   /* Opponent equipped skills (checks foe's Breaker -> Disadvantage) */
} Fe5ePassiveSkillContext;

typedef struct Fe5ePassiveSkillBonuses {
    int8_t  atk_mod;
    int8_t  ac_mod;
    int8_t  dmg_mod;
    uint8_t crit_bonus;
    uint8_t dmg_dice_count;   /* Gamble: 1 (doubles to 2 on Crit) */
    uint8_t dmg_dice_sides;   /* Gamble: 6 */
    bool    adv_breaker;      /* Self's Breaker matches foe's weapon */
    bool    dis_breaker;      /* Foe's Breaker matches self's weapon */
} Fe5ePassiveSkillBonuses;

/* Compute bounded 5e bonuses for Awakening's 25 combat passive skills. */
Fe5ePassiveSkillBonuses fe5e_compute_passive_skills(const Fe5ePassiveSkillContext *ctx);

/* 5e Weapon Proficiency pacing:
 * - Staves (weapon_type == 5): full vanilla WEXP (+2, or +4 with Discipline) at all ranks
 * - Weapons (0..4) at E-rank (current_total_wexp < d_rank_threshold): full vanilla (+2) to avoid E-rank hell
 * - Weapons (0..4) at D-rank and above: halved (+1 normal, +2 with Discipline) to match 5e engagement pacing */
int32_t fe5e_scale_weapon_exp(int weapon_type, int current_total_wexp, int d_rank_threshold, int vanilla_gain);

/* Pair-Up 50% Shared EXP:
 * - Partner receives 50% of Lead's earned EXP when partner_internal_lv <= lead_internal_lv
 * - Scales smoothly down when partner_internal_lv > lead_internal_lv so overleveled partners (e.g. Frederick)
 *   cannot farm low-level kills from the backline */
int32_t fe5e_calc_pairup_shared_exp(int lead_exp, int lead_internal_lv, int partner_internal_lv);

/* Camp Catch-Up EXP (Manual [Y] Level-Up in Battle Prep / Inventory / Units List):
 * - Computes active squad median internal level (naturally filtering early promoted Jagen outliers
 *   like Frederick and ignoring benched units via the active top-half slice)
 * - Soft Floor = active_median - 2; pressing Y chains authentic native Awakening Level-Up screens
 *   up to the floor (never auto-promoting past max_lv) */
int32_t fe5e_calc_squad_median_level(const int *internal_levels, int count);
int32_t fe5e_calc_camp_train_floor(const int *roster_ilvs, int count);
int32_t fe5e_calc_camp_catchup_exp(int unit_internal_lv, int unit_cur_exp, int unit_displayed_lv, int unit_max_lv, int squad_median_lv);

/* Remap vanilla Awakening weapon rank requirement / class base WEXP (1/16/36/61/91)
 * to our padded 201-WEXP track (1/16/56/106/166); idempotent if already padded. */
uint8_t fe5e_remap_vanilla_wexp_threshold(uint8_t raw_wexp);

/* Remap vanilla Awakening PersonData+0x3E character starting WEXP (0..91) onto the
 * padded 201-WEXP track, preserving exact original weapon rank (E/D/C/B/A) and
 * intra-rank starting progress so recruits can always wield their default weapons. */
uint8_t fe5e_remap_vanilla_person_wexp(uint8_t vanilla_wexp);

/* Support Progression 2x Nerf & Visual Progress Bar helpers:
 * - fe5e_double_support_threshold: doubles the required support points per rank (C/B/A/S,
 *   rank_idx = 0..3) while preserving Awakening's +1 conversation-watch step and 99 sentinel.
 * - fe5e_support_bar_progress: computes current rank (0..max_rank), max rank (0..4),
 *   progress numerator/denominator toward next conversation, and whether next rank is ready. */
uint8_t fe5e_double_support_threshold(uint8_t vanilla_thr, int rank_idx);
bool fe5e_support_bar_progress(
    uint8_t cur_pts,
    const uint8_t thr[4],
    int *out_cur_rank,
    int *out_max_rank,
    int *out_num,
    int *out_den,
    bool *out_ready
);

#endif /* FE5E_RULES_H */
