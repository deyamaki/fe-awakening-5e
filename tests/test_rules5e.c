#include "fe5e_rules.h"
#include "fe5e_throw.h"
#include "fe5e_actions.h"
#include "fe5e_ai_free_move.h"
#include "fe5e_camera.h"
#include "fe5e_downed.h"
#include "fe5e_free_move.h"
#include "fe5e_initiative.h"
#include "fe5e_reactions.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Helper terrain callback for Continuous AI wall-avoidance unit test */
static float test_wall_terrain_cb(void *ctx, int tx, int tz) {
    (void)ctx;
    if (tx == 6 && tz >= 3 && tz <= 7) return -1.0f; /* Vertical wall from z=3..7 */
    return 1.0f;
}

/* Helper elevation callback for BG3 AI High Ground hunting test (ridge at z <= 4.5 -> y=2.0) */
static float test_hill_height_cb(void *ctx, float wx, float wz) {
    (void)ctx;
    (void)wx;
    return (wz <= 4.5f) ? 2.0f : 0.0f;
}

/* Helper terrain callbacks for dual-stage cliff-clamping tests */
static float test_cliff_left_cb(void *ctx, int tx, int tz) {
    (void)ctx;
    (void)tz;
    return (tx <= 10) ? -1.0f : 1.0f; /* Cliff wall along x <= 10 */
}

static float test_corner_cliff_cb(void *ctx, int tx, int tz) {
    (void)ctx;
    return (tx == 10 && tz == 13) ? -1.0f : 1.0f; /* Single diagonal corner cliff at (10,13) */
}

/* Helper terrain callbacks for obstacle- & blocker-aware danger field tests */
static float test_choke_wall_cb(void *ctx, int tx, int tz) {
    (void)ctx;
    /* Solid vertical wall at tx == 5 with a single 1-tile chokepoint gap at tz == 5 */
    if (tx == 5 && tz != 5) return -1.0f;
    return 1.0f;
}

static float test_forest_belt_cb(void *ctx, int tx, int tz) {
    (void)ctx;
    (void)tz;
    return (tx >= 4 && tx <= 8) ? 2.0f : 1.0f; /* 2x movement cost forest belt */
}

