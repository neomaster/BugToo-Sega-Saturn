#include "core/cdimage.h"
#include "core/game_state.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t pre_canary[256];
    bt_game game;
    uint8_t post_canary[256];
} guarded_game;

static void arm_guard(guarded_game *gg) {
    memset(gg->pre_canary, 0xA5, sizeof(gg->pre_canary));
    memset(gg->post_canary, 0x5A, sizeof(gg->post_canary));
    for (unsigned i = 0; i < BT_FB_W * BT_FB_H; ++i) {
        gg->game.zbuf[i] = -777.0f;
    }
    memset(gg->game.status_line, 'Q', sizeof(gg->game.status_line) - 1u);
    gg->game.status_line[sizeof(gg->game.status_line) - 1u] = '\0';
}

static int check_guard(const guarded_game *gg, const char *screen_name, int check_zbuf) {
    for (size_t i = 0; i < sizeof(gg->pre_canary); ++i) {
        if (gg->pre_canary[i] != 0xA5u) {
            fprintf(stderr, "%s corrupted pre_canary at +%zu\n", screen_name, i);
            return -1;
        }
    }
    for (size_t i = 0; i < sizeof(gg->post_canary); ++i) {
        if (gg->post_canary[i] != 0x5Au) {
            fprintf(stderr, "%s corrupted post_canary at +%zu\n", screen_name, i);
            return -1;
        }
    }
    for (size_t i = 0; i < sizeof(gg->game.status_line) - 1u; ++i) {
        if (gg->game.status_line[i] != 'Q') {
            fprintf(stderr, "%s overflowed fb/zbuf into status_line at +%zu\n", screen_name, i);
            return -1;
        }
    }
    if (check_zbuf) {
        for (unsigned i = 0; i < BT_FB_W * BT_FB_H; ++i) {
            if (gg->game.zbuf[i] != -777.0f) {
                fprintf(stderr, "%s overflowed fb into zbuf at pixel %u\n", screen_name, i);
                return -1;
            }
        }
    }
    return 0;
}

static unsigned count_nonblack_pixels(const uint8_t *fb) {
    unsigned n = 0;
    for (size_t i = 0; i < (size_t)BT_FB_W * BT_FB_H; ++i) {
        if (fb[i * 4u] != 0u || fb[i * 4u + 1u] != 0u || fb[i * 4u + 2u] != 0u) {
            ++n;
        }
    }
    return n;
}

static unsigned count_green_pixels_in_rect(const uint8_t *fb, int x0, int y0, int x1, int y1) {
    unsigned n = 0;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)BT_FB_W) x1 = (int)BT_FB_W;
    if (y1 > (int)BT_FB_H) y1 = (int)BT_FB_H;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const uint8_t *p = fb + ((size_t)y * BT_FB_W + (size_t)x) * 4u;
            if (p[1] > 90u && p[1] > p[2] + 35u) {
                ++n;
            }
        }
    }
    return n;
}

static int verify_full_alpha(const uint8_t *fb, const char *screen_name) {
    for (size_t i = 0; i < (size_t)BT_FB_W * BT_FB_H; ++i) {
        if (fb[i * 4u + 3u] != 255u) {
            fprintf(stderr, "%s left non-opaque alpha=%u at pixel %zu\n",
                    screen_name, (unsigned)fb[i * 4u + 3u], i);
            return -1;
        }
    }
    return 0;
}

