#include "core/bff.h"
#include "core/cdimage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    cdimage *cd;
    int total;
    int ok;
} bff_ctx;

static int walk_bff_cb(const cd_iso_entry *e, void *user) {
    bff_ctx *ctx = (bff_ctx *)user;
    if (e->is_dir) return 0;
    size_t len = strlen(e->path);
    if (len < 4 || strcmp(e->path + len - 4, ".BFF") != 0) return 0;

    ctx->total++;
    size_t sz = 0;
    uint8_t *buf = cd_iso_read_all(ctx->cd, e->path, &sz);
    if (!buf) {
        fprintf(stderr, "read failed: %s\n", e->path);
        return 1;
    }
    bt_bff_archive arch;
    if (bt_bff_parse(buf, sz, &arch) != 0 || !arch.has_ebff || arch.bytes_consumed != sz) {
        fprintf(stderr, "BFF parse failed: %s\n", e->path);
        free(buf);
        return 1;
    }
    ctx->ok++;
    free(buf);
    return 0;
}

int main(void) {
    /* Unit test 0x060085D0 decompressor: literal + RLE + LZ back-ref */
    const uint8_t enc[] = {
        0x03, 'B', 'U', 'G',   /* literal 3: "BUG" */
        0x44, '!',             /* RLE 4: "!!!!" */
        0x80, 0xE3,            /* dist = ((0x80E3 & 0x7FE0)>>5) = 7, len = 3 -> "BUG" */
        0x00
    };
    uint8_t dec[32] = {0};
    size_t got = bt_decomp_85d0(enc, sizeof(enc), dec, sizeof(dec));
    if (got != 10u || memcmp(dec, "BUG!!!!BUG", 10) != 0) {
        fprintf(stderr, "bt_decomp_85d0 unit mismatch: got=%zu\n", got);
        return 1;
    }

    const char *disc = getenv("BT_DISC");
    if (!disc || !disc[0]) disc = "Bug Too! (USA).cue";
    cdimage cd;
    char err[256] = {0};
    if (cd_open(&cd, disc, err, sizeof(err)) != 0) {
        fprintf(stderr, "cd_open failed: %s\n", err);
        return 1;
    }

    bff_ctx ctx = { &cd, 0, 0 };
    cd_iso_walk(&cd, walk_bff_cb, &ctx);
    cd_close(&cd);

    if (ctx.total != 70 || ctx.ok != 70) {
        fprintf(stderr, "BFF disc scan failed: %d/%d\n", ctx.ok, ctx.total);
        return 1;
    }
    printf("test_bff: PASS (%d/%d BFF files parsed cleanly)\n", ctx.ok, ctx.total);
    return 0;
}
