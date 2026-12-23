#ifndef FE5E_CONFIG_H
#define FE5E_CONFIG_H

/* ============================================================================
 * Fire Emblem: Awakening 5e — Master Feature Flags & Tuning Parameters
 * ============================================================================ */

#define FE5E_VERSION_MAJOR 0
#define FE5E_VERSION_MINOR 1
#define FE5E_VERSION_PATCH 0
#define FE5E_VERSION_STR   "0.1.0-foundation"

/* Pillar 1: 5e / BG3 Combat Rules (active development) */
#define FE5E_ENABLE_D20_ATTACKS       1
#define FE5E_ENABLE_DAMAGE_DICE       1
#define FE5E_ENABLE_ADVANTAGE_SYSTEM  1
#define FE5E_ENABLE_COMBAT_LOG        1

/* Pillar 2: One-Screen PC UI Overhaul (planned) */
#define FE5E_ENABLE_ONE_SCREEN_UI     0

/* Pillar 3: Free Movement (non-grid BG3 style, planned) */
#define FE5E_ENABLE_FREE_MOVEMENT     0

/* Pillar 4: Individual Initiative Turn Order (planned) */
#define FE5E_ENABLE_INITIATIVE_ORDER  0

/* Core 5e math defaults */
#define FE5E_CRIT_NAT_ROLL            20
#define FE5E_FUMBLE_NAT_ROLL          1
#define FE5E_BASE_UNARMORED_AC        10

#endif /* FE5E_CONFIG_H */
