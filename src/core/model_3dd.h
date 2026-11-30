#ifndef BT_MODEL_3DD_H
#define BT_MODEL_3DD_H

#include "bmap.h"
#include <stddef.h>
#include <stdint.h>

/*
 * Bug Too! .3DD 3D Actor/Platform Model Decoder & Z-buffer Renderer (ACTR type == 3).
 *
 * Verified across all 6 worlds (DESERT1 15/15, HAUNTED1 6/6, KARNIV1 16/16,
 * WATER1 4/4, SPACE1 10/10, PSYCH1 15/15):
 *   - Sub-item header (0x24 bytes): actor_id, actor_type=3, flags, payload_size, name
 *   - Payload header (0x44 bytes):
 *       +0x00: quad_off (0x44), +0x04: quad_count (20B/quad, identical to .BUM)
 *       +0x08: vert_off,        +0x0C: vert_count (14B/vert, identical to .BUM)
 */

typedef struct {
    char name[16];
    uint32_t actor_id;
    bt_bmap_vert *verts;
    uint32_t vert_count;
    bt_bmap_quad *quads;
    uint32_t quad_count;
    int16_t min_x, max_x;
    int16_t min_y, max_y;
    int16_t min_z, max_z;
    int valid;
} bt_model_3dd;

int  bt_model_3dd_load(const uint8_t *item, size_t item_size, bt_model_3dd *out);
void bt_model_3dd_free(bt_model_3dd *m);

/* Query top surface Y of a 3DD model placed at (mx, my, mz) for player at (px, pz). */
int bt_model_3dd_top_y(const bt_model_3dd *m, float mx, float my, float mz,
                       float px, float pz, float max_y, float *out_y);

/* Render 3DD model placed at world (wx, wy, wz) into Z-buffered framebuffer using BMAP textures. */
void bt_model_3dd_render_z(const bt_model_3dd *m, const bt_bmap *bm, const bt_bmap_camera *cam,
                           float wx, float wy, float wz,
                           uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h);

#endif
