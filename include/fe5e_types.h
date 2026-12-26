#ifndef FE5E_TYPES_H
#define FE5E_TYPES_H

#include <stdbool.h>
#include <stdint.h>

/* Roll mode for 5e d20 tests (Advantage & Disadvantage cancel out per 5e PHB/BG3) */
typedef enum Fe5eRollMode {
    FE5E_ROLL_NORMAL       = 0,
    FE5E_ROLL_ADVANTAGE    = 1,
    FE5E_ROLL_DISADVANTAGE = 2,
} Fe5eRollMode;

/* Slice 1.5: Hot-reloadable Weapon Triangle rule mode (flip-flop for playtesting!) */
typedef enum Fe5eWtMode {
    FE5E_WT_OFF          = 0, /* No Weapon Triangle modifier */
    FE5E_WT_ADV_DIS      = 1, /* Aggressive: WT Advantage / Disadvantage (2d20, strict 5e cancellation) */
    FE5E_WT_PLUS_MINUS_2 = 2, /* BG3 High-Ground style: flat +2 / -2 to Attack Roll */
} Fe5eWtMode;

/* Slice 1.5b: Pair-Up Partner 5e Class Role */
typedef enum Fe5ePartnerRole {
    FE5E_PARTNER_NONE     = 0,
    FE5E_PARTNER_HEALER   = 1, /* Cleric/Priest/Troubadour/Valkyrie/War Monk/Dancer: Bless (+1d4 Atk) */
    FE5E_PARTNER_HEAVY    = 2, /* Knight/General/Paladin/Great Knight/Conqueror: Shield Wall (+AC, -1 dmg) */
    FE5E_PARTNER_VANGUARD = 3, /* Lord/Merc/Hero/Cav/Fighter/Flier: Coordinated Strike (+1d4/+1d6 Dmg) */
    FE5E_PARTNER_STRIKER  = 4, /* Myrmidon/Swordmaster/Thief/Assassin/Archer/Sniper: Spot Weakness (19-20 Crit) */
    FE5E_PARTNER_ARCANE   = 5, /* Mage/Sage/Dark Mage/Sorcerer: Arcane Dip (+1d4 Dmg, +1 Atk) */
    FE5E_PARTNER_FERAL    = 6, /* Barbarian/Berserker/Taguel/Manakete: Rage Echo (+2/+3/+4 Dmg) */
} Fe5ePartnerRole;

/* Support-scaled 5e Pair-Up passive & d20 Dual Strike/Guard DCs */
typedef struct Fe5ePairUpBonus {
    bool            active;         /* True when unit has a Paired-Up partner active */
    Fe5ePartnerRole role;
    uint8_t         support_rank;   /* 0=None, 1=C, 2=B, 3=A, 4=S */
    int8_t          atk_bonus;      /* Flat attack roll bonus (+1) */
    uint8_t         bless_die;      /* 4 for BG3 +1d4 Bless on Attack Roll, else 0 */
    int8_t          ac_bonus;       /* +1 or +2 AC (Shield Wall / Shield of Faith) */
    int8_t          dmg_reduction;  /* Flat damage reduction taken (1 = Heavy Armor Master at A/S) */
    int8_t          dmg_bonus;      /* Flat damage bonus (+1..+4) */
    uint8_t         dmg_dice_count; /* Partner bonus damage dice count (0 or 1) */
    uint8_t         dmg_dice_sides; /* Partner bonus damage die sides (4 or 6) */
    uint8_t         crit_threshold; /* 19 for Striker Spot Weakness, else 20 */
    uint8_t         dual_strike_dc; /* 1d20 >= DC (17/15/13/11/9 -> 20/30/40/50/60%) */
    uint8_t         dual_guard_dc;  /* 1d20 >= DC (20/19/18/17/16 -> 5/10/15/20/25%, -1 for Heavy) */
} Fe5ePairUpBonus;

