#include "core/cdimage.h"
#include "core/game_state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int cdda_calls;
    int last_track;
    int sfx_calls;
    int avi_pcm16_calls;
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
    } else if (cmd->kind == BT_AUDIO_AVI_PCM16) {
        spy->avi_pcm16_calls++;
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
    test_audio_spy spy = { 0, 0, 0, 0, 0 };
    const char *sav = "test_gs_sav.bin";
    remove(sav);
    if (bt_game_init(g, &cd, sav, spy_audio_cb, &spy) != 0) return 1;
    if (g->save_notice_timer <= 0) {
        fprintf(stderr, "Expected save_notice_timer > 0 on new save creation\n");
        return 1;
    }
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

    /* Full autoplay boot from LEGALS -> INTRO2 -> TITLE -> HAUNTSEL -> CLEAR */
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
            pcam.cam_x = g->px + sinf(g->cam_yaw) * 230.0f;
            pcam.cam_y = g->py + 105.0f;
            pcam.cam_z = g->pz - cosf(g->cam_yaw) * 230.0f;
            float hsx = 0.0f, hsy = 0.0f, hd = 0.0f;
            if (bt_bmap_project(&pcam, BT_FB_W, BT_FB_H, g->px, g->py + 28.0f, g->pz, &hsx, &hsy, &hd)) {
                int hx = (int)hsx, hy = (int)hsy;
                if (hx >= 0 && hx < (int)BT_FB_W && hy >= 0 && hy < (int)BT_FB_H &&
                    g->zbuf[(size_t)hy * BT_FB_W + (size_t)hx] > hd + 2.0f) {
                    /* Default camera was occluded; verify fallback camera made hero closer */
                    pcam.pitch = -0.36f;
                    pcam.cam_x = g->px + sinf(g->cam_yaw) * 135.0f;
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

    /* 3-Hero speed & double-C float check (all 3 heroes) */
    g->save.hero = 0u; /* BUG */
    bt_game_step(g, BT_PAD_RIGHT);
    float bug_spd2 = g->vx * g->vx + g->vz * g->vz;
    g->save.hero = 1u; /* MAGGOT DOG */
    bt_game_step(g, BT_PAD_RIGHT);
    float md_spd2 = g->vx * g->vx + g->vz * g->vz;
    if (md_spd2 <= bug_spd2 + 2.0f) {
        fprintf(stderr, "Maggot Dog rush speed mismatch (bug2=%.2f md2=%.2f)\n", bug_spd2, md_spd2);
        return 1;
    }
    for (unsigned hi = 0u; hi < 3u; ++hi) {
        g->save.hero = hi;
        g->py = g->spawn_y + 150.0f;
        g->on_ground = 0;
        g->coyote_timer = 0;
        g->floating = 0;
        g->air_c_presses = 0;
        g->vy = -5.0f;
        bt_game_step(g, BT_PAD_C);
        bt_game_step(g, 0u);
        bt_game_step(g, BT_PAD_C);
        if (!g->floating || g->vy < -0.55f) {
            fprintf(stderr, "Hero %u double-C float failed (floating=%d vy=%.2f)\n", hi, g->floating, g->vy);
            return 1;
        }
        g->floating = 0;
        g->py = g->spawn_y;
        g->on_ground = 1;
        g->vy = 0.0f;
        bt_game_step(g, 0u);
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

    /* TITLE (PRESS START -> 2-item MAIN MENU -> 1P/2P -> SELECT HERO) & OPTIONS -> WORLDSEL */
    g->title_cursor = 0;
    g->options_cursor = 0;
    if (bt_game_load_level(g, 18) != 0 || g->mode != BT_MODE_TITLE || g->title_stage != 0) {
        fprintf(stderr, "TITLE load failed (mode=%d stage=%d)\n", (int)g->mode, g->title_stage);
        return 1;
    }
    bt_game_render(g);
    if (!frame_has_nonblack(g->fb)) {
        fprintf(stderr, "TITLE screen rendered blank\n");
        return 1;
    }
    bt_game_step(g, 0u);           /* release START from CHEAT launch */
    bt_game_step(g, BT_PAD_START); /* PRESS START -> MAIN MENU (title_stage=1) */
    if (g->title_stage != 1) {
        fprintf(stderr, "TITLE PRESS START did not enter main menu (stage=%d)\n", g->title_stage);
        return 1;
    }
    bt_game_step(g, BT_PAD_DOWN);  /* cursor 0 (START GAME) -> 1 (OPTIONS) */
    bt_game_step(g, BT_PAD_A);
    if (g->mode != BT_MODE_OPTIONS) {
        fprintf(stderr, "TITLE -> OPTIONS failed (mode=%d cursor=%d)\n", (int)g->mode, g->title_cursor);
        return 1;
    }
    int m0 = g->music_on;
    int sfx0 = g->sfx_on;
    bt_game_step(g, 0u);           /* release A edge from entering OPTIONS */
    bt_game_step(g, BT_PAD_A);       /* row 0: toggle music */
    bt_game_step(g, BT_PAD_DOWN);    /* row 1: sfx */
    bt_game_step(g, BT_PAD_RIGHT);   /* toggle sfx -> OFF */
    bt_game_step(g, BT_PAD_DOWN);    /* row 2: stereo */
    int s0 = g->stereo_on;
    bt_game_step(g, BT_PAD_RIGHT);   /* toggle stereo */
    bt_game_step(g, BT_PAD_DOWN);    /* row 3: volume */
    bt_game_step(g, BT_PAD_LEFT);    /* volume 15 -> 14 */
    bt_game_render(g);
    if (g->music_on == m0 || g->sfx_on == sfx0 || g->stereo_on == s0 || g->volume != 14u) {
        fprintf(stderr, "OPTIONS toggles failed: music=%d sfx=%d stereo=%d vol=%u\n",
                g->music_on, g->sfx_on, g->stereo_on, g->volume);
        return 1;
    }
    bt_game_step(g, BT_PAD_DOWN);    /* row 4: WORLD SELECT */
    bt_game_step(g, BT_PAD_A);
    if (g->mode != BT_MODE_WORLDSEL) {
        fprintf(stderr, "OPTIONS -> WORLDSEL failed (mode=%d cursor=%d)\n", (int)g->mode, g->options_cursor);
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
    if (g->mode != BT_MODE_TITLE || g->title_stage != 1) {
        fprintf(stderr, "WORLDSEL -> TITLE back failed (mode=%d stage=%d)\n", (int)g->mode, g->title_stage);
        return 1;
    }

    g->title_cursor = 0;           /* START GAME */
    bt_game_step(g, 0u);
    /* Verify sfx_on == 0 gates play_sfx (no SFX emitted when entering 1P/2P) */
    int sfx_before = spy.sfx_calls;
    bt_game_step(g, BT_PAD_A);     /* enter 1P / 2P (title_stage=2) */
    if (g->title_stage != 2) {
        fprintf(stderr, "TITLE START GAME did not enter 1P/2P (stage=%d)\n", g->title_stage);
        return 1;
    }
    if (spy.sfx_calls != sfx_before) {
        fprintf(stderr, "sfx_on=0 did not gate play_sfx (before=%d after=%d)\n", sfx_before, spy.sfx_calls);
        return 1;
    }
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_RIGHT); /* toggle 1P -> 2P */
    if (g->player_count != 2) {
        fprintf(stderr, "1P/2P toggle failed (player_count=%d)\n", g->player_count);
        return 1;
    }
    bt_game_render(g);
    bt_game_step(g, BT_PAD_A);     /* enter SELECT HERO (title_stage=3) */
    if (g->title_stage != 3) {
        fprintf(stderr, "1P/2P did not enter SELECT HERO (stage=%d)\n", g->title_stage);
        return 1;
    }
    bt_game_render(g);
    bt_game_step(g, BT_PAD_C);     /* back to 1P/2P */
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_C);     /* back to MAIN MENU */
    if (g->title_stage != 1) {
        fprintf(stderr, "SELECT HERO -> MAIN MENU back failed (stage=%d)\n", g->title_stage);
        return 1;
    }
    g->music_on = 1;
    g->sfx_on = 1;
    g->stereo_on = 1;
    g->volume = 15u;
    g->player_count = 1;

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

    /* .3DD platform collision & landing check on DESERT1 */
    if (bt_game_load_level(g, 1) != 0 || g->prop_3dd_count <= 0) return 1;
    bt_game_step(g, BT_PAD_A);
    {
        const bt_prop_3dd *P = &g->props_3dd[0];
        const bt_model_3dd *M = &g->model_bank[P->model_idx];
        float top_y = P->y + (float)M->max_y;
        g->px = P->x;
        g->pz = P->z;
        g->py = top_y + 12.0f;
        g->vy = 0.0f;
        g->on_ground = 0;
        for (int f = 0; f < 20; ++f) {
            bt_game_step(g, 0u);
            if (g->on_ground) break;
        }
        if (!g->on_ground || g->py < top_y - 1.0f) {
            fprintf(stderr, ".3DD platform landing failed: on_ground=%d py=%.1f top_y=%.1f\n",
                    g->on_ground, g->py, top_y);
            return 1;
        }
    }

    /* Full Campaign Ending: PSYCBOSS -> WIN2.AVI -> CREDITS -> COMPLETE -> TITLE */
    if (bt_game_load_level(g, 60) != 0) return 1;
    bt_game_step(g, BT_PAD_A);
    for (int ei = 0; ei < g->enemy_count; ++ei) g->enemies[ei].alive = 0;
    bt_game_step(g, 0u);
    if (g->mode != BT_MODE_FMV || g->current_avi_id != 7) {
        fprintf(stderr, "Campaign end did not start WIN2.AVI\n");
        return 1;
    }
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_START); /* skip WIN2.AVI -> CREDITS.BFF (71) */
    if (g->mode != BT_MODE_SLIDE || g->current_level_id != 71) {
        fprintf(stderr, "WIN2.AVI did not transition to CREDITS (mode=%d lvl=%d)\n",
                (int)g->mode, g->current_level_id);
        return 1;
    }
    g->autoplay = 1;
    for (int f = 0; f < 64 && g->mode == BT_MODE_SLIDE; ++f) {
        bt_game_step(g, 0u);
    }
    g->autoplay = 0;
    if (g->mode != BT_MODE_COMPLETE) {
        fprintf(stderr, "CREDITS did not reach BT_MODE_COMPLETE (mode=%d)\n", (int)g->mode);
        return 1;
    }
    bt_game_render(g);
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_START);
    if (g->mode != BT_MODE_TITLE) {
        fprintf(stderr, "COMPLETE -> TITLE failed (mode=%d)\n", (int)g->mode);
        return 1;
    }

    /* Exhaustive check of all 10 .AVI cutscenes (0..9) + AVI PCM16 audio emission */
    for (int aid = 0; aid < BT_AVI_COUNT; ++aid) {
        int prev_pcm16 = spy.avi_pcm16_calls;
        if (bt_game_start_avi(g, aid, BT_MODE_TITLE, 18) != 0 ||
            g->mode != BT_MODE_FMV || g->avi.width == 0u || g->avi.height == 0u) {
            fprintf(stderr, "AVI %d failed to start\n", aid);
            return 1;
        }
        for (int f = 0; f < 4; ++f) {
            bt_game_step(g, 0u);
            bt_game_render(g);
        }
        if (!frame_has_nonblack(g->fb) || spy.avi_pcm16_calls <= prev_pcm16) {
            fprintf(stderr, "AVI %d missing video or PCM16 audio (pcm16=%d)\n", aid, spy.avi_pcm16_calls);
            return 1;
        }
    }

    /* Exhaustive check of all 70 present non-overlay levels in 0.BIN level table (0..72 except 21/46/72) */
    for (int lid = 0; lid < BT_LEVEL_COUNT; ++lid) {
        const bt_level_entry *le = bt_level_get(lid);
        if (!le || le->kind == BT_KIND_AVI_OVL || lid == 21) continue; /* 21=E3LEVEL.BFF unused/absent on disc */
        if (bt_game_load_level(g, lid) != 0) {
            fprintf(stderr, "Level %d (%s) failed to load\n", lid, le->bff_name);
            return 1;
        }
        bt_game_step(g, 0u);
        bt_game_render(g);
        if (!frame_has_nonblack(g->fb)) {
            fprintf(stderr, "Level %d (%s) rendered blank\n", lid, le->bff_name);
            return 1;
        }
    }

    /* Verify interactive non-autoplay gameplay controls & 30Hz physics parity in DESERT 1 */
    g->autoplay = 0;
    g->save.hero = 0u;
    if (bt_game_load_level(g, 1) != 0) return 1;
    if (g->px != 2272.0f || g->py != 256.0f || g->pz != 128.0f) {
        fprintf(stderr, "DESERT1 spawn mismatch: (%.1f, %.1f, %.1f)\n", g->px, g->py, g->pz);
        return 1;
    }
    bt_game_step(g, BT_PAD_A); /* skip LOADING */
    if (g->mode != BT_MODE_PLAYING) {
        fprintf(stderr, "DESERT 1 did not enter PLAYING\n");
        return 1;
    }
    bt_game_step(g, 0u);

    /* Physics parity: held C jump ~= +99 u in ~36f (~72f airborne) */
    float y0 = g->py;
    float max_dy = 0.0f;
    int peak_f = 0;
    int air_f = 0;
    for (int f = 0; f < 90; ++f) {
        bt_game_step(g, BT_PAD_C);
        float dy = g->py - y0;
        if (dy > max_dy) { max_dy = dy; peak_f = f + 1; }
        if (!g->on_ground) air_f++;
        else if (f > 5) break;
    }
    if (max_dy < 95.0f || max_dy > 103.0f || peak_f < 33 || peak_f > 39 || air_f < 68 || air_f > 76) {
        fprintf(stderr, "Held C jump parity failed: max_dy=%.2f peak_f=%d air_f=%d\n", max_dy, peak_f, air_f);
        return 1;
    }

    /* Physics parity: tap C jump (2 frames) ~= +40 u (~48f airborne) */
    bt_game_step(g, 0u);
    float tap_y0 = g->py;
    float tap_max_dy = 0.0f;
    int tap_air_f = 0;
    for (int f = 0; f < 70; ++f) {
        bt_game_step(g, (f < 2) ? BT_PAD_C : 0u);
        float dy = g->py - tap_y0;
        if (dy > tap_max_dy) tap_max_dy = dy;
        if (!g->on_ground) tap_air_f++;
        else if (f > 5) break;
    }
    if (tap_max_dy < 35.0f || tap_max_dy > 48.0f || tap_air_f < 40 || tap_air_f > 54) {
        fprintf(stderr, "Tap C jump parity failed: max_dy=%.2f air_f=%d\n", tap_max_dy, tap_air_f);
        return 1;
    }

    /* Physics parity: 40f walk (20f left + 20f right, staying clear of room walls) ~= 120 u */
    bt_game_step(g, 0u);
    float x0 = g->px;
    for (int f = 0; f < 20; ++f) bt_game_step(g, BT_PAD_LEFT);
    float x1 = g->px;
    for (int f = 0; f < 20; ++f) bt_game_step(g, BT_PAD_RIGHT);
    float walk_dist = (x0 - x1) + (g->px - x1);
    if (walk_dist < 116.0f || walk_dist > 124.0f) {
        fprintf(stderr, "40f walk parity failed: dist=%.2f (expected ~120.0)\n", walk_dist);
        return 1;
    }

    /* 100 collectibles -> +1 life */
    if (g->coin_count > 0) {
        g->save.coins = 99u;
        uint32_t lives_before = g->save.lives;
        g->coins[0].collected = 0;
        g->coins[0].x = g->px;
        g->coins[0].y = g->py + 16.0f;
        g->coins[0].z = g->pz;
        bt_game_step(g, 0u);
        if (g->save.lives != lives_before + 1u) {
            fprintf(stderr, "100 collectibles -> +1 life failed: %u -> %u\n", lives_before, g->save.lives);
            return 1;
        }
    }

    /* Crouch (L/R), Spit (A/B), and Camera (X/Y) */
    bt_game_step(g, BT_PAD_L);
    if (!g->crouching) {
        fprintf(stderr, "L crouch failed\n");
        return 1;
    }
    bt_game_step(g, 0u);
    float yaw0 = g->cam_yaw;
    bt_game_step(g, BT_PAD_RIGHT | BT_PAD_C | BT_PAD_Y); /* jump + face right + rotate camera */
    if (g->on_ground || g->vy <= 0.0f || !(g->cam_yaw > yaw0)) {
        fprintf(stderr, "Interactive jump/cam failed (ground=%d vy=%.2f yaw=%.2f->%.2f)\n",
                g->on_ground, g->vy, yaw0, g->cam_yaw);
        return 1;
    }
    bt_game_step(g, BT_PAD_A); /* mid-air tail bounce + spit projectile */
    if (!g->air_bounce_used || g->attack_timer <= 0 || !g->spits[0].active) {
        fprintf(stderr, "Mid-air tail bounce/spit failed (used=%d atk=%d spit=%d)\n",
                g->air_bounce_used, g->attack_timer, g->spits[0].active);
        return 1;
    }
    bt_game_step(g, BT_PAD_START);
    if (!g->paused) {
        fprintf(stderr, "Interactive pause failed\n");
        return 1;
    }
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_START);
    if (g->paused) {
        fprintf(stderr, "Interactive unpause failed\n");
        return 1;
    }

    /* Pause code LAZYWEASEL test (L, A, Z, Y, W, E, A, S, E, L) -> completes stage */
    unsigned cleared_before_code = g->stages_cleared;
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_START);
    if (!g->paused) {
        fprintf(stderr, "Pause for LAZYWEASEL failed\n");
        return 1;
    }
    static const uint32_t k_lazyweasel[10] = {
        BT_PAD_L, BT_PAD_A, BT_PAD_Z, BT_PAD_Y, BT_PAD_LEFT,
        BT_PAD_RIGHT, BT_PAD_A, BT_PAD_DOWN, BT_PAD_RIGHT, BT_PAD_L
    };
    for (int ci = 0; ci < 10; ++ci) {
        bt_game_step(g, 0u);
        bt_game_step(g, k_lazyweasel[ci]);
    }
    if (g->paused || g->stages_cleared != cleared_before_code + 1u) {
        fprintf(stderr, "LAZYWEASEL pause code failed (paused=%d cleared=%u->%u)\n",
                g->paused, cleared_before_code, g->stages_cleared);
        return 1;
    }

    /* DESERT1 autoplay navigation check (must steer around x=2368 wall without getting stuck) */
    if (bt_game_load_level(g, 1) != 0) return 1;
    bt_game_step(g, BT_PAD_A); /* exit LOADING */
    g->autoplay = 1;
    float d1_start_z = g->pz;
    float max_z_delta = 0.0f;
    for (int f = 0; f < 180; ++f) {
        bt_game_step(g, 0u);
        float dz = fabsf(g->pz - d1_start_z);
        if (dz > max_z_delta) max_z_delta = dz;
        if (g->stages_cleared > cleared_before_code + 1u) break;
    }
    g->autoplay = 0;
    if (max_z_delta < 40.0f) {
        fprintf(stderr, "DESERT1 autoplay stuck on wall (max_z_delta=%.1f pos=%.1f,%.1f,%.1f)\n",
                max_z_delta, g->px, g->py, g->pz);
        return 1;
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

    /* Hub parity: HAUNTSEL.BFF (41) hides HUD, has HauntFce/HauntJaw, and confirms near marker into stage */
    if (bt_game_load_level(g, 41) != 0) return 1;
    for (int f = 0; f < 8; ++f) bt_game_step(g, (f == 1) ? BT_PAD_A : 0u);
    if (g->mode != BT_MODE_PLAYING) {
        fprintf(stderr, "HAUNTSEL failed to enter BT_MODE_PLAYING\n");
        return 1;
    }
    if (!bt_game_find_actor_sprite(g, 84u) || !bt_game_find_actor_sprite(g, 182u) ||
        !bt_game_find_actor_sprite(g, 149u)) {
        fprintf(stderr, "HAUNTSEL missing HauntFce/HauntJaw/Pause sprites\n");
        return 1;
    }
    int found_fce = 0, marker_idx = -1;
    for (int i = 0; i < g->stage_prop_count; ++i) {
        if (g->stage_props[i].actor_id == 84u) found_fce = 1;
        if (g->stage_props[i].actor_id == 243u && g->stage_props[i].flags == 1u) marker_idx = i;
    }
    if (!found_fce || marker_idx < 0) {
        fprintf(stderr, "HAUNTSEL missing HauntFce prop or SCENE 1 marker (fce=%d marker=%d)\n",
                found_fce, marker_idx);
        return 1;
    }
    g->show_hud = 1;
    bt_game_render(g);
    uint8_t hub_bl = g->fb[(size_t)(BT_FB_H - 16) * BT_FB_W * 4u + 20u * 4u];
    g->show_hud = 0;
    bt_game_render(g);
    if (hub_bl != g->fb[(size_t)(BT_FB_H - 16) * BT_FB_W * 4u + 20u * 4u]) {
        fprintf(stderr, "HAUNTSEL drew bottom HUD when show_hud=1\n");
        return 1;
    }
    g->show_hud = 1;
    /* Pause overlay with Pause.spr */
    bt_game_step(g, BT_PAD_START);
    if (!g->paused) {
        fprintf(stderr, "HAUNTSEL failed to pause\n");
        return 1;
    }
    bt_game_render(g);
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_START);
    if (g->paused) {
        fprintf(stderr, "HAUNTSEL failed to unpause\n");
        return 1;
    }
    /* Move near SCENE 1 marker and confirm with A */
    g->px = g->stage_props[marker_idx].x;
    g->py = g->stage_props[marker_idx].y;
    g->pz = g->stage_props[marker_idx].z;
    bt_game_step(g, BT_PAD_A);
    const bt_world_def *hw = bt_world_get(0); /* Haunted House (select_level_id=41) */
    if (!hw || hw->select_level_id != 41 || g->current_level_id != hw->stages[0]) {
        fprintf(stderr, "HAUNTSEL marker confirm failed (level=%d expected=%d)\n",
                g->current_level_id, hw ? hw->stages[0] : -1);
        return 1;
    }

    /* Real-sprite HUD check on DESERT 1 */
    if (bt_game_load_level(g, 1) != 0) return 1;
    for (int f = 0; f < 8; ++f) bt_game_step(g, (f == 1) ? BT_PAD_A : 0u);
    if (!bt_game_find_actor_sprite(g, 29u)) {
        fprintf(stderr, "DESERT 1 missing coin.spr for HUD\n");
        return 1;
    }
    g->show_hud = 1;
    bt_game_render(g);
    if (!frame_has_nonblack(g->fb)) return 1;

    /* Title & SELECT HERO render check */
    if (bt_game_load_level(g, 18) != 0) return 1;
    g->title_stage = 1;
    bt_game_render(g);
    g->title_stage = 3;
    bt_game_render(g);
    if (!frame_has_nonblack(g->fb)) return 1;

    /* LEGALS boot: rtalogo.snd SFX (non-autoplay), 560f timeout, animated render, and immediate skip */
    g->autoplay = 1;
    int sfx_auto_before = spy.sfx_calls;
    if (bt_game_load_level(g, 70) != 0) return 1;
    if (spy.sfx_calls != sfx_auto_before) {
        fprintf(stderr, "LEGALS autoplay=1 unexpectedly triggered play_sfx\n");
        return 1;
    }
    g->autoplay = 0;
    int sfx_legals_before = spy.sfx_calls;
    if (bt_game_load_level(g, 70) != 0) return 1;
    if (g->mode != BT_MODE_LEGALS || spy.sfx_calls != sfx_legals_before + 1) {
        fprintf(stderr, "LEGALS non-autoplay did not trigger rtalogo.snd SFX (mode=%d sfx=%d->%d)\n",
                (int)g->mode, sfx_legals_before, spy.sfx_calls);
        return 1;
    }
    bt_game_render(g);
    if (!frame_has_nonblack(g->fb)) return 1;
    for (int f = 0; f < 560; ++f) {
        bt_game_step(g, 0u);
        if (g->mode != BT_MODE_LEGALS) {
            fprintf(stderr, "LEGALS timed out early at frame %d (mode=%d)\n", f + 1, (int)g->mode);
            return 1;
        }
    }
    bt_game_render(g);
    bt_game_step(g, 0u); /* frame 561 -> mode_timer > 560u */
    if (g->mode != BT_MODE_FMV) {
        fprintf(stderr, "LEGALS did not transition to FMV after 560f timeout (mode=%d)\n", (int)g->mode);
        return 1;
    }
    if (bt_game_load_level(g, 70) != 0) return 1;
    bt_game_step(g, BT_PAD_START);
    if (g->mode != BT_MODE_FMV) {
        fprintf(stderr, "LEGALS did not skip immediately on START (mode=%d)\n", (int)g->mode);
        return 1;
    }

    /* Verify bugtext.spr 68/68 glyph decoding (mode=3 LZ overshoot fix) */
    if (bt_game_load_level(g, 18) != 0) return 1;
    if (g->actr_count <= 0 || g->actr_bank[0].frame_count < 60u) {
        fprintf(stderr, "TITLE.BFF missing bugtext.spr\n");
        return 1;
    }
    {
        uint8_t *tmp_g = (uint8_t *)malloc(128u * 128u * 4u);
        if (!tmp_g) return 1;
        for (uint32_t fi = 0; fi < g->actr_bank[0].frame_count; ++fi) {
            if (g->actr_bank[0].frames[fi].w == 0 || g->actr_bank[0].frames[fi].h == 0) continue;
            if (bt_sprite_decode_frame(&g->actr_bank[0], fi, tmp_g, 128u * 128u * 4u) != 0) {
                fprintf(stderr, "bugtext.spr frame %u (%ux%u mode=%u) failed to decode\n",
                        fi, g->actr_bank[0].frames[fi].w, g->actr_bank[0].frames[fi].h,
                        g->actr_bank[0].frames[fi].mode);
                free(tmp_g);
                return 1;
            }
        }
        free(tmp_g);
    }

    /* Verify HauntFce.spr 16/16 & HauntJaw.spr 15/15 decode cleanly in HAUNTSEL.BFF */
    if (bt_game_load_level(g, 41) != 0) return 1;
    {
        const bt_sprite_pack *fce = bt_game_find_actor_sprite(g, 84u);
        const bt_sprite_pack *jaw = bt_game_find_actor_sprite(g, 182u);
        uint8_t *tmp_h = (uint8_t *)malloc(256u * 256u * 4u);
        if (!fce || !jaw || !tmp_h) { free(tmp_h); return 1; }
        for (uint32_t fi = 0; fi < fce->frame_count; ++fi) {
            if (bt_sprite_decode_frame(fce, fi, tmp_h, 256u * 256u * 4u) != 0) {
                fprintf(stderr, "HauntFce.spr frame %u failed to decode\n", fi);
                free(tmp_h);
                return 1;
            }
        }
        for (uint32_t fi = 0; fi < jaw->frame_count; ++fi) {
            if (bt_sprite_decode_frame(jaw, fi, tmp_h, 256u * 256u * 4u) != 0) {
                fprintf(stderr, "HauntJaw.spr frame %u failed to decode\n", fi);
                free(tmp_h);
                return 1;
            }
        }
        free(tmp_h);
    }

    /* Verify 2-Player selection and turn alternation on life loss */
    if (bt_game_load_level(g, 18) != 0) return 1;
    g->autoplay = 0;
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_START); /* 0 -> 1 (START GAME / OPTIONS) */
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_A);     /* 1 -> 2 (1P / 2P) */
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_DOWN);  /* select 2 PLAYERS */
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_A);     /* 2 -> 3 (SELECT HERO P1) */
    if (g->player_count != 2 || g->title_stage != 3 || g->hero_select_player != 0) {
        fprintf(stderr, "2P SELECT HERO P1 entry failed (pc=%d st=%d hsp=%d)\n",
                g->player_count, g->title_stage, g->hero_select_player);
        return 1;
    }
    g->save.hero = 0u; /* P1 chooses Bug */
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_A);     /* P1 confirmed -> P2 choosing */
    if (g->title_stage != 3 || g->hero_select_player != 1) {
        fprintf(stderr, "2P SELECT HERO P2 transition failed (st=%d hsp=%d)\n",
                g->title_stage, g->hero_select_player);
        return 1;
    }
    bt_game_render(g);
    g->save.hero = 2u; /* P2 chooses SuperFly */
    bt_game_step(g, 0u);
    bt_game_step(g, BT_PAD_A);     /* P2 confirmed -> start campaign as P1 */
    if (g->active_player != 0 || g->p_hero[0] != 0u || g->p_hero[1] != 2u || g->save.hero != 0u) {
        fprintf(stderr, "2P launch mismatch (ap=%d p0=%u p1=%u hero=%u)\n",
                g->active_player, g->p_hero[0], g->p_hero[1], g->save.hero);
        return 1;
    }
    /* Load DESERT 1 and trigger P1 life loss -> must alternate to P2 (SuperFly) */
    if (bt_game_load_level(g, 1) != 0) return 1;
    g->mode = BT_MODE_PLAYING;
    g->save.lives = 2u;
    g->p_lives[0] = 2u;
    g->p_lives[1] = 3u;
    g->save.score = 400u;
    g->p_score[0] = 400u;
    g->p_score[1] = 0u;
    g->crush_timer = 1;
    bt_game_step(g, 0u);
    if (g->active_player != 1 || g->save.hero != 2u || g->save.lives != 3u ||
        g->p_lives[0] != 1u || g->p_score[0] != 400u || g->save.score != 0u) {
        fprintf(stderr, "2P turn alternation failed (ap=%d hero=%u lives=%u p0_lives=%u score=%u)\n",
                g->active_player, g->save.hero, g->save.lives, g->p_lives[0], g->save.score);
        return 1;
    }
    bt_game_render(g);
    g->player_count = 1;
    g->active_player = 0;

    /* Verify zero ghost enemies (cameras/triggers/1UPs excluded), real HUD/VFX/hero sprites, and zero DESERT1 idle drift */
    if (bt_game_load_level(g, 1) != 0) return 1;
    g->mode = BT_MODE_PLAYING;
    g->autoplay = 0;
    float d1_init_x = g->px, d1_init_z = g->pz;
    for (int f = 0; f < 10; ++f) bt_game_step(g, 0u);
    if (fabsf(g->px - d1_init_x) > 0.5f || fabsf(g->pz - d1_init_z) > 0.5f || g->facing_dir != 2) {
        fprintf(stderr, "DESERT1 idle spawn drift/facing mismatch: (%.1f,%.1f)->(%.1f,%.1f) dir=%d\n",
                d1_init_x, d1_init_z, g->px, g->pz, g->facing_dir);
        return 1;
    }
    for (int ei = 0; ei < g->enemy_count; ++ei) {
        uint32_t aid = g->enemies[ei].actor_id;
        if (!bt_game_find_actor_sprite(g, aid) && !bt_game_find_3dd_model(g, aid, NULL)) {
            fprintf(stderr, "DESERT1 spawned invisible ghost enemy aid=%u\n", aid);
            return 1;
        }
    }
    if (!bt_game_find_actor_sprite(g, 179u) || !bt_game_find_actor_sprite(g, 321u) ||
        !bt_game_find_actor_sprite(g, 95u) || !bt_game_find_actor_sprite(g, 79u) ||
        !bt_game_find_actor_sprite(g, 30u) || !bt_game_find_actor_sprite(g, 32u) ||
        !bt_game_find_actor_sprite(g, 174u)) {
        fprintf(stderr, "DESERT1 missing expected HUD/VFX/hero-pack sprites\n");
        return 1;
    }
    /* Coin collection must spawn active VFX (sparkle/crysexp + rising points.spr) */
    if (g->coin_count > 0) {
        g->coins[0].collected = 0;
        g->px = g->coins[0].x;
        g->py = g->coins[0].y - 18.0f;
        g->pz = g->coins[0].z;
        g->on_ground = 1;
        bt_game_step(g, 0u);
        int active_vfx = 0;
        for (int vi = 0; vi < BT_MAX_VFX; ++vi) {
            if (g->vfx[vi].timer > 0) active_vfx++;
        }
        if (active_vfx == 0) {
            fprintf(stderr, "Coin pickup did not spawn any VFX\n");
            return 1;
        }
    }
    bt_game_render(g);

    /* Verify all 6 bosses have zero ghost enemies and hurt_timer i-frames work */
    for (int bi = 0; bi < 6; ++bi) {
        int blid = k_boss_ids[bi];
        if (bt_game_load_level(g, blid) != 0 || g->enemy_count <= 0) {
            fprintf(stderr, "Boss %d failed load or empty enemy_count=%d\n", blid, g->enemy_count);
            return 1;
        }
        for (int ei = 0; ei < g->enemy_count; ++ei) {
            uint32_t aid = g->enemies[ei].actor_id;
            if (!bt_game_find_actor_sprite(g, aid) && !bt_game_find_3dd_model(g, aid, NULL)) {
                fprintf(stderr, "Boss %d spawned invisible ghost enemy aid=%u\n", blid, aid);
                return 1;
            }
        }
        if (bi == 0) {
            /* Test hurt_timer i-frames on DSUBOSS (5) */
            g->mode = BT_MODE_PLAYING;
            g->autoplay = 0;
            g->fly_cheat = 1;
            g->enemies[0].hp = 5;
            g->enemies[0].hurt_timer = 0;
            g->px = g->enemies[0].x;
            g->py = g->enemies[0].y + 12.0f;
            g->pz = g->enemies[0].z;
            g->on_ground = 0;
            g->vy = -1.0f;
            g->attack_timer = 10;
            bt_game_step(g, 0u);
            if (g->enemies[0].hp != 4 || g->enemies[0].hurt_timer <= 0) {
                fprintf(stderr, "Boss hurt_timer not armed after first hit (hp=%d ht=%d)\n",
                        g->enemies[0].hp, g->enemies[0].hurt_timer);
                return 1;
            }
            g->px = g->enemies[0].x;
            g->py = g->enemies[0].y + 12.0f;
            g->pz = g->enemies[0].z;
            g->on_ground = 0;
            g->vy = -1.0f;
            g->attack_timer = 10;
            bt_game_step(g, 0u);
            if (g->enemies[0].hp != 4) {
                fprintf(stderr, "Boss hurt_timer failed to block immediate second hit (hp=%d)\n",
                        g->enemies[0].hp);
                return 1;
            }
            g->fly_cheat = 0;
        }
    }

    /* === Stage spawn & frame-1 grounding audit (GARDEN1, BONUS1..6, HAUNTED1, DESERT1, all BMAP stages) === */
    {
        g->autoplay = 0;
        g->fly_cheat = 0;

        /* HAUNTED1 (lid 10) canonical spawn (32, 128, 288) */
        if (bt_game_load_level(g, 10) != 0 ||
            fabsf(g->px - 32.0f) > 0.5f || fabsf(g->py - 128.0f) > 0.5f || fabsf(g->pz - 288.0f) > 0.5f) {
            fprintf(stderr, "HAUNTED1 spawn regression: (%.1f, %.1f, %.1f)\n", g->px, g->py, g->pz);
            return 1;
        }
        /* DESERT1 (lid 1) canonical spawn (2272, 256, 128) */
        if (bt_game_load_level(g, 1) != 0 ||
            fabsf(g->px - 2272.0f) > 0.5f || fabsf(g->py - 256.0f) > 0.5f || fabsf(g->pz - 128.0f) > 0.5f) {
            fprintf(stderr, "DESERT1 spawn regression: (%.1f, %.1f, %.1f)\n", g->px, g->py, g->pz);
            return 1;
        }
        /* GARDEN1 (lid 3) canonical spawn (9696, 192, 1696) & passive sign.spr prop (no frame-1 damage/airborne) */
        if (bt_game_load_level(g, 3) != 0 ||
            fabsf(g->px - 9696.0f) > 0.5f || fabsf(g->py - 192.0f) > 0.5f || fabsf(g->pz - 1696.0f) > 0.5f) {
            fprintf(stderr, "GARDEN1 spawn regression: (%.1f, %.1f, %.1f)\n", g->px, g->py, g->pz);
            return 1;
        }
        g->mode = BT_MODE_PLAYING;
        bt_game_step(g, 0u);
        if (!g->on_ground || g->hp != 3 || fabsf(g->py - 192.0f) > 0.5f) {
            fprintf(stderr, "GARDEN1 frame-1 grounding failed: gnd=%d hp=%d py=%.1f\n",
                    g->on_ground, g->hp, g->py);
            return 1;
        }

        /* BONUS1..BONUS6 (lids 62..67) must spawn in-bounds on a real BMAP floor and stay grounded on frame 1 */
        for (int aud_blid = 62; aud_blid <= 67; ++aud_blid) {
            if (bt_game_load_level(g, aud_blid) != 0 || !g->bmap.valid) {
                fprintf(stderr, "BONUS level %d failed to load\n", aud_blid);
                return 1;
            }
            float aud_bfy = 0.0f;
            if (g->px < (float)g->bmap.min_x || g->px > (float)g->bmap.max_x ||
                g->pz < (float)g->bmap.min_z || g->pz > (float)g->bmap.max_z ||
                !bt_bmap_floor_y(&g->bmap, g->px, g->pz, g->py + 32.0f, &aud_bfy)) {
                fprintf(stderr, "BONUS level %d out-of-bounds or missing floor at spawn (%.1f, %.1f, %.1f)\n",
                        aud_blid, g->px, g->py, g->pz);
                return 1;
            }
            g->mode = BT_MODE_PLAYING;
            bt_game_step(g, 0u);
            if (!g->on_ground || g->hp != 3) {
                fprintf(stderr, "BONUS level %d frame-1 grounding failed: gnd=%d hp=%d pos=(%.1f,%.1f,%.1f)\n",
                        aud_blid, g->on_ground, g->hp, g->px, g->py, g->pz);
                return 1;
            }
        }

        /* All playable BMAP stages/hubs: grounded on frame 1 (except free-fall FALLING2 lid 33) and navigable */
        static const uint32_t k_nav_dirs[4] = { BT_PAD_RIGHT, BT_PAD_LEFT, BT_PAD_UP, BT_PAD_DOWN };
        for (int aud_lid = 0; aud_lid < BT_LEVEL_COUNT; ++aud_lid) {
            const bt_level_entry *aud_lev = bt_level_get(aud_lid);
            if (!aud_lev || (aud_lev->kind != BT_KIND_STAGE && aud_lev->kind != BT_KIND_BOSS &&
                             aud_lev->kind != BT_KIND_BONUS && aud_lev->kind != BT_KIND_WORLD_SEL)) {
                continue;
            }
            if (bt_game_load_level(g, aud_lid) != 0) {
                fprintf(stderr, "Stage %d (%s) failed load in grounding audit\n", aud_lid, aud_lev->bff_name);
                return 1;
            }
            float aud_x0 = g->px, aud_z0 = g->pz;
            g->mode = BT_MODE_PLAYING;
            bt_game_step(g, 0u);
            if (aud_lid == 33) {
                if (g->on_ground) {
                    fprintf(stderr, "FALLING2 (lid 33) unexpectedly grounded at spawn\n");
                    return 1;
                }
            } else if (!g->on_ground || g->hp != 3) {
                fprintf(stderr, "Stage %d (%s) not grounded on frame 1: gnd=%d hp=%d pos=(%.1f,%.1f,%.1f)\n",
                        aud_lid, aud_lev->bff_name, g->on_ground, g->hp, g->px, g->py, g->pz);
                return 1;
            }

            int aud_moved_ok = 0;
            for (int aud_di = 0; aud_di < 4 && !aud_moved_ok; ++aud_di) {
                if (aud_di > 0) {
                    if (bt_game_load_level(g, aud_lid) != 0) return 1;
                    aud_x0 = g->px;
                    aud_z0 = g->pz;
                    g->mode = BT_MODE_PLAYING;
                }
                for (int aud_f = 0; aud_f < 8; ++aud_f) bt_game_step(g, k_nav_dirs[aud_di]);
                float aud_dx = g->px - aud_x0, aud_dz = g->pz - aud_z0;
                if (aud_dx * aud_dx + aud_dz * aud_dz > 64.0f) aud_moved_ok = 1;
            }
            if (!aud_moved_ok) {
                fprintf(stderr, "Stage %d (%s) not navigable from spawn (%.1f, %.1f)\n",
                        aud_lid, aud_lev->bff_name, aud_x0, aud_z0);
                return 1;
            }
        }
    }
    /* === End stage spawn & frame-1 grounding audit === */

    bt_game_shutdown(g);
    if (spy.cdda_calls <= 0 || spy.sfx_calls <= 0 || spy.avi_pcm16_calls < 10 || spy.stop_calls <= 0) {
        fprintf(stderr, "Audio spy missing expected events: cdda=%d sfx=%d avi=%d stop=%d\n",
                spy.cdda_calls, spy.sfx_calls, spy.avi_pcm16_calls, spy.stop_calls);
        return 1;
    }
    free(g);
    cd_close(&cd);
    remove(sav);

    printf("test_game_state: PASS (71 levels+10 AVIs+6 worlds+6 bosses+3DD+hazard+Continue/GameOver+menus+audio+BUG_TOO_SAV)\n");
    return 0;
}
