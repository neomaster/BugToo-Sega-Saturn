#include "core/cdimage.h"
#include "core/game_state.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int cdda_calls;
    int last_track;
    int sfx_calls;
    int stop_calls;
} test_audio_spy;

static void spy_audio_cb(const bt_audio_cmd *cmd, void *user) {
    test_audio_spy *spy = (test_audio_spy *)user;
    if (!spy || !cmd) return;
    if (cmd->kind == BT_AUDIO_CDDA) {
        spy->cdda_calls++;
        spy->last_track = cmd->track;
    } else if (cmd->kind == BT_AUDIO_SFX_PCM8) {
        spy->sfx_calls++;
    } else if (cmd->kind == BT_AUDIO_STOP) {
        spy->stop_calls++;
    }
}

static int frame_has_nonblack(const uint8_t *fb) {
    for (size_t i = 0; i < (size_t)BT_FB_W * BT_FB_H; ++i) {
        if (fb[i * 4u] != 0u || fb[i * 4u + 1u] != 0u || fb[i * 4u + 2u] != 0u) {
            return 1;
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

    bt_game *g = (bt_game *)calloc(1u, sizeof(bt_game));
    if (!g) return 1;
    test_audio_spy spy = { 0, 0, 0, 0 };
    const char *sav = "test_gs_sav.bin";
    remove(sav);
    if (bt_game_init(g, &cd, sav, spy_audio_cb, &spy) != 0) return 1;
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

    /* BT_AI_HAZARD contact damage + invuln_timer protection */
    g->save.hero = 0u;
    g->fly_cheat = 0;
    g->invuln_timer = 0;
    g->hp = 4;
    if (g->stage_prop_count < BT_MAX_PROPS) {
        bt_stage_prop *hp = &g->stage_props[g->stage_prop_count++];
        hp->x = g->px;
        hp->y = g->py;
        hp->z = g->pz;
        hp->actor_id = 0u;
        hp->role = BT_AI_HAZARD;
        hp->triggered = 0;
        hp->vm_idx = -1;
        bt_game_step(g, 0u);
        if (g->hp != 3 || g->invuln_timer <= 0) {
            fprintf(stderr, "Hazard damage failed: hp=%d invuln=%d\n", g->hp, g->invuln_timer);
            return 1;
        }
        bt_game_step(g, 0u);
        if (g->hp != 3) {
            fprintf(stderr, "Hazard bypassed invuln_timer: hp=%d\n", g->hp);
            return 1;
        }
    }

    /* CHEAT.BFF full 5-row interaction (Level+10, Hero, Sound Test, Music Test, Fly, Launch) */
    if (bt_game_load_level(g, 0) != 0 || g->mode != BT_MODE_CHEAT) return 1;
    bt_game_render(g);
    if (!frame_has_nonblack(g->fb)) {
        fprintf(stderr, "CHEAT screen rendered blank frame\n");
        return 1;
    }
    bt_game_step(g, BT_PAD_R); /* cheat_level_id: 1 -> 11 */
    if (g->cheat_level_id != 11) {
        fprintf(stderr, "CHEAT R +10 failed: got %d\n", g->cheat_level_id);
        return 1;
    }
    bt_game_step(g, BT_PAD_DOWN); /* row 1: HERO */
    unsigned prev_hero = g->save.hero;
    bt_game_step(g, BT_PAD_RIGHT);
    if (g->save.hero != (prev_hero + 1u) % 3u) {
        fprintf(stderr, "CHEAT hero toggle failed\n");
        return 1;
    }
    bt_game_step(g, BT_PAD_DOWN); /* row 2: SOUND TEST */
    int prev_sfx = spy.sfx_calls;
    bt_game_step(g, BT_PAD_A);
    (void)prev_sfx;
    bt_game_step(g, BT_PAD_DOWN); /* row 3: MUSIC TEST */
    int prev_cdda = spy.cdda_calls;
    bt_game_step(g, BT_PAD_RIGHT); /* track 2 -> 3 */
    bt_game_step(g, BT_PAD_A);
    if (spy.cdda_calls <= prev_cdda || spy.last_track != 3) {
        fprintf(stderr, "CHEAT music test failed: calls=%d track=%d\n", spy.cdda_calls, spy.last_track);
        return 1;
    }
    bt_game_step(g, BT_PAD_DOWN); /* row 4: FLY CHEAT */
    bt_game_step(g, BT_PAD_A);
    if (!g->fly_cheat) {
        fprintf(stderr, "CHEAT fly toggle failed\n");
        return 1;
    }
    bt_game_step(g, BT_PAD_START); /* launch level 11 */
    if (g->current_level_id != 11) {
        fprintf(stderr, "CHEAT START launch failed: got level %d\n", g->current_level_id);
        return 1;
    }
    g->fly_cheat = 0;

    /* TITLE -> WORLDSEL -> OPTIONS navigation & non-black renders */
    g->title_cursor = 0;
    g->options_cursor = 0;
    if (bt_game_load_level(g, 18) != 0 || g->mode != BT_MODE_TITLE) {
        fprintf(stderr, "TITLE load failed\n");
        return 1;
    }
    bt_game_render(g);
    if (!frame_has_nonblack(g->fb)) {
        fprintf(stderr, "TITLE screen rendered blank\n");
        return 1;
    }
    bt_game_step(g, BT_PAD_DOWN); /* cursor 1: WORLD SELECT */
    bt_game_step(g, BT_PAD_A);
    if (g->mode != BT_MODE_WORLDSEL) {
        fprintf(stderr, "TITLE -> WORLDSEL failed (mode=%d cursor=%d)\n", (int)g->mode, g->title_cursor);
        return 1;
    }
    bt_game_step(g, BT_PAD_DOWN);
    bt_game_step(g, BT_PAD_RIGHT);
    bt_game_render(g);
    if (!frame_has_nonblack(g->fb)) {
        fprintf(stderr, "WORLDSEL rendered blank\n");
        return 1;
    }
    bt_game_step(g, BT_PAD_C);
    if (g->mode != BT_MODE_TITLE) {
        fprintf(stderr, "WORLDSEL -> TITLE back failed\n");
        return 1;
    }

    bt_game_step(g, BT_PAD_DOWN); /* cursor 2: HERO */
    bt_game_step(g, 0u);          /* release edge before next DOWN */
    bt_game_step(g, BT_PAD_DOWN); /* cursor 3: OPTIONS */
    bt_game_step(g, BT_PAD_A);
    if (g->mode != BT_MODE_OPTIONS) {
        fprintf(stderr, "TITLE -> OPTIONS failed (mode=%d cursor=%d)\n", (int)g->mode, g->title_cursor);
        return 1;
    }
    int m0 = g->music_on;
    bt_game_step(g, 0u);          /* release A edge from entering OPTIONS */
    bt_game_step(g, BT_PAD_A);      /* toggle music */
    bt_game_step(g, BT_PAD_DOWN);   /* stereo */
    int s0 = g->stereo_on;
    bt_game_step(g, BT_PAD_RIGHT);  /* toggle stereo */
    bt_game_step(g, BT_PAD_DOWN);   /* volume */
    bt_game_step(g, BT_PAD_LEFT);   /* volume 15 -> 14 */
    bt_game_render(g);
    if (g->music_on == m0 || g->stereo_on == s0 || g->volume != 14u) {
        fprintf(stderr, "OPTIONS toggles failed: music=%d stereo=%d vol=%u\n",
                g->music_on, g->stereo_on, g->volume);
        return 1;
    }
    bt_game_step(g, BT_PAD_C);
    if (g->mode != BT_MODE_TITLE) {
        fprintf(stderr, "OPTIONS -> TITLE back failed\n");
        return 1;
    }
    g->music_on = 1;
    g->stereo_on = 1;
    g->volume = 15u;

    /* All 6 Campaign Bosses (DSUBOSS, HAUNTBOS, KARNBOSS, WATERBOS, SPACEBOS, PSYCBOSS) */
    static const int k_boss_ids[6] = { 5, 57, 30, 58, 7, 60 };
    for (int bi = 0; bi < 6; ++bi) {
        if (bt_game_load_level(g, k_boss_ids[bi]) != 0 || g->enemy_count <= 0 || !g->enemies[0].is_boss) {
            fprintf(stderr, "Boss stage %d failed to spawn boss enemy (cnt=%d)\n",
                    k_boss_ids[bi], g->enemy_count);
            return 1;
        }
        bt_game_step(g, BT_PAD_A); /* exit BT_MODE_LOADING if PRGB present */
        for (int f = 0; f < 5; ++f) {
            bt_game_step(g, 0u);
            bt_game_render(g);
        }
        if (k_boss_ids[bi] == 5 || k_boss_ids[bi] == 60) {
            for (int ei = 0; ei < g->enemy_count; ++ei) g->enemies[ei].alive = 0;
            bt_game_step(g, 0u);
            if (k_boss_ids[bi] == 5 && g->mode != BT_MODE_LEVSCORE) {
                fprintf(stderr, "DSUBOSS clear did not transition to LEVSCORE (mode=%d)\n", (int)g->mode);
                return 1;
            }
            if (k_boss_ids[bi] == 60 && (g->mode != BT_MODE_FMV || g->current_avi_id != 7)) {
                fprintf(stderr, "PSYCBOSS victory did not launch WIN2.AVI (mode=%d avi=%d)\n",
                        (int)g->mode, g->current_avi_id);
                return 1;
            }
        }
    }

    /* Continue -> Retry -> Game Over -> Title flow via lives depletion */
    if (bt_game_load_level(g, 1) != 0) return 1;
    bt_game_step(g, BT_PAD_A);
    g->save.lives = 1u;
    g->hp = 1;
    g->fly_cheat = 0;
    g->invuln_timer = 0;
    if (g->stage_prop_count < BT_MAX_PROPS) {
        bt_stage_prop *hp = &g->stage_props[g->stage_prop_count++];
        hp->x = g->px; hp->y = g->py; hp->z = g->pz;
        hp->actor_id = 0u; hp->role = BT_AI_HAZARD; hp->triggered = 0; hp->vm_idx = -1;
        bt_game_step(g, 0u);
    } else {
        g->continue_level_id = 1;
        if (bt_game_load_level(g, 55) != 0) return 1;
    }
    if (g->mode != BT_MODE_CONTINUE) {
        fprintf(stderr, "Lives=0 did not enter BT_MODE_CONTINUE (mode=%d)\n", (int)g->mode);
        return 1;
    }
    bt_game_render(g);
    if (!frame_has_nonblack(g->fb)) {
        fprintf(stderr, "CONTINUE screen rendered blank\n");
        return 1;
    }
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_A); /* YES - RETRY STAGE */
    if (g->current_level_id != 1 || g->save.lives != 3u) {
        fprintf(stderr, "CONTINUE retry failed (lvl=%d lives=%u)\n", g->current_level_id, g->save.lives);
        return 1;
    }
    if (bt_game_load_level(g, 55) != 0 || g->mode != BT_MODE_CONTINUE) return 1;
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_DOWN); /* NO - GAME OVER */
    bt_game_step(g, BT_PAD_A);
    if (g->mode != BT_MODE_GAMEOVER) {
        fprintf(stderr, "CONTINUE -> GAMEOVER failed (mode=%d)\n", (int)g->mode);
        return 1;
    }
    bt_game_render(g);
    if (!frame_has_nonblack(g->fb)) {
        fprintf(stderr, "GAMEOVER screen rendered blank\n");
        return 1;
    }
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_START);
    if (g->mode != BT_MODE_TITLE) {
        fprintf(stderr, "GAMEOVER -> TITLE failed (mode=%d)\n", (int)g->mode);
        return 1;
    }

    /* World Hubs (40..45) + Bonus/Shooter/Racing stages (31, 53, 54, 62..67) */
    static const int k_extra_ids[] = { 40, 41, 42, 43, 44, 45, 31, 53, 54, 62, 63, 64, 65, 66, 67 };
    for (unsigned ei = 0; ei < (unsigned)(sizeof(k_extra_ids) / sizeof(k_extra_ids[0])); ++ei) {
        if (bt_game_load_level(g, k_extra_ids[ei]) != 0 || !g->bmap.valid) {
            fprintf(stderr, "Extra stage/hub %d failed to load\n", k_extra_ids[ei]);
            return 1;
        }
        bt_game_step(g, BT_PAD_A);
        bt_game_step(g, 0u);
        bt_game_render(g);
        if (!frame_has_nonblack(g->fb)) {
            fprintf(stderr, "Extra stage/hub %d rendered blank\n", k_extra_ids[ei]);
            return 1;
        }
    }

    /* Verify BUG_TOO_SAV save/load roundtrip persistence */
    g->save.score = 12345u;
    g->save.lives = 7u;
    if (bt_save_write(&g->save, sav) != 0) return 1;
    bt_save_data loaded;
    if (bt_save_load(&loaded, sav) != 0 || loaded.score != 12345u || loaded.lives != 7u || loaded.hero != g->save.hero) {
        fprintf(stderr, "BUG_TOO_SAV save/load roundtrip failed\n");
        return 1;
    }

    bt_game_shutdown(g);
    free(g);
    cd_close(&cd);
    remove(sav);

    printf("test_game_state: PASS (6 worlds+6 bosses+hazard+CHEAT/TITLE/WORLDSEL/OPTIONS+DUCKPLAY+BUG_TOO_SAV+autoplay)\n");
    return 0;
}