/* Unified matchup Advantage / Disadvantage & Weapon Triangle report (Slice 1.5) */
typedef struct Fe5eMatchupModifiers {
    int8_t       wt_dir;       /* +1 = WT win (Sword>Axe>Lance>Sword), -1 = WT loss, 0 = Neutral */
    int8_t       wt_atk_mod;   /* +2 / -2 in FE5E_WT_PLUS_MINUS_2 mode, else 0 */
    int8_t       elev_atk_mod; /* BG3 High Ground (+2) / Low Ground (-2) on ranged attack rolls */
    uint8_t      eff_mask;     /* Matched effectiveness bitflags (ItemData+0x30 & JobData+0x5A) */
    uint8_t      adv_sources;  /* Total active Advantage sources */
    uint8_t      dis_sources;  /* Total active Disadvantage sources */
    bool         threatened_disadv; /* True when BG3 Threatened imposed Disadvantage on a ranged attack */
    bool         breaker_adv;       /* True when attacker's <Weapon>breaker granted Advantage */
    bool         breaker_dis;       /* True when defender's <Weapon>breaker imposed Disadvantage */
    bool         downed_adv;        /* True when defender is Downed / Unconscious (5e/BG3 Advantage) */
    bool         canceled;     /* True when adv_sources > 0 && dis_sources > 0 (strict 5e cancel) */
    Fe5eRollMode mode;         /* Final resolved roll mode */
} Fe5eMatchupModifiers;

/* BG3 High Ground / Low Ground elevation threshold (world units; 1u = 1.5m; walls = 2.0u, stairs/hills >= 0.85u) */
#define FE5E_HIGH_GROUND_THRESHOLD 0.85f
#define FE5E_HIGH_GROUND_ATK_BONUS 2

/* Authentic BG3 / D&D 5e class armor tiers */
typedef enum Fe5eArmorTier {
    FE5E_ARMOR_UNARMORED     = 0, /* Robes (Mage, Sage, Dark Mage, Priest): 10 + full Dex */
    FE5E_ARMOR_LIGHT         = 1, /* Light (Myrmidon, Thief, Archer, Dancer): 11/12 + full Dex */
    FE5E_ARMOR_MEDIUM        = 2, /* Medium (Lord, Cav, Merc, Hero, Flier): 12..17 + clamp(Dex,0,2) */
    FE5E_ARMOR_HEAVY         = 3, /* Heavy (Knight, General, Paladin, Great Knight): 14..24, ignores Dex */
    FE5E_ARMOR_UNARMORED_DEF = 4, /* Barbarian/Beast (Barbarian, Berserker, Taguel, Manakete): 10 + Dex + Con */
} Fe5eArmorTier;

#define FE5E_LUCKY_THRESHOLD 20 /* LCK >= 20 grants BG3 Halfling Luck (reroll Nat 1s once) */

/* Bounded 5e Forging caps (nerfed from vanilla 8 total / 5 per stat to preserve 5e bounded accuracy) */
#define FE5E_FORGE_MAX_MT_PIPS    3u /* +1 flat damage per pip (max +3 Dmg) */
#define FE5E_FORGE_MAX_HIT_PIPS   2u /* +1 Attack Roll or +1 Spell Save DC per pip (max +2) */
#define FE5E_FORGE_MAX_CRIT_PIPS  2u /* -1 Crit Threshold per pip (max -2, global floor 17-20; 0 on Save Spells) */
#define FE5E_FORGE_MAX_TOTAL_PIPS 4u /* Max 4 total pips per weapon across Mt + Hit + Crit */
#define FE5E_FORGE_COST_MULT      3u /* 3x Forge gold cost multiplier (counters Awakening's abundant gold) */

