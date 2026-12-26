#include "fe5e_debug.h"
#include "fe5e_log.h"
#include "fe5e_rules.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static Fe5eDebugConfig g_cfg = {
    .log_level             = FE5E_LVL_INFO,
    .trace_forecast        = 1,
    .trace_strikes         = 1,
    .trace_rng             = FE5E_RNG_TRACE_COMBAT_ONLY,
    .shadow_5e             = 1,
    .enable_5e_override    = 0,
    .enable_5e_hit_forecast = 1, /* Slice 1.1: 5e AC & Attack Mod in Forecast Hit%/Crit% */
    .enable_5e_attack_rolls = 1, /* Slice 1.2: Live 1d20 + AtkMod >= AC attack rolls */
    .enable_5e_damage_rolls = 1, /* Slice 1.3: Rolled weapon dice + Slayer dice damage */
    .enable_5e_forecast_ui  = 1, /* Slice 1.4: Draw min-max dice range, ADV/DIS & mods on-screen */
    .enable_5e_advantage    = 1, /* Slice 1.5: Automatic Advantage/Disadvantage triggers */
    .weapon_triangle_mode   = 1, /* Slice 1.5 flip-flop: 0=OFF, 1=ADV/DIS, 2=±2 ATK */
    .enable_5e_pairup       = 1, /* Slice 1.5b: Role-based 5e Pair-Up passives & d20 Duals */
    .force_support_rank     = 0, /* 0=AUTO (live support rank), 1=None, 2=C, 3=B, 4=A, 5=S */
    .enable_5e_weapon_table = 1, /* Slice 1.6: Data-driven per-weapon 5e dice, Finesse/DEX & props */
    .enable_5e_item_text    = 1, /* Slice 1.7: Dynamic 5e weapon descriptions via Mess::Get */
    .enable_5e_saves        = 1, /* Slice 1.8: Spell Saving Throws (DEX/WIS) & Damage Resist/Vuln */
    .hp_scale_pct           = 60,/* Slice 1.9: Scale Max HP pools to 60% (BG3-proportioned pacing) */
    .disable_spd_double     = 1, /* Slice 1.9: Disable SPD>=+5 follow-up doubling (Brave kept) */
    .enable_5e_healing      = 1, /* Slice 1.10: 5e Healing Staves & Potions dice rolls */
    .enable_5e_death_saves  = 1, /* BG3 Downed state, Death Saving Throws & Help revive */
    .downed_ai_mode         = 0, /* 0=Tactical/Fair (prefer upright), 1=Ruthless, 2=Merciful */
    .enable_pairup_exp_share = 1,/* EXP: 50% Pair-Up partner shared EXP (level-diff scaled) */
    .enable_camp_catchup_exp = 1,/* EXP: Chapter-clear Camp Catch-Up toward Squad Median - 2 */
    .disable_counterattacks = 1, /* Pillar 4: BG3 one-sided attacks (remove vanilla counterattacks) */
    .enable_5e_initiative   = 1, /* Pillar 4: BG3 Initiative Turn Order */
    .initiative_die_mode    = 0, /* Pillar 4: 0=BG3 1d4+DEX, 1=Tabletop 5e 1d20+DEX */
    .initiative_linked_turns = 1,/* Pillar 4: Adjacent same-faction allies share Linked Turns */
    .initiative_aggro_only   = 1,/* Pillar 4: BG3 Roll-on-Aggro (dormant enemies stay out until triggered) */
    .show_overworld_turn_nums = 1,/* Pillar 4: Draw turn order # next to units on the overworld map */
    .enable_5e_actions       = 1,/* Pillar 4: BG3 Action + Bonus Action + Split Movement */
    .enable_promoted_extra_action = 1,/* Pillar 4: Master/Promoted classes get 2 Main Actions per turn (Player & AI) */
    .actions_manual_end_turn = 1,/* Pillar 4: 1=BG3 Keep Active while any ACT/BNS/MOV remains (default), 0=Smart Auto-End */
    .separate_is_bonus_action = 0,/* Pillar 4: 0=Separate ends both turns (FE), 1=Bonus Action */
    .enable_ai_bg3_actions   = 1,/* Pillar 4: Enemies/Allies use BG3 Dash & Bonus-Action Potions */
    .enable_ai_personalities = 1,/* Pillar 4: BG3 AI Personalities (High Ground, Pinning, AI Disengage, Post-Attack Kite) */
    .enable_5e_reactions     = 1,/* Pillar 4: BG3 Reactions (1/Round) & World-Space Opportunity Attacks */
    .enable_5e_bow_range     = 1,/* Pillar 4: BG3 Bow Range (1-3 Standard, 1-4 Longbow; point-blank Threatened DIS) */
    .enable_5e_high_ground   = 1,/* Pillar 3: BG3 High Ground (+2) / Low Ground (-2) on ranged attack rolls */
    .enable_free_camera      = 1,/* Camera: 360-deg Free Tactical Cam (Right Stick Yaw/Pitch, R+RY Zoom) */
    .enable_free_movement    = 1,/* Pillar 3: Steerable Ghost + Glowing FE Curved Arrow + Off-Grid Movement (meters) */
    .bg3_direct_move         = 1,/* BG3 direct commit-on-move: 1=A commits walk & stays (inching), Y opens Unit Menu */
    .force_roll_mode       = FE5E_FORCE_MODE_AUTO,
    .force_d20             = 0,
    .dedupe_forecast       = 1,
    .boot_mode             = FE5E_BOOT_NORMAL,
    .playground_chapter    = 6, /* CID_004: Arena Ferox (flat symmetrical combat arena) */
    .playground_difficulty = 0, /* Normal */
    .mute_bgm              = 0, /* Normal BGM enabled by default (set 1 for SFX-only in playground/dev) */
    .creative_mode         = 1, /* In-game Creative Mode active in playground */
    .flat_empty_map        = 1, /* Flatten terrain to walkable plain & clear clutter */
};

