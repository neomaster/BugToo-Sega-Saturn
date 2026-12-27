#include "game_state.h"
#include "bt_font.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void emit_audio(bt_game *g, bt_audio_cmd_kind kind, int track,
                       const int8_t *pcm8, const int16_t *pcm16,
                       size_t len, unsigned rate, unsigned ch) {
    if (!g->audio_cb) return;
    bt_audio_cmd cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.kind = kind;
    cmd.track = track;
    cmd.pcm8 = pcm8;
    cmd.pcm16 = pcm16;
    cmd.length = len;
    cmd.rate = rate;
    cmd.channels = ch;
    g->audio_cb(&cmd, g->audio_user);
}

static void play_sfx(bt_game *g, int clip_idx) {
    if (!g->sfx_on || g->sndd.clip_count <= 0) return;
    int idx = clip_idx % g->sndd.clip_count;
    if (idx < 0) idx += g->sndd.clip_count;
    /* Prevent rapid-fire identical clip buzzing (min 10 frames / ~166ms cooldown per clip) */
    if (idx < BT_SNDD_MAX_CLIPS && g->sfx_last_frame[idx] != 0u &&
        g->total_frames >= g->sfx_last_frame[idx] &&
        (g->total_frames - g->sfx_last_frame[idx]) < 10u) {
        return;
    }
    const bt_sndd_clip *c = &g->sndd.clips[idx];
    if (c->pcm8 && c->length > 0) {
        if (idx < BT_SNDD_MAX_CLIPS) g->sfx_last_frame[idx] = g->total_frames ? g->total_frames : 1u;
        g->sfx_triggered++;
        emit_audio(g, BT_AUDIO_SFX_PCM8, 0, c->pcm8, NULL, c->length, c->sample_rate, 1u);
    }
}

const bt_sprite_pack *bt_game_find_actor_sprite(const bt_game *g, uint32_t actor_id) {
    if (!g) return NULL;
    for (int i = 0; i < g->actr_count; ++i) {
        if (g->actr_bank[i].valid && g->actr_bank[i].actor_id == actor_id) {
            return &g->actr_bank[i];
        }
    }
    if (actor_id != 1u) {
        int lim = g->active_hero_pack_count;
        if (lim > g->hero_pack_count) lim = g->hero_pack_count;
        for (int hi = 0; hi < lim; ++hi) {
            if (g->hero_packs[hi].valid && g->hero_packs[hi].actor_id == actor_id) {
                return &g->hero_packs[hi];
            }
        }
    }
    return NULL;
}

static void spawn_vfx_ex(bt_game *g, float x, float y, float z,
                         uint32_t actor_id, uint32_t seq_idx,
                         int duration, float vy) {
    if (!g || duration <= 0) return;
    int slot = 0;
    for (int i = 0; i < BT_MAX_VFX; ++i) {
        if (g->vfx[i].timer <= 0) { slot = i; break; }
        if (g->vfx[i].timer < g->vfx[slot].timer) slot = i;
    }
    g->vfx[slot].x = x;
    g->vfx[slot].y = y;
    g->vfx[slot].z = z;
    g->vfx[slot].vy = vy;
    g->vfx[slot].actor_id = actor_id;
    g->vfx[slot].seq_idx = seq_idx;
    g->vfx[slot].timer = duration;
    g->vfx[slot].max_timer = duration;
}

static void spawn_vfx(bt_game *g, float x, float y, float z, uint32_t actor_id, int duration) {
    spawn_vfx_ex(g, x, y, z, actor_id, 0u, duration, 0.0f);
}

const bt_model_3dd *bt_game_find_3dd_model(const bt_game *g, uint32_t actor_id, int *out_idx) {
    if (!g) return NULL;
    for (int i = 0; i < g->model_3dd_count; ++i) {
        if (g->model_bank[i].valid && g->model_bank[i].actor_id == actor_id) {
            if (out_idx) *out_idx = i;
            return &g->model_bank[i];
        }
    }
    if (out_idx) *out_idx = -1;
    return NULL;
}

static void free_level_assets(bt_game *g) {
    bt_back_free(&g->back);
    bt_bmap_free(&g->bmap);
    bt_sprite_free(&g->hero_spr);
    for (int i = 0; i < g->hero_pack_count; ++i) {
        bt_sprite_free(&g->hero_packs[i]);
    }
    g->hero_pack_count = 0;
    g->active_hero_pack_count = 0;
    for (int i = 0; i < g->actr_count; ++i) {
        bt_sprite_free(&g->actr_bank[i]);
    }
    g->actr_count = 0;
    for (int i = 0; i < g->model_3dd_count; ++i) {
        bt_model_3dd_free(&g->model_bank[i]);
    }
    g->model_3dd_count = 0;
    memset(&g->aiai_bank, 0, sizeof(g->aiai_bank));
    bt_ai_world_init(&g->ai_world, &g->aiai_bank);
    bt_sndd_free(&g->sndd);
    free(g->bff_raw);
    g->bff_raw = NULL;
    g->bff_raw_size = 0;
    memset(&g->bff, 0, sizeof(g->bff));
    g->prgb.valid = 0;
}

static void free_avi_assets(bt_game *g) {
    bt_duck_avi_close(&g->avi);
    free(g->avi_raw);
    g->avi_raw = NULL;
    g->avi_raw_size = 0;
}

static bt_ai_role classify_apc_actor(const bt_game *g, uint32_t aid) {
    const bt_ai_script *sc = bt_aiai_find_by_actor_id(&g->aiai_bank, aid);
    if (sc && sc->role != BT_AI_UNKNOWN) return sc->role;

    /* Fallback ID classification when a stage omits an .OUT script for an ID */
    if (aid == 30u) return BT_AI_CRYSTAL;
    if (aid == 29u) return BT_AI_COIN;
    if (aid == 28u) return BT_AI_BUGJUICE;
    if (aid == 38u || aid == 32u) return BT_AI_HEART;
    if (aid == 34u) return BT_AI_GOAL;
    if (aid == 113u) return BT_AI_SPRING;
    if (aid == 262u) return BT_AI_CHECKPOINT;
    if (aid == 79u || aid == 84u || aid == 149u || aid == 179u || aid == 182u ||
        aid == 321u || aid == 256u || aid == 294u || aid == 95u || aid == 174u ||
        aid == 392u || aid == 327u || aid == 16u || aid == 39u || aid == 292u ||
        aid == 355u || aid == 357u || aid == 358u ||
        (aid >= 242u && aid <= 247u) || (aid >= 369u && aid <= 374u)) {
        return BT_AI_UI;
    }
    return BT_AI_ENEMY;
}

static float query_world_floor_y(const bt_game *g, float wx, float wz, float max_y, int *has_floor) {
    float best = g->bmap.valid ? (float)g->bmap.min_y : 0.0f;
    int ok = 0;
    if (g->bmap.valid && bt_bmap_floor_y(&g->bmap, wx, wz, max_y, &best)) {
        ok = 1;
    }
    for (int i = 0; i < g->prop_3dd_count; ++i) {
        const bt_prop_3dd *P = &g->props_3dd[i];
        if (P->model_idx < 0 || P->model_idx >= g->model_3dd_count) continue;
        float ty = 0.0f;
        if (bt_model_3dd_top_y(&g->model_bank[P->model_idx], P->x, P->y, P->z,
                               wx, wz, max_y, &ty)) {
            if (!ok || ty > best) {
                best = ty;
                ok = 1;
            }
        }
    }
    if (has_floor) *has_floor = ok;
    return best;
}

static int can_step_to(const bt_game *g, float nx, float nz, float py) {
    if (g->bmap.valid) {
        if (nx < (float)g->bmap.min_x || nx > (float)g->bmap.max_x ||
            nz < (float)g->bmap.min_z || nz > (float)g->bmap.max_z) {
            return 0;
        }
        float rad = bt_bmap_wall_blocked(&g->bmap, g->px, py, g->pz, g->px, g->pz, 31.0f, 52.0f)
                    ? 14.0f : 31.0f;
        if (!(rad == 14.0f && bt_bmap_wall_blocked(&g->bmap, g->px, py, g->pz, g->px, g->pz, 14.0f, 52.0f)) &&
            bt_bmap_wall_blocked(&g->bmap, g->px, py, g->pz, nx, nz, rad, 52.0f)) {
            return 0;
        }
    }
    static const float k_offs[5][2] = {
        { 0.0f, 0.0f }, { 10.0f, 0.0f }, { -10.0f, 0.0f }, { 0.0f, 10.0f }, { 0.0f, -10.0f }
    };
    for (int i = 0; i < 5; ++i) {
        int has_wall = 0;
        float wall_fy = query_world_floor_y(g, nx + k_offs[i][0], nz + k_offs[i][1], py + 72.0f, &has_wall);
        if (has_wall && wall_fy > py + 24.0f) {
            int cur_has = 0;
            float cur_fy = query_world_floor_y(g, g->px + k_offs[i][0], g->pz + k_offs[i][1], py + 72.0f, &cur_has);
            if (!(cur_has && cur_fy > py + 24.0f)) {
                return 0;
            }
        }
    }
    return 1;
}

static void snap_to_bmap_grid(const bt_game *g, float *x, float *y, float *z) {
    int ok = 0;
    float fy = query_world_floor_y(g, *x, *z, *y + 96.0f, &ok);
    if (ok) {
        *y = fy;
        return;
    }
    /* Probe 64-unit tile grid center and immediate neighbors */
    float gx = floorf(*x / 64.0f) * 64.0f + 32.0f;
    float gz = floorf(*z / 64.0f) * 64.0f + 32.0f;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            float tx = gx + (float)dx * 64.0f;
            float tz = gz + (float)dz * 64.0f;
            fy = query_world_floor_y(g, tx, tz, *y + 128.0f, &ok);
            if (ok) {
                *x = tx;
                *y = fy;
                *z = tz;
                return;
            }
        }
    }
}

static void populate_stage_entities(bt_game *g, const bt_level_entry *lev) {
    g->coin_count = 0;
    g->coins_collected = 0;
    g->enemy_count = 0;
    g->enemies_defeated = 0;
    g->prop_3dd_count = 0;
    g->stage_prop_count = 0;
    g->used_apc_spawns = 0;
    g->hp = 3;
    g->invuln_timer = 0;
    g->crush_timer = 0;
    g->attack_timer = 0;
    g->grid_dir_x = 0.0f;
    g->grid_dir_z = 0.0f;
    g->auto_steer_dir = 0;
    g->auto_steer_timer = 0;
    g->auto_stuck_frames = 0;
    g->auto_last_x = 0.0f;
    g->auto_last_z = 0.0f;
    g->paused = 0;
    g->vx = g->vy = g->vz = 0.0f;
    g->facing_yaw = 0.0f;
    g->cam_yaw = 0.0f;
    g->cam_init = 0;
    g->on_ground = 1;
    g->crouching = 0;
    g->floating = 0;
    g->air_c_presses = 0;
    g->jump_from_c = 0;
    g->coyote_timer = 0;
    g->jump_buf = 0;
    g->air_bounce_used = 0;
    memset(g->spits, 0, sizeof(g->spits));
    memset(g->vfx, 0, sizeof(g->vfx));
    bt_ai_world_init(&g->ai_world, &g->aiai_bank);

    float minx = g->bmap.valid ? (float)g->bmap.min_x : 0.0f;
    float maxx = g->bmap.valid ? (float)g->bmap.max_x : 1280.0f;
    float minz = g->bmap.valid ? (float)g->bmap.min_z : 0.0f;
    float maxz = g->bmap.valid ? (float)g->bmap.max_z : 512.0f;
    float midz = (minz + maxz) * 0.5f;

    g->px = minx + (maxx - minx) * 0.12f;
    g->pz = midz;
    g->py = g->bmap.valid ? (float)g->bmap.min_y + 64.0f : 64.0f;
    int used_table_spawn = 0;
    if (g->current_level_id >= 0 && g->current_level_id < BT_LEVEL_COUNT &&
        g->stage_spawn_valid[g->current_level_id]) {
        float tx = (float)g->stage_spawns[g->current_level_id][0];
        float ty = (float)g->stage_spawns[g->current_level_id][1];
        float tz = (float)g->stage_spawns[g->current_level_id][2];
        if (!g->bmap.valid ||
            (tx >= minx && tx <= maxx && tz >= minz && tz <= maxz)) {
            g->px = tx;
            g->py = ty;
            g->pz = tz;
            used_table_spawn = 1;
            if (g->bmap.valid) {
                float fy_d = g->py;
                if (bt_bmap_floor_y(&g->bmap, g->px, g->pz, g->py + 32.0f, &fy_d) &&
                    fabsf(fy_d - g->py) <= 48.0f) {
                    g->py = fy_d;
                }
            }
        }
    }
    if (!used_table_spawn && g->bmap.valid && g->bmap.spawn_count > 0) {
        /* Prefer the lowest-X open-surface spawn (or lowest-Z start warp gate on +Z Bonus tracks) */
        int is_bonus = (lev && lev->kind == BT_KIND_BONUS);
        int found_ground = 0;
        float best_score = 1e9f;
        for (uint32_t i = 0; i < g->bmap.spawn_count; ++i) {
            const bt_apc_spawn *S = &g->bmap.spawns[i];
            if (S->x < minx || S->x > maxx || S->z < minz || S->z > maxz) continue;
            if (is_bonus) {
                float tx = floorf(S->x / 64.0f) * 64.0f + 32.0f;
                float tz = floorf(S->z / 64.0f) * 64.0f + 32.0f;
                float top_fy = 0.0f;
                if (!bt_bmap_floor_y(&g->bmap, tx, tz, (float)g->bmap.max_y + 64.0f, &top_fy)) {
                    tx = S->x;
                    tz = S->z;
                    if (!bt_bmap_floor_y(&g->bmap, tx, tz, (float)g->bmap.max_y + 64.0f, &top_fy)) continue;
                }
                float score = tz + ((S->flags == 0x64u) ? -10000.0f : 0.0f) + S->x * 0.01f;
                if (!found_ground || score < best_score) {
                    found_ground = 1;
                    best_score = score;
                    g->px = tx;
                    g->py = top_fy;
                    g->pz = tz;
                }
                continue;
            }
            float fy_check = 0.0f;
            if (!bt_bmap_floor_y(&g->bmap, S->x, S->z, S->y + 128.0f, &fy_check)) continue;
            float top_fy = fy_check;
            bt_bmap_floor_y(&g->bmap, S->x, S->z, (float)g->bmap.max_y + 64.0f, &top_fy);
            int buried = (top_fy - fy_check > 350.0f);
            int is_3dd = (bt_game_find_3dd_model(g, S->actor_id, NULL) != NULL);
            float score = S->x + (buried ? 5000.0f : 0.0f) + (is_3dd ? 800.0f : 0.0f);
            if (!found_ground || score < best_score) {
                found_ground = 1;
                best_score = score;
                g->px = S->x;
                g->py = fy_check;
                g->pz = S->z;
            }
        }
        if (!found_ground) {
            g->px = g->bmap.spawns[0].x;
            g->py = g->bmap.spawns[0].y;
            g->pz = g->bmap.spawns[0].z;
        }
    }
    bt_ai_world_spawn(&g->ai_world, 1u, 0u, g->px, g->py, g->pz, BT_ENT_HERO, 0);

    int is_boss = (lev && lev->kind == BT_KIND_BOSS);
    int has_explicit_goal = 0;

    if (g->bmap.valid && g->bmap.spawn_count > 0) {
        float far_x = g->px + 320.0f;
        float far_y = g->py;
        float far_z = g->pz;

        for (uint32_t i = 0; i < g->bmap.spawn_count; ++i) {
            const bt_apc_spawn *S = &g->bmap.spawns[i];
            if (S->x < minx - 64.0f || S->x > maxx + 64.0f ||
                S->z < minz - 64.0f || S->z > maxz + 64.0f) {
                continue;
            }

            /* Check if this APC placement is a 3D .3DD platform/model */
            int midx = -1;
            if (bt_game_find_3dd_model(g, S->actor_id, &midx) != NULL &&
                g->prop_3dd_count < BT_MAX_3DD_INSTS) {
                int p3i = g->prop_3dd_count;
                bt_prop_3dd *P = &g->props_3dd[g->prop_3dd_count++];
                P->x = S->x; P->y = S->y; P->z = S->z;
                P->actor_id = S->actor_id;
                P->model_idx = midx;
                P->vm_idx = bt_ai_world_spawn(&g->ai_world, S->actor_id, S->flags,
                                              S->x, S->y, S->z, BT_ENT_3DD, p3i);
                g->used_apc_spawns = 1;
                continue;
            }

            bt_ai_role role = classify_apc_actor(g, S->actor_id);
            if (S->actor_id == 84u || S->actor_id == 182u || S->actor_id == 434u ||
                (S->actor_id >= 242u && S->actor_id <= 247u)) {
                role = BT_AI_UI;
            }
            if (role == BT_AI_CRYSTAL || role == BT_AI_COIN ||
                role == BT_AI_HEART || role == BT_AI_BUGJUICE) {
                if (g->coin_count < BT_MAX_COINS) {
                    int ci = g->coin_count;
                    bt_coin *C = &g->coins[g->coin_count++];
                    C->x = S->x; C->y = S->y + 18.0f; C->z = S->z;
                    /* Use each hero's real disc crystal/bone/mirrorball (aid=30) or 1UP (aid=32) when available */
                    C->actor_id = (S->actor_id == 30u && !bt_game_find_actor_sprite(g, 30u)) ? 29u : S->actor_id;
                    C->role = role;
                    C->collected = 0;
                    C->vm_idx = bt_ai_world_spawn(&g->ai_world, S->actor_id, S->flags,
                                                  C->x, C->y, C->z, BT_ENT_COIN, ci);
                    g->used_apc_spawns = 1;
                }
            } else if (role == BT_AI_SPRING || role == BT_AI_CHECKPOINT ||
                       role == BT_AI_SWITCH || role == BT_AI_GOAL || role == BT_AI_HAZARD ||
                       (role == BT_AI_UI && (S->actor_id == 84u || S->actor_id == 434u ||
                        (S->actor_id >= 242u && S->actor_id <= 247u)))) {
                if (g->stage_prop_count < BT_MAX_PROPS) {
                    int pi = g->stage_prop_count;
                    bt_stage_prop *SP = &g->stage_props[g->stage_prop_count++];
                    SP->x = S->x; SP->y = S->y; SP->z = S->z;
                    SP->actor_id = S->actor_id;
                    SP->flags = S->flags;
                    SP->role = role;
                    SP->triggered = 0;
                    SP->vm_idx = bt_ai_world_spawn(&g->ai_world, S->actor_id, S->flags,
                                                   S->x, S->y, S->z, BT_ENT_PROP, pi);
                    g->used_apc_spawns = 1;
                }
                if (role == BT_AI_GOAL && S->x > g->px + 120.0f && S->x <= g->px + 1500.0f) {
                    g->goal_x = S->x; g->goal_y = S->y; g->goal_z = S->z;
                    has_explicit_goal = 1;
                }
            } else if (role == BT_AI_ENEMY) {
                /* Skip non-visual trigger/spawner actors that have no sprite and no .3DD model (incl. bosses) */
                if (!bt_game_find_actor_sprite(g, S->actor_id) &&
                    !bt_game_find_3dd_model(g, S->actor_id, NULL)) {
                    continue;
                }
                if (g->enemy_count < BT_MAX_ENEMIES) {
                    int ei = g->enemy_count;
                    bt_enemy *E = &g->enemies[g->enemy_count++];
                    E->x = E->home_x = S->x;
                    E->y = S->y;
                    E->z = E->home_z = S->z;
                    E->actor_id = S->actor_id;
                    E->vx = is_boss ? 1.8f : (1.0f + 0.2f * (float)(g->enemy_count & 1));
                    E->vz = 0.0f;
                    E->hp = is_boss ? 5 : 1;
                    E->alive = 1;
                    E->is_boss = is_boss;
                    E->hurt_timer = 0;
                    int ef_ok = 0;
                    float ef_y = query_world_floor_y(g, E->x, E->z, E->y + 24.0f, &ef_ok);
                    if (ef_ok && fabsf(ef_y - E->y) <= 28.0f) {
                        E->y = ef_y;
                        E->grounded = 1;
                    } else {
                        E->grounded = 0;
                    }
                    E->vm_idx = bt_ai_world_spawn(&g->ai_world, S->actor_id, S->flags,
                                                  E->x, E->y, E->z, BT_ENT_ENEMY, ei);
                    g->used_apc_spawns = 1;
                }
            }

            if (S->x > far_x && S->x <= g->px + 1000.0f && fabsf(S->y - g->py) < 450.0f) {
                far_x = S->x; far_y = S->y; far_z = S->z;
            }
        }
        if (!has_explicit_goal) {
            g->goal_x = far_x; g->goal_y = far_y; g->goal_z = far_z;
        }
    }

    if (!used_table_spawn) {
        int has_floor = 0;
        float fy = query_world_floor_y(g, g->px, g->pz, g->py + 96.0f, &has_floor);
        if (has_floor) {
            g->py = fy;
        } else if (g->bmap.valid) {
            snap_to_bmap_grid(g, &g->px, &g->py, &g->pz);
            (void)query_world_floor_y(g, g->px, g->pz, g->py + 96.0f, &has_floor);
            if (!has_floor) {
                if (g->bmap.vert_count > 0) {
                    g->px = (float)g->bmap.verts[0].x;
                    g->py = (float)g->bmap.verts[0].y;
                    g->pz = (float)g->bmap.verts[0].z;
                } else {
                    g->py = 64.0f;
                }
            }
        } else {
            g->py = 64.0f;
        }
    }
    g->spawn_x = g->px;
    g->spawn_y = g->py;
    g->spawn_z = g->pz;
    g->last_ground_y = g->py;
    g->facing_dir = 2; /* Default side-view facing right (+X), matching Saturn */
    g->flip_x = 0;
    memset(g->sfx_last_frame, 0, sizeof(g->sfx_last_frame));
    g->last_ai_sfx_frame = 0u;

    if (!g->used_apc_spawns) {
        float span_x = maxx - minx;
        if (span_x < 320.0f) span_x = 320.0f;
        float run_dist = span_x * 0.45f;
        if (run_dist > 1400.0f) run_dist = 1400.0f;
        if (run_dist < 260.0f)  run_dist = 260.0f;
        g->goal_x = g->px + run_dist;
        if (g->goal_x > maxx - 64.0f && maxx > minx + 128.0f) g->goal_x = maxx - 64.0f;
        g->goal_z = g->pz;
        g->goal_y = query_world_floor_y(g, g->goal_x, g->goal_z, (float)g->bmap.max_y + 64.0f, NULL);

        for (int i = 0; i < 10 && g->coin_count < BT_MAX_COINS; ++i) {
            float t = (float)(i + 1) / 11.0f;
            float cx = g->px + (g->goal_x - g->px) * t;
            float cz = g->pz + sinf(t * 6.28318f) * 48.0f;
            float cy = query_world_floor_y(g, cx, cz, (float)g->bmap.max_y + 64.0f, NULL) + 22.0f;
            bt_coin *C = &g->coins[g->coin_count++];
            C->x = cx; C->y = cy; C->z = cz;
            C->actor_id = 29u; C->role = BT_AI_COIN; C->collected = 0;
        }
    }

    if (is_boss && g->enemy_count == 0) {
        bt_enemy *E = &g->enemies[g->enemy_count++];
        E->x = E->home_x = g->goal_x;
        E->y = g->goal_y;
        E->z = E->home_z = g->goal_z;
        E->actor_id = (g->actr_count > 0) ? g->actr_bank[0].actor_id : 0u;
        E->vx = 1.8f; E->vz = 0.0f; E->hp = 5; E->alive = 1; E->is_boss = 1;
        E->grounded = 1;
        E->hurt_timer = 0;
    }

    /* If hero spawned far from all collectibles/enemies without a table spawn, snap to earliest coin/enemy on valid floor */
    if (!used_table_spawn && (g->coin_count > 0 || g->enemy_count > 0)) {
        float min_d2 = 1e18f;
        for (int i = 0; i < g->coin_count; ++i) {
            float dx = g->coins[i].x - g->px, dz = g->coins[i].z - g->pz;
            float d2 = dx * dx + dz * dz;
            if (d2 < min_d2) min_d2 = d2;
        }
        for (int i = 0; i < g->enemy_count; ++i) {
            float dx = g->enemies[i].x - g->px, dz = g->enemies[i].z - g->pz;
            float d2 = dx * dx + dz * dz;
            if (d2 < min_d2) min_d2 = d2;
        }
        if (min_d2 > 750.0f * 750.0f && g->bmap.valid) {
            float best_x = 1e9f;
            for (int i = 0; i < g->coin_count; ++i) {
                float fy_c = 0.0f;
                if (g->coins[i].x < best_x &&
                    bt_bmap_floor_y(&g->bmap, g->coins[i].x, g->coins[i].z, g->coins[i].y + 96.0f, &fy_c)) {
                    best_x = g->coins[i].x;
                    g->px = g->coins[i].x;
                    g->py = fy_c;
                    g->pz = g->coins[i].z;
                    g->spawn_x = g->px; g->spawn_y = g->py; g->spawn_z = g->pz;
                }
            }
        }
    }

    /* Saturn 2.5D lateral/room camera orientation (cam_yaw = 0.0f) */
    g->cam_yaw = 0.0f;
}

