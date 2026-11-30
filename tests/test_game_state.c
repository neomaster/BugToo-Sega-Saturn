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
