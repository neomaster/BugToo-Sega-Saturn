#ifndef BT_SAVE_BUP_H
#define BT_SAVE_BUP_H

#include <stdint.h>

/*
 * Native host equivalent of Saturn Backup RAM file "BUG_TOO_SAV" (0.BIN @ 0x06026EA4).
 * Persists unlocked worlds/stages, selected hero (0=Bug, 1=Maggot Dog, 2=SuperFly),
 * campaign progress, score, and lives.
 */

#define BT_SAVE_MAGIC 0x42545356u /* "BTSV" */
#define BT_SAVE_VERSION 1u

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t unlocked_worlds; /* 1..6 */
    uint32_t current_campaign_idx; /* 0..23 */
    uint32_t completed_mask;  /* bitmask of 24 campaign stages */
    uint32_t hero;            /* 0=Bug, 1=Maggot Dog, 2=SuperFly */
    uint32_t lives;
    uint32_t score;
    uint32_t coins;
    uint32_t checksum;
} bt_save_data;

void bt_save_defaults(bt_save_data *s);
int  bt_save_load(bt_save_data *s, const char *path);
int  bt_save_write(const bt_save_data *s, const char *path);

#endif
