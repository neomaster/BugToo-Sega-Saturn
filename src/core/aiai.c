#include "aiai.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static int ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nl = strlen(needle);
    for (size_t i = 0; hay[i]; ++i) {
        size_t j = 0;
        while (j < nl && hay[i + j] &&
               toupper((unsigned char)hay[i + j]) == toupper((unsigned char)needle[j])) {
            ++j;
        }
        if (j == nl) return 1;
    }
    return 0;
}

bt_ai_role bt_aiai_classify_name(const char *script_name, const char *actor_name) {
    const char *a = script_name ? script_name : "";
    const char *b = actor_name ? actor_name : "";

    if (ci_contains(a, "BUG.OUT") || ci_contains(a, "MAGGOT") || ci_contains(a, "SUPER"))
        return BT_AI_HERO;
    if (ci_contains(a, "CRYSTAL") || ci_contains(b, "CRYSTAL"))
        return BT_AI_CRYSTAL;
    if (ci_contains(a, "COIN") || ci_contains(b, "COIN"))
        return BT_AI_COIN;
    if (ci_contains(a, "HEART") || ci_contains(b, "HEART"))
        return BT_AI_HEART;
    if (ci_contains(a, "BJ.OUT") || ci_contains(b, "BUGJ"))
        return BT_AI_BUGJUICE;
    if (ci_contains(a, "SPRNG") || ci_contains(a, "SPRING") || ci_contains(b, "SPRING"))
        return BT_AI_SPRING;
    if (ci_contains(a, "CHECK") || ci_contains(b, "CHECK"))
        return BT_AI_CHECKPOINT;
    if (ci_contains(a, "BUGSTOP") || ci_contains(b, "BUGSTOP"))
        return BT_AI_GOAL;
    if (ci_contains(a, "SWITCH") || ci_contains(b, "SWITCH"))
        return BT_AI_SWITCH;
    if (ci_contains(a, "PF") || ci_contains(a, "PLAT") || ci_contains(a, "FLOOR") || ci_contains(a, "BLOCK"))
        return BT_AI_PLATFORM_3D;
    if (ci_contains(a, "DART") || ci_contains(a, "SAW") || ci_contains(a, "SPIKE"))
        return BT_AI_HAZARD;
    if (ci_contains(a, "PAUSE") || ci_contains(a, "HEALTH") || ci_contains(a, "POINTS") ||
        ci_contains(a, "DEATH") || ci_contains(a, "SHADOW") || ci_contains(a, "PLAYER") ||
        ci_contains(a, "POOF") || ci_contains(a, "SPARKLE") || ci_contains(a, "CLAP") ||
        ci_contains(a, "SPIT") || ci_contains(a, "EXP") || ci_contains(a, "MDUST") ||
        ci_contains(a, "CNUMB") || ci_contains(a, "CAMERA") || ci_contains(a, "NULL"))
        return BT_AI_UI;
    return BT_AI_ENEMY;
}

int bt_aiai_load(const bt_bff_chunk *aiai_chunk, bt_aiai_bank *out) {
    if (!aiai_chunk || !out || aiai_chunk->count == 0) return -1;
    memset(out, 0, sizeof(*out));

    const uint8_t *item = aiai_chunk->items[0];
    size_t item_sz = aiai_chunk->sizes[0];
    if (!item || item_sz <= 0x18u) return -1;

    uint32_t payload_sz = rd_be32(item + 0);
    memcpy(out->aib_name, item + 12, 12);
    out->aib_name[12] = '\0';
    if (payload_sz < 20u || 0x18u + payload_sz > item_sz) return -1;

    const uint8_t *sub = item + 0x18u;
    uint32_t first_off = rd_be32(sub + 12u);
    if (first_off < 20u || first_off > payload_sz) return -1;

    for (uint32_t o = 0; o + 20u <= first_off && out->script_count < BT_AIAI_MAX_SCRIPTS; o += 20u) {
        if (sub[o] == '\0' || memcmp(sub + o, "EOAI", 4) == 0) break;

        uint32_t soff = rd_be32(sub + o + 12u);
        uint32_t ssz  = rd_be32(sub + o + 16u);
        if (soff >= payload_sz || (size_t)soff + ssz > payload_sz) continue;

        bt_ai_script *S = &out->scripts[out->script_count++];
        memset(S, 0, sizeof(*S));
        memcpy(S->filename, sub + o, 12);
        S->filename[12] = '\0';
        S->bytecode = sub + soff;
        S->bytecode_size = ssz;

        if (ssz >= 0x48u && memcmp(S->bytecode, "-AICODE-", 8) == 0) {
            S->has_aicode = 1;
            S->actor_id = rd_be32(S->bytecode + 8u);
            size_t n = 0;
            while (n < sizeof(S->actor_name) - 1u && 12u + n < ssz && S->bytecode[12u + n] != '\0') {
                S->actor_name[n] = (char)S->bytecode[12u + n];
                ++n;
            }
            S->actor_name[n] = '\0';
            for (int e = 0; e < 10; ++e) {
                S->event_offsets[e] = rd_be32(S->bytecode + 0x20u + (size_t)e * 4u);
            }
        }
        S->role = bt_aiai_classify_name(S->filename, S->actor_name);
    }

    return (out->script_count > 0) ? 0 : -1;
}

