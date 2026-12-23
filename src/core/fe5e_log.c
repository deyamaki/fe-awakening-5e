#include "fe5e_log.h"
#include "fe5e_hooks.h"

#include <ctype.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static pthread_mutex_t g_log_mu = PTHREAD_MUTEX_INITIALIZER;
static Fe5eLogLevel    g_log_level = FE5E_LVL_INFO;
static uint32_t        g_cat_mask  = FE5E_CAT_ALL;
static int             g_use_color = 1;
static FILE           *g_jsonl_fp  = NULL;
static uint64_t        g_seq       = 0;
static struct timespec g_t0        = {0, 0};
static __thread int    g_combat_depth = 0;

static double elapsed_sec(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)(now.tv_sec - g_t0.tv_sec) +
           (double)(now.tv_nsec - g_t0.tv_nsec) * 1e-9;
}

static const char *cat_name(Fe5eLogCat cat) {
    switch (cat) {
        case FE5E_CAT_CORE:     return "CORE";
        case FE5E_CAT_COMBAT:   return "COMBAT";
        case FE5E_CAT_FORECAST: return "FORECAST";
        case FE5E_CAT_RNG:      return "RNG";
        case FE5E_CAT_UNIT:     return "UNIT";
        case FE5E_CAT_UI:       return "UI";
        case FE5E_CAT_MOVE:     return "MOVE";
        case FE5E_CAT_TURN:     return "TURN";
        case FE5E_CAT_DEBUG:    return "DEBUG";
        default:                return "MISC";
    }
}

static const char *cat_color(Fe5eLogCat cat) {
    switch (cat) {
        case FE5E_CAT_CORE:     return "\033[1;36m"; /* bright cyan */
        case FE5E_CAT_COMBAT:   return "\033[1;31m"; /* bright red */
        case FE5E_CAT_FORECAST: return "\033[1;33m"; /* bright yellow */
        case FE5E_CAT_RNG:      return "\033[1;35m"; /* bright magenta */
        case FE5E_CAT_UNIT:     return "\033[0;32m"; /* green */
        case FE5E_CAT_UI:       return "\033[0;34m"; /* blue */
        case FE5E_CAT_MOVE:     return "\033[0;36m"; /* cyan */
        case FE5E_CAT_TURN:     return "\033[1;32m"; /* bright green */
        case FE5E_CAT_DEBUG:    return "\033[1;37m"; /* bright white */
        default:                return "\033[0m";
    }
}