int bt_game_load_level(bt_game *g, int level_id) {
    const bt_level_entry *lev = bt_level_get(level_id);
    if (!g || !g->cd || !lev) return -1;

    free_level_assets(g);
    g->current_level_id = level_id;
    g->mode_timer = 0;
    g->slide_index = 0;
    g->slide_count = 0;
    g->slide_timer = 0;

    char iso_path[64];
    snprintf(iso_path, sizeof(iso_path), "/%s", lev->bff_name);
    g->bff_raw = cd_iso_read_all(g->cd, iso_path, &g->bff_raw_size);
    if (!g->bff_raw || bt_bff_parse(g->bff_raw, g->bff_raw_size, &g->bff) != 0) {
        snprintf(g->status_line, sizeof(g->status_line), "Failed to load %s", lev->bff_name);
        return -1;
    }

    size_t prgb_cnt = 0;
    while (bt_bff_find(&g->bff, "PRGB", prgb_cnt) != NULL) prgb_cnt++;
    g->slide_count = prgb_cnt;
    const bt_bff_chunk *prgb_ch = bt_bff_find(&g->bff, "PRGB", 0);
    if (prgb_ch && prgb_ch->count > 0) {
        if (bt_prgb_decode(prgb_ch->items[0], prgb_ch->sizes[0], &g->prgb) == 0) {
            g->prgbs_decoded++;
        }
    }

    const bt_bff_chunk *back_ch = bt_bff_find(&g->bff, "BACK", 0);
    if (back_ch && back_ch->count > 0) {
        if (bt_back_decode(back_ch->items[0], back_ch->sizes[0], &g->back) == 0) {
            g->backs_decoded++;
        }
    }

    const bt_bff_chunk *bmap_ch = bt_bff_find(&g->bff, "BMAP", 0);
    if (bmap_ch && bmap_ch->count > 0) {
        if (bt_bmap_decode(bmap_ch->items[0], bmap_ch->sizes[0], &g->bmap) == 0) {
            g->bmaps_decoded++;
        }
    }

    const bt_bff_chunk *aiai_ch = bt_bff_find(&g->bff, "AIAI", 0);
    if (aiai_ch) {
        bt_aiai_load(aiai_ch, &g->aiai_bank);
    }

    const char *hero_tags[3] = { "BUGG", "MAGG", "SUPR" };
    unsigned pref_idx = g->save.hero % 3u;
    const bt_bff_chunk *hero_ch = bt_bff_find(&g->bff, hero_tags[pref_idx], 0);
    if (!hero_ch) {
        for (unsigned ti = 0; ti < 3u && !hero_ch; ++ti) {
            hero_ch = bt_bff_find(&g->bff, hero_tags[ti], 0);
        }
    }
    if (hero_ch && hero_ch->count > 0) {
        if (bt_sprite_load(hero_ch->items[0], hero_ch->sizes[0], &g->hero_spr) == 0) {
            g->sprites_decoded++;
        }
        for (uint32_t hi = 1; hi < hero_ch->count && g->hero_pack_count < BT_MAX_HERO_PACKS; ++hi) {
            if (bt_sprite_load(hero_ch->items[hi], hero_ch->sizes[hi],
                               &g->hero_packs[g->hero_pack_count]) == 0) {
                g->hero_pack_count++;
                g->sprites_decoded++;
            }
        }
    }
    g->active_hero_pack_count = g->hero_pack_count;
    for (unsigned ti = 0; ti < 3u; ++ti) {
        const bt_bff_chunk *och = bt_bff_find(&g->bff, hero_tags[ti], 0);
        if (!och || och == hero_ch) continue;
        for (uint32_t hi = 0; hi < och->count && g->hero_pack_count < BT_MAX_HERO_PACKS; ++hi) {
            if (bt_sprite_load(och->items[hi], och->sizes[hi],
                               &g->hero_packs[g->hero_pack_count]) == 0) {
                g->hero_pack_count++;
                g->sprites_decoded++;
            }
        }
    }

    /* Load both 2D .SPR packs and 3D .3DD models (type == 3) from ACTR */
    const bt_bff_chunk *actr_ch = bt_bff_find(&g->bff, "ACTR", 0);
    if (actr_ch) {
        for (uint32_t i = 0; i < actr_ch->count; ++i) {
            if (g->actr_count < BT_MAX_ACTR_PACKS &&
                bt_sprite_load(actr_ch->items[i], actr_ch->sizes[i],
                               &g->actr_bank[g->actr_count]) == 0) {
                g->actr_count++;
                g->sprites_decoded++;
            } else if (g->model_3dd_count < BT_MAX_3DD_MODELS &&
                       bt_model_3dd_load(actr_ch->items[i], actr_ch->sizes[i],
                                         &g->model_bank[g->model_3dd_count]) == 0) {
                g->model_3dd_count++;
                g->models_3dd_decoded++;
            }
        }
    }

    const bt_bff_chunk *sndd_ch = bt_bff_find(&g->bff, "SNDD", 0);
    if (sndd_ch) {
        bt_sndd_load(sndd_ch, &g->sndd);
        /* One-shot streamed .snd (e.g. LEGALS.BFF rtalogo.snd: 'D',0,0,0 ... rate @ +0x10, "ONE\0" @ +0x14) */
        if (g->sndd.clip_count == 0 && sndd_ch->count > 0 &&
            sndd_ch->items[0] && sndd_ch->sizes[0] > 0x30u) {
            const uint8_t *it = sndd_ch->items[0];
            size_t sz = sndd_ch->sizes[0];
            const uint8_t *hdr = it + 0x18u;
            if (hdr[0] == 'D' && hdr[1] == 0u && hdr[2] == 0u && hdr[3] == 0u &&
                memcmp(hdr + 0x14u, "ONE\0", 4) == 0) {
                unsigned rate = ((unsigned)hdr[0x10u] << 24) | ((unsigned)hdr[0x11u] << 16) |
                                ((unsigned)hdr[0x12u] << 8)  | (unsigned)hdr[0x13u];
                if (rate < 8000u || rate > 44100u) rate = 20484u;
                size_t pcm_len = sz - 0x30u;
                int8_t *pcm = (int8_t *)malloc(pcm_len);
                if (pcm) {
                    memcpy(pcm, it + 0x30u, pcm_len);
                    g->sndd.clips[0].pcm8 = pcm;
                    g->sndd.clips[0].length = pcm_len;
                    g->sndd.clips[0].sample_rate = rate;
                    g->sndd.clip_count = 1;
                }
            }
        }
    }

    if (g->music_on && lev->cdda_track >= 2) {
        emit_audio(g, BT_AUDIO_CDDA, lev->cdda_track, NULL, NULL, 0, 44100u, 2u);
    } else if (lev->cdda_track == 0) {
        emit_audio(g, BT_AUDIO_STOP, 0, NULL, NULL, 0, 0, 0);
    }

    g->stages_loaded++;
    snprintf(g->status_line, sizeof(g->status_line), "Loaded [%d] %s q=%u 3dd=%d ai=%d",
             lev->id, lev->display_name, g->bmap.quad_count,
             g->model_3dd_count, g->aiai_bank.script_count);

    if (level_id == 70) {
        g->mode = BT_MODE_LEGALS;
        if (!g->autoplay) play_sfx(g, 0);
    } else if (level_id == 18) {
        g->mode = BT_MODE_TITLE;
        g->title_stage = 0;
    } else if (level_id == 0 || level_id == 6) {
        g->mode = BT_MODE_CHEAT;
    } else if (lev->kind == BT_KIND_SLIDE) {
        g->mode = BT_MODE_SLIDE;
    } else if (level_id == 68 || level_id == 69) {
        g->mode = BT_MODE_LEVSCORE;
    } else if (level_id == 55) {
        g->continue_cursor = 0;
        g->mode = BT_MODE_CONTINUE;
    } else if (level_id == 56) {
        g->mode = BT_MODE_GAMEOVER;
    } else {
        populate_stage_entities(g, lev);
        g->mode = g->prgb.valid ? BT_MODE_LOADING : BT_MODE_PLAYING;
    }
    return 0;
}

int bt_game_start_avi(bt_game *g, int avi_id, bt_game_mode next_mode, int next_level_id) {
    const bt_avi_entry *ae = bt_avi_get(avi_id);
    if (!g || !g->cd || !ae) return -1;

    free_avi_assets(g);
    g->current_avi_id = avi_id;
    g->avi_next_mode = next_mode;
    g->avi_next_level_id = next_level_id;
    g->avi_tick = 0;

    char iso_path[64];
    snprintf(iso_path, sizeof(iso_path), "/%s", ae->filename);
    g->avi_raw = cd_iso_read_all(g->cd, iso_path, &g->avi_raw_size);
    if (!g->avi_raw ||
        bt_duck_avi_open_tables(&g->avi, g->avi_raw, g->avi_raw_size, &g->duck_tables) != 0) {
        if (next_level_id >= 0) bt_game_load_level(g, next_level_id);
        else g->mode = next_mode;
        return -1;
    }

    g->mode = BT_MODE_FMV;
    g->mode_timer = 0;
    g->avis_played++;
    bt_duck_avi_step(&g->avi);

    if (g->avi.pcm && g->avi.pcm_samples > 0) {
        emit_audio(g, BT_AUDIO_AVI_PCM16, 0, NULL, g->avi.pcm, g->avi.pcm_samples,
                   g->avi.pcm_rate ? g->avi.pcm_rate : 44100u,
                   g->avi.pcm_channels ? g->avi.pcm_channels : 2u);
    } else {
        emit_audio(g, BT_AUDIO_STOP, 0, NULL, NULL, 0, 0, 0);
    }
    snprintf(g->status_line, sizeof(g->status_line), "FMV: %s (%ux%u, %u frames, duckplay=%d)",
             ae->filename, g->avi.width, g->avi.height, g->avi.frame_count,
             g->duck_tables.from_duckplay);
    return 0;
}