/* Weapon Proficiency '+' Sub-Tiers (Padded 201-WEXP Track: E -> D -> D+ -> C -> C+ -> B -> B+ -> A -> A+, no E+) */
#define FE5E_WEXP_E               1u   /* 1..15   (15 WEXP to D)  */
#define FE5E_WEXP_D               16u  /* 16..35  (20 WEXP to D+) */
#define FE5E_WEXP_D_PLUS          36u  /* 36..55  (20 WEXP to C)  */
#define FE5E_WEXP_C               56u  /* 56..80  (25 WEXP to C+) */
#define FE5E_WEXP_C_PLUS          81u  /* 81..105 (25 WEXP to B)  */
#define FE5E_WEXP_B               106u /* 106..135(30 WEXP to B+) */
#define FE5E_WEXP_B_PLUS          136u /* 136..165(30 WEXP to A)  */
#define FE5E_WEXP_A               166u /* 166..200(35 WEXP to A+) */
#define FE5E_WEXP_MAX_A_PLUS      201u /* 201     (MAX A+ mastery) */

typedef enum Fe5eWeaponRankTier {
    FE5E_WRANK_NONE   = 0, /* 0        : cannot wield */
    FE5E_WRANK_E      = 1, /* 1..15    : E  (equips E; goes straight to D, no E+) */
    FE5E_WRANK_D      = 2, /* 16..35   : D  (equips D, +0 mastery) */
    FE5E_WRANK_D_PLUS = 3, /* 36..55   : D+ (D mastery: +0 Hit, +1 Dmg) */
    FE5E_WRANK_C      = 4, /* 56..80   : C  (equips C, +0 mastery on C) */
    FE5E_WRANK_C_PLUS = 5, /* 81..105  : C+ (C mastery: +0 Hit, +2 Dmg) */
    FE5E_WRANK_B      = 6, /* 106..135 : B  (equips B, +0 mastery on B) */
    FE5E_WRANK_B_PLUS = 7, /* 136..165 : B+ (B mastery: +1 Hit, +2 Dmg) */
    FE5E_WRANK_A      = 8, /* 166..200 : A  (equips A, +0 mastery on A) */
    FE5E_WRANK_A_PLUS = 9  /* 201+     : A+ (A mastery: +1 Hit, +3 Dmg) */
} Fe5eWeaponRankTier;

/* Awakening ItemData(+0x30) & JobData(+0x5A) verified effectiveness bitflags */
#define FE5E_EFF_FLIER    0x01u
#define FE5E_EFF_DRAGON   0x02u
#define FE5E_EFF_BEAST    0x04u
#define FE5E_EFF_ARMORED  0x10u
#define FE5E_EFF_MONSTER  0x20u

/* Slice 1.6: Authentic 5e / BG3 Weapon Damage Types & Property Bitflags */
typedef enum Fe5eDamageType {
    FE5E_DMG_NONE        = 0,
    FE5E_DMG_SLASHING    = 1,
    FE5E_DMG_PIERCING    = 2,
    FE5E_DMG_BLUDGEONING = 3,
    FE5E_DMG_FIRE        = 4,
    FE5E_DMG_LIGHTNING   = 5,
    FE5E_DMG_COLD        = 6,
    FE5E_DMG_FORCE       = 7, /* Wind / Dragon Breath */
    FE5E_DMG_RADIANT     = 8, /* Falchion / Book of Naga / Blessed */
    FE5E_DMG_NECROTIC    = 9, /* Dark Magic / Fell Breath */
} Fe5eDamageType;

/* Slice 1.8: Spell Saving Throw type & Damage Resistance / Vulnerability */
typedef enum Fe5eSaveType {
    FE5E_SAVE_NONE = 0, /* Standard Attack Roll vs AC */
    FE5E_SAVE_DEX  = 1, /* Target rolls 1d20 + SPD Mod vs Spell Save DC (Half dmg on save) */
    FE5E_SAVE_WIS  = 2, /* Target rolls 1d20 + RES Mod vs Spell Save DC (Half dmg on save) */
} Fe5eSaveType;

