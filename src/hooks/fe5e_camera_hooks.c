#include "recomp.h"
#include "fe5e_camera.h"
#include "fe5e_debug.h"
#include "fe5e_downed.h"
#include "fe5e_log.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <linux/joystick.h>
#include <sys/ioctl.h>
#include <unistd.h>
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* Verified Awakening MapInfo, Camera, InputPad & MapSeq globals */
#define FE_MAP_INFO_PTR_ADDR    0x004D1120u /* MapInfo* (+0x14=Camera*, +0x18=Cursor*) */
#define FE_INPUT_PAD_PTR_ADDR   0x004BDD74u /* InputPad* (+0x00=lx, +0x04=ly, +0x08=held, +0x18=repeat) */
#define FE_DPAD_SWAP_PTR_ADDR   0x004D5E0Cu /* Config* (+0x00 bit 1 = swap Circle Pad / D-Pad) */

/* Original recompiled functions hooked via hooks.json */
extern void __orig_f_003CE914(Context *ctx); /* Camera::UpdateMatrices(Camera *cam) */
extern void __orig_f_003F0E48(Context *ctx); /* MapCamera::UpdateSpriteParams(Camera *cam) */
extern void __orig_f_003F232C(Context *ctx); /* MapCursor::MoveAnalog(MapCursor *cur, int mode) */
extern void __orig_f_003F2760(Context *ctx); /* MapCursor::MoveDPad(MapCursor *cur, int mode) */
extern void __orig_f_00282144(Context *ctx); /* MapActor::SetFacingFromVelocity(MapActor *actor, Vec3 *vel) */
extern void __orig_f_003D0E7C(Context *ctx); /* MapActor::Draw(MapActor *actor, RenderBatch *batch) */
extern void __orig_f_003DD6EC(Context *ctx); /* UnitSprite::GetAnimFrame(out, handle, anim_id, frame) */
extern void __orig_f_0014A94C(Context *ctx); /* MapActor::DepthSortComparator(MapActor *a, MapActor *b) */

/* ============================================================================
 * Cross-Platform Non-Blocking Gamepad Reader
 * - Linux   : /dev/input/js0..js3 (ABS_RX / ABS_RY, BTN_TR, BTN_THUMBR)
 * - Windows : Dynamic XInput (xinput1_4.dll / xinput9_1_0.dll / xinput1_3.dll)
 * Reads Right Analog Stick, R Bumper, and R3 directly so modern PC controllers
 * drive 360° Free Cam smoothly even though Awakening (2012 Old 3DS title) never
 * initializes New 3DS ir:rst C-Stick!
 * ============================================================================ */
typedef struct Fe5eGamepadState {
    int     fd;          /* Linux /dev/input/js* fd, or Windows XInput user index (0..3), -1 = none */
    int64_t last_probe_ms;
    int     axis_rx;
    int     axis_ry;
    int     btn_tr;      /* R Bumper (BTN_TR = 311) — hold + Right Stick Y to zoom */
    int     btn_thumbr;  /* R3 click (BTN_THUMBR = 318) — tap to reset, hold + RY to zoom */
    int     btn_thumbl;  /* L3 click (BTN_THUMBL = 317) */

    float   rx;          /* [-1, +1] */
    float   ry;          /* [-1, +1] (up = negative, down = positive) */
    bool    tr_held;
    bool    r3_held;
    bool    r3_just_pressed;
    bool    logged_open;
} Fe5eGamepadState;

static Fe5eGamepadState g_pad = { .fd = -1, .axis_rx = -1, .axis_ry = -1, .btn_tr = -1, .btn_thumbr = -1, .btn_thumbl = -1 };
static Fe5eFreeCamState g_cam;
static Fe5eFacingTable  g_facing;
static uint32_t         g_last_cam_ptr  = 0u;
static int64_t          g_last_frame_ms = 0;

/* Persistent restore guards (survive 3dsrecomp EXIT_BUDGET/EXIT_SVC yields!) */
typedef struct Fe5ePadRestore {
    bool     active;
    uint32_t pad_ptr;
    uint32_t orig_0;
    uint32_t orig_4;
    uint32_t orig_8;
    uint32_t orig_18;
    bool     is_analog;
} Fe5ePadRestore;

/* Non-mutating sprite-direction context: set on f_003D0E7C entry, read in f_003DD6EC! */
static Fe5ePadRestore g_pad_restore;
static uint32_t       g_drawing_actor_ptr   = 0u;
static uint32_t       g_drawing_render_ptr  = 0u;
static uint32_t       g_update_matrices_cam = 0u;
static uint32_t       g_sprite_params_cam   = 0u;