static uint32_t gs_rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int16_t gs_rd_be16s(const uint8_t *p) {
    return (int16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void load_stage_spawns_from_0bin(bt_game *g) {
    size_t sz = 0;
    uint8_t *bin = cd_iso_read_all(g->cd, "/0.BIN", &sz);
    if (!bin) return;

    uint32_t load_base = 0x06004000u;
    for (size_t i = 0; i + 12u <= sz; ++i) {
        if (memcmp(bin + i, "DESERT1.BFF", 11) == 0) {
            load_base = (uint32_t)(0x06015DD0u - i);
            break;
        }
    }

    if (0x06046340u >= load_base) {
        uint32_t tbl_off = 0x06046340u - load_base;
        if ((size_t)tbl_off + (size_t)BT_LEVEL_COUNT * 4u <= sz) {
            for (int id = 0; id < BT_LEVEL_COUNT; ++id) {
                uint32_t ptr = gs_rd_be32(bin + tbl_off + (size_t)id * 4u);
                if (ptr < load_base) continue;
                uint32_t off = ptr - load_base;
                if ((size_t)off + 0x60u > sz) continue;
                uint32_t sp_ptr = gs_rd_be32(bin + off + 0x0Cu);
                if (sp_ptr < load_base) continue;
                uint32_t sp_off = sp_ptr - load_base;
                if ((size_t)sp_off + 6u > sz) continue;
                int16_t sx = gs_rd_be16s(bin + sp_off + 0u);
                int16_t sy = gs_rd_be16s(bin + sp_off + 2u);
                int16_t sz_coord = gs_rd_be16s(bin + sp_off + 4u);
                if (sx > 0 || sy > 0 || sz_coord > 0) {
                    g->stage_spawns[id][0] = sx;
                    g->stage_spawns[id][1] = sy;
                    g->stage_spawns[id][2] = sz_coord;
                    g->stage_spawn_valid[id] = 1u;
                }
            }
        }
    }
    free(bin);
}

int bt_game_init(bt_game *g, cdimage *cd, const char *save_path, bt_audio_cb audio_cb, void *audio_user) {
    if (!g || !cd) return -1;
    memset(g, 0, sizeof(*g));
    g->cd = cd;
    g->audio_cb = audio_cb;
    g->audio_user = audio_user;
    g->music_on = 1;
    g->sfx_on = 1;
    g->stereo_on = 1;
    g->volume = 15u;
    g->show_hud = 1;
    g->player_count = 1;
    g->active_player = 0;
    g->hero_select_player = 0;
    g->p_hero[0] = 0u;
    g->p_hero[1] = 1u;
    g->p_lives[0] = 3u;
    g->p_lives[1] = 3u;
    g->p_score[0] = 0u;
    g->p_score[1] = 0u;
    g->p_coins[0] = 0u;
    g->p_coins[1] = 0u;
    g->turn_banner_timer = 0;
    g->cheat_level_id = 1;
    g->cheat_music_id = 2;
    g->continue_level_id = 1;
    load_stage_spawns_from_0bin(g);

    bt_duck_tables_defaults(&g->duck_tables);
    size_t dp_sz = 0;
    uint8_t *dp_raw = cd_iso_read_all(cd, "/DUCKPLAY.BFF", &dp_sz);
    if (dp_raw) {
        bt_bff_archive dp_arch;
        if (bt_bff_parse(dp_raw, dp_sz, &dp_arch) == 0) {
            const bt_bff_chunk *lbin = bt_bff_find(&dp_arch, "LBIN", 0);
            if (lbin && lbin->count > 0) {
                bt_duck_tables_from_lbin(lbin->items[0], lbin->sizes[0], &g->duck_tables);
            }
        }
        free(dp_raw);
    }

    if (save_path && save_path[0]) {
        snprintf(g->save_path, sizeof(g->save_path), "%s", save_path);
        if (bt_save_load(&g->save, g->save_path) != 0) {
            bt_save_write(&g->save, g->save_path);
            g->save_notice_timer = 150;
        }
    } else {
        bt_save_defaults(&g->save);
    }
    g->current_campaign_idx = (int)(g->save.current_campaign_idx % BT_CAMPAIGN_FULL_STAGES);

    return bt_game_load_level(g, 70);
}

void bt_game_shutdown(bt_game *g) {
    if (!g) return;
    emit_audio(g, BT_AUDIO_STOP, 0, NULL, NULL, 0, 0, 0);
    free_level_assets(g);
    free_avi_assets(g);
}

static void sync_active_player_save(bt_game *g);

static void complete_current_stage(bt_game *g) {
    const bt_level_entry *cur_lev = bt_level_get(g->current_level_id);
    g->stages_cleared++;
    g->save.score += 1000u + (uint32_t)g->coins_collected * 100u + (uint32_t)g->enemies_defeated * 250u;
    sync_active_player_save(g);

    int camp_cnt = 0;
    const int *camp = bt_campaign_full_order(&camp_cnt);
    for (int i = 0; i < camp_cnt; ++i) {
        if (camp[i] == g->current_level_id) {
            g->save.completed_mask |= (1u << (unsigned)i);
            if (i + 1 < camp_cnt) {
                g->current_campaign_idx = i + 1;
                g->save.current_campaign_idx = (uint32_t)(i + 1);
                unsigned w = (unsigned)((i + 1) / 5) + 1u;
                if (w > g->save.unlocked_worlds && w <= 6u) g->save.unlocked_worlds = w;
            }
            break;
        }
    }
    if (g->save_path[0]) bt_save_write(&g->save, g->save_path);
    play_sfx(g, 2);

    if (g->current_level_id == 60) {
        bt_game_start_avi(g, 7, BT_MODE_SLIDE, 71);
        return;
    }
    if (cur_lev && cur_lev->kind == BT_KIND_WORLD_SEL && g->current_campaign_idx < camp_cnt) {
        bt_game_load_level(g, camp[g->current_campaign_idx]);
        return;
    }
    bt_game_load_level(g, 68);
}

static const bt_sprite_pack *current_hero_pack(const bt_game *g) {
    if (g->crush_timer > 0) {
        int lim = g->active_hero_pack_count;
        if (lim > g->hero_pack_count) lim = g->hero_pack_count;
        for (int i = 0; i < lim; ++i) {
            if (g->hero_packs[i].valid && strstr(g->hero_packs[i].name, "death") != NULL) {
                return &g->hero_packs[i];
            }
        }
        for (int i = 0; i < lim; ++i) {
            if (g->hero_packs[i].valid && g->hero_packs[i].seq_count >= 5u && g->hero_packs[i].seq_count <= 8u) {
                return &g->hero_packs[i];
            }
        }
    }
    if (g->hero_spr.valid) return &g->hero_spr;
    for (int i = 0; i < g->hero_pack_count; ++i) {
        if (g->hero_packs[i].valid) return &g->hero_packs[i];
    }
    return &g->hero_spr;
}

static uint32_t current_hero_frame(const bt_game *g) {
    const bt_sprite_pack *sp = current_hero_pack(g);
    if (!sp || !sp->valid) return 0u;
    if (g->crush_timer > 0) {
        uint32_t seq = (sp->seq_count > 1u) ? 1u : 0u;
        uint32_t tick = (uint32_t)(45 - g->crush_timer);
        return bt_sprite_seq_frame(sp, seq, tick);
    }
    /* Visually verified on bug.spr, maggot.spr, superfly.spr (all nseq=44):
     * Every 3-direction triplet is ordered: 0 = BACK (+Z), 1 = FRONT (-Z), 2 = SIDE (+X/-X with flip_x).
     * 0..2 Idle, 3..5 Walk, 6..8 Jump, 9..11 Crouch/Land, 12..14 Spit/Attack, 15..17 Run, 18..20 Fall/Float. */
    uint32_t dir = (g->facing_dir >= 0 && g->facing_dir <= 2) ? (uint32_t)g->facing_dir : 2u;
    uint32_t seq = (sp->seq_count > dir) ? dir : 0u;
    if (g->crouching) {
        seq = (sp->seq_count > 9u + dir) ? (9u + dir) : seq;
    } else if (g->floating || (!g->on_ground && g->vy < -3.2f)) {
        seq = (sp->seq_count > 18u + dir) ? (18u + dir) : ((sp->seq_count > 6u + dir) ? (6u + dir) : seq);
    } else if (!g->on_ground) {
        seq = (sp->seq_count > 6u + dir) ? (6u + dir) : seq;
    } else if (g->attack_timer > 0) {
        seq = (sp->seq_count > 12u + dir) ? (12u + dir) : seq;
    } else if (fabsf(g->vx) > 0.25f || fabsf(g->vz) > 0.25f) {
        if ((g->pad.held & BT_PAD_Z) && sp->seq_count > 15u + dir) {
            seq = 15u + dir;
        } else if (sp->seq_count > 3u + dir) {
            seq = 3u + dir;
        }
    }
    return bt_sprite_seq_frame(sp, seq, g->anim_tick);
}

static void sync_active_player_save(bt_game *g) {
    int ap = (g->active_player & 1);
    g->p_hero[ap] = (uint8_t)(g->save.hero % 3u);
    g->p_lives[ap] = g->save.lives;
    g->p_score[ap] = g->save.score;
    g->p_coins[ap] = g->save.coins;
}

static int finish_life_loss(bt_game *g) {
    if (g->save.lives > 0u) g->save.lives--;
    sync_active_player_save(g);
    if (g->player_count == 2) {
        int ap = (g->active_player & 1);
        int other = 1 - ap;
        if (g->p_lives[other] > 0u) {
            g->active_player = other;
            g->save.hero = g->p_hero[other];
            g->save.lives = g->p_lives[other];
            g->save.score = g->p_score[other];
            g->save.coins = g->p_coins[other];
            g->turn_banner_timer = 90;
            bt_game_load_level(g, g->current_level_id);
            g->mode = BT_MODE_PLAYING;
            return 1;
        }
    }
    if (g->save.lives == 0u) {
        g->continue_level_id = g->current_level_id;
        bt_game_load_level(g, 55);
        return 1;
    }
    g->hp = 3;
    g->invuln_timer = 45;
    g->px = g->spawn_x; g->py = g->spawn_y; g->pz = g->spawn_z;
    g->vx = g->vy = g->vz = 0.0f;
    g->grid_dir_x = 0.0f; g->grid_dir_z = 0.0f;
    g->on_ground = 1;
    return 0;
}

static int damage_hero(bt_game *g) {
    if (g->invuln_timer > 0 || g->crush_timer > 0) return 0;
    g->hp--;
    g->invuln_timer = 45;
    g->vy = 3.5f;
    g->on_ground = 0;
    g->jump_from_c = 0;
    g->floating = 0;
    play_sfx(g, 4);
    if (g->hp <= 0) {
        if (g->save.lives <= 1u &&
            !(g->player_count == 2 && g->p_lives[1 - (g->active_player & 1)] > 0u)) {
            g->save.lives = 0u;
            sync_active_player_save(g);
            g->continue_level_id = g->current_level_id;
            bt_game_load_level(g, 55);
            return 1;
        }
        /* Play BUG CRUSH death animation/timer before life decrement & respawn / 2P turn switch */
        g->crush_timer = 45;
        g->vx = 0.0f;
        g->vy = 0.0f;
        g->vz = 0.0f;
        g->grid_dir_x = 0.0f;
        g->grid_dir_z = 0.0f;
        return 1;
    }
    return 0;
}

static void complete_current_stage(bt_game *g);

static int handle_pause_code(bt_game *g, uint32_t pressed) {
    static const struct { uint32_t bit; char ch; } k_map[] = {
        { BT_PAD_A, 'A' }, { BT_PAD_B, 'B' }, { BT_PAD_C, 'C' },
        { BT_PAD_X, 'X' }, { BT_PAD_Y, 'Y' }, { BT_PAD_Z, 'Z' },
        { BT_PAD_L, 'L' }, { BT_PAD_R, 'R' },
        { BT_PAD_UP, 'N' }, { BT_PAD_DOWN, 'S' },
        { BT_PAD_LEFT, 'W' }, { BT_PAD_RIGHT, 'E' }
    };
    static const char *const k_codes[19] = {
        "ALLCRAZY", "ABABXYZ", "LAZYSEAL", "ANALBREEZE", "LENSREEL",
        "ERASE", "CANCER", "BEERBELLY", "LAZYWEASEL", "REALEASY",
        "CARLSCAR", "XYXYABCZ", "XYZXYZBB", "ABCLABCR", "XXYYXXYY",
        "LAWLESS", "CCCZCCCZ", "BBBCBBBC", "AAACAAAC"
    };
    char c = 0;
    for (size_t i = 0; i < sizeof(k_map) / sizeof(k_map[0]); ++i) {
        if (pressed & k_map[i].bit) {
            c = k_map[i].ch;
            break;
        }
    }
    if (!c) return 0;

    if (g->pause_code_len >= (int)sizeof(g->pause_code_buf) - 1) {
        memmove(g->pause_code_buf, g->pause_code_buf + 1, sizeof(g->pause_code_buf) - 2);
        g->pause_code_len = (int)sizeof(g->pause_code_buf) - 2;
    }
    g->pause_code_buf[g->pause_code_len++] = c;
    g->pause_code_buf[g->pause_code_len] = '\0';

    for (int ci = 0; ci < 19; ++ci) {
        size_t clen = strlen(k_codes[ci]);
        if ((size_t)g->pause_code_len >= clen &&
            strcmp(g->pause_code_buf + (size_t)g->pause_code_len - clen, k_codes[ci]) == 0) {
            g->pause_code_len = 0;
            g->pause_code_buf[0] = '\0';
            play_sfx(g, 2);
            if (strcmp(k_codes[ci], "LAZYWEASEL") == 0) {
                g->paused = 0;
                complete_current_stage(g);
            } else if (strcmp(k_codes[ci], "LAZYSEAL") == 0 ||
                       strcmp(k_codes[ci], "ABABXYZ") == 0 ||
                       strcmp(k_codes[ci], "XYXYABCZ") == 0) {
                g->paused = 0;
                bt_game_load_level(g, 0);
            } else if (strcmp(k_codes[ci], "ALLCRAZY") == 0 ||
                       strcmp(k_codes[ci], "XYZXYZBB") == 0) {
                g->fly_cheat = !g->fly_cheat;
            } else if (strcmp(k_codes[ci], "REALEASY") == 0 ||
                       strcmp(k_codes[ci], "BEERBELLY") == 0) {
                g->hp = 5;
                g->save.lives = 99u;
            } else if (strcmp(k_codes[ci], "ERASE") == 0 ||
                       strcmp(k_codes[ci], "CANCER") == 0) {
                g->paused = 0;
                bt_game_load_level(g, g->current_level_id);
            } else if (strcmp(k_codes[ci], "ANALBREEZE") == 0 ||
                       strcmp(k_codes[ci], "LENSREEL") == 0 ||
                       strcmp(k_codes[ci], "CARLSCAR") == 0 ||
                       strcmp(k_codes[ci], "LAWLESS") == 0) {
                g->hp = 5;
                g->invuln_timer = 300;
            } else {
                g->save.coins += 50u;
                g->save.score += 1000u;
            }
            return 1;
        }
    }

    /* Check if current buffer suffix is an in-progress prefix (len >= 2) of any code */
    for (int ci = 0; ci < 19; ++ci) {
        size_t clen = strlen(k_codes[ci]);
        for (size_t k = 2; k < clen && k <= (size_t)g->pause_code_len; ++k) {
            if (strncmp(g->pause_code_buf + (size_t)g->pause_code_len - k, k_codes[ci], k) == 0) {
                return 2;
            }
        }
    }
    return 0;
}

static int find_nearby_hub_marker(const bt_game *g, const bt_level_entry *lev,
                                  int *out_stage_lid, unsigned *out_scene_num) {
    if (!g || !lev || lev->kind != BT_KIND_WORLD_SEL) return 0;
    const bt_world_def *w = NULL;
    for (int wi = 0; wi < BT_WORLD_COUNT; ++wi) {
        const bt_world_def *cand = bt_world_get(wi);
        if (cand && cand->select_level_id == lev->id) {
            w = cand;
            break;
        }
    }
    if (!w) return 0;
    for (int i = 0; i < g->stage_prop_count; ++i) {
        const bt_stage_prop *SP = &g->stage_props[i];
        if (SP->actor_id < 242u || SP->actor_id > 247u) continue;
        if (SP->flags < 1u || SP->flags > 4u) continue;
        float dx = fabsf(g->px - SP->x);
        float dy = fabsf(g->py - SP->y);
        float dz = fabsf(g->pz - SP->z);
        if (dx < 80.0f && dz < 80.0f && dy < 96.0f) {
            if (out_stage_lid) *out_stage_lid = w->stages[(SP->flags - 1u) & 3u];
            if (out_scene_num) *out_scene_num = SP->flags;
            return 1;
        }
    }
    return 0;
}

static void step_playing(bt_game *g) {
    if (!g->paused && (g->pad.pressed & (BT_PAD_A | BT_PAD_B | BT_PAD_C | BT_PAD_START))) {
        const bt_level_entry *cur_lev = bt_level_get(g->current_level_id);
        int target_lid = -1;
        if (find_nearby_hub_marker(g, cur_lev, &target_lid, NULL) && target_lid >= 0) {
            int ncamp = 0;
            const int *camp = bt_campaign_full_order(&ncamp);
            for (int ci = 0; ci < ncamp; ++ci) {
                if (camp[ci] == target_lid) {
                    g->current_campaign_idx = ci;
                    break;
                }
            }
            play_sfx(g, 2);
            bt_game_load_level(g, target_lid);
            return;
        }
    }
    if (g->pad.pressed & BT_PAD_START) {
        g->paused = !g->paused;
        if (g->paused) {
            g->pause_cursor = 0;
            g->pause_code_len = 0;
            g->pause_code_buf[0] = '\0';
        }
        return;
    }
    if (g->paused) {
        int code_res = handle_pause_code(g, g->pad.pressed);
        if (code_res == 1 || code_res == 2) {
            return;
        }
        if (g->pad.pressed & (BT_PAD_UP | BT_PAD_LEFT))    g->pause_cursor = (g->pause_cursor + 3) % 4;
        if (g->pad.pressed & (BT_PAD_DOWN | BT_PAD_RIGHT)) g->pause_cursor = (g->pause_cursor + 1) % 4;
        if (g->pad.pressed & BT_PAD_C) {
            g->paused = 0;
        } else if (g->pad.pressed & (BT_PAD_A | BT_PAD_B)) {
            if (g->pause_cursor == 0) {
                g->paused = 0;
            } else if (g->pause_cursor == 1) {
                g->return_mode = BT_MODE_PLAYING;
                g->mode = BT_MODE_OPTIONS;
            } else if (g->pause_cursor == 2) {
                g->paused = 0;
                bt_game_load_level(g, g->current_level_id);
            } else if (g->pause_cursor == 3) {
                g->paused = 0;
                bt_game_load_level(g, 18);
            }
        }
        return;
    }

    if (g->crush_timer > 0) {
        g->crush_timer--;
        g->anim_tick++;
        if (g->crush_timer == 0) {
            finish_life_loss(g);
        }
        return;
    }

    /* 30 Hz Saturn logic converted to 60 Hz steps:
     * Walk = 3.0 u/frame (6.0 u/tick), Run (Z) = 5.0 u/frame (10.0 u/tick).
     * L/R = Crouch, C = Jump/Double-C Float (0.5 u/frame descent), A/B = Spit/Attack. */
    unsigned hero_id = g->save.hero % 3u;
    int running = ((g->pad.held & BT_PAD_Z) || g->autoplay) ? 1 : 0;
    float move_speed = running ? 5.0f : 3.0f;
    float jump_vy = 5.65f; /* ~+99 u in 36f (~72f airborne) at g=0.15625 u/frame^2 */
    float attack_reach_bonus = 0.0f;
    if (hero_id == 1u) {        /* Maggot Dog: faster ground rush & wider melee bite */
        move_speed = running ? 5.4f : 3.4f;
        jump_vy = 5.45f;
        if (g->attack_timer > 0) attack_reach_bonus = 14.0f;
    }

    g->crouching = (!g->fly_cheat && g->on_ground && (g->pad.held & (BT_PAD_L | BT_PAD_R))) ? 1 : 0;
    if (g->crouching) {
        move_speed = 0.0f;
    }

    if (g->pad.held & BT_PAD_X) g->cam_yaw -= 0.04f;
    if (g->pad.held & BT_PAD_Y) g->cam_yaw += 0.04f;

    float ix = 0.0f, iz = 0.0f;
    if (g->pad.held & BT_PAD_RIGHT) ix += 1.0f;
    if (g->pad.held & BT_PAD_LEFT)  ix -= 1.0f;
    if (g->pad.held & BT_PAD_UP)    iz += 1.0f;
    if (g->pad.held & BT_PAD_DOWN)  iz -= 1.0f;

    int auto_jump = 0;
    int auto_attack = 0;
    if (g->autoplay) {
        static const float k_dirs[4][2] = {
            { 1.0f, 0.0f }, { 0.0f, 1.0f }, { -1.0f, 0.0f }, { 0.0f, -1.0f }
        };
        float dx = g->goal_x - g->px;
        float dz = g->goal_z - g->pz;
        float d = sqrtf(dx * dx + dz * dz);
        float moved = fabsf(g->px - g->auto_last_x) + fabsf(g->pz - g->auto_last_z);
        g->auto_last_x = g->px;
        g->auto_last_z = g->pz;
        if (moved < 0.75f && g->on_ground) g->auto_stuck_frames++;
        else g->auto_stuck_frames = 0;

        if (g->auto_steer_timer > 0) {
            int sd = g->auto_steer_dir & 3;
            if (can_step_to(g, g->px + k_dirs[sd][0] * move_speed * 2.0f,
                            g->pz + k_dirs[sd][1] * move_speed * 2.0f, g->py)) {
                ix = k_dirs[sd][0];
                iz = k_dirs[sd][1];
                g->auto_steer_timer--;
            } else {
                g->auto_steer_timer = 0;
                g->auto_stuck_frames = 20;
            }
        }
        if (g->auto_steer_timer == 0 && d > 1.0f) {
            ix = dx / d;
            iz = dz / d;
            int direct_ok = can_step_to(g, g->px + ix * move_speed * 2.5f,
                                        g->pz + iz * move_speed * 2.5f, g->py);
            if (!direct_ok || g->auto_stuck_frames >= 10) {
                int best_d = -1;
                float best_dot = -1e9f;
                for (int di = 0; di < 4; ++di) {
                    float tx = g->px + k_dirs[di][0] * move_speed * 2.5f;
                    float tz = g->pz + k_dirs[di][1] * move_speed * 2.5f;
                    if (!can_step_to(g, tx, tz, g->py)) continue;
                    float dot = (k_dirs[di][0] * dx + k_dirs[di][1] * dz) / d;
                    if (g->auto_stuck_frames >= 10 && di == (g->auto_steer_dir & 3)) dot -= 2.0f;
                    if (dot > best_dot) {
                        best_dot = dot;
                        best_d = di;
                    }
                }
                if (best_d >= 0) {
                    g->auto_steer_dir = best_d;
                    g->auto_steer_timer = 22;
                    g->auto_stuck_frames = 0;
                    ix = k_dirs[best_d][0];
                    iz = k_dirs[best_d][1];
                }
            }
        }
        float step_x = ix * move_speed;
        float step_z = iz * move_speed;
        if (g->on_ground) {
            int blocked = !can_step_to(g, g->px + step_x * 3.0f, g->pz + step_z * 3.0f, g->py);
            int ahead_floor = 0;
            query_world_floor_y(g, g->px + step_x * 6.0f, g->pz + step_z * 6.0f, g->py + 32.0f, &ahead_floor);
            if ((blocked && g->auto_steer_timer == 0) || !ahead_floor) auto_jump = 1;
        } else if (!g->floating && g->vy < -0.5f) {
            int below_floor = 0;
            query_world_floor_y(g, g->px, g->pz, g->py + 16.0f, &below_floor);
            if (!below_floor) auto_jump = 1;
        }
        for (int ei = 0; ei < g->enemy_count; ++ei) {
            if (!g->enemies[ei].alive) continue;
            float edx = g->enemies[ei].x - g->px;
            float edz = g->enemies[ei].z - g->pz;
            if (edx * edx + edz * edz < 140.0f * 140.0f) {
                auto_attack = 1;
                break;
            }
        }
    }

    float cy = cosf(g->cam_yaw), sy = sinf(g->cam_yaw);
    if (g->autoplay) {
        g->vx = ix * move_speed;
        g->vz = iz * move_speed;
    } else if (fabsf(ix) > 0.05f || fabsf(iz) > 0.05f) {
        /* Saturn Bug Too! 4-way cardinal grid movement: prevent diagonal off-tile drift */
        if (fabsf(ix) > 0.05f && fabsf(iz) > 0.05f) {
            if (fabsf(ix) >= fabsf(iz)) iz = 0.0f;
            else ix = 0.0f;
        }
        g->vx = (ix * cy - iz * sy) * move_speed;
        g->vz = (ix * sy + iz * cy) * move_speed;
        g->grid_dir_x = (g->vx > 0.1f) ? 1.0f : ((g->vx < -0.1f) ? -1.0f : 0.0f);
        g->grid_dir_z = (g->vz > 0.1f) ? 1.0f : ((g->vz < -0.1f) ? -1.0f : 0.0f);
        if (fabsf(g->vx) > 0.1f && fabsf(g->vz) < 0.05f) {
            float tz = floorf(g->pz / 64.0f) * 64.0f + 32.0f;
            float dz = tz - g->pz;
            if (fabsf(dz) > 0.5f && fabsf(dz) < 28.0f) {
                float step = fabsf(dz) < move_speed ? fabsf(dz) : move_speed * 0.5f;
                g->vz = (dz > 0.0f ? 1.0f : -1.0f) * step;
            }
        } else if (fabsf(g->vz) > 0.1f && fabsf(g->vx) < 0.05f) {
            float tx = floorf(g->px / 64.0f) * 64.0f + 32.0f;
            float dx = tx - g->px;
            if (fabsf(dx) > 0.5f && fabsf(dx) < 28.0f) {
                float step = fabsf(dx) < move_speed ? fabsf(dx) : move_speed * 0.5f;
                g->vx = (dx > 0.0f ? 1.0f : -1.0f) * step;
            }
        }
    } else {
        g->vx = 0.0f;
        g->vz = 0.0f;
        if (g->on_ground && move_speed > 0.0f) {
            /* Settle smoothly onto the nearest 64-unit tile center ONLY along the axis just walked,
             * preventing idle spawn drift/rotation on off-grid Saturn table spawns (e.g. DESERT1 z=128). */
            if (fabsf(g->grid_dir_x) > 0.1f) {
                float tx = floorf(g->px / 64.0f) * 64.0f + 32.0f;
                float dx = tx - g->px;
                if (fabsf(dx) <= move_speed) { g->px = tx; g->grid_dir_x = 0.0f; }
                else if (fabsf(dx) <= 32.0f) { g->vx = (dx > 0.0f ? 1.0f : -1.0f) * move_speed; }
                else { g->grid_dir_x = 0.0f; }
            }
            if (fabsf(g->grid_dir_z) > 0.1f) {
                float tz = floorf(g->pz / 64.0f) * 64.0f + 32.0f;
                float dz = tz - g->pz;
                if (fabsf(dz) <= move_speed) { g->pz = tz; g->grid_dir_z = 0.0f; }
                else if (fabsf(dz) <= 32.0f) { g->vz = (dz > 0.0f ? 1.0f : -1.0f) * move_speed; }
                else { g->grid_dir_z = 0.0f; }
            }
        }
    }
    if (fabsf(g->vx) > 0.1f || fabsf(g->vz) > 0.1f) {
        g->facing_yaw = atan2f(g->vz, g->vx);
        float v_side = g->vx * cy + g->vz * sy;
        float v_fwd  = -g->vx * sy + g->vz * cy;
        if (fabsf(v_side) >= fabsf(v_fwd)) {
            g->facing_dir = 2; /* SIDE */
            g->flip_x = (v_side < 0.0f) ? 1 : 0;
        } else {
            g->facing_dir = (v_fwd > 0.0f) ? 0 : 1; /* 0=BACK (+Z), 1=FRONT (-Z) */
            g->flip_x = 0;
        }
    }

    if (g->on_ground) {
        g->coyote_timer = 7;
        g->air_bounce_used = 0;
        g->floating = 0;
        g->air_c_presses = 0;
    } else if (g->coyote_timer > 0) {
        g->coyote_timer--;
    }

    if ((g->pad.pressed & BT_PAD_C) || auto_jump) g->jump_buf = 7;
    else if (g->jump_buf > 0) g->jump_buf--;

    int jumped_this_frame = 0;
    if (g->fly_cheat && (g->pad.held & BT_PAD_C)) {
        g->vy = 4.5f;
        g->on_ground = 0;
        g->jump_from_c = 0;
    } else if (g->jump_buf > 0 && g->coyote_timer > 0) {
        g->vy = jump_vy;
        g->on_ground = 0;
        g->coyote_timer = 0;
        g->jump_buf = 0;
        g->floating = 0;
        g->air_c_presses = 0;
        g->jump_from_c = 1;
        jumped_this_frame = 1;
        play_sfx(g, 0);
    } else if (!g->fly_cheat && !g->on_ground) {
        if (((g->pad.pressed & BT_PAD_C) || auto_jump) && !jumped_this_frame) {
            g->air_c_presses++;
            if (g->air_c_presses >= 1) {
                g->floating = 1;
            }
        }
        if (!g->autoplay && g->jump_from_c && g->vy > 3.2f && !(g->pad.held & BT_PAD_C)) {
            g->vy = 3.2f;
            g->jump_from_c = 0;
        }
    }

    if ((g->pad.pressed & (BT_PAD_A | BT_PAD_B)) || (auto_attack && g->attack_timer == 0)) {
        g->attack_timer = 16;
        if (!g->on_ground && !g->air_bounce_used && !g->fly_cheat && (g->pad.pressed & BT_PAD_A)) {
            if (g->vy < 4.0f) g->vy = 4.0f;
            g->air_bounce_used = 1;
        }
        for (int si = 0; si < BT_MAX_SPITS; ++si) {
            if (!g->spits[si].active) {
                float sx_dir = cosf(g->facing_yaw);
                float sz_dir = sinf(g->facing_yaw);
                g->spits[si].active = 1;
                g->spits[si].x = g->px + sx_dir * 16.0f;
                g->spits[si].y = g->py + (g->crouching ? 14.0f : 26.0f);
                g->spits[si].z = g->pz + sz_dir * 16.0f;
                g->spits[si].vx = sx_dir * 9.0f;
                g->spits[si].vy = 0.8f;
                g->spits[si].vz = sz_dir * 9.0f;
                g->spits[si].timer = 45;
                break;
            }
        }
        play_sfx(g, 1);
    }
    if (g->attack_timer > 0) g->attack_timer--;
    if (g->invuln_timer > 0) g->invuln_timer--;

    /* Shared wall-slide collision for both normal play and --autoplay; keep hero safe on Hub walkways */
    const bt_level_entry *step_lev = bt_level_get(g->current_level_id);
    int is_hub = (step_lev && step_lev->kind == BT_KIND_WORLD_SEL && !g->autoplay);
    int hub_ok_x = 1, hub_ok_z = 1;
    if (is_hub) {
        float hub_ref_y = g->on_ground ? g->py : g->last_ground_y;
        int hf = 0;
        float fy_x = query_world_floor_y(g, g->px + g->vx, g->pz, hub_ref_y + 24.0f, &hf);
        if (!hf || fy_x < hub_ref_y - 48.0f) hub_ok_x = 0;
        hf = 0;
        float fy_z = query_world_floor_y(g, g->px, g->pz + g->vz, hub_ref_y + 24.0f, &hf);
        if (!hf || fy_z < hub_ref_y - 48.0f) hub_ok_z = 0;
    }
    if (hub_ok_x && can_step_to(g, g->px + g->vx, g->pz, g->py)) {
        g->px += g->vx;
    } else {
        float cx_tile = floorf(g->px / 64.0f) * 64.0f + 32.0f;
        if (fabsf(cx_tile - g->px) <= 4.0f && can_step_to(g, cx_tile, g->pz, g->py)) {
            g->px = cx_tile;
        }
        g->grid_dir_x = 0.0f;
    }
    if (hub_ok_z && can_step_to(g, g->px, g->pz + g->vz, g->py)) {
        g->pz += g->vz;
    } else {
        float cz_tile = floorf(g->pz / 64.0f) * 64.0f + 32.0f;
        if (fabsf(cz_tile - g->pz) <= 4.0f && can_step_to(g, g->px, cz_tile, g->py)) {
            g->pz = cz_tile;
        }
        g->grid_dir_z = 0.0f;
    }

    if (!g->fly_cheat) g->vy -= 0.15625f;
    if (g->floating && !g->on_ground && !g->fly_cheat && g->vy < -0.5f) {
        g->vy = -0.5f;
    }
    float prev_py = g->py;
    g->py += g->vy;

    if (g->bmap.valid) {
        if (g->px < (float)g->bmap.min_x) g->px = (float)g->bmap.min_x;
        if (g->px > (float)g->bmap.max_x) g->px = (float)g->bmap.max_x;
        if (g->pz < (float)g->bmap.min_z) g->pz = (float)g->bmap.min_z;
        if (g->pz > (float)g->bmap.max_z) g->pz = (float)g->bmap.max_z;
    }

    int has_floor = 0;
    float max_step_y = g->on_ground ? (prev_py + 24.0f) : (prev_py + 8.0f);
    float floor_y = query_world_floor_y(g, g->px, g->pz, max_step_y, &has_floor);
    int down_slope = (g->on_ground && g->vy <= 0.0f && has_floor &&
                      floor_y >= prev_py - 20.0f && floor_y <= max_step_y);
    if ((g->vy <= 0.0f && has_floor && g->py <= floor_y && floor_y <= max_step_y) || down_slope) {
        g->py = floor_y;
        g->vy = 0.0f;
        g->on_ground = 1;
        g->last_ground_y = floor_y;
        g->floating = 0;
        g->air_c_presses = 0;
        g->jump_from_c = 0;
    } else {
        g->on_ground = 0;
        float pit_limit = (g->bmap.valid ? (float)g->bmap.min_y : 0.0f) - 40.0f;
        if (g->last_ground_y - 180.0f > pit_limit) pit_limit = g->last_ground_y - 180.0f;
        if (g->py < pit_limit && !g->fly_cheat) {
            if (!is_hub && damage_hero(g)) return;
            g->px = g->spawn_x; g->py = g->spawn_y; g->pz = g->spawn_z;
            g->last_ground_y = g->spawn_y;
            g->vx = g->vy = g->vz = 0.0f;
            g->on_ground = 1;
        }
    }

    g->anim_tick++;

    bt_col_box hbox;
    uint32_t hfr = current_hero_frame(g);
    if (!bt_sprite_col_box(&g->hero_spr, hfr, &hbox)) {
        hbox.min_x = -14.0f; hbox.max_x = 14.0f;
        hbox.min_y = 0.0f;   hbox.max_y = 54.0f;
        hbox.min_z = -15.0f; hbox.max_z = 15.0f;
    }
    float h_rad_x = (hbox.max_x - hbox.min_x) * 0.5f + 16.0f;
    float h_rad_z = (hbox.max_z - hbox.min_z) * 0.5f + 16.0f;
    float h_tall  = (hbox.max_y - hbox.min_y) * (g->crouching ? 0.55f : 1.0f);

    /* Sync Hero + Joypad to AI VM and step all -AICODE- bytecode scripts */
    g->ai_world.btn_held = g->pad.held;
    g->ai_world.btn_pressed = g->pad.pressed;
    if (g->ai_world.hero_idx >= 0 && g->ai_world.hero_idx < g->ai_world.actor_count) {
        bt_ai_actor *H = &g->ai_world.actors[g->ai_world.hero_idx];
        H->x = (int32_t)(g->px * 65536.0f);
        H->y = (int32_t)(g->py * 65536.0f);
        H->z = (int32_t)(g->pz * 65536.0f);
        H->vx = (int32_t)(g->vx * 65536.0f);
        H->vy = (int32_t)(g->vy * 65536.0f);
        H->vz = (int32_t)(g->vz * 65536.0f);
    }
    bt_ai_world_step(&g->ai_world);
    if (g->ai_world.requested_sfx_count > 0 &&
        (g->last_ai_sfx_frame == 0u || (g->total_frames - g->last_ai_sfx_frame) >= 18u)) {
        play_sfx(g, g->ai_world.requested_sfx[0]);
        g->last_ai_sfx_frame = g->total_frames ? g->total_frames : 1u;
    }
    if (g->ai_world.hero_idx >= 0 && g->ai_world.hero_idx < g->ai_world.actor_count) {
        const bt_ai_actor *H = &g->ai_world.actors[g->ai_world.hero_idx];
        float vm_vy = (float)H->vy / 65536.0f;
        if (vm_vy > g->vy + 1.5f) {
            g->vy = vm_vy;
            g->on_ground = 0;
        }
    }
    for (int i = 0; i < g->prop_3dd_count; ++i) {
        bt_prop_3dd *P = &g->props_3dd[i];
        if (P->vm_idx >= 0 && P->vm_idx < g->ai_world.actor_count) {
            bt_ai_actor *PA = &g->ai_world.actors[P->vm_idx];
            P->x += (float)PA->vx / 65536.0f;
            P->y += (float)PA->vy / 65536.0f;
            P->z += (float)PA->vz / 65536.0f;
            PA->x = (int32_t)(P->x * 65536.0f);
            PA->y = (int32_t)(P->y * 65536.0f);
            PA->z = (int32_t)(P->z * 65536.0f);
        }
    }
    if (g->ai_world.requested_level_id == 68) {
        g->ai_world.requested_level_id = -1;
        complete_current_stage(g);
        return;
    }

    /* Interactive AIAI props: springs, checkpoints, switches, goal, hazards */
    for (int i = 0; i < g->stage_prop_count; ++i) {
        bt_stage_prop *SP = &g->stage_props[i];
        float dx = fabsf(g->px - SP->x);
        float dy = fabsf(g->py - SP->y);
        float dz = fabsf(g->pz - SP->z);
        if (dx < h_rad_x + 18.0f && dz < h_rad_z + 18.0f && dy < h_tall + 24.0f) {
            if (SP->vm_idx >= 0 && SP->vm_idx < g->ai_world.actor_count) {
                g->ai_world.actors[SP->vm_idx].flags |= 0x800u; /* bit11 touch for -AICODE- loop */
                bt_ai_world_send_event(&g->ai_world, SP->vm_idx, 1);
            }
            if (SP->role == BT_AI_SPRING) {
                g->vy = 9.0f;
                g->on_ground = 0;
                g->jump_from_c = 0;
                g->floating = 0;
                play_sfx(g, 0);
            } else if (SP->role == BT_AI_CHECKPOINT && !SP->triggered) {
                SP->triggered = 1;
                g->spawn_x = SP->x; g->spawn_y = SP->y; g->spawn_z = SP->z;
                snap_to_bmap_grid(g, &g->spawn_x, &g->spawn_y, &g->spawn_z);
                play_sfx(g, 3);
            } else if (SP->role == BT_AI_SWITCH && !SP->triggered) {
                SP->triggered = 1;
                g->save.score += 500u;
                play_sfx(g, 2);
            } else if (SP->role == BT_AI_GOAL) {
                complete_current_stage(g);
                return;
            } else if (SP->role == BT_AI_HAZARD && !g->fly_cheat) {
                if (damage_hero(g)) return;
            }
        }
    }

    for (int vi = 0; vi < BT_MAX_VFX; ++vi) {
        if (g->vfx[vi].timer > 0) {
            g->vfx[vi].timer--;
            g->vfx[vi].y += g->vfx[vi].vy;
        }
    }

    int has_points_spr = (bt_game_find_actor_sprite(g, 174u) != NULL);

    for (int i = 0; i < g->coin_count; ++i) {
        if (g->coins[i].collected) continue;
        float dx = fabsf(g->px - g->coins[i].x);
        float dy = fabsf((g->py + h_tall * 0.5f) - g->coins[i].y);
        float dz = fabsf(g->pz - g->coins[i].z);
        if (dx < h_rad_x + 12.0f && dy < h_tall + 12.0f && dz < h_rad_z + 12.0f) {
            g->coins[i].collected = 1;
            if (g->coins[i].actor_id == 32u) {
                /* 1UP lifeicon/lifemag/lifesup pickup */
                g->save.lives++;
                g->save.score += 1000u;
                spawn_vfx(g, g->coins[i].x, g->coins[i].y, g->coins[i].z, 294u, 18);
                if (has_points_spr) {
                    spawn_vfx_ex(g, g->coins[i].x, g->coins[i].y + 18.0f, g->coins[i].z, 174u, 2u, 30, 0.75f);
                }
                play_sfx(g, 2);
            } else {
                g->coins_collected++;
                g->save.coins++;
                if (g->save.coins > 0u && (g->save.coins % 100u) == 0u) {
                    g->save.lives++;
                    play_sfx(g, 2);
                }
                if ((g->coins[i].role == BT_AI_HEART || g->coins[i].role == BT_AI_BUGJUICE) && g->hp < 5) {
                    g->hp++;
                }
                uint32_t vfx_id = 294u; /* sparkle2.spr */
                if (g->coins[i].actor_id == 30u && bt_game_find_actor_sprite(g, 31u)) vfx_id = 31u; /* crysexp/boneexp/mrrblexp */
                else if (g->coins[i].role == BT_AI_HEART && bt_game_find_actor_sprite(g, 39u)) vfx_id = 39u; /* heartexp */
                spawn_vfx(g, g->coins[i].x, g->coins[i].y, g->coins[i].z, vfx_id, 18);
                if (has_points_spr) {
                    uint32_t pseq = (g->coins[i].role == BT_AI_HEART) ? 1u : 0u;
                    spawn_vfx_ex(g, g->coins[i].x, g->coins[i].y + 16.0f, g->coins[i].z, 174u, pseq, 30, 0.75f);
                }
                g->save.score += (g->coins[i].role == BT_AI_HEART) ? 250u : 100u;
                play_sfx(g, 3);
            }
        }
    }

    for (int si = 0; si < BT_MAX_SPITS; ++si) {
        bt_spit *spit = &g->spits[si];
        if (!spit->active) continue;
        spit->x += spit->vx;
        spit->y += spit->vy;
        spit->z += spit->vz;
        spit->vy -= 0.08f;
        spit->timer--;
        int spit_hit_wall = 0;
        if (g->bmap.valid &&
            (spit->x < (float)g->bmap.min_x || spit->x > (float)g->bmap.max_x ||
             spit->z < (float)g->bmap.min_z || spit->z > (float)g->bmap.max_z)) {
            spit_hit_wall = 1;
        } else {
            int hw = 0;
            float wf = query_world_floor_y(g, spit->x, spit->z, spit->y + 16.0f, &hw);
            if (hw && wf > spit->y + 4.0f) spit_hit_wall = 1;
        }
        if (spit->timer <= 0 || spit_hit_wall) {
            if (spit_hit_wall) spawn_vfx(g, spit->x, spit->y, spit->z, 256u, 14);
            spit->active = 0;
            continue;
        }
        for (int ei = 0; ei < g->enemy_count; ++ei) {
            bt_enemy *E = &g->enemies[ei];
            if (!E->alive) continue;
            float sdx = fabsf(spit->x - E->x);
            float sdz = fabsf(spit->z - E->z);
            float sdy = fabsf(spit->y - (E->y + 20.0f));
            if (sdx < 28.0f && sdz < 28.0f && sdy < 36.0f) {
                spit->active = 0;
                if (E->hurt_timer > 0) break;
                E->hp--;
                spawn_vfx(g, E->x, E->y + 20.0f, E->z, 256u, 18); /* poof.spr */
                play_sfx(g, 4);
                if (E->hp <= 0) {
                    E->alive = 0;
                    g->enemies_defeated++;
                    g->save.score += E->is_boss ? 2500u : 250u;
                    if (has_points_spr) {
                        spawn_vfx_ex(g, E->x, E->y + 30.0f, E->z, 174u, E->is_boss ? 4u : 1u, 34, 0.8f);
                    }
                } else {
                    E->hurt_timer = 20;
                }
                break;
            }
        }
    }

    int boss_alive = 0;
    for (int i = 0; i < g->enemy_count; ++i) {
        bt_enemy *E = &g->enemies[i];
        if (!E->alive) continue;
        if (E->hurt_timer > 0) E->hurt_timer--;
        if (E->is_boss) boss_alive = 1;
        float step_x = E->vx;
        float step_z = E->vz;
        if (E->vm_idx >= 0 && E->vm_idx < g->ai_world.actor_count) {
            const bt_ai_actor *EA = &g->ai_world.actors[E->vm_idx];
            if (EA->vx != 0 || EA->vz != 0) {
                step_x = (float)EA->vx / 65536.0f;
                step_z = (float)EA->vz / 65536.0f;
                if (step_x >  6.0f) step_x =  6.0f;
                if (step_x < -6.0f) step_x = -6.0f;
                if (step_z >  6.0f) step_z =  6.0f;
                if (step_z < -6.0f) step_z = -6.0f;
            }
        }
        float enx = E->x + step_x;
        float enz = E->z + step_z;
        int blocked = 0;
        if (g->bmap.valid &&
            bt_bmap_wall_blocked(&g->bmap, E->x, E->y, E->z, enx, enz, 16.0f, 40.0f)) {
            blocked = 1;
        }
        if (!blocked && E->grounded) {
            int ef_ok = 0;
            float ef_y = query_world_floor_y(g, enx, enz, E->y + 24.0f, &ef_ok);
            if (!ef_ok || ef_y < E->y - 28.0f || ef_y > E->y + 20.0f) {
                blocked = 1;
            } else {
                E->y = ef_y;
            }
        }
        if (blocked) {
            E->vx = -E->vx;
            E->vz = -E->vz;
        } else {
            E->x = enx;
            E->z = enz;
            if (fabsf(E->x - E->home_x) > 72.0f) E->vx = -E->vx;
        }
        if (E->vm_idx >= 0 && E->vm_idx < g->ai_world.actor_count) {
            bt_ai_actor *EA = &g->ai_world.actors[E->vm_idx];
            EA->x = (int32_t)(E->x * 65536.0f);
            EA->y = (int32_t)(E->y * 65536.0f);
            EA->z = (int32_t)(E->z * 65536.0f);
        }

        float ex_rad = 22.0f, ez_rad = 22.0f, ey_tall = 48.0f;
        const bt_sprite_pack *esp = bt_game_find_actor_sprite(g, E->actor_id);
        bt_col_box ebox;
        if (esp && bt_sprite_col_box(esp, bt_sprite_seq_frame(esp, 0u, g->total_frames), &ebox)) {
            ex_rad = (ebox.max_x - ebox.min_x) * 0.5f + 8.0f;
            ez_rad = (ebox.max_z - ebox.min_z) * 0.5f + 8.0f;
            ey_tall = (ebox.max_y - ebox.min_y) + 8.0f;
        }

        float dx = fabsf(g->px - E->x);
        float dz = fabsf(g->pz - E->z);
        float dy = fabsf(g->py - E->y);
        if (dx < h_rad_x + ex_rad + attack_reach_bonus &&
            dz < h_rad_z + ez_rad + attack_reach_bonus &&
            dy < (h_tall + ey_tall) * 0.5f) {
            if (g->vy < -0.5f || g->attack_timer > 0) {
                g->vy = 4.5f;
                g->jump_from_c = 0;
                if (E->hurt_timer == 0) {
                    E->hp--;
                    spawn_vfx(g, E->x, E->y + 20.0f, E->z, 256u, 18); /* poof.spr */
                    play_sfx(g, 4);
                    if (E->hp <= 0) {
                        E->alive = 0;
                        g->enemies_defeated++;
                        g->save.score += E->is_boss ? 2500u : 250u;
                        if (has_points_spr) {
                            spawn_vfx_ex(g, E->x, E->y + 30.0f, E->z, 174u, E->is_boss ? 4u : 1u, 34, 0.8f);
                        }
                    } else {
                        E->hurt_timer = 20;
                    }
                }
            } else if (g->invuln_timer == 0) {
                if (damage_hero(g)) return;
            }
        }
    }

    float gdx = g->px - g->goal_x;
    float gdz = g->pz - g->goal_z;
    const bt_level_entry *lev = bt_level_get(g->current_level_id);
    if (g->autoplay && lev && lev->kind == BT_KIND_WORLD_SEL && g->mode_timer > 30u) {
        complete_current_stage(g);
        return;
    }
    if (lev && lev->kind == BT_KIND_BOSS) {
        if (!boss_alive) complete_current_stage(g);
    } else if (gdx * gdx + gdz * gdz < 64.0f * 64.0f) {
        complete_current_stage(g);
    }
}

void bt_game_step(bt_game *g, uint32_t pad_buttons) {
    if (!g) return;
    bt_pad_update(&g->pad, pad_buttons);
    g->total_frames++;
    g->mode_timer++;
    if (g->save_notice_timer > 0) g->save_notice_timer--;
    if (g->turn_banner_timer > 0) g->turn_banner_timer--;

    switch (g->mode) {
        case BT_MODE_LEGALS:
            if (g->mode_timer > (g->autoplay ? 18u : 560u) ||
                (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B | BT_PAD_C))) {
                bt_game_start_avi(g, 0, BT_MODE_TITLE, 18);
            }
            break;

        case BT_MODE_FMV:
            g->avi_tick++;
            if ((g->avi_tick % 4u) == 0u) bt_duck_avi_step(&g->avi);
            if (g->avi.done || (g->autoplay && g->mode_timer > 36u) ||
                (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B | BT_PAD_C))) {
                free_avi_assets(g);
                if (g->avi_next_level_id >= 0) bt_game_load_level(g, g->avi_next_level_id);
                else g->mode = g->avi_next_mode;
            }
            break;

        case BT_MODE_TITLE: {
            if (g->autoplay && g->mode_timer > 18u) {
                int ncamp = 0;
                const int *camp = bt_campaign_full_order(&ncamp);
                int lid = camp[g->current_campaign_idx % ncamp];
                const bt_level_entry *lev = bt_level_get(lid);
                if (lev && lev->intro_avi >= 0) bt_game_start_avi(g, lev->intro_avi, BT_MODE_PLAYING, lid);
                else bt_game_load_level(g, lid);
                break;
            }
            if (g->title_stage == 0) {
                if (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B | BT_PAD_C)) {
                    g->title_stage = 1;
                    g->title_cursor = 0;
                    play_sfx(g, 0);
                }
            } else if (g->title_stage == 1) {
                if (g->pad.pressed & (BT_PAD_UP | BT_PAD_DOWN | BT_PAD_LEFT | BT_PAD_RIGHT)) {
                    g->title_cursor ^= 1;
                }
                if (g->pad.pressed & BT_PAD_C) {
                    g->title_stage = 0;
                } else if (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B)) {
                    if ((g->title_cursor & 1) == 0) {
                        g->title_stage = 2; /* 1P / 2P */
                        play_sfx(g, 0);
                    } else {
                        g->return_mode = BT_MODE_TITLE;
                        g->mode = BT_MODE_OPTIONS;
                    }
                }
            } else if (g->title_stage == 2) {
                if (g->pad.pressed & (BT_PAD_UP | BT_PAD_DOWN | BT_PAD_LEFT | BT_PAD_RIGHT)) {
                    g->player_count = (g->player_count == 1) ? 2 : 1;
                    play_sfx(g, 0);
                }
                if (g->pad.pressed & BT_PAD_C) {
                    g->title_stage = 1;
                } else if (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B)) {
                    g->active_player = 0;
                    g->hero_select_player = 0;
                    g->p_hero[0] = (uint8_t)(g->save.hero % 3u);
                    g->p_hero[1] = (uint8_t)((g->p_hero[0] + 1u) % 3u);
                    g->p_lives[0] = g->save.lives > 0u ? g->save.lives : 3u;
                    g->p_lives[1] = 3u;
                    g->p_score[0] = 0u;
                    g->p_score[1] = 0u;
                    g->p_coins[0] = 0u;
                    g->p_coins[1] = 0u;
                    g->title_stage = 3; /* SELECT HERO */
                    play_sfx(g, 0);
                }
            } else {
                /* title_stage == 3: SELECT HERO (Saturn order left-to-right: 0=Bug, 1=Maggot Dog, 2=SuperFly) */
                int cur_vis = (int)(g->save.hero % 3u);
                if (g->pad.pressed & BT_PAD_LEFT) {
                    g->save.hero = (uint8_t)((cur_vis + 2) % 3);
                    play_sfx(g, 0);
                }
                if (g->pad.pressed & BT_PAD_RIGHT) {
                    g->save.hero = (uint8_t)((cur_vis + 1) % 3);
                    play_sfx(g, 0);
                }
                if (g->pad.pressed & BT_PAD_C) {
                    if (g->player_count == 2 && g->hero_select_player == 1) {
                        g->hero_select_player = 0;
                        g->save.hero = g->p_hero[0];
                    } else {
                        g->title_stage = 2;
                    }
                } else if (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B)) {
                    if (g->player_count == 2 && g->hero_select_player == 0) {
                        g->p_hero[0] = (uint8_t)(g->save.hero % 3u);
                        g->hero_select_player = 1;
                        g->p_hero[1] = (uint8_t)((g->p_hero[0] + 1u) % 3u);
                        g->save.hero = g->p_hero[1];
                        play_sfx(g, 0);
                    } else {
                        if (g->player_count == 2) {
                            g->p_hero[1] = (uint8_t)(g->save.hero % 3u);
                            g->active_player = 0;
                            g->save.hero = g->p_hero[0];
                            g->save.lives = g->p_lives[0];
                            g->save.score = g->p_score[0];
                            g->save.coins = g->p_coins[0];
                            g->turn_banner_timer = 90;
                        } else {
                            g->p_hero[0] = (uint8_t)(g->save.hero % 3u);
                        }
                        int ncamp = 0;
                        const int *camp = bt_campaign_full_order(&ncamp);
                        int lid = camp[g->current_campaign_idx % ncamp];
                        const bt_level_entry *lev = bt_level_get(lid);
                        if (lev && lev->intro_avi >= 0) bt_game_start_avi(g, lev->intro_avi, BT_MODE_PLAYING, lid);
                        else bt_game_load_level(g, lid);
                    }
                }
            }
            break;
        }

        case BT_MODE_WORLDSEL: {
            if (g->pad.pressed & BT_PAD_UP)    g->world_cursor = (g->world_cursor + BT_WORLD_COUNT - 1) % BT_WORLD_COUNT;
            if (g->pad.pressed & BT_PAD_DOWN)  g->world_cursor = (g->world_cursor + 1) % BT_WORLD_COUNT;
            if (g->pad.pressed & BT_PAD_LEFT)  g->stage_in_world_cursor = (g->stage_in_world_cursor + 3) % 4;
            if (g->pad.pressed & BT_PAD_RIGHT) g->stage_in_world_cursor = (g->stage_in_world_cursor + 1) % 4;
            if (g->pad.pressed & BT_PAD_C) {
                g->mode = BT_MODE_TITLE;
            } else if (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B)) {
                const bt_world_def *w = bt_world_get(g->world_cursor);
                if (w) {
                    int lid = w->stages[g->stage_in_world_cursor & 3];
                    g->current_campaign_idx = g->world_cursor * 5 + 1 + (g->stage_in_world_cursor & 3);
                    bt_game_load_level(g, lid);
                }
            }
            break;
        }

        case BT_MODE_OPTIONS: {
            const int nopts = 9;
            if (g->pad.pressed & BT_PAD_UP)   g->options_cursor = (g->options_cursor + nopts - 1) % nopts;
            if (g->pad.pressed & BT_PAD_DOWN) g->options_cursor = (g->options_cursor + 1) % nopts;
            int lr = (g->pad.pressed & BT_PAD_RIGHT) ? 1 : ((g->pad.pressed & BT_PAD_LEFT) ? -1 : 0);
            if (lr != 0 || (g->pad.pressed & (BT_PAD_A | BT_PAD_B))) {
                if (g->options_cursor == 0) {
                    g->music_on = !g->music_on;
                    if (!g->music_on) emit_audio(g, BT_AUDIO_STOP, 0, NULL, NULL, 0, 0, 0);
                } else if (g->options_cursor == 1) {
                    g->sfx_on = !g->sfx_on;
                    if (g->sfx_on) play_sfx(g, 0);
                } else if (g->options_cursor == 2) {
                    g->stereo_on = !g->stereo_on;
                } else if (g->options_cursor == 3) {
                    int v = (int)g->volume + (lr != 0 ? lr : 1);
                    if (v < 0) v = 0;
                    if (v > 15) v = 15;
                    g->volume = (unsigned)v;
                } else if (g->options_cursor == 4) {
                    g->mode = BT_MODE_WORLDSEL;
                } else if (g->options_cursor == 5) {
                    bt_game_load_level(g, 0);
                } else if (g->options_cursor == 6) {
                    bt_game_load_level(g, 61);
                } else if (g->options_cursor == 7) {
                    bt_game_load_level(g, 71);
                } else if (g->options_cursor == 8) {
                    g->mode = g->return_mode;
                }
            }
            if (g->pad.pressed & (BT_PAD_C | BT_PAD_START)) g->mode = g->return_mode;
            break;
        }

        case BT_MODE_CHEAT: {
            if (g->pad.pressed & BT_PAD_UP)   g->cheat_cursor = (g->cheat_cursor + 4) % 5;
            if (g->pad.pressed & BT_PAD_DOWN) g->cheat_cursor = (g->cheat_cursor + 1) % 5;
            int lr = (g->pad.pressed & BT_PAD_RIGHT) ? 1 : ((g->pad.pressed & BT_PAD_LEFT) ? -1 : 0);
            if (g->pad.pressed & BT_PAD_L) lr = -10;
            if (g->pad.pressed & BT_PAD_R) lr = +10;

            if (g->cheat_cursor == 0 && lr != 0) {
                g->cheat_level_id += lr;
                while (g->cheat_level_id < 1) g->cheat_level_id += 72;
                while (g->cheat_level_id > 72) g->cheat_level_id -= 72;
            } else if (g->cheat_cursor == 1 && lr != 0) {
                g->save.hero = (g->save.hero + (lr > 0 ? 1u : 2u)) % 3u;
            } else if (g->cheat_cursor == 2) {
                if (lr != 0) g->cheat_sound_id = (g->cheat_sound_id + lr + 103) % 103;
                if (g->pad.pressed & (BT_PAD_A | BT_PAD_B)) play_sfx(g, g->cheat_sound_id);
            } else if (g->cheat_cursor == 3) {
                if (lr != 0) {
                    g->cheat_music_id += (lr > 0 ? 1 : -1);
                    if (g->cheat_music_id < 2) g->cheat_music_id = 12;
                    if (g->cheat_music_id > 12) g->cheat_music_id = 2;
                }
                if (g->pad.pressed & (BT_PAD_A | BT_PAD_B)) {
                    emit_audio(g, BT_AUDIO_CDDA, g->cheat_music_id, NULL, NULL, 0, 44100u, 2u);
                }
            } else if (g->cheat_cursor == 4 && (lr != 0 || (g->pad.pressed & (BT_PAD_A | BT_PAD_B)))) {
                g->fly_cheat = !g->fly_cheat;
            }

            if (g->pad.pressed & BT_PAD_START) bt_game_load_level(g, g->cheat_level_id);
            else if (g->pad.pressed & BT_PAD_C) bt_game_load_level(g, 18);
            break;
        }

        case BT_MODE_LOADING:
            if (g->mode_timer > (g->autoplay ? 10u : 75u) ||
                (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B | BT_PAD_C))) {
                g->mode = BT_MODE_PLAYING;
                g->mode_timer = 0;
            }
            break;

        case BT_MODE_PLAYING:
            step_playing(g);
            break;

        case BT_MODE_LEVSCORE:
            if (g->mode_timer > (g->autoplay ? 15u : 120u) ||
                (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B | BT_PAD_C))) {
                int ncamp = 0;
                const int *camp = bt_campaign_full_order(&ncamp);
                if (g->current_campaign_idx >= ncamp) {
                    g->mode = BT_MODE_COMPLETE;
                } else {
                    int next_lid = camp[g->current_campaign_idx];
                    const bt_level_entry *nlev = bt_level_get(next_lid);
                    if (nlev && nlev->intro_avi >= 0 && (g->current_campaign_idx % 5) == 0) {
                        bt_game_start_avi(g, nlev->intro_avi, BT_MODE_PLAYING, next_lid);
                    } else {
                        bt_game_load_level(g, next_lid);
                    }
                }
            }
            break;

        case BT_MODE_SLIDE:
            g->slide_timer++;
            if (g->slide_timer > (g->autoplay ? 12u : 150u) ||
                (g->pad.pressed & (BT_PAD_A | BT_PAD_B | BT_PAD_RIGHT))) {
                g->slide_timer = 0;
                g->slide_index++;
                if (g->slide_index >= g->slide_count || (g->autoplay && g->slide_index >= 3u)) {
                    if (g->current_level_id == 71) g->mode = BT_MODE_COMPLETE;
                    else bt_game_load_level(g, 18);
                } else {
                    const bt_bff_chunk *pch = bt_bff_find(&g->bff, "PRGB", g->slide_index);
                    if (pch && pch->count > 0 && bt_prgb_decode(pch->items[0], pch->sizes[0], &g->prgb) == 0) {
                        g->prgbs_decoded++;
                    }
                }
            } else if (g->pad.pressed & (BT_PAD_START | BT_PAD_C)) {
                bt_game_load_level(g, 18);
            }
            break;

        case BT_MODE_COMPLETE:
            if (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B)) {
                g->current_campaign_idx = 0;
                bt_game_load_level(g, 18);
            }
            break;

        case BT_MODE_CONTINUE:
            if (g->pad.pressed & (BT_PAD_UP | BT_PAD_DOWN | BT_PAD_LEFT | BT_PAD_RIGHT)) {
                g->continue_cursor ^= 1;
            }
            if (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B)) {
                if (g->continue_cursor == 0) {
                    g->save.lives = 3u;
                    g->p_lives[0] = 3u;
                    g->p_lives[1] = 3u;
                    g->active_player = 0;
                    if (g->player_count == 2) g->save.hero = g->p_hero[0];
                    g->hp = 3;
                    bt_game_load_level(g, g->continue_level_id > 0 ? g->continue_level_id : 1);
                } else {
                    bt_game_load_level(g, 56);
                }
            } else if (g->pad.pressed & BT_PAD_C) {
                bt_game_load_level(g, 56);
            } else if (!g->autoplay && g->mode_timer >= 600u) {
                bt_game_load_level(g, 56);
            }
            break;

        case BT_MODE_GAMEOVER:
            if (g->mode_timer > (g->autoplay ? 18u : 180u) ||
                (g->pad.pressed & (BT_PAD_START | BT_PAD_A | BT_PAD_B | BT_PAD_C))) {
                bt_save_defaults(&g->save);
                bt_game_load_level(g, 18);
            }
            break;
    }
}

