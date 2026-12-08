#include "level_catalog.h"
#include <ctype.h>
#include <string.h>

/* Extracted literally from 0.BIN pointer table @ 0x06046340 (indices 0..72) */
static const bt_level_entry k_levels[BT_LEVEL_COUNT] = {
    {  0, "CHEAT.BFF",    "Cheat Screen",         -1, BT_KIND_META,      0, -1 },
    {  1, "DESERT1.BFF",  "Desert 1",              0, BT_KIND_STAGE,     2,  3 },
    {  2, "DESERT2.BFF",  "Desert 2",              0, BT_KIND_STAGE,     2, -1 },
    {  3, "GARDEN1.BFF",  "Garden 1",              0, BT_KIND_STAGE,     3, -1 },
    {  4, "GARDEN3.BFF",  "Garden 3",              0, BT_KIND_STAGE,     3, -1 },
    {  5, "DSUBOSS.BFF",  "Desert Boss",           0, BT_KIND_BOSS,      2, -1 },
    {  6, "CHEAT.BFF",    "Cheat Screen (Alt)",   -1, BT_KIND_META,      0, -1 },
    {  7, "SPACEBOS.BFF", "Space Boss",            4, BT_KIND_BOSS,      9, -1 },
    {  8, "CENTIP1.BFF",  "Centipede 1",           0, BT_KIND_STAGE,     3, -1 },
    {  9, "FALLING1.BFF", "Falling 1",             1, BT_KIND_STAGE,     5, -1 },
    { 10, "HAUNTED1.BFF", "Haunted 1",             1, BT_KIND_STAGE,     5,  8 },
    { 11, "HAUNTED2.BFF", "Haunted 2",             1, BT_KIND_STAGE,     5, -1 },
    { 12, "HAUNTED3.BFF", "Haunted 3",             1, BT_KIND_STAGE,     5, -1 },
    { 13, "BUBBLE1.BFF",  "Bubble 1",              3, BT_KIND_STAGE,     3, -1 },
    { 14, "GARDEN2.BFF",  "Garden 2",              0, BT_KIND_STAGE,     3, -1 },
    { 15, "SPACE1.BFF",   "Space 1",               4, BT_KIND_STAGE,     9,  5 },
    { 16, "QBERT1.BFF",   "Pyramid Hop 1",         0, BT_KIND_STAGE,     3, -1 },
    { 17, "SPACE3.BFF",   "Space 3",               4, BT_KIND_STAGE,     4, -1 },
    { 18, "TITLE.BFF",    "Title Screen",         -1, BT_KIND_META,     10,  0 },
    { 19, "SPACE2.BFF",   "Space 2",               4, BT_KIND_STAGE,     9, -1 },
    { 20, "SPACE5.BFF",   "Space 5",               4, BT_KIND_STAGE,     4, -1 },
    { 21, "E3LEVEL.BFF",  "E3 Demo (Unused)",     -1, BT_KIND_META,      0, -1 },
    { 22, "CENTIP2.BFF",  "Centipede 2",           1, BT_KIND_STAGE,     5, -1 },
    { 23, "SPACE4.BFF",   "Space 4",               4, BT_KIND_STAGE,     9, -1 },
    { 24, "KNIBOSS1.BFF", "Knight Boss 1",         1, BT_KIND_BOSS,      5, -1 },
    { 25, "KNIBOSS2.BFF", "Knight Boss 2",         1, BT_KIND_BOSS,      5, -1 },
    { 26, "KNIBOSS3.BFF", "Knight Boss 3",         1, BT_KIND_BOSS,      5, -1 },
    { 27, "KARNIV1.BFF",  "Karnival 1",            2, BT_KIND_STAGE,     6,  1 },
    { 28, "KARNIV2.BFF",  "Karnival 2",            2, BT_KIND_STAGE,     6, -1 },
    { 29, "KARNIV3.BFF",  "Karnival 3",            2, BT_KIND_STAGE,     6, -1 },
    { 30, "KARNBOSS.BFF", "Karnival Boss",         2, BT_KIND_BOSS,      6, -1 },
    { 31, "RACING.BFF",   "Bug Racing",            4, BT_KIND_BONUS,     9, -1 },
    { 32, "QBERT2.BFF",   "Pyramid Hop 2",         2, BT_KIND_STAGE,     6, -1 },
    { 33, "FALLING2.BFF", "Falling 2",             4, BT_KIND_STAGE,     9, -1 },
    { 34, "WATER1.BFF",   "Water Spa 1",           3, BT_KIND_STAGE,    11,  4 },
    { 35, "WATER2.BFF",   "Water Spa 2",           3, BT_KIND_STAGE,    12, -1 },
    { 36, "CENTIP3.BFF",  "Centipede 3",           2, BT_KIND_STAGE,     6, -1 },
    { 37, "BUBBLE2.BFF",  "Bubble 2",              4, BT_KIND_STAGE,     9, -1 },
    { 38, "BANDIT1.BFF",  "Bandit 1",              1, BT_KIND_STAGE,     5, -1 },
    { 39, "BANDIT2.BFF",  "Bandit 2",              2, BT_KIND_STAGE,     6, -1 },
    { 40, "ANCNTSEL.BFF", "Ancient Ruins Hub",     0, BT_KIND_WORLD_SEL, 8,  3 },
    { 41, "HAUNTSEL.BFF", "Haunted House Hub",     1, BT_KIND_WORLD_SEL, 8,  8 },
    { 42, "SPACESEL.BFF", "Outer Space Hub",       4, BT_KIND_WORLD_SEL, 8,  5 },
    { 43, "KARNSEL.BFF",  "Karnival Hub",          2, BT_KIND_WORLD_SEL, 8,  1 },
    { 44, "WATERSEL.BFF", "Water Spa Hub",         3, BT_KIND_WORLD_SEL, 8,  4 },
    { 45, "PSYCHSEL.BFF", "Psych World Hub",       5, BT_KIND_WORLD_SEL, 8,  2 },
    { 46, "DUCKPLAY.BFF", "Duck AVI Overlay",     -1, BT_KIND_AVI_OVL,   0, -1 },
    { 47, "PSYCH1.BFF",   "Psych 1",               5, BT_KIND_STAGE,     7,  2 },
    { 48, "PSYCH2.BFF",   "Psych 2",               5, BT_KIND_STAGE,     7, -1 },
    { 49, "BANDIT3.BFF",  "Bandit 3",              3, BT_KIND_STAGE,    11, -1 },
    { 50, "QBERT3.BFF",   "Pyramid Hop 3",         5, BT_KIND_STAGE,     7, -1 },
    { 51, "TROUT.BFF",    "Trout River",           3, BT_KIND_STAGE,    11, -1 },
    { 52, "SPACEBOS.BFF", "Space Boss (Alt)",      4, BT_KIND_BOSS,      9, -1 },
    { 53, "SHOOT1.BFF",   "Space Shooter 1",       4, BT_KIND_STAGE,     9, -1 },
    { 54, "SHOOT2.BFF",   "Karnival Shooter 2",    2, BT_KIND_STAGE,     6, -1 },
    { 55, "CONTINUE.BFF", "Continue Screen",      -1, BT_KIND_META,      0, -1 },
    { 56, "GAMEOVER.BFF", "Game Over",            -1, BT_KIND_META,      0, -1 },
    { 57, "HAUNTBOS.BFF", "Haunted Boss",          1, BT_KIND_BOSS,      5, -1 },
    { 58, "WATERBOS.BFF", "Water Boss",            3, BT_KIND_BOSS,     11, -1 },
    { 59, "FALLING3.BFF", "Falling 3",             5, BT_KIND_STAGE,     7, -1 },
    { 60, "PSYCBOSS.BFF", "Psych Final Boss",      5, BT_KIND_BOSS,      7,  7 },
    { 61, "SLIDESHW.BFF", "Artwork Slideshow",    -1, BT_KIND_SLIDE,     4, -1 },
    { 62, "BONUS1.BFF",   "Bonus Stage 1",         0, BT_KIND_BONUS,    11, -1 },
    { 63, "BONUS2.BFF",   "Bonus Stage 2",         1, BT_KIND_BONUS,    11, -1 },
    { 64, "BONUS3.BFF",   "Bonus Stage 3",         4, BT_KIND_BONUS,    11, -1 },
    { 65, "BONUS4.BFF",   "Bonus Stage 4",         2, BT_KIND_BONUS,    11, -1 },
    { 66, "BONUS6.BFF",   "Bonus Stage 6",         3, BT_KIND_BONUS,    11, -1 },
    { 67, "BONUS6.BFF",   "Bonus Stage 6 (Alt)",   5, BT_KIND_BONUS,    11, -1 },
    { 68, "LEVSCORE.BFF", "Level Score Tally",    -1, BT_KIND_META,      0, -1 },
    { 69, "LEVSCORE.BFF", "Level Score (Alt)",    -1, BT_KIND_META,      0, -1 },
    { 70, "LEGALS.BFF",   "Legal / Sega Logo",    -1, BT_KIND_META,      0, -1 },
    { 71, "CREDITS.BFF",  "End Credits",          -1, BT_KIND_SLIDE,     4, -1 },
    { 72, "DUCK1.BFF",    "Duck Overlay 1",       -1, BT_KIND_AVI_OVL,   0, -1 }
};