typedef enum Fe5eDmgAffinity {
    FE5E_AFFINITY_NORMAL     = 0, /* 1.0x damage */
    FE5E_AFFINITY_RESISTANT  = 1, /* 0.5x damage (min 1) */
    FE5E_AFFINITY_VULNERABLE = 2, /* 2.0x damage */
} Fe5eDmgAffinity;

#define FE5E_WPROP_FINESSE     0x0001u /* Uses max(STR, SPD) for Attack & Damage */
#define FE5E_WPROP_RANGED_DEX  0x0002u /* Uses SPD (Dex) for Attack & Damage (Bows) */
#define FE5E_WPROP_HEAVY       0x0004u /* Heavy two-handed weapon (pure STR, big dice) */
#define FE5E_WPROP_LIGHT       0x0008u /* Light nimble weapon */
#define FE5E_WPROP_VERSATILE   0x0010u /* Versatile one/two-handed */
#define FE5E_WPROP_REACH       0x0020u /* Polearm / Reach */
#define FE5E_WPROP_THROWN      0x0040u /* Thrown 1-2 range (Javelin / Hand Axe) */
#define FE5E_WPROP_MAGIC       0x0080u /* Scales off MAG (Tomes, Levin Sword, Bolt Axe, Shockstick) */
#define FE5E_WPROP_BRAVE       0x0100u /* Twin-strike weapon */
#define FE5E_WPROP_DRAIN       0x0200u /* Life-drain weapon (Nosferatu, Sol, Aversa's Night) */

/* Data-driven per-weapon 5e profile (loaded from data/weapons_5e.json / compiled defaults) */
typedef struct Fe5eWeaponProfile {
    uint8_t        valid;
    uint8_t        dice_count;
    uint8_t        dice_sides;
    Fe5eDamageType damage_type;
    uint8_t        crit_threshold; /* 20 normal, 19 Killer/Keen, 18 Sol Katti/Ruin */
    uint16_t       props;          /* FE5E_WPROP_* bitmask */
} Fe5eWeaponProfile;

/* Slice 1.7: Exact GameData MIID_H_* help key -> item metadata for live Mess::Get hook */
typedef struct Fe5eWeaponHelpKey {
    const char *hkey;      /* Exact Shift-JIS MIID_H_* key from GameData.bin.lz */
    uint16_t    item_id;
    uint8_t     wexp;      /* ItemData + 0x1C (for BG3 +0/+1/+2/+3 enhancement display) */
    uint8_t     might;     /* ItemData + 0x20 */
    uint8_t     eff_mask;  /* ItemData + 0x30 (Flier/Dragon/Beast/Armored/Monster) */
} Fe5eWeaponHelpKey;

/* Dice expression: count d sides + bonus (e.g. 1d8 + 3) */
typedef struct Fe5eDice {
    uint8_t count;
    uint8_t sides;
    int8_t  bonus;
} Fe5eDice;

