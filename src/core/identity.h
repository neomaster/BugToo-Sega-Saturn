#ifndef BT_IDENTITY_H
#define BT_IDENTITY_H

#include "cdimage.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char hardware[17];
    char maker[17];
    char product[11];
    char version[7];
    char date[9];
    char device[9];
    char area[17];
    char title[113];
    uint32_t first_read_addr;
} bt_saturn_header;

typedef struct {
    int total_checked;
    int total_passed;
    int total_failed;
    int audio_tracks_found;
    int audio_tracks_expected;
    char summary[256];
} bt_verify_report;

int bt_read_saturn_header(cdimage *cd, bt_saturn_header *out);
int bt_verify_manifest(cdimage *cd, const char *manifest_path, int quick, bt_verify_report *rep);

#endif
