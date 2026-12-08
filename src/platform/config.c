#include "config.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void trim_str(char *s) {
    char *p = s;
    while (*p && isspace((unsigned char)*p)) ++p;
    if (p != s) memmove(s, p, strlen(p) + 1u);
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
}

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        ++a; ++b;
    }
    return *a == '\0' && *b == '\0';
}

void bt_config_user_dir(char *out, size_t n) {
    const char *la = getenv("LOCALAPPDATA");
    if (la && la[0]) {
        snprintf(out, n, "%s\\BugTooPort", la);
    } else {
        snprintf(out, n, ".");
    }
}

void bt_config_defaults(bt_config *c) {
    if (!c) return;
    memset(c, 0, sizeof(*c));
    char udir[BT_PATH_MAX];
    bt_config_user_dir(udir, sizeof(udir));
    snprintf(c->save_dir, sizeof(c->save_dir), "%s", udir);
    static const char k_ini_suffix[] = "\\bugtoo.ini";
    size_t ulen = strlen(udir);
    size_t slen = sizeof(k_ini_suffix) - 1u;
    if (ulen + slen >= sizeof(c->config_path)) {
        ulen = sizeof(c->config_path) - slen - 1u;
    }
    memcpy(c->config_path, udir, ulen);
    memcpy(c->config_path + ulen, k_ini_suffix, slen + 1u);
    c->music_on = 1;
    c->stereo_on = 1;
    c->volume = BT_CONFIG_VOLUME_MAX;
}

int bt_config_load_ini(bt_config *c, const char *path) {
    if (!c || !path || !path[0]) return -1;
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;

    char line[1280];
    while (fgets(line, (int)sizeof(line), fp)) {
        char *p = line;
        while (*p && isspace((unsigned char)*p)) ++p;
        if (*p == '\0' || *p == '#' || *p == ';') continue;
        char *eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = p;
        char *val = eq + 1;
        trim_str(key);
        trim_str(val);

        if (ci_eq(key, "disc"))          snprintf(c->disc, sizeof(c->disc), "%s", val);
        else if (ci_eq(key, "save_dir")) snprintf(c->save_dir, sizeof(c->save_dir), "%s", val);
        else if (ci_eq(key, "manifest")) snprintf(c->manifest, sizeof(c->manifest), "%s", val);
        else if (ci_eq(key, "music"))    c->music_on = (ci_eq(val, "on") || strcmp(val, "1") == 0);
        else if (ci_eq(key, "stereo"))   c->stereo_on = (ci_eq(val, "on") || strcmp(val, "1") == 0);
        else if (ci_eq(key, "volume")) {
            unsigned v = (unsigned)strtoul(val, NULL, 10);
            c->volume = v > BT_CONFIG_VOLUME_MAX ? BT_CONFIG_VOLUME_MAX : v;
        }
    }
    fclose(fp);
    snprintf(c->config_path, sizeof(c->config_path), "%s", path);
    return 0;
}

void bt_config_apply_env(bt_config *c) {
    if (!c) return;
    const char *v;
    if ((v = getenv("BT_DISC")) != NULL && v[0])     snprintf(c->disc, sizeof(c->disc), "%s", v);
    if ((v = getenv("BT_SAVE_DIR")) != NULL && v[0]) snprintf(c->save_dir, sizeof(c->save_dir), "%s", v);
    if ((v = getenv("BT_MANIFEST")) != NULL && v[0]) snprintf(c->manifest, sizeof(c->manifest), "%s", v);
}

int bt_config_load(bt_config *c, const char *explicit_path) {
    bt_config_defaults(c);
    const char *p = (explicit_path && explicit_path[0]) ? explicit_path : getenv("BT_CONFIG");
    if (!p || !p[0]) p = c->config_path;
    int rc = bt_config_load_ini(c, p);
    bt_config_apply_env(c);
    return rc;
}

int bt_config_save_ini(const bt_config *c, const char *path) {
    if (!c || !path || !path[0]) return -1;
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    fprintf(fp, "# Bug Too! PC Port configuration\n");
    if (c->disc[0])     fprintf(fp, "disc = %s\n", c->disc);
    if (c->save_dir[0]) fprintf(fp, "save_dir = %s\n", c->save_dir);
    if (c->manifest[0]) fprintf(fp, "manifest = %s\n", c->manifest);
    fprintf(fp, "music = %s\n", c->music_on ? "on" : "off");
    fprintf(fp, "stereo = %s\n", c->stereo_on ? "on" : "off");
    fprintf(fp, "volume = %u\n", c->volume > BT_CONFIG_VOLUME_MAX ? BT_CONFIG_VOLUME_MAX : c->volume);
    fclose(fp);
    return 0;
}
