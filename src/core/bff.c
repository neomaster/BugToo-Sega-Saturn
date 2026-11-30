#include "bff.h"
#include <string.h>

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int is_known_tag(const uint8_t tag[4]) {
    static const char *const k_tags[] = {
        "MAGG", "BMAP", "AIAI", "ACTR", "BACK", "BUGG", "LBIN",
        "PRGB", "PAUS", "PASS", "PLAY", "SNDD", "PSPS", "SUPR"
    };
    for (size_t i = 0; i < sizeof(k_tags) / sizeof(k_tags[0]); ++i) {
        if (memcmp(tag, k_tags[i], 4) == 0) return 1;
    }
    return 0;
}

int bt_bff_parse(const uint8_t *data, size_t size, bt_bff_archive *out) {
    if (!data || !out) return -1;
    memset(out, 0, sizeof(*out));

    size_t pos = 0;
    while (pos < size) {
        if (pos + 4u > size) return -1;
        if (memcmp(data + pos, "EBFF", 4) == 0) {
            out->has_ebff = 1;
            if (pos + 8u <= size && memcmp(data + pos + 4, "EBFF", 4) == 0) {
                pos += 8u;
            } else {
                pos += 4u;
            }
            out->bytes_consumed = pos;
            return (pos == size) ? 0 : -1;
        }
        if (!is_known_tag(data + pos)) return -1;
        if (pos + BFF_CHUNK_HDR_SIZE > size) return -1;
        if (out->chunk_count >= BFF_MAX_CHUNKS) return -1;

        bt_bff_chunk *ch = &out->chunks[out->chunk_count++];
        memset(ch, 0, sizeof(*ch));
        memcpy(ch->tag, data + pos, 4);
        ch->tag[4] = '\0';
        ch->file_offset = pos;

        uint32_t cnt = rd_be32(data + pos + 4);
        if (cnt > BFF_MAX_SUBITEMS) return -1;
        ch->count = cnt;

        size_t payload = pos + BFF_CHUNK_HDR_SIZE;
        for (uint32_t i = 0; i < cnt; ++i) {
            uint32_t sz = rd_be32(data + pos + 8u + i * 4u);
            if (payload + sz > size) return -1;
            ch->items[i] = data + payload;
            ch->sizes[i] = sz;
            payload += sz;
        }
        pos = payload;
    }

    out->bytes_consumed = pos;
    return out->has_ebff ? 0 : -1;
}

const bt_bff_chunk *bt_bff_find(const bt_bff_archive *arch, const char tag[4], size_t occurrence) {
    if (!arch || !tag) return NULL;
    size_t seen = 0;
    for (size_t i = 0; i < arch->chunk_count; ++i) {
        if (memcmp(arch->chunks[i].tag, tag, 4) == 0) {
            if (seen == occurrence) return &arch->chunks[i];
            ++seen;
        }
    }
    return NULL;
}

size_t bt_decomp_85d0(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (!src || !dst || src_len == 0 || dst_cap == 0) return 0;
    size_t si = 0, di = 0;
    while (si < src_len) {
        uint8_t c = src[si++];
        if (c == 0u) break;
        if (c < 0x80u) {
            if (c < 0x40u) {
                if (si + c > src_len || di + c > dst_cap) return 0;
                memcpy(dst + di, src + si, c);
                si += c;
                di += c;
            } else {
                uint32_t cnt = (uint32_t)(c - 0x40u);
                if (si >= src_len || di + cnt > dst_cap) return 0;
                uint8_t val = src[si++];
                memset(dst + di, val, cnt);
                di += cnt;
            }
        } else {
            if (si >= src_len) return 0;
            uint8_t b = src[si++];
            uint32_t len = (uint32_t)(b & 0x1Fu);
            uint32_t dist = ((((uint32_t)c << 8) | (uint32_t)b) & 0x7FE0u) >> 5;
            if (dist == 0u || dist > di || di + len > dst_cap) return 0;
            size_t ref = di - dist;
            for (uint32_t k = 0; k < len; ++k) {
                dst[di++] = dst[ref++];
            }
        }
    }
    return di;
}
