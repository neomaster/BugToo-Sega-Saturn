#include "upscale.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        ++a; ++b;
    }
    return *a == '\0' && *b == '\0';
}

const char *bt_upscale_name(bt_upscale_mode mode) {
    switch (mode) {
        case BT_UPSCALE_NEAREST: return "nearest";
        case BT_UPSCALE_SCALE2X: return "scale2x";
        case BT_UPSCALE_SCALE3X: return "scale3x";
        case BT_UPSCALE_XBR2X:   return "xbr2x";
        case BT_UPSCALE_XBR3X:   return "xbr3x";
        default:                 return "nearest";
    }
}

int bt_upscale_parse(const char *name, bt_upscale_mode *out) {
    if (!name || !out) return -1;
    if (ci_eq(name, "nearest")) { *out = BT_UPSCALE_NEAREST; return 0; }
    if (ci_eq(name, "scale2x")) { *out = BT_UPSCALE_SCALE2X; return 0; }
    if (ci_eq(name, "scale3x")) { *out = BT_UPSCALE_SCALE3X; return 0; }
    if (ci_eq(name, "xbr2x"))   { *out = BT_UPSCALE_XBR2X;   return 0; }
    if (ci_eq(name, "xbr3x"))   { *out = BT_UPSCALE_XBR3X;   return 0; }
    return -1;
}

unsigned bt_upscale_factor(bt_upscale_mode mode, unsigned requested_scale) {
    switch (mode) {
        case BT_UPSCALE_SCALE2X:
        case BT_UPSCALE_XBR2X:   return 2u;
        case BT_UPSCALE_SCALE3X:
        case BT_UPSCALE_XBR3X:   return 3u;
        default:
            if (requested_scale < 1u) return 1u;
            if (requested_scale > 4u) return 4u;
            return requested_scale;
    }
}

