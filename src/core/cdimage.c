#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "cdimage.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define fseek64 _fseeki64
#define ftell64 _ftelli64
#else
#define fseek64 fseeko
#define ftell64 ftello
#endif

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        ++a; ++b;
    }
    return *a == '\0' && *b == '\0';
}

static int ends_with_ci(const char *s, const char *suf) {
    size_t ls = strlen(s), lf = strlen(suf);
    if (ls < lf) return 0;
    return ci_eq(s + ls - lf, suf);
}

static void join_dir(const char *cue_path, const char *rel, char *out, size_t n) {
    const char *sep1 = strrchr(cue_path, '/');
    const char *sep2 = strrchr(cue_path, '\\');
    const char *sep = sep1 > sep2 ? sep1 : sep2;
    if (!sep) {
        snprintf(out, n, "%s", rel);
    } else {
        size_t dlen = (size_t)(sep - cue_path + 1);
        if (dlen >= n) dlen = n - 1;
        memcpy(out, cue_path, dlen);
        snprintf(out + dlen, n - dlen, "%s", rel);
    }
}

static uint32_t parse_msf(const char *s) {
    unsigned mm = 0, ss = 0, ff = 0;
    if (sscanf(s, "%u:%u:%u", &mm, &ss, &ff) == 3) {
        return (mm * 60u + ss) * 75u + ff;
    }
    return 0;
}

static int open_track_file(cd_track *t) {
    t->fp = fopen(t->path, "rb");
    if (!t->fp) {
        t->available = 0;
        t->file_size = 0;
        t->sectors = 0;
        return -1;
    }
    if (fseek64(t->fp, 0, SEEK_END) != 0) {
        fclose(t->fp);
        t->fp = NULL;
        return -1;
    }
    int64_t sz = ftell64(t->fp);
    if (sz < 0) sz = 0;
    t->file_size = (uint64_t)sz;
    t->sectors = (uint32_t)(t->file_size / CD_RAW_SECTOR);
    t->available = 1;
    return 0;
}

static void init_iso(cdimage *cd) {
    uint8_t pvd[CD_USER_SECTOR];
    cd->iso_ready = 0;
    if (cd_read_user(cd, 16u, pvd) != 0) return;
    if (pvd[0] != 1u || memcmp(pvd + 1, "CD001", 5) != 0) return;
    cd->root_lba = rd_le32(pvd + 158);
    cd->root_size = rd_le32(pvd + 166);
    cd->iso_ready = (cd->root_size > 0);
}

int cd_open(cdimage *cd, const char *path, char *err, size_t errlen) {
    memset(cd, 0, sizeof(*cd));
    if (!path || !path[0]) {
        if (err && errlen) snprintf(err, errlen, "empty path");
        return -1;
    }
    snprintf(cd->cue_path, sizeof(cd->cue_path), "%s", path);

    if (!ends_with_ci(path, ".cue")) {
        cd_track *t = &cd->tracks[0];
        t->number = 1;
        t->type = CD_TRACK_DATA;
        snprintf(t->path, sizeof(t->path), "%s", path);
        if (open_track_file(t) != 0) {
            if (err && errlen) snprintf(err, errlen, "cannot open %s", path);
            return -1;
        }
        t->start_lba = 0;
        t->start_lba_valid = 1;
        cd->ntracks = 1;
        init_iso(cd);
        return 0;
    }

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        if (err && errlen) snprintf(err, errlen, "cannot open cue %s", path);
        return -1;
    }

    char cur_file[CD_PATH_MAX] = {0};
    cd_track *cur = NULL;
    char line[1024];
    while (fgets(line, (int)sizeof(line), fp)) {
        char *p = line;
        while (*p && isspace((unsigned char)*p)) ++p;
        if (strncmp(p, "FILE", 4) == 0 && isspace((unsigned char)p[4])) {
            char *q1 = strchr(p + 4, '"');
            char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
            if (q1 && q2 && q2 > q1 + 1) {
                char rel[CD_PATH_MAX];
                size_t len = (size_t)(q2 - q1 - 1);
                if (len >= sizeof(rel)) len = sizeof(rel) - 1;
                memcpy(rel, q1 + 1, len);
                rel[len] = '\0';
                join_dir(path, rel, cur_file, sizeof(cur_file));
            }
        } else if (strncmp(p, "TRACK", 5) == 0 && isspace((unsigned char)p[5])) {
            int tnum = 0;
            char mode[64] = {0};
            if (sscanf(p + 5, "%d %63s", &tnum, mode) == 2 && cd->ntracks < CD_MAX_TRACKS) {
                cur = &cd->tracks[cd->ntracks++];
                memset(cur, 0, sizeof(*cur));
                cur->number = tnum;
                cur->type = ci_eq(mode, "AUDIO") ? CD_TRACK_AUDIO : CD_TRACK_DATA;
                snprintf(cur->path, sizeof(cur->path), "%s", cur_file);
            }
        } else if (cur && strncmp(p, "INDEX", 5) == 0 && isspace((unsigned char)p[5])) {
            int idx = 0;
            char msf[32] = {0};
            if (sscanf(p + 5, "%d %31s", &idx, msf) == 2 && idx == 1) {
                cur->index01_frame = parse_msf(msf);
            }
        }
    }
    fclose(fp);

    if (cd->ntracks == 0) {
        if (err && errlen) snprintf(err, errlen, "no tracks in cue %s", path);
        return -1;
    }

    uint32_t lba_cursor = 0;
    int valid_cursor = 1;
    for (int i = 0; i < cd->ntracks; ++i) {
        cd_track *t = &cd->tracks[i];
        open_track_file(t);
        t->start_lba = lba_cursor + t->index01_frame;
        t->start_lba_valid = valid_cursor && t->available;
        if (t->available) {
            lba_cursor += t->sectors;
        } else {
            valid_cursor = 0;
        }
    }

    if (!cd->tracks[0].available) {
        if (err && errlen) snprintf(err, errlen, "data track missing: %s", cd->tracks[0].path);
        cd_close(cd);
        return -1;
    }

    init_iso(cd);
    return 0;
}

