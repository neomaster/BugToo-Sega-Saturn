#ifndef BT_PRGB_H
#define BT_PRGB_H

#include "bff.h"
#include <stddef.h>
#include <stdint.h>

#define BT_FB_W 320u
#define BT_FB_H 240u
#define BT_PRGB_RAW_BYTES (BT_FB_W * BT_FB_H * 2u)

/* Convert Sega Saturn big-endian RGB555 (0x8000 | B5<<10 | G5<<5 | R5) to RGBA8888. */
static inline void bt_rgb555_to_rgba(uint16_t c, uint8_t out[4]) {
    uint8_t r5 = (uint8_t)(c & 0x1Fu);
    uint8_t g5 = (uint8_t)((c >> 5) & 0x1Fu);
    uint8_t b5 = (uint8_t)((c >> 10) & 0x1Fu);
    out[0] = (uint8_t)((r5 << 3) | (r5 >> 2));
    out[1] = (uint8_t)((g5 << 3) | (g5 >> 2));
    out[2] = (uint8_t)((b5 << 3) | (b5 >> 2));
    out[3] = 255u;
}

typedef struct {
    char name[16];
    uint8_t rgba[BT_FB_W * BT_FB_H * 4u];
    int valid;
} bt_prgb_image;

/* Decode a single PRGB chunk sub-item (0x18 header + 0x060085D0 compressed 320x240 RGB555). */
int bt_prgb_decode(const uint8_t *item, size_t item_size, bt_prgb_image *out);

#endif