extern void fe5e_free_move_on_actor_drawn(
    Context *ctx,
    uint32_t actor_ptr,
    uint32_t render_ptr,
    void (*orig_draw_fn)(Context *)
);

static int64_t cam_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static bool cam_readable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x00100000u || !ctx || !ctx->read_pages || len == 0u) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    return ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static bool cam_writable(Context *ctx, uint32_t addr, uint32_t len) {
    if (addr < 0x004B6000u || !ctx || len == 0u || (addr + len - 1u) < addr) return false;
    uint32_t p0 = addr >> 12;
    uint32_t p1 = (addr + len - 1u) >> 12;
    if (ctx->write_pages && ctx->write_pages[p0] != NULL && ctx->write_pages[p1] != NULL) {
        return true;
    }
    return ctx->read_pages && ctx->host != NULL &&
           ctx->read_pages[p0] != NULL && ctx->read_pages[p1] != NULL;
}

static uint8_t  rd8(Context *ctx, uint32_t a)  { return cam_readable(ctx, a, 1u) ? mem_read8(ctx, a)  : 0u; }
static uint32_t rd32(Context *ctx, uint32_t a) { return cam_readable(ctx, a, 4u) ? mem_read32(ctx, a) : 0u; }
static void     wr8(Context *ctx, uint32_t a, uint8_t v)   { if (cam_writable(ctx, a, 1u)) mem_write8(ctx, a, v); }
static void     wr32(Context *ctx, uint32_t a, uint32_t v) { if (cam_writable(ctx, a, 4u)) mem_write32(ctx, a, v); }

static float    u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static uint32_t f2u(float f)    { uint32_t u; memcpy(&u, &f, 4); return u; }
static float    rdf32(Context *ctx, uint32_t a) { return u2f(rd32(ctx, a)); }
static void     wrf32(Context *ctx, uint32_t a, float f) { wr32(ctx, a, f2u(f)); }

#ifdef __linux__

static void gamepad_close(void) {
    if (g_pad.fd >= 0) {
        close(g_pad.fd);
        g_pad.fd = -1;
    }
    g_pad.rx = 0.0f;
    g_pad.ry = 0.0f;
    g_pad.tr_held = false;
    g_pad.r3_held = false;
    g_pad.r3_just_pressed = false;
}

static void gamepad_try_open(int64_t now_ms) {
    if (g_pad.fd >= 0) return;
    if (g_pad.last_probe_ms != 0 && (now_ms - g_pad.last_probe_ms) < 2000LL) return;
    g_pad.last_probe_ms = now_ms;

    for (int idx = 0; idx < 4; ++idx) {
        char path[32];
        snprintf(path, sizeof(path), "/dev/input/js%d", idx);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;

        uint8_t naxes = 0u, nbtns = 0u;
        uint8_t axmap[ABS_CNT];
        uint16_t btnmap[KEY_MAX - BTN_MISC + 1];
        memset(axmap, 0, sizeof(axmap));
        memset(btnmap, 0, sizeof(btnmap));

        ioctl(fd, JSIOCGAXES, &naxes);
        ioctl(fd, JSIOCGBUTTONS, &nbtns);
        ioctl(fd, JSIOCGAXMAP, axmap);
        ioctl(fd, JSIOCGBTNMAP, btnmap);

        int ax_rx = -1, ax_ry = -1;
        for (int i = 0; i < (int)naxes && i < ABS_CNT; ++i) {
            if (axmap[i] == ABS_RX) ax_rx = i;
            else if (axmap[i] == ABS_RY) ax_ry = i;
        }
        /* Fallback for controllers mapping Right Stick to ABS_Z / ABS_RZ */
        if (ax_rx < 0 || ax_ry < 0) {
            for (int i = 0; i < (int)naxes && i < ABS_CNT; ++i) {
                if (ax_rx < 0 && axmap[i] == ABS_Z)  ax_rx = i;
                if (ax_ry < 0 && axmap[i] == ABS_RZ) ax_ry = i;
            }
        }
        if (ax_rx < 0 || ax_ry < 0) {
            close(fd);
            continue;
        }

        int b_tr = -1, b_r3 = -1, b_l3 = -1;
        for (int i = 0; i < (int)nbtns && i < (int)(sizeof(btnmap) / sizeof(btnmap[0])); ++i) {
            if (btnmap[i] == BTN_TR)     b_tr = i;
            if (btnmap[i] == BTN_THUMBR) b_r3 = i;
            if (btnmap[i] == BTN_THUMBL) b_l3 = i;
        }

        g_pad.fd         = fd;
        g_pad.axis_rx    = ax_rx;
        g_pad.axis_ry    = ax_ry;
        g_pad.btn_tr     = b_tr;
        g_pad.btn_thumbr = b_r3;
        g_pad.btn_thumbl = b_l3;

        if (!g_pad.logged_open) {
            char name[128] = "Gamepad";
            ioctl(fd, JSIOCGNAME(sizeof(name)), name);
            name[sizeof(name) - 1] = '\0';
            fe5e_log_cat(
                FE5E_LVL_INFO, FE5E_CAT_CORE,
                "[5E CAM] Connected %s (%s): RX=ax%d RY=ax%d R=btn%d R3=btn%d",
                path, name, ax_rx, ax_ry, b_tr, b_r3
            );
            g_pad.logged_open = true;
        }
        return;
    }
}