void cd_close(cdimage *cd) {
    if (!cd) return;
    for (int i = 0; i < cd->ntracks; ++i) {
        if (cd->tracks[i].fp) {
            fclose(cd->tracks[i].fp);
            cd->tracks[i].fp = NULL;
        }
    }
    cd->ntracks = 0;
    cd->iso_ready = 0;
}

uint32_t cd_data_sectors(const cdimage *cd) {
    if (!cd || cd->ntracks <= 0 || !cd->tracks[0].available) return 0;
    return cd->tracks[0].sectors;
}

int cd_read_raw(cdimage *cd, uint32_t lba, uint8_t out[CD_RAW_SECTOR]) {
    if (!cd || cd->ntracks <= 0 || !cd->tracks[0].fp) return -1;
    if (lba >= cd->tracks[0].sectors) return -1;
    int64_t pos = (int64_t)lba * (int64_t)CD_RAW_SECTOR;
    if (fseek64(cd->tracks[0].fp, pos, SEEK_SET) != 0) return -1;
    return fread(out, 1, CD_RAW_SECTOR, cd->tracks[0].fp) == CD_RAW_SECTOR ? 0 : -1;
}

int cd_read_user(cdimage *cd, uint32_t lba, uint8_t out[CD_USER_SECTOR]) {
    uint8_t raw[CD_RAW_SECTOR];
    if (cd_read_raw(cd, lba, raw) != 0) return -1;
    memcpy(out, raw + 16, CD_USER_SECTOR);
    return 0;
}

int cd_track_count(const cdimage *cd) {
    return cd ? cd->ntracks : 0;
}

const cd_track *cd_track_get(const cdimage *cd, int number) {
    if (!cd) return NULL;
    for (int i = 0; i < cd->ntracks; ++i) {
        if (cd->tracks[i].number == number) return &cd->tracks[i];
    }
    return NULL;
}

int cd_read_audio(cdimage *cd, int number, uint32_t frame, uint8_t out[CD_RAW_SECTOR]) {
    const cd_track *t = cd_track_get(cd, number);
    if (!t || !t->available || !t->fp || t->type != CD_TRACK_AUDIO) return -1;
    uint32_t sec = t->index01_frame + frame;
    if (sec >= t->sectors) return -1;
    int64_t pos = (int64_t)sec * (int64_t)CD_RAW_SECTOR;
    if (fseek64(t->fp, pos, SEEK_SET) != 0) return -1;
    return fread(out, 1, CD_RAW_SECTOR, t->fp) == CD_RAW_SECTOR ? 0 : -1;
}