static void fill_gradient(uint8_t *fb, uint8_t r0, uint8_t g0, uint8_t b0,
                          uint8_t r1, uint8_t g1, uint8_t b1) {
    for (unsigned y = 0; y < BT_FB_H; ++y) {
        uint8_t r = (uint8_t)(r0 + ((int)(r1 - r0) * (int)y) / (int)BT_FB_H);
        uint8_t g = (uint8_t)(g0 + ((int)(g1 - g0) * (int)y) / (int)BT_FB_H);
        uint8_t b = (uint8_t)(b0 + ((int)(b1 - b0) * (int)y) / (int)BT_FB_H);
        for (unsigned x = 0; x < BT_FB_W; ++x) {
            uint8_t *p = fb + ((size_t)y * BT_FB_W + x) * 4u;
            p[0] = r; p[1] = g; p[2] = b; p[3] = 255u;
        }
    }
}

static void draw_sprite_unclamped(const bt_sprite_pack *sp, uint32_t frame_idx,
                                  uint8_t *fb_rgba, unsigned fb_w, unsigned fb_h,
                                  int cx, int bottom_y, float scale, int flip_x, int dim) {
    if (!sp || !sp->valid || !fb_rgba || frame_idx >= sp->frame_count) return;
    const bt_spr_frame_info *fi = &sp->frames[frame_idx];
    if (fi->w == 0 || fi->h == 0 || fi->w > 512 || fi->h > 512) return;
    size_t cap = (size_t)fi->w * fi->h * 4u;
    uint8_t *tmp = (uint8_t *)malloc(cap);
    if (!tmp) return;
    if (bt_sprite_decode_frame(sp, frame_idx, tmp, cap) != 0) {
        free(tmp);
        return;
    }
    if (scale < 0.2f) scale = 0.2f;
    if (scale > 3.0f) scale = 3.0f;
    int dw = (int)((float)fi->w * scale + 0.5f);
    int dh = (int)((float)fi->h * scale + 0.5f);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    int x0 = cx - (int)((float)(int16_t)fi->hotspot_x * scale);
    int y0 = bottom_y - (int)((float)(int16_t)fi->hotspot_y * scale);
    for (int dy = 0; dy < dh; ++dy) {
        int py = y0 + dy;
        if (py < 0 || py >= (int)fb_h) continue;
        int sy = (dy * (int)fi->h) / dh;
        for (int dx = 0; dx < dw; ++dx) {
            int px = x0 + dx;
            if (px < 0 || px >= (int)fb_w) continue;
            int sx = (dx * (int)fi->w) / dw;
            if (flip_x) sx = (int)fi->w - 1 - sx;
            const uint8_t *src = tmp + ((size_t)sy * fi->w + (size_t)sx) * 4u;
            if (src[3] == 0u) continue;
            uint8_t *dst = fb_rgba + ((size_t)py * fb_w + (size_t)px) * 4u;
            if (dim) {
                dst[0] = (uint8_t)((src[0] * 150u) >> 8);
                dst[1] = (uint8_t)((src[1] * 150u) >> 8);
                dst[2] = (uint8_t)((src[2] * 150u) >> 8);
            } else {
                dst[0] = src[0];
                dst[1] = src[1];
                dst[2] = src[2];
            }
            dst[3] = 255u;
        }
    }
    free(tmp);
}