static void gamepad_poll(int64_t now_ms) {
    g_pad.r3_just_pressed = false;
    gamepad_try_open(now_ms);
    if (g_pad.fd < 0) return;

    struct js_event ev;
    for (int guard = 0; guard < 64; ++guard) {
        ssize_t n = read(g_pad.fd, &ev, sizeof(ev));
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            /* Device disconnected */
            gamepad_close();
            g_pad.logged_open = false;
            return;
        }
        if (n != (ssize_t)sizeof(ev)) break;

        uint8_t type = ev.type & ~JS_EVENT_INIT;
        if (type == JS_EVENT_AXIS) {
            float v = (float)ev.value / 32767.0f;
            if (v < -1.0f) v = -1.0f;
            if (v >  1.0f) v =  1.0f;
            if ((int)ev.number == g_pad.axis_rx) g_pad.rx = v;
            else if ((int)ev.number == g_pad.axis_ry) g_pad.ry = v;
        } else if (type == JS_EVENT_BUTTON) {
            bool down = (ev.value != 0);
            if ((int)ev.number == g_pad.btn_tr) {
                g_pad.tr_held = down;
            } else if ((int)ev.number == g_pad.btn_thumbr) {
                if (down && !g_pad.r3_held) {
                    g_pad.r3_just_pressed = true;
                }
                g_pad.r3_held = down;
            }
        }
    }
}

#elif defined(_WIN32)

/* Minimal XInput ABI definitions (loaded dynamically — zero extra link flags!) */
typedef struct Fe5eXInputGamepad {
    uint16_t wButtons;
    uint8_t  bLeftTrigger;
    uint8_t  bRightTrigger;
    int16_t  sThumbLX;
    int16_t  sThumbLY;
    int16_t  sThumbRX;
    int16_t  sThumbRY;
} Fe5eXInputGamepad;

typedef struct Fe5eXInputState {
    uint32_t          dwPacketNumber;
    Fe5eXInputGamepad Gamepad;
} Fe5eXInputState;

typedef DWORD (WINAPI *Fe5eXInputGetStateFn)(DWORD dwUserIndex, Fe5eXInputState *pState);

#define FE5E_XINPUT_RIGHT_THUMB    0x0080u
#define FE5E_XINPUT_RIGHT_SHOULDER 0x0200u

static Fe5eXInputGetStateFn g_xinput_get_state = NULL;
static bool                 g_xinput_tried_load = false;

static void xinput_ensure_loaded(void) {
    if (g_xinput_tried_load) return;
    g_xinput_tried_load = true;
    static const char *const dlls[] = { "xinput1_4.dll", "xinput9_1_0.dll", "xinput1_3.dll" };
    for (size_t i = 0; i < sizeof(dlls) / sizeof(dlls[0]); ++i) {
        HMODULE mod = LoadLibraryA(dlls[i]);
        if (!mod) continue;
        FARPROC sym = GetProcAddress(mod, "XInputGetState");
        if (sym) {
            g_xinput_get_state = (Fe5eXInputGetStateFn)(void *)sym;
            return;
        }
        FreeLibrary(mod);
    }
}

static void gamepad_close(void) {
    g_pad.fd = -1;
    g_pad.rx = 0.0f;
    g_pad.ry = 0.0f;
    g_pad.tr_held = false;
    g_pad.r3_held = false;
    g_pad.r3_just_pressed = false;
}

