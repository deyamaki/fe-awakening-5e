#include "fe5e_camera.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static float clampf_cam(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float apply_stick_deadzone(float v, float dz) {
    float av = fabsf(v);
    if (av <= dz) return 0.0f;
    float norm = (av - dz) / (1.0f - dz);
    if (norm > 1.0f) norm = 1.0f;
    /* Smooth quadratic-linear blend for fine precision near center and crisp full-tilt speed */
    float shaped = norm * (0.45f + 0.55f * norm);
    return (v < 0.0f) ? -shaped : shaped;
}

float fe5e_cam_wrap_deg(float deg) {
    float r = fmodf(deg, 360.0f);
    if (r < 0.0f) r += 360.0f;
    if (r >= 360.0f) r -= 360.0f;
    return r;
}

float fe5e_cam_shortest_angle_delta(float from_deg, float to_deg) {
    float diff = fe5e_cam_wrap_deg(to_deg) - fe5e_cam_wrap_deg(from_deg);
    if (diff > 180.0f)  diff -= 360.0f;
    if (diff < -180.0f) diff += 360.0f;
    return diff;
}

void fe5e_cam_reset(Fe5eFreeCamState *cam) {
    if (!cam) return;
    memset(cam, 0, sizeof(*cam));
    cam->default_pitch = -50.0f;
    cam->default_zoom  = 16.0f;
    cam->pitch_deg     = cam->default_pitch;
    cam->target_pitch  = cam->default_pitch;
    cam->zoom_dist     = cam->default_zoom;
    cam->target_zoom   = cam->default_zoom;
}

void fe5e_cam_init_from_native(Fe5eFreeCamState *cam, float native_pitch, float native_zoom) {
    if (!cam) return;
    float p = (native_pitch <= -10.0f && native_pitch >= -89.0f) ? native_pitch : -50.0f;
    float z = (native_zoom >= 4.0f && native_zoom <= 50.0f) ? native_zoom : 16.0f;
    cam->initialized   = true;
    cam->default_pitch = p;
    cam->default_zoom  = z;
    cam->yaw_deg       = 0.0f;
    cam->target_yaw    = 0.0f;
    cam->pitch_deg     = p;
    cam->target_pitch  = p;
    cam->zoom_dist     = z;
    cam->target_zoom   = z;
    cam->last_native_zoom_target = z;
}

void fe5e_cam_request_reset_view(Fe5eFreeCamState *cam) {
    if (!cam || !cam->initialized) return;
    cam->target_yaw   = 0.0f;
    cam->target_pitch = cam->default_pitch;
    cam->target_zoom  = cam->default_zoom;
}

void fe5e_cam_step(
    Fe5eFreeCamState *cam,
    float right_x,
    float right_y,
    float zoom_input,
    float dt_sec
) {
    if (!cam || !cam->initialized) return;
    dt_sec = clampf_cam(dt_sec, 1.0f / 240.0f, 1.0f / 15.0f);

    float rx = apply_stick_deadzone(right_x, 0.14f);
    float ry = apply_stick_deadzone(right_y, 0.14f);
    float zi = apply_stick_deadzone(zoom_input, 0.12f);

    /* Responsive modern tactical-RPG speeds (BG3 / Three Houses feel) */
    const float yaw_speed_dps   = 115.0f; /* Full 360 in ~3.1s at full deflection */
    const float pitch_speed_dps = 68.0f;  /* Smooth tilt between overhead and low angle */
    const float zoom_speed_ups  = 16.0f;  /* Units per second */

    /* Right stick right (+rx) orbits camera right (counter-clockwise world -> +yaw) */
    cam->target_yaw   = fe5e_cam_wrap_deg(cam->target_yaw + rx * yaw_speed_dps * dt_sec);
    /* Right stick down (+ry) pitches more overhead (more negative pitch); up (-ry) lowers angle */
    cam->target_pitch = clampf_cam(cam->target_pitch - ry * pitch_speed_dps * dt_sec,
                                   FE5E_CAM_PITCH_MIN, FE5E_CAM_PITCH_MAX);
    cam->target_zoom  = clampf_cam(cam->target_zoom + zi * zoom_speed_ups * dt_sec,
                                   FE5E_CAM_ZOOM_MIN, FE5E_CAM_ZOOM_MAX);

    /* Exponential critically-damped smoothing (frame-rate independent!) */
    float alpha = 1.0f - expf(-16.0f * dt_sec);
    float dyaw = fe5e_cam_shortest_angle_delta(cam->yaw_deg, cam->target_yaw);
    if (fabsf(dyaw) < 0.02f) cam->yaw_deg = cam->target_yaw;
    else                     cam->yaw_deg = fe5e_cam_wrap_deg(cam->yaw_deg + dyaw * alpha);

    float dpitch = cam->target_pitch - cam->pitch_deg;
    if (fabsf(dpitch) < 0.02f) cam->pitch_deg = cam->target_pitch;
    else                       cam->pitch_deg += dpitch * alpha;

    float dzoom = cam->target_zoom - cam->zoom_dist;
    if (fabsf(dzoom) < 0.01f) cam->zoom_dist = cam->target_zoom;
    else                      cam->zoom_dist += dzoom * alpha;
}

