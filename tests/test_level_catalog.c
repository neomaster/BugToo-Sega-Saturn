#include "core/level_catalog.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    if (!bt_level_get(0) || strcmp(bt_level_get(0)->bff_name, "CHEAT.BFF") != 0) return 1;
    if (!bt_level_get(1) || strcmp(bt_level_get(1)->bff_name, "DESERT1.BFF") != 0) return 1;
    if (!bt_level_get(18) || strcmp(bt_level_get(18)->bff_name, "TITLE.BFF") != 0) return 1;
    if (!bt_level_get(70) || strcmp(bt_level_get(70)->bff_name, "LEGALS.BFF") != 0) return 1;
    if (!bt_level_get(71) || strcmp(bt_level_get(71)->bff_name, "CREDITS.BFF") != 0) return 1;
    if (!bt_level_get(72) || strcmp(bt_level_get(72)->bff_name, "DUCK1.BFF") != 0) return 1;
    if (bt_level_get(73) != NULL) return 1;

    if (!bt_avi_get(0) || strcmp(bt_avi_get(0)->filename, "INTRO2.AVI") != 0) return 1;
    if (!bt_avi_get(9) || strcmp(bt_avi_get(9)->filename, "DEMO.AVI") != 0) return 1;
    if (bt_avi_get(10) != NULL) return 1;

    int ncamp = 0;
    const int *camp = bt_campaign_order(&ncamp);
    if (ncamp != BT_CAMPAIGN_STAGES || !camp) return 1;
    for (int i = 0; i < ncamp; ++i) {
        if (!bt_level_get(camp[i])) return 1;
    }

    for (int w = 0; w < BT_WORLD_COUNT; ++w) {
        const bt_world_def *wd = bt_world_get(w);
        if (!wd || !bt_level_get(wd->select_level_id) || !bt_avi_get(wd->intro_avi_id)) return 1;
    }

    int nfull = 0;
    const int *full = bt_campaign_full_order(&nfull);
    if (nfull != BT_CAMPAIGN_FULL_STAGES || !full) return 1;
    if (full[0] != 41 || full[1] != 10) return 1; /* Weevil Dead 2 hub before HAUNTED1 */
    for (int w = 0; w < BT_WORLD_COUNT; ++w) {
        const bt_world_def *wd = bt_world_get(w);
        const bt_level_entry *hub = bt_level_get(full[w * 5]);
        if (!wd || !hub || hub->kind != BT_KIND_WORLD_SEL || hub->id != wd->select_level_id) return 1;
        for (int s = 0; s < 4; ++s) {
            if (full[w * 5 + 1 + s] != wd->stages[s]) return 1;
        }
    }

    const bt_level_spawn_hint *h = bt_level_spawn_get(1);
    if (!h || !h->has_spawn || h->spawn_x != 2272.0f || h->spawn_y != 256.0f || h->spawn_z != 128.0f) return 1;
    if (bt_level_spawn_get(999) != NULL) return 1;

    printf("test_level_catalog: PASS (73 levels, 10 AVIs, 6 worlds, 24/30 campaign stages)\n");
    return 0;
}