static void gamepad_poll(int64_t now_ms) {
    g_pad.r3_just_pressed = false;
    xinput_ensure_loaded();
    if (!g_xinput_get_state) return;

    Fe5eXInputState st;
    if (g_pad.fd < 0) {
        if (g_pad.last_probe_ms != 0 && (now_ms - g_pad.last_probe_ms) < 2000LL) return;
        g_pad.last_probe_ms = now_ms;
        for (DWORD idx = 0; idx < 4; ++idx) {
            memset(&st, 0, sizeof(st));
            if (g_xinput_get_state(idx, &st) == ERROR_SUCCESS) {
                g_pad.fd = (int)idx;
                if (!g_pad.logged_open) {
                    fe5e_log_cat(
                        FE5E_LVL_INFO, FE5E_CAT_CORE,
                        "[5E CAM] Connected XInput gamepad #%u",
                        (unsigned)idx
                    );
                    g_pad.logged_open = true;
                }
                break;
            }
        }
        if (g_pad.fd < 0) return;
    }

    memset(&st, 0, sizeof(st));
    if (g_xinput_get_state((DWORD)g_pad.fd, &st) != ERROR_SUCCESS) {
        gamepad_close();
        g_pad.logged_open = false;
        return;
    }

    float rx = (float)st.Gamepad.sThumbRX / 32767.0f;
    /* XInput +Y is up; Linux ABS_RY -Y is up -> negate to match camera pitch/zoom direction */
    float ry = -(float)st.Gamepad.sThumbRY / 32767.0f;
    if (rx < -1.0f) rx = -1.0f;
    if (rx >  1.0f) rx =  1.0f;
    if (ry < -1.0f) ry = -1.0f;
    if (ry >  1.0f) ry =  1.0f;
    g_pad.rx = rx;
    g_pad.ry = ry;

    g_pad.tr_held = (st.Gamepad.wButtons & FE5E_XINPUT_RIGHT_SHOULDER) != 0u;
    bool r3_down  = (st.Gamepad.wButtons & FE5E_XINPUT_RIGHT_THUMB) != 0u;
    if (r3_down && !g_pad.r3_held) {
        g_pad.r3_just_pressed = true;
    }
    g_pad.r3_held = r3_down;
}

#else

static void gamepad_close(void) {
    g_pad.fd = -1;
    g_pad.rx = 0.0f;
    g_pad.ry = 0.0f;
    g_pad.tr_held = false;
    g_pad.r3_held = false;
    g_pad.r3_just_pressed = false;
}

static void gamepad_poll(int64_t now_ms) {
    (void)now_ms;
    g_pad.r3_just_pressed = false;
}

#endif

/* ============================================================================
 * Public Lifecycle & Facing Bridges (called by initiative & action hooks)
 * ============================================================================ */

void fe5e_camera_on_map_start(void) {
    fe5e_cam_reset(&g_cam);
    fe5e_facing_reset(&g_facing);
    g_last_cam_ptr = 0u;
    g_last_frame_ms = 0;
    g_pad_restore.active  = false;
    g_drawing_actor_ptr   = 0u;
    g_drawing_render_ptr  = 0u;
    g_update_matrices_cam = 0u;
    g_sprite_params_cam   = 0u;
}

void fe5e_camera_set_unit_facing_delta(uint32_t unit_ptr, int dx, int dz) {
    if (unit_ptr < 0x00100000u || (dx == 0 && dz == 0)) return;
    float deg = fe5e_cam_vel_to_world_deg((float)dx, (float)dz);
    fe5e_facing_set(&g_facing, unit_ptr, deg);
}

void fe5e_camera_set_unit_facing_deg(uint32_t unit_ptr, float world_deg) {
    if (unit_ptr < 0x00100000u) return;
    fe5e_facing_set(&g_facing, unit_ptr, world_deg);
}

float fe5e_camera_get_unit_facing_deg(uint32_t unit_ptr) {
    if (unit_ptr < 0x00100000u) return 0.0f;
    return fe5e_facing_get(&g_facing, unit_ptr, 0.0f);
}

float fe5e_camera_get_yaw_deg(void) {
    return g_cam.initialized ? g_cam.yaw_deg : 0.0f;
}

/* Writes camera-consistent billboard sprite world offset to cam+0x438..0x440 so unit
 * sprites (MapActor::Draw + MapArrow::Draw) stay locked onto their ground reticles
 * across all 360-deg yaw rotations and all pitch angles (-18..-80 deg). */
static void apply_camera_sprite_anchor_offset(Context *ctx, uint32_t cam) {
    const Fe5eDebugConfig *cfg = fe5e_debug_get();
    if (!cfg || !cfg->enable_free_camera || cam < 0x00100000u) return;

    uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
    uint32_t map_cam = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x14u) : 0u;
    if (cam != map_cam) return;
    if (rd8(ctx, cam + 0x08u) != 1u) return; /* Spherical Orbit MapCamera only */
    if (!cam_readable(ctx, cam + 0x24u, 12u) || !cam_writable(ctx, cam + 0x438u, 12u)) return;

    float fx = rdf32(ctx, cam + 0x24u);
    float fy = rdf32(ctx, cam + 0x28u);
    float fz = rdf32(ctx, cam + 0x2Cu);
    float len2 = fx * fx + fy * fy + fz * fz;
    if (len2 < 0.25f || fy >= -0.05f) return; /* Ignore invalid/non-topdown cameras */

    float ox = 0.0f, oy = 0.0f, oz = 0.0f;
    fe5e_cam_compute_sprite_offset(fx, fy, fz, &ox, &oy, &oz);
    wrf32(ctx, cam + 0x438u, ox);
    wrf32(ctx, cam + 0x43Cu, oy);
    wrf32(ctx, cam + 0x440u, oz);
}

