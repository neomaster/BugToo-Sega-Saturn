#include "core/cdimage.h"
#include "core/identity.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int count_cb(const cd_iso_entry *e, void *user) {
    (void)e;
    (*(int *)user)++;
    return 0;
}

int main(void) {
    const char *disc = getenv("BT_DISC");
    const char *manifest = getenv("BT_MANIFEST");
    if (!disc || !disc[0]) disc = "Bug Too! (USA).cue";
    if (!manifest || !manifest[0]) manifest = "manifest/versions.txt";

    cdimage cd;
    char err[256] = {0};
    if (cd_open(&cd, disc, err, sizeof(err)) != 0) {
        fprintf(stderr, "cd_open failed: %s\n", err);
        return 1;
    }

    if (cd_track_count(&cd) != 12) {
        fprintf(stderr, "expected 12 tracks, got %d\n", cd_track_count(&cd));
        return 1;
    }

    bt_saturn_header hdr;
    if (bt_read_saturn_header(&cd, &hdr) != 0) {
        fprintf(stderr, "bt_read_saturn_header failed\n");
        return 1;
    }
    if (strcmp(hdr.product, "MK-81040") != 0 || strcmp(hdr.version, "V1.000") != 0 ||
        hdr.first_read_addr != 0x06004000u) {
        fprintf(stderr, "unexpected header: %s %s 0x%08X\n",
                hdr.product, hdr.version, hdr.first_read_addr);
        return 1;
    }

    int niso = 0;
    cd_iso_walk(&cd, count_cb, &niso);
    if (niso != 84) {
        fprintf(stderr, "expected 84 ISO entries, got %d\n", niso);
        return 1;
    }

    uint8_t sec[CD_RAW_SECTOR];
    if (cd_read_audio(&cd, 2, 0, sec) != 0) {
        fprintf(stderr, "cd_read_audio track 2 failed\n");
        return 1;
    }

    bt_verify_report rep;
    if (bt_verify_manifest(&cd, manifest, 1, &rep) != 0) {
        fprintf(stderr, "manifest verify failed: %s\n", rep.summary);
        return 1;
    }

    printf("test_cdimage: PASS (%s)\n", rep.summary);
    cd_close(&cd);
    return 0;
}