static char   g_cfg_path[512]     = "";
static char   g_weapons_path[512] = "";
static time_t g_last_mtime        = 0;
static time_t g_weapons_mtime     = 0;
static long   g_last_poll_ms      = 0;

static long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void apply_kv(const char *key, int val) {
    if (strcmp(key, "log_level") == 0)          g_cfg.log_level = val;
    else if (strcmp(key, "trace_forecast") == 0) g_cfg.trace_forecast = val ? 1 : 0;
    else if (strcmp(key, "trace_strikes") == 0)  g_cfg.trace_strikes = val ? 1 : 0;
    else if (strcmp(key, "trace_rng") == 0)      g_cfg.trace_rng = val;
    else if (strcmp(key, "shadow_5e") == 0)      g_cfg.shadow_5e = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_override") == 0) g_cfg.enable_5e_override = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_hit_forecast") == 0) g_cfg.enable_5e_hit_forecast = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_attack_rolls") == 0) g_cfg.enable_5e_attack_rolls = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_damage_rolls") == 0) g_cfg.enable_5e_damage_rolls = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_forecast_ui") == 0)  g_cfg.enable_5e_forecast_ui = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_advantage") == 0)    g_cfg.enable_5e_advantage = val ? 1 : 0;
    else if (strcmp(key, "weapon_triangle_mode") == 0)   g_cfg.weapon_triangle_mode = (val >= 0 && val <= 2) ? val : 1;
    else if (strcmp(key, "enable_5e_pairup") == 0)       g_cfg.enable_5e_pairup = val ? 1 : 0;
    else if (strcmp(key, "force_support_rank") == 0)     g_cfg.force_support_rank = (val >= 0 && val <= 5) ? val : 0;
    else if (strcmp(key, "enable_5e_weapon_table") == 0) g_cfg.enable_5e_weapon_table = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_item_text") == 0)    g_cfg.enable_5e_item_text = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_saves") == 0)        g_cfg.enable_5e_saves = val ? 1 : 0;
    else if (strcmp(key, "hp_scale_pct") == 0)           g_cfg.hp_scale_pct = (val >= 25 && val <= 100) ? val : 60;
    else if (strcmp(key, "disable_spd_double") == 0)     g_cfg.disable_spd_double = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_healing") == 0)      g_cfg.enable_5e_healing = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_death_saves") == 0)  g_cfg.enable_5e_death_saves = val ? 1 : 0;
    else if (strcmp(key, "downed_ai_mode") == 0)         g_cfg.downed_ai_mode = (val >= 0 && val <= 2) ? val : 0;
    else if (strcmp(key, "enable_pairup_exp_share") == 0) g_cfg.enable_pairup_exp_share = val ? 1 : 0;
    else if (strcmp(key, "enable_camp_catchup_exp") == 0) g_cfg.enable_camp_catchup_exp = val ? 1 : 0;
    else if (strcmp(key, "disable_counterattacks") == 0) g_cfg.disable_counterattacks = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_initiative") == 0)   g_cfg.enable_5e_initiative = val ? 1 : 0;
    else if (strcmp(key, "initiative_die_mode") == 0)    g_cfg.initiative_die_mode = (val == 1) ? 1 : 0;
    else if (strcmp(key, "initiative_linked_turns") == 0) g_cfg.initiative_linked_turns = val ? 1 : 0;
    else if (strcmp(key, "initiative_aggro_only") == 0)   g_cfg.initiative_aggro_only = val ? 1 : 0;
    else if (strcmp(key, "show_overworld_turn_nums") == 0) g_cfg.show_overworld_turn_nums = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_actions") == 0)        g_cfg.enable_5e_actions = val ? 1 : 0;
    else if (strcmp(key, "enable_promoted_extra_action") == 0) g_cfg.enable_promoted_extra_action = val ? 1 : 0;
    else if (strcmp(key, "actions_manual_end_turn") == 0)  g_cfg.actions_manual_end_turn = val ? 1 : 0;
    else if (strcmp(key, "separate_is_bonus_action") == 0) g_cfg.separate_is_bonus_action = val ? 1 : 0;
    else if (strcmp(key, "enable_ai_bg3_actions") == 0)    g_cfg.enable_ai_bg3_actions = val ? 1 : 0;
    else if (strcmp(key, "enable_ai_personalities") == 0)  g_cfg.enable_ai_personalities = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_reactions") == 0)      g_cfg.enable_5e_reactions = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_bow_range") == 0)      g_cfg.enable_5e_bow_range = val ? 1 : 0;
    else if (strcmp(key, "enable_5e_high_ground") == 0)    g_cfg.enable_5e_high_ground = val ? 1 : 0;
    else if (strcmp(key, "enable_free_camera") == 0)       g_cfg.enable_free_camera = val ? 1 : 0;
    else if (strcmp(key, "enable_free_movement") == 0)     g_cfg.enable_free_movement = val ? 1 : 0;
    else if (strcmp(key, "bg3_direct_move") == 0)          g_cfg.bg3_direct_move = val ? 1 : 0;
    else if (strcmp(key, "force_roll_mode") == 0) g_cfg.force_roll_mode = val;
    else if (strcmp(key, "force_d20") == 0)      g_cfg.force_d20 = (val >= 0 && val <= 20) ? val : 0;
    else if (strcmp(key, "dedupe_forecast") == 0) g_cfg.dedupe_forecast = val ? 1 : 0;
    else if (strcmp(key, "boot_mode") == 0)      g_cfg.boot_mode = (val >= 0 && val <= 2) ? val : 0;
    else if (strcmp(key, "playground_chapter") == 0) g_cfg.playground_chapter = (val >= 0 && val < 108) ? val : 6;
    else if (strcmp(key, "playground_difficulty") == 0) g_cfg.playground_difficulty = (val >= 0 && val <= 3) ? val : 0;
    else if (strcmp(key, "mute_bgm") == 0)       g_cfg.mute_bgm = val ? 1 : 0;
    else if (strcmp(key, "creative_mode") == 0)  g_cfg.creative_mode = val ? 1 : 0;
    else if (strcmp(key, "flat_empty_map") == 0) g_cfg.flat_empty_map = val ? 1 : 0;
}

