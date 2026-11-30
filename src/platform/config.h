#ifndef BT_CONFIG_H
#define BT_CONFIG_H

#include <stddef.h>

#define BT_PATH_MAX 1024
#define BT_CONFIG_VOLUME_MAX 15u

typedef struct {
    char disc[BT_PATH_MAX];
    char save_dir[BT_PATH_MAX];
    char manifest[BT_PATH_MAX];
    char config_path[BT_PATH_MAX];
    int music_on;
    int stereo_on;
    unsigned volume;
} bt_config;

void bt_config_user_dir(char *out, size_t n);
void bt_config_defaults(bt_config *c);
int  bt_config_load_ini(bt_config *c, const char *path);
void bt_config_apply_env(bt_config *c);
int  bt_config_load(bt_config *c, const char *explicit_path);
int  bt_config_save_ini(const bt_config *c, const char *path);

#endif