int main(void) {
    /* 1. Advantage/Disadvantage cancellation per 5e PHB/BG3 */
    assert(fe5e_resolve_roll_mode(0, 0) == FE5E_ROLL_NORMAL);
    assert(fe5e_resolve_roll_mode(2, 0) == FE5E_ROLL_ADVANTAGE);
    assert(fe5e_resolve_roll_mode(0, 1) == FE5E_ROLL_DISADVANTAGE);
    assert(fe5e_resolve_roll_mode(3, 1) == FE5E_ROLL_NORMAL);

    /* 2. Exact hit probabilities (attack_bonus=+5 vs AC 15 => need 10+ => 11/20 = 55%) */
    assert(fe5e_calc_hit_chance_pct(5, 15, FE5E_ROLL_NORMAL) == 55);
    /* Advantage: 1 - (9/20)^2 = 319/400 = 79.75% -> 80% */
    assert(fe5e_calc_hit_chance_pct(5, 15, FE5E_ROLL_ADVANTAGE) == 80);
    /* Disadvantage: (11/20)^2 = 121/400 = 30.25% -> 30% */
    assert(fe5e_calc_hit_chance_pct(5, 15, FE5E_ROLL_DISADVANTAGE) == 30);

    /* Nat 1 auto-miss cap (95% normal, 99% with Halfling Luck), Nat 20 auto-hit floor (5% normal) */
    assert(fe5e_calc_hit_chance_pct(30, 10, FE5E_ROLL_NORMAL) == 95);
    assert(fe5e_calc_hit_chance_pct_ex(30, 10, FE5E_ROLL_NORMAL, true) == 99);
    assert(fe5e_calc_hit_chance_pct(-5, 30, FE5E_ROLL_NORMAL) == 5);

    /* 3. Crit probability (Nat 20 = 5% normal, 10% adv, 0% disadv rounded) */
    assert(fe5e_calc_crit_chance_pct(20, FE5E_ROLL_NORMAL) == 5);
    assert(fe5e_calc_crit_chance_pct(20, FE5E_ROLL_ADVANTAGE) == 10);
    assert(fe5e_calc_crit_chance_pct(19, FE5E_ROLL_NORMAL) == 10);

    /* 4. Authentic BG3 Class Armor Tiers */
    /* Heavy Armor (Knight=10, General=16): ignores slow SPD completely! */
    Fe5eUnitSnapshot slow_knight = { .class_id = 10, .fe_def = 20, .fe_spd = 1 };
    assert(fe5e_job_armor_tier(10) == FE5E_ARMOR_HEAVY);
    assert(fe5e_compute_ac(&slow_knight) == 18); /* Full Plate AC 18, zero penalty for SPD=1 */

    Fe5eUnitSnapshot tank_general = { .class_id = 16, .fe_def = 25, .fe_spd = 2 };
    assert(fe5e_compute_ac(&tank_general) == 19); /* Plate +1 */
    tank_general.fe_def = 30;
    assert(fe5e_compute_ac(&tank_general) == 20); /* Plate +2 / Shield */
    tank_general.fe_def = 50;
    assert(fe5e_compute_ac(&tank_general) == 24); /* Mythic Plate + Shield */

    /* Light Armor (Assassin=38, promoted): 12 + full Dex */
    Fe5eUnitSnapshot assassin = { .class_id = 38, .fe_def = 4, .fe_spd = 20 };
    assert(fe5e_job_armor_tier(38) == FE5E_ARMOR_LIGHT);
    assert(fe5e_compute_ac(&assassin) == 16);

    /* Unarmored / Robes (Mage=54): 10 + full Dex */
    Fe5eUnitSnapshot mage = { .class_id = 54, .fe_def = 4, .fe_spd = 8 };
    assert(fe5e_job_armor_tier(54) == FE5E_ARMOR_UNARMORED);
    assert(fe5e_compute_ac(&mage) == 10);

    /* Unarmored Defense (Berserker=24): 10 + Dex + Con(DEF) */
    Fe5eUnitSnapshot berserker = { .class_id = 24, .fe_def = 15, .fe_spd = 15 };
    assert(fe5e_job_armor_tier(24) == FE5E_ARMOR_UNARMORED_DEF);
    assert(fe5e_compute_ac(&berserker) == 16);

    /* 5. End-to-end attack simulation */
    Fe5eRng rng;
    fe5e_rng_seed(&rng, 123456u);

    Fe5eUnitSnapshot chrom = {
        .unit_id = 1, .class_id = 0, .level = 1, .is_promoted = 0,
        .hp_current = 20, .hp_max = 20,
        .fe_str = 7, .fe_mag = 1, .fe_skl = 8, .fe_spd = 8,
        .fe_lck = 5, .fe_def = 7, .fe_res = 1,
        .weapon_might = 5, .weapon_hit = 85, .is_magic = false,
    };
    Fe5eUnitSnapshot brigand = {
        .unit_id = 2, .class_id = 18, .level = 1, .is_promoted = 0,
        .hp_current = 22, .hp_max = 22,
        .fe_str = 6, .fe_mag = 0, .fe_skl = 4, .fe_spd = 5,
        .fe_lck = 2, .fe_def = 4, .fe_res = 0,
        .weapon_might = 7, .weapon_hit = 70, .is_magic = false,
    };

    int hits = 0, crits = 0, fumbles = 0;
    for (int i = 0; i < 10000; ++i) {
        Fe5eAttackResult r = fe5e_resolve_attack(&rng, &chrom, &brigand, FE5E_ROLL_NORMAL, 20);
        assert(r.chosen_die >= 1 && r.chosen_die <= 20);
        if (r.is_fumble) {
            assert(!r.is_hit && r.damage == 0);
            fumbles++;
        }
        if (r.is_crit) {
            assert(r.is_hit && r.damage >= 1);
            crits++;
        }
        if (r.is_hit) {
            assert(r.damage >= 1);
            hits++;
        }
    }

    int expected_pct = fe5e_calc_hit_chance_pct(
        fe5e_compute_attack_bonus(&chrom),
        fe5e_compute_ac(&brigand),
        FE5E_ROLL_NORMAL
    );
    printf("Chrom atk=+%d vs Brigand AC=%d (forecast=%d%%): hits=%d/10000 crits=%d fumbles=%d\n",
           fe5e_compute_attack_bonus(&chrom), fe5e_compute_ac(&brigand),
           expected_pct, hits, crits, fumbles);
    assert(hits > (expected_pct - 3) * 100 && hits < (expected_pct + 3) * 100);
    assert(crits > 350 && crits < 650);
    assert(fumbles > 350 && fumbles < 650);

    /* 6. Deterministic forced-die tests + Halfling Luck (LCK >= 20 rerolls Nat 1!) */
    Fe5eAttackResult r_nat1 = fe5e_resolve_attack_ex(&rng, &chrom, &brigand, FE5E_ROLL_NORMAL, 20, 1);
    assert(r_nat1.is_fumble && !r_nat1.is_hit && !r_nat1.lucky_reroll && r_nat1.damage == 0);

    Fe5eUnitSnapshot lucky_chrom = chrom;
    lucky_chrom.fe_lck = 19;
    assert(!fe5e_has_halfling_luck(lucky_chrom.fe_lck));
    lucky_chrom.fe_lck = 20;
    assert(fe5e_has_halfling_luck(lucky_chrom.fe_lck));
    int rerolled_non1 = 0;
    for (int i = 0; i < 100; ++i) {
        Fe5eAttackResult rl = fe5e_resolve_attack_ex(&rng, &lucky_chrom, &brigand, FE5E_ROLL_NORMAL, 20, 1);
        assert(rl.lucky_reroll && rl.orig_die_before_luck == 1);
        if (rl.chosen_die > 1) rerolled_non1++;
    }
    assert(rerolled_non1 > 80); /* Halfling Luck saves ~95% of Nat 1s! */

    Fe5eAttackResult r_nat20 = fe5e_resolve_attack_ex(&rng, &chrom, &brigand, FE5E_ROLL_NORMAL, 20, 20);
    assert(!r_nat20.is_fumble && r_nat20.is_hit && r_nat20.is_crit && r_nat20.damage >= 1);

    int32_t ac = fe5e_compute_ac(&brigand);
    int32_t ab = fe5e_compute_attack_bonus(&chrom);
    int32_t exact_die = ac - ab;
    if (exact_die >= 2 && exact_die <= 19) {
        Fe5eAttackResult r_eq = fe5e_resolve_attack_ex(&rng, &chrom, &brigand, FE5E_ROLL_NORMAL, 20, (uint8_t)exact_die);
        assert(r_eq.is_hit && !r_eq.is_crit && r_eq.total_roll == ac);
        Fe5eAttackResult r_lo = fe5e_resolve_attack_ex(&rng, &chrom, &brigand, FE5E_ROLL_NORMAL, 20, (uint8_t)(exact_die - 1));
        assert(!r_lo.is_hit && !r_lo.is_crit && r_lo.total_roll == ac - 1);
    }

    /* 7. BG3 Weapon Enchantment (+0/+1/+2/+3), Effective/Slayer weapons, and Killer 19-20 crit */
    assert(fe5e_weapon_enchant_bonus(16, 5) == 0);  /* Iron Sword: +0 */
    assert(fe5e_weapon_enchant_bonus(36, 8) == 1);  /* Steel Sword: +1 */
    assert(fe5e_weapon_enchant_bonus(61, 11) == 2); /* Silver Sword: +2 */
    assert(fe5e_weapon_enchant_bonus(91, 9) == 3);  /* Brave Sword: +3 */
    assert(fe5e_weapon_enchant_bonus(1, 15) == 3);  /* Exalted Falchion (Prf mt=15): +3 */
    assert(fe5e_weapon_crit_threshold(0) == 20);
    assert(fe5e_weapon_crit_threshold(30) == 19);   /* Killing Edge: 19-20 */

    /* Hammer (eff=0x10 Armored) vs General (type=0x10 Armored, DEF=30 -> base AC 20 -> pierced to AC 16!) */
    Fe5eUnitSnapshot hammer_hero = chrom;
    hammer_hero.weapon_eff_mask = FE5E_EFF_ARMORED;
    hammer_hero.weapon_wexp = 16;
    Fe5eUnitSnapshot armored_gen = tank_general;
    armored_gen.fe_def = 30;
    armored_gen.unit_type_mask = FE5E_EFF_ARMORED;
    assert(fe5e_compute_ac(&armored_gen) == 20);
    assert(fe5e_compute_effective_ac(&hammer_hero, &armored_gen) == 16);

    /* Wyrmslayer (eff=0x02 Dragon) vs Manakete (type=0x02 Dragon): +3d6 Slayer Dice (+6d6 on Crit) */
    Fe5eUnitSnapshot wyrm_user = chrom;
    wyrm_user.fe_str = 16;         /* +3 mod */
    wyrm_user.weapon_might = 8;    /* 1d8 */
    wyrm_user.weapon_wexp = 16;    /* D-rank (+0 ench) */
    wyrm_user.unit_weapon_wexp = 61; /* Rank B wielding D-rank Wyrmslayer -> D+ Mastery (+0 Atk, +1 Dmg) */
    wyrm_user.weapon_eff_mask = FE5E_EFF_DRAGON;
    Fe5eUnitSnapshot manakete = { .class_id = 68, .unit_type_mask = FE5E_EFF_DRAGON, .fe_def = 12, .fe_spd = 12 };
    Fe5eDamageProfile dp = fe5e_compute_damage_profile(&wyrm_user, &manakete);
    /* 1d8 + 3d6 + (3 Str + 0 Ench + 1 D+ Mastery = 4) => min 8, max 30, avg 19 */
    assert(dp.base_dice.count == 1 && dp.base_dice.sides == 8 && dp.base_dice.bonus == 4);
    assert(dp.slayer_dice_count == 3 && dp.slayer_dice_sides == 6);
    assert(dp.min_dmg == 8 && dp.max_dmg == 30 && dp.avg_dmg == 19);

    /* Weapon Rank '+' Sub-Tier & Tier-Matched Proficiency checks (Padded 201-WEXP Track, no E+) */
    assert(fe5e_wexp_to_rank_tier(0)   == FE5E_WRANK_NONE   && strcmp(fe5e_rank_tier_label(FE5E_WRANK_NONE),   "-")  == 0);
    assert(fe5e_wexp_to_rank_tier(1)   == FE5E_WRANK_E      && !fe5e_rank_tier_is_plus(FE5E_WRANK_E));
    assert(fe5e_wexp_to_rank_tier(15)  == FE5E_WRANK_E      && strcmp(fe5e_rank_tier_label(FE5E_WRANK_E),      "E")  == 0);
    assert(fe5e_wexp_to_rank_tier(16)  == FE5E_WRANK_D      && !fe5e_rank_tier_is_plus(FE5E_WRANK_D));
    assert(fe5e_wexp_to_rank_tier(35)  == FE5E_WRANK_D);
    assert(fe5e_wexp_to_rank_tier(36)  == FE5E_WRANK_D_PLUS && fe5e_rank_tier_is_plus(FE5E_WRANK_D_PLUS));
    assert(fe5e_wexp_to_rank_tier(55)  == FE5E_WRANK_D_PLUS && strcmp(fe5e_rank_tier_label(FE5E_WRANK_D_PLUS), "D+") == 0);
    assert(fe5e_wexp_to_rank_tier(56)  == FE5E_WRANK_C      && !fe5e_rank_tier_is_plus(FE5E_WRANK_C));
    assert(fe5e_wexp_to_rank_tier(80)  == FE5E_WRANK_C);
    assert(fe5e_wexp_to_rank_tier(81)  == FE5E_WRANK_C_PLUS && fe5e_rank_tier_is_plus(FE5E_WRANK_C_PLUS));
    assert(fe5e_wexp_to_rank_tier(105) == FE5E_WRANK_C_PLUS && strcmp(fe5e_rank_tier_label(FE5E_WRANK_C_PLUS), "C+") == 0);
    assert(fe5e_wexp_to_rank_tier(106) == FE5E_WRANK_B      && !fe5e_rank_tier_is_plus(FE5E_WRANK_B));
    assert(fe5e_wexp_to_rank_tier(135) == FE5E_WRANK_B);
    assert(fe5e_wexp_to_rank_tier(136) == FE5E_WRANK_B_PLUS && fe5e_rank_tier_is_plus(FE5E_WRANK_B_PLUS));
    assert(fe5e_wexp_to_rank_tier(165) == FE5E_WRANK_B_PLUS && strcmp(fe5e_rank_tier_label(FE5E_WRANK_B_PLUS), "B+") == 0);
    assert(fe5e_wexp_to_rank_tier(166) == FE5E_WRANK_A      && !fe5e_rank_tier_is_plus(FE5E_WRANK_A));
    assert(fe5e_wexp_to_rank_tier(200) == FE5E_WRANK_A);
    assert(fe5e_wexp_to_rank_tier(201) == FE5E_WRANK_A_PLUS && fe5e_rank_tier_is_plus(FE5E_WRANK_A_PLUS));
    assert(strcmp(fe5e_rank_tier_label(FE5E_WRANK_A_PLUS), "A+") == 0);

    /* Disjoint vanilla <-> padded weapon req_wexp idempotence */
    assert(fe5e_remap_vanilla_wexp_threshold(1)   == FE5E_WEXP_E);
    assert(fe5e_remap_vanilla_wexp_threshold(16)  == FE5E_WEXP_D);
    assert(fe5e_remap_vanilla_wexp_threshold(36)  == FE5E_WEXP_C && fe5e_remap_vanilla_wexp_threshold(56)  == FE5E_WEXP_C);
    assert(fe5e_remap_vanilla_wexp_threshold(61)  == FE5E_WEXP_B && fe5e_remap_vanilla_wexp_threshold(106) == FE5E_WEXP_B);
    assert(fe5e_remap_vanilla_wexp_threshold(91)  == FE5E_WEXP_A && fe5e_remap_vanilla_wexp_threshold(166) == FE5E_WEXP_A);
    /* PersonData+0x3E character starting WEXP remapping (Lon'qu C=36->56, Frederick B=61->106, Say'ri A=91->166) */
    assert(fe5e_remap_vanilla_person_wexp(0)  == 0);
    assert(fe5e_remap_vanilla_person_wexp(1)  == FE5E_WEXP_E);
    assert(fe5e_remap_vanilla_person_wexp(10) == 10);
    assert(fe5e_remap_vanilla_person_wexp(16) == FE5E_WEXP_D);
    assert(fe5e_remap_vanilla_person_wexp(26) == 26); /* Mid-D stays in D, never falsely jumps to D+ */
    assert(fe5e_remap_vanilla_person_wexp(36) == FE5E_WEXP_C); /* Lon'qu C Sword -> 56 (can wield Killing Edge!) */
    assert(fe5e_remap_vanilla_person_wexp(46) == 66);          /* Mid-C preserves +10 inside C (56..80) */
    assert(fe5e_remap_vanilla_person_wexp(61) == FE5E_WEXP_B); /* B -> 106 */
    assert(fe5e_remap_vanilla_person_wexp(76) == 121);         /* Mid-B preserves +15 inside B (106..135) */
    assert(fe5e_remap_vanilla_person_wexp(91) == FE5E_WEXP_A); /* A -> 166 */

    /* Tier-Matched Proficiency: base letter equips with +0 mastery; weapon's own '+' unlocks mastery! */
    assert(fe5e_rank_atk_bonus_ex(15, 1)    == 0 && fe5e_rank_dmg_bonus_ex(15, 1)    == 0); /* E Bronze: no E+ */
    assert(fe5e_rank_atk_bonus_ex(16, 16)   == 0 && fe5e_rank_dmg_bonus_ex(16, 16)   == 0); /* D Iron: unlocked, +0 */
    assert(fe5e_rank_atk_bonus_ex(36, 16)   == 0 && fe5e_rank_dmg_bonus_ex(36, 16)   == 1); /* D+ Iron: +0/+1 */
    assert(fe5e_rank_atk_bonus_ex(56, 56)   == 0 && fe5e_rank_dmg_bonus_ex(56, 56)   == 0); /* C Steel: unlocked, +0 */
    assert(fe5e_rank_atk_bonus_ex(56, 16)   == 0 && fe5e_rank_dmg_bonus_ex(56, 16)   == 1); /* C Iron: D+ mastered! */
    assert(fe5e_rank_atk_bonus_ex(81, 56)   == 0 && fe5e_rank_dmg_bonus_ex(81, 56)   == 2); /* C+ Steel: +0/+2 */
    assert(fe5e_rank_atk_bonus_ex(106, 106) == 0 && fe5e_rank_dmg_bonus_ex(106, 106) == 0); /* B Silver: unlocked, +0 */
    assert(fe5e_rank_atk_bonus_ex(136, 106) == 1 && fe5e_rank_dmg_bonus_ex(136, 106) == 2); /* B+ Silver: +1/+2 */
    assert(fe5e_rank_atk_bonus_ex(166, 166) == 0 && fe5e_rank_dmg_bonus_ex(166, 166) == 0); /* A Brave: unlocked, +0 */
    assert(fe5e_rank_atk_bonus_ex(201, 166) == 1 && fe5e_rank_dmg_bonus_ex(201, 166) == 3); /* A+ Brave: +1/+3 */
    /* Signature Prf tier mapping (Falchion/Rapier=D, Parallel=B, Exalted=A, Bronze=E) */
    assert(fe5e_weapon_effective_req_wexp(1, 1)  == FE5E_WEXP_E);
    assert(fe5e_weapon_effective_req_wexp(10, 1) == FE5E_WEXP_D);
    assert(fe5e_weapon_effective_req_wexp(15, 1) == FE5E_WEXP_D);
    assert(fe5e_weapon_effective_req_wexp(17, 1) == FE5E_WEXP_B);
    assert(fe5e_weapon_effective_req_wexp(16, 1) == FE5E_WEXP_A);
    /* Legacy 1-arg wrappers reflect highest unlocked '+' tier */
    assert(fe5e_rank_atk_bonus(36)  == 0 && fe5e_rank_dmg_bonus(36)  == 1);
    assert(fe5e_rank_atk_bonus(81)  == 0 && fe5e_rank_dmg_bonus(81)  == 2);
    assert(fe5e_rank_atk_bonus(136) == 1 && fe5e_rank_dmg_bonus(136) == 2);
    assert(fe5e_rank_atk_bonus(201) == 1 && fe5e_rank_dmg_bonus(201) == 3);

    /* BG3 Bounded Accuracy check: Promoted Lv10 Silver Axe (STR22 SKL18 RankA -> B+ Mastery +1) = +11 vs AC17 -> 75% Norm, 56% Dis! */
    Fe5eUnitSnapshot cordelia = {
        .level = 10, .is_promoted = 1, .class_id = 47,
        .fe_str = 22, .fe_skl = 18, .weapon_id = 61, .weapon_might = 15,
        .weapon_wexp = FE5E_WEXP_B, .unit_weapon_wexp = FE5E_WEXP_A
    };
    int32_t cord_atk = fe5e_compute_attack_bonus(&cordelia);
    assert(cord_atk == 11);
    assert(fe5e_calc_hit_chance_pct(cord_atk, 17, FE5E_ROLL_NORMAL) == 75);
    assert(fe5e_calc_hit_chance_pct(cord_atk, 17, FE5E_ROLL_DISADVANTAGE) == 56);

    /* Crit rolls double BOTH base dice and Slayer dice (2d8 + 6d6 + 4 => range [12..56]) */
    for (int i = 0; i < 200; ++i) {
        int32_t cd = fe5e_roll_damage_profile(&rng, &dp, true);
        assert(cd >= 12 && cd <= 56);
    }

    /* Killing Edge (weapon_crit=30) crits on a rolled 19! */
    Fe5eUnitSnapshot killer_user = chrom;
    killer_user.weapon_crit = 30;
    Fe5eAttackResult r_19 = fe5e_resolve_attack_ex(&rng, &killer_user, &brigand, FE5E_ROLL_NORMAL, 20, 19);
    assert(r_19.is_hit && r_19.is_crit && r_19.crit_threshold == 19);

    /* Slice 1.5: Weapon Triangle direction (0=Sword > 2=Axe > 1=Lance > 0=Sword; Bow/Tome/Unarmed = 0) */
    assert(fe5e_weapon_triangle_dir(0, 2) == 1);
    assert(fe5e_weapon_triangle_dir(2, 1) == 1);
    assert(fe5e_weapon_triangle_dir(1, 0) == 1);
    assert(fe5e_weapon_triangle_dir(2, 0) == -1);
    assert(fe5e_weapon_triangle_dir(1, 2) == -1);
    assert(fe5e_weapon_triangle_dir(0, 1) == -1);
    assert(fe5e_weapon_triangle_dir(0, 0) == 0);
    assert(fe5e_weapon_triangle_dir(3, 0) == 0);
    assert(fe5e_weapon_triangle_dir(0, 0xFF) == 0);

    /* Slice 1.5: Rapier (Sword, eff=Armored) vs General with Bronze Lance (Lance, Armored):
     *   - Mode 1 (WT ADV/DIS): Effective ADV + WT DIS -> strictly CANCELS to Normal (canceled=true)!
     *   - Mode 2 (WT ±2 ATK):  Effective ADV stays ADV + flat -2 Attack Roll (canceled=false)!
     *   - Mode 0 (WT OFF):     Effective ADV stays ADV + 0 Attack Roll!
     */
    Fe5eUnitSnapshot rapier_chrom = chrom;
    rapier_chrom.weapon_type = 0; /* Sword */
    rapier_chrom.weapon_eff_mask = FE5E_EFF_ARMORED;
    Fe5eUnitSnapshot lance_gen = armored_gen;
    lance_gen.weapon_type = 1; /* Lance */

    Fe5eMatchupModifiers m_advdis = fe5e_compute_matchup_modifiers(&rapier_chrom, &lance_gen, true, FE5E_WT_ADV_DIS, 0);
    assert(m_advdis.wt_dir == -1 && m_advdis.wt_atk_mod == 0);
    assert(m_advdis.adv_sources == 1 && m_advdis.dis_sources == 1);
    assert(m_advdis.canceled && m_advdis.mode == FE5E_ROLL_NORMAL);

    Fe5eMatchupModifiers m_pm2 = fe5e_compute_matchup_modifiers(&rapier_chrom, &lance_gen, true, FE5E_WT_PLUS_MINUS_2, 0);
    assert(m_pm2.wt_dir == -1 && m_pm2.wt_atk_mod == -2);
    assert(!m_pm2.canceled && m_pm2.mode == FE5E_ROLL_ADVANTAGE);
    Fe5eAttackResult r_pm2 = fe5e_resolve_attack_with_mods(&rng, &rapier_chrom, &lance_gen, &m_pm2, 20, 12);
    assert(r_pm2.wt_atk_mod == -2 && r_pm2.attack_bonus == fe5e_compute_effective_attack_bonus(&rapier_chrom, &lance_gen) - 2);

    Fe5eMatchupModifiers m_off = fe5e_compute_matchup_modifiers(&rapier_chrom, &lance_gen, true, FE5E_WT_OFF, 0);
    assert(m_off.wt_atk_mod == 0 && !m_off.canceled && m_off.mode == FE5E_ROLL_ADVANTAGE);

    /* Enemy Lance counterattacking Sword in WT ADV/DIS gets clean Advantage! */
    Fe5eMatchupModifiers m_enemy = fe5e_compute_matchup_modifiers(&lance_gen, &rapier_chrom, true, FE5E_WT_ADV_DIS, 0);
    assert(m_enemy.wt_dir == 1 && !m_enemy.canceled && m_enemy.mode == FE5E_ROLL_ADVANTAGE);

    /* Slice 1.5b: Role-Based 5e Pair-Up Passives & d20 Dual Strike/Guard Scaling */
    /* 1. Healer partner (Cleric = 53): None=+1 Atk, C/B=+1d4 Bless, A/S=+1d4 Bless & +1 AC */
    Fe5ePairUpBonus pu_h0 = fe5e_compute_pairup_bonus_raw(53, 0, true);
    Fe5ePairUpBonus pu_h1 = fe5e_compute_pairup_bonus_raw(53, 1, true);
    Fe5ePairUpBonus pu_h4 = fe5e_compute_pairup_bonus_raw(53, 4, true);
    assert(pu_h0.role == FE5E_PARTNER_HEALER && pu_h0.atk_bonus == 1 && pu_h0.bless_die == 0);
    assert(pu_h1.bless_die == 4 && pu_h1.ac_bonus == 0);
    assert(pu_h4.bless_die == 4 && pu_h4.ac_bonus == 1);
    assert(fe5e_dual_dc_to_pct(pu_h0.dual_strike_dc) == 20 && fe5e_dual_dc_to_pct(pu_h4.dual_strike_dc) == 60);
    assert(fe5e_dual_dc_to_pct(pu_h0.dual_guard_dc) == 5 && fe5e_dual_dc_to_pct(pu_h4.dual_guard_dc) == 25);

    /* 2. Heavy Armor partner (General = 16): None=+1 AC, C/B=+2 AC, A/S=+2 AC & -1 dmg taken + Heavy Guard -1 DC! */
    Fe5ePairUpBonus pu_k0 = fe5e_compute_pairup_bonus_raw(16, 0, true);
    Fe5ePairUpBonus pu_k2 = fe5e_compute_pairup_bonus_raw(16, 2, true);
    Fe5ePairUpBonus pu_k3 = fe5e_compute_pairup_bonus_raw(16, 3, true);
    assert(pu_k0.ac_bonus == 1 && pu_k0.dual_guard_dc == 19); /* Heavy -1 DC => 10% at None */
    assert(pu_k2.ac_bonus == 2 && pu_k2.dmg_reduction == 0);
    assert(pu_k3.ac_bonus == 2 && pu_k3.dmg_reduction == 1);

    /* 3. Striker partner (Myrmidon = 32): C/B gives 19-20 Crit Range; Vanguard (Lord = 0) gives +1d4/+1d6 Dmg */
    Fe5eUnitSnapshot paired_chrom = chrom;
    paired_chrom.pair_active = true;
    paired_chrom.pair_job_idx = 32; /* Myrmidon */
    paired_chrom.pair_support_rank = 2; /* B */
    assert(fe5e_effective_crit_threshold(&paired_chrom) == 19);

    paired_chrom.pair_job_idx = 53; /* Cleric B -> +1d4 Bless */
    uint8_t hit_no_bless = fe5e_calc_hit_chance_pct_bless(2, 14, FE5E_ROLL_NORMAL, false, 0);
    uint8_t hit_bless    = fe5e_calc_hit_chance_pct_bless(2, 14, FE5E_ROLL_NORMAL, false, 4);
    assert(hit_no_bless == 45 && hit_bless > hit_no_bless && hit_bless <= 60); /* +2.5 avg => ~58% */
    Fe5eAttackResult r_bless = fe5e_resolve_attack_with_mods(&rng, &paired_chrom, &brigand, &m_off, 20, 10);
    assert(r_bless.bless_die == 4 && r_bless.bless_roll >= 1 && r_bless.bless_roll <= 4);
    assert(r_bless.total_roll == 10 + r_bless.attack_bonus + r_bless.bless_roll);

    /* 4. Vanguard A-rank partner adds +1d6 to damage profile and Defender Heavy A-rank subtracts 1 dmg */
    paired_chrom.pair_job_idx = 0; /* Lord = Vanguard */
    paired_chrom.pair_support_rank = 3; /* A -> +1d6 Dmg */
    Fe5eUnitSnapshot paired_def = brigand;
    paired_def.pair_active = true;
    paired_def.pair_job_idx = 16; /* General A -> +2 AC & -1 dmg taken */
    paired_def.pair_support_rank = 3;
    assert(fe5e_compute_ac(&paired_def) == fe5e_compute_ac(&brigand) + 2);
    Fe5eDamageProfile dp_pu = fe5e_compute_damage_profile(&paired_chrom, &paired_def);
    assert(dp_pu.pair_dice_count == 1 && dp_pu.pair_dice_sides == 6 && dp_pu.dmg_reduction == 1);

    /* 5. Adjacent ally (NOT Paired Up): +2 harder Dual Strike DC (-10%), 0% Dual Guard, NO role passives */
    Fe5ePairUpBonus adj_0 = fe5e_compute_pairup_bonus_raw(16, 0, false);
    Fe5ePairUpBonus adj_4 = fe5e_compute_pairup_bonus_raw(16, 4, false);
    assert(!adj_0.active && adj_0.ac_bonus == 0 && adj_0.bless_die == 0);
    assert(adj_0.dual_strike_dc == 19 && fe5e_dual_dc_to_pct(adj_0.dual_strike_dc) == 10);
    assert(adj_4.dual_strike_dc == 11 && fe5e_dual_dc_to_pct(adj_4.dual_strike_dc) == 50);
    assert(fe5e_dual_dc_to_pct(adj_0.dual_guard_dc) == 0 && fe5e_dual_dc_to_pct(adj_4.dual_guard_dc) == 0);

    /* Slice 1.6: Per-Weapon 5e Table (Finesse, Bow DEX, Greataxe 1d12, Levin Sword MAG, 18-20 Crit, JSON reload) */
    assert(fe5e_weapons_reload_json("data/weapons_5e.json"));

    /* 1. Finesse (Killing Edge id=8, 1d8 Slashing, Finesse, Crit 19-20): fast Myrmidon (STR 8, SPD 25) uses SPD! */
    Fe5eUnitSnapshot myrm = { .level = 10, .class_id = 32, .fe_str = 8, .fe_spd = 25, .fe_skl = 18, .weapon_id = 8, .weapon_might = 9 };
    bool used_dex = false;
    assert(fe5e_primary_attack_stat(&myrm, &used_dex) == 25 && used_dex);
    Fe5eDamageProfile dp_ke = fe5e_compute_damage_profile(&myrm, &brigand);
    assert(dp_ke.base_dice.count == 1 && dp_ke.base_dice.sides == 8 && dp_ke.used_dex && dp_ke.damage_type == FE5E_DMG_SLASHING);
    assert(fe5e_effective_crit_threshold(&myrm) == 19);

    /* 2. Bow (Silver Bow id=85, 1d10 Piercing, Ranged DEX): always uses SPD even if STR > SPD! */
    Fe5eUnitSnapshot arch = { .level = 10, .class_id = 30, .fe_str = 24, .fe_spd = 18, .weapon_id = 85, .weapon_might = 13 };
    assert(fe5e_primary_attack_stat(&arch, &used_dex) == 18 && used_dex);
    Fe5eDamageProfile dp_bow = fe5e_compute_damage_profile(&arch, &brigand);
    assert(dp_bow.base_dice.count == 1 && dp_bow.base_dice.sides == 10 && dp_bow.damage_type == FE5E_DMG_PIERCING);

    /* 3. Heavy Greataxe (Steel Axe id=60, 1d12 Slashing Heavy): pure STR even if SPD > STR! */
    Fe5eUnitSnapshot axeman = { .level = 10, .class_id = 18, .fe_str = 14, .fe_spd = 24, .weapon_id = 60, .weapon_might = 11 };
    assert(fe5e_primary_attack_stat(&axeman, &used_dex) == 14 && !used_dex);
    Fe5eDamageProfile dp_axe = fe5e_compute_damage_profile(&axeman, &brigand);
    assert(dp_axe.base_dice.count == 1 && dp_axe.base_dice.sides == 12 && (dp_axe.weapon_props & FE5E_WPROP_HEAVY));

    /* 4. Magic Sword (Levin Sword id=9, 1d8 Lightning Magic): scales off MAG! */
    Fe5eUnitSnapshot levin = { .level = 10, .class_id = 6, .fe_str = 10, .fe_mag = 24, .fe_spd = 20, .weapon_id = 9, .weapon_might = 10 };
    assert(fe5e_primary_attack_stat(&levin, &used_dex) == 24 && !used_dex);
    Fe5eDamageProfile dp_levin = fe5e_compute_damage_profile(&levin, &brigand);
    assert(dp_levin.damage_type == FE5E_DMG_LIGHTNING && dp_levin.base_dice.sides == 8);

    /* 5. Iconic 18-20 Crit weapons (Sol Katti id=22, Ruin id=121) & Radiant Falchion (id=16 = 2d6 Radiant) */
    Fe5eUnitSnapshot solk = myrm; solk.weapon_id = 22;
    assert(fe5e_effective_crit_threshold(&solk) == 18);
    Fe5eUnitSnapshot ruin_m = { .level = 10, .class_id = 66, .fe_mag = 22, .weapon_id = 121 };
    assert(fe5e_effective_crit_threshold(&ruin_m) == 18);
    assert(fe5e_weapon_lookup(16).dice_count == 2 && fe5e_weapon_lookup(16).dice_sides == 6 && fe5e_weapon_lookup(16).damage_type == FE5E_DMG_RADIANT);

    /* 6. Disable toggle cleanly falls back to STR + might-based dice */
    fe5e_weapons_set_enabled(false);
    assert(fe5e_primary_attack_stat(&myrm, &used_dex) == 8 && !used_dex);
    fe5e_weapons_set_enabled(true);

    /* Slice 1.7: Live weapon description formatting from data/weapons_5e.json */
    assert(g_fe5e_weapon_hkeys_count >= 120u);
    const Fe5eWeaponHelpKey *rapier_hk = NULL;
    for (uint32_t i = 0; i < g_fe5e_weapon_hkeys_count; ++i) {
        if (g_fe5e_weapon_hkeys[i].item_id == 10u) { rapier_hk = &g_fe5e_weapon_hkeys[i]; break; }
    }
    assert(rapier_hk != NULL);
    assert(fe5e_find_weapon_by_hkey(rapier_hk->hkey) == rapier_hk);
    char desc_buf[128];
    assert(fe5e_format_weapon_description(rapier_hk, desc_buf, sizeof(desc_buf)));
    assert(strstr(desc_buf, "1d8 Piercing") != NULL && strstr(desc_buf, "Finesse") != NULL && strstr(desc_buf, "Anti-Armor") != NULL);

    /* Slice 1.8: Spell Saving Throws (DEX/WIS vs DC, Half Damage on Save) & Damage Type Affinities */
    assert(fe5e_weapon_save_type(102) == FE5E_SAVE_NONE); /* Fire = Spell Attack */
    assert(fe5e_weapon_save_type(105) == FE5E_SAVE_DEX);  /* Bolganone = DEX Save */
    assert(fe5e_weapon_save_type(110) == FE5E_SAVE_DEX);  /* Thoron = DEX Save (Lightning) */
    assert(fe5e_weapon_save_type(118) == FE5E_SAVE_WIS);  /* Book of Naga = WIS Save (Radiant) */
    assert(fe5e_weapon_save_type(123) == FE5E_SAVE_WIS);  /* Goetia = WIS Save (Necrotic) */

    /* 1. Armored General vs Thoron (DEX Save + Lightning 2x VULN) */
    Fe5eUnitSnapshot sage_caster = {
        .level = 10, .is_promoted = 1, .class_id = 61, .fe_mag = 25,
        .weapon_id = 110, .weapon_wexp = 61, .weapon_might = 14, .is_magic = true
    }; /* Prof +3, MAG 25 (+5), Wpn+2 => Save DC = 8 + 3 + 5 + 2 = 18 */
    Fe5eUnitSnapshot save_gen = {
        .level = 10, .is_promoted = 1, .class_id = 16, .fe_spd = 10, .fe_def = 30, .fe_res = 8,
        .unit_type_mask = FE5E_EFF_ARMORED
    }; /* General: NOT DEX-save proficient, SPD 10 (+1), RES 8 (0) */
    assert(fe5e_compute_spell_save_dc(&sage_caster) == 18);
    assert(fe5e_compute_save_mod(&save_gen, FE5E_SAVE_DEX) == 1);
    assert(fe5e_calc_save_fail_pct(18, 1) == 80); /* fails on 1..16 = 80% */
    assert(fe5e_damage_affinity(&save_gen, FE5E_DMG_LIGHTNING) == FE5E_AFFINITY_VULNERABLE);
    assert(fe5e_damage_affinity(&save_gen, FE5E_DMG_FORCE) == FE5E_AFFINITY_RESISTANT);

    /* Save-for-Half execution: forced d20=5 -> 5+1=6 < 18 (FAIL => Full 2x VULN dmg); d20=19 -> 20 >= 18 (SAVE => Half!) */
    Fe5eRng rng_a, rng_b;
    fe5e_rng_seed(&rng_a, 12345u);
    fe5e_rng_seed(&rng_b, 12345u);
    Fe5eAttackResult r_fail = fe5e_resolve_attack_with_mods(&rng_a, &sage_caster, &save_gen, NULL, 20, 5);
    Fe5eAttackResult r_save = fe5e_resolve_attack_with_mods(&rng_b, &sage_caster, &save_gen, NULL, 20, 19);
    assert(r_fail.is_save_spell && !r_fail.target_saved && r_fail.is_hit && !r_fail.is_crit);
    assert(r_save.is_save_spell && r_save.target_saved && r_save.is_hit && !r_save.is_crit);
    assert(r_save.damage == (r_fail.damage / 2)); /* Exact Half Damage on successful Save! */

    /* 2. WIS Save proficiency & Radiant 2x VULN / Necrotic 0.5x RES on Sorcerer & Monster */
    Fe5eUnitSnapshot sorc = { .level = 10, .is_promoted = 1, .class_id = 65, .fe_res = 20 };
    assert(fe5e_compute_save_mod(&sorc, FE5E_SAVE_WIS) == fe5e_stat_to_mod(20) + 3); /* Proficient (+Prof) */
    assert(fe5e_damage_affinity(&sorc, FE5E_DMG_RADIANT) == FE5E_AFFINITY_VULNERABLE);
    assert(fe5e_damage_affinity(&sorc, FE5E_DMG_NECROTIC) == FE5E_AFFINITY_RESISTANT);

    /* 3. Dragon Fire RES, Pegasus Fire/Lightning RES, Holy Radiant/Necrotic RES, Barbarian Bludgeoning RES */
    Fe5eUnitSnapshot dragon_u = { .class_id = 68, .unit_type_mask = FE5E_EFF_DRAGON };
    Fe5eUnitSnapshot peg_u    = { .class_id = 43 };
    Fe5eUnitSnapshot cleric_u = { .class_id = 53 };
    Fe5eUnitSnapshot barb_u   = { .class_id = 18 };
    assert(fe5e_damage_affinity(&dragon_u, FE5E_DMG_FIRE) == FE5E_AFFINITY_RESISTANT);
    assert(fe5e_damage_affinity(&peg_u, FE5E_DMG_FIRE) == FE5E_AFFINITY_RESISTANT);
    assert(fe5e_damage_affinity(&peg_u, FE5E_DMG_LIGHTNING) == FE5E_AFFINITY_RESISTANT);
    assert(fe5e_damage_affinity(&cleric_u, FE5E_DMG_RADIANT) == FE5E_AFFINITY_RESISTANT);
    assert(fe5e_damage_affinity(&cleric_u, FE5E_DMG_NECROTIC) == FE5E_AFFINITY_RESISTANT);
    assert(fe5e_damage_affinity(&barb_u, FE5E_DMG_BLUDGEONING) == FE5E_AFFINITY_RESISTANT);

    /* 4. Weapon description automatically shows DEX Save (Half) for Thoron */
    const Fe5eWeaponHelpKey *thoron_hk = NULL;
    for (uint32_t i = 0; i < g_fe5e_weapon_hkeys_count; ++i) {
        if (g_fe5e_weapon_hkeys[i].item_id == 110u) { thoron_hk = &g_fe5e_weapon_hkeys[i]; break; }
    }
    assert(thoron_hk != NULL);
    assert(fe5e_format_weapon_description(thoron_hk, desc_buf, sizeof(desc_buf)));
    assert(strstr(desc_buf, "Lightning") != NULL && strstr(desc_buf, "DEX Save (Half)") != NULL);

    /* 5. Toggle OFF cleanly reverts to normal Attack Rolls & neutral affinity */
    fe5e_saves_set_enabled(false);
    assert(fe5e_weapon_save_type(110) == FE5E_SAVE_NONE);
    assert(fe5e_damage_affinity(&save_gen, FE5E_DMG_LIGHTNING) == FE5E_AFFINITY_NORMAL);
    fe5e_saves_set_enabled(true);

    /* Slice 1.9: BG3-Proportional Max HP Scaling */
    assert(fe5e_scale_max_hp(20, 60) == 12);
    assert(fe5e_scale_max_hp(24, 60) == 14);
    assert(fe5e_scale_max_hp(26, 60) == 16);
    assert(fe5e_scale_max_hp(80, 60) == 48);
    assert(fe5e_scale_max_hp(1, 60) == 1);
    assert(fe5e_scale_max_hp(20, 100) == 20);

    /* Slice 1.10: BG3 / 5e Healing Staves & Potions */
    Fe5eHealProfile hp_heal = fe5e_compute_heal_profile(133, 12); /* Heal: 1d8 + MAG(12 -> +2) = 3..10 */
    assert(hp_heal.valid && hp_heal.dice_count == 1 && hp_heal.dice_sides == 8 && hp_heal.flat_bonus == 2);
    assert(hp_heal.min_heal == 3 && hp_heal.max_heal == 10);
    Fe5eHealProfile hp_mend = fe5e_compute_heal_profile(134, 15); /* Mend: 2d8 + 3 = 5..19 */
    assert(hp_mend.valid && hp_mend.dice_count == 2 && hp_mend.dice_sides == 8 && hp_mend.min_heal == 5 && hp_mend.max_heal == 19);
    Fe5eHealProfile hp_vuln = fe5e_compute_heal_profile(152, 0);  /* Vulnerary: 2d4 + 2 = 4..10 */
    assert(hp_vuln.valid && !hp_vuln.uses_mag && hp_vuln.min_heal == 4 && hp_vuln.max_heal == 10 && hp_vuln.avg_heal == 7);
    Fe5eHealProfile hp_conc = fe5e_compute_heal_profile(153, 0);  /* Concoction: 4d4 + 4 = 8..20 */
    assert(hp_conc.valid && hp_conc.min_heal == 8 && hp_conc.max_heal == 20 && hp_conc.avg_heal == 14);
    Fe5eHealProfile hp_elix = fe5e_compute_heal_profile(154, 0);  /* Elixir: BG3 Superior Healing 8d4 + 8 = 16..40 */
    assert(hp_elix.valid && !hp_elix.is_full_heal && hp_elix.dice_count == 8 && hp_elix.dice_sides == 4 &&
           hp_elix.flat_bonus == 8 && hp_elix.min_heal == 16 && hp_elix.max_heal == 40 && hp_elix.avg_heal == 28);
    for (int i = 0; i < 200; ++i) {
        int32_t re = fe5e_roll_heal_profile(&rng, &hp_elix);
        assert(re >= 16 && re <= 40);
    }
    for (int i = 0; i < 200; ++i) {
        int32_t rv = fe5e_roll_heal_profile(&rng, &hp_vuln);
        assert(rv >= 4 && rv <= 10);
    }
    assert(fe5e_format_heal_description_by_hkey("MIID_H_\217\235\226\362", desc_buf, sizeof(desc_buf)));
    assert(strstr(desc_buf, "2d4+2") != NULL);
    fe5e_healing_set_enabled(false);
    assert(!fe5e_compute_heal_profile(133, 12).valid);
    fe5e_healing_set_enabled(true);

    /* Pillar 4: BG3 Individual Initiative (1d4 + DEX) & Linked Turns */
    {
        Fe5eInitQueue iq;
        Fe5eRng irng;
        fe5e_rng_seed(&irng, 0x13579BDFu);
        fe5e_init_reset(&iq, 4u); /* Authentic BG3 1d4 */
        assert(iq.die_sides == 4u && iq.round == 1u);

        /* 4 units: fast Player A (SPD 18 -> +4), Player B (SPD 16 -> +3),
           slow Enemy C (SPD 6 -> -1), very slow Player D (SPD 2 -> -2) */
        Fe5eInitUnitInput ulist[4] = {
            { 0x1001u, 0u, 0u, 18u, 0u },
            { 0x1002u, 0u, 0u, 16u, 0u },
            { 0x2001u, 0u, 1u,  6u, 0u },
            { 0x1003u, 0u, 0u,  2u, 0u },
        };
        fe5e_init_sync_units(&iq, &irng, ulist, 4u);
        assert(iq.count == 4u);
        for (uint32_t i = 0; i < iq.count; ++i) {
            assert(iq.entries[i].die_roll >= 1u && iq.entries[i].die_roll <= 4u);
            assert(iq.entries[i].score == (int16_t)iq.entries[i].die_roll + iq.entries[i].dex_mod);
            if (i > 0) assert(iq.entries[i - 1].score >= iq.entries[i].score);
        }

        /* Deterministic tie-break test: identical score & SPD -> Player > Ally > Enemy */
        Fe5eInitQueue tq;
        fe5e_init_reset(&tq, 4u);
        Fe5eInitUnitInput tlist[3] = {
            { 0x3001u, 0u, 1u, 10u, 0u }, /* Enemy */
            { 0x3002u, 0u, 2u, 10u, 0u }, /* Ally */
            { 0x3003u, 0u, 0u, 10u, 0u }, /* Player */
        };
        fe5e_init_sync_units(&tq, NULL, tlist, 3u); /* NULL rng -> deterministic roll=1 */
        assert(tq.entries[0].unit_ptr == 0x3003u); /* Player wins tie */
        assert(tq.entries[1].unit_ptr == 0x3002u); /* Ally second */
        assert(tq.entries[2].unit_ptr == 0x3001u); /* Enemy third */

        /* Linked Turns test: [Player A, Player B, Enemy C, Player D] -> A+B linked, then C solo, then D solo */
        Fe5eInitQueue lq;
        fe5e_init_reset(&lq, 4u);
        fe5e_init_sync_units(&lq, NULL, ulist, 4u); /* roll=1 for all: scores +5, +4, 0, -1 */
        bool new_rnd = false;
        uint32_t g1 = fe5e_init_select_next_group(&lq, true, &new_rnd);
        assert(g1 == 2u && !new_rnd && lq.active_faction == 0u);
        assert(fe5e_init_is_unit_active(&lq, 0x1001u));
        assert(fe5e_init_is_unit_active(&lq, 0x1002u));
        assert(!fe5e_init_is_unit_active(&lq, 0x1003u)); /* Split by Enemy C! */
        assert(fe5e_init_find(&lq, 0x1001u)->display_rank == 1u);
        assert(fe5e_init_find(&lq, 0x1002u)->display_rank == 2u);
        assert(fe5e_init_find(&lq, 0x2001u)->display_rank == 3u);
        assert(fe5e_init_find(&lq, 0x1003u)->display_rank == 4u);

        /* Advance -> Enemy C solo */
        fe5e_init_finish_active_group(&lq);
        uint32_t g2 = fe5e_init_select_next_group(&lq, true, &new_rnd);
        assert(g2 == 1u && !new_rnd && lq.active_faction == 1u);
        assert(fe5e_init_active_lead_unit(&lq) == 0x2001u);
        assert(fe5e_init_find(&lq, 0x1001u)->display_rank == 0u); /* Acted */
        assert(fe5e_init_find(&lq, 0x2001u)->display_rank == 1u); /* Up now */
        assert(fe5e_init_find(&lq, 0x1003u)->display_rank == 2u); /* Next */

        /* Advance -> Player D solo */
        fe5e_init_finish_active_group(&lq);
        uint32_t g3 = fe5e_init_select_next_group(&lq, true, &new_rnd);
        assert(g3 == 1u && !new_rnd && lq.active_faction == 0u);
        assert(fe5e_init_active_lead_unit(&lq) == 0x1003u);

        /* Advance -> Round 2 wrap! */
        fe5e_init_finish_active_group(&lq);
        uint32_t g4 = fe5e_init_select_next_group(&lq, true, &new_rnd);
        assert(g4 == 2u && new_rnd && lq.round == 2u && lq.active_faction == 0u);

        /* Non-linked mode selects strictly 1 unit even when adjacent players lead */
        Fe5eInitQueue sq;
        fe5e_init_reset(&sq, 4u);
        fe5e_init_sync_units(&sq, NULL, ulist, 4u);
        assert(fe5e_init_select_next_group(&sq, false, &new_rnd) == 1u);
        assert(fe5e_init_is_unit_active(&sq, 0x1001u) && !fe5e_init_is_unit_active(&sq, 0x1002u));

        /* Dynamic sync: Enemy C dies, Reinforcement Enemy E spawns */
        Fe5eInitUnitInput ulist2[4] = {
            { 0x1001u, 0u, 0u, 18u, 0u },
            { 0x1002u, 0u, 0u, 16u, 0u },
            { 0x1003u, 0u, 0u,  2u, 0u },
            { 0x2099u, 0u, 1u, 14u, 0u }, /* New reinforcement */
        };
        fe5e_init_sync_units(&lq, &irng, ulist2, 4u);
        assert(fe5e_init_find(&lq, 0x2001u) == NULL); /* Pruned */
        assert(fe5e_init_find(&lq, 0x2099u) != NULL); /* Added with fresh roll */

        /* Option 1 (1 Turn Per Pair Per Round): Switch->Wait & Separate continuity */
        {
            Fe5eInitQueue pq;
            fe5e_init_reset(&pq, 4u);
            /* Virion (0x5001, Lead, paired w/ Sully 0x5002 Back) + Enemy (0x6001) */
            Fe5eInitUnitInput p_start[2] = {
                { 0x5001u, 0x5002u, 0u, 16u, 0u },
                { 0x6001u, 0u,      1u, 10u, 0u },
            };
            fe5e_init_sync_units(&pq, NULL, p_start, 2u);
            bool nr_p = false;
            assert(fe5e_init_select_next_group(&pq, true, &nr_p) == 1u);
            assert(fe5e_init_is_unit_active(&pq, 0x5001u));

            /* Virion moves, Switches to Sully (0x5002 Lead, 0x5001 Back), and Waits! */
            fe5e_init_finish_active_group(&pq);
            Fe5eInitUnitInput p_switched[2] = {
                { 0x5002u, 0x5001u, 0u, 14u, 0u },
                { 0x6001u, 0u,      1u, 10u, 0u },
            };
            fe5e_init_sync_units(&pq, NULL, p_switched, 2u);
            const Fe5eInitEntry *sully_e = fe5e_init_find(&pq, 0x5002u);
            assert(sully_e != NULL && sully_e->acted == 1u); /* Inherited acted=1 — NO 2nd turn! */
            assert(fe5e_init_find(&pq, 0x5001u) == NULL);

            /* Next turn MUST be Enemy (not Sully again!) */
            assert(fe5e_init_select_next_group(&pq, true, &nr_p) == 1u);
            assert(!nr_p && pq.active_faction == 1u && fe5e_init_is_unit_active(&pq, 0x6001u));

            /* Enemy finishes -> Round 2 starts -> Sully/Virion pair gets its 1 turn */
            fe5e_init_finish_active_group(&pq);
            assert(fe5e_init_select_next_group(&pq, true, &nr_p) == 1u);
            assert(nr_p && pq.round == 2u && fe5e_init_is_unit_active(&pq, 0x5002u));

            /* Separate test: Sully drops Virion -> BOTH Sully and dropped Virion are acted=1 in Round 2 */
            fe5e_init_finish_active_group(&pq);
            Fe5eInitUnitInput p_sep[3] = {
                { 0x5002u, 0u, 0u, 14u, 0u },
                { 0x5001u, 0u, 0u, 16u, 0u },
                { 0x6001u, 0u, 1u, 10u, 0u },
            };
            fe5e_init_sync_units(&pq, NULL, p_sep, 3u);
            assert(fe5e_init_find(&pq, 0x5002u)->acted == 1u);
            assert(fe5e_init_find(&pq, 0x5001u)->acted == 1u); /* Dropped unit cannot act same round! */
        }

        /* Tabletop 5e 1d20 mode produces valid rolls in 1..20 */
        Fe5eInitQueue d20q;
        fe5e_init_reset(&d20q, 20u);
        fe5e_init_sync_units(&d20q, &irng, ulist, 4u);
        assert(d20q.die_sides == 20u);
        for (uint32_t i = 0; i < d20q.count; ++i) {
            assert(d20q.entries[i].die_roll >= 1u && d20q.entries[i].die_roll <= 20u);
        }
    }

    /* Pillar 4b: BG3 Action / Bonus Action / Split Movement Economy */
    {
        /* Verify exact user-approved command cost classifications */
        assert(fe5e_actions_classify_mind(FE5E_MIND_ATTACK, 0u, false) == FE5E_COST_ACTION);
        assert(fe5e_actions_classify_mind(FE5E_MIND_DANCE,  0u, false) == FE5E_COST_ACTION);
        assert(fe5e_actions_classify_mind(FE5E_MIND_STAFF, 133u, false) == FE5E_COST_ACTION); /* Heal = Action */
        assert(fe5e_actions_classify_mind(FE5E_MIND_STAFF, 134u, false) == FE5E_COST_ACTION); /* Mend = Action */
        assert(fe5e_actions_classify_mind(FE5E_MIND_STAFF, FE5E_ITEM_PHYSIC, false) == FE5E_COST_BONUS); /* Physic = Bonus Action! */
        assert(fe5e_actions_classify_mind(FE5E_MIND_ITEM_USE, 152u, false) == FE5E_COST_BONUS); /* Vulnerary = Bonus */
        assert(fe5e_actions_classify_mind(FE5E_MIND_RALLY,   0u, false) == FE5E_COST_BONUS);
        assert(fe5e_actions_classify_mind(FE5E_MIND_DOOR,    0u, false) == FE5E_COST_BONUS);
        assert(fe5e_actions_classify_mind(FE5E_MIND_CHEST,   0u, false) == FE5E_COST_BONUS);
        assert(fe5e_actions_classify_mind(FE5E_MIND_VISIT_1, 0u, false) == FE5E_COST_BONUS);
        assert(fe5e_actions_classify_mind(FE5E_MIND_PAIR_UP, 0u, false) == FE5E_COST_ACTION);
        assert(fe5e_actions_classify_mind(FE5E_MIND_TALK,    0u, false) == FE5E_COST_FREE);
        assert(fe5e_actions_classify_mind(FE5E_MIND_TRADE,   0u, false) == FE5E_COST_FREE);
        assert(fe5e_actions_classify_mind(FE5E_MIND_SWITCH,  0u, false) == FE5E_COST_FREE);
        assert(fe5e_actions_classify_mind(FE5E_MIND_TRANSFER,0u, false) == FE5E_COST_FREE);
        assert(fe5e_actions_classify_mind(FE5E_MIND_SEPARATE,0u, false) == FE5E_COST_END_TURN); /* Default FE cost */
        assert(fe5e_actions_classify_mind(FE5E_MIND_SEPARATE,0u, true)  == FE5E_COST_BONUS);    /* Experimental toggle */
        assert(fe5e_actions_classify_mind(FE5E_MIND_WAIT,    0u, false) == FE5E_COST_END_TURN);

        /* Split Movement + Bonus Action -> Action flow */
        Fe5eActionTable at;
        fe5e_actions_reset_all(&at);
        Fe5eUnitActionState *chrom = fe5e_actions_begin_turn(&at, 0x3001u, 5);
        assert(chrom->actions_left == 1u && chrom->bonus_actions_left == 1u && chrom->mov_spent == 0);
        assert(fe5e_actions_remaining_mov(chrom, 5) == 5);

        /* Move 3 tiles & Drink Vulnerary (Bonus) -> stays ACTIVE with 2 Mov & 1 Action left! */
        bool end1 = fe5e_actions_consume(chrom, FE5E_COST_BONUS, 3, 5, false, false);
        assert(!end1);
        assert(chrom->actions_left == 1u && chrom->bonus_actions_left == 0u);
        assert(fe5e_actions_remaining_mov(chrom, 5) == 2);
        assert(fe5e_actions_can_pay(chrom, FE5E_COST_ACTION));
        assert(!fe5e_actions_can_pay(chrom, FE5E_COST_BONUS));
        assert(fe5e_actions_can_pay(chrom, FE5E_COST_FREE));

        /* Talk (Free) -> spends neither Action nor Bonus, stays ACTIVE */
        bool end_talk = fe5e_actions_consume(chrom, FE5E_COST_FREE, 1, 5, false, false);
        assert(!end_talk && chrom->actions_left == 1u && fe5e_actions_remaining_mov(chrom, 5) == 1);

        /* Move 1 tile & Attack (Action) -> both spent -> auto-ends turn! */
        bool end2 = fe5e_actions_consume(chrom, FE5E_COST_ACTION, 1, 5, false, false);
        assert(end2 && chrom->actions_left == 0u && chrom->bonus_actions_left == 0u);

        /* Smart Auto-End vs Keep Active after Action first */
        Fe5eUnitActionState *robin = fe5e_actions_begin_turn(&at, 0x3002u, 5);
        /* Full move (5/5) + Attack with NO usable bonus -> Smart Auto-End = true */
        assert(fe5e_actions_consume(robin, FE5E_COST_ACTION, 5, 5, false, false) == true);

        /* Full move (5/5) + Attack WITH usable Vulnerary -> stays ACTIVE! */
        robin = fe5e_actions_begin_turn(&at, 0x3002u, 5);
        assert(fe5e_actions_consume(robin, FE5E_COST_ACTION, 5, 5, true, false) == false);
        assert(robin->actions_left == 0u && robin->bonus_actions_left == 1u && fe5e_actions_remaining_mov(robin, 5) == 0);
        /* Drinks Vulnerary -> ends turn! */
        assert(fe5e_actions_consume(robin, FE5E_COST_BONUS, 0, 5, false, false) == true);

        /* Partial move (2/5) + Attack -> stays ACTIVE with 3 Mov left even with no bonus items! */
        robin = fe5e_actions_begin_turn(&at, 0x3002u, 5);
        assert(fe5e_actions_consume(robin, FE5E_COST_ACTION, 2, 5, false, false) == false);
        assert(fe5e_actions_remaining_mov(robin, 5) == 3);
        /* Explicit Wait -> ends turn immediately! */
        assert(fe5e_actions_consume(robin, FE5E_COST_END_TURN, 3, 5, false, false) == true);

        /* Pair-Up Switch transfers spent Action/Bonus/Mov cleanly without granting free Mov from higher-Mov partner */
        Fe5eUnitActionState *lissa = fe5e_actions_begin_turn(&at, 0x3003u, 5);
        assert(!fe5e_actions_consume(lissa, FE5E_COST_BONUS, 2, 5, false, false)); /* Physic + 2 Mov -> 3 left */
        fe5e_actions_transfer_switch(&at, 0x3003u, 0x3004u, 7); /* Switch to Frederick (Mov 7) */
        assert(fe5e_actions_find(&at, 0x3003u) == NULL);
        Fe5eUnitActionState *fred = fe5e_actions_find(&at, 0x3004u);
        assert(fred != NULL && fred->actions_left == 1u && fred->bonus_actions_left == 0u);
        assert(fe5e_actions_remaining_mov(fred, 7) == 3); /* Strictly capped at Lissa's 3 remaining Mov! */

        /* BG3 Player Dash (Action): move 2 tiles -> Dash -> +5 Mov => 8/10 left, ACT=0, BNS=1 */
        Fe5eUnitActionState *dasher = fe5e_actions_begin_turn(&at, 0x3005u, 5);
        assert(fe5e_actions_apply_dash(dasher, 2, 5));
        assert(dasher->actions_left == 0u && dasher->bonus_actions_left == 1u && dasher->dashed == 1u);
        assert(fe5e_actions_total_mov(dasher, 5) == 10);
        assert(fe5e_actions_remaining_mov(dasher, 5) == 8);
        assert(!fe5e_actions_apply_dash(dasher, 0, 5)); /* Cannot Dash twice */

        /* BG3 Player Disengage (Action): ACT=0, disengaged=1, BNS=1, full Mov still available */
        Fe5eUnitActionState *dis = fe5e_actions_begin_turn(&at, 0x3006u, 5);
        assert(fe5e_actions_apply_disengage(dis, 0, 5));
        assert(dis->actions_left == 0u && dis->bonus_actions_left == 1u && dis->disengaged == 1u);
        assert(fe5e_actions_remaining_mov(dis, 5) == 5);
        assert(!fe5e_actions_apply_disengage(dis, 0, 5)); /* Cannot Disengage twice */

        /* Smart BG3 Up-Front AI Dash Heuristic */
        /* Melee (Mov 5, rng 1): Dashes in sweet spot 7..12 tiles; does NOT Dash if <=6 (attacks), >=13 (backline wave), wounded, or unarmed */
        assert(fe5e_ai_should_dash(5,  6, 1, 13, 13, true)  == false); /* Within 1x attack range */
        assert(fe5e_ai_should_dash(5,  8, 1, 13, 13, true)  == true);  /* Mid-range melee engagement -> Dash! */
        assert(fe5e_ai_should_dash(5, 12, 1, 13, 13, true)  == true);  /* Upper bound of melee Dash */
        assert(fe5e_ai_should_dash(5, 15, 1, 13, 13, true)  == false); /* Far backliner -> jog naturally */
        assert(fe5e_ai_should_dash(5,  9, 1,  5, 13, true)  == false); /* Wounded (<=50% HP) -> no reckless Dash */
        assert(fe5e_ai_should_dash(5,  9, 1, 13, 13, false) == false); /* Unarmed -> no Dash */

        /* Ranged Archer/Mage (Mov 5, rng 2): does NOT Dash at 8..10 tiles (normal 5-Mov stages at safe shooting range!); Dashes at 11..14 */
        assert(fe5e_ai_should_dash(5,  9, 2, 12, 12, true)  == false); /* 9 tiles -> 5-Mov puts Archer at 4 tiles, no Dash! */
        assert(fe5e_ai_should_dash(5, 12, 2, 12, 12, true)  == true);  /* 12 tiles -> far behind, Dash to catch up! */
        assert(fe5e_ai_should_dash(5, 16, 2, 12, 12, true)  == false); /* Too far -> jog naturally */

        /* Enemy drinks Vulnerary (Bonus Action) -> keeps Action to Attack or Dash! */
        bool t_bns = false;
        Fe5eUnitActionState *potion_ai = fe5e_actions_begin_turn(&at, 0x4004u, 5);
        assert(fe5e_actions_ai_consume(potion_ai, FE5E_MIND_ITEM_USE, 2, 5, &t_bns) == true);
        assert(t_bns && potion_ai->bonus_actions_left == 0u && potion_ai->actions_left == 1u);
        /* Follow-up Attack finishes turn cleanly */
        assert(fe5e_actions_ai_consume(potion_ai, FE5E_MIND_ATTACK, 2, 5, &t_bns) == false);

        /* Master / Promoted Class 2nd Main Action (Player + Mid-Battle Promotion + Switch + Enemy AI) */
        {
            /* 1. Player Master Class (Frederick, Mov 7, 2 Actions): Attack -> Move -> Attack! */
            Fe5eUnitActionState *fred = fe5e_actions_begin_turn_ex(&at, 0x5001u, 7, 2u);
            assert(fred->actions_max == 2u && fred->actions_left == 2u && fred->bonus_actions_left == 1u);
            /* Action 1: walk 3, Attack -> keeps active (1 Action left, 4 Mov left) even with manual_end=false! */
            assert(fe5e_actions_consume(fred, FE5E_COST_ACTION, 3, 7, false, false) == false);
            assert(fred->actions_left == 1u && fe5e_actions_remaining_mov(fred, 7) == 4);
            /* Action 2: walk 4, Attack -> actions_left == 0, rem_mov == 0, no bonus -> ends turn cleanly */
            assert(fe5e_actions_consume(fred, FE5E_COST_ACTION, 4, 7, false, false) == true);
            assert(fred->actions_left == 0u);

            /* 2. Mid-battle Master Seal promotion upgrades 1 -> 2 Actions immediately! */
            Fe5eUnitActionState *chrom_promo = fe5e_actions_begin_turn_ex(&at, 0x5002u, 5, 1u);
            assert(fe5e_actions_consume(chrom_promo, FE5E_COST_BONUS, 0, 5, false, true) == false); /* Master Seal = Bonus */
            fe5e_actions_sync_max_actions(chrom_promo, 2u);
            assert(chrom_promo->actions_max == 2u && chrom_promo->actions_left == 2u);

            /* 3. Pair-Up Switch between Master Class (2) and Base Class (1) preserves exact actions_spent! */
            Fe5eUnitActionState *sw = fe5e_actions_begin_turn_ex(&at, 0x5003u, 7, 2u);
            assert(fe5e_actions_consume(sw, FE5E_COST_ACTION, 2, 7, false, true) == false); /* 1 spent, 1 left */
            fe5e_actions_transfer_switch_ex(&at, 0x5003u, 0x5004u, 5, 1u); /* Switch to Base Class (max 1) */
            Fe5eUnitActionState *sw_base = fe5e_actions_find(&at, 0x5004u);
            assert(sw_base != NULL && sw_base->actions_max == 1u && sw_base->actions_left == 0u); /* No free action cheese! */
            fe5e_actions_transfer_switch_ex(&at, 0x5004u, 0x5003u, 7, 2u); /* Switch back to Master Class (max 2) */
            Fe5eUnitActionState *sw_back = fe5e_actions_find(&at, 0x5003u);
            assert(sw_back != NULL && sw_back->actions_max == 2u && sw_back->actions_left == 1u); /* 2nd Action preserved! */

            /* 4. Enemy Master Class (Hero/Paladin, Mov 7, 2 Actions): Attack -> Move -> Attack (doubling/splitting)! */
            bool t_extra = false;
            Fe5eUnitActionState *boss = fe5e_actions_begin_turn_ex(&at, 0x5005u, 7, 2u);
            assert(fe5e_actions_ai_consume_ex(boss, FE5E_MIND_ATTACK, 0u, false, 0, 3.0f, 7, &t_bns, &t_extra) == true);
            assert(!t_bns && t_extra && boss->actions_left == 1u);
            assert(fabsf(fe5e_actions_remaining_mov_f(boss, 7) - 4.0f) < 0.05f);
            /* Action 2: moves 2.5u and attacks again -> turn ends cleanly */
            assert(fe5e_actions_ai_consume_ex(boss, FE5E_MIND_ATTACK, 0u, false, 0, 2.5f, 7, &t_bns, &t_extra) == false);
            assert(!t_extra && boss->actions_left == 0u);

            /* 5. Enemy Master Class Dash (Action 1) -> keeps Action 2 to Attack immediately! */
            Fe5eUnitActionState *pal_ai = fe5e_actions_begin_turn_ex(&at, 0x5006u, 7, 2u);
            assert(fe5e_actions_ai_consume_ex(pal_ai, FE5E_MIND_WAIT, 0u, true, 0, 10.0f, 7, &t_bns, &t_extra) == true);
            assert(t_extra && pal_ai->dashed == 1u && pal_ai->actions_left == 1u);
            assert(fabsf(fe5e_actions_remaining_mov_f(pal_ai, 7) - 4.0f) < 0.05f);
            /* Action 2 Attack -> ends cleanly */
            assert(fe5e_actions_ai_consume_ex(pal_ai, FE5E_MIND_ATTACK, 0u, false, 0, 1.0f, 7, &t_bns, &t_extra) == false);
            assert(pal_ai->actions_left == 0u);

            /* 6. Base-class AI Dash still finishes turn in 1 Action (no extra action!) */
            Fe5eUnitActionState *base_ai = fe5e_actions_begin_turn_ex(&at, 0x5007u, 5, 1u);
            assert(fe5e_actions_ai_consume_ex(base_ai, FE5E_MIND_WAIT, 0u, true, 0, 8.0f, 5, &t_bns, &t_extra) == false);
            assert(!t_extra && base_ai->actions_left == 0u);
        }

        /* Pair-Up onto non-active ally in BG3 Initiative:
         * Frederick (active, P1) Pairs Up onto Robin (not yet acted, P2) with Enemy (E1) in between.
         * Frederick is absorbed cleanly -> Enemy E1 MUST act next -> Robin still gets her own turn later in Round 1! */
        Fe5eInitQueue pq;
        fe5e_init_reset(&pq, 4u);
        Fe5eRng prng;
        fe5e_rng_seed(&prng, 0x12345678u);
        Fe5eInitUnitInput p_live[3] = {
            { .unit_ptr = 0x5001u, .partner_ptr = 0u, .faction = 0u, .dex_stat = 14u }, /* Frederick */
            { .unit_ptr = 0x5002u, .partner_ptr = 0u, .faction = 1u, .dex_stat = 10u }, /* Enemy */
            { .unit_ptr = 0x5003u, .partner_ptr = 0u, .faction = 0u, .dex_stat =  6u }, /* Robin */
        };
        fe5e_init_sync_units(&pq, &prng, p_live, 3u);
        /* Pin deterministic die rolls so sorted order is Fred (14 DEX) > Enemy (10 DEX) > Robin (6 DEX) */
        for (uint32_t i = 0u; i < pq.count; ++i) {
            if (pq.entries[i].unit_ptr == 0x5001u) pq.entries[i].die_roll = 4u;
            if (pq.entries[i].unit_ptr == 0x5002u) pq.entries[i].die_roll = 3u;
            if (pq.entries[i].unit_ptr == 0x5003u) pq.entries[i].die_roll = 1u;
        }
        fe5e_init_sync_units(&pq, &prng, p_live, 3u);
        bool p_nr = false;
        /* Turn 1: Frederick (PLAYER) */
        assert(fe5e_init_select_next_group(&pq, true, &p_nr) == 1u);
        assert(pq.active_faction == 0u && fe5e_init_active_lead_unit(&pq) == 0x5001u);

        /* Frederick Pairs Up onto Robin -> Frederick is now Pair-Up back (omitted from live), Robin has partner=0x5001 */
        fe5e_init_finish_active_group(&pq);
        Fe5eInitUnitInput p_after[2] = {
            { .unit_ptr = 0x5002u, .partner_ptr = 0u,      .faction = 1u, .dex_stat = 10u }, /* Enemy */
            { .unit_ptr = 0x5003u, .partner_ptr = 0x5001u, .faction = 0u, .dex_stat =  6u }, /* Robin (Lead) + Fred (Back) */
        };
        fe5e_init_sync_units(&pq, &prng, p_after, 2u);
        assert(pq.count == 2u);
        /* Turn 2 MUST be Enemy (0x5002)! */
        assert(fe5e_init_select_next_group(&pq, true, &p_nr) == 1u);
        assert(!p_nr && pq.active_faction == 1u && fe5e_init_active_lead_unit(&pq) == 0x5002u);

        /* Turn 3 MUST be Robin (0x5003) still in Round 1! */
        fe5e_init_finish_active_group(&pq);
        assert(fe5e_init_select_next_group(&pq, true, &p_nr) == 1u);
        assert(!p_nr && pq.active_faction == 0u && fe5e_init_active_lead_unit(&pq) == 0x5003u);

        /* Trade + B-button menu exit (FE5E_COST_FREE) + 1x/turn Free Trade/Convoy/Transfer cap:
         * Unit walks 2/5 tiles -> Trades -> presses B to exit menu -> stays ACTIVE with ACT=1, BNS=1, MOV=3/5,
         * and Trade is marked spent for the rest of the turn (even across Switch)! */
        Fe5eUnitActionState *trader = fe5e_actions_begin_turn(&at, 0x5010u, 5);
        assert(!fe5e_actions_has_used_free(trader, FE5E_FREE_TRADED));
        fe5e_actions_mark_free_used(trader, FE5E_FREE_TRADED);
        assert(fe5e_actions_has_used_free(trader, FE5E_FREE_TRADED));
        assert(!fe5e_actions_has_used_free(trader, FE5E_FREE_CONVOY));
        assert(fe5e_actions_consume(trader, FE5E_COST_FREE, 2, 5, false, true) == false);
        assert(trader->actions_left == 1u && trader->bonus_actions_left == 1u);
        assert(fe5e_actions_remaining_mov(trader, 5) == 3);
        /* Switch transfers used_free_mask (and reserves pending BNS) so partner cannot Trade twice! */
        fe5e_actions_transfer_switch(&at, 0x5010u, 0x5011u, 6);
        Fe5eUnitActionState *sw_trader = fe5e_actions_find(&at, 0x5011u);
        assert(sw_trader != NULL && fe5e_actions_has_used_free(sw_trader, FE5E_FREE_TRADED));
        assert(sw_trader->switch_bns_pending == 1u && fe5e_actions_effective_bonus_left(sw_trader) == 0u);
        /* Moves remaining tiles + Attacks -> commits Switch BNS -> ACT=0, BNS=0, MOV=0 -> turn ends cleanly! */
        assert(fe5e_actions_consume(sw_trader, FE5E_COST_ACTION, 4, 6, false, true) == true);
        assert(sw_trader->actions_left == 0u && sw_trader->bonus_actions_left == 0u && fe5e_actions_remaining_mov(sw_trader, 6) == 0);
        /* Next turn cleanly resets used_free_mask! */
        sw_trader = fe5e_actions_begin_turn(&at, 0x5011u, 6);
        assert(!fe5e_actions_has_used_free(sw_trader, FE5E_FREE_TRADED));

        /* 5e / BG3 Mid-Round Reinforcement & Roll-on-Aggro Slot Rule:
         * Active Player Chrom (DEX 10, mod 0, die=3 -> score=3) is taking his turn.
         * 1. High-DEX Enemy (DEX 18, mod +4, die>=1 -> score>=5 > 3) joins mid-round -> missed slot -> acted=1 (next round!).
         * 2. Low-DEX Enemy  (DEX 2,  mod -4, die<=4 -> score<=0 < 3) joins mid-round -> upcoming slot -> acted=0 (this round!).
         * 3. High-DEX Player reinforcement (DEX 18, mod +4, score>=5 > 3) joins mid-round -> Player Fairness -> acted=0 (can act on arrival!). */
        Fe5eInitQueue rq;
        fe5e_init_reset(&rq, 4u);
        Fe5eRng rrng;
        fe5e_rng_seed(&rrng, 0xCAFEBABEu);
        Fe5eInitUnitInput r_start[2] = {
            { .unit_ptr = 0x6001u, .partner_ptr = 0u, .faction = 0u, .dex_stat = 10u }, /* Chrom */
            { .unit_ptr = 0x6002u, .partner_ptr = 0u, .faction = 1u, .dex_stat =  4u }, /* Slow initial enemy */
        };
        fe5e_init_sync_units(&rq, &rrng, r_start, 2u);
        for (uint32_t i = 0u; i < rq.count; ++i) {
            if (rq.entries[i].unit_ptr == 0x6001u) rq.entries[i].die_roll = 3u; /* score = 3 */
            if (rq.entries[i].unit_ptr == 0x6002u) rq.entries[i].die_roll = 1u; /* score = -2 */
        }
        fe5e_init_sync_units(&rq, &rrng, r_start, 2u);
        bool r_nr = false;
        assert(fe5e_init_select_next_group(&rq, true, &r_nr) == 1u);
        assert(fe5e_init_active_lead_unit(&rq) == 0x6001u);

        Fe5eInitUnitInput r_join[5] = {
            r_start[0],
            r_start[1],
            { .unit_ptr = 0x6003u, .partner_ptr = 0u, .faction = 1u, .dex_stat = 18u }, /* Fast Enemy reinforcement/aggro (mod +4 => score 5..8 > 3) */
            { .unit_ptr = 0x6004u, .partner_ptr = 0u, .faction = 1u, .dex_stat =  2u }, /* Slow Enemy reinforcement/aggro (mod -4 => score -3..0 < 3) */
            { .unit_ptr = 0x6005u, .partner_ptr = 0u, .faction = 0u, .dex_stat = 18u }, /* Fast Player reinforcement (mod +4 => score 5..8 > 3) */
        };
        Fe5eInitEntry joined[8];
        uint32_t jn = fe5e_init_sync_units_ex(&rq, &rrng, r_join, 5u, joined, 8u);
        assert(jn == 3u);
        const Fe5eInitEntry *e_fast_enemy  = fe5e_init_find(&rq, 0x6003u);
        const Fe5eInitEntry *e_slow_enemy  = fe5e_init_find(&rq, 0x6004u);
        const Fe5eInitEntry *e_fast_player = fe5e_init_find(&rq, 0x6005u);
        assert(e_fast_enemy  != NULL && e_fast_enemy->acted  == 1u); /* Missed slot -> Next Round! */
        assert(e_slow_enemy  != NULL && e_slow_enemy->acted  == 0u); /* Upcoming slot -> This Round! */
        assert(e_fast_player != NULL && e_fast_player->acted == 0u); /* Player Fairness -> Acts on arrival! */

        /* 5e Weapon Proficiency Pacing:
         * - E -> D (cur < 15): +2 (+4 w/ Discipline) to avoid E-rank hell
         * - D -> C -> B -> A (cur >= 15): +1 (+2 w/ Discipline)
         * - Staves (type 5): always +2 (+4 w/ Discipline) at all ranks */
        assert(fe5e_scale_weapon_exp(0,  1, 15, 2) == 2); /* Sword E-rank -> +2 */
        assert(fe5e_scale_weapon_exp(0, 14, 15, 2) == 2); /* Sword 1 away from D -> +2 */
        assert(fe5e_scale_weapon_exp(0, 15, 15, 2) == 1); /* Sword D-rank -> +1 */
        assert(fe5e_scale_weapon_exp(4, 35, 15, 2) == 1); /* Tome C-rank -> +1 */
        assert(fe5e_scale_weapon_exp(1, 60, 15, 4) == 2); /* Lance B-rank + Discipline -> +2 */
        assert(fe5e_scale_weapon_exp(2,  5, 15, 4) == 4); /* Axe E-rank + Discipline -> +4 */
        assert(fe5e_scale_weapon_exp(5,  1, 15, 2) == 2); /* Staff E-rank -> +2 */
        assert(fe5e_scale_weapon_exp(5, 15, 15, 2) == 2); /* Staff D-rank -> +2 */
        assert(fe5e_scale_weapon_exp(5, 60, 15, 2) == 2); /* Staff B-rank -> +2 */
        assert(fe5e_scale_weapon_exp(5, 60, 15, 4) == 4); /* Staff B-rank + Discipline -> +4 */

        /* Pair-Up 50% Shared EXP (with level-difference scaling for overleveled partners): */
        assert(fe5e_calc_pairup_shared_exp( 0, 5,  5) ==  0); /* No lead EXP -> 0 */
        assert(fe5e_calc_pairup_shared_exp(30, 5,  5) == 15); /* Same level -> full 50% */
        assert(fe5e_calc_pairup_shared_exp(30, 5,  2) == 15); /* Lower partner -> full 50% */
        assert(fe5e_calc_pairup_shared_exp(10, 5,  3) ==  5); /* Chip hit -> 50% */
        assert(fe5e_calc_pairup_shared_exp( 1, 5,  3) ==  1); /* Min 1 if lead earned > 0 */
        assert(fe5e_calc_pairup_shared_exp(30, 5,  7) == 12); /* Partner +2 levels higher -> 80% of 50% */
        assert(fe5e_calc_pairup_shared_exp(30, 5,  9) ==  9); /* Partner +4 levels higher -> 60% of 50% */
        assert(fe5e_calc_pairup_shared_exp(30, 5, 11) ==  6); /* Partner +6 levels higher -> 40% of 50% */
        assert(fe5e_calc_pairup_shared_exp(30, 5, 15) ==  3); /* Partner +10 levels higher -> 20% of 50% */
        assert(fe5e_calc_pairup_shared_exp(30, 5, 21) ==  1); /* Frederick Lv21 behind Chrom Lv5 -> +1 only! */

        /* Camp Catch-Up Soft Floor (Active Squad Median - 2, max 100 EXP/chapter): */
        int ch2_lvs[9] = { 1, 2, 3, 3, 3, 4, 5, 6, 21 }; /* Frederick (21) filtered out of unpromoted squad */
        assert(fe5e_calc_squad_median_level(ch2_lvs, 9) == 3);
        int duo_fred[2] = { 5, 21 };                     /* 2-unit Chrom + Frederick -> Frederick excluded -> median 5, NOT 13! */
        assert(fe5e_calc_squad_median_level(duo_fred, 2) == 5);
        int trio_fred[3] = { 5, 6, 21 };                 /* 3-unit Chrom + Robin + Frederick -> Frederick excluded -> median 5! */
        assert(fe5e_calc_squad_median_level(trio_fred, 3) == 5);
        int late_lvs[5] = { 18, 22, 24, 25, 26 };        /* Late-game promoted squad -> promoted units counted normally */
        assert(fe5e_calc_squad_median_level(late_lvs, 5) == 24);
        int ch5_lvs[8] = { 5, 6, 7, 8, 8, 9, 10, 22 };   /* Frederick (22) excluded -> median of 7 = 8 -> floor = 6 */
        assert(fe5e_calc_squad_median_level(ch5_lvs, 8) == 8);
        assert(fe5e_calc_camp_catchup_exp(8,  0,  8, 20, 8) ==   0); /* At median -> 0 */
        assert(fe5e_calc_camp_catchup_exp(6,  0,  6, 20, 8) ==   0); /* At floor (median-2) -> 0 */
        assert(fe5e_calc_camp_catchup_exp(5, 60,  5, 20, 8) ==  40); /* 40 EXP from floor -> exact +40 (no overshoot!) */
        assert(fe5e_calc_camp_catchup_exp(5,  0,  5, 20, 8) == 100); /* 1 full level behind floor -> +100 */
        assert(fe5e_calc_camp_catchup_exp(2,  0,  2, 20, 8) == 100); /* 4 levels behind -> capped at +100 (1 lv/chapter) */
        assert(fe5e_calc_camp_catchup_exp(20, 0, 20, 20, 25) ==  0); /* Max-level base class -> never auto-promotes */

        /* Manual Camp Train Floor (active top-half median - 2, Jagen-filtered & monotonic): */
        assert(fe5e_calc_camp_train_floor(ch2_lvs, 9) == 2); /* Ch2: top 4 of 8 = [3,4,5,6], med=4 -> floor=2 (Miriel Lv1 -> Lv2!) */
        int ch5_roster[15] = { 1, 2, 3, 3, 4, 4,  6, 6, 7, 7, 8, 8, 9, 10,  21 }; /* 6 benched + 8 mains + Frederick */
        assert(fe5e_calc_camp_train_floor(ch5_roster, 15) == 6); /* Top 7 mains = [6,7,7,8,8,9,10], med=8 -> floor=6! */
        /* Monotonicity check: after training all 6 benched units up to floor=6, floor stays 6 (never spirals!) */
        int ch5_after[15]  = { 6, 6, 6, 6, 6, 6,  6, 6, 7, 7, 8, 8, 9, 10,  21 };
        assert(fe5e_calc_camp_train_floor(ch5_after, 15) == 6);
        assert(fe5e_calc_camp_train_floor(duo_fred, 2) == 0); /* Only 1 non-Jagen unit -> 0 */
        assert(fe5e_calc_camp_train_floor(trio_fred, 3) == 3); /* Chrom 5 + Robin 6 (Fred excluded) -> med 5 -> floor 3 */
        assert(fe5e_calc_camp_train_floor(late_lvs, 5) == 22); /* Late promoted [18,22,24,25,26] -> top 4 [22,24,25,26], med 24 -> floor 22 */
    }

    /* 360-degree Free Tactical Camera, Camera-Relative Input & Persistent Unit Facing tests */
    {
        Fe5eFreeCamState cam;
        fe5e_cam_reset(&cam);
        fe5e_cam_init_from_native(&cam, -50.0f, 16.0f);
        assert(cam.initialized && fabsf(cam.yaw_deg) < 1e-4f);

        /* Deadzone ignores tiny stick drift */
        fe5e_cam_step(&cam, 0.08f, -0.09f, 0.05f, 1.0f / 60.0f);
        assert(fabsf(cam.target_yaw) < 1e-4f && fabsf(cam.target_pitch - (-50.0f)) < 1e-4f);

        /* Full right stick orbits smoothly past 360° and clamps pitch/zoom safely */
        for (int f = 0; f < 240; ++f) {
            fe5e_cam_step(&cam, 1.0f, 1.0f, 1.0f, 1.0f / 60.0f);
        }
        assert(cam.yaw_deg >= 0.0f && cam.yaw_deg < 360.0f);
        assert(cam.pitch_deg >= FE5E_CAM_PITCH_MIN - 0.01f && cam.pitch_deg <= FE5E_CAM_PITCH_MAX + 0.01f);
        assert(cam.zoom_dist >= FE5E_CAM_ZOOM_MIN - 0.01f && cam.zoom_dist <= FE5E_CAM_ZOOM_MAX + 0.01f);

        /* Reset smoothly returns to default North / pitch / zoom */
        fe5e_cam_request_reset_view(&cam);
        for (int f = 0; f < 180; ++f) {
            fe5e_cam_step(&cam, 0.0f, 0.0f, 0.0f, 1.0f / 60.0f);
        }
        assert(fabsf(fe5e_cam_shortest_angle_delta(cam.yaw_deg, 0.0f)) < 0.05f);
        assert(fabsf(cam.pitch_deg - (-50.0f)) < 0.05f);
        assert(fabsf(cam.zoom_dist - 16.0f) < 0.05f);

        /* Camera-relative Left Stick rotation (0°, 90°, 180°, 270°) */
        float rlx = 0.0f, rly = 0.0f;
        fe5e_cam_rotate_stick(0.0f, 1.0f, 0.0f, &rlx, &rly); /* Up at yaw 0 -> North (0, +1) */
        assert(fabsf(rlx - 0.0f) < 1e-4f && fabsf(rly - 1.0f) < 1e-4f);
        fe5e_cam_rotate_stick(0.0f, 1.0f, 90.0f, &rlx, &rly); /* Up at yaw 90 -> West (-1, 0) */
        assert(fabsf(rlx - (-1.0f)) < 1e-4f && fabsf(rly - 0.0f) < 1e-4f);
        fe5e_cam_rotate_stick(1.0f, 0.0f, 90.0f, &rlx, &rly); /* Right at yaw 90 -> North (0, +1) */
        assert(fabsf(rlx - 0.0f) < 1e-4f && fabsf(rly - 1.0f) < 1e-4f);
        fe5e_cam_rotate_stick(0.0f, 1.0f, 180.0f, &rlx, &rly); /* Up at yaw 180 -> South (0, -1) */
        assert(fabsf(rlx - 0.0f) < 1e-4f && fabsf(rly - (-1.0f)) < 1e-4f);

        /* Camera-relative D-Pad 90-degree quadrant rotation */
        assert(fe5e_cam_rotate_dpad_mask(0x40u, 0.0f)   == 0x40u); /* Up @ 0 -> Up */
        assert(fe5e_cam_rotate_dpad_mask(0x40u, 90.0f)  == 0x20u); /* Up @ 90 -> Left (West) */
        assert(fe5e_cam_rotate_dpad_mask(0x40u, 180.0f) == 0x80u); /* Up @ 180 -> Down (South) */
        assert(fe5e_cam_rotate_dpad_mask(0x40u, 270.0f) == 0x10u); /* Up @ 270 -> Right (East) */
        assert(fe5e_cam_rotate_dpad_mask(0x10u, 90.0f)  == 0x40u); /* Right @ 90 -> Up (North) */

        /* Persistent unit facing + camera-relative cardinal & 8-way sprite direction mapping */
        Fe5eFacingTable ft;
        fe5e_facing_reset(&ft);
        assert(fabsf(fe5e_facing_get(&ft, 0x1001u, 0.0f) - 0.0f) < 1e-4f);
        /* Unit walks North (-Z) -> world_deg = 180° */
        float north_deg = fe5e_cam_vel_to_world_deg(0.0f, -1.0f);
        assert(fabsf(north_deg - 180.0f) < 1e-3f);
        fe5e_facing_set(&ft, 0x1001u, north_deg);
        assert(fabsf(fe5e_facing_get(&ft, 0x1001u, 0.0f) - 180.0f) < 1e-3f);
        /* Facing North (180°) viewed from South (yaw 0°) -> Back sprite (5)! */
        assert(fe5e_cam_rel_deg_to_cardinal_idle_anim(north_deg - 0.0f)   == FE5E_ANIM_NORTH);
        /* Viewed from North (yaw 180°) -> Front idle sprite (0)! */
        assert(fe5e_cam_rel_deg_to_cardinal_idle_anim(north_deg - 180.0f) == FE5E_ANIM_IDLE_SOUTH);
        /* Viewed from East (yaw 90°) -> Screen Right sprite (3)! */
        assert(fe5e_cam_rel_deg_to_cardinal_idle_anim(north_deg - 90.0f)  == FE5E_ANIM_EAST);
        /* Viewed from West (yaw 270°) -> Screen Left sprite (2)! */
        assert(fe5e_cam_rel_deg_to_cardinal_idle_anim(north_deg - 270.0f) == FE5E_ANIM_WEST);
        /* Walking North (anim 5 = 180°) viewed from East (yaw 90°) -> walks Screen Right (anim 3)! */
        assert(fe5e_cam_rel_deg_to_8way_walk_anim(fe5e_cam_anim_to_world_deg(FE5E_ANIM_NORTH) - 90.0f) == FE5E_ANIM_EAST);

        /* 360-degree yaw + pitch billboard sprite anchor consistency tests */
        {
            static const float pitches[5] = { -18.0f, -32.0f, -50.0f, -65.0f, -80.0f };
            for (int pi = 0; pi < 5; ++pi) {
                float theta = fabsf(pitches[pi]) * (3.14159265358979323846f / 180.0f);
                float ct = cosf(theta), st = sinf(theta), tt = tanf(theta);
                for (int yi = 0; yi < 8; ++yi) {
                    float yaw = (float)yi * 45.0f * (3.14159265358979323846f / 180.0f);
                    float sy = sinf(yaw), cy = cosf(yaw);
                    /* Camera forward (eye -> target): horizontal (-sin(yaw), -cos(yaw)) * cos(theta), y = -sin(theta) */
                    float fx = -sy * ct;
                    float fy = -st;
                    float fz = -cy * ct;
                    /* Camera right vector on XZ plane: (cos(yaw), 0, -sin(yaw)); horizontal back: (sin(yaw), 0, cos(yaw)) */
                    float rx = cy, rz = -sy;
                    float bhx = sy, bhz = cy;

                    float ox = 0.0f, oy = 0.0f, oz = 0.0f;
                    fe5e_cam_compute_sprite_offset(fx, fy, fz, &ox, &oy, &oz);

                    /* Effective world offset added by MapActor::Draw = (0, 0, +0.375) + (ox, oy, oz) */
                    float tx = ox;
                    float ty = oy;
                    float tz = oz + FE5E_VANILLA_SPRITE_Z_OFF;

                    /* Invariant 1: ZERO sideways displacement across all 360-deg yaw & all pitches */
                    float side = tx * rx + tz * rz;
                    assert(fabsf(side) < 1e-4f);

                    /* Invariant 2: Exact constant ground-contact foot offset along Bh across all yaws & pitches */
                    float back = tx * bhx + tz * bhz;
                    float floor_contact = back - (ty / tt);
                    assert(fabsf(floor_contact - FE5E_SPRITE_GROUND_FORWARD_OFF) < 1e-4f);

                    /* Invariant 3: Always cleanly above the ground plane & reticle quad (never clips underground) */
                    assert(ty > 0.05f);
                }
            }
            /* Degenerate pure top-down (pitch = -90 deg) must stay finite and above ground */
            float ox = 0.0f, oy = 0.0f, oz = 0.0f;
            fe5e_cam_compute_sprite_offset(0.0f, -1.0f, 0.0f, &ox, &oy, &oz);
            assert(fabsf(ox) < 1e-5f);
            assert(fabsf(oy - FE5E_SPRITE_RAY_BIAS) < 1e-5f);
            assert(fabsf((oz + FE5E_VANILLA_SPRITE_Z_OFF) - 0.0f) < 1e-5f);
        }
    }

    /* BG3 World-Space Reactions & Opportunity Attack tests (grid-independent) */
    {
        Fe5eReactionTable rt;
        fe5e_reactions_reset_all(&rt);

        /* 1 Reaction per round: default available, spend consumes, refresh restores */
        assert(fe5e_reactions_has(&rt, 0x8001u));
        assert(fe5e_reactions_spend(&rt, 0x8001u));
        assert(!fe5e_reactions_has(&rt, 0x8001u));
        assert(!fe5e_reactions_spend(&rt, 0x8001u));
        fe5e_reactions_refresh_unit(&rt, 0x8001u);
        assert(fe5e_reactions_has(&rt, 0x8001u));
        assert(fe5e_reactions_spend(&rt, 0x8001u));
        fe5e_reactions_refresh_all(&rt);
        assert(fe5e_reactions_has(&rt, 0x8001u));

        /* Weapon melee reach: unified 1.50f (matches FE5E_MELEE_INTERACT_REACH) for melee; Bow/Tome/Staff = 0.0f */
        assert(fabsf(FE5E_REACH_MELEE_STD - FE5E_MELEE_INTERACT_REACH) < 1e-5f);
        assert(fabsf(fe5e_reactions_weapon_reach(0u, 1, 1) - FE5E_REACH_MELEE_STD) < 1e-4f);
        assert(fabsf(fe5e_reactions_weapon_reach(1u, 1, 2) - FE5E_REACH_MELEE_STD) < 1e-4f); /* Javelin still threatens 1-range melee */
        assert(fabsf(fe5e_reactions_weapon_reach(2u, 1, 1) - FE5E_REACH_MELEE_STD) < 1e-4f);
        assert(fabsf(fe5e_reactions_weapon_reach(6u, 1, 1) - FE5E_REACH_MELEE_STD) < 1e-4f);
        assert(fabsf(fe5e_reactions_weapon_reach(7u, 1, 1) - FE5E_REACH_MELEE_STD) < 1e-4f); /* Dragonstone */
        assert(fabsf(fe5e_reactions_weapon_reach(3u, 1, 3)) < 1e-4f); /* 1-3 Bow -> no OA */
        assert(fabsf(fe5e_reactions_weapon_reach(3u, 2, 2)) < 1e-4f); /* Bow -> no OA */
        assert(fabsf(fe5e_reactions_weapon_reach(4u, 1, 2)) < 1e-4f); /* Tome -> no OA */
        assert(fabsf(fe5e_reactions_weapon_reach(5u, 1, 1)) < 1e-4f); /* Staff -> no OA */
        assert(fabsf(fe5e_reactions_weapon_reach(0u, 2, 2)) < 1e-4f); /* Ranged-only sword -> no OA */

        /* Faction hostility: Player(0) & Ally(2) vs Enemy(1) */
        assert(fe5e_reactions_are_hostile(0u, 1u));
        assert(fe5e_reactions_are_hostile(1u, 0u));
        assert(fe5e_reactions_are_hostile(2u, 1u));
        assert(!fe5e_reactions_are_hostile(0u, 2u));
        assert(!fe5e_reactions_are_hostile(1u, 1u));

        /* MapMind directional path decoder -> continuous world-center polyline */
        uint8_t dirs[4] = { 0x02u, 0x02u, 0x08u, 0x80u }; /* +X, +X, -Z, END */
        Fe5eVec2 dpts[8];
        int dn = fe5e_reactions_decode_mind_path(5, 5, dirs, 4, dpts, 8);
        assert(dn == 4);
        assert(fabsf(dpts[0].x - 5.5f) < 1e-4f && fabsf(dpts[0].z - 5.5f) < 1e-4f);
        assert(fabsf(dpts[2].x - 7.5f) < 1e-4f && fabsf(dpts[2].z - 5.5f) < 1e-4f);
        assert(fabsf(dpts[3].x - 7.5f) < 1e-4f && fabsf(dpts[3].z - 4.5f) < 1e-4f);

        /* Continuous world-space polyline-circle OA detection */
        Fe5eReactorCandidate cands[5] = {
            /* Enemy A at (5.5, 4.5) - adjacent North of start (5.5, 5.5) */
            { .unit_ptr = 0xE001u, .faction = 1u, .wx = 5.5f, .wz = 4.5f, .reach_radius = FE5E_REACH_MELEE_STD, .has_reaction = true,  .is_combat_active = true  },
            /* Enemy B at (8.5, 4.5) - further East along path (passed through & exited later!) */
            { .unit_ptr = 0xE002u, .faction = 1u, .wx = 8.5f, .wz = 4.5f, .reach_radius = FE5E_REACH_MELEE_STD, .has_reaction = true,  .is_combat_active = true  },
            /* Enemy C: spent reaction -> must NOT trigger */
            { .unit_ptr = 0xE003u, .faction = 1u, .wx = 5.5f, .wz = 6.5f, .reach_radius = FE5E_REACH_MELEE_STD, .has_reaction = false, .is_combat_active = true  },
            /* Enemy D: dormant / not in Initiative -> must NOT trigger */
            { .unit_ptr = 0xE004u, .faction = 1u, .wx = 5.5f, .wz = 6.5f, .reach_radius = FE5E_REACH_MELEE_STD, .has_reaction = true,  .is_combat_active = false },
            /* Enemy E: ranged archer (reach 0) -> must NOT trigger */
            { .unit_ptr = 0xE005u, .faction = 1u, .wx = 5.5f, .wz = 6.5f, .reach_radius = 0.0f,                 .has_reaction = true,  .is_combat_active = true  },
        };

        /* Case 1: Circling around Enemy A while staying inside 1.45 reach -> 0 OAs! */
        Fe5eVec2 circle_path[3] = { {5.5f, 5.5f}, {6.5f, 5.5f}, {6.5f, 4.5f} };
        Fe5eOaTrigger trigs[8];
        int nt = fe5e_reactions_find_oa_triggers(circle_path, 3, 0u, false, cands, 5, trigs, 8);
        assert(nt == 0);

        /* Case 2: Running East past Enemy A and through Enemy B's reach -> both trigger in exact chronological order! */
        Fe5eVec2 flee_path[2] = { {5.5f, 5.5f}, {11.5f, 5.5f} };
        nt = fe5e_reactions_find_oa_triggers(flee_path, 2, 0u, false, cands, 5, trigs, 8);
        assert(nt == 2);
        assert(trigs[0].reactor_ptr == 0xE001u);
        assert(trigs[1].reactor_ptr == 0xE002u);
        assert(trigs[0].path_t < trigs[1].path_t);
        assert(trigs[0].exit_x > 5.5f && trigs[0].exit_x < 7.0f);
        assert(trigs[1].exit_x > 8.5f && trigs[1].exit_x < 10.0f);

        /* Case 3: Disengage suppresses ALL Opportunity Attacks! */
        nt = fe5e_reactions_find_oa_triggers(flee_path, 2, 0u, true, cands, 5, trigs, 8);
        assert(nt == 0);

        /* Pure BG3 Threatened (Ranged Disadvantage in melee reach, continuous world-space) */
        assert(fe5e_reactions_is_unit_threatened(5.5f, 5.5f, 0u, cands, 5));   /* Next to Enemy A (5.5, 4.5) -> Threatened */
        assert(fe5e_reactions_is_unit_threatened(5.5f, 5.98f, 0u, cands, 5));  /* 1.48u <= 1.50u unified reach -> Threatened! */
        assert(!fe5e_reactions_is_unit_threatened(5.5f, 9.5f, 0u, cands, 5));  /* Far from all active melee enemies -> Safe */
        /* Note: Enemy C spent its Reaction, yet STILL threatens ranged attacks per BG3/5e PHB! */
        assert(fe5e_reactions_is_unit_threatened(5.5f, 7.5f, 0u, cands, 5));
        /* Ranged attack detection: Bow (3) & Tome (4) always ranged; Sword (0) at 1u melee, Lance (1) at 2u ranged */
        assert(fe5e_reactions_is_ranged_attack(3u, 5.5f, 5.5f, 7.5f, 5.5f));
        assert(fe5e_reactions_is_ranged_attack(4u, 5.5f, 5.5f, 5.5f, 4.5f));
        assert(!fe5e_reactions_is_ranged_attack(0u, 5.5f, 5.5f, 5.5f, 4.5f));
        assert(fe5e_reactions_is_ranged_attack(1u, 5.5f, 5.5f, 5.5f, 3.5f)); /* Thrown Javelin at 2.0u -> ranged! */

        /* BG3 High Ground (+2) / Low Ground (-2) ranged attack roll modifiers */
        assert(fe5e_compute_elevation_mod(2.0f, 0.0f, true)  ==  2); /* Fortress wall -> ground (+2) */
        assert(fe5e_compute_elevation_mod(0.0f, 2.0f, true)  == -2); /* Ground -> fortress wall (-2) */
        assert(fe5e_compute_elevation_mod(0.90f, 0.0f, true) ==  2); /* Hill / stairs above threshold (+2) */
        assert(fe5e_compute_elevation_mod(0.25f, 0.0f, true) ==  0); /* Organic flat ground noise -> 0 */
        assert(fe5e_compute_elevation_mod(0.0f, 0.0f, true)  ==  0); /* Flat plains (including fliers) -> 0 */
        assert(fe5e_compute_elevation_mod(2.0f, 0.0f, false) ==  0); /* Melee ignores High/Low Ground -> 0 */

        {
            Fe5eUnitSnapshot hi_bow = {
                .level = 5, .fe_spd = 10, .weapon_id = 74, .weapon_type = 3u,
                .weapon_might = 6, .weapon_wexp = 1, .elevation_atk_mod = 2
            };
            Fe5eUnitSnapshot lo_bow = hi_bow;
            lo_bow.elevation_atk_mod = -2;
            Fe5eUnitSnapshot tgt = { .level = 5, .class_id = 6, .fe_def = 10, .fe_spd = 8 };
            Fe5eMatchupModifiers m_hi = fe5e_compute_matchup_modifiers(&hi_bow, &tgt, true, FE5E_WT_ADV_DIS, 0);
            Fe5eMatchupModifiers m_lo = fe5e_compute_matchup_modifiers(&lo_bow, &tgt, true, FE5E_WT_ADV_DIS, 0);
            assert(m_hi.elev_atk_mod ==  2);
            assert(m_lo.elev_atk_mod == -2);
            int32_t base_ab = fe5e_compute_effective_attack_bonus(&hi_bow, &tgt);
            Fe5eRng erng;
            fe5e_rng_seed(&erng, 42u);
            Fe5eAttackResult r_hi = fe5e_resolve_attack_with_mods(&erng, &hi_bow, &tgt, &m_hi, 20u, 10u);
            Fe5eAttackResult r_lo = fe5e_resolve_attack_with_mods(&erng, &lo_bow, &tgt, &m_lo, 20u, 10u);
            assert(r_hi.elev_atk_mod ==  2 && r_hi.attack_bonus == base_ab + 2);
            assert(r_lo.elev_atk_mod == -2 && r_lo.attack_bonus == base_ab - 2);
        }

        /* Matchup modifier integration: Threatened imposes Disadvantage & cancels cleanly with Advantage */
        Fe5eUnitSnapshot t_atk = { .weapon_type = 3u, .weapon_eff_mask = 0u, .is_threatened_ranged = true };
        Fe5eUnitSnapshot t_def = { .weapon_type = 0u, .unit_type_mask = 0u };
        Fe5eMatchupModifiers tm = fe5e_compute_matchup_modifiers(&t_atk, &t_def, true, FE5E_WT_ADV_DIS, 0);
        assert(tm.threatened_disadv && tm.mode == FE5E_ROLL_DISADVANTAGE && !tm.canceled);
        /* Effective Bow vs Flier while Threatened -> Advantage + Disadvantage cancel cleanly to Normal! */
        t_atk.weapon_eff_mask = FE5E_EFF_FLIER;
        t_def.unit_type_mask  = FE5E_EFF_FLIER;
        tm = fe5e_compute_matchup_modifiers(&t_atk, &t_def, true, FE5E_WT_ADV_DIS, 0);
        assert(tm.threatened_disadv && tm.canceled && tm.mode == FE5E_ROLL_NORMAL);
    }

    /* 26. Pillar 3: BG3/FE Continuous Free Movement (Steerable Ghost, Backtrack, Hard Leash, Collision, Meters) */
    {
        /* Meter scaling: 1.0 world unit = 1.5 m -> Mov 6 = 9.0 m, Mov 5 = 7.5 m */
        assert(fabsf(fe5e_units_to_meters(6.0f) - 9.0f) < 1e-4f);
        assert(fabsf(fe5e_units_to_meters(5.0f) - 7.5f) < 1e-4f);
        assert(fabsf(fe5e_meters_to_units(9.0f) - 6.0f) < 1e-4f);

        /* Continuous Euclidean targeting range mapping (diagonal melee <= 1.50u -> range 1!) */
        assert(fe5e_euclidean_to_fe_range(0.80f) == 1);
        assert(fe5e_euclidean_to_fe_range(1.15f) == 1); /* Sully diagonal to Feroxi -> melee range 1! */
        assert(fe5e_euclidean_to_fe_range(1.42f) == 1); /* Full 1-tile diagonal (sqrt(2)=1.414) -> melee range 1! */
        assert(fe5e_euclidean_to_fe_range(1.60f) == 2); /* Ranged 2 (Javelin/Tome) */
        assert(fe5e_euclidean_to_fe_range(2.30f) == 2);
        assert(fe5e_euclidean_to_fe_range(2.50f) == 3); /* BG3 Bow range 3 */
        assert(fe5e_euclidean_to_fe_range(3.30f) == 3);
        assert(fe5e_euclidean_to_fe_range(4.20f) == 4); /* BG3 Longbow range 4 */

        /* Authoritative continuous position table + pending B-cancel undo + external tile resync */
        Fe5eFreePosTable fpos;
        fe5e_fpos_reset(&fpos);
        float wx = 0.0f, wz = 0.0f;
        fe5e_fpos_sync_or_get(&fpos, 0xA001u, 5, 5, &wx, &wz);
        assert(fabsf(wx - 5.5f) < 1e-4f && fabsf(wz - 5.5f) < 1e-4f);

        fe5e_fpos_begin_pending_move(&fpos, 0xA001u, 5.5f, 5.5f, 5, 5, 7.25f, 4.80f, 7, 4);
        /* Pre-walk frame: Unit+0x90/0x91 still holds start tile (5,5) -> sync_or_get MUST return
         * start pos (5.5, 5.5) WITHOUT wiping the pending destination (7.25, 4.80) @ (7,4)! */
        fe5e_fpos_sync_or_get(&fpos, 0xA001u, 5, 5, &wx, &wz);
        assert(fabsf(wx - 5.5f) < 1e-4f && fabsf(wz - 5.5f) < 1e-4f);
        /* Once f_0026DC88 updates Unit+0x90/0x91 to (7,4), destination (7.25, 4.80) MUST still be intact! */
        fe5e_fpos_sync_or_get(&fpos, 0xA001u, 7, 4, &wx, &wz);
        assert(fabsf(wx - 7.25f) < 1e-4f && fabsf(wz - 4.80f) < 1e-4f);

        /* Revert pending move on Command Menu B-cancel */
        assert(fe5e_fpos_revert_pending(&fpos, 0xA001u, &wx, &wz));
        assert(fabsf(wx - 5.5f) < 1e-4f && fabsf(wz - 5.5f) < 1e-4f);

        /* Commit move, then verify external scripted tile change auto-resyncs */
        fe5e_fpos_begin_pending_move(&fpos, 0xA001u, 5.5f, 5.5f, 5, 5, 6.80f, 5.20f, 6, 5);
        fe5e_fpos_commit_pending(&fpos, 0xA001u);
        assert(!fe5e_fpos_revert_pending(&fpos, 0xA001u, &wx, &wz));
        fe5e_fpos_sync_or_get(&fpos, 0xA001u, 6, 5, &wx, &wz);
        assert(fabsf(wx - 6.80f) < 1e-4f && fabsf(wz - 5.20f) < 1e-4f);
        fe5e_fpos_sync_or_get(&fpos, 0xA001u, 10, 12, &wx, &wz); /* Warp/external move */
        assert(fabsf(wx - 10.5f) < 1e-4f && fabsf(wz - 12.5f) < 1e-4f);

        /* Steerable Ghost: Hard Leash at budget_units (3.0u = 4.5m) */
        Fe5eGhostState g;
        fe5e_ghost_begin(&g, 0xA001u, 5.5f, 5.5f, 3.0f, 0.0f);
        for (int f = 0; f < 60; ++f) {
            fe5e_ghost_step(&g, 1.0f, 0.0f, 1.0f / 60.0f, 0.0f, 0.0f, 20.0f, 20.0f, NULL, NULL, NULL, 0);
        }
        assert(g.at_leash_limit);
        assert(fabsf(g.ghost_x - 8.5f) < 0.05f);
        assert(fabsf(g.spent_units - 3.0f) < 0.05f);
        assert(fe5e_ghost_remaining_units(&g) < 0.05f);
        assert(fabsf(g.facing_deg - 90.0f) < 1.0f); /* Facing East (+X) */

        /* Awakening-style Trail Backtrack-Rewind: reversing West refunds spent movement cleanly! */
        for (int f = 0; f < 15; ++f) {
            fe5e_ghost_step(&g, -1.0f, 0.0f, 1.0f / 60.0f, 0.0f, 0.0f, 20.0f, 20.0f, NULL, NULL, NULL, 0);
        }
        assert(g.ghost_x < 7.6f);
        assert(g.spent_units < 2.2f);
        assert(fe5e_ghost_remaining_units(&g) > 0.8f);

        /* Hostile body-blocking vs Ally pass-through + overlap check */
        Fe5eMoveObstacle obs[2] = {
            { .unit_ptr = 0xE001u, .wx = 7.5f, .wz = 5.5f, .is_hostile = true  }, /* Enemy blocking East */
            { .unit_ptr = 0xA002u, .wx = 5.5f, .wz = 6.5f, .is_hostile = false }, /* Ally South (passable!) */
        };
        fe5e_ghost_begin(&g, 0xA001u, 5.5f, 5.5f, 5.0f, 0.0f);
        for (int f = 0; f < 45; ++f) {
            fe5e_ghost_step(&g, 1.0f, 0.0f, 1.0f / 60.0f, 0.0f, 0.0f, 20.0f, 20.0f, NULL, NULL, obs, 2);
        }
        /* Stopped cleanly outside hostile's 0.72u collision disc */
        assert(g.ghost_x <= 7.5f - FE5E_UNIT_MIN_SEP + 0.06f);

        /* Walk straight through ally to South -> passes through, then clears on the other side! */
        fe5e_ghost_begin(&g, 0xA001u, 5.5f, 5.5f, 5.0f, 0.0f);
        for (int f = 0; f < 10; ++f) {
            fe5e_ghost_step(&g, 0.0f, 1.0f, 1.0f / 60.0f, 0.0f, 0.0f, 20.0f, 20.0f, NULL, NULL, obs, 2);
        }
        assert(g.overlap_blocked); /* Right on top of ally -> cannot confirm here */
        for (int f = 0; f < 25; ++f) {
            fe5e_ghost_step(&g, 0.0f, 1.0f, 1.0f / 60.0f, 0.0f, 0.0f, 20.0f, 20.0f, NULL, NULL, obs, 2);
        }
        assert(g.ghost_z > 7.3f && !g.overlap_blocked); /* Passed cleanly past ally! */

        /* Smooth arc sampling along curved L-trail */
        float arc = fe5e_ghost_total_arc_len(&g);
        float sx = 0.0f, sz = 0.0f, tx = 0.0f, tz = 0.0f;
        assert(fe5e_ghost_sample_at_arc(&g, arc * 0.5f, &sx, &sz, &tx, &tz));
        assert(fabsf(sx - 5.5f) < 0.05f && sz > 6.0f && tz > 0.9f);

        /* Continuous Split Movement float tracking in Fe5eUnitActionState */
        Fe5eActionTable fm_at;
        fe5e_actions_reset_all(&fm_at);
        Fe5eUnitActionState *fs = fe5e_actions_begin_turn(&fm_at, 0xA001u, 6);
        assert(fabsf(fe5e_actions_remaining_mov_f(fs, 6) - 6.0f) < 1e-4f);
        fe5e_actions_spend_mov_f(fs, 2.5f, 6);
        assert(fabsf(fe5e_actions_remaining_mov_f(fs, 6) - 3.5f) < 1e-4f);
        /* Dash adds +6.0u -> 9.5u remaining! */
        assert(fe5e_actions_apply_dash(fs, 0, 6));
        assert(fabsf(fe5e_actions_remaining_mov_f(fs, 6) - 9.5f) < 1e-4f);
    }

    /* 27. Pillar 3 Slice 3.3: Pure Continuous Euclidean AI Navigation, Targeting & Positioning */
    {
        /* Inverse Euclidean range symmetry invariant */
        for (int r = 1; r <= 4; ++r) {
            float rmax = fe5e_fe_range_to_max_euclidean(r) - FE5E_AI_RANGE_EPS;
            assert(fe5e_euclidean_to_fe_range(rmax) == r);
        }

        /* Scenario A (exact Sully Hand Axe regression!):
         * Fighter at [13.50, 3.50] (Mov 5.0u, Hand Axe 1-2 -> max Euclidean 2.35u -> total reach 7.35u)
         * vs Sully at [13.93, 10.95] (7.46u away -> strictly OUTSIDE Euclidean reach!).
         * AI MUST NOT commit a 0-strike attack; it must smoothly pursue along a continuous diagonal! */
        Fe5eMoveObstacle obs_a[1] = {
            { .unit_ptr = 0x5011u, .wx = 13.93f, .wz = 10.95f, .is_hostile = true }
        };
        Fe5eAiUnitContext aictx;
        memset(&aictx, 0, sizeof(aictx));
        aictx.unit_ptr                  = 0xF001u;
        aictx.faction                   = 1u;
        aictx.start_wx                  = 13.50f;
        aictx.start_wz                  = 3.50f;
        aictx.mov_budget                = 5.0f;
        aictx.allow_dash                = false;
        aictx.allow_move_without_attack = true;
        aictx.hp                        = 16;
        aictx.max_hp                    = 16;
        aictx.min_x = 0.0f; aictx.min_z = 0.0f; aictx.max_x = 16.0f; aictx.max_z = 16.0f;
        aictx.num_weapons               = 1;
        aictx.weapons[0] = (Fe5eAiWeapon){
            .slot = 0, .weapon_type = 2u, .min_range = 1, .max_range = 2, .is_ranged = true, .power_hint = 7
        };
        aictx.num_targets               = 1;
        aictx.targets[0] = (Fe5eAiTarget){
            .unit_ptr = 0x5011u, .wx = 13.93f, .wz = 10.95f, .hp = 14, .max_hp = 14,
            .melee_threat_radius = FE5E_REACH_MELEE_STD, .has_reaction = true,
            .weapon_score = { 18.0f, -1.0f, -1.0f, -1.0f, -1.0f }
        };
        aictx.obstacles     = obs_a;
        aictx.num_obstacles = 1;

        Fe5eAiPlan plan;
        assert(fe5e_ai_plan_continuous_turn(&aictx, &plan));
        assert(plan.kind == FE5E_AI_PLAN_MOVE);
        assert(!plan.used_dash);
        assert(plan.dest_wx > 13.65f); /* True continuous diagonal toward 13.93, NOT locked to 13.50! */
        assert(plan.dest_wz > 8.35f && plan.dest_wz <= 8.55f);
        assert(plan.trail.spent_units <= 5.02f);

        /* Scenario B: Sully steps slightly closer to [13.93, 10.50] (7.01u <= 7.32u).
         * Fighter smoothly moves off-grid diagonally AND throws Hand Axe at valid Euclidean range 2
         * while staying outside Sully's 1.45u Threatened circle! */
        obs_a[0].wz         = 10.50f;
        aictx.targets[0].wz = 10.50f;
        assert(fe5e_ai_plan_continuous_turn(&aictx, &plan));
        assert(plan.kind == FE5E_AI_PLAN_ATTACK);
        assert(plan.target_ptr == 0x5011u && plan.weapon_slot == 0);
        assert(plan.attack_eff_range == 2);
        assert(plan.attack_euclid_dist > FE5E_REACH_MELEE_STD && plan.attack_euclid_dist <= 2.35f);
        assert(plan.trail.spent_units <= 5.02f);
        assert(plan.dest_wx > 13.60f); /* Continuous off-grid vantage point! */

        /* Scenario C: Immobile boss (mov=0) with 1-1 Sword detects diagonal melee target (1.414u -> range 1) */
        Fe5eMoveObstacle obs_c[1] = {
            { .unit_ptr = 0x5022u, .wx = 9.50f, .wz = 9.50f, .is_hostile = true }
        };
        Fe5eAiUnitContext boss;
        memset(&boss, 0, sizeof(boss));
        boss.unit_ptr                  = 0xB055u;
        boss.faction                   = 1u;
        boss.start_wx                  = 8.50f;
        boss.start_wz                  = 8.50f;
        boss.mov_budget                = 0.0f;
        boss.allow_move_without_attack = false;
        boss.hp = 20; boss.max_hp = 20;
        boss.min_x = 0.0f; boss.min_z = 0.0f; boss.max_x = 16.0f; boss.max_z = 16.0f;
        boss.num_weapons               = 1;
        boss.weapons[0] = (Fe5eAiWeapon){
            .slot = 0, .weapon_type = 0u, .min_range = 1, .max_range = 1, .is_ranged = false, .power_hint = 8
        };
        boss.num_targets               = 1;
        boss.targets[0] = (Fe5eAiTarget){
            .unit_ptr = 0x5022u, .wx = 9.50f, .wz = 9.50f, .hp = 15, .max_hp = 15,
            .melee_threat_radius = FE5E_REACH_MELEE_STD, .has_reaction = true,
            .weapon_score = { 20.0f, -1.0f, -1.0f, -1.0f, -1.0f }
        };
        boss.obstacles     = obs_c;
        boss.num_obstacles = 1;
        assert(fe5e_ai_plan_continuous_turn(&boss, &plan));
        assert(plan.kind == FE5E_AI_PLAN_ATTACK && plan.attack_eff_range == 1);
        assert(fabsf(plan.dest_wx - 8.50f) < 0.02f && fabsf(plan.dest_wz - 8.50f) < 0.02f);

        /* Out of melee reach (2.0u) -> immobile boss stays idle (NONE) */
        obs_c[0].wx = 10.50f; obs_c[0].wz = 8.50f;
        boss.targets[0].wx = 10.50f; boss.targets[0].wz = 8.50f;
        assert(!fe5e_ai_plan_continuous_turn(&boss, &plan));
        assert(plan.kind == FE5E_AI_PLAN_NONE);

        /* Scenario D: Continuous wall navigation (sub-cell Dijkstra + string-pulling around wall x=6, z=3..7) */
        Fe5eMoveObstacle obs_d[1] = {
            { .unit_ptr = 0x5033u, .wx = 8.50f, .wz = 5.50f, .is_hostile = true }
        };
        Fe5eAiUnitContext nav_u;
        memset(&nav_u, 0, sizeof(nav_u));
        nav_u.unit_ptr                  = 0xF002u;
        nav_u.faction                   = 1u;
        nav_u.start_wx                  = 4.50f;
        nav_u.start_wz                  = 5.50f;
        nav_u.mov_budget                = 6.0f;
        nav_u.allow_dash                = false;
        nav_u.allow_move_without_attack = true;
        nav_u.hp = 16; nav_u.max_hp = 16;
        nav_u.min_x = 0.0f; nav_u.min_z = 0.0f; nav_u.max_x = 16.0f; nav_u.max_z = 16.0f;
        nav_u.num_weapons               = 1;
        nav_u.weapons[0] = (Fe5eAiWeapon){
            .slot = 0, .weapon_type = 0u, .min_range = 1, .max_range = 1, .is_ranged = false, .power_hint = 8
        };
        nav_u.num_targets               = 1;
        nav_u.targets[0] = (Fe5eAiTarget){
            .unit_ptr = 0x5033u, .wx = 8.50f, .wz = 5.50f, .hp = 15, .max_hp = 15,
            .melee_threat_radius = FE5E_REACH_MELEE_STD, .has_reaction = true,
            .weapon_score = { 20.0f, -1.0f, -1.0f, -1.0f, -1.0f }
        };
        nav_u.obstacles     = obs_d;
        nav_u.num_obstacles = 1;
        nav_u.terrain_fn    = test_wall_terrain_cb;
        assert(fe5e_ai_plan_continuous_turn(&nav_u, &plan));
        assert(plan.kind == FE5E_AI_PLAN_MOVE);
        /* Must route smoothly around the wall (z < 3.0 or z > 8.0), never clipping through x=6, z=3..7! */
        for (int p = 0; p < plan.trail.num_pts; ++p) {
            int ptx = (int)floorf(plan.trail.pts[p].x);
            int ptz = (int)floorf(plan.trail.pts[p].z);
            assert(!(ptx == 6 && ptz >= 3 && ptz <= 7));
        }
        assert(plan.dest_wx > 5.8f); /* Advanced smoothly around the corner toward the target! */
    }

    /* 28. Free Movement Regression Guards: Pair-Up Switch Coordinate Copy & Stationary OA Safety */
    {
        Fe5eFreePosTable fpos;
        fe5e_fpos_reset(&fpos);

        const uint32_t chrom = 0x153D0001u;
        const uint32_t fred  = 0x153D0002u;

        /* Fred starts on stale pre-Pair-Up tile (2, 11); Chrom walks off-grid to (4.27, 10.01) on logical tile (4, 9) */
        fe5e_fpos_set(&fpos, fred, 2.50f, 11.50f, 2, 11);
        fe5e_fpos_set(&fpos, chrom, 4.27f, 10.01f, 4, 9);

        /* Pair-Up Switch (Chrom -> Fred): copy continuous coords & logical tile before native SyncPosFromUnit */
        fe5e_fpos_copy(&fpos, chrom, fred);

        float fx = 0.0f, fz = 0.0f;
        fe5e_fpos_sync_or_get(&fpos, fred, 4, 9, &fx, &fz);
        assert(fabsf(fx - 4.27f) < 1e-4f && fabsf(fz - 10.01f) < 1e-4f); /* Must NOT snap to (4.5, 9.5)! */

        /* Mid-menu pending move + Switch preserves pending undo state too */
        fe5e_fpos_begin_pending_move(&fpos, fred, 4.27f, 10.01f, 4, 9, 5.18f, 9.42f, 5, 9);
        fe5e_fpos_copy(&fpos, fred, chrom);
        float cx = 0.0f, cz = 0.0f;
        fe5e_fpos_sync_or_get(&fpos, chrom, 5, 9, &cx, &cz);
        assert(fabsf(cx - 5.18f) < 1e-4f && fabsf(cz - 9.42f) < 1e-4f);
        float rx = 0.0f, rz = 0.0f;
        assert(fe5e_fpos_revert_pending(&fpos, chrom, &rx, &rz));
        assert(fabsf(rx - 4.27f) < 1e-4f && fabsf(rz - 10.01f) < 1e-4f);

        /* Stationary Wait inside Knight's melee reach (single-point trail): must NEVER provoke an OA! */
        Fe5eVec2 still_pts[1] = { { 4.27f, 10.01f } };
        Fe5eReactorCandidate knight = {
            .unit_ptr = 0x153D1540u, .faction = 1u, .wx = 5.50f, .wz = 10.50f,
            .reach_radius = FE5E_REACH_MELEE_STD, .has_reaction = true, .is_combat_active = true
        };
        Fe5eOaTrigger triggers[4];
        assert(fe5e_reactions_find_oa_triggers(still_pts, 1, 0u, false, &knight, 1, triggers, 4) == 0);

        /* BG3 Bow continuous Euclidean range round-trip (1-3 Standard Bow = 3.35u, 1-4 Longbow = 4.35u) */
        assert(fabsf(fe5e_fe_range_to_max_euclidean(3) - 3.35f) < 1e-4f);
        assert(fabsf(fe5e_fe_range_to_max_euclidean(4) - 4.35f) < 1e-4f);
        assert(fe5e_euclidean_to_fe_range(3.34f) == 3);
        assert(fe5e_euclidean_to_fe_range(3.36f) == 4);
        assert(fe5e_euclidean_to_fe_range(4.34f) == 4);
        assert(fe5e_euclidean_to_fe_range(4.36f) == 5);
    }

    /* 29. Battle Prep Deploy-Slot Bijection & Select Units Swap Regression Guard
     * Reproduces exact Chapter 5 glitch: swapping Sumia with locked Chrom (0x1000) then
     * replacing Sumia with Vaike in Select Units (f_002C44A8) must NEVER exhaust deploy
     * slots, NEVER strand Vaike at (-1,-1), and NEVER clobber MapInfo+0x51 (max_z). */
    {
        /* 8 selectable MapDeploy+0x18 slots + Chrom's locked tile (11, 17) */
        Fe5ePrepTile deploy[8] = {
            { 11, 16 }, { 12, 16 }, { 10, 18 }, { 12, 18 },
            { 13, 17 }, { 13, 18 }, { 14, 17 }, { 15, 18 } /* slot 7 = Sumia's start */
        };
        Fe5ePrepTile zone[9] = {
            { 11, 16 }, { 12, 16 }, { 10, 18 }, { 12, 18 },
            { 13, 17 }, { 13, 18 }, { 14, 17 }, { 15, 18 },
            { 11, 17 } /* Chrom's locked tile */
        };
        Fe5ePrepTile chrom_pos = { 11, 17 };
        Fe5ePrepTile sumia_pos = { 15, 18 };

        /* Step 1: Swap Sumia (slot 7) with Chrom (0x1000 locked tile) */
        Fe5ePrepTile old_chrom = chrom_pos;
        chrom_pos = sumia_pos;
        sumia_pos = old_chrom;
        int upd = fe5e_prep_sync_locked_move(deploy, 8, old_chrom.tx, old_chrom.tz, chrom_pos.tx, chrom_pos.tz);
        assert(upd == 7);
        assert(deploy[7].tx == 11 && deploy[7].tz == 17);
        /* Chrom's new tile (15, 18) must NO LONGER appear in deploy[0..7] */
        assert(fe5e_prep_find_deploy_slot(deploy, 8, chrom_pos.tx, chrom_pos.tz) == -1);

        /* Step 2: Un-deploy Sumia -> deploy Vaike; simulate vanilla f_002C44A8 free-slot scan */
        Fe5ePrepTile force0[8] = {
            { 11, 16 }, { 12, 16 }, { 10, 18 }, { 12, 18 },
            { 13, 17 }, { 13, 18 }, { 14, 17 }, chrom_pos
        };
        int free_idx = -1;
        for (int i = 0; i < 8; ++i) {
            bool occ = false;
            for (int u = 0; u < 8; ++u) {
                if (force0[u].tx == deploy[i].tx && force0[u].tz == deploy[i].tz) {
                    occ = true;
                    break;
                }
            }
            if (!occ) { free_idx = i; break; }
        }
        assert(free_idx == 7);
        assert(deploy[free_idx].tx == 11 && deploy[free_idx].tz == 17); /* Vaike spawns in Sumia's spot! */

        /* Step 3: Free-move Chrom onto an empty deploy slot (e.g. slot 2 -> (10, 18)) */
        int upd2 = fe5e_prep_sync_locked_move(deploy, 8, chrom_pos.tx, chrom_pos.tz, 10, 18);
        assert(upd2 == 2);
        assert(deploy[2].tx == 15 && deploy[2].tz == 18);
        assert(fe5e_prep_find_deploy_slot(deploy, 8, 10, 18) == -1);

        /* Step 4: Pre-repair handles any pre-existing conflict where a 0x1000 unit sits on a deploy slot */
        Fe5ePrepTile broken_deploy[8] = {
            { 11, 16 }, { 12, 16 }, { 10, 18 }, { 12, 18 },
            { 13, 17 }, { 13, 18 }, { 14, 17 }, { 15, 18 }
        };
        Fe5ePrepTile locked_on_slot[1] = { { 15, 18 } };
        int repaired = fe5e_prep_repair_locked_conflicts(broken_deploy, 8, locked_on_slot, 1, zone, 9);
        assert(repaired == 1);
        assert(broken_deploy[7].tx == 11 && broken_deploy[7].tz == 17);
        assert(fe5e_prep_find_deploy_slot(broken_deploy, 8, 15, 18) == -1);

        /* Step 5: Swapping two non-deploy tiles (e.g. two locked units) does not touch deploy[] */
        assert(fe5e_prep_sync_locked_move(broken_deploy, 8, 15, 18, 2, 2) == -1);
    }

    /* 30. BG3 AI Personalities: High Ground Hunting, Disengage vs Stand & Fight,
     *     Master-Class Disengage -> 2nd Action, Pinning, Armor-Breaker, & Post-Attack Kite */
    {
        /* 30a. Class archetype auto-classification across Awakening's classes */
        assert(fe5e_ai_classify_personality(10, false, false, true,  false) == FE5E_AI_PERS_BULWARK);    /* Knight */
        assert(fe5e_ai_classify_personality(16, false, false, true,  false) == FE5E_AI_PERS_BULWARK);    /* General */
        assert(fe5e_ai_classify_personality(22, true,  false, false, false) == FE5E_AI_PERS_MARKSMAN);   /* Archer */
        assert(fe5e_ai_classify_personality(30, true,  false, false, false) == FE5E_AI_PERS_MARKSMAN);   /* Sniper */
        assert(fe5e_ai_classify_personality(54, false, true,  false, false) == FE5E_AI_PERS_ARCANIST);   /* Mage */
        assert(fe5e_ai_classify_personality(61, false, true,  false, true)  == FE5E_AI_PERS_ARCANIST);   /* Sage */
        assert(fe5e_ai_classify_personality(32, false, false, true,  false) == FE5E_AI_PERS_SKIRMISHER); /* Myrmidon */
        assert(fe5e_ai_classify_personality(45, false, false, true,  false) == FE5E_AI_PERS_SKIRMISHER); /* Wyvern Rider */
        assert(fe5e_ai_classify_personality(52, false, false, false, true)  == FE5E_AI_PERS_SUPPORT);    /* Priest */
        assert(fe5e_ai_classify_personality(19, false, false, true,  false) == FE5E_AI_PERS_VANGUARD);   /* Fighter */

        /* 30b. Marksman climbs onto High Ground (z <= 4.5, y=2.0) for BG3 +2 before shooting! */
        Fe5eAiUnitContext hg_u;
        memset(&hg_u, 0, sizeof(hg_u));
        hg_u.unit_ptr    = 0x6001u;
        hg_u.faction     = 1u;
        hg_u.personality = FE5E_AI_PERS_MARKSMAN;
        hg_u.start_wx    = 5.5f;
        hg_u.start_wz    = 5.5f;
        hg_u.mov_budget  = 5.0f;
        hg_u.hp = 14; hg_u.max_hp = 14;
        hg_u.min_x = 0.0f; hg_u.min_z = 0.0f; hg_u.max_x = 16.0f; hg_u.max_z = 16.0f;
        hg_u.actions_left = 1;
        hg_u.num_weapons = 1;
        hg_u.weapons[0]  = (Fe5eAiWeapon){
            .slot = 0, .weapon_type = 3u, .min_range = 1, .max_range = 3, .is_ranged = true, .power_hint = 6
        };
        hg_u.num_targets = 1;
        hg_u.targets[0]  = (Fe5eAiTarget){
            .unit_ptr = 0x6101u, .wx = 8.0f, .wz = 5.5f, .wy = 0.0f,
            .hp = 16, .max_hp = 16, .ac = 13,
            .melee_threat_radius = FE5E_REACH_MELEE_STD, .has_reaction = true,
            .weapon_score = { 24.0f, -1.0f, -1.0f, -1.0f, -1.0f }
        };
        Fe5eMoveObstacle hg_obs[1] = { { 0x6101u, 8.0f, 5.5f, true } };
        hg_u.obstacles     = hg_obs;
        hg_u.num_obstacles = 1;
        hg_u.height_fn     = test_hill_height_cb;
        Fe5eAiPlan plan;
        assert(fe5e_ai_plan_continuous_turn(&hg_u, &plan));
        assert(plan.kind == FE5E_AI_PLAN_ATTACK);
        assert(plan.dest_wz <= 4.55f); /* Climbed onto High Ground ridge to fire! */

        /* 30c. Threatened Marksman chooses BG3 AI DISENGAGE when pinned by Chrom with no kill;
         *      Vanguard in the exact same melee spot STANDS AND FIGHTS! */
        Fe5eAiUnitContext pin_u = hg_u;
        pin_u.allow_disengage = true;
        pin_u.targets[0].wx   = 6.45f; /* Dist = 0.95u -> inside Chrom's 1.50u melee OA ring! */
        pin_u.targets[0].wz   = 5.5f;
        Fe5eMoveObstacle pin_obs[1] = { { 0x6101u, 6.45f, 5.5f, true } };
        pin_u.obstacles = pin_obs;
        assert(fe5e_ai_plan_continuous_turn(&pin_u, &plan));
        assert(plan.kind == FE5E_AI_PLAN_DISENGAGE && plan.used_disengage);
        float esc_dist = hypotf(plan.dest_wx - 6.45f, plan.dest_wz - 5.5f);
        assert(esc_dist > FE5E_REACH_MELEE_STD); /* Escaped completely outside melee threat ring! */

        /* Now test Vanguard (Fighter with Sword) in the same spot -> stands & attacks! */
        Fe5eAiUnitContext van_u = pin_u;
        van_u.personality = FE5E_AI_PERS_VANGUARD;
        van_u.weapons[0]  = (Fe5eAiWeapon){
            .slot = 0, .weapon_type = 0u, .min_range = 1, .max_range = 1, .is_ranged = false, .power_hint = 7
        };
        assert(fe5e_ai_plan_continuous_turn(&van_u, &plan));
        assert(plan.kind == FE5E_AI_PLAN_ATTACK);

        /* 30d. Master-Class Sniper (actions_left == 2): Disengages to a safe spot STILL in Bow range,
         *      and fe5e_actions_ai_consume_v2 keeps unit active with disengaged=1 for its 2nd Action! */
        Fe5eAiUnitContext master_sniper = pin_u;
        master_sniper.actions_left = 2;
        assert(fe5e_ai_plan_continuous_turn(&master_sniper, &plan));
        assert(plan.kind == FE5E_AI_PLAN_DISENGAGE && plan.used_disengage);
        float ms_dist = hypotf(plan.dest_wx - 6.45f, plan.dest_wz - 5.5f);
        assert(ms_dist > FE5E_REACH_MELEE_STD && ms_dist <= fe5e_fe_range_to_max_euclidean(3));

        Fe5eActionTable atbl;
        fe5e_actions_reset_all(&atbl);
        Fe5eUnitActionState *st = fe5e_actions_begin_turn_ex(&atbl, 0x6001u, 6, 2u);
        bool tb = false, te = false, tk = false;
        assert(fe5e_actions_ai_consume_v2(st, FE5E_MIND_WAIT, 0u, false, true, false, true, 2, 2.0f, 6, &tb, &te, &tk));
        assert(te && !tk && st->disengaged == 1u && st->actions_left == 1u); /* Ready for 2nd Action clean shot! */

        /* 30e. Vanguard Pinning Bonus: prefers engaging & locking down a player Archer over an identical Fighter */
        Fe5eAiUnitContext pinner;
        memset(&pinner, 0, sizeof(pinner));
        pinner.unit_ptr    = 0x6002u;
        pinner.faction     = 1u;
        pinner.personality = FE5E_AI_PERS_VANGUARD;
        pinner.start_wx    = 5.5f;
        pinner.start_wz    = 5.5f;
        pinner.mov_budget  = 5.0f;
        pinner.hp = 18; pinner.max_hp = 18;
        pinner.min_x = 0.0f; pinner.min_z = 0.0f; pinner.max_x = 16.0f; pinner.max_z = 16.0f;
        pinner.num_weapons = 1;
        pinner.weapons[0]  = (Fe5eAiWeapon){
            .slot = 0, .weapon_type = 2u, .min_range = 1, .max_range = 1, .is_ranged = false, .power_hint = 8
        };
        pinner.num_targets = 2;
        pinner.targets[0]  = (Fe5eAiTarget){
            .unit_ptr = 0x6201u, .wx = 5.5f, .wz = 8.0f, .hp = 18, .max_hp = 18, .ac = 14,
            .melee_threat_radius = FE5E_REACH_MELEE_STD, .has_reaction = true, .is_ranged_or_caster = false,
            .weapon_score = { 25.0f, -1.0f, -1.0f, -1.0f, -1.0f }
        };
        pinner.targets[1]  = (Fe5eAiTarget){
            .unit_ptr = 0x6202u, .wx = 8.0f, .wz = 5.5f, .hp = 18, .max_hp = 18, .ac = 14,
            .melee_threat_radius = 0.0f, .has_reaction = false, .is_ranged_or_caster = true,
            .weapon_score = { 25.0f, -1.0f, -1.0f, -1.0f, -1.0f }
        };
        Fe5eMoveObstacle p_obs[2] = { { 0x6201u, 5.5f, 8.0f, true }, { 0x6202u, 8.0f, 5.5f, true } };
        pinner.obstacles = p_obs; pinner.num_obstacles = 2;
        assert(fe5e_ai_plan_continuous_turn(&pinner, &plan));
        assert(plan.kind == FE5E_AI_PLAN_ATTACK && plan.target_ptr == 0x6202u); /* Dives & pins the Archer! */

        /* 30f. Arcanist Armor-Breaker: prefers targeting high-AC Knight (AC 17) with a Save Spell */
        Fe5eAiUnitContext mage = pinner;
        mage.personality = FE5E_AI_PERS_ARCANIST;
        mage.weapons[0]  = (Fe5eAiWeapon){
            .slot = 0, .weapon_type = 4u, .min_range = 1, .max_range = 2, .is_ranged = true, .is_save_spell = true, .power_hint = 9
        };
        mage.targets[0].ac = 17; mage.targets[0].is_ranged_or_caster = false; /* Armored Knight */
        mage.targets[1].ac = 12; mage.targets[1].is_ranged_or_caster = false; /* Soft Fighter */
        assert(fe5e_ai_plan_continuous_turn(&mage, &plan));
        assert(plan.kind == FE5E_AI_PLAN_ATTACK && plan.target_ptr == 0x6201u); /* Melts armored Knight with Save Spell! */

        /* 30g. Post-Attack Split Movement Kite (FE5E_AI_PLAN_KITE) & single-pass loop guard */
        Fe5eUnitActionState *kst = fe5e_actions_begin_turn_ex(&atbl, 0x6003u, 5, 1u);
        assert(fe5e_actions_ai_consume_v2(kst, FE5E_MIND_ATTACK, 0u, false, false, false, true, 1, 1.0f, 5, &tb, &te, &tk));
        assert(tk && !te && kst->ai_kited == 1u && kst->actions_left == 0u);

        Fe5eAiUnitContext kiter = hg_u;
        kiter.start_wx       = 6.1f; /* Just outside 1.50u melee ring (1.9u away) -> wants to kite back to safety! */
        kiter.start_wz       = 5.5f;
        kiter.mov_budget     = 4.0f;
        kiter.kite_only_pass = true;
        assert(fe5e_ai_plan_continuous_turn(&kiter, &plan));
        assert(plan.kind == FE5E_AI_PLAN_KITE && plan.used_kite);
        assert(hypotf(plan.dest_wx - 8.0f, plan.dest_wz - 5.5f) > 2.8f); /* Backed safely out of close reach! */

        /* Finishing the Kite pass ends the AI turn cleanly (never loops!) */
        assert(!fe5e_actions_ai_consume_v2(kst, FE5E_MIND_WAIT, 0u, false, false, true, true, 2, 2.0f, 5, &tb, &te, &tk));
        assert(!tk && !te && kst->actions_left == 0u);
    }

    /* 31. AI Lethal-OA Survival Scaling & Overworld Map-Battle OA Sequencer */
    {
        /* 31a: 2-HP Skirmisher next to Chrom (oa_avg_dmg=10) must NOT suicide through Chrom's OA to reach Ricken! */
        Fe5eAiUnitContext myrm;
        memset(&myrm, 0, sizeof(myrm));
        myrm.unit_ptr              = 0x153D1980u;
        myrm.faction               = 1u;
        myrm.personality           = FE5E_AI_PERS_SKIRMISHER;
        myrm.start_wx              = 6.5f;
        myrm.start_wz              = 5.5f;
        myrm.mov_budget            = 5.0f;
        myrm.hp                    = 2;
        myrm.max_hp                = 14;
        myrm.actions_left          = 1;
        myrm.allow_move_without_attack = true;
        myrm.allow_disengage       = false; /* Even without Disengage, must stay & fight Chrom instead of suiciding! */
        myrm.min_x = 0.0f; myrm.min_z = 0.0f; myrm.max_x = 20.0f; myrm.max_z = 20.0f;
        myrm.num_weapons           = 1;
        myrm.weapons[0]            = (Fe5eAiWeapon){
            .slot = 0, .weapon_type = 0u, .min_range = 1, .max_range = 1, .is_ranged = false, .power_hint = 7
        };

        /* Target 0: Chrom standing 1.0u away with ready Reaction & lethal OA (10 avg dmg vs 2 HP!) */
        myrm.num_targets = 2;
        myrm.targets[0]  = (Fe5eAiTarget){
            .unit_ptr = 0x153D0220u, .wx = 5.5f, .wz = 5.5f, .wy = 0.0f,
            .hp = 16, .max_hp = 16, .ac = 14,
            .melee_threat_radius = FE5E_REACH_MELEE_STD, .has_reaction = true, .oa_avg_dmg = 10,
            .weapon_score = { 22.0f, -1.0f, -1.0f, -1.0f, -1.0f }
        };
        /* Target 1: Wounded Ricken (4 HP) 3.5u away (requires leaving Chrom's 1.50u reach -> provokes OA!) */
        myrm.targets[1]  = (Fe5eAiTarget){
            .unit_ptr = 0x153D0440u, .wx = 10.0f, .wz = 5.5f, .wy = 0.0f,
            .hp = 4, .max_hp = 12, .ac = 11, .is_ranged_or_caster = true,
            .weapon_score = { 90.0f, -1.0f, -1.0f, -1.0f, -1.0f }
        };
        Fe5eMoveObstacle myrm_obs[2] = {
            { 0x153D0220u, 5.5f, 5.5f, true },
            { 0x153D0440u, 10.0f, 5.5f, true }
        };
        myrm.obstacles     = myrm_obs;
        myrm.num_obstacles = 2;

        Fe5eAiPlan plan;
        assert(fe5e_ai_plan_continuous_turn(&myrm, &plan));
        assert(plan.kind == FE5E_AI_PLAN_ATTACK);
        assert(plan.target_ptr == myrm.targets[0].unit_ptr); /* 2-HP Myrmidon stays & swings at Chrom instead of suiciding! */

        /* Healthy 14-HP Skirmisher CAN accept Chrom's non-lethal OA (10 < 14) to finish off Ricken! */
        myrm.hp = 14;
        assert(fe5e_ai_plan_continuous_turn(&myrm, &plan));
        assert(plan.kind == FE5E_AI_PLAN_ATTACK);
        assert(plan.target_ptr == myrm.targets[1].unit_ptr);

        /* 31b: Pure-C Overworld Map-Battle OA Sequencer state machine */
        Fe5eOaBattleSeq seq;
        fe5e_oa_seq_reset(&seq);
        assert(!seq.active && !seq.in_oa_battle);

        Fe5eOaTrigger trs[2];
        memset(trs, 0, sizeof(trs));
        trs[0].reactor_ptr = 0x153D0220u; trs[0].exit_x = 7.0f; trs[0].exit_z = 5.5f; trs[0].path_t = 0.4f;
        trs[1].reactor_ptr = 0x153D0330u; trs[1].exit_x = 8.5f; trs[1].exit_z = 5.5f; trs[1].path_t = 1.2f;

        assert(fe5e_oa_seq_start(&seq, 0x153D1980u, 0x08001000u, trs, 2));
        assert(seq.active && !seq.in_oa_battle && seq.num_trigs == 2 && seq.next_trig == 0);

        Fe5eOaTrigger popped;
        assert(fe5e_oa_seq_next_trigger(&seq, 12u, &popped));
        assert(seq.in_oa_battle && popped.reactor_ptr == 0x153D0220u && seq.cur_hp_before == 12u);

        /* Mover survives Trigger 0 with 6 HP -> Trigger 1 fires next */
        assert(fe5e_oa_seq_next_trigger(&seq, 6u, &popped));
        assert(seq.in_oa_battle && popped.reactor_ptr == 0x153D0330u && seq.cur_hp_before == 6u);

        /* Queue exhausted -> returns false and clears in_oa_battle */
        assert(!fe5e_oa_seq_next_trigger(&seq, 6u, &popped));
        assert(!seq.in_oa_battle);

        /* Lethal Trigger 0 (mover drops to 0 HP) immediately aborts Trigger 1! */
        assert(fe5e_oa_seq_start(&seq, 0x153D1980u, 0x08001000u, trs, 2));
        assert(fe5e_oa_seq_next_trigger(&seq, 5u, &popped));
        assert(!fe5e_oa_seq_next_trigger(&seq, 0u, &popped));
        assert(!seq.in_oa_battle && seq.next_trig == 1);

        fe5e_oa_seq_reset(&seq);
        assert(!seq.active && !seq.in_oa_battle && seq.num_trigs == 0);
    }

    /* 32. Overworld Dual/Pair-Up Continuous Staging & OA Visual Position Round-Trip */
    {
        /* 32a: fe5e_fpos_set + fe5e_fpos_sync_or_get OA exit/restore round-trip (regression for swapped args) */
        Fe5eFreePosTable fpos;
        fe5e_fpos_reset(&fpos);

        /* Robin at [11.74, 15.50] on tile (11,15) -> OA exit [11.76, 14.99] -> restore [11.74, 15.50] */
        fe5e_fpos_set(&fpos, 0x153D0330u, 11.74f, 15.50f, 11, 15);
        fe5e_fpos_set(&fpos, 0x153D0330u, 11.76f, 14.99f, 11, 15);
        float rx = 0.0f, rz = 0.0f;
        fe5e_fpos_sync_or_get(&fpos, 0x153D0330u, 11, 15, &rx, &rz);
        assert(fabsf(rx - 11.76f) < 1e-4f && fabsf(rz - 14.99f) < 1e-4f);

        fe5e_fpos_set(&fpos, 0x153D0330u, 11.74f, 15.50f, 11, 15);
        const Fe5eFreePosEntry *re = fe5e_fpos_find_const(&fpos, 0x153D0330u);
        assert(re != NULL && re->tile_x == 11 && re->tile_z == 15);
        assert(fabsf(re->wx - 11.74f) < 1e-4f && fabsf(re->wz - 15.50f) < 1e-4f);
        fe5e_fpos_sync_or_get(&fpos, 0x153D0330u, 11, 15, &rx, &rz);
        assert(fabsf(rx - 11.74f) < 1e-4f && fabsf(rz - 15.50f) < 1e-4f); /* Never degraded to (11.00, 15.00)! */

        /* Maribelle distant OA exit [16.46, 11.61] keyed to dest tile (11,19) -> never snaps to (11.50, 19.50) */
        fe5e_fpos_set(&fpos, 0x153D2530u, 16.46f, 11.61f, 11, 19);
        fe5e_fpos_sync_or_get(&fpos, 0x153D2530u, 11, 19, &rx, &rz);
        assert(fabsf(rx - 16.46f) < 1e-4f && fabsf(rz - 11.61f) < 1e-4f);
        fe5e_fpos_set(&fpos, 0x153D2530u, 11.55f, 19.44f, 11, 19);
        fe5e_fpos_sync_or_get(&fpos, 0x153D2530u, 11, 19, &rx, &rz);
        assert(fabsf(rx - 11.55f) < 1e-4f && fabsf(rz - 19.44f) < 1e-4f);

        /* 32b: fe5e_compute_dual_stage_pos — Sully [11.78, 14.86] + adjacent Robin (clear of cliff at x <= 10) */
        float sx = 0.0f, sz = 0.0f;
        fe5e_compute_dual_stage_pos(
            11.25f, 14.25f, 11, 14, 11.78f, 14.86f,
            0.0f, 0.0f, 18.0f, 22.0f,
            test_cliff_left_cb, NULL, &sx, &sz
        );
        assert(fabsf(sx - 11.53f) < 1e-4f && fabsf(sz - 14.61f) < 1e-4f);

        /* 32c: Lead right next to cliff edge at [11.18, 14.50] -> support clamped inside walkable tile 11 (x >= 11.12) */
        fe5e_compute_dual_stage_pos(
            11.25f, 14.25f, 11, 14, 11.18f, 14.50f,
            0.0f, 0.0f, 18.0f, 22.0f,
            test_cliff_left_cb, NULL, &sx, &sz
        );
        assert(fabsf(sx - 11.12f) < 1e-4f && fabsf(sz - 14.25f) < 1e-4f);

        /* 32d: Diagonal corner cliff at (10,13) while (10,14) & (11,13) are walkable -> steps back onto walkable cell */
        fe5e_compute_dual_stage_pos(
            11.25f, 14.25f, 11, 14, 11.08f, 14.08f,
            0.0f, 0.0f, 18.0f, 22.0f,
            test_corner_cliff_cb, NULL, &sx, &sz
        );
        assert(test_corner_cliff_cb(NULL, (int)floorf(sx), (int)floorf(sz)) >= 0.0f);

        /* 32e: Off-tile paired-up unit (Chrom+Frederick [11.68, 15.41] on logical tile [11,14]) */
        fe5e_compute_dual_stage_pos(
            11.75f, 14.75f, 11, 14, 11.68f, 15.41f,
            0.0f, 0.0f, 18.0f, 22.0f,
            test_cliff_left_cb, NULL, &sx, &sz
        );
        assert(fabsf(sx - 11.93f) < 1e-4f && fabsf(sz - 15.66f) < 1e-4f);
        fe5e_compute_dual_stage_pos(
            11.25f, 14.25f, 11, 14, 11.68f, 15.41f,
            0.0f, 0.0f, 18.0f, 22.0f,
            test_cliff_left_cb, NULL, &sx, &sz
        );
        assert(fabsf(sx - 11.43f) < 1e-4f && fabsf(sz - 15.16f) < 1e-4f);

        /* 32f: Paired-up OA exit staging ([16.46, 11.61] on logical tile [11,19]) */
        fe5e_compute_dual_stage_pos(
            11.75f, 19.75f, 11, 19, 16.46f, 11.61f,
            0.0f, 0.0f, 18.0f, 22.0f,
            test_cliff_left_cb, NULL, &sx, &sz
        );
        assert(fabsf(sx - 16.71f) < 1e-4f && fabsf(sz - 11.86f) < 1e-4f);
        fe5e_compute_dual_stage_pos(
            11.25f, 19.25f, 11, 19, 16.46f, 11.61f,
            0.0f, 0.0f, 18.0f, 22.0f,
            test_cliff_left_cb, NULL, &sx, &sz
        );
        assert(fabsf(sx - 16.21f) < 1e-4f && fabsf(sz - 11.36f) < 1e-4f);

        /* 32g: Foot ally supporting adjacent flier hovering over cliff (x=10.50) preserves ±0.25 separation */
        fe5e_compute_dual_stage_pos(
            10.25f, 14.25f, 10, 14, 10.50f, 14.50f,
            0.0f, 0.0f, 18.0f, 22.0f,
            test_cliff_left_cb, NULL, &sx, &sz
        );
        assert(fabsf(sx - 10.25f) < 1e-4f && fabsf(sz - 14.25f) < 1e-4f);
    }

    /* 33. Maribelle 3-Reactor Dash OA Chain, Reaction Spending, Lethal Partner Reset & Melee Elevation Guard */
    {
        Fe5eReactionTable rtbl;
        fe5e_reactions_reset_all(&rtbl);

        /* Curved escape path around mountain from (16.50, 11.50) to (11.55, 19.44) */
        Fe5eVec2 path[4] = {
            { 16.50f, 11.50f },
            { 15.20f, 12.90f },
            { 13.50f, 16.00f },
            { 11.55f, 19.44f }
        };
        Fe5eReactorCandidate cands[3] = {
            { .unit_ptr = 0x153D1210u, .faction = 1u, .wx = 16.47f, .wz = 10.10f, .reach_radius = FE5E_REACH_MELEE_STD, .has_reaction = true, .is_combat_active = true },
            { .unit_ptr = 0x153D1870u, .faction = 1u, .wx = 15.50f, .wz = 11.55f, .reach_radius = FE5E_REACH_MELEE_STD, .has_reaction = true, .is_combat_active = true },
            { .unit_ptr = 0x153D1BA0u, .faction = 1u, .wx = 14.81f, .wz = 11.81f, .reach_radius = FE5E_REACH_MELEE_STD, .has_reaction = true, .is_combat_active = true }
        };
        Fe5eOaTrigger trigs[FE5E_MAX_OA_TRIGGERS];
        int ntrigs = fe5e_reactions_find_oa_triggers(path, 4, 0u, false, cands, 3, trigs, FE5E_MAX_OA_TRIGGERS);
        assert(ntrigs == 3);
        assert(trigs[0].reactor_ptr == 0x153D1210u);
        assert(trigs[1].reactor_ptr == 0x153D1870u);
        assert(trigs[2].reactor_ptr == 0x153D1BA0u);
        assert(trigs[0].path_t <= trigs[1].path_t && trigs[1].path_t <= trigs[2].path_t);

        /* Each reactor can spend its reaction at most once per round */
        for (int i = 0; i < 3; ++i) {
            assert(fe5e_reactions_spend(&rtbl, trigs[i].reactor_ptr));
            assert(!fe5e_reactions_spend(&rtbl, trigs[i].reactor_ptr));
        }

        /* Sequence steps through OA #1 (11->6), OA #2 (6->6), OA #3 (6->0 lethal) then terminates cleanly */
        Fe5eOaBattleSeq seq;
        assert(fe5e_oa_seq_start(&seq, 0x153D2530u, 0x08002000u, trigs, ntrigs));
        seq.dest_tx = 11;
        seq.dest_tz = 19;
        seq.saved_partner_ptr = 0x153D2420u;

        Fe5eOaTrigger popped;
        assert(fe5e_oa_seq_next_trigger(&seq, 11u, &popped) && popped.reactor_ptr == 0x153D1210u);
        assert(fe5e_oa_seq_next_trigger(&seq, 6u, &popped)  && popped.reactor_ptr == 0x153D1870u);
        assert(fe5e_oa_seq_next_trigger(&seq, 6u, &popped)  && popped.reactor_ptr == 0x153D1BA0u);
        assert(!fe5e_oa_seq_next_trigger(&seq, 0u, &popped)); /* Lethal KO terminates sequence */
        assert(!seq.in_oa_battle);

        /* Reset zeroes saved_partner_ptr, dest_tx, dest_tz */
        fe5e_oa_seq_reset(&seq);
        assert(seq.saved_partner_ptr == 0u && seq.dest_tx == 0 && seq.dest_tz == 0 && !seq.active);

        /* Melee OA never gets ranged High/Low Ground bonus */
        assert(fe5e_compute_elevation_mod(4.0f, 0.0f, false) == 0);
        assert(fe5e_compute_elevation_mod(0.0f, 4.0f, false) == 0);
    }

    /* 34. Per-Chapter Round-1 Opening Priority (Chapter 5: Ricken & Maribelle act first for 1 turn only) */
    {
        const char *pid_ricken    = "PID_\x83\x8a\x83\x71\x83\x67";
        const char *pid_maribelle = "PID_\x83\x7d\x83\x8a\x83\x41\x83\x78\x83\x8b";
        const char *pid_chrom     = "PID_\x83\x4e\x83\x8d\x83\x80";

        /* Table lookup: only Ricken & Maribelle in CID_005 get Round-1 priority */
        assert(fe5e_init_chapter_round1_priority("CID_005", pid_ricken) == 1u);
        assert(fe5e_init_chapter_round1_priority("CID_005", pid_maribelle) == 1u);
        assert(fe5e_init_chapter_round1_priority("CID_005", pid_chrom) == 0u);
        assert(fe5e_init_chapter_round1_priority("CID_004", pid_ricken) == 0u);
        assert(fe5e_init_chapter_round1_priority(NULL, pid_ricken) == 0u);
        assert(fe5e_init_chapter_round1_priority("CID_005", NULL) == 0u);

        /* Multi-round simulation: fast Enemy (SPD 20 -> mod +5) & Chrom (SPD 16 -> mod +3) vs
         * slow Ricken (SPD 5 -> mod -3) & Maribelle (SPD 6 -> mod -2) in Chapter 5 */
        Fe5eInitQueue q;
        fe5e_init_reset(&q, 4u);
        Fe5eRng irng;
        fe5e_rng_seed(&irng, 555u);

        Fe5eInitUnitInput ch5_units[4] = {
            { .unit_ptr = 0x153D1BA0u, .partner_ptr = 0u, .faction = 1u, .dex_stat = 24u, .round1_priority = 0u }, /* Fast Enemy (mod +7 => score 8..11) */
            { .unit_ptr = 0x153D0220u, .partner_ptr = 0u, .faction = 0u, .dex_stat = 14u, .round1_priority = 0u }, /* Chrom (mod +2 => score 3..6) */
            { .unit_ptr = 0x153D2420u, .partner_ptr = 0u, .faction = 0u, .dex_stat = 5u,  .round1_priority = 1u }, /* Ricken */
            { .unit_ptr = 0x153D2530u, .partner_ptr = 0u, .faction = 0u, .dex_stat = 6u,  .round1_priority = 1u }  /* Maribelle */
        };
        fe5e_init_sync_units(&q, &irng, ch5_units, 4u);

        /* Round 1, Group 1 (linked_turns=true): ONLY Ricken & Maribelle act first (isolated from Chrom & Enemy!) */
        bool nr = false;
        uint32_t sel = fe5e_init_select_next_group(&q, true, &nr);
        assert(sel == 2u && !nr && q.round == 1u && q.active_faction == 0u);
        assert(fe5e_init_is_unit_active(&q, 0x153D2420u));
        assert(fe5e_init_is_unit_active(&q, 0x153D2530u));
        assert(!fe5e_init_is_unit_active(&q, 0x153D0220u)); /* Chrom does NOT hijack their opening turn */
        assert(!fe5e_init_is_unit_active(&q, 0x153D1BA0u));

        /* Player pairs Ricken onto Maribelle mid-opening-turn -> Maribelle STILL keeps her active opening turn! */
        Fe5eInitUnitInput ch5_paired[3] = {
            { .unit_ptr = 0x153D1BA0u, .partner_ptr = 0u,          .faction = 1u, .dex_stat = 24u, .round1_priority = 0u },
            { .unit_ptr = 0x153D0220u, .partner_ptr = 0u,          .faction = 0u, .dex_stat = 14u, .round1_priority = 0u },
            { .unit_ptr = 0x153D2530u, .partner_ptr = 0x153D2420u, .faction = 0u, .dex_stat = 6u,  .round1_priority = 1u }
        };
        fe5e_init_sync_units(&q, &irng, ch5_paired, 3u);
        assert(fe5e_init_is_unit_active(&q, 0x153D2530u));
        assert(!fe5e_init_is_unit_active(&q, 0x153D0220u));

        /* Finish opening group -> Fast Enemy goes next in Round 1, then Chrom */
        fe5e_init_finish_active_group(&q);
        sel = fe5e_init_select_next_group(&q, true, &nr);
        assert(sel == 1u && !nr && q.round == 1u && q.active_faction == 1u);
        assert(fe5e_init_is_unit_active(&q, 0x153D1BA0u));

        fe5e_init_finish_active_group(&q);
        sel = fe5e_init_select_next_group(&q, true, &nr);
        assert(sel == 1u && !nr && q.round == 1u && q.active_faction == 0u);
        assert(fe5e_init_is_unit_active(&q, 0x153D0220u));

        /* Round 2 wrap: round1_priority is cleared & queue re-sorts -> Fast Enemy goes #1, Chrom #2, Maribelle #3! */
        fe5e_init_finish_active_group(&q);
        sel = fe5e_init_select_next_group(&q, true, &nr);
        assert(sel == 1u && nr && q.round == 2u && q.active_faction == 1u);
        assert(fe5e_init_is_unit_active(&q, 0x153D1BA0u));
        assert(fe5e_init_find(&q, 0x153D2530u)->round1_priority == 0u);

        /* Re-syncing on Round 2 with round1_priority=1 still passed in live_units MUST NOT re-promote Maribelle! */
        fe5e_init_sync_units(&q, &irng, ch5_paired, 3u);
        assert(fe5e_init_find(&q, 0x153D2530u)->round1_priority == 0u);
        assert(q.entries[0].unit_ptr == 0x153D1BA0u);
        assert(q.entries[1].unit_ptr == 0x153D0220u);
        assert(q.entries[2].unit_ptr == 0x153D2530u);

        /* Strict 1-by-1 mode (linked_turns=false): Ricken & Maribelle still go #1 and #2 before Enemy/Chrom */
        fe5e_init_reset(&q, 4u);
        fe5e_init_sync_units(&q, &irng, ch5_units, 4u);
        sel = fe5e_init_select_next_group(&q, false, &nr);
        uint32_t first_u = fe5e_init_active_lead_unit(&q);
        assert(sel == 1u && (first_u == 0x153D2420u || first_u == 0x153D2530u));
        fe5e_init_finish_active_group(&q);
        sel = fe5e_init_select_next_group(&q, false, &nr);
        uint32_t second_u = fe5e_init_active_lead_unit(&q);
        assert(sel == 1u && second_u != first_u && (second_u == 0x153D2420u || second_u == 0x153D2530u));
    }

    /* 35. Deferred Turn-1 Aggro Probing for Chapter 5 (prevents Ricken's spawn tile from prematurely waking Band 0xE9 corner Wyverns + Boss) */
    {
        assert(fe5e_init_chapter_has_round1_priority("CID_005"));
        assert(!fe5e_init_chapter_has_round1_priority("CID_004"));
        assert(!fe5e_init_chapter_has_round1_priority(NULL));

        Fe5eInitQueue q;
        fe5e_init_reset(&q, 4u);
        Fe5eRng irng;
        fe5e_rng_seed(&irng, 777u);

        /* Pre-init: CID_005 defers dormant AI_AC_AttackRange probe; other chapters probe normally */
        assert(fe5e_init_should_defer_aggro_probe(&q, "CID_005", false));
        assert(!fe5e_init_should_defer_aggro_probe(&q, "CID_004", false));

        Fe5eInitUnitInput ch5_units[4] = {
            { .unit_ptr = 0x153D1BA0u, .partner_ptr = 0u, .faction = 1u, .dex_stat = 24u, .round1_priority = 0u },
            { .unit_ptr = 0x153D0220u, .partner_ptr = 0u, .faction = 0u, .dex_stat = 14u, .round1_priority = 0u },
            { .unit_ptr = 0x153D2420u, .partner_ptr = 0u, .faction = 0u, .dex_stat = 5u,  .round1_priority = 1u }, /* Ricken */
            { .unit_ptr = 0x153D2530u, .partner_ptr = 0u, .faction = 0u, .dex_stat = 6u,  .round1_priority = 1u }  /* Maribelle */
        };
        fe5e_init_sync_units(&q, &irng, ch5_units, 4u);

        /* Linked mode: Ricken & Maribelle active together -> defer mid-turn (Pair Up / Dash), probe on AdvancePhase! */
        bool nr = false;
        assert(fe5e_init_select_next_group(&q, true, &nr) == 2u);
        assert(fe5e_init_should_defer_aggro_probe(&q, "CID_005", false));  /* Mid-opening-turn: still deferred */
        assert(!fe5e_init_should_defer_aggro_probe(&q, "CID_005", true));  /* Finishing opening group: probe post-move positions! */

        /* Once opening group finishes, all subsequent Round 1 & Round 2+ turns probe normally */
        fe5e_init_finish_active_group(&q);
        assert(fe5e_init_select_next_group(&q, true, &nr) == 1u);
        assert(!fe5e_init_should_defer_aggro_probe(&q, "CID_005", false));
        assert(!fe5e_init_should_defer_aggro_probe(&q, "CID_005", true));

        /* Strict 1-by-1 mode: keep deferring after 1st priority unit until 2nd priority unit ALSO finishes! */
        fe5e_init_reset(&q, 4u);
        fe5e_init_sync_units(&q, &irng, ch5_units, 4u);
        assert(fe5e_init_select_next_group(&q, false, &nr) == 1u);
        assert(fe5e_init_should_defer_aggro_probe(&q, "CID_005", false));
        assert(fe5e_init_should_defer_aggro_probe(&q, "CID_005", true)); /* 2nd priority unit still hasn't moved! */
        fe5e_init_finish_active_group(&q);
        assert(fe5e_init_select_next_group(&q, false, &nr) == 1u);
        assert(fe5e_init_should_defer_aggro_probe(&q, "CID_005", false));
        assert(!fe5e_init_should_defer_aggro_probe(&q, "CID_005", true)); /* Both done -> probe now! */
    }

    /* 36. Obstacle-, Terrain-, & Shadow-Blocker-Aware Real-Time Continuous Danger Field */
    {
        static Fe5eDangerField df;

        /* 36a: 1-tile chokepoint wall at tx==5 (gap at tz==5); melee enemy at (3.5, 5.5), mov=5, reach=1.50 */
        Fe5eDangerEnemy barb = {
            .unit_ptr = 0x2001u, .wx = 3.5f, .wz = 5.5f,
            .mov = 5.0f, .min_reach = 0.0f, .max_reach = FE5E_REACH_MELEE_STD,
            .cost_fn = test_choke_wall_cb, .cost_ctx = NULL
        };

        /* Open chokepoint (no player unit blocking): enemy walks through gap & threatens (9.0, 5.5) */
        fe5e_danger_field_init(&df, 0.0f, 0.0f, 14.0f, 12.0f);
        fe5e_danger_field_add_enemy(&df, &barb, NULL, 0, true);
        assert(fe5e_danger_field_sample_move(&df, 7.5f, 5.5f) <= 0.0f); /* Walks straight through gap */
        assert(fe5e_danger_field_sample_atk(&df, 9.0f, 5.5f) <= 0.0f);  /* Reaches far side of gap */
        /* Solid wall stops enemy from cutting straight through (tx==5) to (6.5, 0.5):
         * straight-line dist is 5.83u (< 6.50u naive circle!), but wrapping through the gap costs 7.10u -> SAFE! */
        assert(fe5e_danger_field_sample_atk(&df, 6.5f, 0.5f) > 0.0f);

        /* Slide player tank/shadow into the chokepoint at (5.5, 5.5) -> real-time blocking! */
        Fe5eMoveObstacle tank[1] = {
            { .unit_ptr = 0x1001u, .wx = 5.5f, .wz = 5.5f, .is_hostile = true }
        };
        fe5e_danger_field_init(&df, 0.0f, 0.0f, 14.0f, 12.0f);
        fe5e_danger_field_add_enemy(&df, &barb, tank, 1, true);
        assert(fe5e_danger_field_sample_atk(&df, 5.5f, 5.5f) <= 0.0f);  /* Tank at choke IS still hit */
        assert(fe5e_danger_field_sample_move(&df, 6.5f, 5.5f) > 0.0f);  /* Enemy CANNOT walk past tank */
        assert(fe5e_danger_field_sample_atk(&df, 7.5f, 5.5f) > 0.0f);   /* Backliner behind tank is SAFE! */
        assert(fe5e_danger_field_sample_atk(&df, 9.0f, 5.5f) > 0.0f);

        /* 36b: Ranged Mage (max_reach=2.50) behind same chokepoint blocker CANNOT walk past tank,
         *      but CAN shoot over the tank to hit (6.5, 5.5) while (8.5, 5.5) stays safe! */
        Fe5eDangerEnemy mage = {
            .unit_ptr = 0x2002u, .wx = 3.5f, .wz = 5.5f,
            .mov = 5.0f, .min_reach = 0.0f, .max_reach = 2.50f,
            .cost_fn = test_choke_wall_cb, .cost_ctx = NULL
        };
        fe5e_danger_field_init(&df, 0.0f, 0.0f, 14.0f, 12.0f);
        fe5e_danger_field_add_enemy(&df, &mage, tank, 1, true);
        assert(fe5e_danger_field_sample_move(&df, 6.5f, 5.5f) > 0.0f);  /* Blocked from walking past */
        assert(fe5e_danger_field_sample_atk(&df, 6.5f, 5.5f) <= 0.0f);  /* Shoots OVER tank! */
        assert(fe5e_danger_field_sample_atk(&df, 8.5f, 5.5f) > 0.0f);   /* Too far beyond tank */

        /* 36c: Forest belt (2x cost across tx=4..8) cuts enemy's movement reach realistically */
        Fe5eDangerEnemy forest_e = {
            .unit_ptr = 0x2003u, .wx = 3.5f, .wz = 5.5f,
            .mov = 5.0f, .min_reach = 0.0f, .max_reach = FE5E_REACH_MELEE_STD,
            .cost_fn = test_forest_belt_cb, .cost_ctx = NULL
        };
        fe5e_danger_field_init(&df, 0.0f, 0.0f, 14.0f, 12.0f);
        fe5e_danger_field_add_enemy(&df, &forest_e, NULL, 0, true);
        assert(fe5e_danger_field_sample_atk(&df, 7.0f, 5.5f) <= 0.0f);  /* Reachable ~2.5u into forest + 1.5u melee */
        assert(fe5e_danger_field_sample_atk(&df, 9.5f, 5.5f) > 0.0f);   /* Would be hit on plain, SAFE behind forest! */

        /* 36d: Immobile 2-range-only Archer (mov=0, min=1.50, max=3.50) preserves inner melee blind spot */
        Fe5eDangerEnemy sniper = {
            .unit_ptr = 0x2004u, .wx = 5.5f, .wz = 5.5f,
            .mov = 0.0f, .min_reach = 1.50f, .max_reach = 3.50f,
            .cost_fn = NULL, .cost_ctx = NULL
        };
        fe5e_danger_field_init(&df, 0.0f, 0.0f, 14.0f, 12.0f);
        fe5e_danger_field_add_enemy(&df, &sniper, NULL, 0, true);
        assert(fe5e_danger_field_sample_atk(&df, 8.0f, 5.5f) <= 0.0f);  /* 2.5u away -> in bow range */
        assert(fe5e_danger_field_sample_atk(&df, 6.0f, 5.5f) > 0.0f);   /* 0.5u away -> melee blind spot! */
    }

    /* 37. Tier 1 Gameplay Fixes: Pair Up = Main Action, Cancelable Dash Preview,
     *     BG3 Potion/Arc Uses Overrides, & Continuous Ring-Based Aura Skills */
    {
        /* 37a. Pair Up requires Main Action (cannot execute once Action is spent, even with Bonus left) */
        assert(fe5e_actions_classify_mind(FE5E_MIND_PAIR_UP, 0u, false) == FE5E_COST_ACTION);
        Fe5eActionTable at;
        fe5e_actions_reset_all(&at);
        Fe5eUnitActionState *u = fe5e_actions_begin_turn(&at, 0x9101u, 5);
        assert(fe5e_actions_can_pay(u, FE5E_COST_ACTION));
        fe5e_actions_consume(u, FE5E_COST_ACTION, 0, 5, true, false);
        assert(!fe5e_actions_can_pay(u, FE5E_COST_ACTION)); /* Pair Up blocked */
        assert(fe5e_actions_can_pay(u, FE5E_COST_BONUS));   /* Bonus still available */

        /* 37b. Cancelable Dash Preview: preview reserves Action & adds mov_bonus, cancel restores 100% */
        fe5e_actions_reset_all(&at);
        u = fe5e_actions_begin_turn(&at, 0x9102u, 5);
        assert(fe5e_actions_effective_actions_left(u) == 1u);
        assert(fe5e_actions_begin_dash_preview(u, 0, 5));
        assert(u->dash_pending == 1u && u->dashed == 0u);
        assert(u->actions_left == 1u);                       /* Not committed yet */
        assert(fe5e_actions_effective_actions_left(u) == 0u);/* Reserved during preview */
        assert(fe5e_actions_remaining_mov(u, 5) == 10);      /* Doubled movement preview */
        assert(!fe5e_actions_can_pay(u, FE5E_COST_ACTION));
        assert(fe5e_actions_cancel_dash_preview(u));
        assert(u->dash_pending == 0u && u->dashed == 0u && u->mov_bonus == 0);
        assert(fe5e_actions_effective_actions_left(u) == 1u);/* Full Action restored! */
        assert(fe5e_actions_remaining_mov(u, 5) == 5);
        assert(fe5e_actions_can_pay(u, FE5E_COST_ACTION));

        /* Commit Dash preview on actual movement */
        assert(fe5e_actions_begin_dash_preview(u, 0, 5));
        assert(fe5e_actions_commit_dash_preview(u));
        assert(u->dash_pending == 0u && u->dashed == 1u && u->actions_left == 0u && u->mov_bonus == 5);

        /* Table-wide cancel helper clears any orphaned pending preview */
        Fe5eUnitActionState *u2 = fe5e_actions_begin_turn(&at, 0x9103u, 6);
        assert(fe5e_actions_begin_dash_preview(u2, 0, 6));
        fe5e_actions_cancel_all_pending_dashes(&at);
        assert(u2->dash_pending == 0u && u2->mov_bonus == 0 && fe5e_actions_effective_actions_left(u2) == 1u);

        /* 37c. BG3 Potion & Arc-Spell Max Uses Overrides */
        assert(fe5e_get_item_max_uses_override(152u) == 2u);  /* Vulnerary */
        assert(fe5e_get_item_max_uses_override(153u) == 1u);  /* Concoction */
        assert(fe5e_get_item_max_uses_override(154u) == 1u);  /* Elixir */
        assert(fe5e_get_item_max_uses_override(104u) == 20u); /* Arcfire */
        assert(fe5e_get_item_max_uses_override(109u) == 20u); /* Arcthunder */
        assert(fe5e_get_item_max_uses_override(114u) == 20u); /* Arcwind */
        assert(fe5e_get_item_max_uses_override(1u)   == 0u);  /* Iron Sword -> vanilla */

        /* El-tier (+1 Hit) & Arc-tier (+2 Hit / +1 Dmg) Tome Accuracy Bonuses */
        assert(fe5e_weapon_acc_bonus(102u) == 0); /* Fire */
        assert(fe5e_weapon_acc_bonus(103u) == 1); /* Elfire */
        assert(fe5e_weapon_acc_bonus(108u) == 1); /* Elthunder */
        assert(fe5e_weapon_acc_bonus(113u) == 1); /* Elwind */
        assert(fe5e_weapon_acc_bonus(104u) == 1); /* Arcfire (+1 acc +1 ench = +2 Hit) */
        assert(fe5e_weapon_acc_bonus(109u) == 1); /* Arcthunder */
        assert(fe5e_weapon_acc_bonus(114u) == 1); /* Arcwind */
        Fe5eUnitSnapshot m_fire, m_el, m_arc;
        memset(&m_fire, 0, sizeof(m_fire));
        m_fire.level = 5u; m_fire.fe_mag = 12u; m_fire.fe_skl = 8u; m_fire.class_id = 54u;
        m_fire.weapon_id = 102u; m_fire.weapon_type = 4u; m_fire.weapon_wexp = 1u; m_fire.is_magic = true;
        m_el = m_fire;  m_el.weapon_id  = 113u; m_el.weapon_wexp  = 16u; /* Elwind */
        m_arc = m_fire; m_arc.weapon_id = 114u; m_arc.weapon_wexp = 36u; /* Arcwind */
        assert(fe5e_compute_attack_bonus(&m_el)  == fe5e_compute_attack_bonus(&m_fire) + 1);
        assert(fe5e_compute_attack_bonus(&m_arc) == fe5e_compute_attack_bonus(&m_fire) + 2);

        /* 37d. Continuous Ring-Based Aura Skills (Solidarity/Charm/Demoiselle/Hex/Anathema/Tantivy/Focus) */
        Fe5eRingAuraUnit robin_ally = {
            .unit_ptr = 0xA001u, .faction = 0u, .wx = 5.0f, .wz = 5.0f,
            .skills = { FE5E_SKILL_SOLIDARITY, 0u, 0u, 0u, 0u }
        };
        /* Chrom stands diagonally at (5.9, 5.9) -> dist = 1.27u <= 1.50u adjacent ring! */
        Fe5eRingAuraUnit chrom_diag = {
            .unit_ptr = 0xA002u, .faction = 0u, .wx = 5.9f, .wz = 5.9f,
            .skills = { FE5E_SKILL_CHARM, 0u, 0u, 0u, 0u }
        };
        /* Maribelle stands at (7.5, 6.5) -> dist from Chrom = 1.71u <= 3.50u (Demoiselle!) */
        Fe5eRingAuraUnit maribelle = {
            .unit_ptr = 0xA003u, .faction = 0u, .wx = 7.5f, .wz = 6.5f,
            .skills = { FE5E_SKILL_DEMOISELLE, 0u, 0u, 0u, 0u }
        };
        /* Dark Mage enemy at (6.8, 6.8) -> dist from Chrom = 1.27u <= 1.50u (Hex + Anathema!) */
        Fe5eRingAuraUnit dark_mage = {
            .unit_ptr = 0xA004u, .faction = 1u, .wx = 6.8f, .wz = 6.8f,
            .skills = { FE5E_SKILL_HEX, FE5E_SKILL_ANATHEMA, 0u, 0u, 0u }
        };
        Fe5eRingAuraUnit all_units[4] = { robin_ally, chrom_diag, maribelle, dark_mage };

        Fe5eRingAuraBonuses cb = fe5e_compute_ring_auras(&chrom_diag, all_units, 4);
        assert(cb.has_solidarity && cb.has_demoiselle && cb.has_hex && cb.has_anathema);
        assert(!cb.has_charm); /* Self Charm does not buff self */
        assert(cb.crit_bonus == 1u);
        assert(cb.ac_mod == (1 + 1 - 2 - 1)); /* Solidarity(+1) + Demoiselle(+1) - Hex(2) - Anathema(1) = -1 */

        /* Move Robin just outside 1.50u ring (dist = 1.60u) -> Solidarity drops immediately */
        Fe5eRingAuraUnit robin_far = robin_ally;
        robin_far.wx = 5.9f - 1.60f;
        robin_far.wz = 5.9f;
        Fe5eRingAuraUnit far_units[2] = { robin_far, chrom_diag };
        Fe5eRingAuraBonuses cb_far = fe5e_compute_ring_auras(&chrom_diag, far_units, 2);
        assert(!cb_far.has_solidarity && cb_far.crit_bonus == 0u && cb_far.ac_mod == 0);

        /* Lone-wolf Tantivy + Focus: active with no ally within 3.50u, suppressed when ally enters 3.50u */
        Fe5eRingAuraUnit lone_wyvern = {
            .unit_ptr = 0xA010u, .faction = 0u, .wx = 10.0f, .wz = 10.0f,
            .skills = { FE5E_SKILL_TANTIVY, FE5E_SKILL_FOCUS, 0u, 0u, 0u }
        };
        Fe5eRingAuraUnit far_ally = {
            .unit_ptr = 0xA011u, .faction = 0u, .wx = 14.0f, .wz = 10.0f, /* 4.0u > 3.50u */
            .skills = { 0u, 0u, 0u, 0u, 0u }
        };
        Fe5eRingAuraUnit solo_arr[2] = { lone_wyvern, far_ally };
        Fe5eRingAuraBonuses sb = fe5e_compute_ring_auras(&lone_wyvern, solo_arr, 2);
        assert(sb.has_tantivy && sb.has_focus && sb.atk_mod == 1 && sb.ac_mod == 1 && sb.crit_bonus == 1u);

        far_ally.wx = 13.0f; /* 3.0u <= 3.50u -> suppresses Tantivy & Focus */
        solo_arr[1] = far_ally;
        Fe5eRingAuraBonuses sb2 = fe5e_compute_ring_auras(&lone_wyvern, solo_arr, 2);
        assert(!sb2.has_tantivy && !sb2.has_focus && sb2.atk_mod == 0 && sb2.ac_mod == 0 && sb2.crit_bonus == 0u);

        /* Integration with 5e combat formulas (Atk, AC, Crit threshold) */
        Fe5eUnitSnapshot s_base;
        memset(&s_base, 0, sizeof(s_base));
        s_base.level = 5u; s_base.fe_str = 10u; s_base.fe_skl = 8u; s_base.fe_spd = 8u;
        s_base.fe_def = 8u; s_base.class_id = 1u; s_base.weapon_id = 1u; s_base.weapon_might = 5u;
        Fe5eUnitSnapshot s_buff = s_base;
        s_buff.aura_atk_mod = 1;
        s_buff.aura_ac_mod  = 2;
        s_buff.aura_crit_bonus = 1u;
        assert(fe5e_compute_attack_bonus(&s_buff) == fe5e_compute_attack_bonus(&s_base) + 1);
        assert(fe5e_compute_ac(&s_buff) == fe5e_compute_ac(&s_base) + 2);
        assert(fe5e_effective_crit_threshold(&s_buff) == fe5e_effective_crit_threshold(&s_base) - 1u);
    }

    /* 38. Bounded 5e Forging (Mt +0..+3 Dmg, Hit +0..+2 Hit/DC, Crit -0..-2 floor 17-20) */
    {
        assert(fe5e_forge_dmg_bonus(0) == 0);
        assert(fe5e_forge_dmg_bonus(3) == 3);
        assert(fe5e_forge_dmg_bonus(5) == 3); /* Clamped at FE5E_FORGE_MAX_MT_PIPS */
        assert(fe5e_forge_hit_bonus(0) == 0);
        assert(fe5e_forge_hit_bonus(2) == 2);
        assert(fe5e_forge_hit_bonus(5) == 2); /* Clamped at FE5E_FORGE_MAX_HIT_PIPS */
        assert(fe5e_forge_crit_bonus(0) == 0);
        assert(fe5e_forge_crit_bonus(2) == 2);
        assert(fe5e_forge_crit_bonus(5) == 2); /* Clamped at FE5E_FORGE_MAX_CRIT_PIPS */

        Fe5eUnitSnapshot rapier_base;
        memset(&rapier_base, 0, sizeof(rapier_base));
        rapier_base.level = 5u; rapier_base.fe_str = 14u; rapier_base.fe_skl = 12u; rapier_base.fe_spd = 14u;
        rapier_base.class_id = 1u; rapier_base.weapon_id = 10u; /* Rapier: 1d8 Piercing, Finesse */
        rapier_base.weapon_wexp = 1u; rapier_base.weapon_might = 5u;

        Fe5eUnitSnapshot rapier_forged = rapier_base;
        rapier_forged.forge_mt_pips   = 2u; /* +2 Dmg */
        rapier_forged.forge_hit_pips  = 1u; /* +1 Hit */
        rapier_forged.forge_crit_pips = 1u; /* 19-20 Crit */

        Fe5eDamageProfile dp_b = fe5e_compute_damage_profile(&rapier_base, NULL);
        Fe5eDamageProfile dp_f = fe5e_compute_damage_profile(&rapier_forged, NULL);
        assert(dp_f.base_dice.count == 1u && dp_f.base_dice.sides == 8u);
        assert(dp_f.base_dice.bonus == dp_b.base_dice.bonus + 2);
        assert(fe5e_compute_attack_bonus(&rapier_forged) == fe5e_compute_attack_bonus(&rapier_base) + 1);
        assert(fe5e_effective_crit_threshold(&rapier_forged) == 19u);

        /* Killer weapon (19-20) + 2 Crit forge pips floors at 17-20 */
        Fe5eUnitSnapshot killer_forged = rapier_base;
        killer_forged.weapon_id = 8u; /* Killing Edge: 19-20 */
        killer_forged.forge_crit_pips = 5u; /* Clamped to -2 -> 17-20 */
        assert(fe5e_effective_crit_threshold(&killer_forged) == 17u);

        /* Save Spell (Arcfire): Hit forge boosts Save DC (+2 max), Mt forge boosts damage (+3 max) */
        Fe5eUnitSnapshot mage_base;
        memset(&mage_base, 0, sizeof(mage_base));
        mage_base.level = 5u; mage_base.fe_mag = 14u; mage_base.is_magic = true;
        mage_base.weapon_id = 104u; /* Arcfire (DEX Save) */
        mage_base.weapon_wexp = 36u; mage_base.weapon_might = 8u;
        Fe5eUnitSnapshot mage_forged = mage_base;
        mage_forged.forge_mt_pips  = 3u;
        mage_forged.forge_hit_pips = 2u;
        assert(fe5e_compute_spell_save_dc(&mage_forged) == fe5e_compute_spell_save_dc(&mage_base) + 2);
        assert(fe5e_compute_damage_profile(&mage_forged, NULL).base_dice.bonus ==
               fe5e_compute_damage_profile(&mage_base, NULL).base_dice.bonus + 3);
    }

    /* 39. Additive Dash movement pool + Pair Up Main Action classification */
    {
        assert(fe5e_actions_classify_mind(FE5E_MIND_PAIR_UP, 0u, true) == FE5E_COST_ACTION);

        /* Case A: base 6 units (9.0m), move 2 units -> 4 left; Dash adds +6 -> 10 left! */
        Fe5eActionTable dt;
        fe5e_actions_reset_all(&dt);
        Fe5eUnitActionState *ds = fe5e_actions_get_or_init(&dt, 0x1000u, 6);
        assert(ds != NULL);
        fe5e_actions_spend_mov_f(ds, 2.0f, 6);
        assert(fabsf(fe5e_actions_remaining_mov_f(ds, 6) - 4.0f) < 0.01f);
        assert(fe5e_actions_begin_dash_preview(ds, 0, 6));
        assert(fabsf(fe5e_actions_remaining_mov_f(ds, 6) - 10.0f) < 0.01f);
        /* Canceling restores exact 4.0 left */
        assert(fe5e_actions_cancel_dash_preview(ds));
        assert(fabsf(fe5e_actions_remaining_mov_f(ds, 6) - 4.0f) < 0.01f);

        /* Case B: move ENTIRE base 6 units (0 left), then Dash -> gets full +6 units from there! */
        fe5e_actions_spend_mov_f(ds, 4.0f, 6);
        assert(fabsf(fe5e_actions_remaining_mov_f(ds, 6) - 0.0f) < 0.01f);
        assert(fe5e_actions_begin_dash_preview(ds, 0, 6));
        assert(fabsf(fe5e_actions_remaining_mov_f(ds, 6) - 6.0f) < 0.01f);
        assert(fe5e_actions_commit_dash_preview(ds));
        assert(ds->actions_left == 0u && ds->dashed == 1u);
        assert(fabsf(fe5e_actions_remaining_mov_f(ds, 6) - 6.0f) < 0.01f);
    }

    /* 40. 25 5e Combat Passive Skills (Gamble, Faires, Breakers, Rhythm, Burn, Outdoor/Indoor, Patience/Prescience, Underdog, Zeal/Wrath) */
    {
        /* Gamble: -2 Attack Roll, +1d6 Damage (doubled to +2d6 on Crit) */
        Fe5ePassiveSkillContext sc;
        memset(&sc, 0, sizeof(sc));
        sc.skills[0]    = FE5E_SKILL_GAMBLE;
        sc.skills[1]    = FE5E_SKILL_AXEFAIRE;
        sc.weapon_type  = 2u; /* Axe */
        sc.indoor_state = 0;
        Fe5ePassiveSkillBonuses sb = fe5e_compute_passive_skills(&sc);
        assert(sb.atk_mod == -2);
        assert(sb.dmg_mod == 2);
        assert(sb.dmg_dice_count == 1u && sb.dmg_dice_sides == 6u);

        Fe5eUnitSnapshot fighter;
        memset(&fighter, 0, sizeof(fighter));
        fighter.level = 5u; fighter.fe_str = 12u; fighter.fe_skl = 9u;
        fighter.weapon_id = 38u; /* Iron Axe: 1d10 */
        fighter.weapon_type = 2u; fighter.weapon_might = 8u; fighter.weapon_wexp = 16u;
        Fe5eDamageProfile dp_base = fe5e_compute_damage_profile(&fighter, NULL);
        int32_t atk_base = fe5e_compute_attack_bonus(&fighter);

        fighter.skill_atk_mod        = sb.atk_mod;
        fighter.skill_dmg_mod        = sb.dmg_mod;
        fighter.skill_dmg_dice_count = sb.dmg_dice_count;
        fighter.skill_dmg_dice_sides = sb.dmg_dice_sides;
        Fe5eDamageProfile dp_sk = fe5e_compute_damage_profile(&fighter, NULL);
        assert(fe5e_compute_attack_bonus(&fighter) == atk_base - 2);
        assert(dp_sk.skill_dice_count == 1u && dp_sk.skill_dice_sides == 6u);
        assert(dp_sk.min_dmg == dp_base.min_dmg + 1 + 2);  /* +1 min d6 +2 Axefaire */
        assert(dp_sk.max_dmg == dp_base.max_dmg + 6 + 2);  /* +6 max d6 +2 Axefaire */
        /* Verify Gamble crit rolls 2d6 extra (min dmg on crit >= 2 base + 2 gamble + bonus) */
        Fe5eRng grng; fe5e_rng_seed(&grng, 424242u);
        int32_t max_crit_seen = 0;
        for (int i = 0; i < 400; ++i) {
            int32_t c = fe5e_roll_damage_profile(&grng, &dp_sk, true);
            if (c > max_crit_seen) max_crit_seen = c;
            assert(c >= 2 + 2 + dp_sk.base_dice.bonus);
        }
        assert(max_crit_seen > dp_sk.max_dmg); /* Crit exceeded non-crit max thanks to doubled dice */

        /* Breakers: Advantage vs matched weapon, Disadvantage from foe's Breaker, strict cancel when both apply */
        memset(&sc, 0, sizeof(sc));
        sc.skills[0]       = FE5E_SKILL_SWORDBREAKER;
        sc.weapon_type     = 2u; /* Axe */
        sc.has_foe         = true;
        sc.foe_weapon_type = 0u; /* Foe wields Sword */
        sb = fe5e_compute_passive_skills(&sc);
        assert(sb.adv_breaker && !sb.dis_breaker);

        sc.foe_skills[0]   = FE5E_SKILL_AXEBREAKER; /* Foe breaks our Axe too! */
        sb = fe5e_compute_passive_skills(&sc);
        assert(sb.adv_breaker && sb.dis_breaker);

        Fe5eUnitSnapshot a_br = fighter, d_br = fighter;
        a_br.skill_adv_breaker = true;  a_br.skill_dis_breaker = false;
        Fe5eMatchupModifiers mm = fe5e_compute_matchup_modifiers(&a_br, &d_br, true, FE5E_WT_OFF, 0);
        assert(mm.mode == FE5E_ROLL_ADVANTAGE && mm.breaker_adv && !mm.breaker_dis);
        a_br.skill_dis_breaker = true;
        mm = fe5e_compute_matchup_modifiers(&a_br, &d_br, true, FE5E_WT_OFF, 0);
        assert(mm.mode == FE5E_ROLL_NORMAL && mm.canceled && mm.breaker_adv && mm.breaker_dis);

        /* Outdoor/Indoor, Hit+20, Avoid+10, Patience/Prescience, Underdog, Rhythm, Burn, Lucky 7, Zeal, Wrath */
        memset(&sc, 0, sizeof(sc));
        sc.skills[0]     = FE5E_SKILL_HIT_PLUS_20;
        sc.skills[1]     = FE5E_SKILL_AVOID_PLUS_10;
        sc.skills[2]     = FE5E_SKILL_OUTDOOR_FGTR;
        sc.skills[3]     = FE5E_SKILL_PRESCIENCE;
        sc.skills[4]     = FE5E_SKILL_UNDERDOG;
        sc.indoor_state  = 0; /* Outdoor */
        sc.in_combat     = true;
        sc.is_initiating = true;
        sc.has_foe       = true;
        sc.eff_level     = 5u;
        sc.foe_eff_level = 10u;
        sb = fe5e_compute_passive_skills(&sc);
        assert(sb.atk_mod == 2 + 1 + 1 + 1); /* Hit+20, Outdoor, Prescience, Underdog = +5 */
        assert(sb.ac_mod  == 1 + 1 + 1 + 1); /* Avoid+10, Outdoor, Prescience, Underdog = +4 */

        /* Indoor + Patience when defending */
        sc.skills[2]     = FE5E_SKILL_INDOOR_FGTR;
        sc.skills[3]     = FE5E_SKILL_PATIENCE;
        sc.indoor_state  = 1;
        sc.is_initiating = false;
        sc.eff_level     = 12u; /* Higher than foe -> no Underdog */
        sb = fe5e_compute_passive_skills(&sc);
        assert(sb.atk_mod == 2 + 1 + 1); /* Hit+20, Indoor, Patience = +4 */
        assert(sb.ac_mod  == 1 + 1 + 1); /* Avoid+10, Indoor, Patience = +3 */

        /* Round-based: Odd/Even Rhythm, Lucky Seven, Quick/Slow Burn */
        memset(&sc, 0, sizeof(sc));
        sc.skills[0] = FE5E_SKILL_ODD_RHYTHM;
        sc.skills[1] = FE5E_SKILL_EVEN_RHYTHM;
        sc.skills[2] = FE5E_SKILL_LUCKY_SEVEN;
        sc.skills[3] = FE5E_SKILL_QUICK_BURN;
        sc.skills[4] = FE5E_SKILL_SLOW_BURN;
        sc.round = 1u; /* Odd (+1) + Lucky7 (+2) + QuickBurn (+2) = +5 */
        sb = fe5e_compute_passive_skills(&sc);
        assert(sb.atk_mod == 5 && sb.ac_mod == 5);
        sc.round = 6u; /* Even (+1) + Lucky7 (+2) + QuickBurn (+1) + SlowBurn (+1) = +5 */
        sb = fe5e_compute_passive_skills(&sc);
        assert(sb.atk_mod == 5 && sb.ac_mod == 5);
        sc.round = 9u; /* Odd (+1) + SlowBurn (+2) = +3 */
        sb = fe5e_compute_passive_skills(&sc);
        assert(sb.atk_mod == 3 && sb.ac_mod == 3);

        /* Zeal + Wrath (HP <= 50%) */
        memset(&sc, 0, sizeof(sc));
        sc.skills[0]  = FE5E_SKILL_ZEAL;
        sc.skills[1]  = FE5E_SKILL_WRATH;
        sc.hp_current = 11u; sc.hp_max = 20u; /* >50% -> Zeal only (+1) */
        sb = fe5e_compute_passive_skills(&sc);
        assert(sb.crit_bonus == 1u);
        sc.hp_current = 10u; /* <=50% -> Zeal + Wrath (+2) */
        sb = fe5e_compute_passive_skills(&sc);
        assert(sb.crit_bonus == 2u);
        Fe5eUnitSnapshot crit_u = fighter;
        crit_u.skill_crit_bonus = sb.crit_bonus;
        assert(fe5e_effective_crit_threshold(&crit_u) == 18u);
    }

    /* Pair-Up Switch Movement Cap Regression (Chrom 6 Mov -> Frederick 7 Mov must never grant free Mov!) */
    {
        Fe5eActionTable at;
        fe5e_actions_reset_all(&at);
        Fe5eUnitActionState *chrom = fe5e_actions_begin_turn_ex(&at, 0xC001u, 6, 1u);
        fe5e_actions_spend_mov_f(chrom, 2.0f, 6); /* 4.0u remaining */
        assert(fabsf(fe5e_actions_remaining_mov_f(chrom, 6) - 4.0f) < 1e-4f);

        /* Switching to higher-Mov Frederick (7 Mov) after moving caps remaining Mov to <= 4.0u */
        fe5e_actions_transfer_switch_ex(&at, 0xC001u, 0xF001u, 7, 2u);
        const Fe5eUnitActionState *fred = fe5e_actions_find_const(&at, 0xF001u);
        assert(fred != NULL);
        assert(fe5e_actions_find_const(&at, 0xC001u) == NULL);
        assert(fabsf(fe5e_actions_remaining_mov_f(fred, 7) - 4.0f) < 1e-4f);

        /* Switching BEFORE moving still grants the new lead their full movement */
        fe5e_actions_reset_all(&at);
        fe5e_actions_begin_turn_ex(&at, 0xC001u, 6, 1u);
        fe5e_actions_transfer_switch_ex(&at, 0xC001u, 0xF001u, 7, 2u);
        fred = fe5e_actions_find_const(&at, 0xF001u);
        assert(fred != NULL && fabsf(fe5e_actions_remaining_mov_f(fred, 7) - 7.0f) < 1e-4f);
    }

    /* 5e Mount-Up Pair Up (Lead Cost Choice + Same-Turn Switch Lock) & Switch Pending Bonus Action */
    {
        Fe5eActionTable at;
        fe5e_actions_reset_all(&at);

        /* 1. Fresh Lead Chrom (paired Mov 6 = 9.0m) can pay either -50% Mov OR Bonus Action */
        Fe5eUnitActionState *chrom = fe5e_actions_begin_turn_ex(&at, 0xC100u, 6, 1u);
        assert(fe5e_actions_lead_can_pay_pairup(chrom, 6, FE5E_PAIRUP_COST_HALF_MOV, false));
        assert(fe5e_actions_lead_can_pay_pairup(chrom, 6, FE5E_PAIRUP_COST_BONUS, false));
        assert(fe5e_actions_apply_pairup_lead_cost(chrom, 6, FE5E_PAIRUP_COST_HALF_MOV, false) == FE5E_PAIRUP_COST_HALF_MOV);
        assert(chrom->actions_left == 1u);        /* Lead keeps Main Action! */
        assert(chrom->bonus_actions_left == 1u);  /* Kept Bonus Action! */
        assert(fabsf(fe5e_actions_remaining_mov_f(chrom, 6) - 3.0f) < 1e-4f); /* Paid 3.0u = 4.5m */
        assert(chrom->paired_this_turn == 1u);
        assert(!fe5e_actions_can_switch(chrom));  /* Switch locked on initial Pair-Up turn! */

        /* 2. Lead choosing Bonus Action keeps full movement & Main Action, still locks Switch */
        Fe5eUnitActionState *robin = fe5e_actions_begin_turn_ex(&at, 0xC200u, 6, 1u);
        assert(fe5e_actions_apply_pairup_lead_cost(robin, 6, FE5E_PAIRUP_COST_BONUS, false) == FE5E_PAIRUP_COST_BONUS);
        assert(robin->actions_left == 1u && robin->bonus_actions_left == 0u);
        assert(fabsf(fe5e_actions_remaining_mov_f(robin, 6) - 6.0f) < 1e-4f);
        assert(!fe5e_actions_can_switch(robin));

        /* 3. Partially moved Lead (<50% Mov left, 1 BNS left) cannot pay -50% Mov, must pay BNS */
        Fe5eUnitActionState *sully = fe5e_actions_begin_turn_ex(&at, 0xC300u, 6, 1u);
        fe5e_actions_spend_mov_f(sully, 4.0f, 6); /* Only 2.0u (< 3.0u) remaining */
        assert(!fe5e_actions_lead_can_pay_pairup(sully, 6, FE5E_PAIRUP_COST_HALF_MOV, false));
        assert(fe5e_actions_lead_can_pay_pairup(sully, 6, FE5E_PAIRUP_COST_BONUS, false));
        /* Requesting HALF_MOV automatically falls back to BONUS so Lead cannot dodge the cost! */
        assert(fe5e_actions_apply_pairup_lead_cost(sully, 6, FE5E_PAIRUP_COST_HALF_MOV, false) == FE5E_PAIRUP_COST_BONUS);
        assert(sully->bonus_actions_left == 0u && sully->actions_left == 1u);

        /* 4. Pending Bonus Action on Switch: reserves BNS, refunds on Switch-back, commits on Main Action! */
        Fe5eUnitActionState *lead = fe5e_actions_begin_turn_ex(&at, 0xD100u, 6, 1u);
        assert(fe5e_actions_can_switch(lead));
        assert(fe5e_actions_effective_bonus_left(lead) == 1u);

        /* Switch Lead (0xD100) -> Partner (0xD200): BNS is temporarily reserved (0 effective BNS) */
        fe5e_actions_transfer_switch_ex(&at, 0xD100u, 0xD200u, 7, 2u);
        Fe5eUnitActionState *part = fe5e_actions_find(&at, 0xD200u);
        assert(part != NULL && part->switch_bns_pending == 1u && part->switch_orig_lead == 0xD100u);
        assert(part->bonus_actions_left == 1u);              /* Not permanently spent yet */
        assert(fe5e_actions_effective_bonus_left(part) == 0u); /* Blocks Item/Rally/Physic while switched! */
        assert(!fe5e_actions_can_pay(part, FE5E_COST_BONUS));
        assert(fe5e_actions_can_switch(part));                /* Still allowed to Switch BACK! */

        /* Switch BACK to 0xD100 -> pending BNS clears and BNS is fully refunded! */
        fe5e_actions_transfer_switch_ex(&at, 0xD200u, 0xD100u, 6, 1u);
        lead = fe5e_actions_find(&at, 0xD100u);
        assert(lead != NULL && lead->switch_bns_pending == 0u && lead->bonus_actions_left == 1u);
        assert(fe5e_actions_effective_bonus_left(lead) == 1u);
        assert(fe5e_actions_can_pay(lead, FE5E_COST_BONUS));

        /* Switch to 0xD200 again, then Attack (Main Action) -> BNS permanently committed (0)! */
        fe5e_actions_transfer_switch_ex(&at, 0xD100u, 0xD200u, 7, 2u);
        part = fe5e_actions_find(&at, 0xD200u);
        assert(part != NULL && part->switch_bns_pending == 1u);
        fe5e_actions_consume(part, FE5E_COST_ACTION, 0, 7, false, true);
        assert(part->switch_bns_pending == 0u && part->bonus_actions_left == 0u);
        assert(!fe5e_actions_can_switch(part)); /* Out of BNS -> cannot Switch again! */
    }

    /* BG3 Downed State, Death Saving Throws, Help Revive, Proxy Heal, TPK & Unconscious Advantage */
    {
        fe5e_downed_reset_map();
        assert(fe5e_downed_count() == 0u);
        assert(!fe5e_downed_is_downed(0xA001u));

        /* 1. Lethal clamping: Blue Player (fac 0) clamps to 1 HP proxy; Enemy (fac 1) & Ally (fac 2) do NOT! */
        int32_t clamped = 99;
        assert(!fe5e_downed_should_clamp_lethal(true, 1u, 0xE001u, 10, 14, &clamped)); /* Enemy dies immediately */
        assert(!fe5e_downed_should_clamp_lethal(true, 2u, 0xB001u, 10, 14, &clamped)); /* Green Ally dies immediately */
        assert(!fe5e_downed_should_clamp_lethal(false, 0u, 0xA001u, 10, 14, &clamped)); /* Disabled */
        assert(!fe5e_downed_should_clamp_lethal(true, 0u, 0xA001u, 10, 9, &clamped));  /* Non-lethal */
        assert(fe5e_downed_should_clamp_lethal(true, 0u, 0xA001u, 10, 14, &clamped));
        assert(clamped == 9); /* 10 - 9 = 1 HP proxy! */
        /* Upright unit already at 1 HP taking lethal dmg clamps to 0 dmg -> lands on 1 HP proxy! */
        assert(fe5e_downed_should_clamp_lethal(true, 0u, 0xA001u, 1, 7, &clamped));
        assert(clamped == 0);

        /* Enter Downed -> subsequent hit is Coup-de-Grace (NOT clamped!) */
        assert(fe5e_downed_enter(0xA001u));
        assert(fe5e_downed_is_downed(0xA001u));
        assert(fe5e_downed_count() == 1u);
        assert(!fe5e_downed_should_clamp_lethal(true, 0u, 0xA001u, 1, 5, &clamped));

        /* 2. Heal Staff proxy adjustment: Downed (1 HP proxy) receiving 8 HP heal adds 7 -> lands at 8 HP! */
        assert(fe5e_downed_adjust_heal_amount(0xA001u, 8) == 7);
        assert(fe5e_downed_adjust_heal_amount(0xA001u, 1) == 0);
        assert(fe5e_downed_adjust_heal_amount(0xA002u, 8) == 8); /* Upright unit unchanged */

        /* 3. Coup-de-Grace against Downed target: ignores WT disadvantage & Heavy Armor AC, auto-hits & auto-crits >= 1 dmg */
        Fe5eUnitSnapshot atk_u, def_u;
        memset(&atk_u, 0, sizeof(atk_u));
        memset(&def_u, 0, sizeof(def_u));
        atk_u.weapon_type = 0u; /* Sword */
        atk_u.weapon_might = 5u;
        atk_u.fe_str = 10u;
        def_u.weapon_type = 1u; /* Lance (normally WT Disadvantage for Sword!) */
        def_u.class_id    = 20u; /* Great Knight / Heavy Armor */
        def_u.fe_def      = 25u; /* High AC */
        def_u.is_downed   = true;
        Fe5eMatchupModifiers dmods = fe5e_compute_matchup_modifiers(&atk_u, &def_u, true, FE5E_WT_ADV_DIS, 0);
        assert(dmods.downed_adv);
        assert(dmods.wt_dir == 0);
        assert(!dmods.canceled);
        assert(dmods.mode == FE5E_ROLL_ADVANTAGE);
        Fe5eRng crng;
        fe5e_rng_seed(&crng, 777u);
        Fe5eAttackResult coup = fe5e_resolve_attack_with_mods(&crng, &atk_u, &def_u, &dmods, 20u, 1u);
        assert(coup.is_hit && coup.is_crit && !coup.is_fumble && coup.damage >= 1);

        /* 4. Deterministic Death Saving Throws: 3 Successes -> Stabilized */
        Fe5eRng drng;
        fe5e_rng_seed(&drng, 12345u);
        assert(fe5e_downed_needs_save_this_round(0xA001u, 1u));
        Fe5eDeathSaveResult r1 = fe5e_downed_roll_save(&drng, 0xA001u, 10u, 1u);
        assert(r1.outcome == FE5E_DSAVE_SUCCESS && r1.successes == 1u && r1.failures == 0u);
        assert(!fe5e_downed_needs_save_this_round(0xA001u, 1u)); /* Already rolled in Round 1! */
        Fe5eDeathSaveResult r2 = fe5e_downed_roll_save(&drng, 0xA001u, 15u, 2u);
        assert(r2.outcome == FE5E_DSAVE_SUCCESS && r2.successes == 2u);
        Fe5eDeathSaveResult r3 = fe5e_downed_roll_save(&drng, 0xA001u, 19u, 3u);
        assert(r3.outcome == FE5E_DSAVE_STABILIZED && r3.successes == 3u);
        assert(fe5e_downed_is_downed(0xA001u) && fe5e_downed_is_stabilized(0xA001u));
        assert(!fe5e_downed_needs_save_this_round(0xA001u, 4u)); /* Stabilized stops rolling! */

        /* 5. Nat 20 -> instant revive at 1 HP & clears Downed */
        assert(fe5e_downed_enter(0xA002u));
        Fe5eDeathSaveResult r20 = fe5e_downed_roll_save(&drng, 0xA002u, 20u, 1u);
        assert(r20.outcome == FE5E_DSAVE_NAT20_UP);
        assert(!fe5e_downed_is_downed(0xA002u));

        /* 6. Nat 1 (+2 failures) + Fail (+1 failure) -> Permanent Death */
        assert(fe5e_downed_enter(0xA003u));
        Fe5eDeathSaveResult rn1 = fe5e_downed_roll_save(&drng, 0xA003u, 1u, 1u);
        assert(rn1.outcome == FE5E_DSAVE_CRIT_FAIL && rn1.failures == 2u);
        assert(fe5e_downed_is_downed(0xA003u));
        Fe5eDeathSaveResult rdead = fe5e_downed_roll_save(&drng, 0xA003u, 5u, 2u);
        assert(rdead.outcome == FE5E_DSAVE_DEAD && rdead.failures == 3u);
        assert(!fe5e_downed_is_downed(0xA003u));

        /* 7. TPK Check: true only when ALL living Player units are Downed */
        uint32_t party[2] = { 0xA001u, 0xA004u };
        assert(!fe5e_downed_check_tpk(party, 2u)); /* 0xA004 is still upright */
        assert(fe5e_downed_enter(0xA004u));
        assert(fe5e_downed_check_tpk(party, 2u));  /* Both Downed -> TPK! */

        /* 8. Help Action + revived_bonus_only persists across round reset and zeros Main Action! */
        assert(fe5e_actions_classify_mind(FE5E_MIND_HELP, 0u, false) == FE5E_COST_ACTION);
        Fe5eActionTable at;
        fe5e_actions_reset_all(&at);
        Fe5eUnitActionState *helper = fe5e_actions_begin_turn_ex(&at, 0xA005u, 6, 1u);
        assert(fe5e_actions_apply_help(helper, 0, 6));
        assert(helper->actions_left == 0u && helper->bonus_actions_left == 1u);

        fe5e_downed_clear(0xA004u);
        fe5e_downed_mark_revived_bonus_only(0xA004u);
        assert(fe5e_downed_has_revived_bonus_only(0xA004u));
        fe5e_actions_reset_all(&at); /* Simulate new round reset! */
        Fe5eUnitActionState *revived = fe5e_actions_begin_turn_ex(&at, 0xA004u, 6, 2u); /* Even Master Class! */
        assert(fe5e_downed_consume_revived_bonus_only(0xA004u));
        fe5e_actions_apply_revived_bonus_only(revived);
        assert(revived->actions_left == 0u && revived->bonus_actions_left == 1u);
        assert(!fe5e_downed_has_revived_bonus_only(0xA004u)); /* Consumed once! */

        /* 9. Tactical AI mode prefers upright target over closer Downed target */
        Fe5eAiUnitContext aic;
        memset(&aic, 0, sizeof(aic));
        aic.unit_ptr       = 0xE100u;
        aic.faction        = 1u;
        aic.personality    = FE5E_AI_PERS_VANGUARD;
        aic.actions_left   = 1;
        aic.start_wx       = 5.5f;
        aic.start_wz       = 5.5f;
        aic.mov_budget     = 6.0f;
        aic.hp             = 20;
        aic.max_hp         = 20;
        aic.min_x = 0.0f; aic.min_z = 0.0f; aic.max_x = 16.0f; aic.max_z = 16.0f;
        aic.num_weapons    = 1;
        aic.weapons[0].slot = 0; aic.weapons[0].min_range = 1; aic.weapons[0].max_range = 1; aic.weapons[0].power_hint = 10;
        aic.num_targets    = 2;
        aic.targets[0].unit_ptr = 0xA001u; aic.targets[0].wx = 6.5f; aic.targets[0].wz = 5.5f;
        aic.targets[0].hp = 1; aic.targets[0].max_hp = 20; aic.targets[0].is_downed = true;
        aic.targets[0].weapon_score[0] = 80.0f;
        aic.targets[1].unit_ptr = 0xA005u; aic.targets[1].wx = 8.5f; aic.targets[1].wz = 5.5f;
        aic.targets[1].hp = 20; aic.targets[1].max_hp = 20; aic.targets[1].is_downed = false;
        aic.targets[1].weapon_score[0] = 20.0f;

        Fe5eAiPlan plan_tact, plan_ruth;
        aic.downed_ai_mode = FE5E_DOWNED_AI_TACTICAL;
        assert(fe5e_ai_plan_continuous_turn(&aic, &plan_tact));
        assert(plan_tact.target_ptr == 0xA005u); /* Prefers upright threat! */

        aic.downed_ai_mode = FE5E_DOWNED_AI_RUTHLESS;
        assert(fe5e_ai_plan_continuous_turn(&aic, &plan_ruth));
        assert(plan_ruth.target_ptr == 0xA001u); /* Finishes Downed target! */

        fe5e_downed_reset_map();
    }

    /* 43. 2x Support Progression Thresholds & Support Menu Progress Bar Math */
    {
        /* Exact 2.0x points needed per rank while preserving Awakening's +1 conversation watch step */
        /* Fast (2/5/9/14 -> needs 1/2/3/4) => doubled (3/8/15/24 -> needs 2/4/6/8) */
        assert(fe5e_double_support_threshold(2,  0) == 3);
        assert(fe5e_double_support_threshold(5,  1) == 8);
        assert(fe5e_double_support_threshold(9,  2) == 15);
        assert(fe5e_double_support_threshold(14, 3) == 24);
        /* Normal (3/7/12/18 -> needs 2/3/4/5) => doubled (5/12/21/32 -> needs 4/6/8/10) */
        assert(fe5e_double_support_threshold(3,  0) == 5);
        assert(fe5e_double_support_threshold(7,  1) == 12);
        assert(fe5e_double_support_threshold(12, 2) == 21);
        assert(fe5e_double_support_threshold(18, 3) == 32);
        /* Slow (4/9/15/22 -> needs 3/4/5/6) => doubled (7/16/27/40 -> needs 6/8/10/12) */
        assert(fe5e_double_support_threshold(4,  0) == 7);
        assert(fe5e_double_support_threshold(9,  1) == 16);
        assert(fe5e_double_support_threshold(15, 2) == 27);
        assert(fe5e_double_support_threshold(22, 3) == 40);
        /* Sentinels preserved strictly (0 stays 0, 99 unavailable stays 99, story-ready 1 stays 1) */
        assert(fe5e_double_support_threshold(0,  0) == 0);
        assert(fe5e_double_support_threshold(1,  0) == 1);
        assert(fe5e_double_support_threshold(99, 3) == 99);

        /* Progress bar math on doubled Normal pair (C=5, B=12, A=21, S=32) */
        const uint8_t norm_thr[4] = { 5, 12, 21, 32 };
        int cr = 0, mr = 0, num = 0, den = 0;
        bool ready = false;
        /* 0 pts -> Rank 0/4, 0/4 toward C, not ready */
        assert(fe5e_support_bar_progress(0, norm_thr, &cr, &mr, &num, &den, &ready));
        assert(cr == 0 && mr == 4 && num == 0 && den == 4 && !ready);
        /* 2 pts -> Rank 0/4, 2/4 (50%) toward C, not ready */
        assert(fe5e_support_bar_progress(2, norm_thr, &cr, &mr, &num, &den, &ready));
        assert(cr == 0 && mr == 4 && num == 2 && den == 4 && !ready);
        /* 4 pts (C - 1) -> Rank 0/4, 4/4 (100%) READY for C conversation! */
        assert(fe5e_support_bar_progress(4, norm_thr, &cr, &mr, &num, &den, &ready));
        assert(cr == 0 && mr == 4 && num == 4 && den == 4 && ready);
        /* 5 pts (C watched) -> Rank 1/4, 0/6 toward B, not ready */
        assert(fe5e_support_bar_progress(5, norm_thr, &cr, &mr, &num, &den, &ready));
        assert(cr == 1 && mr == 4 && num == 0 && den == 6 && !ready);
        /* 8 pts -> Rank 1/4, 3/6 (50%) toward B */
        assert(fe5e_support_bar_progress(8, norm_thr, &cr, &mr, &num, &den, &ready));
        assert(cr == 1 && mr == 4 && num == 3 && den == 6 && !ready);
        /* 32 pts (S watched) -> Rank 4/4 MAXED */
        assert(fe5e_support_bar_progress(32, norm_thr, &cr, &mr, &num, &den, &ready));
        assert(cr == 4 && mr == 4 && num == 1 && den == 1 && !ready);

        /* Platonic A-max pair (S=99): max_rank == 3, maxed at 21 */
        const uint8_t plat_thr[4] = { 5, 12, 21, 99 };
        assert(fe5e_support_bar_progress(21, plat_thr, &cr, &mr, &num, &den, &ready));
        assert(cr == 3 && mr == 3 && !ready);

        /* Story-ready Family pair (C=1, B=6, A=16, S=99): 0 pts -> C immediately READY! */
        const uint8_t fam_thr[4] = { 1, 6, 16, 99 };
        assert(fe5e_support_bar_progress(0, fam_thr, &cr, &mr, &num, &den, &ready));
        assert(cr == 0 && mr == 3 && ready);
    }

    /* 46. BG3 Item Throwing (Whole-Bottle Potion Scaling & Half-Strength Splash Tonics) */
    {
        /* Vulnerary 1 use -> 2d4+2; 2 uses -> 4d4+4 (like Concoction!); 3 uses -> 6d4+6 */
        Fe5eThrowItemInfo v1 = fe5e_throw_classify_item(152u, 1u);
        assert(v1.kind == FE5E_THROW_POTION && v1.dice_count == 2u && v1.dice_sides == 4u && v1.flat_bonus == 2);
        assert(v1.min_heal == 4 && v1.max_heal == 10);

        Fe5eThrowItemInfo v2 = fe5e_throw_classify_item(152u, 2u);
        assert(v2.kind == FE5E_THROW_POTION && v2.uses == 2u && v2.dice_count == 4u && v2.flat_bonus == 4);
        assert(v2.min_heal == 8 && v2.max_heal == 20);

        Fe5eThrowItemInfo c1 = fe5e_throw_classify_item(153u, 1u);
        assert(c1.kind == FE5E_THROW_POTION && c1.dice_count == 4u && c1.flat_bonus == 4);

        Fe5eThrowItemInfo e1 = fe5e_throw_classify_item(154u, 1u);
        assert(e1.kind == FE5E_THROW_POTION && e1.dice_count == 8u && e1.flat_bonus == 8);

        /* Non-throwable items return FE5E_THROW_NONE */
        assert(fe5e_throw_classify_item(1u, 40u).kind == FE5E_THROW_NONE);
        assert(fe5e_throw_classify_item(155u, 3u).kind == FE5E_THROW_NONE);

        /* Half-strength Stat Tonics: HP Tonic (+2), Str..Res Tonics (+1) */
        Fe5eThrowItemInfo thp = fe5e_throw_classify_item(156u, 1u);
        assert(thp.kind == FE5E_THROW_TONIC && thp.tonic_stat == 0u && thp.tonic_bonus == 2);
        Fe5eThrowItemInfo tstr = fe5e_throw_classify_item(157u, 1u);
        assert(tstr.kind == FE5E_THROW_TONIC && tstr.tonic_stat == 1u && tstr.tonic_bonus == 1);
        Fe5eThrowItemInfo tres = fe5e_throw_classify_item(163u, 1u);
        assert(tres.kind == FE5E_THROW_TONIC && tres.tonic_stat == 7u && tres.tonic_bonus == 1);

        /* STR-scaled throw range clamped to [4.0u, 7.5u] */
        assert(fe5e_throw_calc_range(0) == FE5E_THROW_MIN_RANGE);
        assert(fe5e_throw_calc_range(15) > 5.0f && fe5e_throw_calc_range(15) < 5.6f);
        assert(fe5e_throw_calc_range(50) == FE5E_THROW_MAX_RANGE);

        /* Potion RNG stays strictly within [min_heal, max_heal] */
        Fe5eRng trng;
        fe5e_rng_seed(&trng, 0x12345678ULL);
        for (int i = 0; i < 200; ++i) {
            int32_t r = fe5e_throw_roll_potion(&trng, &v2);
            assert(r >= 8 && r <= 20);
        }

        /* Per-map half-tonic table: non-stacking per stat + reset */
        Fe5eThrownTonicTable ttbl;
        fe5e_throw_tonics_reset(&ttbl);
        assert(fe5e_throw_tonic_bonus(&ttbl, 0x1001u, 1u) == 0);
        assert(fe5e_throw_tonic_apply(&ttbl, 0x1001u, 1u));
        assert(!fe5e_throw_tonic_apply(&ttbl, 0x1001u, 1u)); /* Non-stacking! */
        assert(fe5e_throw_tonic_bonus(&ttbl, 0x1001u, 1u) == 1);
        assert(fe5e_throw_tonic_apply(&ttbl, 0x1001u, 0u));
        assert(fe5e_throw_tonic_bonus(&ttbl, 0x1001u, 0u) == 2);
        fe5e_throw_tonics_reset(&ttbl);
        assert(fe5e_throw_tonic_bonus(&ttbl, 0x1001u, 1u) == 0);
        assert(fe5e_throw_tonic_bonus(&ttbl, 0x1001u, 0u) == 0);
    }

    printf("ALL FE5E RULES TESTS PASSED\n");
    return 0;
}