/* Extracted literally from 0.BIN AVI table @ 0x060470C0 */
static const bt_avi_entry k_avis[BT_AVI_COUNT] = {
    { 0, "INTRO2.AVI",   "Opening Intro" },
    { 1, "KARNIVAL.AVI", "Karnival World Intro" },
    { 2, "PSYCH.AVI",    "Psych World Intro" },
    { 3, "RUINS.AVI",    "Ancient Ruins Intro" },
    { 4, "SPA.AVI",      "Water Spa Intro" },
    { 5, "SPACE2.AVI",   "Outer Space Intro" },
    { 6, "VACUUM.AVI",   "Vacuum Cutscene" },
    { 7, "WIN2.AVI",     "Victory Ending" },
    { 8, "HAUNT.AVI",    "Haunted World Intro" },
    { 9, "DEMO.AVI",     "Attract Mode Demo" }
};

static const bt_world_def k_worlds[BT_WORLD_COUNT] = {
    { BT_WORLD_HAUNTED,  "Haunted House", 41, 8, { 10, 11, 12, 57 } },
    { BT_WORLD_RUINS,    "Ancient Ruins", 40, 3, {  1,  2,  3,  5 } },
    { BT_WORLD_SPACE,    "Outer Space",   42, 5, { 15, 19, 17,  7 } },
    { BT_WORLD_KARNIVAL, "Karnival",      43, 1, { 27, 28, 29, 30 } },
    { BT_WORLD_WATER,    "Water Spa",     44, 4, { 34, 35, 51, 58 } },
    { BT_WORLD_PSYCH,    "Psych World",   45, 2, { 47, 48, 59, 60 } }
};