static uint32_t get_px(const uint8_t *src, int w, int h, int x, int y) {
    if (x < 0) x = 0; else if (x >= w) x = w - 1;
    if (y < 0) y = 0; else if (y >= h) y = h - 1;
    const uint8_t *p = src + ((size_t)y * (size_t)w + (size_t)x) * 4u;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put_px(uint8_t *dst, unsigned dw, unsigned x, unsigned y, uint32_t c) {
    uint8_t *p = dst + ((size_t)y * dw + x) * 4u;
    p[0] = (uint8_t)(c & 0xFFu);
    p[1] = (uint8_t)((c >> 8) & 0xFFu);
    p[2] = (uint8_t)((c >> 16) & 0xFFu);
    p[3] = 255u;
}

static unsigned color_dist(uint32_t a, uint32_t b) {
    int dr = (int)(a & 0xFFu) - (int)(b & 0xFFu);
    int dg = (int)((a >> 8) & 0xFFu) - (int)((b >> 8) & 0xFFu);
    int db = (int)((a >> 16) & 0xFFu) - (int)((b >> 16) & 0xFFu);
    return (unsigned)(abs(dr) * 2 + abs(dg) * 4 + abs(db));
}

static uint32_t blend_px(uint32_t a, uint32_t b, unsigned w_a, unsigned w_b) {
    unsigned tot = w_a + w_b;
    unsigned r = ((a & 0xFFu) * w_a + (b & 0xFFu) * w_b) / tot;
    unsigned g = (((a >> 8) & 0xFFu) * w_a + ((b >> 8) & 0xFFu) * w_b) / tot;
    unsigned bl = (((a >> 16) & 0xFFu) * w_a + ((b >> 16) & 0xFFu) * w_b) / tot;
    return (r & 0xFFu) | ((g & 0xFFu) << 8) | ((bl & 0xFFu) << 16) | 0xFF000000u;
}

void bt_upscale_rgba(const uint8_t *src, unsigned sw, unsigned sh,
                     uint8_t *dst, unsigned factor, bt_upscale_mode mode) {
    if (!src || !dst || sw == 0 || sh == 0 || factor == 0) return;
    unsigned dw = sw * factor;

    if (mode == BT_UPSCALE_NEAREST || factor == 1u) {
        for (unsigned y = 0; y < sh; ++y) {
            for (unsigned x = 0; x < sw; ++x) {
                uint32_t c = get_px(src, (int)sw, (int)sh, (int)x, (int)y);
                for (unsigned dy = 0; dy < factor; ++dy) {
                    for (unsigned dx = 0; dx < factor; ++dx) {
                        put_px(dst, dw, x * factor + dx, y * factor + dy, c);
                    }
                }
            }
        }
        return;
    }

    if (factor == 2u) {
        int is_xbr = (mode == BT_UPSCALE_XBR2X);
        for (unsigned y = 0; y < sh; ++y) {
            for (unsigned x = 0; x < sw; ++x) {
                uint32_t E = get_px(src, (int)sw, (int)sh, (int)x, (int)y);
                uint32_t B = get_px(src, (int)sw, (int)sh, (int)x, (int)y - 1);
                uint32_t H = get_px(src, (int)sw, (int)sh, (int)x, (int)y + 1);
                uint32_t D = get_px(src, (int)sw, (int)sh, (int)x - 1, (int)y);
                uint32_t F = get_px(src, (int)sw, (int)sh, (int)x + 1, (int)y);

                uint32_t e0 = E, e1 = E, e2 = E, e3 = E;
                if (B != H && D != F) {
                    if (!is_xbr) {
                        if (D == B) e0 = D;
                        if (B == F) e1 = F;
                        if (D == H) e2 = D;
                        if (H == F) e3 = F;
                    } else {
                        if (color_dist(D, B) < 48u && color_dist(E, B) > 24u) e0 = blend_px(D, E, 3, 1);
                        if (color_dist(B, F) < 48u && color_dist(E, F) > 24u) e1 = blend_px(F, E, 3, 1);
                        if (color_dist(D, H) < 48u && color_dist(E, D) > 24u) e2 = blend_px(D, E, 3, 1);
                        if (color_dist(H, F) < 48u && color_dist(E, H) > 24u) e3 = blend_px(F, E, 3, 1);
                    }
                }
                put_px(dst, dw, x * 2u,      y * 2u,      e0);
                put_px(dst, dw, x * 2u + 1u, y * 2u,      e1);
                put_px(dst, dw, x * 2u,      y * 2u + 1u, e2);
                put_px(dst, dw, x * 2u + 1u, y * 2u + 1u, e3);
            }
        }
        return;
    }

    /* factor == 3 (Scale3x / xBR3x) */
    int is_xbr = (mode == BT_UPSCALE_XBR3X);
    for (unsigned y = 0; y < sh; ++y) {
        for (unsigned x = 0; x < sw; ++x) {
            uint32_t A = get_px(src, (int)sw, (int)sh, (int)x - 1, (int)y - 1);
            uint32_t B = get_px(src, (int)sw, (int)sh, (int)x,     (int)y - 1);
            uint32_t C = get_px(src, (int)sw, (int)sh, (int)x + 1, (int)y - 1);
            uint32_t D = get_px(src, (int)sw, (int)sh, (int)x - 1, (int)y);
            uint32_t E = get_px(src, (int)sw, (int)sh, (int)x,     (int)y);
            uint32_t F = get_px(src, (int)sw, (int)sh, (int)x + 1, (int)y);
            uint32_t G = get_px(src, (int)sw, (int)sh, (int)x - 1, (int)y + 1);
            uint32_t H = get_px(src, (int)sw, (int)sh, (int)x,     (int)y + 1);
            uint32_t I = get_px(src, (int)sw, (int)sh, (int)x + 1, (int)y + 1);

            uint32_t o[9];
            for (int k = 0; k < 9; ++k) o[k] = E;

            if (B != H && D != F) {
                if (!is_xbr) {
                    if (D == B) o[0] = D;
                    if ((D == B && E != C) || (B == F && E != A)) o[1] = B;
                    if (B == F) o[2] = F;
                    if ((D == B && E != G) || (D == H && E != A)) o[3] = D;
                    if ((B == F && E != I) || (H == F && E != C)) o[5] = F;
                    if (D == H) o[6] = D;
                    if ((D == H && E != I) || (H == F && E != G)) o[7] = H;
                    if (H == F) o[8] = F;
                } else {
                    if (color_dist(D, B) < 56u && color_dist(E, B) > 28u) {
                        o[0] = blend_px(D, B, 1, 1);
                        o[1] = blend_px(B, E, 1, 2);
                        o[3] = blend_px(D, E, 1, 2);
                    }
                    if (color_dist(B, F) < 56u && color_dist(E, F) > 28u) {
                        o[2] = blend_px(B, F, 1, 1);
                        o[1] = blend_px(B, E, 1, 2);
                        o[5] = blend_px(F, E, 1, 2);
                    }
                    if (color_dist(D, H) < 56u && color_dist(E, D) > 28u) {
                        o[6] = blend_px(D, H, 1, 1);
                        o[3] = blend_px(D, E, 1, 2);
                        o[7] = blend_px(H, E, 1, 2);
                    }
                    if (color_dist(H, F) < 56u && color_dist(E, H) > 28u) {
                        o[8] = blend_px(H, F, 1, 1);
                        o[5] = blend_px(F, E, 1, 2);
                        o[7] = blend_px(H, E, 1, 2);
                    }
                }
            }
            for (unsigned dy = 0; dy < 3u; ++dy) {
                for (unsigned dx = 0; dx < 3u; ++dx) {
                    put_px(dst, dw, x * 3u + dx, y * 3u + dy, o[dy * 3u + dx]);
                }
            }
        }
    }
}
