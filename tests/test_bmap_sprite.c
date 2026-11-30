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
            /* DESERT1.BFF must yield >=40 valid clips; each sample_rate in [8000, 44100] */
            for (int ci = 0; ci < sndd.clip_count; ++ci) {
                unsigned sr = sndd.clips[ci].sample_rate;
                if (!sndd.clips[ci].pcm8 || sndd.clips[ci].length < 128u) {
                    fprintf(stderr, "SNDD clip %d missing PCM (len=%zu)\n",
                            ci, sndd.clips[ci].length);
                    bt_sndd_free(&sndd);
                    return 1;
                }
                if (sr < 8000u || sr > 44100u) {
                    fprintf(stderr, "SNDD clip %d sample_rate out of range: %u (want [8000,44100])\n",
                            ci, sr);
                    bt_sndd_free(&sndd);
                    return 1;
                }
            }
            if (sndd.clip_count < 40) {
                fprintf(stderr, "SNDD bank integrity: expected >=40 clips, got %d\n", sndd.clip_count);
                bt_sndd_free(&sndd);
                return 1;
            }
            bt_sndd_free(&sndd);
        }
        if (i == 1) {
            /* Verify VDP1 SPD=0 color-key 0 transparency decoding on HAUNTED1.BFF */
            int saw_transparent_key0 = 0;
            for (uint32_t ti = 0; ti < bm.tex_count && !saw_transparent_key0; ++ti) {
                const bt_bmap_tex *tex = &bm.textures[ti];
                if (!tex->indices || !tex->pixels_rgba) {
                    fprintf(stderr, "HAUNTED1 texture %u missing indices/pixels\n", ti);
                    return 1;
                }
                for (unsigned p = 0; p < tex->w * tex->h; ++p) {
                    if (tex->indices[p] == 0u) {
                        if (tex->pixels_rgba[p * 4u + 3u] != 0u) {
                            fprintf(stderr, "HAUNTED1 color-key 0 rendered opaque on tex %u\n", ti);
                            return 1;
                        }
                        saw_transparent_key0 = 1;
                    }
                }
            }
            if (!saw_transparent_key0) {
                fprintf(stderr, "HAUNTED1 expected transparent index-0 pixels\n");
                return 1;
            }
        }
        bt_bmap_free(&bm);
        free(buf);
    }

    /* Synthetic verify: transparent alpha=0 pixels leave framebuffer & Z-buffer untouched */
    {
        bt_bmap_vert qv[4] = {
            { -64,  64, 100 }, {  64,  64, 100 },
            {  64, -64, 100 }, { -64, -64, 100 }
        };
        bt_bmap_quad qq = { { 0, 1, 2, 3 }, 0, 0, -256, 1, 0, 0, 0 };
        bt_bmap_tex ztex = {0};
        ztex.w = 64u;
        ztex.h = 64u;
        ztex.pixels_rgba = (uint8_t *)calloc(64u * 64u * 4u, 1u); /* alpha = 0 everywhere */
        ztex.indices = (uint8_t *)calloc(64u * 64u, 1u);
        if (!ztex.pixels_rgba || !ztex.indices) return 1;

        for (size_t p = 0; p < BT_FB_W * BT_FB_H; ++p) {
            fb[p * 4u + 0u] = 11u;
            fb[p * 4u + 1u] = 22u;
            fb[p * 4u + 2u] = 33u;
            fb[p * 4u + 3u] = 255u;
            zbuf[p] = 500.0f;
        }
        bt_bmap_camera cam = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 220.0f, 0 };
        bt_bmap_draw_quad_z(qv, 4u, &qq, &ztex, 1u, &cam, 0.0f, 0.0f, 0.0f, fb, zbuf, BT_FB_W, BT_FB_H);
        size_t center = ((size_t)(BT_FB_H / 2u) * BT_FB_W + (size_t)(BT_FB_W / 2u));
        if (fb[center * 4u + 0u] != 11u || fb[center * 4u + 1u] != 22u ||
            fb[center * 4u + 2u] != 33u || zbuf[center] != 500.0f) {
            fprintf(stderr, "Transparent VDP1 pixel overwrote fb or zbuf!\n");
            free(ztex.pixels_rgba);
            free(ztex.indices);
            return 1;
        }
        free(ztex.pixels_rgba);
        free(ztex.indices);
    }

    free(zbuf);
    free(fb);
    cd_close(&cd);
    printf("test_bmap_sprite: PASS (6 worlds APC+64x64+Zbuf+ColorKey0 + BUGG/MAGG/SUPR SEQ/COL)\n");
    return 0;
}