static void load_config_file(bool announce) {
    if (!g_cfg_path[0]) return;
    FILE *fp = fopen(g_cfg_path, "r");
    if (!fp) return;

    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == '\0' || *p == '#') continue;
        char *eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k_end = eq - 1;
        while (k_end > p && isspace((unsigned char)*k_end)) *k_end-- = '\0';
        int val = atoi(eq + 1);
        apply_kv(p, val);
    }
    fclose(fp);

    if (g_cfg.log_level >= FE5E_LVL_OFF && g_cfg.log_level <= FE5E_LVL_TRACE) {
        fe5e_log_set_level((Fe5eLogLevel)g_cfg.log_level);
    }
    fe5e_weapons_set_enabled(g_cfg.enable_5e_weapon_table != 0);
    fe5e_saves_set_enabled(g_cfg.enable_5e_saves != 0);
    fe5e_healing_set_enabled(g_cfg.enable_5e_healing != 0);

    if (announce) {
        fe5e_log_cat(
            FE5E_LVL_INFO, FE5E_CAT_DEBUG,
            "Reloaded %s | lvl=%d forecast=%d strikes=%d rng=%d shadow5e=%d acForecast=%d d20Rolls=%d dmgDice=%d fcUI=%d adv=%d wtMode=%d pairup=%d supOvr=%d forceMode=%d forceD20=%d",
            g_cfg_path,
            g_cfg.log_level, g_cfg.trace_forecast, g_cfg.trace_strikes, g_cfg.trace_rng,
            g_cfg.shadow_5e, g_cfg.enable_5e_hit_forecast, g_cfg.enable_5e_attack_rolls,
            g_cfg.enable_5e_damage_rolls, g_cfg.enable_5e_forecast_ui,
            g_cfg.enable_5e_advantage, g_cfg.weapon_triangle_mode,
            g_cfg.enable_5e_pairup, g_cfg.force_support_rank,
            g_cfg.force_roll_mode, g_cfg.force_d20
        );
        fe5e_trace_json(
            FE5E_CAT_DEBUG, "debug_config_reload",
            "\"log_level\":%d,\"trace_forecast\":%d,\"trace_strikes\":%d,\"trace_rng\":%d,"
            "\"shadow_5e\":%d,\"enable_5e_hit_forecast\":%d,\"enable_5e_attack_rolls\":%d,"
            "\"enable_5e_damage_rolls\":%d,\"enable_5e_forecast_ui\":%d,"
            "\"enable_5e_advantage\":%d,\"weapon_triangle_mode\":%d,"
            "\"enable_5e_pairup\":%d,\"force_support_rank\":%d,\"force_roll_mode\":%d,\"force_d20\":%d",
            g_cfg.log_level, g_cfg.trace_forecast, g_cfg.trace_strikes, g_cfg.trace_rng,
            g_cfg.shadow_5e, g_cfg.enable_5e_hit_forecast, g_cfg.enable_5e_attack_rolls,
            g_cfg.enable_5e_damage_rolls, g_cfg.enable_5e_forecast_ui,
            g_cfg.enable_5e_advantage, g_cfg.weapon_triangle_mode,
            g_cfg.enable_5e_pairup, g_cfg.force_support_rank,
            g_cfg.force_roll_mode, g_cfg.force_d20
        );
    }
}

