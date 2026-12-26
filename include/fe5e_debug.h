#ifndef FE5E_DEBUG_H
#define FE5E_DEBUG_H

#include <stdbool.h>
#include <stdint.h>

typedef enum Fe5eRngTraceMode {
    FE5E_RNG_TRACE_OFF         = 0,
    FE5E_RNG_TRACE_COMBAT_ONLY = 1,
    FE5E_RNG_TRACE_ALL         = 2,
} Fe5eRngTraceMode;

typedef enum Fe5eForceRollMode {
    FE5E_FORCE_MODE_AUTO         = 0,
    FE5E_FORCE_MODE_NORMAL       = 1,
    FE5E_FORCE_MODE_ADVANTAGE    = 2,
    FE5E_FORCE_MODE_DISADVANTAGE = 3,
} Fe5eForceRollMode;

typedef enum Fe5eBootMode {
    FE5E_BOOT_NORMAL     = 0, /* Normal title screen / intro */
    FE5E_BOOT_PLAYGROUND = 1, /* Skip intro & title -> jump straight into playground chapter */
    FE5E_BOOT_DEV_MENU   = 2, /* Skip intro & title -> open IS built-in Developer Debug Title Menu */
} Fe5eBootMode;

/*
 * Live-reloadable debug configuration.
 * Edited interactively by `./fe5e debug` (or any text editor) via work/debug_overrides.cfg
 * and hot-reloaded at runtime without restarting zakuro.
 */