/* ============================================================================
 * Hook 1: f_003CE914 — Camera::UpdateMatrices(Camera *cam)
 * Drives full 360° Free Tactical Camera on the live MapCamera (*(MapInfo+0x14))
 * right before Awakening builds View, ViewProj, InvViewProj, Frustum & Billboards!
 * ============================================================================ */
void f_003CE914(Context *ctx) {
    if (ctx->r[15] == 0x003CE914u) {
        g_update_matrices_cam = ctx->r[0];
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t cam = ctx->r[0];
        uint32_t mi  = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
        uint32_t map_cam = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x14u) : 0u;

        if (cfg && cfg->enable_free_camera &&
            cam >= 0x00100000u && cam == map_cam &&
            rd8(ctx, cam + 0x08u) == 1u && /* Spherical Orbit mode */
            cam_writable(ctx, cam + 0x48u, 0x20u)) {

            int64_t now_ms = cam_now_ms();
            float dt = (g_last_frame_ms > 0) ? (float)(now_ms - g_last_frame_ms) * 0.001f : (1.0f / 60.0f);
            g_last_frame_ms = now_ms;

            /* Capture Awakening's canonical target pitch (+0x420) & zoom (+0x410) so R3 reset is exact! */
            float native_pitch        = rdf32(ctx, cam + 0x420u);
            if (native_pitch > -10.0f || native_pitch < -89.0f) native_pitch = rdf32(ctx, cam + 0x48u);
            float native_zoom_target  = rdf32(ctx, cam + 0x410u);
            float native_zoom         = (native_zoom_target >= 4.0f && native_zoom_target <= 50.0f)
                                      ? native_zoom_target : rdf32(ctx, cam + 0x54u);

            if (!g_cam.initialized || g_last_cam_ptr != cam) {
                fe5e_cam_init_from_native(&g_cam, native_pitch, native_zoom);
                g_cam.last_native_zoom_target = native_zoom_target;
                g_last_cam_ptr = cam;
            } else if (fabsf(native_zoom_target - g_cam.last_native_zoom_target) > 0.25f) {
                /* Player tapped Awakening's native bottom-screen zoom preset -> sync smoothly! */
                g_cam.last_native_zoom_target = native_zoom_target;
                if (native_zoom_target >= FE5E_CAM_ZOOM_MIN && native_zoom_target <= FE5E_CAM_ZOOM_MAX) {
                    g_cam.target_zoom = native_zoom_target;
                }
            }

            gamepad_poll(now_ms);

            /* Controls:
             *   - Right Stick X: 360° Yaw orbit
             *   - Right Stick Y: Vertical Pitch tilt
             *   - Hold R Bumper (BTN_TR) + Right Stick Y: Smooth Zoom In / Out
             *   - Press R3 (Right Stick Click): Instant smooth reset back to canonical North view!
             */
            float rx = g_pad.rx;
            float ry = g_pad.ry;
            float zoom_in = 0.0f;

            if (g_pad.tr_held) {
                zoom_in = ry; /* Push stick up (-ry) -> zoom IN; down (+ry) -> zoom OUT */
                ry = 0.0f;
            }

            if (g_pad.r3_just_pressed) {
                fe5e_cam_request_reset_view(&g_cam);
            }

            fe5e_cam_step(&g_cam, rx, ry, zoom_in, dt);

            /* Guarantee clean Yaw-then-Pitch Euler order (0 = R_z * R_y * R_x) so pitch+yaw never rolls horizon */
            wr8(ctx, cam + 0x0Au, 0u);
            /* Apply Free Cam orientation & zoom to Awakening's Orbit Camera before matrix build */
            wrf32(ctx, cam + 0x48u, g_cam.pitch_deg);
            wrf32(ctx, cam + 0x4Cu, g_cam.yaw_deg);
            wrf32(ctx, cam + 0x50u, 0.0f);
            wrf32(ctx, cam + 0x54u, g_cam.zoom_dist);

            /* Keep near/far clip safe for both close-up zoom (6.5) and wide overview (32.0) */
            float cur_near = rdf32(ctx, cam + 0x60u);
            float cur_far  = rdf32(ctx, cam + 0x64u);
            if (cur_near > 1.5f)  wrf32(ctx, cam + 0x60u, 1.5f);
            if (cur_far < 180.0f) wrf32(ctx, cam + 0x64u, 180.0f);
            if (cam_writable(ctx, cam + 0x39Cu, 4u)) {
                wrf32(ctx, cam + 0x39Cu, g_cam.zoom_dist + 40.0f);
            }
        }
    }
    __orig_f_003CE914(ctx);
    if (ctx->exit == EXIT_NONE && g_update_matrices_cam >= 0x00100000u) {
        uint32_t cam = g_update_matrices_cam;
        g_update_matrices_cam = 0u;
        apply_camera_sprite_anchor_offset(ctx, cam);
    }
}