static const bt_sprite_pack *find_sprite_by_name(const bt_game *g, const char *sub) {
    if (!g || !sub) return NULL;
    for (int i = 0; i < g->actr_count; ++i) {
        if (!g->actr_bank[i].valid) continue;
        const char *nm = g->actr_bank[i].name;
        for (int k = 0; nm[k]; ++k) {
            int m = 0;
            while (sub[m] && nm[k + m]) {
                char c1 = nm[k + m];
                char c2 = sub[m];
                if (c1 >= 'A' && c1 <= 'Z') c1 = (char)(c1 + 32);
                if (c2 >= 'A' && c2 <= 'Z') c2 = (char)(c2 + 32);
                if (c1 != c2) break;
                ++m;
            }
            if (!sub[m]) return &g->actr_bank[i];
        }
    }
    return NULL;
}

static void draw_bevel_text_centered(uint8_t *fb, int cx, int baseline_y,
                                     const char *text, int px_scale, int dim) {
    if (!fb || !text || !text[0]) return;
    if (px_scale < 1) px_scale = 1;
    if (px_scale > 4) px_scale = 4;
    int len = (int)strlen(text);
    int char_h = 7 * px_scale;
    int step_x = 6 * px_scale;
    int total_w = len * step_x - px_scale;
    int x0 = cx - total_w / 2;
    int y0 = baseline_y - char_h;

    /* Scratch 1x render into small row buffer to sample bt_font 5x7 glyphs cleanly without duplicating glyph tables */
    enum { MAX_CHARS = 64 };
    if (len > MAX_CHARS) len = MAX_CHARS;
    int tmp_w = len * 6;
    uint8_t tmp[MAX_CHARS * 6 * 7 * 4];
    memset(tmp, 0, (size_t)tmp_w * 7u * 4u);
    char clipped[MAX_CHARS + 1];
    memcpy(clipped, text, (size_t)len);
    clipped[len] = '\0';
    bt_draw_text(tmp, (unsigned)tmp_w, 7u, 0, 0, clipped, 255, 255, 255);

    /* Pass 1: thick dark 3D drop shadow (down-right extrusion) + black outline */
    int ext = px_scale >= 3 ? 3 : 2;
    for (int gy = 0; gy < 7; ++gy) {
        for (int gx = 0; gx < tmp_w; ++gx) {
            if (tmp[((size_t)gy * (size_t)tmp_w + (size_t)gx) * 4u + 3u] == 0u) continue;
            int bx = x0 + gx * px_scale;
            int by = y0 + gy * px_scale;
            for (int oy = -1; oy <= px_scale + ext; ++oy) {
                int py = by + oy;
                if (py < 0 || py >= (int)BT_FB_H) continue;
                for (int ox = -1; ox <= px_scale + ext; ++ox) {
                    int px = bx + ox;
                    if (px < 0 || px >= (int)BT_FB_W) continue;
                    uint8_t *dst = fb + ((size_t)py * BT_FB_W + (size_t)px) * 4u;
                    dst[0] = 4u; dst[1] = 12u; dst[2] = 14u; dst[3] = 255u;
                }
            }
        }
    }

    /* Pass 2: Saturn bugtext-inspired 3D lime-gold vertical bevel + top-left specular highlight */
    int total_py = 7 * px_scale;
    for (int gy = 0; gy < 7; ++gy) {
        int top_open = 0;
        for (int gx = 0; gx < tmp_w; ++gx) {
            if (tmp[((size_t)gy * (size_t)tmp_w + (size_t)gx) * 4u + 3u] == 0u) continue;
            top_open = (gy == 0) || (tmp[((size_t)(gy - 1) * (size_t)tmp_w + (size_t)gx) * 4u + 3u] == 0u);
            int left_open = (gx == 0) || (tmp[((size_t)gy * (size_t)tmp_w + (size_t)(gx - 1)) * 4u + 3u] == 0u);
            int bx = x0 + gx * px_scale;
            int by = y0 + gy * px_scale;
            for (int oy = 0; oy < px_scale; ++oy) {
                int py = by + oy;
                if (py < 0 || py >= (int)BT_FB_H) continue;
                int vpos = gy * px_scale + oy;
                int r_i = 175 - (vpos * 135) / total_py;
                int g_i = 238 - (vpos * 88) / total_py;
                int b_i = 42  - (vpos * 30) / total_py;
                for (int ox = 0; ox < px_scale; ++ox) {
                    int px = bx + ox;
                    if (px < 0 || px >= (int)BT_FB_W) continue;
                    int cr = r_i, cg = g_i, cb = b_i;
                    if ((top_open && oy == 0) || (left_open && ox == 0)) {
                        cr += 58; cg += 22; cb += 44;
                    } else if (oy == px_scale - 1 && ox == px_scale - 1) {
                        cr -= 28; cg -= 26; cb -= 8;
                    }
                    if (cr < 0) cr = 0; else if (cr > 255) cr = 255;
                    if (cg < 0) cg = 0; else if (cg > 255) cg = 255;
                    if (cb < 0) cb = 0; else if (cb > 255) cb = 255;
                    if (dim) {
                        cr = (cr * 150) >> 8;
                        cg = (cg * 165) >> 8;
                        cb = (cb * 150) >> 8;
                    }
                    uint8_t *dst = fb + ((size_t)py * BT_FB_W + (size_t)px) * 4u;
                    dst[0] = (uint8_t)cr; dst[1] = (uint8_t)cg; dst[2] = (uint8_t)cb; dst[3] = 255u;
                }
            }
        }
    }
}