/* Mapped 5e unit combat snapshot derived from FE: Awakening unit/battle structs */
typedef struct Fe5eUnitSnapshot {
    uint16_t unit_id;
    uint8_t  level;
    uint8_t  is_promoted;
    uint8_t  hp_current;
    uint8_t  hp_max;
    uint8_t  fe_str;
    uint8_t  fe_mag;
    uint8_t  fe_skl;
    uint8_t  fe_spd;
    uint8_t  fe_lck;
    uint8_t  fe_def;
    uint8_t  fe_res;
    uint8_t  class_id;
    uint8_t  unit_type_mask;   /* JobData + 0x5A (Flier=0x01, Dragon=0x02, Beast=0x04, Armored=0x10, Monster=0x20) */
    uint16_t weapon_id;
    uint8_t  weapon_type;      /* ItemData + 0x18 (0=Sword,1=Lance,2=Axe,3=Bow,4=Tome,5=Staff) */
    uint8_t  weapon_might;     /* ItemData + 0x20 */
    uint8_t  weapon_hit;       /* ItemData + 0x21 */
    uint8_t  weapon_crit;      /* ItemData + 0x22 */
    uint8_t  weapon_wexp;      /* ItemData + 0x1C (1=E, 16=D, 36=C, 61=B, 91=A) */
    uint8_t  weapon_eff_mask;  /* ItemData + 0x30 (matches JobData + 0x5A) */
    uint8_t  unit_weapon_wexp; /* Unit + 0xBE + weapon_type (character's personal Weapon Rank WEXP) */
    uint8_t  forge_mt_pips;    /* Forged Mt pips above base weapon (clamped to FE5E_FORGE_MAX_MT_PIPS) */
    uint8_t  forge_hit_pips;   /* Forged Hit pips above base weapon (clamped to FE5E_FORGE_MAX_HIT_PIPS) */
    uint8_t  forge_crit_pips;  /* Forged Crit pips above base weapon (clamped to FE5E_FORGE_MAX_CRIT_PIPS) */
    bool     is_magic;
    int8_t   terrain_ac_bonus;
    /* Slice 1.5b: Live Pair-Up partner state (strictly when Paired Up via Unit+0x70, not adjacent) */
    bool     pair_active;
    uint8_t  pair_job_idx;
    uint8_t  pair_support_rank; /* 0=None, 1=C, 2=B, 3=A, 4=S */
    /* BG3 Threatened: 1 when attacker is making a ranged attack while within a hostile's melee reach */
    bool     is_threatened_ranged;
    /* BG3 High/Low Ground: +2 (High Ground), -2 (Low Ground), or 0 (level / melee / save spell) */
    int8_t   elevation_atk_mod;
    /* Continuous World-Space Ring Auras (Solidarity/Charm/Demoiselle/Hex/Anathema/Tantivy/Focus) */
    int8_t   aura_atk_mod;
    int8_t   aura_ac_mod;
    uint8_t  aura_crit_bonus;
    /* 5e Combat Passive Skills (Gamble, Faires, Breakers, Rhythm, Burn, Outdoor/Indoor, Patience/Prescience, Underdog, Zeal/Wrath) */
    int8_t   skill_atk_mod;
    int8_t   skill_ac_mod;
    int8_t   skill_dmg_mod;
    uint8_t  skill_crit_bonus;
    uint8_t  skill_dmg_dice_count;  /* e.g. Gamble: 1 (doubled to 2 on Crit) */
    uint8_t  skill_dmg_dice_sides;  /* e.g. Gamble: 6 (+1d6) */
    bool     skill_adv_breaker;     /* Attacker's <Wpn>breaker matches defender's weapon */
    bool     skill_dis_breaker;     /* Defender's <Wpn>breaker matches attacker's weapon */
    bool     is_downed;             /* BG3 Downed / Unconscious state (grants Advantage to attackers) */
} Fe5eUnitSnapshot;

/* Detailed damage profile (min/max/avg + dice expression) for Forecast & Roll execution */
typedef struct Fe5eDamageProfile {
    Fe5eDice base_dice;        /* e.g. 1d8 + total_bonus */
    uint8_t  slayer_dice_count;/* 2 if effective weapon matches target, else 0 (2d6, doubled to 4d6 on crit) */
    uint8_t  slayer_dice_sides;/* 6 (d6) */
    uint8_t  pair_dice_count;  /* 1 if Pair-Up grants +1d4/+1d6 bonus dmg, else 0 */
    uint8_t  pair_dice_sides;  /* 4 or 6 */
    uint8_t  skill_dice_count; /* 1 if Gamble grants +1d6 bonus dmg (doubled to 2d6 on crit), else 0 */
    uint8_t  skill_dice_sides; /* 6 */
    int8_t   dmg_reduction;    /* Defender Heavy Armor Master Pair-Up reduction (0 or 1) */
    Fe5eDamageType  damage_type;/* 5e Damage Type (Slashing, Piercing, Fire, Radiant, etc.) */
    Fe5eDmgAffinity affinity;   /* Normal (1x), Resistant (0.5x), or Vulnerable (2x) */
    Fe5eSaveType    save_type;  /* NONE (attack roll), DEX (SPD save), or WIS (RES save) */
    int32_t         save_dc;    /* 8 + Prof + MAG Mod + Wpn Enh (when save_type != NONE) */
    uint16_t        weapon_props;/* FE5E_WPROP_* active property flags */
    bool            used_dex;   /* True when Finesse or Bow scaled off SPD (Dex) instead of STR */
    int32_t  min_dmg;
    int32_t  max_dmg;
    int32_t  avg_dmg;          /* Rounded expected damage for AI & single-int forecast */
} Fe5eDamageProfile;