static uint32_t parse_cat_mask(const char *env) {
    if (!env || !*env) return FE5E_CAT_ALL;
    if (strcmp(env, "all") == 0 || strcmp(env, "ALL") == 0) return FE5E_CAT_ALL;
    uint32_t mask = FE5E_CAT_CORE | FE5E_CAT_DEBUG;
    char buf[256];
    strncpy(buf, env, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    for (char *p = buf; *p; ++p) *p = (char)toupper((unsigned char)*p);
    char *tok = strtok(buf, ",; ");
    while (tok) {
        if (strcmp(tok, "CORE") == 0)     mask |= FE5E_CAT_CORE;
        if (strcmp(tok, "COMBAT") == 0)   mask |= FE5E_CAT_COMBAT;
        if (strcmp(tok, "FORECAST") == 0) mask |= FE5E_CAT_FORECAST;
        if (strcmp(tok, "RNG") == 0)      mask |= FE5E_CAT_RNG;
        if (strcmp(tok, "UNIT") == 0)     mask |= FE5E_CAT_UNIT;
        if (strcmp(tok, "UI") == 0)       mask |= FE5E_CAT_UI;
        if (strcmp(tok, "MOVE") == 0)     mask |= FE5E_CAT_MOVE;
        if (strcmp(tok, "TURN") == 0)     mask |= FE5E_CAT_TURN;
        if (strcmp(tok, "DEBUG") == 0)    mask |= FE5E_CAT_DEBUG;
        tok = strtok(NULL, ",; ");
    }
    return mask;
}

void fe5e_log_init(void) {
    pthread_mutex_lock(&g_log_mu);
    clock_gettime(CLOCK_MONOTONIC, &g_t0);

    const char *lvl = getenv("FE5E_LOG_LEVEL");
    if (lvl && *lvl) {
        int v = atoi(lvl);
        if (v >= FE5E_LVL_OFF && v <= FE5E_LVL_TRACE) {
            g_log_level = (Fe5eLogLevel)v;
        }
    }

    const char *cats = getenv("FE5E_LOG_CATS");
    if (cats && *cats) {
        g_cat_mask = parse_cat_mask(cats);
    }

    const char *col = getenv("FE5E_LOG_COLOR");
    if (col && *col) {
        g_use_color = atoi(col) != 0;
    }

    const char *path = getenv("FE5E_LOG_FILE");
    if (path && *path && !g_jsonl_fp) {
        g_jsonl_fp = fopen(path, "a");
        if (g_jsonl_fp) {
            setvbuf(g_jsonl_fp, NULL, _IOLBF, 0);
        }
    }
    pthread_mutex_unlock(&g_log_mu);
}

void fe5e_log_set_level(Fe5eLogLevel level) {
    g_log_level = level;
}

Fe5eLogLevel fe5e_log_get_level(void) {
    return g_log_level;
}

void fe5e_log_set_cat_mask(uint32_t mask) {
    g_cat_mask = mask;
}

bool fe5e_log_enabled(Fe5eLogLevel level, Fe5eLogCat cat) {
    if (level == FE5E_LVL_OFF || level > g_log_level) {
        return false;
    }
    return (g_cat_mask & (uint32_t)cat) != 0;
}

void fe5e_combat_scope_push(void) { g_combat_depth++; }
void fe5e_combat_scope_pop(void)  { if (g_combat_depth > 0) g_combat_depth--; }
int  fe5e_combat_scope_depth(void) { return g_combat_depth; }

void fe5e_log_cat(Fe5eLogLevel level, Fe5eLogCat cat, const char *fmt, ...) {
    if (!fe5e_log_enabled(level, cat)) {
        return;
    }
    pthread_mutex_lock(&g_log_mu);
    uint64_t seq = ++g_seq;
    double t = elapsed_sec();

    int indent = g_combat_depth > 4 ? 4 : g_combat_depth;
    if (g_use_color) {
        fprintf(stderr, "\033[2m[%06llu +%8.3fs]\033[0m %s[FE5E:%-8s]\033[0m ",
                (unsigned long long)seq, t, cat_color(cat), cat_name(cat));
    } else {
        fprintf(stderr, "[%06llu +%8.3fs] [FE5E:%-8s] ",
                (unsigned long long)seq, t, cat_name(cat));
    }
    for (int i = 0; i < indent; ++i) {
        fputs("  ", stderr);
    }

    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    fflush(stderr);
    pthread_mutex_unlock(&g_log_mu);
}

void fe5e_trace_json(Fe5eLogCat cat, const char *event_name, const char *json_body_fmt, ...) {
    if (!g_jsonl_fp || !fe5e_log_enabled(FE5E_LVL_INFO, cat)) {
        return;
    }
    pthread_mutex_lock(&g_log_mu);
    double t = elapsed_sec();
    fprintf(g_jsonl_fp, "{\"seq\":%llu,\"t\":%.6f,\"cat\":\"%s\",\"depth\":%d,\"event\":\"%s\",\"data\":{",
            (unsigned long long)g_seq, t, cat_name(cat), g_combat_depth, event_name);
    va_list args;
    va_start(args, json_body_fmt);
    vfprintf(g_jsonl_fp, json_body_fmt, args);
    va_end(args);
    fputs("}}\n", g_jsonl_fp);
    fflush(g_jsonl_fp);
    pthread_mutex_unlock(&g_log_mu);
}

/* Backwards-compatible wrapper used by core/pillar init code */
void fe5e_log(const char *subsystem, const char *fmt, ...) {
    Fe5eLogCat cat = FE5E_CAT_CORE;
    if (subsystem) {
        if (strcmp(subsystem, "COMBAT") == 0)   cat = FE5E_CAT_COMBAT;
        else if (strcmp(subsystem, "UI") == 0)  cat = FE5E_CAT_UI;
        else if (strcmp(subsystem, "MOVE") == 0) cat = FE5E_CAT_MOVE;
        else if (strcmp(subsystem, "TURN") == 0) cat = FE5E_CAT_TURN;
        else if (strcmp(subsystem, "DEBUG") == 0) cat = FE5E_CAT_DEBUG;
    }
    char msg[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);
    fe5e_log_cat(FE5E_LVL_INFO, cat, "%s", msg);
}