static void draw_bugtext_centered(bt_game *g, int cx, int baseline_y,
                                  const char *text, float scale, int dim) {
    if (!g || !text || !text[0]) return;
    const bt_sprite_pack *sp = NULL;
    for (int i = 0; i < g->actr_count; ++i) {
        if (g->actr_bank[i].valid && g->actr_bank[i].frame_count >= 60u &&
            strstr(g->actr_bank[i].name, "bugtext") != NULL) {
            sp = &g->actr_bank[i];
            break;
        }
    }
    if (!sp) {
        int px_sc = (scale >= 0.50f) ? 3 : ((scale >= 0.30f) ? 2 : 1);
        draw_bevel_text_centered(g->fb, cx, baseline_y, text, px_sc, dim);
        return;
    }

    /* Decode each glyph once and compute its tight opaque X bounds for Saturn-authentic kerning */
    typedef struct {
        uint8_t *rgba;
        int w, h;
        int min_x, max_x;
        int advance;
    } bt_glyph_tmp;

    bt_glyph_tmp glyphs[48];
    int ng = 0;
    int total_w = 0;
    int space_adv = (int)(16.0f * scale);
    if (space_adv < 5) space_adv = 5;
    int pad_adv = (int)(2.5f * scale);
    if (pad_adv < 1) pad_adv = 1;

    for (const char *p = text; *p && ng < 48; ++p) {
        bt_glyph_tmp *gl = &glyphs[ng++];
        memset(gl, 0, sizeof(*gl));
        unsigned char ch = (unsigned char)*p;
        if (ch == ' ') {
            gl->advance = space_adv;
            total_w += gl->advance;
            continue;
        }
        if (ch < 33u || (uint32_t)(ch - 33u) >= sp->frame_count) {
            gl->advance = space_adv;
            total_w += gl->advance;
            continue;
        }
        uint32_t fidx = (uint32_t)(ch - 33u);
        const bt_spr_frame_info *fi = &sp->frames[fidx];
        size_t cap = (size_t)fi->w * fi->h * 4u;
        if (fi->w == 0 || fi->h == 0 || cap == 0) {
            gl->advance = space_adv;
            total_w += gl->advance;
            continue;
        }
        gl->rgba = (uint8_t *)malloc(cap);
        if (!gl->rgba || bt_sprite_decode_frame(sp, fidx, gl->rgba, cap) != 0) {
            free(gl->rgba);
            gl->rgba = NULL;
            gl->advance = space_adv;
            total_w += gl->advance;
            continue;
        }
        gl->w = (int)fi->w;
        gl->h = (int)fi->h;
        gl->min_x = gl->w;
        gl->max_x = -1;
        for (int sy = 0; sy < gl->h; ++sy) {
            for (int sx = 0; sx < gl->w; ++sx) {
                if (gl->rgba[((size_t)sy * (size_t)gl->w + (size_t)sx) * 4u + 3u] != 0u) {
                    if (sx < gl->min_x) gl->min_x = sx;
                    if (sx > gl->max_x) gl->max_x = sx;
                }
            }
        }
        if (gl->max_x < gl->min_x) {
            gl->min_x = 0;
            gl->max_x = gl->w - 1;
        }
        int tight_w = gl->max_x - gl->min_x + 1;
        int dw = (int)((float)tight_w * scale + 0.5f);
        if (dw < 2) dw = 2;
        gl->advance = dw + pad_adv;
        total_w += gl->advance;
    }
    if (total_w > pad_adv) total_w -= pad_adv;

    int cur_x = cx - total_w / 2;
    for (int i = 0; i < ng; ++i) {
        const bt_glyph_tmp *gl = &glyphs[i];
        if (gl->rgba) {
            int tight_w = gl->max_x - gl->min_x + 1;
            int dw = (int)((float)tight_w * scale + 0.5f);
            int dh = (int)((float)gl->h * scale + 0.5f);
            if (dw < 1) dw = 1;
            if (dh < 1) dh = 1;
            int y0 = baseline_y - dh;
            for (int dy = 0; dy < dh; ++dy) {
                int py = y0 + dy;
                if (py < 0 || py >= (int)BT_FB_H) continue;
                int sy = (dy * gl->h) / dh;
                for (int dx = 0; dx < dw; ++dx) {
                    int px = cur_x + dx;
                    if (px < 0 || px >= (int)BT_FB_W) continue;
                    int sx = gl->min_x + (dx * tight_w) / dw;
                    const uint8_t *src = gl->rgba + ((size_t)sy * (size_t)gl->w + (size_t)sx) * 4u;
                    if (src[3] == 0u) continue;
                    uint8_t *dst = g->fb + ((size_t)py * BT_FB_W + (size_t)px) * 4u;
                    if (dim) {
                        dst[0] = (uint8_t)((src[0] * 175u) >> 8);
                        dst[1] = (uint8_t)((src[1] * 175u) >> 8);
                        dst[2] = (uint8_t)((src[2] * 175u) >> 8);
                    } else {
                        dst[0] = src[0];
                        dst[1] = src[1];
                        dst[2] = src[2];
                    }
                    dst[3] = 255u;
                }
            }
            free(gl->rgba);
        }
        cur_x += gl->advance;
    }
}

static void draw_cnumbers(bt_game *g, int x, int baseline_y, const char *digits, float scale) {
    if (!g || !digits || !digits[0]) return;
    const bt_sprite_pack *sp = bt_game_find_actor_sprite(g, 321u); /* cnumbers.spr */
    if (!sp || !sp->valid || sp->frame_count < 10u) {
        sp = find_sprite_by_name(g, "cnumbers");
    }
    if (!sp || !sp->valid || sp->frame_count < 10u) {
        int px_sc = (scale >= 0.70f) ? 2 : 1;
        int approx_w = (int)strlen(digits) * 6 * px_sc;
        draw_bevel_text_centered(g->fb, x + approx_w / 2, baseline_y, digits, px_sc, 0);
        return;
    }
    int cur_x = x;
    int step = (int)(17.0f * scale + 0.5f);
    if (step < 8) step = 8;
    for (const char *p = digits; *p; ++p) {
        if (*p == ' ') { cur_x += (step * 2) / 3; continue; }
        uint32_t fi = 0xFFFFFFFFu;
        if (*p >= '0' && *p <= '9') fi = (uint32_t)(*p - '0');
        else if (*p == ':' && sp->frame_count > 10u) fi = 10u;
        if (fi < sp->frame_count) {
            bt_sprite_blit(sp, fi, g->fb, BT_FB_W, BT_FB_H, cur_x + step / 2, baseline_y, scale, 0);
        }
        cur_x += step;
    }
}

static void render_stage_background(bt_game *g) {
    if (g->back.layer_count > 0) {
        if (g->mode == BT_MODE_TITLE) {
            bt_back_set bg_only;
            int li = (g->title_stage == 3 && g->back.layer_count >= 2) ? 1 : 0;
            bg_only.layers[0] = g->back.layers[li];
            bg_only.layer_count = 1;
            bt_back_render(&bg_only, g->fb, BT_FB_W, BT_FB_H, 0, 0);
            return;
        }
        int sx = 0;
        int sy = 0;
        if (g->mode == BT_MODE_PLAYING) {
            const bt_level_entry *lev = bt_level_get(g->current_level_id);
            if (lev && lev->kind == BT_KIND_WORLD_SEL) {
                int base_sx = (g->back.layers[0].width > BT_FB_W)
                              ? (int)((g->back.layers[0].width - BT_FB_W) / 2u)
                              : 0;
                sx = base_sx + (int)((g->px - g->spawn_x) * 0.25f);
                if (g->current_level_id == 41) sy = 34; /* Align HAUNTSEL cathedral spires with Saturn */
            } else {
                sx = (int)(g->px * 0.25f);
            }
        } else if (g->mode != BT_MODE_TITLE && g->mode != BT_MODE_LEGALS &&
                   g->mode != BT_MODE_LEVSCORE && g->mode != BT_MODE_COMPLETE &&
                   g->mode != BT_MODE_CONTINUE && g->mode != BT_MODE_GAMEOVER) {
            sx = (int)(g->total_frames / 3u);
        }
        if (g->mode == BT_MODE_CONTINUE && g->back.layer_count >= 2) {
            /* CONTINUE.BFF layer[1] is the radial blue spotlight backdrop; layer[0] is promo splash art */
            bt_back_set bg_only;
            bg_only.layers[0] = g->back.layers[1];
            bg_only.layer_count = 1;
            bt_back_render(&bg_only, g->fb, BT_FB_W, BT_FB_H, 0, 0);
            return;
        }
        bt_back_render(&g->back, g->fb, BT_FB_W, BT_FB_H, sx, sy);
    } else {
        fill_gradient(g->fb, 20, 32, 72, 10, 16, 36);
    }
}