/* Detailed result of a single 5e d20 attack resolution */
typedef struct Fe5eAttackResult {
    uint8_t      die1;
    uint8_t      die2;
    uint8_t      chosen_die;
    uint8_t      orig_die_before_luck; /* Non-zero if Halfling Luck rerolled a Nat 1 */
    bool         lucky_reroll;
    Fe5eRollMode mode;
    int32_t      attack_bonus;
    int32_t      total_roll;
    int32_t      target_ac;
    int8_t       weapon_ench_bonus;    /* BG3 +0/+1/+2/+3 weapon enhancement */
    int8_t       rank_atk_bonus;       /* Weapon Rank Mastery hit bonus (B:+1, A:+2) */
    int8_t       rank_dmg_bonus;       /* Weapon Rank Mastery dmg bonus (C:+1, B:+2, A:+3) */
    int8_t       armor_pierce;         /* AC reduction from Anti-Armor (-4 vs Armored) */
    int8_t       wt_dir;               /* Weapon Triangle: +1 win, -1 loss, 0 neutral */
    int8_t       wt_atk_mod;           /* +2 / -2 in WT ±2 mode, else 0 */
    int8_t       elev_atk_mod;         /* BG3 High (+2) / Low (-2) Ground on ranged attacks */
    uint8_t      bless_die;            /* 4 if Healer Pair-Up Bless (+1d4) active, else 0 */
    uint8_t      bless_roll;           /* Actual 1..4 rolled on Bless die */
    bool         canceled;             /* True when Adv & Dis canceled each other out */
    bool         effective_advantage;  /* True when effective weapon granted Advantage */
    uint8_t      eff_match_mask;       /* Bitmask of matched effectiveness flags */
    uint8_t      crit_threshold;       /* 20 normal, 19 on Killer weapons */
    Fe5eDamageProfile dmg_profile;     /* Base dice + Slayer dice + min/max/avg */
    bool         is_hit;
    bool         is_crit;
    bool         is_fumble;
    bool         is_save_spell;        /* True when resolved via Saving Throw instead of Attack Roll */
    Fe5eSaveType save_type;            /* DEX or WIS when is_save_spell */
    int32_t      save_dc;              /* Spell Save DC */
    int32_t      save_mod;             /* Defender's Save Modifier (SPD or RES mod) */
    bool         target_saved;         /* True when defender passed Save -> Half Damage! */
    int32_t      damage;
} Fe5eAttackResult;

/* Future Pillar 3: Continuous movement state (feet/meters over map plane) */
typedef struct Fe5eMoveState {
    float    pos_x;
    float    pos_z;
    float    speed_feet;
    float    remaining_feet;
    bool     has_dashed;
} Fe5eMoveState;

/* Future Pillar 4: Individual initiative queue entry */
typedef struct Fe5eInitiativeEntry {
    uint32_t unit_ptr;
    uint8_t  faction;
    int8_t   initiative_roll;
    int8_t   dex_mod;
    bool     acted_this_round;
} Fe5eInitiativeEntry;

#endif /* FE5E_TYPES_H */