void fe5e_cam_rotate_stick(float lx, float ly, float yaw_deg, float *out_lx, float *out_ly) {
    float rad = yaw_deg * (float)(M_PI / 180.0);
    float c = cosf(rad);
    float s = sinf(rad);
    /* Awakening moves cursor by (dx = +lx, dz = -ly).
     * At yaw, screen Right = (+cos, -sin), screen Forward = (-sin, -cos).
     * Therefore:
     *   rot_lx =  lx * cos(yaw) - ly * sin(yaw)
     *   rot_ly =  lx * sin(yaw) + ly * cos(yaw) */
    float rx =  lx * c - ly * s;
    float ry =  lx * s + ly * c;
    if (out_lx) *out_lx = rx;
    if (out_ly) *out_ly = ry;
}

uint32_t fe5e_cam_rotate_dpad_mask(uint32_t dpad_bits, float yaw_deg) {
    /* Bits: 0x10 = Right(+X), 0x20 = Left(-X), 0x40 = Up(-Z), 0x80 = Down(+Z) */
    uint32_t masked = dpad_bits & 0xF0u;
    if (masked == 0u) return dpad_bits;

    /* Snap yaw to nearest 90-degree quadrant:
     *   q=0 (  0 deg): U->U, R->R, D->D, L->L
     *   q=1 ( 90 deg): U->L, R->U, D->R, L->D
     *   q=2 (180 deg): U->D, R->L, D->U, L->R
     *   q=3 (270 deg): U->R, R->D, D->L, L->U */
    float w = fe5e_cam_wrap_deg(yaw_deg + 45.0f);
    int q = ((int)(w / 90.0f)) & 3;
    if (q == 0) return dpad_bits;

    /* Ring in CW order: Up(0x40), Right(0x10), Down(0x80), Left(0x20).
     * Rotating +90 deg shifts each input 1 step CCW (-1 mod 4) in world space! */
    static const uint32_t ring[4] = { 0x40u, 0x10u, 0x80u, 0x20u };
    uint32_t out = dpad_bits & ~0xF0u;
    for (int i = 0; i < 4; ++i) {
        if ((masked & ring[i]) != 0u) {
            int dst = (i - q) & 3;
            out |= ring[dst];
        }
    }
    return out;
}

void fe5e_cam_compute_sprite_offset(
    float cam_fwd_x,
    float cam_fwd_y,
    float cam_fwd_z,
    float *out_cam_off_x,
    float *out_cam_off_y,
    float *out_cam_off_z
) {
    /* cam_fwd points from camera eye -> target.
     * View-ray vector V = -cam_fwd points from ground anchor -> camera eye. */
    float len = sqrtf(cam_fwd_x * cam_fwd_x + cam_fwd_y * cam_fwd_y + cam_fwd_z * cam_fwd_z);
    float vx = 0.0f, vy = 0.76604444f, vz = 0.64278761f; /* Fallback: yaw=0, pitch=-50 deg */
    if (len > 1e-4f) {
        vx = -cam_fwd_x / len;
        vy = -cam_fwd_y / len;
        vz = -cam_fwd_z / len;
    }

    /* Horizontal camera-back unit vector Bh on the XZ ground plane (at yaw=0: (0, 0, +1)). */
    float hlen = sqrtf(vx * vx + vz * vz);
    float bhx = 0.0f, bhz = 0.0f;
    if (hlen > 1e-4f) {
        bhx = vx / hlen;
        bhz = vz / hlen;
    }

    /* Total desired world offset from unit ground anchor (wx, wy, wz):
     *   Delta = FE5E_SPRITE_GROUND_FORWARD_OFF * Bh + FE5E_SPRITE_RAY_BIAS * V
     * Properties:
     *   1. dot(Delta, cam_right) == 0 at all 360-deg yaw angles (zero sideways drift).
     *   2. Ray from eye through (P_ground + Delta) hits floor y=wy at P_ground + s_ground*Bh
     *      for ALL pitch angles (-18..-80 deg) because d_ray*V is parallel to the view ray.
     *   3. Delta.y = d_ray * sin(|pitch|) > 0 always, keeping sprites cleanly above terrain.
     * Subtract Awakening's hardcoded (0, 0, +0.375) from Z so MapActor::Draw & MapArrow::Draw
     * sum to the exact camera-aligned Delta. */
    float want_x = FE5E_SPRITE_GROUND_FORWARD_OFF * bhx + FE5E_SPRITE_RAY_BIAS * vx;
    float want_y = FE5E_SPRITE_RAY_BIAS * vy;
    float want_z = FE5E_SPRITE_GROUND_FORWARD_OFF * bhz + FE5E_SPRITE_RAY_BIAS * vz;

    if (out_cam_off_x) *out_cam_off_x = want_x;
    if (out_cam_off_y) *out_cam_off_y = want_y;
    if (out_cam_off_z) *out_cam_off_z = want_z - FE5E_VANILLA_SPRITE_Z_OFF;
}

