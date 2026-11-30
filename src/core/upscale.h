#ifndef BT_UPSCALE_H
#define BT_UPSCALE_H

#include <stdint.h>

typedef enum {
    BT_UPSCALE_NEAREST = 0,
    BT_UPSCALE_SCALE2X = 1,
    BT_UPSCALE_SCALE3X = 2,
    BT_UPSCALE_XBR2X   = 3,
    BT_UPSCALE_XBR3X   = 4
} bt_upscale_mode;

const char *bt_upscale_name(bt_upscale_mode mode);
int bt_upscale_parse(const char *name, bt_upscale_mode *out);
unsigned bt_upscale_factor(bt_upscale_mode mode, unsigned requested_scale);

void bt_upscale_rgba(const uint8_t *src, unsigned sw, unsigned sh,
                     uint8_t *dst, unsigned factor, bt_upscale_mode mode);

#endif
