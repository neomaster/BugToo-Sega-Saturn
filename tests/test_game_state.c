#include "core/cdimage.h"
#include "core/game_state.h"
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

    bt_game *g = (bt_game *)calloc(1u, sizeof(bt_game));
    if (!g) return 1;
    const char *sav = "test_gs_sav.bin";
    if (bt_game_init(g, &cd, sav, NULL, NULL) != 0) return 1;
    if (!g->duck_tables.from_duckplay) {
        fprintf(stderr, "DUCKPLAY tables were not loaded during init\n");
        return 1;
    }

    /* Direct check of DESERT1 multi-ACTR bank + real APC spawns */
    if (bt_game_load_level(g, 1) != 0) return 1;
    if (!g->used_apc_spawns || g->actr_count < 20 ||
        !bt_game_find_actor_sprite(g, 29u) || /* coin.spr */
        !bt_game_find_actor_sprite(g, 20u) || /* scarab.spr */
        g->model_3dd_count != 15 || g->aiai_bank.script_count != 48 ||
        g->prop_3dd_count <= 0 || g->stage_prop_count <= 0 ||
        g->ai_world.actor_count < 50) {
        fprintf(stderr,
                "DESERT1 multi-ACTR/3DD/AIAI/APC check failed: apc=%d actr=%d 3dd=%d aiai=%d prop3d=%d stageprop=%d vm=%d\n",
                g->used_apc_spawns, g->actr_count, g->model_3dd_count,
                g->aiai_bank.script_count, g->prop_3dd_count, g->stage_prop_count,
                g->ai_world.actor_count);
        return 1;
    }

    /* Full autoplay boot from LEGALS -> INTRO2 -> TITLE -> RUINS -> DESERT1 -> CLEAR */
    if (bt_game_load_level(g, 70) != 0) return 1;
    g->autoplay = 1;
    unsigned max_vm_ops = 0u;
    for (int f = 0; f < 550; ++f) {
        bt_game_step(g, 0u);
        if (g->ai_world.opcodes_executed > max_vm_ops) {
            max_vm_ops = g->ai_world.opcodes_executed;
        }
        bt_game_render(g);
        if (g->stages_cleared >= 1u) break;
    }
    if (g->stages_cleared < 1u || g->avis_played < 1u || g->bmaps_decoded < 2u || max_vm_ops < 100u) {
        fprintf(stderr, "autoplay did not clear stage 1: cleared=%u avis=%u bmaps=%u vm_ops=%u\n",
                g->stages_cleared, g->avis_played, g->bmaps_decoded, max_vm_ops);
        return 1;
    }

    if (bt_game_load_level(g, 0) != 0 || g->mode != BT_MODE_CHEAT) return 1;
    bt_game_render(g);
    if (bt_game_load_level(g, 61) != 0 || g->mode != BT_MODE_SLIDE || g->slide_count < 10u) return 1;
    bt_game_render(g);
    if (bt_game_load_level(g, 71) != 0 || g->mode != BT_MODE_SLIDE || g->slide_count < 40u) return 1;
    bt_game_render(g);

    g->save.hero = 2u; /* SuperFly */
    static const int k_world_first_ids[6] = { 1, 10, 27, 34, 15, 47 };
    for (int wi = 0; wi < 6; ++wi) {
        if (bt_game_load_level(g, k_world_first_ids[wi]) != 0 ||
            !g->used_apc_spawns || !g->bmap.valid || g->aiai_bank.script_count == 0) {
            fprintf(stderr, "6-world check failed loading level id=%d\n", k_world_first_ids[wi]);
            return 1;
        }
        g->ai_world.opcodes_executed = 0u;
        for (int sf = 0; sf < 12; ++sf) {
            bt_game_step(g, (sf == 2) ? BT_PAD_RIGHT : 0u);
            bt_game_render(g);
        }
        if (g->ai_world.opcodes_executed == 0u) {
            fprintf(stderr, "6-world VM did not execute on level id=%d\n", k_world_first_ids[wi]);
            return 1;
        }
        if (wi == 5) {
            /* PSYCH 1 anti-occlusion camera check: hero torso must not be hidden behind wall */
            bt_game_render(g);
            bt_bmap_camera pcam;
            pcam.yaw = g->cam_yaw;
            pcam.pitch = -0.22f;
            pcam.fov = 220.0f;
            pcam.wireframe = 0;
            pcam.cam_x = g->px - sinf(g->cam_yaw) * 230.0f;
            pcam.cam_y = g->py + 105.0f;
            pcam.cam_z = g->pz - cosf(g->cam_yaw) * 230.0f;
            float hsx = 0.0f, hsy = 0.0f, hd = 0.0f;
            if (bt_bmap_project(&pcam, BT_FB_W, BT_FB_H, g->px, g->py + 28.0f, g->pz, &hsx, &hsy, &hd)) {
                int hx = (int)hsx, hy = (int)hsy;
                if (hx >= 0 && hx < (int)BT_FB_W && hy >= 0 && hy < (int)BT_FB_H &&
                    g->zbuf[(size_t)hy * BT_FB_W + (size_t)hx] > hd + 2.0f) {
                    /* Default camera was occluded; verify fallback camera made hero closer */
                    pcam.pitch = -0.36f;
                    pcam.cam_x = g->px - sinf(g->cam_yaw) * 135.0f;
                    pcam.cam_y = g->py + 148.0f;
                    pcam.cam_z = g->pz - cosf(g->cam_yaw) * 135.0f;
                    if (!bt_bmap_project(&pcam, BT_FB_W, BT_FB_H, g->px, g->py + 28.0f, g->pz, &hsx, &hsy, &hd)) {
                        fprintf(stderr, "PSYCH 1 fallback camera lost hero projection\n");
                        return 1;
                    }
                    hx = (int)hsx; hy = (int)hsy;
                    if (hx < 0 || hx >= (int)BT_FB_W || hy < 0 || hy >= (int)BT_FB_H ||
                        g->zbuf[(size_t)hy * BT_FB_W + (size_t)hx] > hd + 2.0f) {
                        fprintf(stderr, "PSYCH 1 hero still behind foreground depth after anti-occlusion\n");
                        return 1;
                    }
                }
            }
        }
    }

    /* Interactive Pause Menu + Distinct 3-Hero Mechanics check on DESERT 1 */
    g->autoplay = 0;
    if (bt_game_load_level(g, 1) != 0) return 1;
    for (int f = 0; f < 16; ++f) {
        bt_game_step(g, (f == 1) ? BT_PAD_A : 0u);
    }
    if (g->mode != BT_MODE_PLAYING) {
        fprintf(stderr, "Pause test failed to enter BT_MODE_PLAYING\n");
        return 1;
    }
    bt_game_step(g, BT_PAD_START);
    if (!g->paused || g->pause_cursor != 0) {
        fprintf(stderr, "Pause test failed to pause cleanly\n");
        return 1;
    }
    bt_game_render(g);
    bt_game_step(g, BT_PAD_DOWN);
    bt_game_step(g, BT_PAD_A);
    if (g->mode != BT_MODE_OPTIONS) {
        fprintf(stderr, "Pause -> OPTIONS transition failed (mode=%d)\n", (int)g->mode);
        return 1;
    }
    bt_game_step(g, BT_PAD_C);
    if (g->mode != BT_MODE_PLAYING || !g->paused) {
        fprintf(stderr, "OPTIONS -> Resume Pause return failed\n");
        return 1;
    }
    bt_game_step(g, BT_PAD_START);
    if (g->paused) {
        fprintf(stderr, "START failed to unpause\n");
        return 1;
    }

    /* 3-Hero speed & SuperFly hover-glide check */
    g->save.hero = 0u; /* BUG */
    bt_game_step(g, BT_PAD_RIGHT);
    float bug_vx = g->vx;
    g->save.hero = 1u; /* MAGGOT DOG */
    bt_game_step(g, BT_PAD_RIGHT);
    if (g->vx <= bug_vx + 0.5f) {
        fprintf(stderr, "Maggot Dog rush speed mismatch (bug=%.2f md=%.2f)\n", bug_vx, g->vx);
        return 1;
    }
    g->save.hero = 2u; /* SUPERFLY */
    g->on_ground = 0;
    g->vy = -5.0f;
    bt_game_step(g, BT_PAD_B);
    if (g->vy < -1.85f) {
        fprintf(stderr, "SuperFly hover-glide did not clamp vy (vy=%.2f)\n", g->vy);
        return 1;
    }

    /* Verify BUG_TOO_SAV save/load roundtrip persistence */
    g->save.score = 12345u;
    g->save.lives = 7u;
    if (bt_save_write(&g->save, sav) != 0) return 1;
    bt_save_data loaded;
    if (bt_save_load(&loaded, sav) != 0 || loaded.score != 12345u || loaded.lives != 7u || loaded.hero != 2u) {
        fprintf(stderr, "BUG_TOO_SAV save/load roundtrip failed\n");
        return 1;
    }

    bt_game_shutdown(g);
    free(g);
    cd_close(&cd);
    remove(sav);

    printf("test_game_state: PASS (6 worlds+APC+multi-ACTR+SEQ/COL+Zbuf+DUCKPLAY+BUG_TOO_SAV+autoplay)\n");
    return 0;
}
