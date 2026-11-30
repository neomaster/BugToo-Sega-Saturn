#include "core/bff.h"
#include "core/bmap.h"
#include "core/cdimage.h"
#include "core/duck_avi.h"
#include "core/identity.h"
#include "core/level_catalog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int check_all_bffs_cb(const cd_iso_entry *e, void *user) {
    int *stats = (int *)user; /* [0]=cd ptr? No, pass struct */
    (void)e; (void)stats;
    return 0;
}

typedef struct {
    cdimage *cd;
    int bff_total;
    int bff_ok;
    int avi_total;
    int avi_ok;
} scan_ctx;

static int scan_cb(const cd_iso_entry *e, void *user) {
    scan_ctx *ctx = (scan_ctx *)user;
    if (e->is_dir) return 0;
    size_t len = strlen(e->path);
    if (len >= 4 && strcmp(e->path + len - 4, ".BFF") == 0) {
        ctx->bff_total++;
        size_t sz = 0;
        uint8_t *buf = cd_iso_read_all(ctx->cd, e->path, &sz);
        if (buf) {
            bt_bff_archive arch;
            if (bt_bff_parse(buf, sz, &arch) == 0) ctx->bff_ok++;
            free(buf);
        }
    } else if (len >= 4 && strcmp(e->path + len - 4, ".AVI") == 0) {
        ctx->avi_total++;
        /* Check header + first 128KB of AVI */
        uint8_t hdr[65536];
        size_t want = e->size < sizeof(hdr) ? e->size : sizeof(hdr);
        if (cd_iso_read(ctx->cd, e, 0, hdr, want) == want &&
            memcmp(hdr, "RIFF", 4) == 0 && memcmp(hdr + 8, "AVI ", 4) == 0) {
            ctx->avi_ok++;
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    const char *disc_path = "Bug Too! (USA).cue";
    const char *manifest_path = "manifest/versions.txt";
    int quick = 0;
    int scan_assets = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--disc") == 0 && i + 1 < argc) {
            disc_path = argv[++i];
        } else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) {
            manifest_path = argv[++i];
        } else if (strcmp(argv[i], "--quick") == 0) {
            quick = 1;
        } else if (strcmp(argv[i], "--scan-assets") == 0) {
            scan_assets = 1;
        } else if (strcmp(argv[i], "--help") == 0) {
            printf("Usage: btverify [--disc <cue>] [--manifest <txt>] [--quick] [--scan-assets]\n");
            return 0;
        }
    }

    cdimage cd;
    char err[256] = {0};
    if (cd_open(&cd, disc_path, err, sizeof(err)) != 0) {
        fprintf(stderr, "btverify: cd_open failed: %s\n", err);
        return 1;
    }

    bt_verify_report rep;
    int rc = bt_verify_manifest(&cd, manifest_path, quick, &rep);
    printf("btverify: %s\n", rep.summary);

    if (scan_assets) {
        scan_ctx sc;
        memset(&sc, 0, sizeof(sc));
        sc.cd = &cd;
        cd_iso_walk(&cd, scan_cb, &sc);
        printf("btverify: BFF parsed %d/%d, AVI headers %d/%d\n",
               sc.bff_ok, sc.bff_total, sc.avi_ok, sc.avi_total);
        if (sc.bff_ok != sc.bff_total || sc.avi_ok != sc.avi_total) rc = -1;
    }

    (void)check_all_bffs_cb;
    cd_close(&cd);
    return rc == 0 ? 0 : 1;
}
