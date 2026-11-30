#ifndef BT_CDIMAGE_H
#define BT_CDIMAGE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define CD_RAW_SECTOR   2352u
#define CD_USER_SECTOR  2048u
#define CD_FAD_OFFSET   150u
#define CD_MAX_TRACKS   99
#define CD_PATH_MAX     1024

typedef enum {
    CD_TRACK_DATA  = 0,
    CD_TRACK_AUDIO = 1
} cd_track_type;

typedef struct {
    int number;
    cd_track_type type;
    char path[CD_PATH_MAX];
    uint32_t index01_frame;
    uint64_t file_size;
    uint32_t sectors;
    int available;
    uint32_t start_lba;
    int start_lba_valid;
    FILE *fp;
} cd_track;

typedef struct {
    cd_track tracks[CD_MAX_TRACKS];
    int ntracks;
    char cue_path[CD_PATH_MAX];
    uint32_t root_lba;
    uint32_t root_size;
    int iso_ready;
} cdimage;

typedef struct {
    char path[256];
    uint32_t lba;
    uint32_t size;
    int is_dir;
} cd_iso_entry;

typedef int (*cd_iso_cb)(const cd_iso_entry *e, void *user);

int cd_open(cdimage *cd, const char *path, char *err, size_t errlen);
void cd_close(cdimage *cd);

uint32_t cd_data_sectors(const cdimage *cd);
int cd_read_raw(cdimage *cd, uint32_t lba, uint8_t out[CD_RAW_SECTOR]);
int cd_read_user(cdimage *cd, uint32_t lba, uint8_t out[CD_USER_SECTOR]);

int cd_track_count(const cdimage *cd);
const cd_track *cd_track_get(const cdimage *cd, int number);
int cd_read_audio(cdimage *cd, int number, uint32_t frame, uint8_t out[CD_RAW_SECTOR]);

int cd_iso_lookup(cdimage *cd, const char *path, cd_iso_entry *out);
size_t cd_iso_read(cdimage *cd, const cd_iso_entry *e, uint64_t offset, void *buf, size_t len);
int cd_iso_walk(cdimage *cd, cd_iso_cb cb, void *user);
uint8_t *cd_iso_read_all(cdimage *cd, const char *path, size_t *out_size);

#endif
