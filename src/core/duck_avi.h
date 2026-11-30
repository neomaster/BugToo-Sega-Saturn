#ifndef BT_DUCK_AVI_H
#define BT_DUCK_AVI_H

#include <stddef.h>
#include <stdint.h>

/*
 * Pure-C Saturn Duck TrueMotion 1 (DUCK) + ADPCM IMA DK3 (0x0062) AVI Player.
 * Supports loading authentic Saturn TM1 YDT/CDT/FatYDT/FatCDT tables directly
 * from DUCKPLAY.BFF (LBIN duck5.bin @ 0x20768..0x20817, REA ev_86fce58d...).
 */

typedef struct {
    int16_t ydt[4][8];
    int16_t fat_ydt[4][8];
    int16_t cdt[4][8];
    int16_t fat_cdt[4][8];
    int from_duckplay;
} bt_duck_tm1_tables;

typedef struct {
    const uint8_t *video_data;
    uint32_t video_size;
    const uint8_t *audio_data;
    uint32_t audio_size;
} bt_avi_frame;

typedef struct {
    const uint8_t *blob;
    size_t blob_size;
    unsigned width;
    unsigned height;
    unsigned us_per_frame;
    unsigned frame_count;
    bt_avi_frame *frames;
    size_t frame_cap;
    unsigned cur_frame;
    unsigned frames_decoded;
    int done;

    bt_duck_tm1_tables tables;

    uint8_t *rgba;
    uint8_t *frame_rgb;
    size_t frame_rgb_size;

    int16_t *pcm;
    size_t pcm_samples;
    unsigned pcm_rate;
    unsigned pcm_channels;
    uint16_t audio_tag;
    char vcodec[5];
} bt_duck_avi;

/* Initialize TM1 tables from built-in Saturn defaults, or extract directly from DUCKPLAY.BFF LBIN. */
void bt_duck_tables_defaults(bt_duck_tm1_tables *t);
int  bt_duck_tables_from_lbin(const uint8_t *lbin_item, size_t lbin_size, bt_duck_tm1_tables *out);

int  bt_duck_avi_open(bt_duck_avi *avi, const uint8_t *blob, size_t blob_size);
int  bt_duck_avi_open_tables(bt_duck_avi *avi, const uint8_t *blob, size_t blob_size,
                             const bt_duck_tm1_tables *tables);
void bt_duck_avi_close(bt_duck_avi *avi);

int bt_duck_avi_step(bt_duck_avi *avi);

size_t bt_dk3_decode_packet(const uint8_t *pkt, size_t pkt_size, int16_t *out_stereo, size_t max_frames);

#endif
