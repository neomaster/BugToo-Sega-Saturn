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

    printf("test_level_catalog: PASS (73 levels, 10 AVIs, 6 worlds, 24 campaign stages)\n");
    return 0;
}
