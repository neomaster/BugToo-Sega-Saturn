#include "core/save_bup.h"
#include "platform/config.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    const char *sav_path = "test_bug_too_sav.bin";
    bt_save_data s, s2;
    bt_save_defaults(&s);
    s.unlocked_worlds = 4u;
    s.current_campaign_idx = 11u;
    s.completed_mask = 0x7FFu;
    s.hero = 2u;
    s.score = 12345u;
    s.coins = 77u;

    if (bt_save_write(&s, sav_path) != 0) return 1;
    if (bt_save_load(&s2, sav_path) != 0) return 1;
    if (s2.unlocked_worlds != 4u || s2.hero != 2u || s2.score != 12345u || s2.coins != 77u) return 1;

    /* Corrupt a byte and verify checksum rejection */
    FILE *fp = fopen(sav_path, "r+b");
    if (!fp) return 1;
    fseek(fp, 12, SEEK_SET);
    fputc(0xFF, fp);
    fclose(fp);
    if (bt_save_load(&s2, sav_path) == 0) return 1;
    remove(sav_path);

    /* Config INI round-trip */
    const char *ini_path = "test_bugtoo.ini";
    bt_config c, c2;
    bt_config_defaults(&c);
    snprintf(c.disc, sizeof(c.disc), "Bug Too! (USA).cue");
    c.music_on = 0;
    c.stereo_on = 0;
    c.volume = 9u;
    if (bt_config_save_ini(&c, ini_path) != 0) return 1;
    bt_config_defaults(&c2);
    if (bt_config_load_ini(&c2, ini_path) != 0) return 1;
    if (strcmp(c2.disc, "Bug Too! (USA).cue") != 0 || c2.music_on != 0 ||
        c2.stereo_on != 0 || c2.volume != 9u) {
        return 1;
    }
    remove(ini_path);

    printf("test_save_config: PASS (BUG_TOO_SAV checksum + bugtoo.ini round-trip)\n");
    return 0;
}