/* ============================================================================
 * Hook 1b: f_003F0E48 — MapCamera::UpdateSpriteParams(Camera *cam)
 * Vanilla computes cam+0x438..0x440 = (0, lerp(0.25, -0.0625), 0), assuming
 * MapActor::Draw's hardcoded +0.375 world +Z always points screen-down.
 * Overriding cam+0x438..0x440 after vanilla runs rotates & pitch-compensates
 * the sprite anchor along the live camera view ray so every unit sprite stays
 * centered on its ground reticle across all 360-deg rotations and pitch angles!
 * ============================================================================ */
void f_003F0E48(Context *ctx) {
    if (ctx->r[15] == 0x003F0E48u) {
        g_sprite_params_cam = ctx->r[0];
    }
    __orig_f_003F0E48(ctx);
    if (ctx->exit == EXIT_NONE && g_sprite_params_cam >= 0x00100000u) {
        uint32_t cam = g_sprite_params_cam;
        g_sprite_params_cam = 0u;
        apply_camera_sprite_anchor_offset(ctx, cam);
    }
}

/* ============================================================================
 * Hook 2: f_003F232C — MapCursor::MoveAnalog
 * Rotates Left Stick vector by camera_yaw so pushing Up always moves the cursor
 * straight forward into the screen regardless of 360° camera rotation!
 * ============================================================================ */
void f_003F232C(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x003F232Cu);
    if (is_entry) {
        g_pad_restore.active = false;
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_camera && g_cam.initialized && fabsf(g_cam.yaw_deg) > 0.25f) {
            uint32_t pad = rd32(ctx, FE_INPUT_PAD_PTR_ADDR);
            if (pad >= 0x00100000u && cam_writable(ctx, pad, 8u)) {
                uint32_t u0 = rd32(ctx, pad + 0x00u);
                uint32_t u4 = rd32(ctx, pad + 0x04u);
                float lx = u2f(u0);
                float ly = u2f(u4);
                if (fabsf(lx) > 1e-4f || fabsf(ly) > 1e-4f) {
                    float rlx = 0.0f, rly = 0.0f;
                    fe5e_cam_rotate_stick(lx, ly, g_cam.yaw_deg, &rlx, &rly);
                    g_pad_restore.active    = true;
                    g_pad_restore.is_analog = true;
                    g_pad_restore.pad_ptr   = pad;
                    g_pad_restore.orig_0    = u0;
                    g_pad_restore.orig_4    = u4;
                    wrf32(ctx, pad + 0x00u, rlx);
                    wrf32(ctx, pad + 0x04u, rly);
                }
            }
        }
    }

    __orig_f_003F232C(ctx);

    if (ctx->exit == EXIT_NONE && g_pad_restore.active && g_pad_restore.is_analog) {
        wr32(ctx, g_pad_restore.pad_ptr + 0x00u, g_pad_restore.orig_0);
        wr32(ctx, g_pad_restore.pad_ptr + 0x04u, g_pad_restore.orig_4);
        g_pad_restore.active = false;
    }
}

/* ============================================================================
 * Hook 3: f_003F2760 — MapCursor::MoveDPad
 * Rotates D-Pad cardinal input bits (0xF0) by the nearest 90° camera quadrant!
 * ============================================================================ */
void f_003F2760(Context *ctx) {
    bool is_entry = (ctx->r[15] == 0x003F2760u);
    if (is_entry) {
        g_pad_restore.active = false;
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_camera && g_cam.initialized) {
            uint32_t swap_cfg = rd32(ctx, FE_DPAD_SWAP_PTR_ADDR);
            bool swapped = (swap_cfg >= 0x00100000u && (rd32(ctx, swap_cfg) & 1u) != 0u);
            uint32_t pad = rd32(ctx, FE_INPUT_PAD_PTR_ADDR);
            if (!swapped && pad >= 0x00100000u && cam_writable(ctx, pad + 0x08u, 0x14u)) {
                uint32_t u8  = rd32(ctx, pad + 0x08u);
                uint32_t u18 = rd32(ctx, pad + 0x18u);
                uint32_t r8  = fe5e_cam_rotate_dpad_mask(u8, g_cam.yaw_deg);
                uint32_t r18 = fe5e_cam_rotate_dpad_mask(u18, g_cam.yaw_deg);
                if (r8 != u8 || r18 != u18) {
                    g_pad_restore.active    = true;
                    g_pad_restore.is_analog = false;
                    g_pad_restore.pad_ptr   = pad;
                    g_pad_restore.orig_8    = u8;
                    g_pad_restore.orig_18   = u18;
                    wr32(ctx, pad + 0x08u, r8);
                    wr32(ctx, pad + 0x18u, r18);
                }
            }
        }
    }

    __orig_f_003F2760(ctx);

    if (ctx->exit == EXIT_NONE && g_pad_restore.active && !g_pad_restore.is_analog) {
        wr32(ctx, g_pad_restore.pad_ptr + 0x08u, g_pad_restore.orig_8);
        wr32(ctx, g_pad_restore.pad_ptr + 0x18u, g_pad_restore.orig_18);
        g_pad_restore.active = false;
    }
}