typedef struct Fe5eDebugConfig {
    int  log_level;              /* 0=OFF, 1=ERROR, 2=INFO, 3=TRACE */
    int  trace_forecast;         /* 0/1: log BattleCalc::GetHit/GetCrit/GetDamage */
    int  trace_strikes;          /* 0/1: log ResolveStrikeSimple/Main + HP deltas */
    int  trace_rng;              /* 0=OFF, 1=COMBAT_ONLY, 2=ALL */
    int  shadow_5e;              /* 0/1: compute & log 5e AC/Atk/Hit% alongside vanilla */
    int  enable_5e_override;     /* 0/1: legacy master flag (kept for compatibility) */
    int  enable_5e_hit_forecast; /* Slice 1.1: 5e AC + AtkMod drive Forecast Hit% & Crit% */
    int  enable_5e_attack_rolls; /* Slice 1.2: Live 1d20 + AtkMod vs AC replaces 2RN/1RN */
    int  enable_5e_damage_rolls; /* Slice 1.3: Rolled weapon dice + Slayer dice replace Atk-Def */
    int  enable_5e_forecast_ui;  /* Slice 1.4: Draw min-max dice range, ADV/DIS & mods in-game */
    int  enable_5e_advantage;    /* Slice 1.5: Automatic Advantage/Disadvantage triggers (Eff, WT) */
    int  weapon_triangle_mode;   /* Slice 1.5 flip-flop: 0=OFF, 1=ADV/DIS, 2=±2 ATK */
    int  enable_5e_pairup;       /* Slice 1.5b: Support-scaled Class-Role Pair-Up & d20 Duals */
    int  force_support_rank;     /* Slice 1.5b test override: 0=AUTO, 1=None, 2=C, 3=B, 4=A, 5=S */
    int  enable_5e_weapon_table; /* Slice 1.6: Per-weapon 5e dice, Finesse/DEX & Damage Types */
    int  enable_5e_item_text;    /* Slice 1.7: Live 5e weapon help descriptions via Mess::Get */
    int  enable_5e_saves;        /* Slice 1.8: Spell Saving Throws (DEX/WIS) & Damage Resist/Vuln */
    int  hp_scale_pct;           /* Slice 1.9: Max HP pool scaling % (60 = BG3-proportioned, 100 = Vanilla) */
    int  disable_spd_double;     /* Slice 1.9: 1=Remove SPD>=+5 speed doubling (Brave weapons kept) */
    int  enable_5e_healing;      /* Slice 1.10: 5e Healing Staves & Potions dice rolls */
    int  enable_5e_death_saves;  /* BG3 Downed state, Death Saving Throws & Help revive */
    int  downed_ai_mode;         /* 0=Tactical/Fair (prefer upright), 1=Ruthless (finish downed), 2=Merciful (ignore) */
    int  enable_pairup_exp_share;/* EXP: 50% Pair-Up partner shared EXP (level-difference scaled) */
    int  enable_camp_catchup_exp;/* EXP: Chapter-clear Camp Catch-Up toward Squad Median - 2 */
    int  disable_counterattacks; /* Pillar 4: 1=BG3 one-sided attacks (no automatic counterattacks) */
    int  enable_5e_initiative;   /* Pillar 4: 1=BG3 Initiative Turn Order (replaces Player/Enemy Phase) */
    int  initiative_die_mode;    /* Pillar 4: 0=BG3 1d4+DEX (default), 1=5e 1d20+DEX */
    int  initiative_linked_turns;/* Pillar 4: 1=Adjacent same-faction allies share a Linked Turn */
    int  initiative_aggro_only;  /* Pillar 4: 1=BG3 Roll-on-Aggro (dormant enemies join when triggered) */
    int  show_overworld_turn_nums;/* Pillar 4: 1=Draw turn order # badges next to units on the map */
    int  enable_5e_actions;      /* Pillar 4: 1=BG3 Action + Bonus Action + Split Movement economy */
    int  enable_promoted_extra_action; /* Pillar 4: 1=Master/Promoted classes get 2 Main Actions per turn (Player & AI) */
    int  actions_manual_end_turn;/* Pillar 4: 0=Smart Auto-End (default), 1=BG3 Manual End Turn */
    int  separate_is_bonus_action;/* Pillar 4: 0=Separate ends turn of both (FE), 1=Bonus Action */
    int  enable_ai_bg3_actions;  /* Pillar 4: 1=Enemies & Allies use BG3 Dash (2x Mov) & Bonus-Action Potions */
    int  enable_ai_personalities;/* Pillar 4: 1=BG3 AI Personalities (High Ground, Pinning, AI Disengage, Post-Attack Kite) */
    int  enable_5e_reactions;    /* Pillar 4: 1=BG3 Reactions (1/Round) & World-Space Opportunity Attacks */
    int  enable_5e_bow_range;    /* Pillar 4: 1=BG3 Bow Range (1-3 Standard, 1-4 Longbow; 1-range suffers Threatened DIS) */
    int  enable_5e_high_ground;  /* Pillar 3: 1=BG3 High Ground (+2) / Low Ground (-2) on ranged attack rolls */
    int  enable_free_camera;     /* Camera: 1=360-deg Free Cam (Right Stick Yaw/Pitch, R+RY Zoom, persistent unit facing) */
    int  enable_free_movement;   /* Pillar 3: 1=BG3/FE Steerable Ghost + Glowing Curved Arrow + Off-Grid Movement (meters) */
    int  bg3_direct_move;        /* BG3 direct commit-on-move: 1=A commits walk & stays (inching), Y opens Unit Menu */
    int  force_roll_mode;        /* 0=AUTO, 1=NORMAL, 2=ADV, 3=DISADV */
    int  force_d20;              /* 0=OFF, 1..20=deterministic die override */
    int  dedupe_forecast;        /* 0/1: suppress identical repeated per-frame forecast spam */
    int  boot_mode;              /* 0=NORMAL, 1=PLAYGROUND, 2=DEV_MENU */
    int  playground_chapter;     /* ChapterData index (default 6 = CID_004 Arena Ferox) */
    int  playground_difficulty;  /* 0=Normal, 1=Hard, 2=Lunatic, 3=Lunatic+ */
    int  mute_bgm;               /* 1=Mute music (SFX only!), 0=Normal music */
    int  creative_mode;          /* 1=In-game Creative Mode (mouse click/drag/add/delete) */
    int  flat_empty_map;         /* 1=Flatten all 32x32 tiles to walkable plain & clear clutter */
} Fe5eDebugConfig;

void fe5e_debug_init(void);
void fe5e_debug_poll(void);
const Fe5eDebugConfig *fe5e_debug_get(void);

#endif /* FE5E_DEBUG_H */