void fe5e_debug_init(void) {
    const char *env = getenv("FE5E_DEBUG_CONFIG");
    if (env && *env) {
        strncpy(g_cfg_path, env, sizeof(g_cfg_path) - 1);
        g_cfg_path[sizeof(g_cfg_path) - 1] = '\0';
    }
    const char *wenv = getenv("FE5E_WEAPONS_JSON");
    if (wenv && *wenv) {
        strncpy(g_weapons_path, wenv, sizeof(g_weapons_path) - 1);
        g_weapons_path[sizeof(g_weapons_path) - 1] = '\0';
    } else {
        strncpy(g_weapons_path, "data/weapons_5e.json", sizeof(g_weapons_path) - 1);
    }
    struct stat st;
    if (g_weapons_path[0] && stat(g_weapons_path, &st) == 0) {
        g_weapons_mtime = st.st_mtime;
        fe5e_weapons_reload_json(g_weapons_path);
    }
    if (g_cfg_path[0] && stat(g_cfg_path, &st) == 0) {
        g_last_mtime = st.st_mtime;
        load_config_file(true);
    }
    fe5e_weapons_set_enabled(g_cfg.enable_5e_weapon_table != 0);
    fe5e_saves_set_enabled(g_cfg.enable_5e_saves != 0);
    fe5e_healing_set_enabled(g_cfg.enable_5e_healing != 0);
    g_last_poll_ms = now_ms();
}

void fe5e_debug_poll(void) {
    if (!g_cfg_path[0] && !g_weapons_path[0]) return;
    long ms = now_ms();
    if (ms - g_last_poll_ms < 50) {
        return;
    }
    g_last_poll_ms = ms;

    struct stat st;
    if (g_cfg_path[0] && stat(g_cfg_path, &st) == 0 && st.st_mtime != g_last_mtime) {
        g_last_mtime = st.st_mtime;
        load_config_file(true);
    }
    if (g_weapons_path[0] && stat(g_weapons_path, &st) == 0 && st.st_mtime != g_weapons_mtime) {
        g_weapons_mtime = st.st_mtime;
        if (fe5e_weapons_reload_json(g_weapons_path)) {
            fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_DEBUG, "Hot-reloaded 5e weapon table: %s", g_weapons_path);
        }
    }
}

const Fe5eDebugConfig *fe5e_debug_get(void) {
    return &g_cfg;
}