/* ============================================================================
 * Hook 4: f_00282144 — MapActor::SetFacingFromVelocity(MapActor *actor, Vec3 *vel)
 * Records each unit's true world-space facing angle as it walks across the map
 * so units stay facing the direction they ended in (for visual consistency & flanking)!
 * ============================================================================ */
void f_00282144(Context *ctx) {
    if (ctx->r[15] == 0x00282144u) {
        uint32_t actor = ctx->r[0];
        uint32_t vel   = ctx->r[1];
        if (actor >= 0x00100000u && vel >= 0x00100000u && cam_readable(ctx, vel, 12u)) {
            uint32_t unit = rd32(ctx, actor);
            float vx = rdf32(ctx, vel + 0x00u);
            float vz = rdf32(ctx, vel + 0x08u);
            if (unit >= 0x00100000u && (vx * vx + vz * vz) > 1e-6f) {
                float deg = fe5e_cam_vel_to_world_deg(vx, vz);
                fe5e_facing_set(&g_facing, unit, deg);
            }
        }
    }
    __orig_f_00282144(ctx);
}

/* ============================================================================
 * Hooks 5 & 5b: f_003D0E7C (MapActor::Draw) + f_003DD6EC (UnitSprite::GetAnimFrame)
 * NON-MUTATING camera-relative sprite orientation!
 * Instead of writing actor+0x1C in guest RAM (which could leak if MapActor::Draw
 * yields on a GPU SVC / budget slice), f_003D0E7C merely sets g_drawing_actor_ptr
 * and f_003DD6EC overrides CPU registers r2 (anim_id) and r3 (frame) on the fly!
 * Guest MapActor RAM is NEVER mutated -> units can NEVER get stuck in a wrong facing!
 * ============================================================================ */
static uint32_t g_actor_hp_restore_unit = 0u;
static uint8_t  g_actor_hp_restore_val  = 0u;

void f_003D0E7C(Context *ctx) {
    if (ctx->r[15] == 0x003D0E7Cu) {
        g_drawing_actor_ptr     = ctx->r[0];
        g_drawing_render_ptr    = ctx->r[1];
        g_actor_hp_restore_unit = 0u;
        if (g_drawing_actor_ptr >= 0x00100000u && cam_readable(ctx, g_drawing_actor_ptr, 4u)) {
            uint32_t unit = rd32(ctx, g_drawing_actor_ptr);
            if (unit >= 0x00100000u && fe5e_downed_is_downed(unit) && cam_writable(ctx, unit + 0x8Fu, 1u)) {
                /* Temporarily display true 0 HP so overworld mini-HP bar renders completely empty! */
                uint8_t cur_hp = rd8(ctx, unit + 0x8Fu);
                if (cur_hp > 0u) {
                    g_actor_hp_restore_unit = unit;
                    g_actor_hp_restore_val  = cur_hp;
                    wr8(ctx, unit + 0x8Fu, 0u);
                }
            }
        }
    }
    __orig_f_003D0E7C(ctx);
    if (ctx->exit == EXIT_NONE) {
        if (g_actor_hp_restore_unit >= 0x00100000u) {
            wr8(ctx, g_actor_hp_restore_unit + 0x8Fu, g_actor_hp_restore_val);
            g_actor_hp_restore_unit = 0u;
            g_actor_hp_restore_val  = 0u;
        }
        uint32_t actor  = g_drawing_actor_ptr;
        uint32_t render = g_drawing_render_ptr;
        g_drawing_actor_ptr  = 0u;
        g_drawing_render_ptr = 0u;
        if (actor >= 0x00100000u && render >= 0x00100000u) {
            fe5e_free_move_on_actor_drawn(ctx, actor, render, __orig_f_003D0E7C);
        }
    }
}

