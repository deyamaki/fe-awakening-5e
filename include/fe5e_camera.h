#ifndef FE5E_CAMERA_H
#define FE5E_CAMERA_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FE5E_MAX_FACING_UNITS 128

/* Awakening MapActor sprite animation IDs (verified in f_003DD904 / f_0026C44C):
 *   0 = Idle Front (South, gentle breathing)
 *   1 = Idle Wait
 *   2 = West / Left  (270 deg)
 *   3 = East / Right (90 deg)
 *   4 = South / Down (0 deg)
 *   5 = North / Up   (180 deg)
 *   6 = South-West   (315 deg — also Selected Left)
 *   7 = South-East   (45 deg  — also Selected Right)
 *   8 = North-East   (135 deg)
 *   9 = North-West   (225 deg)
 */
#define FE5E_ANIM_IDLE_SOUTH 0
#define FE5E_ANIM_WEST       2
#define FE5E_ANIM_EAST       3
#define FE5E_ANIM_SOUTH      4
#define FE5E_ANIM_NORTH      5
#define FE5E_ANIM_SW         6
#define FE5E_ANIM_SE         7
#define FE5E_ANIM_NE         8
#define FE5E_ANIM_NW         9

/* Free tactical camera defaults and safe ergonomic bounds */
#define FE5E_CAM_PITCH_MIN   (-80.0f) /* High tactical overhead */
#define FE5E_CAM_PITCH_MAX   (-18.0f) /* Dramatic low-angle BG3 view */
#define FE5E_CAM_ZOOM_MIN    (6.5f)   /* Close-up tactical detail */
#define FE5E_CAM_ZOOM_MAX    (32.0f)  /* Full-map strategic overview */

/* Verified Awakening sprite billboard anchor constants:
 * MapActor::Draw (f_003D0E7C) adds static Vec3(0, 0, +0.375) @ 0x00505D00 plus cam+0x438..0x440,
 * and MapArrow::Draw (f_003F4914) adds +0.375 @ 0x004604B4 plus cam+0x438..0x440.
 * Keeping sprite feet anchored along the live camera view ray eliminates both
 * 360-degree yaw orbit drift and low/high pitch drift relative to ground reticles. */
#define FE5E_VANILLA_SPRITE_Z_OFF       (0.375f)
#define FE5E_SPRITE_GROUND_FORWARD_OFF  (0.12f)  /* Slight toward-camera foot seat so boots center on reticle */
#define FE5E_SPRITE_RAY_BIAS            (0.25f)  /* View-ray clearance above ground & slopes (zero screen drift) */

typedef struct Fe5eFreeCamState {
    bool  initialized;
    float yaw_deg;        /* Current smoothed horizontal orbit angle [0, 360) */
    float pitch_deg;      /* Current smoothed vertical tilt [-80, -18] */
    float zoom_dist;      /* Current smoothed orbit distance [6.5, 32.0] */

    float target_yaw;     /* Desired yaw [0, 360) */
    float target_pitch;   /* Desired pitch [-80, -18] */
    float target_zoom;    /* Desired zoom [6.5, 32.0] */

    float default_pitch;  /* Map's native default pitch captured at map init */
    float default_zoom;   /* Map's native default zoom captured at map init */
    float last_native_zoom_target; /* Tracks cam+0x410 so native zoom button still syncs */
} Fe5eFreeCamState;

typedef struct Fe5eUnitFacingEntry {
    uint32_t unit_ptr;
    float    world_deg;   /* 0=South(+Z), 90=East(+X), 180=North(-Z), 270=West(-X) */
    uint8_t  has_moved;   /* 1 once unit has moved or acted in this map */
} Fe5eUnitFacingEntry;

typedef struct Fe5eFacingTable {
    Fe5eUnitFacingEntry entries[FE5E_MAX_FACING_UNITS];
    uint32_t            count;
} Fe5eFacingTable;

/* Angle helpers */
float fe5e_cam_wrap_deg(float deg);
float fe5e_cam_shortest_angle_delta(float from_deg, float to_deg);

/* Camera lifecycle & control update */
void fe5e_cam_reset(Fe5eFreeCamState *cam);
void fe5e_cam_init_from_native(Fe5eFreeCamState *cam, float native_pitch, float native_zoom);
void fe5e_cam_request_reset_view(Fe5eFreeCamState *cam);

/*
 * Step free camera with normalized inputs in [-1, +1]:
 *   right_x:    +1 orbits right (clockwise around map), -1 orbits left
 *   right_y:    +1 pushes stick down (tilts pitch higher/overhead), -1 pushes up (tilts lower)
 *   zoom_input: +1 zooms out, -1 zooms in
 *   dt_sec:     frame delta time (clamped safely to [1/240, 1/15])
 */
void fe5e_cam_step(
    Fe5eFreeCamState *cam,
    float right_x,
    float right_y,
    float zoom_input,
    float dt_sec
);

/* Camera-relative cursor movement transforms */
void fe5e_cam_rotate_stick(float lx, float ly, float yaw_deg, float *out_lx, float *out_ly);
uint32_t fe5e_cam_rotate_dpad_mask(uint32_t dpad_bits, float yaw_deg);

/* Camera-consistent billboard sprite world offset (compensates hardcoded +0.375 world +Z) */
void fe5e_cam_compute_sprite_offset(
    float cam_fwd_x,
    float cam_fwd_y,
    float cam_fwd_z,
    float *out_cam_off_x,
    float *out_cam_off_y,
    float *out_cam_off_z
);

/* Persistent unit world-facing table & camera-relative sprite direction mapping */
void  fe5e_facing_reset(Fe5eFacingTable *tbl);
void  fe5e_facing_set(Fe5eFacingTable *tbl, uint32_t unit_ptr, float world_deg);
float fe5e_facing_get(const Fe5eFacingTable *tbl, uint32_t unit_ptr, float fallback_deg);

float fe5e_cam_vel_to_world_deg(float vx, float vz);
float fe5e_cam_anim_to_world_deg(int anim_id);
int   fe5e_cam_rel_deg_to_cardinal_idle_anim(float rel_deg);
int   fe5e_cam_rel_deg_to_8way_walk_anim(float rel_deg);

#ifdef __cplusplus
}
#endif

#endif /* FE5E_CAMERA_H */