static const int k_campaign[BT_CAMPAIGN_STAGES] = {
    10, 11, 12, 57,  /* Haunted House (Weevil Dead 2) */
     1,  2,  3,  5,  /* Ancient Ruins (Lawrence of Arachnia) */
    15, 19, 17,  7,  /* Outer Space (Antennae Day 4) */
    27, 28, 29, 30,  /* Karnival (Flee Wee's) */
    34, 35, 51, 58,  /* Water Spa (Swatterworld) */
    47, 48, 59, 60   /* Psych World (Cicada Night Fever) */
};

static const int k_campaign_full[BT_CAMPAIGN_FULL_STAGES] = {
    41, 10, 11, 12, 57,  /* Haunted House Hub + stages (Weevil Dead 2) */
    40,  1,  2,  3,  5,  /* Ancient Ruins Hub + stages (Lawrence of Arachnia) */
    42, 15, 19, 17,  7,  /* Outer Space Hub + stages (Antennae Day 4) */
    43, 27, 28, 29, 30,  /* Karnival Hub + stages (Flee Wee's) */
    44, 34, 35, 51, 58,  /* Water Spa Hub + stages (Swatterworld) */
    45, 47, 48, 59, 60   /* Psych World Hub + stages (Cicada Night Fever) */
};

static const bt_level_spawn_hint k_spawn_hints[] = {
    /* DESERT1: Saturn original spawns at (2272, 256, 128) on BMAP floor */
    { 1, 1, 2272.0f, 256.0f, 128.0f, 0, 0.0f, 0.0f }
};

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        ++a; ++b;
    }
    return *a == '\0' && *b == '\0';
}

const bt_level_entry *bt_level_get(int id) {
    if (id < 0 || id >= BT_LEVEL_COUNT) return NULL;
    return &k_levels[id];
}

const bt_level_entry *bt_level_find_by_bff(const char *bff_name) {
    if (!bff_name) return NULL;
    if (bff_name[0] == '/') ++bff_name;
    for (int i = 0; i < BT_LEVEL_COUNT; ++i) {
        if (ci_eq(k_levels[i].bff_name, bff_name)) return &k_levels[i];
    }
    return NULL;
}

const bt_avi_entry *bt_avi_get(int id) {
    if (id < 0 || id >= BT_AVI_COUNT) return NULL;
    return &k_avis[id];
}

const bt_world_def *bt_world_get(int world_id) {
    if (world_id < 0 || world_id >= BT_WORLD_COUNT) return NULL;
    return &k_worlds[world_id];
}

const int *bt_campaign_order(int *out_count) {
    if (out_count) *out_count = BT_CAMPAIGN_STAGES;
    return k_campaign;
}

const int *bt_campaign_full_order(int *out_count) {
    if (out_count) *out_count = BT_CAMPAIGN_FULL_STAGES;
    return k_campaign_full;
}

const bt_level_spawn_hint *bt_level_spawn_get(int level_id) {
    for (size_t i = 0; i < sizeof(k_spawn_hints) / sizeof(k_spawn_hints[0]); ++i) {
        if (k_spawn_hints[i].level_id == level_id) return &k_spawn_hints[i];
    }
    return NULL;
}
