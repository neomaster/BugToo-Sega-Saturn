#ifndef BT_LEVEL_CATALOG_H
#define BT_LEVEL_CATALOG_H

#include <stddef.h>
#include <stdint.h>

/*
 * Literal Bug Too! (USA, MK-81040 V1.000) Level & AVI Catalogs extracted from 0.BIN:
 *   - Level pointer table @ 0x06046340 (73 entries: indices 0..72)
 *   - AVI filename table  @ 0x060470C0 (10 entries: indices 0..9)
 *   - 6 Worlds: Ancient Ruins, Haunted, Karnival, Water/Spa, Space, Psych
 *   - 11 CD-DA tracks (Track 02..12 -> music_id 1..11)
 */

#define BT_LEVEL_COUNT 73
#define BT_AVI_COUNT   10
#define BT_WORLD_COUNT 6
#define BT_CAMPAIGN_STAGES 24
#define BT_CAMPAIGN_FULL_STAGES 30

typedef enum {
    BT_KIND_META      = 0, /* LEGALS, TITLE, CONTINUE, GAMEOVER, LEVSCORE, CHEAT */
    BT_KIND_WORLD_SEL = 1, /* ANCNTSEL, HAUNTSEL, SPACESEL, KARNSEL, WATERSEL, PSYCHSEL */
    BT_KIND_STAGE     = 2, /* Playable 3D BMAP platforming / action stage */
    BT_KIND_BOSS      = 3, /* Boss arena stage */
    BT_KIND_BONUS     = 4, /* Bonus / minigame stage */
    BT_KIND_SLIDE     = 5, /* SLIDESHW / CREDITS (PRGB+PAUS slideshow) */
    BT_KIND_AVI_OVL   = 6  /* DUCKPLAY / DUCK1 LBIN overlay */
} bt_level_kind;

typedef enum {
    BT_WORLD_RUINS    = 0,
    BT_WORLD_HAUNTED  = 1,
    BT_WORLD_KARNIVAL = 2,
    BT_WORLD_WATER    = 3,
    BT_WORLD_SPACE    = 4,
    BT_WORLD_PSYCH    = 5
} bt_world_id;

typedef struct {
    int id;
    const char *bff_name;
    const char *display_name;
    int world;         /* 0..5, or -1 for meta */
    bt_level_kind kind;
    int cdda_track;    /* 0 = none, 2..12 = Saturn CD-DA track */
    int intro_avi;     /* -1 = none, 0..9 = AVI index */
} bt_level_entry;

typedef struct {
    int id;
    const char *filename;
    const char *title;
} bt_avi_entry;

typedef struct {
    bt_world_id id;
    const char *name;
    int select_level_id;
    int intro_avi_id;
    int stages[4]; /* 3 main stages + boss */
} bt_world_def;

typedef struct {
    int level_id;
    int has_spawn;
    float spawn_x;
    float spawn_y;
    float spawn_z;
    int has_camera;
    float cam_yaw;
    float cam_dist;
} bt_level_spawn_hint;

const bt_level_entry      *bt_level_get(int id);
const bt_level_entry      *bt_level_find_by_bff(const char *bff_name);
const bt_avi_entry        *bt_avi_get(int id);
const bt_world_def        *bt_world_get(int world_id);
const bt_level_spawn_hint *bt_level_spawn_get(int level_id);

/* Returns the ordered 24-stage main campaign list (4 stages x 6 worlds). */
const int *bt_campaign_order(int *out_count);

/* Returns the ordered 30-entry Saturn campaign list (hub + 4 stages x 6 worlds). */
const int *bt_campaign_full_order(int *out_count);

#endif