void bt_game_render(bt_game *g) {
    if (!g) return;
    static const char *const k_heroes[3] = { "BUG", "MAGGOT DOG", "SUPERFLY" };

    if (g->mode == BT_MODE_FMV && g->avi.rgba) {
        /* bt_duck_avi_step already centers the decoded frame into avi.rgba at BT_FB_W x BT_FB_H */
        memcpy(g->fb, g->avi.rgba, sizeof(g->fb));
        return;
    }

    if ((g->mode == BT_MODE_LOADING || g->mode == BT_MODE_SLIDE) && g->prgb.valid) {
        memcpy(g->fb, g->prgb.rgba, sizeof(g->fb));
        if (g->show_hud) {
            const bt_level_entry *lev = bt_level_get(g->current_level_id);
            char buf[96];
            if (g->mode == BT_MODE_LOADING) {
                snprintf(buf, sizeof(buf), "STAGE: %s",
                         lev ? lev->display_name : "");
            } else {
                snprintf(buf, sizeof(buf), "%s  SLIDE %u/%u  (%s)",
                         lev ? lev->display_name : "",
                         (unsigned)(g->slide_index + 1u), (unsigned)g->slide_count, g->prgb.name);
            }
            bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 0, BT_FB_H - 16, BT_FB_W, 16, 0, 0, 0, 175);
            bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 8, BT_FB_H - 12, buf, 255, 240, 140);
        }
        return;
    }

    render_stage_background(g);

    if (g->mode == BT_MODE_LEGALS) {
        if (g->actr_count > 0) {
            uint32_t f = bt_sprite_seq_frame(&g->actr_bank[0], 0u, g->mode_timer);
            bt_sprite_blit(&g->actr_bank[0], f, g->fb, BT_FB_W, BT_FB_H, 160, 160, 1.0f, 0);
        }
        bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 18, 184, 284, 36, 0, 0, 0, 180);
        bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 34, 190, "BUG TOO! (USA) MK-81040 V1.000", 255, 230, 90);
        bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 34, 204, "PRESS START", 220, 220, 220);
        if (g->save_notice_timer > 0) {
            bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 52, 16, 216, 18, 8, 16, 36, 210);
            bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 86, 21, "SAVE GAME FILE CREATED", 130, 255, 160);
        }
        return;
    }

    if (g->mode == BT_MODE_TITLE) {
        if (g->save_notice_timer > 0) {
            bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 52, 12, 216, 18, 8, 16, 36, 210);
            bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 86, 17, "SAVE GAME FILE CREATED", 130, 255, 160);
        }
        if (g->title_stage == 3) {
            /* SELECT HERO: radial blue VDP2 background (logo cleared), 3 full-size heroes (Bug, Maggot Dog, SuperFly) */
            static const int k_slots[3]      = { 1, 2, 3 }; /* bugtitl, magtitl, suptitl */
            static const unsigned k_vis_ids[3] = { 0u, 1u, 2u };
            static const int k_hx[3]         = { 76, 160, 244 };
            draw_bugtext_centered(g, 160, 66, "SELECT HERO:", 0.56f, 0);
            for (int vi = 0; vi < 3; ++vi) {
                unsigned hid = k_vis_ids[vi];
                int sel = ((g->save.hero % 3u) == hid);
                if (g->actr_count >= 4 && g->actr_bank[k_slots[vi]].valid) {
                    const bt_sprite_pack *sp = &g->actr_bank[k_slots[vi]];
                    uint32_t f = bt_sprite_seq_frame(sp, 0u, sel ? g->total_frames : 0u);
                    int adj_y = 148;
                    if (f < sp->frame_count) {
                        adj_y = 148 + (int)sp->frames[f].hotspot_y - (int)sp->frames[f].h;
                    }
                    bt_sprite_blit(sp, f, g->fb, BT_FB_W, BT_FB_H, k_hx[vi], adj_y, 1.0f, 0);
                } else {
                    bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, k_hx[vi] - 24, 120, k_heroes[hid],
                                        sel ? 255 : 190, sel ? 255 : 205, sel ? 100 : 220);
                }
                if (g->player_count == 2 && g->hero_select_player == 1 && (g->p_hero[0] % 3u) == hid) {
                    draw_bugtext_centered(g, k_hx[vi], sel ? 196 : 178, "PLAYER 1", 0.30f, 1);
                }
                if (sel) {
                    const char *p_lbl = (g->player_count == 2 && g->hero_select_player == 1)
                                        ? "PLAYER 2" : "PLAYER 1";
                    draw_bugtext_centered(g, k_hx[vi], 178, p_lbl, 0.34f, 0);
                }
            }
            return;
        }

        /* Match Saturn TITLE.BFF layout (verified vs saturn_title_menu.png):
         * Maggot Dog on 'B', Bug in director chair (seq 1) on 'u', SuperFly on 'g'. */
        if (g->actr_count >= 4 && g->actr_bank[1].valid &&
            g->actr_bank[2].valid && g->actr_bank[3].valid) {
            unsigned sel_hero = g->save.hero % 3u;
            static const int k_slots[3] = { 2, 1, 3 }; /* magtitl, bugtitl, suptitl */
            static const int k_hx[3]    = { 72, 148, 220 };
            static const int k_hy[3]    = { 112, 96, 136 };
            for (int hi = 0; hi < 3; ++hi) {
                const bt_sprite_pack *sp = &g->actr_bank[k_slots[hi]];
                unsigned h_id = (hi == 0) ? 1u : ((hi == 1) ? 0u : 2u);
                uint32_t seq = (hi == 1 && sp->seq_count > 1u) ? 1u : 0u;
                uint32_t tick = (h_id == sel_hero) ? g->total_frames : 0u;
                uint32_t f = bt_sprite_seq_frame(sp, seq, tick);
                bt_sprite_blit(sp, f, g->fb, BT_FB_W, BT_FB_H, k_hx[hi], k_hy[hi], 1.0f, 0);
            }
        } else if (g->actr_count > 0 && g->actr_bank[0].valid) {
            uint32_t f = bt_sprite_seq_frame(&g->actr_bank[0], 0u, g->total_frames);
            bt_sprite_blit(&g->actr_bank[0], f, g->fb, BT_FB_W, BT_FB_H, 148, 96, 1.0f, 0);
        }
        if (g->title_stage == 0) {
            if ((g->total_frames % 32u) < 24u) {
                draw_bugtext_centered(g, 160, 214, "PRESS START", 0.40f, 0);
            }
        } else if (g->title_stage == 1) {
            static const char *const k_title_items[2] = { "START GAME", "OPTIONS" };
            for (int i = 0; i < 2; ++i) {
                int y = 204 + i * 24;
                int sel = (i == (g->title_cursor & 1));
                float sc = sel ? (0.44f + 0.02f * sinf((float)g->total_frames * 0.15f)) : 0.38f;
                draw_bugtext_centered(g, 160, y, k_title_items[i], sc, !sel);
            }
        } else if (g->title_stage == 2) {
            static const char *const k_p_items[2] = { "1 PLAYER", "2 PLAYERS" };
            for (int i = 0; i < 2; ++i) {
                int y = 204 + i * 24;
                int sel = (i == ((g->player_count == 2) ? 1 : 0));
                float sc = sel ? (0.44f + 0.02f * sinf((float)g->total_frames * 0.15f)) : 0.38f;
                draw_bugtext_centered(g, 160, y, k_p_items[i], sc, !sel);
            }
        }
        return;
    }

    if (g->mode == BT_MODE_WORLDSEL) {
        bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 22, 22, 276, 196, 8, 12, 26, 220);
        draw_bugtext_centered(g, 160, 42, "WORLD SELECT", 0.36f, 0);
        for (int w = 0; w < BT_WORLD_COUNT; ++w) {
            const bt_world_def *wd = bt_world_get(w);
            int y = 52 + w * 22;
            int sel = (w == g->world_cursor);
            if (sel) bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 28, y - 2, 264, 19, 30, 110, 200, 185);
            char row[96];
            const bt_level_entry *sl = bt_level_get(wd->stages[sel ? (g->stage_in_world_cursor & 3) : 0]);
            snprintf(row, sizeof(row), "%d. %-14s  [%s]", w + 1, wd->name, sl ? sl->display_name : "");
            bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 34, y + 3, row,
                                sel ? 255 : 200, sel ? 255 : 210, sel ? 110 : 225);
        }
        bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 30, 196, "UP/DOWN WORLD  LEFT/RIGHT STAGE  C BACK", 170, 230, 255);
        return;
    }

    if (g->mode == BT_MODE_OPTIONS) {
        bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 34, 24, 252, 192, 8, 12, 26, 225);
        draw_bugtext_centered(g, 160, 42, "OPTIONS", 0.40f, 0);
        char rows[9][48];
        snprintf(rows[0], sizeof(rows[0]), "MUSIC:        %s", g->music_on ? "ON" : "OFF");
        snprintf(rows[1], sizeof(rows[1]), "SFX:          %s", g->sfx_on ? "ON" : "OFF");
        snprintf(rows[2], sizeof(rows[2]), "AUDIO:        %s", g->stereo_on ? "STEREO" : "MONO");
        snprintf(rows[3], sizeof(rows[3]), "VOLUME:       %u / 15", g->volume);
        snprintf(rows[4], sizeof(rows[4]), "WORLD SELECT");
        snprintf(rows[5], sizeof(rows[5]), "CHEAT SCREEN");
        snprintf(rows[6], sizeof(rows[6]), "GALLERY");
        snprintf(rows[7], sizeof(rows[7]), "CREDITS");
        snprintf(rows[8], sizeof(rows[8]), "BACK");
        for (int i = 0; i < 9; ++i) {
            int y = 48 + i * 16;
            int sel = (i == g->options_cursor);
            if (sel) bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 44, y - 3, 232, 13, 35, 115, 210, 190);
            bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 52, y, rows[i], sel ? 255 : 210, 240, sel ? 120 : 230);
        }
        bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 34, 200, "UP/DOWN MOVE  L/R/A CHANGE  C BACK", 170, 230, 255);
        return;
    }

    if (g->mode == BT_MODE_CHEAT) {
        bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 18, 28, 284, 178, 8, 14, 30, 220);
        bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 104, 40, "CHEAT SCREEN", 255, 230, 70);
        const bt_level_entry *cl = bt_level_get(g->cheat_level_id);
        char rows[5][64];
        snprintf(rows[0], sizeof(rows[0]), "LEVEL: %d - %s", g->cheat_level_id, cl ? cl->bff_name : "?");
        snprintf(rows[1], sizeof(rows[1]), "HERO: %s", k_heroes[g->save.hero % 3u]);
        snprintf(rows[2], sizeof(rows[2]), "SOUND TEST: %d (A/B PLAY)", g->cheat_sound_id);
        snprintf(rows[3], sizeof(rows[3]), "MUSIC TEST: TRACK %02d (A/B)", g->cheat_music_id);
        snprintf(rows[4], sizeof(rows[4]), "FLY CHEAT: %s", g->fly_cheat ? "ON" : "OFF");
        for (int i = 0; i < 5; ++i) {
            int y = 68 + i * 20;
            int sel = (i == g->cheat_cursor);
            if (sel) {
                bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 26, y - 3, 268, 15, 45, 120, 210, 190);
                bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 30, y, ">", 255, 255, 80);
            }
            bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 42, y, rows[i], sel ? 255 : 220, 240, sel ? 120 : 230);
        }
        bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 26, 182, "START=LAUNCH LEVEL  L/R=+-10  C=TITLE", 170, 230, 255);
        return;
    }

    if (g->mode == BT_MODE_LEVSCORE) {
        /* Saturn LEVSCORE.BFF: radial blue VDP2 backdrop + bugtext.spr 3D green typography + bugship1.spr */
        if (g->hero_spr.valid) {
            uint32_t seq = (g->hero_spr.seq_count > 1u) ? 1u : 0u;
            uint32_t hf = bt_sprite_seq_frame(&g->hero_spr, seq, g->mode_timer);
            bt_sprite_blit(&g->hero_spr, hf, g->fb, BT_FB_W, BT_FB_H, 256, 214, 0.95f, 0);
        }
        const bt_sprite_pack *pts_sp = bt_game_find_actor_sprite(g, 174u);
        if (!pts_sp) pts_sp = find_sprite_by_name(g, "points");
        if (pts_sp && pts_sp->valid) {
            uint32_t pf = bt_sprite_seq_frame(pts_sp, (pts_sp->seq_count > 2u) ? 2u : 0u, g->mode_timer);
            bt_sprite_blit(pts_sp, pf, g->fb, BT_FB_W, BT_FB_H, 60, 198, 0.95f, 0);
        }
        draw_bugtext_centered(g, 160, 48, "STAGE CLEAR!", 0.52f, 0);
        char buf[64];
        if (g->coin_count > 0) {
            snprintf(buf, sizeof(buf), "COINS: %d/%d", g->coins_collected, g->coin_count);
        } else {
            snprintf(buf, sizeof(buf), "COINS: %d", g->coins_collected);
        }
        draw_bugtext_centered(g, 132, 88, buf, 0.34f, 0);
        snprintf(buf, sizeof(buf), "ENEMIES: %d", g->enemies_defeated);
        draw_bugtext_centered(g, 132, 118, buf, 0.34f, 0);
        snprintf(buf, sizeof(buf), "SCORE: %u", g->save.score);
        draw_bugtext_centered(g, 132, 150, buf, 0.36f, 0);
        if ((g->total_frames % 40u) < 30u) {
            draw_bugtext_centered(g, 122, 206, "PRESS START", 0.30f, 1);
        }
        return;
    }

    if (g->mode == BT_MODE_COMPLETE) {
        /* Saturn-style radial dark-blue spotlight backdrop + 3D green-gold beveled typography */
        for (unsigned py = 0; py < BT_FB_H; ++py) {
            int dy = (int)py - (int)(BT_FB_H / 2u);
            for (unsigned px = 0; px < BT_FB_W; ++px) {
                int dx = (int)px - (int)(BT_FB_W / 2u);
                int d2 = (dx * dx * 3) / 4 + dy * dy;
                int glow = 205 - (d2 * 205) / 23500;
                if (glow < 0) glow = 0;
                uint8_t *p = g->fb + ((size_t)py * BT_FB_W + px) * 4u;
                p[0] = (uint8_t)((glow * 6) / 205);
                p[1] = (uint8_t)((glow * 18) / 205);
                p[2] = (uint8_t)((glow * 205) / 205);
                p[3] = 255u;
            }
        }
        draw_bugtext_centered(g, 160, 56, "CONGRATULATIONS!", 0.52f, 0);
        draw_bugtext_centered(g, 160, 88, "BUG TOO! CLEAR!", 0.42f, 0);
        char buf[64];
        snprintf(buf, sizeof(buf), "FINAL SCORE: %u", g->save.score);
        draw_bugtext_centered(g, 160, 134, buf, 0.36f, 0);
        snprintf(buf, sizeof(buf), "COINS: %u", g->save.coins);
        draw_bugtext_centered(g, 160, 164, buf, 0.36f, 0);
        if ((g->total_frames % 40u) < 30u) {
            draw_bugtext_centered(g, 160, 212, "PRESS START", 0.34f, 1);
        }
        return;
    }

    if (g->mode == BT_MODE_CONTINUE) {
        /* Saturn CONTINUE.BFF: radial blue VDP2 layer + producer.spr + yesno.spr + cnumbers.spr + continue.spr */
        const bt_sprite_pack *prod_sp = find_sprite_by_name(g, "producer");
        const bt_sprite_pack *yn_sp   = find_sprite_by_name(g, "yesno");
        const bt_sprite_pack *clap_sp = bt_game_find_actor_sprite(g, 43u);
        if (!clap_sp) clap_sp = find_sprite_by_name(g, "continue");

        if (prod_sp && prod_sp->valid) {
            uint32_t pf = bt_sprite_seq_frame(prod_sp, 0u, g->mode_timer);
            draw_sprite_unclamped(prod_sp, pf, g->fb, BT_FB_W, BT_FB_H, 160, 174, 0.76f, 0, 0);
        }
        if (clap_sp && clap_sp->valid) {
            uint32_t cf = bt_sprite_seq_frame(clap_sp, 0u, g->mode_timer);
            bt_sprite_blit(clap_sp, cf, g->fb, BT_FB_W, BT_FB_H, 44, 58, 0.95f, 0);
        }

        int cd_num = 9 - (int)(g->mode_timer / 60u);
        if (cd_num < 0) cd_num = 0;
        char cdbuf[16];
        snprintf(cdbuf, sizeof(cdbuf), "%d", cd_num);

        if (yn_sp && yn_sp->valid && yn_sp->frame_count >= 3u) {
            /* yesno.spr f[2]="CONTINUE?", f[0]="YES", f[1]="NO" */
            draw_sprite_unclamped(yn_sp, 2u, g->fb, BT_FB_W, BT_FB_H, 146, 188, 1.0f, 0, 0);
            int sel_yes = (g->continue_cursor == 0);
            float sc_yes = sel_yes ? (0.88f + 0.04f * sinf((float)g->total_frames * 0.18f)) : 0.72f;
            float sc_no  = !sel_yes ? (0.88f + 0.04f * sinf((float)g->total_frames * 0.18f)) : 0.72f;
            draw_sprite_unclamped(yn_sp, 0u, g->fb, BT_FB_W, BT_FB_H, 106, 228, sc_yes, 0, !sel_yes);
            draw_sprite_unclamped(yn_sp, 1u, g->fb, BT_FB_W, BT_FB_H, 214, 228, sc_no,  0, sel_yes);
        } else {
            draw_bugtext_centered(g, 146, 188, "CONTINUE?", 0.42f, 0);
            draw_bugtext_centered(g, 106, 226, "YES", (g->continue_cursor == 0) ? 0.50f : 0.38f, g->continue_cursor != 0);
            draw_bugtext_centered(g, 214, 226, "NO",  (g->continue_cursor == 1) ? 0.50f : 0.38f, g->continue_cursor != 1);
        }
        draw_cnumbers(g, 232, 190, cdbuf, 1.15f);
        return;
    }

    if (g->mode == BT_MODE_GAMEOVER) {
        /* Saturn GAMEOVER.BFF: pitch-black screen + full-width bugass.spr (320x174) + two-word theend.spr ("THE" + "END") */
        fill_gradient(g->fb, 0, 0, 0, 0, 0, 0);
        const bt_sprite_pack *bug_sp = find_sprite_by_name(g, "bugass");
        const bt_sprite_pack *end_sp = find_sprite_by_name(g, "theend");
        for (int ai = 0; ai < g->actr_count; ++ai) {
            if (!g->actr_bank[ai].valid) continue;
            if (!end_sp && strstr(g->actr_bank[ai].name, "theend") != NULL) end_sp = &g->actr_bank[ai];
            else if (!bug_sp && &g->actr_bank[ai] != end_sp) bug_sp = &g->actr_bank[ai];
        }
        if (bug_sp && bug_sp->valid) {
            uint32_t bf = bt_sprite_seq_frame(bug_sp, 0u, g->mode_timer);
            /* bugass.spr frames are 320x174 (>256 clamp in bt_sprite_blit_z), hotspot=(160,87) */
            draw_sprite_unclamped(bug_sp, bf, g->fb, BT_FB_W, BT_FB_H, 160, 153, 1.0f, 0, 0);
        }
        if (end_sp && end_sp->valid) {
            if (end_sp->frame_count >= 2u) {
                /* f[0] = "THE" (128x48), f[1] = "END" (112x47) */
                draw_sprite_unclamped(end_sp, 0u, g->fb, BT_FB_W, BT_FB_H, 92,  48, 0.92f, 0, 0);
                draw_sprite_unclamped(end_sp, 1u, g->fb, BT_FB_W, BT_FB_H, 224, 48, 0.92f, 0, 0);
            } else {
                uint32_t ef = bt_sprite_seq_frame(end_sp, 0u, g->mode_timer);
                draw_sprite_unclamped(end_sp, ef, g->fb, BT_FB_W, BT_FB_H, 160, 48, 1.0f, 0, 0);
            }
        } else {
            draw_bugtext_centered(g, 160, 48, "THE END", 0.56f, 0);
        }
        return;
    }

    /* BT_MODE_PLAYING: smooth camera follow + wall avoidance + Z-buffer BMAP + .3DD + APC actors + Hero */
    float target_cx = g->px + sinf(g->cam_yaw) * 230.0f;
    float cam_ref_y = g->py;
    if (!g->on_ground && g->py < g->last_ground_y - 24.0f) {
        cam_ref_y = g->last_ground_y - 24.0f;
    }
    float target_cy = cam_ref_y + 78.0f;
    if (g->bmap.valid && target_cy < (float)g->bmap.min_y + 48.0f) {
        target_cy = (float)g->bmap.min_y + 48.0f;
    }
    float target_cz = g->pz - cosf(g->cam_yaw) * 230.0f;
    if (!g->cam_init) {
        g->cam_x = target_cx;
        g->cam_y = target_cy;
        g->cam_z = target_cz;
        g->cam_init = 1;
    } else {
        g->cam_x += (target_cx - g->cam_x) * 0.25f;
        g->cam_y += (target_cy - g->cam_y) * 0.20f;
        g->cam_z += (target_cz - g->cam_z) * 0.25f;
    }

    bt_bmap_camera cam;
    cam.yaw = g->cam_yaw;
    cam.pitch = -0.14f;
    cam.fov = 220.0f;
    cam.wireframe = g->wireframe;
    cam.cam_x = g->cam_x;
    cam.cam_y = g->cam_y;
    cam.cam_z = g->cam_z;

    /* Ensure camera avoids solid walls/ceilings without sudden zoom-ins on floor seams or props */
    if (g->bmap.valid) {
        float hx = g->px;
        float hy = g->py + 40.0f;
        float hz = g->pz;
        float hit_t = 1.0f;
        if (bt_bmap_raycast_walls(&g->bmap, hx, hy, hz, cam.cam_x, cam.cam_y, cam.cam_z, &hit_t) &&
            hit_t < 0.98f) {
            float pull = hit_t * 0.90f;
            if (pull < 0.72f) pull = 0.72f;
            cam.cam_x = hx + (cam.cam_x - hx) * pull;
            cam.cam_y = hy + (cam.cam_y - hy) * pull;
            cam.cam_z = hz + (cam.cam_z - hz) * pull;
        }
        float ceil_t = 1.0f;
        if (bt_bmap_raycast_walls(&g->bmap, cam.cam_x, hy, cam.cam_z, cam.cam_x, cam.cam_y + 18.0f, cam.cam_z, &ceil_t)) {
            float max_cy = hy + ((cam.cam_y + 18.0f) - hy) * ceil_t - 18.0f;
            if (max_cy < hy + 16.0f) max_cy = hy + 16.0f;
            if (cam.cam_y > max_cy) cam.cam_y = max_cy;
        }
    }

    for (size_t i = 0; i < BT_FB_W * BT_FB_H; ++i) g->zbuf[i] = 1e9f;
    if (g->bmap.valid) {
        bt_bmap_render_z(&g->bmap, &cam, g->fb, g->zbuf, BT_FB_W, BT_FB_H);
    }

    /* Render real .3DD platforms/objects sharing the Z-buffer, skipping props clipping the camera */
    for (int i = 0; i < g->prop_3dd_count; ++i) {
        const bt_prop_3dd *P = &g->props_3dd[i];
        if (P->model_idx < 0 || P->model_idx >= g->model_3dd_count) continue;
        float dx = P->x - cam.cam_x;
        float dz = P->z - cam.cam_z;
        if (dx * dx + dz * dz > 1400.0f * 1400.0f) continue;
        float psx, psy, pdepth;
        if (bt_bmap_project(&cam, BT_FB_W, BT_FB_H, P->x, P->y, P->z, &psx, &psy, &pdepth) &&
            pdepth < 85.0f) {
            continue;
        }
        bt_model_3dd_render_z(&g->model_bank[P->model_idx], &g->bmap, &cam,
                              P->x, P->y, P->z, g->fb, g->zbuf, BT_FB_W, BT_FB_H);
    }

    float sx, sy, depth;

    for (int i = 0; i < g->stage_prop_count; ++i) {
        const bt_stage_prop *SP = &g->stage_props[i];
        if (bt_bmap_project(&cam, BT_FB_W, BT_FB_H, SP->x, SP->y, SP->z, &sx, &sy, &depth) &&
            depth < 1100.0f) {
            const bt_sprite_pack *psp = bt_game_find_actor_sprite(g, SP->actor_id);
            if (psp) {
                uint32_t sq = 0u;
                if (SP->vm_idx >= 0 && SP->vm_idx < g->ai_world.actor_count && psp->seq_count > 0u) {
                    sq = (uint32_t)g->ai_world.actors[SP->vm_idx].seq_id % psp->seq_count;
                }
                uint32_t fr = bt_sprite_seq_frame(psp, sq, g->total_frames);
                float pscale = (SP->actor_id == 84u) ? (240.0f / depth) : (180.0f / depth);
                float prop_depth = (SP->actor_id == 84u) ? (depth - 48.0f) : depth;
                if (prop_depth < 16.0f) prop_depth = 16.0f;
                bt_sprite_blit_z(psp, fr, g->fb, g->zbuf, BT_FB_W, BT_FB_H,
                                 (int)sx, (int)sy, prop_depth, pscale, 0);
                if (SP->actor_id == 84u) {
                    const bt_sprite_pack *jaw = bt_game_find_actor_sprite(g, 182u);
                    if (jaw) {
                        uint32_t jfr = bt_sprite_seq_frame(jaw, 0u, g->total_frames);
                        bt_sprite_blit_z(jaw, jfr, g->fb, g->zbuf, BT_FB_W, BT_FB_H,
                                         (int)sx, (int)sy + (int)(26.0f * pscale),
                                         prop_depth, pscale, 0);
                    }
                }
            }
        }
    }

    for (int i = 0; i < g->coin_count; ++i) {
        if (g->coins[i].collected) continue;
        float bob = sinf((float)g->total_frames * 0.12f + (float)i) * 5.0f;
        if (bt_bmap_project(&cam, BT_FB_W, BT_FB_H, g->coins[i].x, g->coins[i].y + bob, g->coins[i].z,
                            &sx, &sy, &depth) && depth < 1100.0f) {
            const bt_sprite_pack *csp = bt_game_find_actor_sprite(g, g->coins[i].actor_id);
            if (csp) {
                uint32_t fr = bt_sprite_seq_frame(csp, 0u, g->total_frames + (uint32_t)i * 3u);
                bt_sprite_blit_z(csp, fr, g->fb, g->zbuf, BT_FB_W, BT_FB_H,
                                 (int)sx, (int)sy, depth, 160.0f / depth, 0);
            }
        }
    }

    for (int i = 0; i < g->enemy_count; ++i) {
        const bt_enemy *E = &g->enemies[i];
        if (!E->alive) continue;
        if (bt_bmap_project(&cam, BT_FB_W, BT_FB_H, E->x, E->y, E->z, &sx, &sy, &depth) &&
            depth < 1200.0f) {
            float sc = (E->is_boss ? 260.0f : 190.0f) / depth;
            if (E->hurt_timer == 0 || (E->hurt_timer & 2) == 0) {
                const bt_sprite_pack *esp = bt_game_find_actor_sprite(g, E->actor_id);
                if (esp) {
                    uint32_t sq = 0u;
                    int eflip = (E->vx < 0.0f);
                    if (E->vm_idx >= 0 && E->vm_idx < g->ai_world.actor_count) {
                        const bt_ai_actor *EA = &g->ai_world.actors[E->vm_idx];
                        if (esp->seq_count > 0u) sq = (uint32_t)EA->seq_id % esp->seq_count;
                        if (EA->vx != 0) eflip = (EA->vx < 0);
                    }
                    uint32_t fr = bt_sprite_seq_frame(esp, sq, g->total_frames + (uint32_t)i * 7u);
                    bt_sprite_blit_z(esp, fr, g->fb, g->zbuf, BT_FB_W, BT_FB_H,
                                     (int)sx, (int)sy, depth, sc, eflip);
                } else {
                    int emidx = -1;
                    const bt_model_3dd *em = bt_game_find_3dd_model(g, E->actor_id, &emidx);
                    if (em) {
                        bt_model_3dd_render_z(em, &g->bmap, &cam, E->x, E->y, E->z,
                                              g->fb, g->zbuf, BT_FB_W, BT_FB_H);
                    }
                }
            }
            if (E->is_boss) {
                int bw = E->hp * 8;
                if (bw < 0) bw = 0;
                if (bw > 40) bw = 40;
                bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, (int)sx - 21, (int)sy - 49, 42, 7, 10, 12, 22, 210);
                if (bw > 0) {
                    bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, (int)sx - 20, (int)sy - 48, bw, 5, 255, 70, 70, 245);
                }
            }
        }
    }

    if (bt_bmap_project(&cam, BT_FB_W, BT_FB_H, g->px, g->py, g->pz, &sx, &sy, &depth)) {
        int sh_ok = 0;
        float sh_y = query_world_floor_y(g, g->px, g->pz, g->py + 12.0f, &sh_ok);
        float sh_sx, sh_sy, sh_d;
        if (sh_ok && bt_bmap_project(&cam, BT_FB_W, BT_FB_H, g->px, sh_y, g->pz, &sh_sx, &sh_sy, &sh_d)) {
            int sw = (int)(3600.0f / sh_d);
            if (sw < 8) sw = 8;
            if (sw > 24) sw = 24;
            int sh = sw / 3;
            if (sh < 3) sh = 3;
            /* Soft Saturn VDP1 half-transparent oval drop shadow */
            for (int oy = -sh; oy <= sh; ++oy) {
                int py = (int)sh_sy + oy;
                if (py < 0 || py >= (int)BT_FB_H) continue;
                float ny = (float)oy / (float)sh;
                int rx = (int)((float)(sw / 2) * sqrtf(1.0f - ny * ny));
                if (rx < 1) continue;
                bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, (int)sh_sx - rx, py, rx * 2, 1, 0, 0, 0, 115);
            }
        }
        float sc = 220.0f / depth;
        if (g->crush_timer > 0 || g->invuln_timer == 0 || (g->invuln_timer & 2) == 0) {
            const bt_sprite_pack *hsp = current_hero_pack(g);
            if (hsp && hsp->valid) {
                uint32_t fr = current_hero_frame(g);
                bt_sprite_blit_z(hsp, fr, g->fb, g->zbuf, BT_FB_W, BT_FB_H,
                                 (int)sx, (int)sy, depth, sc, g->flip_x);
            }
        }
        if (g->crush_timer > 0) {
            bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 108, 106, 104, 20, 12, 16, 28, 185);
            bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 126, 112, "BUG CRUSH!", 255, 210, 75);
        }
    }

    const bt_sprite_pack *spit_sp = bt_game_find_actor_sprite(g, 95u); /* spit.spr */
    for (int si = 0; si < BT_MAX_SPITS; ++si) {
        if (!g->spits[si].active) continue;
        if (bt_bmap_project(&cam, BT_FB_W, BT_FB_H, g->spits[si].x, g->spits[si].y, g->spits[si].z,
                            &sx, &sy, &depth) && depth < 1100.0f) {
            if (spit_sp && spit_sp->valid) {
                uint32_t sfr = (g->total_frames / 3u) % (spit_sp->frame_count >= 4u ? 4u : spit_sp->frame_count);
                bt_sprite_blit_z(spit_sp, sfr, g->fb, g->zbuf, BT_FB_W, BT_FB_H,
                                 (int)sx, (int)sy, depth, 190.0f / depth, g->spits[si].vx < 0.0f);
            } else {
                int r = (int)(900.0f / depth);
                if (r < 3) r = 3;
                if (r > 9) r = 9;
                bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, (int)sx - r, (int)sy - r, r * 2, r * 2, 130, 255, 80, 245);
            }
        }
    }

    for (int vi = 0; vi < BT_MAX_VFX; ++vi) {
        if (g->vfx[vi].timer <= 0 || g->vfx[vi].max_timer <= 0) continue;
        if (bt_bmap_project(&cam, BT_FB_W, BT_FB_H, g->vfx[vi].x, g->vfx[vi].y, g->vfx[vi].z,
                            &sx, &sy, &depth) && depth < 1100.0f) {
            const bt_sprite_pack *vsp = bt_game_find_actor_sprite(g, g->vfx[vi].actor_id);
            if (vsp && vsp->valid && vsp->frame_count > 0u) {
                int elapsed = g->vfx[vi].max_timer - g->vfx[vi].timer;
                uint32_t vf;
                if (g->vfx[vi].actor_id == 174u && vsp->seq_count > 0u) {
                    vf = bt_sprite_seq_frame(vsp, g->vfx[vi].seq_idx % vsp->seq_count, (uint32_t)elapsed);
                } else {
                    vf = (uint32_t)((elapsed * (int)vsp->frame_count) / g->vfx[vi].max_timer);
                }
                if (vf >= vsp->frame_count) vf = vsp->frame_count - 1u;
                bt_sprite_blit_z(vsp, vf, g->fb, g->zbuf, BT_FB_W, BT_FB_H,
                                 (int)sx, (int)sy, depth - 8.0f, 200.0f / depth, 0);
            }
        }
    }

    const bt_level_entry *cur_lev = bt_level_get(g->current_level_id);
    if (cur_lev && cur_lev->kind == BT_KIND_WORLD_SEL && !g->paused) {
        unsigned scene_num = 0u;
        if (find_nearby_hub_marker(g, cur_lev, NULL, &scene_num)) {
            char hub_msg[32];
            snprintf(hub_msg, sizeof(hub_msg), "SCENE %u: A/C TO ENTER", scene_num);
            bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 86, BT_FB_H - 24, 148, 16, 8, 12, 24, 160);
            bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 98, BT_FB_H - 20, hub_msg, 255, 240, 120);
        }
    }

    if (g->show_hud && !g->paused && (!cur_lev || cur_lev->kind != BT_KIND_WORLD_SEL)) {
        /* Saturn layout: Bug Juice glass jar (health.spr aid=179) + 3D blue lives digit (cnumbers.spr aid=321)
         * at bottom-left, hero collectible icon + 3D blue coins/score digits at bottom-right. */
        const bt_sprite_pack *jar_sp = bt_game_find_actor_sprite(g, 179u); /* health.spr */
        if (jar_sp && jar_sp->valid) {
            int max_fill = 25;
            int hp_clamped = g->hp < 0 ? 0 : (g->hp > 3 ? 3 : g->hp);
            int fill_h = (hp_clamped * max_fill) / 3;
            if (fill_h > 0) {
                uint8_t lr = (g->hp <= 1) ? 235u : 55u;
                uint8_t lg = (g->hp <= 1) ? 55u  : 215u;
                uint8_t lb = (g->hp <= 1) ? 45u  : 68u;
                bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 17, BT_FB_H - 6 - fill_h, 17, fill_h, lr, lg, lb, 235);
                bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 18, BT_FB_H - 6 - fill_h, 15, 2,
                                   (g->hp <= 1) ? 255u : 155u, (g->hp <= 1) ? 140u : 255u, 140u, 245);
            }
            bt_sprite_blit(jar_sp, 0u, g->fb, BT_FB_W, BT_FB_H, 25, BT_FB_H - 6, 0.85f, 0);
        } else {
            bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 13, BT_FB_H - 25, 10, 14, 24, 34, 50, 230);
            int fill_h = (g->hp > 0) ? ((g->hp >= 3) ? 12 : g->hp * 4) : 0;
            if (fill_h > 0) {
                bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 14, BT_FB_H - 12 - fill_h, 8, fill_h, 90, 245, 110, 245);
            }
        }
        char lives_num[16];
        snprintf(lives_num, sizeof(lives_num), "%u", g->save.lives);
        if (g->player_count == 2) {
            char plbl[8];
            snprintf(plbl, sizeof(plbl), "P%d", (g->active_player & 1) + 1);
            bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 46, BT_FB_H - 34, plbl, 220, 255, 110);
        }
        draw_cnumbers(g, 44, BT_FB_H - 7, lives_num, 0.85f);

        const bt_sprite_pack *col_sp = bt_game_find_actor_sprite(g, 30u); /* crystal/bone/mrrbal2 */
        if (!col_sp) col_sp = bt_game_find_actor_sprite(g, 29u); /* coin.spr */
        if (!col_sp) col_sp = bt_game_find_actor_sprite(g, 38u); /* heart.spr */
        if (col_sp && col_sp->valid) {
            uint32_t cf = bt_sprite_seq_frame(col_sp, 0u, g->total_frames);
            bt_sprite_blit(col_sp, cf, g->fb, BT_FB_W, BT_FB_H, BT_FB_W - 110, BT_FB_H - 10, 0.55f, 0);
        }
        char right_num[32];
        snprintf(right_num, sizeof(right_num), "%02d %06u", g->coins_collected, g->save.score);
        draw_cnumbers(g, BT_FB_W - 96, BT_FB_H - 8, right_num, 0.62f);
    }
    if (g->turn_banner_timer > 0 && g->player_count == 2 && !g->paused) {
        char tb[32];
        snprintf(tb, sizeof(tb), "PLAYER %d READY!", (g->active_player & 1) + 1);
        bt_draw_rect_alpha(g->fb, BT_FB_W, BT_FB_H, 96, 18, 128, 18, 8, 14, 30, 195);
        bt_draw_text_shadow(g->fb, BT_FB_W, BT_FB_H, 114, 23, tb, 140, 255, 130);
    }
    if (g->paused) {
        /* Saturn pause overlay (verified vs saturn_pause.png): clean slime "Pause" (pause.spr aid=149) centered
         * over live 3D scene with no dark translucent bar; show subtle menu item only if user navigates cursor. */
        const bt_sprite_pack *pause_sp = bt_game_find_actor_sprite(g, 149u);
        if (!pause_sp) pause_sp = find_sprite_by_name(g, "pause");
        if (pause_sp && pause_sp->valid && pause_sp->frame_count > 0u) {
            /* Settle on the full "Pause" slime frame (last frame of seq 0) instead of looping splat droplets */
            uint32_t pf = pause_sp->frame_count - 1u;
            bt_sprite_blit(pause_sp, pf, g->fb, BT_FB_W, BT_FB_H, BT_FB_W / 2, 114, 1.0f, 0);
        } else {
            draw_bugtext_centered(g, BT_FB_W / 2, 122, "PAUSE", 0.56f, 0);
        }
        if (g->pause_cursor != 0) {
            static const char *const k_pause_items[4] = {
                "RESUME", "OPTIONS", "RESTART", "TITLE"
            };
            draw_bugtext_centered(g, BT_FB_W / 2, BT_FB_H - 18, k_pause_items[g->pause_cursor & 3], 0.34f, 0);
        }
    }
}