void f_003DD6EC(Context *ctx) {
    if (ctx->r[15] == 0x003DD6ECu && g_drawing_actor_ptr >= 0x00100000u) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        uint32_t actor = g_drawing_actor_ptr;
        if (cfg && cfg->enable_free_camera && cam_readable(ctx, actor, 0x28u)) {
            uint32_t unit       = rd32(ctx, actor);
            int32_t  orig_anim  = (int32_t)ctx->r[2];
            uint32_t orig_frame = ctx->r[3];
            uint32_t actor_fl   = rd32(ctx, actor + 0x24u);
            bool     is_moving  = (actor_fl & 0x02u) != 0u;
            float    cam_yaw    = g_cam.initialized ? g_cam.yaw_deg : 0.0f;

            int32_t  new_anim  = orig_anim;
            uint32_t new_frame = orig_frame;

            if (is_moving && orig_anim >= 2 && orig_anim <= 9) {
                /* Walking: rotate world movement direction into camera-relative 8-way anim */
                float wdeg = fe5e_cam_anim_to_world_deg(orig_anim);
                new_anim = fe5e_cam_rel_deg_to_8way_walk_anim(wdeg - cam_yaw);
            } else if (!is_moving && (orig_anim == 6 || orig_anim == 7)) {
                /* Selected unit marching in place: orient to its persistent world facing relative to camera */
                float wdeg = fe5e_facing_get(&g_facing, unit, 0.0f);
                int c = fe5e_cam_rel_deg_to_cardinal_idle_anim(wdeg - cam_yaw);
                new_anim = (c == FE5E_ANIM_IDLE_SOUTH) ? orig_anim : c;
            } else if (!is_moving && orig_anim >= 0 && orig_anim <= 9) {
                /* Standing idle (including any stray non-moving direction): always derive cleanly from
                 * persistent world_facing - cam_yaw so returning the camera restores every unit identically! */
                float wdeg = fe5e_facing_get(&g_facing, unit, 0.0f);
                new_anim = fe5e_cam_rel_deg_to_cardinal_idle_anim(wdeg - cam_yaw);
                if (new_anim != FE5E_ANIM_IDLE_SOUTH) {
                    new_frame = 0u;
                }
            }

            ctx->r[2] = (uint32_t)new_anim;
            ctx->r[3] = new_frame;
        }
    }
    __orig_f_003DD6EC(ctx);
}

/* ============================================================================
 * Hook 6: f_0014A94C — MapActor::DepthSortComparator(MapActor *a, MapActor *b)
 * Replaces Awakening's fixed world-Z sort with true camera-forward depth sort
 * so foreground units ALWAYS draw cleanly in front of background units at 360°!
 * ============================================================================ */
void f_0014A94C(Context *ctx) {
    if (ctx->r[15] == 0x0014A94Cu) {
        const Fe5eDebugConfig *cfg = fe5e_debug_get();
        if (cfg && cfg->enable_free_camera && g_cam.initialized && fabsf(g_cam.yaw_deg) > 0.25f) {
            uint32_t a = ctx->r[0];
            uint32_t b = ctx->r[1];
            uint32_t mi = rd32(ctx, FE_MAP_INFO_PTR_ADDR);
            uint32_t cam = (mi >= 0x00100000u) ? rd32(ctx, mi + 0x14u) : 0u;
            if (a >= 0x00100000u && b >= 0x00100000u && cam >= 0x00100000u) {
                /* Camera forward unit vector at cam+0x24..0x2C (eye->target) */
                float fx = rdf32(ctx, cam + 0x24u);
                float fy = rdf32(ctx, cam + 0x28u);
                float fz = rdf32(ctx, cam + 0x2Cu);

                float ax = rdf32(ctx, a + 0x04u) + rdf32(ctx, a + 0x10u);
                float ay = rdf32(ctx, a + 0x08u) + rdf32(ctx, a + 0x14u);
                float az = rdf32(ctx, a + 0x0Cu) + rdf32(ctx, a + 0x18u);

                float bx = rdf32(ctx, b + 0x04u) + rdf32(ctx, b + 0x10u);
                float by = rdf32(ctx, b + 0x08u) + rdf32(ctx, b + 0x14u);
                float bz = rdf32(ctx, b + 0x0Cu) + rdf32(ctx, b + 0x18u);

                /* Smaller dot(pos, fwd) = closer to camera -> draws LAST (ascending sort returns 1 when a > b) */
                float da = ax * fx + ay * fy + az * fz;
                float db = bx * fx + by * fy + bz * fz;
                ctx->r[0]  = (da < db) ? 1u : 0u;
                ctx->r[15] = ctx->r[14];
                return;
            }
        }
    }
    __orig_f_0014A94C(ctx);
}
