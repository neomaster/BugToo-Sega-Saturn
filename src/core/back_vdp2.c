#include "back_vdp2.h"
#include "prgb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static int decode_single_bgr(const uint8_t *sub, size_t sub_size, uint32_t layer_id,
                             const char *name, bt_back_layer *out) {
    if (sub_size < 0x3Cu) return -1;
    /* Directory entries inside .bgr payload (relative to sub):
     *   +0x00: CHA name[12], +0x0C: cha_off, +0x10: cha_sz
     *   +0x14: MAP name[12], +0x20: map_off, +0x24: map_sz
     *   +0x28: SPL name[12], +0x34: spl_off, +0x38: spl_sz
     */
    uint32_t cha_off = rd_be32(sub + 0x0C);
    uint32_t cha_sz  = rd_be32(sub + 0x10);
    uint32_t map_off = rd_be32(sub + 0x20);
    uint32_t map_sz  = rd_be32(sub + 0x24);
    uint32_t spl_off = rd_be32(sub + 0x34);
    uint32_t spl_sz  = rd_be32(sub + 0x38);

    if ((size_t)cha_off + cha_sz > sub_size ||
        (size_t)map_off + map_sz > sub_size ||
        (size_t)spl_off + spl_sz > sub_size ||
        map_sz < 8u || spl_sz < 2u) {
        return -1;
    }

    const uint8_t *cha = sub + cha_off;
    const uint8_t *map = sub + map_off;
    const uint8_t *spl = sub + spl_off;

    unsigned tw = rd_be16(map + 0);
    unsigned th = rd_be16(map + 2);
    unsigned mw = rd_be16(map + 4);
    unsigned mh = rd_be16(map + 6);
    if (tw == 0 || th == 0 || mw == 0 || mh == 0 || tw > 32 || th > 32 || mw > 256 || mh > 256) {
        return -1;
    }
    if (8u + (size_t)mw * mh * 2u > map_sz) return -1;

    unsigned pal_entries = (unsigned)(spl_sz / 2u);
    if (pal_entries > 256u) pal_entries = 256u;
    uint8_t pal[256][4];
    memset(pal, 0, sizeof(pal));
    for (unsigned i = 0; i < pal_entries; ++i) {
        uint16_t c = rd_be16(spl + i * 2u);
        bt_rgb555_to_rgba(c, pal[i]);
    }
    pal[0][3] = 0u; /* Index 0 transparent for VDP2 overlay layers */

    unsigned img_w = mw * tw;
    unsigned img_h = mh * th;
    uint8_t *rgba = (uint8_t *)calloc((size_t)img_w * img_h, 4u);
    if (!rgba) return -1;

    size_t tile_bytes_8bpp = (size_t)tw * th;
    size_t tile_bytes_4bpp = tile_bytes_8bpp / 2u;
    int is_4bpp = (pal_entries <= 16u && cha_sz < tile_bytes_8bpp * (mw * mh / 2u + 1u));

    for (unsigned ty = 0; ty < mh; ++ty) {
        for (unsigned tx = 0; tx < mw; ++tx) {
            uint16_t entry = rd_be16(map + 8u + ((size_t)ty * mw + tx) * 2u);
            unsigned tid = entry & 0x3FFFu;
            size_t tstride = is_4bpp ? tile_bytes_4bpp : tile_bytes_8bpp;
            size_t toff = (size_t)tid * tstride;
            if (toff + tstride > cha_sz) continue;

            const uint8_t *td = cha + toff;
            int vdp2_2x2_cells = (tw == 16u && th == 16u);
            for (unsigned py = 0; py < th; ++py) {
                unsigned dy = ty * th + py;
                for (unsigned px = 0; px < tw; ++px) {
                    unsigned dx = tx * tw + px;
                    /* Saturn VDP2 16x16 patterns store 2x2 row-major 8x8 character cells (FUN_0600a510) */
                    size_t pidx_in_tile = vdp2_2x2_cells
                        ? (size_t)(((py >> 3) * 2u + (px >> 3)) * 64u + (py & 7u) * 8u + (px & 7u))
                        : ((size_t)py * tw + px);
                    uint8_t idx;
                    if (is_4bpp) {
                        uint8_t byte = td[pidx_in_tile / 2u];
                        idx = ((px & 1u) == 0) ? (uint8_t)(byte >> 4) : (uint8_t)(byte & 0x0Fu);
                    } else {
                        idx = td[pidx_in_tile];
                    }
                    uint8_t *dst = rgba + ((size_t)dy * img_w + dx) * 4u;
                    memcpy(dst, pal[idx], 4u);
                }
            }
        }
    }

    memset(out, 0, sizeof(*out));
    snprintf(out->name, sizeof(out->name), "%.15s", name);
    out->layer_id = layer_id;
    out->width = img_w;
    out->height = img_h;
    out->rgba = rgba;
    return 0;
}

