#include "fe5e_hooks.h"
#include "fe5e_config.h"
#include "fe5e_debug.h"
#include "fe5e_log.h"

static int g_fe5e_initialized = 0;

void fe5e_init(void) {
    if (g_fe5e_initialized) {
        return;
    }
    g_fe5e_initialized = 1;

    fe5e_log_init();
    fe5e_debug_init();

    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_CORE,
        "Fire Emblem: Awakening 5e v%s initialized", FE5E_VERSION_STR);
    fe5e_log_cat(FE5E_LVL_INFO, FE5E_CAT_CORE,
        "Pillars: d20=%d damage_dice=%d adv=%d | onescreen=%d freemove=%d initiative=%d",
        FE5E_ENABLE_D20_ATTACKS,
        FE5E_ENABLE_DAMAGE_DICE,
        FE5E_ENABLE_ADVANTAGE_SYSTEM,
        FE5E_ENABLE_ONE_SCREEN_UI,
        FE5E_ENABLE_FREE_MOVEMENT,
        FE5E_ENABLE_INITIATIVE_ORDER
    );
    fe5e_trace_json(FE5E_CAT_CORE, "boot",
        "\"version\":\"%s\",\"d20\":%d,\"damage_dice\":%d,\"adv\":%d",
        FE5E_VERSION_STR, FE5E_ENABLE_D20_ATTACKS,
        FE5E_ENABLE_DAMAGE_DICE, FE5E_ENABLE_ADVANTAGE_SYSTEM);

    fe5e_onescreen_init();
    fe5e_free_move_init();
    fe5e_initiative_init();
}
