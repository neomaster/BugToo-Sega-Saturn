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
        /* A/V sync: positive frame duration, DK3 stereo @ 44.1 kHz, non-silent PCM */
        if (avi.us_per_frame == 0u || avi.pcm_rate != 44100u || avi.pcm_channels != 2u ||
            !avi.pcm || avi.pcm_samples < 2u) {
            fprintf(stderr, "A/V sync invalid on %s (uspf=%u rate=%u ch=%u pcm=%zu)\n",
                    k_avis[i], avi.us_per_frame, avi.pcm_rate, avi.pcm_channels, avi.pcm_samples);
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
        }
        if (avi.frames_decoded < 3u) {
            bt_duck_avi_close(&avi);
            free(buf);
            return 1;
        }
        /* Decoded RGB must contain live pixels after TM1 step */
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
