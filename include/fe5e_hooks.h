#ifndef FE5E_HOOKS_H
#define FE5E_HOOKS_H

#include <stdint.h>
#include "fe5e_config.h"

/* Forward declaration of 3dsrecomp Context (full definition in recomp.h) */
typedef struct Context Context;

/* Mod lifecycle & logging */
void fe5e_init(void);
void fe5e_log(const char *subsystem, const char *fmt, ...);

/* Shared live table lookup (JobData* -> job_idx 0..82, or -1 if unknown) */
int fe5e_job_ptr_to_idx(Context *ctx, uint32_t job_ptr);

/* Future pillar init stubs */
void fe5e_onescreen_init(void);
void fe5e_free_move_init(void);
void fe5e_initiative_init(void);

/* Pillar 4: BG3 Initiative hooks lifecycle helpers */
void fe5e_initiative_on_map_start(void);
void fe5e_initiative_resync_live(Context *ctx);
uint32_t fe5e_initiative_get_round(void);
int8_t   fe5e_initiative_get_indoor_state(Context *ctx);

#endif /* FE5E_HOOKS_H */
