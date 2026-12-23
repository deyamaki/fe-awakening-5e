#ifndef FE5E_LOG_H
#define FE5E_LOG_H

#include <stdbool.h>
#include <stdint.h>

typedef enum Fe5eLogLevel {
    FE5E_LVL_OFF   = 0,
    FE5E_LVL_ERROR = 1,
    FE5E_LVL_INFO  = 2,
    FE5E_LVL_TRACE = 3,
} Fe5eLogLevel;

typedef enum Fe5eLogCat {
    FE5E_CAT_CORE     = 1u << 0,
    FE5E_CAT_COMBAT   = 1u << 1,
    FE5E_CAT_FORECAST = 1u << 2,
    FE5E_CAT_RNG      = 1u << 3,
    FE5E_CAT_UNIT     = 1u << 4,
    FE5E_CAT_UI       = 1u << 5,
    FE5E_CAT_MOVE     = 1u << 6,
    FE5E_CAT_TURN     = 1u << 7,
    FE5E_CAT_DEBUG    = 1u << 8,
    FE5E_CAT_ALL      = 0xFFFFFFFFu,
} Fe5eLogCat;

void fe5e_log_init(void);
void fe5e_log_set_level(Fe5eLogLevel level);
Fe5eLogLevel fe5e_log_get_level(void);
void fe5e_log_set_cat_mask(uint32_t mask);
bool fe5e_log_enabled(Fe5eLogLevel level, Fe5eLogCat cat);

/* Human-readable colorized terminal log (+ optional mirror to text log) */
void fe5e_log_cat(Fe5eLogLevel level, Fe5eLogCat cat, const char *fmt, ...);

/* Structured JSONL event emitted to FE5E_LOG_FILE for machine/TUI inspection */
void fe5e_trace_json(Fe5eLogCat cat, const char *event_name, const char *json_body_fmt, ...);

/* Combat call-scope tracking so RNG calls inside strikes can be nested & filtered */
void fe5e_combat_scope_push(void);
void fe5e_combat_scope_pop(void);
int  fe5e_combat_scope_depth(void);

#endif /* FE5E_LOG_H */
