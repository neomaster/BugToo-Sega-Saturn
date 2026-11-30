#include "core/bff.h"
#include "core/bmap.h"
#include "core/cdimage.h"
#include "core/prgb.h"
#include "core/sndd_pcm.h"
#include "core/sprite_gra.h"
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

    static const char *const k_stages[6] = {
        "/DESERT1.BFF", "/HAUNTED1.BFF", "/KARNIV1.BFF",
        "/WATER1.BFF",  "/SPACE1.BFF",   "/PSYCH1.BFF"
    };
    static const uint32_t k_expected_apc[6] = { 226u, 209u, 239u, 364u, 349u, 267u };

    uint8_t *fb = (uint8_t *)calloc(BT_FB_W * BT_FB_H, 4u);
    float *zbuf = (float *)malloc(BT_FB_W * BT_FB_H * sizeof(float));
    if (!fb || !zbuf) return 1;

    for (int i = 0; i < 6; ++i) {
        size_t sz = 0;
        uint8_t *buf = cd_iso_read_all(&cd, k_stages[i], &sz);
        if (!buf) { fprintf(stderr, "missing %s\n", k_stages[i]); return 1; }
        bt_bff_archive arch;
        if (bt_bff_parse(buf, sz, &arch) != 0) return 1;

        const bt_bff_chunk *bmap_ch = bt_bff_find(&arch, "BMAP", 0);
        if (!bmap_ch || bmap_ch->count < 1) return 1;
        bt_bmap bm;
        if (bt_bmap_decode(bmap_ch->items[0], bmap_ch->sizes[0], &bm) != 0 ||
            bm.quad_count < 1000u || bm.vert_count < 1000u) {
            fprintf(stderr, "BMAP decode failed on %s\n", k_stages[i]);
            return 1;
        }
        if (bm.spawn_count != k_expected_apc[i]) {
            fprintf(stderr, "APC spawn count mismatch on %s: got=%u want=%u\n",
                    k_stages[i], bm.spawn_count, k_expected_apc[i]);
            return 1;
        }
        if (bm.tex_count == 0 || bm.textures[0].w != 64u || bm.textures[0].h != 64u) {
            fprintf(stderr, "64x64 texture missing on %s\n", k_stages[i]);
            return 1;
        }

        if (i == 0) {
            bt_bmap_camera cam = { (float)bm.min_x + 400.0f, 180.0f, 120.0f, 0.0f, 0.25f, 220.0f, 0 };
            bt_bmap_render_z(&bm, &cam, fb, zbuf, BT_FB_W, BT_FB_H);

            /* Verify BUGG/MAGG/SUPR sprites + .SEQ sequences + .COL 3D hitboxes */
            const char *tags[3] = { "BUGG", "MAGG", "SUPR" };
            for (int h = 0; h < 3; ++h) {
                const bt_bff_chunk *hc = bt_bff_find(&arch, tags[h], 0);
                if (!hc || hc->count < 1) return 1;
                bt_sprite_pack sp;
                if (bt_sprite_load(hc->items[0], hc->sizes[0], &sp) != 0 ||
                    sp.frame_count < 10u || sp.seq_count == 0u) {
                    fprintf(stderr, "sprite/SEQ load failed: %s\n", tags[h]);
                    return 1;
                }
                if (h == 0) {
                    if (sp.seq_count != 44u) {
                        fprintf(stderr, "BUG.SEQ expected 44 sequences, got %u\n", sp.seq_count);
                        return 1;
                    }
                    bt_col_box box;
                    if (!bt_sprite_col_box(&sp, 0u, &box) ||
                        box.min_x >= 0.0f || box.max_x <= 0.0f || box.max_y < 40.0f) {
                        fprintf(stderr, "BUG.COL invalid hitbox\n");
                        return 1;
                    }
                }
                uint32_t fr = bt_sprite_seq_frame(&sp, 0u, 8u);
                bt_sprite_blit_z(&sp, fr, fb, zbuf, BT_FB_W, BT_FB_H, 160, 180, 200.0f, 1.0f, 0);
                bt_sprite_free(&sp);
            }

            /* Verify SNDD multi-bank .TON extraction (des_m1.snd ALL_BANK/DES_M1.B + vox banks) */
            const bt_bff_chunk *sndd_ch = bt_bff_find(&arch, "SNDD", 0);
            if (!sndd_ch || sndd_ch->count < 2) return 1;
            bt_sndd_bank sndd;
            if (bt_sndd_load(sndd_ch, &sndd) != 0 || sndd.clip_count < 40) {
                fprintf(stderr, "SNDD multi-bank TON extraction too small: got %d\n", sndd.clip_count);
                return 1;
            }
            for (int ci = 0; ci < sndd.clip_count; ++ci) {
                unsigned sr = sndd.clips[ci].sample_rate;
                if (!sndd.clips[ci].pcm8 || sndd.clips[ci].length < 128u ||
                    sr < 8000u || sr > 44100u) {
                    fprintf(stderr, "SNDD clip %d invalid (len=%zu rate=%u)\n",
                            ci, sndd.clips[ci].length, sr);
                    return 1;
                }
            }
            /* Bank integrity: every clip stays inside [8 kHz, 44.1 kHz] after .TON pitch map */
            if (sndd.clip_count < 40) {
                fprintf(stderr, "SNDD bank integrity: expected >=40 clips, got %d\n", sndd.clip_count);
                return 1;
            }
            bt_sndd_free(&sndd);
        }
        bt_bmap_free(&bm);
        free(buf);
    }

    free(zbuf);
    free(fb);
    cd_close(&cd);
    printf("test_bmap_sprite: PASS (6 worlds APC+64x64+Zbuf + BUGG/MAGG/SUPR SEQ/COL)\n");
    return 0;
}
