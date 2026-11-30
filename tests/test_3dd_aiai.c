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

    /* Synthetic regression test for newly implemented -AICODE- opcodes:
     * 0x4E (gravity), 0x7C (ballistic arc), 0x83/0x84 (16.16 conv), 0x8C (pad), 0x9B/0x98 (seq), 0xA5 (hero pos) */
    {
        uint8_t syn[0xA0];
        memset(syn, 0, sizeof(syn));
        size_t o = 0x48u;
        #define EMIT16(v) do { syn[o++] = (uint8_t)(((v) >> 8) & 0xFFu); syn[o++] = (uint8_t)((v) & 0xFFu); } while (0)
        /* op 0xA5: copy hero pos into var[0..2] */
        EMIT16(0x00A5u);
        /* op 0x83 var[0]: fixed16 -> int (123) */
        EMIT16(0x0083u); EMIT16(0u);
        /* op 0x84 var[0]: int -> fixed16 (123 << 16) */
        EMIT16(0x0084u); EMIT16(0u);
        /* op 0x4E imm32 0x00010000: gravity = 1.0 */
        EMIT16(0x004Eu); EMIT16(0xFFFFu); EMIT16(0x0001u); EMIT16(0x0000u);
        /* op 0x7C imm32(tx=10), imm32(ty=20), imm32(tz=0), imm32(dur=2) */
        EMIT16(0x007Cu);
        EMIT16(0xFFFFu); EMIT16(0u); EMIT16(10u);
        EMIT16(0xFFFFu); EMIT16(0u); EMIT16(20u);
        EMIT16(0xFFFFu); EMIT16(0u); EMIT16(0u);
        EMIT16(0xFFFFu); EMIT16(0u); EMIT16(2u);
        /* op 0x9B imm16 3: set seq_id=3 */
        EMIT16(0x009Bu); EMIT16(0xFFFFu); EMIT16(3u);
        /* op 0x8C mask=0x0001 -> skip the poisoned 0x9B (6 bytes) */
        {
            uint16_t dst_after_poison = (uint16_t)(o + 12u + 6u);
            EMIT16(0x008Cu); EMIT16(0xFFFFu); EMIT16(0x0001u);
            EMIT16(0xFFFFu); EMIT16(0u); EMIT16(dst_after_poison);
            EMIT16(0x009Bu); EMIT16(0xFFFFu); EMIT16(9u); /* skipped if mask 1 held */
        }
        /* op 0x98 seq=3 -> jump to halt(0x0033), skipping poisoned 0x009B */
        {
            uint16_t dst_halt = (uint16_t)(o + 12u + 6u);
            EMIT16(0x0098u); EMIT16(0xFFFFu); EMIT16(3u);
            EMIT16(0xFFFFu); EMIT16(0u); EMIT16(dst_halt);
            EMIT16(0x009Bu); EMIT16(0xFFFFu); EMIT16(8u); /* skipped if seq_id == 3 */
            EMIT16(0x0033u); /* halt cleanly */
        }
        #undef EMIT16

        bt_aiai_bank sb;
        memset(&sb, 0, sizeof(sb));
        sb.script_count = 1;
        sb.scripts[0].actor_id = 777u;
        sb.scripts[0].has_aicode = 1;
        sb.scripts[0].bytecode = syn;
        sb.scripts[0].bytecode_size = (uint32_t)o;
        sb.scripts[0].event_offsets[0] = 0x48u;

        bt_ai_world *vw = (bt_ai_world *)calloc(1u, sizeof(bt_ai_world));
        if (!vw) return 1;
        bt_ai_world_init(vw, &sb);
        bt_ai_world_spawn(vw, 1u, 0u, 123.0f, 4.0f, 5.0f, BT_ENT_HERO, 0);
        int ai = bt_ai_world_spawn(vw, 777u, 0u, 0.0f, 0.0f, 0.0f, BT_ENT_ENEMY, 0);
        vw->btn_held = 0x0001u;
        bt_ai_world_step(vw);
        const bt_ai_actor *A = &vw->actors[ai];
        int ok = (A->vars[0] == (123 << 16) && A->vars[1] == (4 << 16) &&
                  A->seq_id == 3u && (A->flags & 0x10u) != 0u &&
                  A->vx == (5 << 16) && A->vy == (9 << 16));
        free(vw);
        if (!ok) {
            fprintf(stderr, "synthetic -AICODE- opcode test failed\n");
            return 1;
        }
    }

    /* Second synthetic suite for 185/185 expansion: 0x6A/0x68 shared, 0x89 find hero, 0x97 divmod, 0xA8/0xA9 globals, 0xB8 floor */
    {
        uint8_t syn2[0xA0];
        memset(syn2, 0, sizeof(syn2));
        size_t o = 0x48u;
        #define EMIT16(v) do { syn2[o++] = (uint8_t)(((v) >> 8) & 0xFFu); syn2[o++] = (uint8_t)((v) & 0xFFu); } while (0)
        /* var[0] = 25 -> store shared_a[3], load back; A8 global_reg[2] = 99 -> A9 into var[0]; 97 div by 4 on var[2] (wait: set var[2]=25) */
        EMIT16(0x003Du); EMIT16(0xFFFFu); EMIT16(0u); EMIT16(25u); EMIT16(0u); /* var[0]=25 */
        EMIT16(0x006Au); EMIT16(0xFFFFu); EMIT16(3u); /* shared_a[3] = 25 */
        EMIT16(0x00A8u); EMIT16(0xFFFFu); EMIT16(8u); EMIT16(0xFFFFu); EMIT16(0u); EMIT16(99u); /* global_regs[2] = 99 */
        EMIT16(0x00A9u); EMIT16(0xFFFFu); EMIT16(8u); /* var[0] = 99 */
        EMIT16(0x003Du); EMIT16(0xFFFFu); EMIT16(0u); EMIT16(25u); EMIT16(2u); /* var[2] = 25 */
        EMIT16(0x0097u); EMIT16(0xFFFFu); EMIT16(0u); EMIT16(4u); EMIT16(2u); /* var[2]=6, var[0]=1 */
        EMIT16(0x00A2u); EMIT16(0xFFFFu); EMIT16(0u); EMIT16(4u); /* snapshot vars */
        EMIT16(0x00B8u); /* var[0] = 2 (on ground since flags & 0x10 == 0) */
        EMIT16(0x0089u); EMIT16(0xFFFFu); EMIT16(1u); EMIT16(0xFFFFu); EMIT16(0u); /* find hero -> var[0..2] */
        EMIT16(0x0068u); EMIT16(0xFFFFu); EMIT16(3u); /* var[0] = shared_a[3] (25) */
        EMIT16(0x0033u);
        #undef EMIT16

        bt_aiai_bank sb;
        memset(&sb, 0, sizeof(sb));
        sb.script_count = 1;
        sb.scripts[0].actor_id = 778u;
        sb.scripts[0].has_aicode = 1;
        sb.scripts[0].bytecode = syn2;
        sb.scripts[0].bytecode_size = (uint32_t)o;
        sb.scripts[0].event_offsets[0] = 0x48u;

        bt_ai_world *vw = (bt_ai_world *)calloc(1u, sizeof(bt_ai_world));
        if (!vw) return 1;
        bt_ai_world_init(vw, &sb);
        bt_ai_world_spawn(vw, 1u, 0u, 10.0f, 20.0f, 30.0f, BT_ENT_HERO, 0);
        int ai = bt_ai_world_spawn(vw, 778u, 0u, 0.0f, 0.0f, 0.0f, BT_ENT_ENEMY, 0);
        bt_ai_world_step(vw);
        const bt_ai_actor *A = &vw->actors[ai];
        int ok2 = (vw->shared_a[3] == 25 && vw->global_regs[2] == 99 &&
                   A->vars[0] == 25 && A->vars[1] == (20 << 16) && A->vars[2] == (30 << 16) &&
                   A->saved_vars[0] == 1 && A->saved_vars[2] == 6);
        free(vw);
        if (!ok2) {
            fprintf(stderr, "synthetic 185/185 expansion test failed\n");
            return 1;
        }
    }

    return (total_3dd == 66) ? 0 : 1;
}
