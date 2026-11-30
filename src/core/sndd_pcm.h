#ifndef BT_SNDD_PCM_H
#define BT_SNDD_PCM_H

#include "bff.h"
#include <stddef.h>
#include <stdint.h>

/*
 * Saturn SCSP SNDD tone bank PCM extractor.
 * Extracts playable signed PCM8 wave spans from BFF SNDD chunks (e.g. bugvox01 / stage SFX).
 */

#define BT_SNDD_MAX_CLIPS 128

typedef struct {
    int8_t *pcm8;
    size_t length;
    unsigned sample_rate;
} bt_sndd_clip;

typedef struct {
    bt_sndd_clip clips[BT_SNDD_MAX_CLIPS];
    int clip_count;
} bt_sndd_bank;

int bt_sndd_load(const bt_bff_chunk *sndd_chunk, bt_sndd_bank *out);
void bt_sndd_free(bt_sndd_bank *bank);

#endif
