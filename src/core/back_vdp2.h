#ifndef BT_BACK_VDP2_H
#define BT_BACK_VDP2_H

#include "bff.h"
#include <stddef.h>
#include <stdint.h>

#define BT_BACK_MAX_LAYERS 4

typedef struct {
    char name[16];
    uint32_t layer_id;
    unsigned width;
    unsigned height;
    uint8_t *rgba; /* width * height * 4 */
} bt_back_layer;

typedef struct {
    bt_back_layer layers[BT_BACK_MAX_LAYERS];
    int layer_count;
} bt_back_set;

int bt_back_decode(const uint8_t *item, size_t item_size, bt_back_set *out);
void bt_back_free(bt_back_set *bs);

/* Render stacked VDP2 BACK layers into a 320x240 RGBA framebuffer with parallax scroll. */
void bt_back_render(const bt_back_set *bs, uint8_t *fb_rgba, unsigned fb_w, unsigned fb_h,
                    int scroll_x, int scroll_y);

#endif
