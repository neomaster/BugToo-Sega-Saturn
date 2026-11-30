#include "identity.h"
#include "sha256.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static void trim_copy(char *dst, const uint8_t *src, size_t n) {
    memcpy(dst, src, n);
    dst[n] = '\0';
    size_t i = n;
    while (i > 0 && (dst[i - 1] == ' ' || dst[i - 1] == '\0')) {
        dst[--i] = '\0';
    }
}

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

int bt_read_saturn_header(cdimage *cd, bt_saturn_header *out) {
    uint8_t sec0[CD_USER_SECTOR];
    if (!cd || !out) return -1;
    memset(out, 0, sizeof(*out));
    if (cd_read_user(cd, 0u, sec0) != 0) return -1;
    if (memcmp(sec0, "SEGA SEGASATURN ", 16) != 0) return -1;

    trim_copy(out->hardware, sec0 + 0x00, 16);
    trim_copy(out->maker,    sec0 + 0x10, 16);
    trim_copy(out->product,  sec0 + 0x20, 10);
    trim_copy(out->version,  sec0 + 0x2A, 6);
    trim_copy(out->date,     sec0 + 0x30, 8);
    trim_copy(out->device,   sec0 + 0x38, 8);
    trim_copy(out->area,     sec0 + 0x40, 16);
    trim_copy(out->title,    sec0 + 0x60, 112);
    out->first_read_addr = rd_be32(sec0 + 0xF0);
    return 0;
}

static int sha256_iso_entry(cdimage *cd, const cd_iso_entry *e, char hex[65]) {
    bt_sha256_ctx ctx;
    bt_sha256_init(&ctx);
    uint8_t buf[65536];
    uint64_t off = 0;
    while (off < e->size) {
        size_t want = sizeof(buf);
        if (off + want > e->size) want = (size_t)(e->size - off);
        size_t got = cd_iso_read(cd, e, off, buf, want);
        if (got != want) return -1;
        bt_sha256_update(&ctx, buf, got);
        off += got;
    }
    uint8_t dig[32];
    bt_sha256_final(&ctx, dig);
    bt_sha256_hex(dig, hex);
    return 0;
}

int bt_verify_manifest(cdimage *cd, const char *manifest_path, int quick, bt_verify_report *rep) {
    if (!cd || !manifest_path || !rep) return -1;
    memset(rep, 0, sizeof(*rep));

    bt_saturn_header hdr;
    if (bt_read_saturn_header(cd, &hdr) != 0) {
        snprintf(rep->summary, sizeof(rep->summary), "invalid Saturn IP.BIN header");
        rep->total_failed = 1;
        return -1;
    }

    FILE *fp = fopen(manifest_path, "rb");
    if (!fp) {
        snprintf(rep->summary, sizeof(rep->summary), "cannot open manifest %s", manifest_path);
        rep->total_failed = 1;
        return -1;
    }

    char line[1024];
    while (fgets(line, (int)sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (strncmp(line, "product ", 8) == 0) {
            char prod[32], ver[32], date[32], area[32], dev[32];
            if (sscanf(line + 8, "%31s %31s %31s %31s %31s", prod, ver, date, area, dev) == 5) {
                rep->total_checked++;
                if (strcmp(prod, hdr.product) == 0 && strcmp(ver, hdr.version) == 0 &&
                    strcmp(date, hdr.date) == 0 && hdr.area[0] == area[0]) {
                    rep->total_passed++;
                } else {
                    rep->total_failed++;
                }
            }
        } else if (strncmp(line, "track ", 6) == 0) {
            int tnum = 0;
            char ttype[32] = {0}, sha[80] = {0};
            unsigned long long sz = 0;
            if (sscanf(line + 6, "%d %31s %llu %79s", &tnum, ttype, &sz, sha) == 4) {
                const cd_track *t = cd_track_get(cd, tnum);
                if (strcmp(ttype, "AUDIO") == 0) {
                    rep->audio_tracks_expected++;
                    if (t && t->available) rep->audio_tracks_found++;
                }
                rep->total_checked++;
                if (t && t->available && t->file_size == (uint64_t)sz) {
                    rep->total_passed++;
                } else {
                    rep->total_failed++;
                }
            }
        } else if (strncmp(line, "file ", 5) == 0) {
            char tier[16] = {0}, sha[80] = {0}, path[256] = {0};
            unsigned lba = 0, sz = 0;
            if (sscanf(line + 5, "%15s %u %u %79s %255s", tier, &lba, &sz, sha, path) == 5) {
                if (quick && strcmp(tier, "core") != 0) continue;
                rep->total_checked++;
                cd_iso_entry e;
                if (cd_iso_lookup(cd, path, &e) == 0 && e.lba == lba && e.size == sz) {
                    char actual[65];
                    if (sha256_iso_entry(cd, &e, actual) == 0 && strcmp(actual, sha) == 0) {
                        rep->total_passed++;
                    } else {
                        rep->total_failed++;
                    }
                } else {
                    rep->total_failed++;
                }
            }
        }
    }
    fclose(fp);

    snprintf(rep->summary, sizeof(rep->summary),
             "%s %s (%s): %d/%d checks passed, %d/%d audio tracks",
             hdr.product, hdr.version, hdr.title,
             rep->total_passed, rep->total_checked,
             rep->audio_tracks_found, rep->audio_tracks_expected);
    return (rep->total_failed == 0 && rep->total_checked > 0) ? 0 : -1;
}
