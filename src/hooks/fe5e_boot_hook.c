#include "fe5e_hooks.h"

/* Original entry point renamed by scripts/build_mod.py */
extern void __orig_f_00100000(Context *ctx);

/*
 * Boot hook on the CRT0 entry function (0x00100000).
 * Runs once when Fire Emblem: Awakening starts under zakuro --recompiled.
 */
void f_00100000(Context *ctx) {
    fe5e_init();
    __orig_f_00100000(ctx);
}