const bt_ai_script *bt_aiai_find_by_actor_id(const bt_aiai_bank *bank, uint32_t actor_id) {
    if (!bank) return NULL;
    for (int i = 0; i < bank->script_count; ++i) {
        if (bank->scripts[i].has_aicode && bank->scripts[i].actor_id == actor_id) {
            return &bank->scripts[i];
        }
    }
    return NULL;
}

/* --- Native -AICODE- Bytecode VM (0.BIN 0x0601A334 + 0x060467B4) --- */

static uint32_t vm_rng_next(bt_ai_world *w) {
    uint32_t r = w->rng_state ? w->rng_state : 0x13572468u;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    w->rng_state = r;
    return r & 0x7FFFu;
}

static uint16_t fetch_u16(const bt_ai_script *sc, uint32_t *pc) {
    if (*pc + 2u > sc->bytecode_size) return 0u;
    uint16_t v = rd_be16(sc->bytecode + *pc);
    *pc += 2u;
    return v;
}

static int32_t get_var(const bt_ai_actor *a, uint16_t idx) {
    return (idx < BT_AI_VAR_COUNT) ? a->vars[idx] : 0;
}

static void set_var(bt_ai_actor *a, uint16_t idx, int32_t val) {
    if (idx < BT_AI_VAR_COUNT) a->vars[idx] = val;
}

static int32_t read_arg16(const bt_ai_script *sc, const bt_ai_actor *a, uint32_t *pc) {
    uint16_t w = fetch_u16(sc, pc);
    if (w == 0xFFFFu) {
        return (int32_t)fetch_u16(sc, pc);
    }
    return get_var(a, w);
}

static int32_t read_arg32(const bt_ai_script *sc, const bt_ai_actor *a, uint32_t *pc) {
    uint16_t w = fetch_u16(sc, pc);
    if (w == 0xFFFFu) {
        int16_t hi = (int16_t)fetch_u16(sc, pc);
        uint16_t lo = fetch_u16(sc, pc);
        return ((int32_t)hi << 16) | (int32_t)lo;
    }
    return get_var(a, w);
}

static int32_t rd_actor_field(const bt_ai_actor *a, uint32_t off) {
    if (!a) return 0;
    if (off >= 0xB0u && off < 0xB0u + BT_AI_VAR_COUNT * 4u) {
        return a->vars[(off - 0xB0u) >> 2];
    }
    switch (off) {
        case 0x00u: return a->x;
        case 0x04u: return a->y;
        case 0x08u: return a->z;
        case 0x0Cu: return a->prev_x;
        case 0x10u: return a->prev_y;
        case 0x14u: return a->prev_z;
        case 0x18u: return a->vx;
        case 0x1Cu: return a->vy;
        case 0x20u: return a->vz;
        case 0x24u: return (int32_t)a->flags;
        case 0x28u: return (int32_t)a->actor_id;
        case 0x2Cu: return (int32_t)a->sub_type;
        case 0x40u: return (int32_t)a->anim_done;
        case 0x42u: return (int32_t)a->seq_id;
        default: {
            uint32_t idx = off >> 2;
            return (idx < BT_AI_EXT_COUNT) ? a->ext_fields[idx] : 0;
        }
    }
}

static void wr_actor_field(bt_ai_actor *a, uint32_t off, int32_t val) {
    if (!a) return;
    if (off >= 0xB0u && off < 0xB0u + BT_AI_VAR_COUNT * 4u) {
        a->vars[(off - 0xB0u) >> 2] = val;
        return;
    }
    switch (off) {
        case 0x00u: a->x = val; break;
        case 0x04u: a->y = val; break;
        case 0x08u: a->z = val; break;
        case 0x0Cu: a->prev_x = val; break;
        case 0x10u: a->prev_y = val; break;
        case 0x14u: a->prev_z = val; break;
        case 0x18u: a->vx = val; break;
        case 0x1Cu: a->vy = val; break;
        case 0x20u: a->vz = val; break;
        case 0x24u: a->flags = (uint32_t)val; break;
        case 0x28u: a->actor_id = (uint32_t)val; break;
        case 0x2Cu: a->sub_type = (uint32_t)val; break;
        case 0x40u: a->anim_done = (int16_t)val; break;
        case 0x42u: a->seq_id = (uint16_t)val; break;
        default: {
            uint32_t idx = off >> 2;
            if (idx < BT_AI_EXT_COUNT) a->ext_fields[idx] = val;
            break;
        }
    }
}

static int find_actor_slot(const bt_ai_world *w, uint32_t actor_id, uint32_t sub_type, int self_idx) {
    if (actor_id == 1u && w->hero_idx >= 0 && w->hero_idx < w->actor_count) {
        return w->hero_idx;
    }
    for (int i = 0; i < w->actor_count; ++i) {
        const bt_ai_actor *a = &w->actors[i];
        if (!a->active) continue;
        if (a->actor_id == actor_id && (sub_type == 0xFFu || sub_type == 0xFFFFu || a->sub_type == sub_type)) {
            return i;
        }
    }
    return (self_idx >= 0) ? self_idx : 0;
}

