#include "core/back_vdp2.h"
#include "core/bff.h"
#include "core/cdimage.h"
#include "core/prgb.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    const char *disc = getenv("BT_DISC");
    if (!disc || !disc[0]) disc = "Bug Too! (USA).cue";
    cdimage cd;
    char err[256] = {0};
    if (cd_open(&cd, disc, err, sizeof(err)) != 0) {
        fprintf(stderr, "cd_open failed: %s\n", err);
        return 1;
    }

    /* Test PRGB + BACK on DESERT1.BFF */
    size_t sz = 0;
    uint8_t *buf = cd_iso_read_all(&cd, "/DESERT1.BFF", &sz);
    if (!buf) return 1;
    bt_bff_archive arch;
    if (bt_bff_parse(buf, sz, &arch) != 0) return 1;

    const bt_bff_chunk *prgb_ch = bt_bff_find(&arch, "PRGB", 0);
    if (!prgb_ch || prgb_ch->count < 1) return 1;
    bt_prgb_image *img = (bt_prgb_image *)calloc(1u, sizeof(bt_prgb_image));
    if (!img || bt_prgb_decode(prgb_ch->items[0], prgb_ch->sizes[0], img) != 0 || !img->valid) {
        fprintf(stderr, "DESERT1 PRGB decode failed\n");
        return 1;
    }

    const bt_bff_chunk *back_ch = bt_bff_find(&arch, "BACK", 0);
    if (!back_ch || back_ch->count < 1) return 1;
    bt_back_set bs;
    if (bt_back_decode(back_ch->items[0], back_ch->sizes[0], &bs) != 0 || bs.layer_count < 1) {
        fprintf(stderr, "DESERT1 BACK decode failed\n");
        return 1;
    }
    bt_back_free(&bs);
    free(buf);

    /* Test TITLE.BFF 2-layer VDP2 BACK (titlec.bgr + titldrop.bgr) */
    buf = cd_iso_read_all(&cd, "/TITLE.BFF", &sz);
    if (!buf || bt_bff_parse(buf, sz, &arch) != 0) return 1;
    back_ch = bt_bff_find(&arch, "BACK", 0);
    if (!back_ch || bt_back_decode(back_ch->items[0], back_ch->sizes[0], &bs) != 0 || bs.layer_count != 2) {
        fprintf(stderr, "TITLE BACK expected 2 layers, got %d\n", bs.layer_count);
        return 1;
    }
    bt_back_render(&bs, img->rgba, BT_FB_W, BT_FB_H, 0, 0);
    unsigned logo_green = 0u;
    for (unsigned y = 40u; y < 140u; ++y) {
        for (unsigned x = 40u; x < 280u; ++x) {
            const uint8_t *px = img->rgba + ((size_t)y * BT_FB_W + x) * 4u;
            if (px[1] > 160u && px[1] > px[2] + 60u) logo_green++;
        }
    }
    if (logo_green < 500u) {
        fprintf(stderr, "TITLE VDP2 2x2 cell check failed: green_px=%u\n", logo_green);
        return 1;
    }
    bt_back_free(&bs);
    free(buf);
    free(img);
    cd_close(&cd);

    printf("test_prgb_back: PASS (DESERT1 PRGB 320x240 + TITLE 2-layer VDP2 BACK)\n");
    return 0;
}
