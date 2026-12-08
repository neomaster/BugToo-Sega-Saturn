#include "core/bff.h"
#include "core/cdimage.h"
#include "core/duck_avi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    const char *disc = getenv("BT_DISC");
    if (!disc || !disc[0]) disc = "Bug Too! (USA).cue";
    cdimage cd;
    char err[256] = {0};
    if (cd_open(&cd, disc, err, sizeof(err)) != 0) {
        fprintf(stderr, "cd_open failed: %s\n", err);
        return 1;
    }

    /* Extract authentic Saturn TM1 tables directly from DUCKPLAY.BFF LBIN (duck5.bin) */
    size_t dp_sz = 0;
    uint8_t *dp_raw = cd_iso_read_all(&cd, "/DUCKPLAY.BFF", &dp_sz);
    if (!dp_raw) { fprintf(stderr, "missing DUCKPLAY.BFF\n"); return 1; }
    bt_bff_archive dp_arch;
    if (bt_bff_parse(dp_raw, dp_sz, &dp_arch) != 0) return 1;
    const bt_bff_chunk *lbin = bt_bff_find(&dp_arch, "LBIN", 0);
    if (!lbin || lbin->count < 1) return 1;

    bt_duck_tm1_tables tbl;
    if (bt_duck_tables_from_lbin(lbin->items[0], lbin->sizes[0], &tbl) != 0 ||
        !tbl.from_duckplay || tbl.ydt[2][7] != -94 || tbl.fat_ydt[0][6] != 235) {
        fprintf(stderr, "DUCKPLAY TM1 table extraction failed\n");
        free(dp_raw);
        return 1;
    }
    free(dp_raw);

    /* INTRO2.AVI + world intros (no BUG1.AVI on disc; RUINS/HAUNT cover Duck family) */
    static const char *const k_avis[] = { "/INTRO2.AVI", "/RUINS.AVI", "/HAUNT.AVI" };
    for (size_t i = 0; i < sizeof(k_avis) / sizeof(k_avis[0]); ++i) {
        size_t sz = 0;
        uint8_t *buf = cd_iso_read_all(&cd, k_avis[i], &sz);
        if (!buf) { fprintf(stderr, "missing %s\n", k_avis[i]); return 1; }
        bt_duck_avi avi;
        if (bt_duck_avi_open_tables(&avi, buf, sz, &tbl) != 0) {
            fprintf(stderr, "bt_duck_avi_open_tables failed on %s\n", k_avis[i]);
            free(buf);
            return 1;
        }
        if (strcmp(avi.vcodec, "DUCK") != 0 || avi.audio_tag != 0x0062u ||
            !avi.tables.from_duckplay || avi.width != 280u || avi.height != 152u ||
            avi.pcm_samples < 10000u) {
            fprintf(stderr, "unexpected AVI metadata on %s\n", k_avis[i]);
            bt_duck_avi_close(&avi);
            free(buf);
            return 1;
        }
        /* Explicit A/V sync: us_per_frame > 0, pcm_rate == 44100, stereo PCM present */
        if (!(avi.us_per_frame > 0u)) {
            fprintf(stderr, "us_per_frame not > 0 on %s\n", k_avis[i]);
            bt_duck_avi_close(&avi);
            free(buf);
            return 1;
        }
        if (avi.pcm_rate != 44100u) {
            fprintf(stderr, "pcm_rate != 44100 on %s (got %u)\n", k_avis[i], avi.pcm_rate);
            bt_duck_avi_close(&avi);
            free(buf);
            return 1;
        }
        if (avi.pcm_channels != 2u || !avi.pcm || avi.pcm_samples < 2u) {
            fprintf(stderr, "stereo PCM missing on %s (ch=%u pcm=%p samples=%zu)\n",
                    k_avis[i], avi.pcm_channels, (void *)avi.pcm, avi.pcm_samples);
            bt_duck_avi_close(&avi);
            free(buf);
            return 1;
        }
        {
            int pcm_nonzero = 0;
            size_t ncheck = avi.pcm_samples < 4096u ? avi.pcm_samples : 4096u;
            for (size_t s = 0; s < ncheck; ++s) {
                if (avi.pcm[s] != 0) { pcm_nonzero = 1; break; }
            }
            if (!pcm_nonzero) {
                fprintf(stderr, "PCM stereo samples all zero on %s\n", k_avis[i]);
                bt_duck_avi_close(&avi);
                free(buf);
                return 1;
            }
        }
        for (int f = 0; f < 5; ++f) {
            if (bt_duck_avi_step(&avi) != 0) break;
            if (i == 0 && f == 0) {
                /* Verify INTRO2.AVI frame 0 exact top-left RGB555->RGB24 pixels and mean RGB */
                static const uint8_t exp_top4[12] = {
                    57u, 49u, 198u,
                    33u, 24u, 173u,
                    49u, 41u, 198u,
                    41u, 33u, 189u
                };
                if (memcmp(avi.frame_rgb, exp_top4, sizeof(exp_top4)) != 0) {
                    fprintf(stderr, "INTRO2.AVI frame 0 top-left pixel mismatch\n");
                    bt_duck_avi_close(&avi);
                    free(buf);
                    return 1;
                }
                uint64_t sum_r = 0, sum_g = 0, sum_b = 0;
                size_t npx = (size_t)avi.width * avi.height;
                for (size_t p = 0; p < npx; ++p) {
                    sum_r += avi.frame_rgb[p * 3u + 0u];
                    sum_g += avi.frame_rgb[p * 3u + 1u];
                    sum_b += avi.frame_rgb[p * 3u + 2u];
                }
                double mr = (double)sum_r / (double)npx;
                double mg = (double)sum_g / (double)npx;
                double mb = (double)sum_b / (double)npx;
                if (mr < 79.3 || mr > 80.3 || mg < 92.6 || mg > 93.6 || mb < 144.4 || mb > 145.4) {
                    fprintf(stderr, "INTRO2.AVI frame 0 mean RGB mismatch: %.3f %.3f %.3f\n", mr, mg, mb);
                    bt_duck_avi_close(&avi);
                    free(buf);
                    return 1;
                }
            }
        }
        if (i == 0) {
            for (int f = 5; f <= 21; ++f) {
                if (bt_duck_avi_step(&avi) != 0) {
                    fprintf(stderr, "INTRO2.AVI failed stepping to frame 21\n");
                    bt_duck_avi_close(&avi);
                    free(buf);
                    return 1;
                }
            }
            uint64_t sum_r = 0, sum_g = 0, sum_b = 0;
            size_t npx = (size_t)avi.width * avi.height;
            for (size_t p = 0; p < npx; ++p) {
                sum_r += avi.frame_rgb[p * 3u + 0u];
                sum_g += avi.frame_rgb[p * 3u + 1u];
                sum_b += avi.frame_rgb[p * 3u + 2u];
            }
            double mr = (double)sum_r / (double)npx;
            double mg = (double)sum_g / (double)npx;
            double mb = (double)sum_b / (double)npx;
            if (mr < 79.9 || mr > 80.9 || mg < 93.0 || mg > 94.0 || mb < 143.1 || mb > 144.1) {
                fprintf(stderr, "INTRO2.AVI frame 21 mean RGB mismatch: %.3f %.3f %.3f\n", mr, mg, mb);
                bt_duck_avi_close(&avi);
                free(buf);
                return 1;
            }
        }
        if (avi.frames_decoded < 3u) {
            bt_duck_avi_close(&avi);
            free(buf);
            return 1;
        }
        /* Decoded RGB pixels must be non-null after TM1 (intra + delta frames) */
        {
            int rgb_nonzero = 0;
            if (avi.frame_rgb && avi.frame_rgb_size > 0) {
                for (size_t p = 0; p < avi.frame_rgb_size; ++p) {
                    if (avi.frame_rgb[p] != 0) { rgb_nonzero = 1; break; }
                }
            }
            if (!rgb_nonzero) {
                fprintf(stderr, "decoded RGB pixels all zero on %s\n", k_avis[i]);
                bt_duck_avi_close(&avi);
                free(buf);
                return 1;
            }
        }
        bt_duck_avi_close(&avi);
        free(buf);
    }

    cd_close(&cd);
    printf("test_duck_avi: PASS (DUCKPLAY.BFF TM1 tables + DK3 0x0062 stereo + A/V sync)\n");
    return 0;
}