int bt_back_decode(const uint8_t *item, size_t item_size, bt_back_set *out) {
    if (!item || !out) return -1;
    memset(out, 0, sizeof(*out));

    /* Stacked .bgr records terminated by 0x454E4442 ("ENDB") as seen in 0.BIN @ 0x06016BF0 */
    size_t pos = 0;
    while (pos + 4u <= item_size && out->layer_count < BT_BACK_MAX_LAYERS) {
        uint32_t lid = rd_be32(item + pos);
        if (lid == 0x454E4442u) break; /* "ENDB" */
        if (pos + 0x1Cu > item_size) break;
        uint32_t sub_sz = rd_be32(item + pos + 4u);
        char name[16];
        memcpy(name, item + pos + 16u, 12u);
        name[12] = '\0';
        size_t sub_start = pos + 0x1Cu;
        if (sub_sz == 0 || sub_start + sub_sz > item_size) break;

        if (decode_single_bgr(item + sub_start, sub_sz, lid, name,
                              &out->layers[out->layer_count]) == 0) {
            out->layer_count++;
        }
        pos = sub_start + sub_sz;
    }
    return (out->layer_count > 0) ? 0 : -1;
}

void bt_back_free(bt_back_set *bs) {
    if (!bs) return;
    for (int i = 0; i < bs->layer_count; ++i) {
        free(bs->layers[i].rgba);
        bs->layers[i].rgba = NULL;
    }
    bs->layer_count = 0;
}

void bt_back_render(const bt_back_set *bs, uint8_t *fb_rgba, unsigned fb_w, unsigned fb_h,
                    int scroll_x, int scroll_y) {
    if (!bs || !fb_rgba || bs->layer_count <= 0) return;
    for (int li = bs->layer_count - 1; li >= 0; --li) {
        const bt_back_layer *L = &bs->layers[li];
        if (!L->rgba || L->width == 0 || L->height == 0) continue;
        int div = (li == bs->layer_count - 1) ? 2 : 1;
        int sx0 = (scroll_x / div);
        int sy0 = (scroll_y / div);
        for (unsigned y = 0; y < fb_h; ++y) {
            int sy = (int)y + sy0;
            sy %= (int)L->height;
            if (sy < 0) sy += (int)L->height;
            for (unsigned x = 0; x < fb_w; ++x) {
                int sx = (int)x + sx0;
                sx %= (int)L->width;
                if (sx < 0) sx += (int)L->width;
                const uint8_t *src = L->rgba + ((size_t)sy * L->width + (size_t)sx) * 4u;
                uint8_t *dst = fb_rgba + ((size_t)y * fb_w + x) * 4u;
                if (li == bs->layer_count - 1 || src[3] != 0) {
                    dst[0] = src[0];
                    dst[1] = src[1];
                    dst[2] = src[2];
                    dst[3] = 255u;
                }
            }
        }
    }
}
