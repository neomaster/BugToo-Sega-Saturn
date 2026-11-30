#include "save_bup.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static uint32_t compute_checksum(const bt_save_data *s) {
    uint32_t h = 2166136261u;
    const uint8_t *p = (const uint8_t *)s;
    size_t n = offsetof(bt_save_data, checksum);
    for (size_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

void bt_save_defaults(bt_save_data *s) {
    memset(s, 0, sizeof(*s));
    s->magic = BT_SAVE_MAGIC;
    s->version = BT_SAVE_VERSION;
    s->unlocked_worlds = 1u;
    s->current_campaign_idx = 0u;
    s->completed_mask = 0u;
    s->hero = 0u;
    s->lives = 5u;
    s->score = 0u;
    s->coins = 0u;
    s->checksum = compute_checksum(s);
}

int bt_save_load(bt_save_data *s, const char *path) {
    bt_save_defaults(s);
    if (!path || !path[0]) return -1;
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    bt_save_data tmp;
    size_t got = fread(&tmp, 1, sizeof(tmp), fp);
    fclose(fp);
    if (got != sizeof(tmp)) return -1;
    if (tmp.magic != BT_SAVE_MAGIC || tmp.version != BT_SAVE_VERSION) return -1;
    if (tmp.checksum != compute_checksum(&tmp)) return -1;
    if (tmp.unlocked_worlds < 1u) tmp.unlocked_worlds = 1u;
    if (tmp.unlocked_worlds > 6u) tmp.unlocked_worlds = 6u;
    if (tmp.hero > 2u) tmp.hero = 0u;
    *s = tmp;
    return 0;
}

int bt_save_write(const bt_save_data *s, const char *path) {
    if (!s || !path || !path[0]) return -1;
    bt_save_data copy = *s;
    copy.magic = BT_SAVE_MAGIC;
    copy.version = BT_SAVE_VERSION;
    copy.checksum = compute_checksum(&copy);
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    size_t put = fwrite(&copy, 1, sizeof(copy), fp);
    fclose(fp);
    return (put == sizeof(copy)) ? 0 : -1;
}
