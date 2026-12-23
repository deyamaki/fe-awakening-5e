#ifndef FE5E_CREATIVE_H
#define FE5E_CREATIVE_H

typedef struct Context Context;

/* Helpers implemented in fe5e_playground_hooks.c */
void fe5e_apply_bgm_mute(Context *ctx);
void fe5e_flatten_map_terrain(Context *ctx);
void fe5e_clear_map_to_sandbox(Context *ctx);
void fe5e_sandbox_on_first_map_frame(Context *ctx);

#endif /* FE5E_CREATIVE_H */
