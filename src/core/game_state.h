#ifndef BT_GAME_STATE_H
#define BT_GAME_STATE_H

#include "aiai.h"
#include "back_vdp2.h"
#include "bff.h"
#include "bmap.h"
#include "cdimage.h"
#include "duck_avi.h"
#include "level_catalog.h"
#include "model_3dd.h"
#include "prgb.h"
#include "saturn_pad.h"
#include "save_bup.h"
#include "sndd_pcm.h"
#include "sprite_gra.h"
#include <stdint.h>

typedef enum {
    BT_MODE_LEGALS   = 0,
    BT_MODE_FMV      = 1,
    BT_MODE_TITLE    = 2,
    BT_MODE_WORLDSEL = 3,
    BT_MODE_OPTIONS  = 4,
    BT_MODE_CHEAT    = 5,
    BT_MODE_LOADING  = 6,
    BT_MODE_PLAYING  = 7,
    BT_MODE_LEVSCORE = 8,
    BT_MODE_SLIDE    = 9,
    BT_MODE_COMPLETE = 10,
    BT_MODE_CONTINUE = 11,
    BT_MODE_GAMEOVER = 12
} bt_game_mode;

typedef enum {
    BT_AUDIO_NONE      = 0,
    BT_AUDIO_CDDA      = 1,
    BT_AUDIO_STOP      = 2,
    BT_AUDIO_SFX_PCM8  = 3,
    BT_AUDIO_AVI_PCM16 = 4
} bt_audio_cmd_kind;

typedef struct {
    bt_audio_cmd_kind kind;
    int track;
    const int8_t *pcm8;
    const int16_t *pcm16;
    size_t length;
    unsigned rate;
    unsigned channels;
} bt_audio_cmd;

typedef void (*bt_audio_cb)(const bt_audio_cmd *cmd, void *user);

#define BT_MAX_COINS      512
#define BT_MAX_ENEMIES    256
#define BT_MAX_ACTR_PACKS 48
#define BT_MAX_HERO_PACKS 16
#define BT_MAX_3DD_MODELS 32
#define BT_MAX_3DD_INSTS  256
#define BT_MAX_PROPS      128
#define BT_MAX_SPITS      8
#define BT_MAX_VFX        16

typedef struct {
    float x, y, z;
    float vy;
    uint32_t actor_id;
    uint32_t seq_idx;
    int timer;
    int max_timer;
} bt_vfx;

typedef struct {
    float x, y, z;
    uint32_t actor_id;
    bt_ai_role role;
    int collected;
    int vm_idx;
} bt_coin;

typedef struct {
    float x, y, z;
    float vx, vz;
    float home_x, home_z;
    uint32_t actor_id;
    int hp;
    int alive;
    int is_boss;
    int grounded;
    int hurt_timer;
    int vm_idx;
} bt_enemy;

typedef struct {
    float x, y, z;
    uint32_t actor_id;
    int model_idx;
    int vm_idx;
} bt_prop_3dd;

typedef struct {
    float x, y, z;
    uint32_t actor_id;
    uint32_t flags;
    bt_ai_role role;
    int triggered;
    int vm_idx;
} bt_stage_prop;

typedef struct {
    float x, y, z;
    float vx, vy, vz;
    int timer;
    int active;
} bt_spit;