static int walk_dir(cdimage *cd, uint32_t lba, uint32_t size, const char *prefix, cd_iso_cb cb, void *user) {
    uint8_t *buf = (uint8_t *)malloc(size);
    if (!buf) return -1;
    uint32_t nsec = (size + CD_USER_SECTOR - 1u) / CD_USER_SECTOR;
    for (uint32_t i = 0; i < nsec; ++i) {
        uint8_t sec[CD_USER_SECTOR];
        if (cd_read_user(cd, lba + i, sec) != 0) {
            free(buf);
            return -1;
        }
        uint32_t off = i * CD_USER_SECTOR;
        uint32_t take = (off + CD_USER_SECTOR <= size) ? CD_USER_SECTOR : (size - off);
        memcpy(buf + off, sec, take);
    }

    uint32_t pos = 0;
    int rc = 0;
    while (pos < size) {
        uint8_t rlen = buf[pos];
        if (rlen == 0) {
            pos = ((pos / CD_USER_SECTOR) + 1u) * CD_USER_SECTOR;
            continue;
        }
        if (rlen < 34u || pos + rlen > size) break;
        uint8_t nlen = buf[pos + 32];
        const uint8_t *nptr = buf + pos + 33;
        if (!(nlen == 1 && (nptr[0] == 0 || nptr[0] == 1))) {
            cd_iso_entry e;
            memset(&e, 0, sizeof(e));
            e.lba = rd_le32(buf + pos + 2);
            e.size = rd_le32(buf + pos + 10);
            e.is_dir = (buf[pos + 25] & 2u) != 0;

            char name[128];
            size_t clen = nlen < sizeof(name) - 1 ? nlen : sizeof(name) - 1;
            memcpy(name, nptr, clen);
            name[clen] = '\0';
            char *semi = strchr(name, ';');
            if (semi) *semi = '\0';

            snprintf(e.path, sizeof(e.path), "%s/%s", prefix, name);
            rc = cb(&e, user);
            if (rc != 0) break;
            if (e.is_dir) {
                rc = walk_dir(cd, e.lba, e.size, e.path, cb, user);
                if (rc != 0) break;
            }
        }
        pos += rlen;
    }
    free(buf);
    return rc;
}

int cd_iso_walk(cdimage *cd, cd_iso_cb cb, void *user) {
    if (!cd || !cd->iso_ready || !cb) return -1;
    return walk_dir(cd, cd->root_lba, cd->root_size, "", cb, user);
}

typedef struct {
    const char *needle;
    cd_iso_entry *out;
    int found;
} lookup_ctx;

static int lookup_cb(const cd_iso_entry *e, void *user) {
    lookup_ctx *ctx = (lookup_ctx *)user;
    const char *a = ctx->needle;
    const char *b = e->path;
    if (a[0] == '/') ++a;
    if (b[0] == '/') ++b;
    if (ci_eq(a, b)) {
        *ctx->out = *e;
        ctx->found = 1;
        return 1;
    }
    return 0;
}

int cd_iso_lookup(cdimage *cd, const char *path, cd_iso_entry *out) {
    if (!cd || !cd->iso_ready || !path || !out) return -1;
    lookup_ctx ctx;
    ctx.needle = path;
    ctx.out = out;
    ctx.found = 0;
    cd_iso_walk(cd, lookup_cb, &ctx);
    return ctx.found ? 0 : -1;
}

size_t cd_iso_read(cdimage *cd, const cd_iso_entry *e, uint64_t offset, void *buf, size_t len) {
    if (!cd || !e || !buf || offset >= e->size) return 0;
    if (offset + len > e->size) len = (size_t)(e->size - offset);
    uint8_t *dst = (uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        uint64_t cur = offset + done;
        uint32_t lba = e->lba + (uint32_t)(cur / CD_USER_SECTOR);
        uint32_t in_sec = (uint32_t)(cur % CD_USER_SECTOR);
        uint8_t sec[CD_USER_SECTOR];
        if (cd_read_user(cd, lba, sec) != 0) break;
        size_t take = CD_USER_SECTOR - in_sec;
        if (take > len - done) take = len - done;
        memcpy(dst + done, sec + in_sec, take);
        done += take;
    }
    return done;
}

uint8_t *cd_iso_read_all(cdimage *cd, const char *path, size_t *out_size) {
    cd_iso_entry e;
    if (out_size) *out_size = 0;
    if (cd_iso_lookup(cd, path, &e) != 0 || e.is_dir) return NULL;
    uint8_t *buf = (uint8_t *)malloc((size_t)e.size + 1u);
    if (!buf) return NULL;
    size_t got = cd_iso_read(cd, &e, 0, buf, (size_t)e.size);
    if (got != (size_t)e.size) {
        free(buf);
        return NULL;
    }
    buf[e.size] = 0;
    if (out_size) *out_size = (size_t)e.size;
    return buf;
}
