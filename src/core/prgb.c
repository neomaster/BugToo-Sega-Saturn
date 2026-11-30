#include "prgb.h"
#include <stdlib.h>
#include <string.h>

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

int bt_prgb_decode(const uint8_t *item, size_t item_size, bt_prgb_image *out) {
    if (!item || !out || item_size <= 0x18u) return -1;
    memset(out, 0, sizeof(*out));

    uint32_t comp_sz = rd_be32(item);
    if (comp_sz == 0 || 0x18u + comp_sz > item_size) return -1;

    memcpy(out->name, item + 12, 12);
    out->name[12] = '\0';

    uint8_t *raw = (uint8_t *)malloc(BT_PRGB_RAW_BYTES);
    if (!raw) return -1;

    size_t got = bt_decomp_85d0(item + 0x18u, comp_sz, raw, BT_PRGB_RAW_BYTES);
    if (got != BT_PRGB_RAW_BYTES) {
        free(raw);
        return -1;
    }

    for (size_t i = 0; i < BT_FB_W * BT_FB_H; ++i) {
        uint16_t c = (uint16_t)(((uint16_t)raw[i * 2u] << 8) | (uint16_t)raw[i * 2u + 1u]);
        bt_rgb555_to_rgba(c, out->rgba + i * 4u);
    }
    free(raw);
    out->valid = 1;
    return 0;
}