static bt_ai_actor *resolve_target_actor(bt_ai_world *w, const bt_ai_actor *self, int fiber_idx, int val_slot) {
    int slot = val_slot;
    if (slot < 0 || slot >= w->actor_count) {
        slot = self->fibers[fiber_idx].target_idx;
    }
    if (slot >= 0 && slot < w->actor_count && w->actors[slot].active) {
        return &w->actors[slot];
    }
    return NULL;
}

static void queue_sfx(bt_ai_world *w, int sfx_id) {
    if (w->requested_sfx_count < 8) {
        w->requested_sfx[w->requested_sfx_count++] = sfx_id;
    }
}

/* Operand skip signatures verified from docs/ghidra-aiops.txt for unimplemented opcodes */
static int skip_unimplemented_op(const bt_ai_script *sc, uint16_t op, uint32_t *pc) {
    /* Table: '1'=arg16, '3'=arg32, 'V'=u16 var idx, 'S'=str7(14B) */
    static const char *const sigs[185] = {
        /* 00..0F */ "", "1", "11", "", "", "3", "3", "3", "3", "", "", "", "", "", "", "",
        /* 10..1F */ "11", "11", "11", "", "", "", "3", "3", "3", "3", "3", "3", "3", "3", "13", "1",
        /* 20..2F */ "1", "133", "133", "1", "3", "", "31", "31", "31", "3", "3", "1", "V33", "133", "1", "3",
        /* 30..3F */ "3", "3", "", "", "113", "1113", "13", "3", "", "", "", "W", "11111", "3V", "313", "113",
        /* 40..4F */ "13V", "13V", "V", "3V", "3V", "3V", "3V", "31", "31", "31", "31", "31", "11111", "3", "3", "3",
        /* 50..5F */ "133", "3", "3", "", "", "1", "", "3", "3", "3", "3", "11", "13", "133", "1333", "13333",
        /* 60..6F */ "133333", "1333333", "3", "S", "3", "3", "3", "111", "1", "1", "1", "1", "", "3", "3", "",
        /* 70..7F */ "", "3", "3", "3", "3V", "3", "3", "3", "", "", "3333", "3333", "3333", "3333", "313", "313",
        /* 80..8F */ "313", "313", "3", "V", "V", "", "", "11111", "1", "11", "3V", "133", "13", "13", "13", "13",
        /* 90..9F */ "", "13", "13", "13", "13", "11", "3V", "3V", "13", "13", "13", "1", "13", "3V", "3333", "3333",
        /* A0..AF */ "", "31131", "3", "3", "1", "", "", "11", "13", "1", "1", "1", "1111", "", "1", "11",
        /* B0..B8 */ "11", "11", "", "31131", "", "1", "", "", ""
    };
    if (op >= 185u) return 0;
    const char *s = sigs[op];
    for (size_t i = 0; s[i]; ++i) {
        if (*pc + 2u > sc->bytecode_size) return 0;
        if (s[i] == 'S') {
            *pc += 14u;
        } else if (s[i] == 'V') {
            fetch_u16(sc, pc);
        } else if (s[i] == '1') {
            uint16_t w = fetch_u16(sc, pc);
            if (w == 0xFFFFu) fetch_u16(sc, pc);
        } else if (s[i] == '3') {
            uint16_t w = fetch_u16(sc, pc);
            if (w == 0xFFFFu) { fetch_u16(sc, pc); fetch_u16(sc, pc); }
        } else if (s[i] == 'W') {
            uint16_t w = fetch_u16(sc, pc);
            if (w == 0xFFFFu) {
                int32_t cnt = ((int32_t)(int16_t)fetch_u16(sc, pc) << 16) | (int32_t)fetch_u16(sc, pc);
                for (int32_t c = 0; c < cnt && c < 32; ++c) {
                    uint16_t tw = fetch_u16(sc, pc);
                    if (tw == 0xFFFFu) { fetch_u16(sc, pc); fetch_u16(sc, pc); }
                }
            }
        }
    }
    return 1;
}

void bt_ai_world_init(bt_ai_world *w, const bt_aiai_bank *bank) {
    if (!w) return;
    memset(w, 0, sizeof(*w));
    w->bank = bank;
    w->hero_idx = -1;
    w->rng_state = 0x2468ACE1u;
    w->requested_level_id = -1;
}

int bt_ai_world_spawn(bt_ai_world *w, uint32_t actor_id, uint32_t sub_type,
                      float x, float y, float z, bt_ai_ent_kind kind, int ent_index) {
    if (!w || w->actor_count >= BT_AI_MAX_ACTORS) return -1;
    int idx = w->actor_count++;
    bt_ai_actor *A = &w->actors[idx];
    memset(A, 0, sizeof(*A));
    A->active = 1;
    A->actor_id = actor_id;
    A->sub_type = sub_type;
    A->script = bt_aiai_find_by_actor_id(w->bank, actor_id);
    A->ent_kind = kind;
    A->ent_index = ent_index;
    A->x = (int32_t)(x * 65536.0f);
    A->y = (int32_t)(y * 65536.0f);
    A->z = (int32_t)(z * 65536.0f);
    A->prev_x = A->x;
    A->prev_y = A->y;
    A->prev_z = A->z;
    A->parent_idx = -1;
    A->last_found_idx = -1;
    A->fibers[0].target_idx = idx;
    A->fibers[1].target_idx = idx;
    if (A->script && A->script->has_aicode && A->script->bytecode_size > 0x48u) {
        A->fibers[0].pc_off = 0x48u;
        A->fibers[0].sleep_frames = 1;
    }
    if (kind == BT_ENT_HERO || actor_id == 1u) {
        w->hero_idx = idx;
    }
    return idx;
}

