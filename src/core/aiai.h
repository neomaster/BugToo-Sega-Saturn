#ifndef BT_AIAI_H
#define BT_AIAI_H

#include "bff.h"
#include <stddef.h>
#include <stdint.h>

/*
 * Bug Too! AIAI (.AIB -> compiled -AICODE- .OUT scripts) parser, classifier,
 * and native bytecode VM aligned with 0.BIN @ 0x0601A334 and opcode table 0x060467B4.
 *
 * Verified from DESERT1.BFF..PSYCH1.BFF AIAI chunks & 0.BIN:
 *   - Sub-item header (0x18 bytes): +0x00 payload_sz, +0x0C name (.AIB)
 *   - Directory: up to 100 entries of 20 bytes (name[12], off u32_be, size u32_be)
 *   - Script header (0x48 bytes):
 *       +0x00: "-AICODE-" (8B)
 *       +0x08: actor_id (u32_be)
 *       +0x0C: actor_name (null-terminated ASCII)
 *       +0x20: event_offsets[10] (u32_be offsets relative to script start)
 *       +0x48: bytecode entry point (big-endian uint16 opcodes 0x00..0xB8)
 */

#define BT_AIAI_MAX_SCRIPTS 96
#define BT_AI_MAX_ACTORS    160
#define BT_AI_VAR_COUNT     32
#define BT_AI_EXT_COUNT     128
#define BT_AI_STACK_MAX     6

typedef enum {
    BT_AI_UNKNOWN     = 0,
    BT_AI_HERO        = 1,
    BT_AI_CRYSTAL     = 2,
    BT_AI_COIN        = 3,
    BT_AI_HEART       = 4,
    BT_AI_BUGJUICE    = 5,
    BT_AI_SPRING      = 6,
    BT_AI_CHECKPOINT  = 7,
    BT_AI_GOAL        = 8,
    BT_AI_PLATFORM_3D = 9,
    BT_AI_HAZARD      = 10,
    BT_AI_SWITCH      = 11,
    BT_AI_ENEMY       = 12,
    BT_AI_UI          = 13
} bt_ai_role;

typedef enum {
    BT_ENT_NONE  = 0,
    BT_ENT_HERO  = 1,
    BT_ENT_COIN  = 2,
    BT_ENT_PROP  = 3,
    BT_ENT_ENEMY = 4,
    BT_ENT_3DD   = 5
} bt_ai_ent_kind;

typedef struct {
    char filename[16];
    char actor_name[32];
    uint32_t actor_id;
    const uint8_t *bytecode;
    uint32_t bytecode_size;
    uint32_t event_offsets[10];
    int has_aicode;
    bt_ai_role role;
} bt_ai_script;

typedef struct {
    char aib_name[16];
    bt_ai_script scripts[BT_AIAI_MAX_SCRIPTS];
    int script_count;
} bt_aiai_bank;

typedef struct {
    uint32_t pc_off;
    int32_t sleep_frames;
    uint32_t stack_pc[BT_AI_STACK_MAX];
    uint16_t stack_sleep[BT_AI_STACK_MAX];
    uint32_t stack_depth;
    int32_t target_idx;
} bt_ai_fiber;

typedef struct {
    int active;
    uint32_t actor_id;
    uint32_t sub_type;
    const bt_ai_script *script;
    bt_ai_ent_kind ent_kind;
    int ent_index;

    /* Core actor struct fields mirroring 0.BIN layout (16.16 fixed point) */
    int32_t x, y, z;
    int32_t prev_x, prev_y, prev_z;
    int32_t vx, vy, vz;
    uint32_t flags;       /* +0x24: bit0=flipX, bit2=flipZ, bit4=air, bit7=dead, bit8=solid, bit11=touch, bit14=trig */
    uint16_t seq_id;      /* +0x42 */
    int16_t anim_done;    /* +0x40 */

    bt_ai_fiber fibers[2];
    int32_t vars[BT_AI_VAR_COUNT];      /* +0xB0 .. +0x12C */
    int32_t saved_vars[BT_AI_VAR_COUNT];/* 0xA2/0xA3 snapshot buffer */
    int32_t ext_fields[BT_AI_EXT_COUNT];/* +0x000 .. +0x1FC mirror */
    int32_t parent_idx;
    int32_t last_found_idx;
} bt_ai_actor;

typedef struct {
    const bt_aiai_bank *bank;
    bt_ai_actor actors[BT_AI_MAX_ACTORS];
    int actor_count;
    int hero_idx;
    uint32_t cond_flag;
    uint32_t rng_state;
    uint32_t frame_tick;
    uint32_t opcodes_executed;
    uint32_t btn_held;
    uint32_t btn_pressed;
    uint32_t cam_lock;
    int32_t cam_speed;
    int32_t cam_target;
    uint32_t cam_mode;
    uint32_t hero_kind;
    uint32_t level_id;
    uint32_t stage_var;
    uint32_t stage_mode_flag;
    int32_t global_step;
    int32_t global_regs[32];    /* 0xA8/0xA9 cross-actor registers (0x0605C560) */
    int32_t shared_a[64];       /* 0x68/0x6A table (0x0605C410) */
    int32_t shared_b[64];       /* 0x69/0x6B table (0x0605C4A0) */
    int32_t scratch_vec[6];     /* 0x64..0x66 / 0x71..0x73 / 0x78 mirror (0x0605de40) */
    int32_t scratch_cam[3];     /* 0x75..0x77 mirror (0x0605de98..0x0605dea0) */
    int requested_sfx[8];
    int requested_sfx_count;
    int requested_level_id;
} bt_ai_world;

int  bt_aiai_load(const bt_bff_chunk *aiai_chunk, bt_aiai_bank *out);
const bt_ai_script *bt_aiai_find_by_actor_id(const bt_aiai_bank *bank, uint32_t actor_id);
bt_ai_role bt_aiai_classify_name(const char *script_name, const char *actor_name);

void bt_ai_world_init(bt_ai_world *w, const bt_aiai_bank *bank);
int  bt_ai_world_spawn(bt_ai_world *w, uint32_t actor_id, uint32_t sub_type,
                       float x, float y, float z, bt_ai_ent_kind kind, int ent_index);
void bt_ai_world_send_event(bt_ai_world *w, int actor_idx, int event_id);
void bt_ai_world_step(bt_ai_world *w);

#endif
