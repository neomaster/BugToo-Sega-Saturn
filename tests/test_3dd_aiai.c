#include "core/aiai.h"
#include "core/bff.h"
#include "core/bmap.h"
#include "core/cdimage.h"
#include "core/model_3dd.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *bff_path;
    int expected_3dd;
    int expected_scripts;
} world_spec;

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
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

    static const world_spec worlds[6] = {
        { "/DESERT1.BFF",  15, 48 },
        { "/HAUNTED1.BFF",  6, 37 },
        { "/KARNIV1.BFF",  16, 53 },
        { "/WATER1.BFF",    4, 43 },
        { "/SPACE1.BFF",   10, 47 },
        { "/PSYCH1.BFF",   15, 46 },
    };

    bt_bff_archive *arch = (bt_bff_archive *)calloc(1u, sizeof(bt_bff_archive));
    bt_aiai_bank *aiai = (bt_aiai_bank *)calloc(1u, sizeof(bt_aiai_bank));
    bt_bmap *bm = (bt_bmap *)calloc(1u, sizeof(bt_bmap));
    if (!arch || !aiai || !bm) {
        free(arch);
        free(aiai);
        free(bm);
        cd_close(&cd);
        return 1;
    }

    int total_3dd = 0;
    int total_scripts = 0;

    for (size_t w = 0; w < 6u; ++w) {
        size_t sz = 0;
        uint8_t *buf = cd_iso_read_all(&cd, worlds[w].bff_path, &sz);
        if (!buf) {
            fprintf(stderr, "Failed to read %s\n", worlds[w].bff_path);
            free(bm);
            free(aiai);
            free(arch);
            cd_close(&cd);
            return 1;
        }
        memset(arch, 0, sizeof(*arch));
        if (bt_bff_parse(buf, sz, arch) != 0) {
            fprintf(stderr, "bt_bff_parse failed for %s\n", worlds[w].bff_path);
            free(buf);
            free(bm);
            free(aiai);
            free(arch);
            cd_close(&cd);
            return 1;
        }

        const bt_bff_chunk *actr = bt_bff_find(arch, "ACTR", 0);
        if (!actr) {
            fprintf(stderr, "No ACTR chunk in %s\n", worlds[w].bff_path);
            free(buf);
            free(bm);
            free(aiai);
            free(arch);
            cd_close(&cd);
            return 1;
        }

        int loaded_3dd = 0;
        bt_model_3dd first_model;
        memset(&first_model, 0, sizeof(first_model));
        int have_first_model = 0;

        for (uint32_t i = 0; i < actr->count; ++i) {
            if (actr->sizes[i] >= 8u && rd_be32(actr->items[i] + 4u) == 3u) {
                bt_model_3dd m;
                if (bt_model_3dd_load(actr->items[i], actr->sizes[i], &m) != 0 ||
                    !m.valid || m.quad_count == 0 || m.vert_count == 0) {
                    fprintf(stderr, "bt_model_3dd_load failed in %s item %u\n",
                            worlds[w].bff_path, i);
                    bt_model_3dd_free(&m);
                    bt_model_3dd_free(&first_model);
                    free(buf);
                    free(bm);
                    free(aiai);
                    free(arch);
                    cd_close(&cd);
                    return 1;
                }
                loaded_3dd++;
                if (!have_first_model) {
                    first_model = m;
                    have_first_model = 1;
                } else {
                    bt_model_3dd_free(&m);
                }
            }
        }

        if (loaded_3dd != worlds[w].expected_3dd) {
            fprintf(stderr, "%s: loaded_3dd=%d expected=%d\n",
                    worlds[w].bff_path, loaded_3dd, worlds[w].expected_3dd);
            bt_model_3dd_free(&first_model);
            free(buf);
            free(bm);
            free(aiai);
            free(arch);
            cd_close(&cd);
            return 1;
        }
        total_3dd += loaded_3dd;

        const bt_bff_chunk *aiai_ch = bt_bff_find(arch, "AIAI", 0);
        if (!aiai_ch || bt_aiai_load(aiai_ch, aiai) != 0) {
            fprintf(stderr, "bt_aiai_load failed for %s\n", worlds[w].bff_path);
            bt_model_3dd_free(&first_model);
            free(buf);
            free(bm);
            free(aiai);
            free(arch);
            cd_close(&cd);
            return 1;
        }
        if (aiai->script_count != worlds[w].expected_scripts) {
            fprintf(stderr, "%s: script_count=%d expected=%d\n",
                    worlds[w].bff_path, aiai->script_count, worlds[w].expected_scripts);
            bt_model_3dd_free(&first_model);
            free(buf);
            free(bm);
            free(aiai);
            free(arch);
            cd_close(&cd);
            return 1;
        }
        total_scripts += aiai->script_count;

        if (w == 0) {
            const bt_ai_script *s_crystal = bt_aiai_find_by_actor_id(aiai, 30u);
            const bt_ai_script *s_spring = bt_aiai_find_by_actor_id(aiai, 113u);
            const bt_ai_script *s_goal = bt_aiai_find_by_actor_id(aiai, 34u);
            const bt_ai_script *s_cp = bt_aiai_find_by_actor_id(aiai, 262u);
            if (!s_crystal || s_crystal->role != BT_AI_CRYSTAL ||
                !s_spring || s_spring->role != BT_AI_SPRING ||
                !s_goal || s_goal->role != BT_AI_GOAL ||
                !s_cp || s_cp->role != BT_AI_CHECKPOINT) {
                fprintf(stderr, "DESERT1 AIAI role lookup failed\n");
                bt_model_3dd_free(&first_model);
                free(buf);
                free(bm);
                free(aiai);
                free(arch);
                cd_close(&cd);
                return 1;
            }

            /* Real -AICODE- bytecode VM execution check on DESERT1 scripts */
            bt_ai_world *vm = (bt_ai_world *)calloc(1u, sizeof(bt_ai_world));
            if (!vm) return 1;
            bt_ai_world_init(vm, aiai);
            int hi = bt_ai_world_spawn(vm, 1u, 0u, 100.0f, 100.0f, 100.0f, BT_ENT_HERO, 0);
            int si = bt_ai_world_spawn(vm, 113u, 0u, 100.0f, 100.0f, 100.0f, BT_ENT_PROP, 0);
            int gi = bt_ai_world_spawn(vm, 34u, 0u, 200.0f, 100.0f, 100.0f, BT_ENT_PROP, 1);
            int ci = bt_ai_world_spawn(vm, 30u, 0u, 150.0f, 100.0f, 100.0f, BT_ENT_COIN, 0);
            for (int f = 0; f < 4; ++f) bt_ai_world_step(vm);
            if (vm->opcodes_executed < 10u || ci < 0) {
                fprintf(stderr, "DESERT1 VM startup opcodes_executed=%u\n", vm->opcodes_executed);
                free(vm);
                return 1;
            }
            /* Trigger BUGSTOP.OUT touch bit (0x800) and step past sleep(30) -> expects op_A4 #68 */
            vm->actors[si].flags |= 0x800u;
            vm->actors[gi].flags |= 0x800u;
            int saw_spring_vy = 0;
            for (int f = 0; f < 45; ++f) {
                bt_ai_world_step(vm);
                if (vm->actors[hi].vy > 0) saw_spring_vy = 1;
            }
            if (!saw_spring_vy || vm->requested_level_id != 68) {
                fprintf(stderr, "DESERT1 VM interaction check failed: spring_vy=%d req_lvl=%d ops=%u\n",
                        saw_spring_vy, vm->requested_level_id, vm->opcodes_executed);
                free(vm);
                return 1;
            }
            free(vm);

            const bt_bff_chunk *bmap_ch = bt_bff_find(arch, "BMAP", 0);
            if (!bmap_ch || bt_bmap_decode(bmap_ch->items[0], bmap_ch->sizes[0], bm) != 0 ||
                !bm->cell_grid) {
                fprintf(stderr, "DESERT1 BMAP cell_grid decode failed\n");
                bt_model_3dd_free(&first_model);
                free(buf);
                free(bm);
                free(aiai);
                free(arch);
                cd_close(&cd);
                return 1;
            }

            float top_y = 0.0f;
            float cx = 0.5f * ((float)first_model.min_x + (float)first_model.max_x);
            float cz = 0.5f * ((float)first_model.min_z + (float)first_model.max_z);
            if (!bt_model_3dd_top_y(&first_model, 0.0f, 0.0f, 0.0f, cx, cz, 5000.0f, &top_y)) {
                fprintf(stderr, "bt_model_3dd_top_y failed on first DESERT1 3DD model\n");
                bt_bmap_free(bm);
                bt_model_3dd_free(&first_model);
                free(buf);
                free(bm);
                free(aiai);
                free(arch);
                cd_close(&cd);
                return 1;
            }

            const unsigned fw = 320u, fh = 224u;
            uint8_t *fb = (uint8_t *)calloc((size_t)fw * (size_t)fh * 4u, 1u);
            float *zb = (float *)malloc((size_t)fw * (size_t)fh * sizeof(float));
            if (!fb || !zb) {
                free(fb);
                free(zb);
                bt_bmap_free(bm);
                bt_model_3dd_free(&first_model);
                free(buf);
                free(bm);
                free(aiai);
                free(arch);
                cd_close(&cd);
                return 1;
            }
            for (unsigned p = 0; p < fw * fh; ++p) zb[p] = 1.0e9f;

            bt_bmap_camera cam = { 0.0f, (float)first_model.max_y + 120.0f, -350.0f,
                                   0.0f, -0.25f, 260.0f, 0 };
            bt_model_3dd_render_z(&first_model, bm, &cam, 0.0f, 0.0f, 0.0f, fb, zb, fw, fh);

            int written_px = 0;
            for (unsigned p = 0; p < fw * fh; ++p) {
                if (zb[p] < 1.0e8f && fb[p * 4u + 3u] != 0u) {
                    written_px++;
                }
            }
            free(fb);
            free(zb);
            bt_bmap_free(bm);

            if (written_px == 0) {
                fprintf(stderr, "bt_model_3dd_render_z wrote 0 pixels\n");
                bt_model_3dd_free(&first_model);
                free(buf);
                free(bm);
                free(aiai);
                free(arch);
                cd_close(&cd);
                return 1;
            }
        }

        bt_model_3dd_free(&first_model);
        free(buf);
    }

    free(bm);
    free(aiai);
    free(arch);
    cd_close(&cd);

    printf("test_3dd_aiai OK (66 .3DD across 6 worlds: %d, total AIAI scripts: %d)\n",
           total_3dd, total_scripts);
    return (total_3dd == 66) ? 0 : 1;
}