void fe5e_facing_reset(Fe5eFacingTable *tbl) {
    if (!tbl) return;
    memset(tbl, 0, sizeof(*tbl));
}

void fe5e_facing_set(Fe5eFacingTable *tbl, uint32_t unit_ptr, float world_deg) {
    if (!tbl || unit_ptr == 0u) return;
    float w = fe5e_cam_wrap_deg(world_deg);
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        if (tbl->entries[i].unit_ptr == unit_ptr) {
            tbl->entries[i].world_deg = w;
            tbl->entries[i].has_moved = 1u;
            return;
        }
    }
    if (tbl->count < FE5E_MAX_FACING_UNITS) {
        tbl->entries[tbl->count].unit_ptr  = unit_ptr;
        tbl->entries[tbl->count].world_deg = w;
        tbl->entries[tbl->count].has_moved = 1u;
        tbl->count++;
    }
}

float fe5e_facing_get(const Fe5eFacingTable *tbl, uint32_t unit_ptr, float fallback_deg) {
    if (!tbl || unit_ptr == 0u) return fe5e_cam_wrap_deg(fallback_deg);
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        if (tbl->entries[i].unit_ptr == unit_ptr) {
            return tbl->entries[i].world_deg;
        }
    }
    return fe5e_cam_wrap_deg(fallback_deg);
}

float fe5e_cam_vel_to_world_deg(float vx, float vz) {
    /* 0 deg = South (+Z), 90 deg = East (+X), 180 deg = North (-Z), 270 deg = West (-X) */
    if (fabsf(vx) < 1e-5f && fabsf(vz) < 1e-5f) return 0.0f;
    float rad = atan2f(vx, vz);
    return fe5e_cam_wrap_deg(rad * (float)(180.0 / M_PI));
}

float fe5e_cam_anim_to_world_deg(int anim_id) {
    switch (anim_id) {
    case FE5E_ANIM_SOUTH: return 0.0f;
    case FE5E_ANIM_SE:    return 45.0f;
    case FE5E_ANIM_EAST:  return 90.0f;
    case FE5E_ANIM_NE:    return 135.0f;
    case FE5E_ANIM_NORTH: return 180.0f;
    case FE5E_ANIM_NW:    return 225.0f;
    case FE5E_ANIM_WEST:  return 270.0f;
    case FE5E_ANIM_SW:    return 315.0f;
    default:              return 0.0f;
    }
}

int fe5e_cam_rel_deg_to_cardinal_idle_anim(float rel_deg) {
    float w = fe5e_cam_wrap_deg(rel_deg);
    if (w >= 45.0f && w < 135.0f)  return FE5E_ANIM_EAST;       /* Screen Right */
    if (w >= 135.0f && w < 225.0f) return FE5E_ANIM_NORTH;      /* Back / Away */
    if (w >= 225.0f && w < 315.0f) return FE5E_ANIM_WEST;       /* Screen Left */
    return FE5E_ANIM_IDLE_SOUTH;                                /* Front / Classic idle */
}

int fe5e_cam_rel_deg_to_8way_walk_anim(float rel_deg) {
    float w = fe5e_cam_wrap_deg(rel_deg + 22.5f);
    int oct = ((int)(w / 45.0f)) & 7;
    static const int map[8] = {
        FE5E_ANIM_SOUTH, /* 0:   0 deg */
        FE5E_ANIM_SE,    /* 1:  45 deg */
        FE5E_ANIM_EAST,  /* 2:  90 deg */
        FE5E_ANIM_NE,    /* 3: 135 deg */
        FE5E_ANIM_NORTH, /* 4: 180 deg */
        FE5E_ANIM_NW,    /* 5: 225 deg */
        FE5E_ANIM_WEST,  /* 6: 270 deg */
        FE5E_ANIM_SW     /* 7: 315 deg */
    };
    return map[oct];
}