void bt_ai_world_send_event(bt_ai_world *w, int actor_idx, int event_id) {
    if (!w || actor_idx < 0 || actor_idx >= w->actor_count || event_id <= 0 || event_id > 10) return;
    bt_ai_actor *A = &w->actors[actor_idx];
    if (!A->active || !A->script || !A->script->has_aicode) return;
    if ((A->flags & 0x80u) != 0u) return;
    uint32_t eoff = A->script->event_offsets[event_id - 1];
    if (eoff < 0x48u || eoff >= A->script->bytecode_size) return;

    bt_ai_fiber *F = &A->fibers[0];
    if (F->pc_off >= 0x48u && F->stack_depth < BT_AI_STACK_MAX) {
        F->stack_pc[F->stack_depth] = F->pc_off;
        F->stack_sleep[F->stack_depth] = (uint16_t)F->sleep_frames;
        F->stack_depth++;
    }
    F->pc_off = eoff;
    F->sleep_frames = 1;
}

static void step_actor_fiber(bt_ai_world *w, int aidx, int fidx) {
    bt_ai_actor *A = &w->actors[aidx];
    bt_ai_fiber *F = &A->fibers[fidx];
    const bt_ai_script *sc = A->script;
    if (!sc || !sc->has_aicode || F->pc_off < 0x48u || F->pc_off >= sc->bytecode_size) return;
    if (F->sleep_frames <= 0) return;
    F->sleep_frames--;
    if (F->sleep_frames != 0) return;

    int yield = 0;
    int budget = 96;
    while (!yield && budget-- > 0 && F->pc_off + 2u <= sc->bytecode_size) {
        uint32_t pc = F->pc_off;
        uint16_t op = fetch_u16(sc, &pc);
        bt_ai_actor *T = (F->target_idx >= 0 && F->target_idx < w->actor_count)
                         ? &w->actors[F->target_idx] : A;
        w->opcodes_executed++;

        switch (op) {
            case 0x00u: case 0x03u: case 0x04u:
                break;
            case 0x01u:
                F->sleep_frames = read_arg16(sc, A, &pc);
                if (F->sleep_frames < 1) F->sleep_frames = 1;
                yield = 1;
                break;
            case 0x02u: {
                int32_t lo = read_arg16(sc, A, &pc);
                int32_t hi = read_arg16(sc, A, &pc);
                int32_t span = (hi >= lo) ? (hi - lo + 1) : 1;
                F->sleep_frames = lo + (int32_t)(vm_rng_next(w) % (uint32_t)span);
                if (F->sleep_frames < 1) F->sleep_frames = 1;
                yield = 1;
                break;
            }
            case 0x05u: {
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                if (dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                else yield = 1;
                break;
            }
            case 0x06u: T->vx = read_arg32(sc, A, &pc); break;
            case 0x07u: T->vy = read_arg32(sc, A, &pc); break;
            case 0x08u: T->vz = read_arg32(sc, A, &pc); break;
            case 0x09u: T->vx = T->vy = T->vz = 0; break;
            case 0x0Au: T->flags |= 1u; break;
            case 0x0Bu: T->flags &= ~1u; break;
            case 0x0Cu: T->flags &= ~2u; break;
            case 0x0Du: T->flags |= 2u; break;
            case 0x0Eu: T->flags &= ~4u; break;
            case 0x0Fu: T->flags |= 4u; break;
            case 0x10u: {
                uint32_t aid = (uint32_t)read_arg16(sc, A, &pc);
                uint32_t sub = (uint32_t)read_arg16(sc, A, &pc);
                int t = find_actor_slot(w, aid, sub, aidx);
                if (T->x < w->actors[t].x) T->flags &= ~1u; else T->flags |= 1u;
                break;
            }
            case 0x11u: {
                uint32_t aid = (uint32_t)read_arg16(sc, A, &pc);
                uint32_t sub = (uint32_t)read_arg16(sc, A, &pc);
                int t = find_actor_slot(w, aid, sub, aidx);
                if (T->z < w->actors[t].z) T->flags |= 4u; else T->flags &= ~4u;
                break;
            }
            case 0x12u: {
                uint32_t aid = (uint32_t)read_arg16(sc, A, &pc);
                uint32_t sub = (uint32_t)read_arg16(sc, A, &pc);
                int found = find_actor_slot(w, aid, sub, aidx);
                A->last_found_idx = found;
                set_var(A, 8u, found);
                break;
            }
            case 0x13u: T->flags ^= 1u; break;
            case 0x14u: T->flags ^= 2u; break;
            case 0x15u: T->flags ^= 4u; break;
            case 0x16u: case 0x17u: case 0x18u: case 0x19u:
            case 0x1Cu: case 0x1Du: {
                static const uint32_t offs[8] = { 0x184u, 0x190u, 0x180u, 0x18Cu, 0u, 0u, 0x19Cu, 0x198u };
                int32_t v = read_arg32(sc, A, &pc);
                wr_actor_field(T, offs[op - 0x16u], v << 16);
                break;
            }
            case 0x1Au: wr_actor_field(T, 0x188u, read_arg32(sc, A, &pc)); break;
            case 0x1Bu: wr_actor_field(T, 0x194u, read_arg32(sc, A, &pc)); break;
            case 0x1Eu: {
                uint32_t off = (uint32_t)read_arg16(sc, A, &pc);
                int32_t val = read_arg32(sc, A, &pc);
                wr_actor_field(T, off, val);
                break;
            }
            case 0x1Fu: {
                uint32_t off = (uint32_t)read_arg16(sc, A, &pc);
                set_var(A, 0u, rd_actor_field(T, off));
                break;
            }
            case 0x20u:
                T->seq_id = (uint16_t)read_arg16(sc, A, &pc);
                break;
            case 0x21u: {
                uint32_t off = (uint32_t)read_arg16(sc, A, &pc);
                int32_t dist = read_arg32(sc, A, &pc);
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                int hi = (w->hero_idx >= 0) ? w->hero_idx : aidx;
                int32_t hval = rd_actor_field(&w->actors[hi], off) >> 16;
                int32_t aval = rd_actor_field(T, off) >> 16;
                if (abs(hval - aval) > dist && dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x22u: {
                uint32_t off = (uint32_t)read_arg16(sc, A, &pc);
                int32_t dist = read_arg32(sc, A, &pc);
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                int hi = (w->hero_idx >= 0) ? w->hero_idx : aidx;
                int32_t hval = rd_actor_field(&w->actors[hi], off) >> 16;
                int32_t aval = rd_actor_field(T, off) >> 16;
                if (abs(hval - aval) < dist && dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x23u: {
                int32_t fn = read_arg16(sc, A, &pc);
                int32_t res = 0;
                if (fn == 23) res = (int32_t)vm_rng_next(w);
                else if (fn == 3) res = (w->hero_idx >= 0) ? w->hero_idx : 0;
                set_var(A, 0u, res);
                break;
            }
            case 0x24u: wr_actor_field(T, 0x108u, read_arg32(sc, A, &pc)); break;
            case 0x25u:
                F->sleep_frames = 1;
                yield = 1;
                break;
            case 0x26u: {
                uint32_t mask = (uint32_t)read_arg32(sc, A, &pc);
                uint32_t off  = (uint32_t)read_arg16(sc, A, &pc);
                wr_actor_field(T, off, (int32_t)((uint32_t)rd_actor_field(T, off) | mask));
                break;
            }
            case 0x27u: {
                uint32_t mask = (uint32_t)read_arg32(sc, A, &pc);
                uint32_t off  = (uint32_t)read_arg16(sc, A, &pc);
                wr_actor_field(T, off, (int32_t)((uint32_t)rd_actor_field(T, off) & ~mask));
                break;
            }
            case 0x28u: {
                uint32_t mask = (uint32_t)read_arg32(sc, A, &pc);
                uint32_t off  = (uint32_t)read_arg16(sc, A, &pc);
                w->cond_flag = (((uint32_t)rd_actor_field(T, off) & mask) != 0u) ? 1u : 0u;
                break;
            }
            case 0x29u: {
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                if (w->cond_flag != 0u && dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x2Au: {
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                if (w->cond_flag == 0u && dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x2Bu: {
                uint16_t vidx = fetch_u16(sc, &pc);
                if (vidx == 0xFFFFu) fetch_u16(sc, &pc);
                else set_var(A, vidx, 0);
                break;
            }
            case 0x2Cu: {
                uint16_t vidx = fetch_u16(sc, &pc);
                int32_t lim = read_arg32(sc, A, &pc);
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                int32_t cur = get_var(A, vidx) + 1;
                set_var(A, vidx, cur);
                if (cur < lim && dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x2Du: {
                uint32_t off = (uint32_t)read_arg16(sc, A, &pc);
                int32_t lim = read_arg32(sc, A, &pc);
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                if (rd_actor_field(T, off) > lim && dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x2Eu: {
                uint32_t off = (uint32_t)read_arg16(sc, A, &pc);
                wr_actor_field(T, off, -rd_actor_field(T, off));
                break;
            }
            case 0x33u:
            case 0x3Au:
                F->sleep_frames = 0;
                yield = 1;
                break;
            case 0x34u: {
                uint32_t aid = (uint32_t)read_arg16(sc, A, &pc);
                uint32_t sub = (uint32_t)read_arg16(sc, A, &pc);
                int32_t ev   = read_arg32(sc, A, &pc);
                int slot = find_actor_slot(w, aid, sub, -1);
                if (slot >= 0) bt_ai_world_send_event(w, slot, ev);
                break;
            }
            case 0x35u: {
                uint32_t aid = (uint32_t)read_arg16(sc, A, &pc);
                uint32_t sub = (uint32_t)read_arg16(sc, A, &pc);
                uint32_t off = (uint32_t)read_arg16(sc, A, &pc);
                int32_t val  = read_arg32(sc, A, &pc);
                int slot = find_actor_slot(w, aid, sub, -1);
                if (slot >= 0) wr_actor_field(&w->actors[slot], off, val);
                break;
            }
            case 0x36u: {
                uint32_t off = (uint32_t)read_arg16(sc, A, &pc);
                int32_t val  = read_arg32(sc, A, &pc);
                wr_actor_field(T, off, rd_actor_field(T, off) + val);
                break;
            }
            case 0x38u: T->flags |= 0x10u; break;
            case 0x39u: T->flags &= ~0x10u; break;
            case 0x3Bu: {
                int32_t cnt = read_arg32(sc, A, &pc);
                int32_t sel = (int32_t)A->sub_type;
                uint32_t chosen = 0u;
                for (int32_t k = 0; k < cnt && k < 64; ++k) {
                    uint32_t t = (uint32_t)read_arg32(sc, A, &pc);
                    if (k == sel) chosen = t;
                }
                if (chosen >= 0x48u && chosen < sc->bytecode_size) pc = chosen;
                break;
            }
            case 0x3Du:
            case 0x9Du: {
                int32_t val = read_arg32(sc, A, &pc);
                uint16_t dst_v = fetch_u16(sc, &pc);
                set_var(A, dst_v, val);
                break;
            }
            case 0x3Eu: {
                int32_t val  = read_arg32(sc, A, &pc);
                int32_t slot = read_arg16(sc, A, &pc);
                uint32_t off = (uint32_t)read_arg32(sc, A, &pc);
                bt_ai_actor *R = resolve_target_actor(w, A, fidx, slot);
                if (R) wr_actor_field(R, off, val);
                break;
            }
            case 0x40u: {
                int32_t slot = read_arg16(sc, A, &pc);
                uint32_t off = (uint32_t)read_arg32(sc, A, &pc);
                uint16_t dst_v = fetch_u16(sc, &pc);
                bt_ai_actor *R = resolve_target_actor(w, A, fidx, slot);
                set_var(A, dst_v, R ? rd_actor_field(R, off) : 0);
                break;
            }
            case 0x42u: {
                uint16_t vidx = fetch_u16(sc, &pc);
                uint32_t cur = (uint32_t)get_var(A, vidx);
                set_var(A, vidx, (int32_t)((cur << 16) | (cur >> 16)));
                break;
            }
            case 0x43u: {
                int32_t val = read_arg32(sc, A, &pc);
                uint16_t dst_v = fetch_u16(sc, &pc);
                set_var(A, dst_v, get_var(A, dst_v) + val);
                break;
            }
            case 0x44u: {
                uint32_t m = (uint32_t)read_arg32(sc, A, &pc);
                uint16_t dst_v = fetch_u16(sc, &pc);
                uint32_t nv = (uint32_t)get_var(A, dst_v) & m;
                set_var(A, dst_v, (int32_t)nv);
                w->cond_flag = (nv != 0u) ? 1u : 0u;
                break;
            }
            case 0x45u: {
                uint32_t m = (uint32_t)read_arg32(sc, A, &pc);
                uint16_t dst_v = fetch_u16(sc, &pc);
                set_var(A, dst_v, (int32_t)((uint32_t)get_var(A, dst_v) | m));
                break;
            }
            case 0x46u: {
                uint32_t m = (uint32_t)read_arg32(sc, A, &pc);
                uint16_t dst_v = fetch_u16(sc, &pc);
                set_var(A, dst_v, (int32_t)((uint32_t)get_var(A, dst_v) ^ m));
                break;
            }
            case 0x47u: case 0x48u: case 0x49u: case 0x4Au: case 0x4Bu: {
                int32_t a0 = read_arg32(sc, A, &pc);
                int32_t a1 = read_arg16(sc, A, &pc);
                if (op == 0x47u)      w->cond_flag = (a0 == a1) ? 1u : 0u;
                else if (op == 0x48u) w->cond_flag = (a0 < a1) ? 1u : 0u;
                else if (op == 0x49u) w->cond_flag = (a0 > a1) ? 1u : 0u;
                else if (op == 0x4Au) w->cond_flag = ((uint32_t)a0 < (uint32_t)a1) ? 1u : 0u;
                else                  w->cond_flag = ((uint32_t)a0 > (uint32_t)a1) ? 1u : 0u;
                break;
            }
            case 0x4Du: wr_actor_field(T, 0x138u, read_arg32(sc, A, &pc)); break;
            case 0x4Eu: wr_actor_field(T, 0x164u, read_arg32(sc, A, &pc)); break; /* gravity */
            case 0x4Fu: wr_actor_field(T, 0x0E8u, read_arg32(sc, A, &pc)); break;
            case 0x50u:
            case 0x8Bu: {
                uint32_t off = (uint32_t)read_arg16(sc, A, &pc);
                int32_t thr  = read_arg32(sc, A, &pc);
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                const bt_ai_actor *H = (w->hero_idx >= 0 && w->hero_idx < w->actor_count)
                                       ? &w->actors[w->hero_idx] : NULL;
                int32_t hcoord = H ? (rd_actor_field(H, off) >> 16) : 0;
                int32_t scoord = rd_actor_field(T, off) >> 16;
                int32_t diff = hcoord - scoord;
                int take = (op == 0x50u) ? (diff > thr) : (diff < thr);
                if (take && dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x51u: wr_actor_field(T, 0x1A0u, read_arg32(sc, A, &pc)); break;
            case 0x52u: {
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                if (F->stack_depth < BT_AI_STACK_MAX) {
                    F->stack_pc[F->stack_depth] = pc;
                    F->stack_sleep[F->stack_depth] = 1u;
                    F->stack_depth++;
                }
                if (dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x53u: F->stack_depth = 1u; break;
            case 0x54u: if (F->stack_depth > 0u) F->stack_depth--; break;
            case 0x55u: F->target_idx = read_arg16(sc, A, &pc); break;
            case 0x56u: F->target_idx = aidx; break;
            case 0x57u: wr_actor_field(T, 0x1B4u, read_arg32(sc, A, &pc)); break;
            case 0x58u: wr_actor_field(T, 0x1B8u, read_arg32(sc, A, &pc)); break;
            case 0x59u: wr_actor_field(T, 0x1BCu, read_arg32(sc, A, &pc)); break;
            case 0x64u: w->scratch_vec[3] = read_arg32(sc, A, &pc); break;
            case 0x65u: w->scratch_vec[4] = read_arg32(sc, A, &pc); break;
            case 0x66u: w->scratch_vec[5] = read_arg32(sc, A, &pc); break;
            case 0x6Cu: {
                const bt_ai_actor *H = (w->hero_idx >= 0 && w->hero_idx < w->actor_count)
                                       ? &w->actors[w->hero_idx] : NULL;
                int32_t hx = H ? H->x : 0;
                if (hx - T->x < 1) w->cond_flag = ((T->flags & 1u) != 0u) ? 1u : 0u;
                else               w->cond_flag = ((T->flags & 1u) == 0u) ? 1u : 0u;
                break;
            }
            case 0x6Du: {
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                if (dst >= 0x48u && dst < sc->bytecode_size) {
                    A->fibers[1].pc_off = dst;
                    A->fibers[1].sleep_frames = 1;
                }
                break;
            }
            case 0x71u: w->scratch_vec[0] = read_arg32(sc, A, &pc); break;
            case 0x72u: w->scratch_vec[1] = read_arg32(sc, A, &pc); break;
            case 0x73u: w->scratch_vec[2] = read_arg32(sc, A, &pc); break;
            case 0x75u: w->scratch_cam[0] = read_arg32(sc, A, &pc); break;
            case 0x76u: w->scratch_cam[1] = read_arg32(sc, A, &pc); break;
            case 0x77u: w->scratch_cam[2] = read_arg32(sc, A, &pc); break;
            case 0x78u:
                for (int vi = 0; vi < 6; ++vi) set_var(A, (uint16_t)vi, w->scratch_vec[vi]);
                break;
            case 0x79u:
                for (uint32_t off = 0x180u; off <= 0x1ACu; off += 4u) wr_actor_field(T, off, 0);
                break;
            case 0x7Au: case 0x7Bu: case 0x7Cu: case 0x7Du: {
                int32_t p0  = read_arg32(sc, A, &pc);
                int32_t p1  = read_arg32(sc, A, &pc);
                int32_t p2  = read_arg32(sc, A, &pc);
                int32_t dur = read_arg32(sc, A, &pc);
                if (dur == 0) dur = 1;
                int32_t dx = (op == 0x7Au || op == 0x7Cu) ? (p0 - (T->x >> 16)) : p0;
                int32_t dy = (op == 0x7Au || op == 0x7Cu) ? (p1 - (T->y >> 16)) : p1;
                int32_t dz = (op == 0x7Au || op == 0x7Cu) ? (p2 - (T->z >> 16)) : p2;
                int32_t vx = (int32_t)(((int64_t)dx << 16) / dur);
                int32_t vy = (int32_t)(((int64_t)dy << 16) / dur);
                int32_t vz = (int32_t)(((int64_t)dz << 16) / dur);
                if (T->flags & 1u) vx = -vx;
                if (op == 0x7Au || op == 0x7Bu) {
                    if (T->flags & 4u) vz = -vz;
                } else {
                    int32_t grav = rd_actor_field(T, 0x164u);
                    vy -= (int32_t)(((int64_t)grav * (int64_t)dur) >> 1);
                    T->flags |= 0x10u;
                }
                T->vx = vx;
                T->vy = vy;
                T->vz = vz;
                break;
            }
            case 0x7Eu: case 0x7Fu: case 0x80u: case 0x81u: {
                int32_t a0 = read_arg32(sc, A, &pc);
                int32_t a1 = read_arg16(sc, A, &pc);
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                int take = 0;
                if (op == 0x7Eu)      take = (a0 == a1);
                else if (op == 0x7Fu) take = (a0 != a1);
                else if (op == 0x80u) take = (a0 > a1);
                else                  take = (a0 < a1);
                if (take && dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x83u: {
                uint16_t vidx = fetch_u16(sc, &pc);
                set_var(A, vidx, (int32_t)(int16_t)(get_var(A, vidx) >> 16));
                break;
            }
            case 0x84u: {
                uint16_t vidx = fetch_u16(sc, &pc);
                set_var(A, vidx, (int32_t)((uint32_t)get_var(A, vidx) << 16));
                break;
            }
            case 0x85u:
                w->cond_flag = (T->anim_done == 0) ? 1u : 0u;
                break;
            case 0x86u:
                A->fibers[1].pc_off = 0u;
                A->fibers[1].sleep_frames = 0;
                break;
            case 0x8Au: {
                int32_t v = read_arg32(sc, A, &pc);
                uint16_t dst_v = fetch_u16(sc, &pc);
                set_var(A, dst_v, get_var(A, dst_v) - v);
                break;
            }
            case 0x8Cu: case 0x8Du: case 0x8Eu: case 0x8Fu:
            case 0x91u: case 0x92u: case 0x93u: case 0x94u: {
                uint32_t mask = (uint32_t)(uint16_t)read_arg16(sc, A, &pc);
                uint32_t dst  = (uint32_t)read_arg32(sc, A, &pc);
                int use_edge = (op == 0x8Eu || op == 0x8Fu || op == 0x93u || op == 0x94u);
                int negate   = (op == 0x8Du || op == 0x8Fu || op == 0x92u || op == 0x94u);
                int is_call  = (op >= 0x91u);
                uint32_t state = use_edge ? w->btn_pressed : w->btn_held;
                int match = ((state & mask) == mask);
                if (negate) match = !match;
                if (match && dst >= 0x48u && dst < sc->bytecode_size) {
                    if (is_call && F->stack_depth < BT_AI_STACK_MAX) {
                        F->stack_pc[F->stack_depth] = pc;
                        F->stack_sleep[F->stack_depth] = 1u;
                        F->stack_depth++;
                    }
                    pc = dst;
                }
                break;
            }
            case 0x90u:
                if (F->stack_depth > 0u) {
                    F->stack_depth--;
                    pc = F->stack_pc[F->stack_depth];
                    F->sleep_frames = F->stack_sleep[F->stack_depth];
                } else {
                    F->sleep_frames = 0;
                    yield = 1;
                }
                break;
            case 0x95u:
            case 0xB0u:
            case 0xB1u: {
                int32_t sfx = read_arg16(sc, A, &pc);
                uint16_t seq = (uint16_t)read_arg16(sc, A, &pc);
                T->seq_id = seq;
                if ((T->flags & 0x40u) == 0u) queue_sfx(w, sfx);
                break;
            }
            case 0x96u: {
                int32_t v = read_arg32(sc, A, &pc);
                uint16_t dst_v = fetch_u16(sc, &pc);
                set_var(A, dst_v, get_var(A, dst_v) * v);
                break;
            }
            case 0x98u: {
                uint32_t seq = (uint32_t)(uint16_t)read_arg16(sc, A, &pc);
                uint32_t dst = (uint32_t)read_arg32(sc, A, &pc);
                if ((uint32_t)T->seq_id == seq && dst >= 0x48u && dst < sc->bytecode_size) pc = dst;
                break;
            }
            case 0x9Bu: {
                uint16_t seq = (uint16_t)read_arg16(sc, A, &pc);
                T->seq_id = seq;
                T->anim_done = 1;
                break;
            }
            case 0xA4u:
                w->requested_level_id = read_arg16(sc, A, &pc);
                F->sleep_frames = 1;
                yield = 1;
                break;
            case 0xA5u: {
                const bt_ai_actor *H = (w->hero_idx >= 0 && w->hero_idx < w->actor_count)
                                       ? &w->actors[w->hero_idx] : A;
                set_var(A, 0u, H->x);
                set_var(A, 1u, H->y);
                set_var(A, 2u, H->z);
                break;
            }
            case 0xB5u: wr_actor_field(T, 0x1DAu, (int32_t)(uint16_t)read_arg16(sc, A, &pc)); break;
            case 0xB6u: wr_actor_field(T, 0x1D2u, 0); break;
            case 0xABu: {
                int32_t sfx = read_arg16(sc, A, &pc);
                if ((T->flags & 0x80u) == 0u) queue_sfx(w, sfx);
                break;
            }
            case 0xAFu: {
                int32_t sfx = read_arg16(sc, A, &pc);
                (void)read_arg16(sc, A, &pc);
                queue_sfx(w, sfx);
                break;
            }
            case 0xB4u:
                set_var(A, 0u, (int32_t)T->seq_id);
                break;
            default:
                if (!skip_unimplemented_op(sc, op, &pc)) {
                    F->sleep_frames = 0;
                    yield = 1;
                }
                break;
        }
        F->pc_off = pc;
    }
}

void bt_ai_world_step(bt_ai_world *w) {
    if (!w) return;
    w->frame_tick++;
    w->requested_sfx_count = 0;
    for (int i = 0; i < w->actor_count; ++i) {
        if (!w->actors[i].active) continue;
        step_actor_fiber(w, i, 0);
        step_actor_fiber(w, i, 1);
    }
}