int main(void) {
    const char *disc = getenv("BT_DISC");
    if (!disc || !disc[0]) disc = "Bug Too! (USA).cue";
    cdimage cd;
    char err[256] = {0};
    if (cd_open(&cd, disc, err, sizeof(err)) != 0) {
        fprintf(stderr, "cd_open failed: %s\n", err);
        return 1;
    }

    guarded_game *gg = (guarded_game *)calloc(1u, sizeof(guarded_game));
    if (!gg) {
        cd_close(&cd);
        return 1;
    }
    bt_game *g = &gg->game;
    const char *sav = "test_ui_screens_sav.bin";
    remove(sav);
    if (bt_game_init(g, &cd, sav, NULL, NULL) != 0) {
        fprintf(stderr, "bt_game_init failed\n");
        free(gg);
        cd_close(&cd);
        return 1;
    }
    g->autoplay = 0;

    /* 1. BT_MODE_LEVSCORE (levels 68 & 69): bugtext.spr + bugship1.spr */
    for (int lid = 68; lid <= 69; ++lid) {
        if (bt_game_load_level(g, lid) != 0 || g->mode != BT_MODE_LEVSCORE) {
            fprintf(stderr, "Failed to load LEVSCORE level %d (mode=%d)\n", lid, (int)g->mode);
            return 1;
        }
        g->coins_collected = 15;
        g->coin_count = 20;
        g->enemies_defeated = 8;
        g->save.score = 12345u;
        bt_game_step(g, 0u);
        memset(g->fb, 0, sizeof(g->fb));
        arm_guard(gg);
        bt_game_render(g);
        if (check_guard(gg, "BT_MODE_LEVSCORE", 1) != 0 || verify_full_alpha(g->fb, "BT_MODE_LEVSCORE") != 0) {
            return 1;
        }
        if (count_nonblack_pixels(g->fb) < 4000u ||
            count_green_pixels_in_rect(g->fb, 40, 12, 280, 170) < 250u) {
            fprintf(stderr, "LEVSCORE %d missing expected sprite typography\n", lid);
            return 1;
        }
    }

    /* 2. BT_MODE_COMPLETE: radial spotlight + beveled 3D fallback typography */
    if (bt_game_load_level(g, 71) != 0) return 1;
    g->mode = BT_MODE_COMPLETE;
    g->save.score = 87650u;
    g->save.coins = 210u;
    memset(g->fb, 0, sizeof(g->fb));
    arm_guard(gg);
    bt_game_render(g);
    if (check_guard(gg, "BT_MODE_COMPLETE", 1) != 0 || verify_full_alpha(g->fb, "BT_MODE_COMPLETE") != 0) {
        return 1;
    }
    if (count_nonblack_pixels(g->fb) < 10000u ||
        count_green_pixels_in_rect(g->fb, 10, 24, 310, 180) < 600u) {
        fprintf(stderr, "BT_MODE_COMPLETE rendered blank or missing beveled text\n");
        return 1;
    }

    /* 3. BT_MODE_CONTINUE (level 55): producer.spr + yesno.spr + cnumbers.spr + continue.spr */
    if (bt_game_load_level(g, 55) != 0 || g->mode != BT_MODE_CONTINUE) {
        fprintf(stderr, "Failed to load CONTINUE.BFF (55)\n");
        return 1;
    }
    bt_game_step(g, 0u);
    for (int cur = 0; cur < 2; ++cur) {
        g->continue_cursor = cur;
        memset(g->fb, 0, sizeof(g->fb));
        arm_guard(gg);
        bt_game_render(g);
        if (check_guard(gg, "BT_MODE_CONTINUE", 1) != 0 || verify_full_alpha(g->fb, "BT_MODE_CONTINUE") != 0) {
            return 1;
        }
        if (count_nonblack_pixels(g->fb) < 10000u ||
            count_green_pixels_in_rect(g->fb, 40, 155, 270, 236) < 600u) {
            fprintf(stderr, "BT_MODE_CONTINUE (cursor=%d) missing yesno/producer pixels\n", cur);
            return 1;
        }
    }

    /* 4. BT_MODE_GAMEOVER (level 56): full-width 320x174 bugass.spr + 2-frame theend.spr */
    if (bt_game_load_level(g, 56) != 0 || g->mode != BT_MODE_GAMEOVER) {
        fprintf(stderr, "Failed to load GAMEOVER.BFF (56)\n");
        return 1;
    }
    bt_game_step(g, 0u);
    memset(g->fb, 0, sizeof(g->fb));
    arm_guard(gg);
    bt_game_render(g);
    if (check_guard(gg, "BT_MODE_GAMEOVER", 1) != 0 || verify_full_alpha(g->fb, "BT_MODE_GAMEOVER") != 0) {
        return 1;
    }
    if (count_green_pixels_in_rect(g->fb, 20, 4, 160, 60) < 200u ||
        count_green_pixels_in_rect(g->fb, 160, 4, 300, 60) < 200u ||
        count_nonblack_pixels(g->fb + (size_t)70u * BT_FB_W * 4u) < 4000u) {
        fprintf(stderr, "BT_MODE_GAMEOVER missing THE/END split or bugass.spr body\n");
        return 1;
    }

    /* 5. Pause overlay (pause.spr aid 149) on HAUNTED1 (level 10) across all 4 cursor states */
    if (bt_game_load_level(g, 10) != 0) {
        fprintf(stderr, "Failed to load HAUNTED1 (10)\n");
        return 1;
    }
    for (int i = 0; i < 30 && g->mode != BT_MODE_PLAYING; ++i) {
        bt_game_step(g, (i == 1) ? BT_PAD_A : 0u);
    }
    if (g->mode != BT_MODE_PLAYING) {
        fprintf(stderr, "HAUNTED1 did not enter BT_MODE_PLAYING\n");
        return 1;
    }
    uint8_t unpaused_fb[BT_FB_W * BT_FB_H * 4u];
    bt_game_render(g);
    memcpy(unpaused_fb, g->fb, sizeof(unpaused_fb));

    bt_game_step(g, BT_PAD_START);
    if (!g->paused) {
        fprintf(stderr, "START did not engage pause\n");
        return 1;
    }
    for (int pc = 0; pc < 4; ++pc) {
        g->pause_cursor = pc;
        memset(g->fb, 0, sizeof(g->fb));
        arm_guard(gg);
        bt_game_render(g);
        if (check_guard(gg, "PAUSE_OVERLAY", 0) != 0 || verify_full_alpha(g->fb, "PAUSE_OVERLAY") != 0) {
            return 1;
        }
        if (count_nonblack_pixels(g->fb) < 10000u) {
            fprintf(stderr, "Pause overlay rendered blank (cursor=%d)\n", pc);
            return 1;
        }
        if (pc == 0) {
            unsigned center_diff = 0;
            for (int y = 80; y < 140; ++y) {
                for (int x = 90; x < 230; ++x) {
                    size_t off = ((size_t)y * BT_FB_W + (size_t)x) * 4u;
                    if (memcmp(g->fb + off, unpaused_fb + off, 3u) != 0) {
                        ++center_diff;
                    }
                }
            }
            if (center_diff < 500u) {
                fprintf(stderr, "Pause overlay did not blit pause.spr in center (diff=%u)\n", center_diff);
                return 1;
            }
        }
    }

    bt_game_shutdown(g);
    free(gg);
    cd_close(&cd);
    remove(sav);
    printf("test_ui_screens: PASS (LEVSCORE 68/69 + COMPLETE + CONTINUE + GAMEOVER + PAUSE)\n");
    return 0;
}