typedef struct {
    cdimage *cd;
    bt_audio_cb audio_cb;
    void *audio_user;

    bt_game_mode mode;
    bt_game_mode return_mode;
    bt_saturn_pad pad;
    bt_save_data save;
    char save_path[1024];

    /* Options */
    int music_on;
    int sfx_on;
    int stereo_on;
    unsigned volume;
    int wireframe;
    int show_hud;
    int autoplay;
    int auto_steer_dir;
    int auto_steer_timer;
    int auto_stuck_frames;
    float auto_last_x;
    float auto_last_z;
    int fly_cheat;

    /* Menus & Cheat Screen (0.BIN FUN_060146c8) */
    int title_stage; /* 0 = PRESS START, 1 = MAIN MENU, 2 = 1P/2P, 3 = SELECT HERO */
    int title_cursor;
    int player_count; /* 1 = 1 PLAYER, 2 = 2 PLAYERS */
    int active_player; /* 0 = Player 1, 1 = Player 2 */
    int hero_select_player; /* 0 = P1 choosing, 1 = P2 choosing */
    uint8_t p_hero[2];
    uint32_t p_lives[2];
    uint32_t p_score[2];
    uint32_t p_coins[2];
    int turn_banner_timer;
    int save_notice_timer;
    int world_cursor;
    int stage_in_world_cursor;
    int options_cursor;
    int cheat_cursor;
    int cheat_level_id;
    int cheat_sound_id;
    int cheat_music_id;

    /* Duck TM1 tables loaded from DUCKPLAY.BFF */
    bt_duck_tm1_tables duck_tables;

    /* Current loaded BFF + multi-ACTR + .3DD + AIAI banks */
    int current_level_id;
    int current_campaign_idx;
    uint8_t *bff_raw;
    size_t bff_raw_size;
    bt_bff_archive bff;
    bt_prgb_image prgb;
    bt_back_set back;
    bt_bmap bmap;
    bt_sprite_pack hero_spr;
    bt_sprite_pack hero_packs[BT_MAX_HERO_PACKS];
    int hero_pack_count;
    int active_hero_pack_count;
    bt_sprite_pack actr_bank[BT_MAX_ACTR_PACKS];
    int actr_count;
    bt_model_3dd model_bank[BT_MAX_3DD_MODELS];
    int model_3dd_count;
    bt_aiai_bank aiai_bank;
    bt_ai_world ai_world;
    bt_sndd_bank sndd;

    /* Slideshow / Credits state */
    size_t slide_index;
    size_t slide_count;
    unsigned slide_timer;

    /* FMV state */
    int current_avi_id;
    int avi_next_level_id;
    bt_game_mode avi_next_mode;
    uint8_t *avi_raw;
    size_t avi_raw_size;
    bt_duck_avi avi;
    unsigned avi_tick;

    /* 3D Gameplay state */
    float px, py, pz;
    float spawn_x, spawn_y, spawn_z;
    float vx, vy, vz;
    float last_ground_y;
    float facing_yaw;
    int facing_dir; /* 0=BACK (+Z), 1=FRONT (-Z), 2=SIDE (+X/-X with flip_x) */
    float cam_yaw;
    float cam_x, cam_y, cam_z;
    int cam_init;
    int on_ground;
    int crouching;
    int floating;
    int air_c_presses;
    int jump_from_c;
    int coyote_timer;
    int jump_buf;
    int air_bounce_used;
    int flip_x;
    int hp;
    int invuln_timer;
    int crush_timer;
    int attack_timer;
    float grid_dir_x, grid_dir_z;
    int16_t stage_spawns[BT_LEVEL_COUNT][3];
    uint8_t stage_spawn_valid[BT_LEVEL_COUNT];
    bt_spit spits[BT_MAX_SPITS];
    bt_vfx  vfx[BT_MAX_VFX];
    uint32_t anim_tick;
    uint32_t sfx_last_frame[BT_SNDD_MAX_CLIPS];
    uint32_t last_ai_sfx_frame;
    int paused;
    int pause_cursor;
    char pause_code_buf[16];
    int pause_code_len;
    int continue_level_id;
    int continue_cursor;
    float goal_x, goal_y, goal_z;
    bt_coin coins[BT_MAX_COINS];
    int coin_count;
    int coins_collected;
    bt_enemy enemies[BT_MAX_ENEMIES];
    int enemy_count;
    int enemies_defeated;
    bt_prop_3dd props_3dd[BT_MAX_3DD_INSTS];
    int prop_3dd_count;
    bt_stage_prop stage_props[BT_MAX_PROPS];
    int stage_prop_count;
    int used_apc_spawns;

    /* Counters & verification metrics */
    unsigned mode_timer;
    unsigned total_frames;
    unsigned stages_loaded;
    unsigned stages_cleared;
    unsigned avis_played;
    unsigned prgbs_decoded;
    unsigned backs_decoded;
    unsigned bmaps_decoded;
    unsigned sprites_decoded;
    unsigned models_3dd_decoded;
    unsigned sfx_triggered;

    /* 320x240 RGBA8888 framebuffer + depth Z-buffer */
    uint8_t fb[BT_FB_W * BT_FB_H * 4u];
    float   zbuf[BT_FB_W * BT_FB_H];
    char status_line[160];
} bt_game;

int  bt_game_init(bt_game *g, cdimage *cd, const char *save_path, bt_audio_cb audio_cb, void *audio_user);
void bt_game_shutdown(bt_game *g);

int  bt_game_load_level(bt_game *g, int level_id);
int  bt_game_start_avi(bt_game *g, int avi_id, bt_game_mode next_mode, int next_level_id);
void bt_game_step(bt_game *g, uint32_t pad_buttons);
void bt_game_render(bt_game *g);

const bt_sprite_pack *bt_game_find_actor_sprite(const bt_game *g, uint32_t actor_id);
const bt_model_3dd   *bt_game_find_3dd_model(const bt_game *g, uint32_t actor_id, int *out_idx);

#endif
