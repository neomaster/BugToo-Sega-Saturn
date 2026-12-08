#include "duck_avi.h"
#include "prgb.h"
#include <stdlib.h>
#include <string.h>

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int16_t rd_le16s(const uint8_t *p) {
    return (int16_t)rd_le16(p);
}

static int16_t rd_be16s(const uint8_t *p) {
    return (int16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static int clamp_int(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* Exact Saturn TM1 tables verified against DUCKPLAY.BFF LBIN (duck5.bin @ 0x20768..0x20817) */
void bt_duck_tables_defaults(bt_duck_tm1_tables *t) {
    static const int16_t ydt[4][8] = {
        { 0, -2,  2,  -6,  6, -12, 12, -12 },
        { 0, -2,  4,  -6,  8, -12, 12, -12 },
        { 4, -6, 20, -20, 46, -46, 94, -94 },
        { 0, -4,  4, -16, 16, -36, 36, -80 }
    };
    static const int16_t fat_ydt[4][8] = {
        { 0, -15, 50, -50, 115, -115, 235, -235 },
        { 0, -15, 50, -50, 115, -115, 235, -235 },
        { 0, -15, 50, -50, 115, -115, 235, -235 },
        { 0,  40, 80, -76, 160, -154, 236, -236 }
    };
    static const int16_t cdt[4][8] = {
        { 0, -1, 1,  -2,  3,  -4,  5,  -4 },
        { 0, -1, 1,  -2,  3,  -4,  5,  -4 },
        { 0, -4, 3, -16, 20, -32, 36, -32 },
        { 0, -2, 2,  -8,  8, -18, 18, -40 }
    };
    static const int16_t fat_cdt[4][8] = {
        { 0, -20, 15, -80, 100, -160, 180, -160 },
        { 0, -20, 15, -80, 100, -160, 180, -160 },
        { 0, -20, 15, -80, 100, -160, 180, -160 },
        { 0,  40, 80, -76, 160, -154, 236, -236 }
    };
    if (!t) return;
    memcpy(t->ydt, ydt, sizeof(ydt));
    memcpy(t->fat_ydt, fat_ydt, sizeof(fat_ydt));
    memcpy(t->cdt, cdt, sizeof(cdt));
    memcpy(t->fat_cdt, fat_cdt, sizeof(fat_cdt));
    t->from_duckplay = 0;
}

static void read_be16_row(const uint8_t *p, int16_t dst[8]) {
    for (int i = 0; i < 8; ++i) dst[i] = rd_be16s(p + i * 2);
}

int bt_duck_tables_from_lbin(const uint8_t *lbin_item, size_t lbin_size, bt_duck_tm1_tables *out) {
    if (!out) return -1;
    bt_duck_tables_defaults(out);
    if (!lbin_item || lbin_size < 0x100u) return -1;

    /* Locate ydt0 signature {0, -2, 2, -6, 6, -12, 12, -12} in big-endian 16-bit */
    static const uint8_t sig[16] = {
        0x00, 0x00, 0xFF, 0xFE, 0x00, 0x02, 0xFF, 0xFA,
        0x00, 0x06, 0xFF, 0xF4, 0x00, 0x0C, 0xFF, 0xF4
    };
    size_t found = (size_t)-1;
    for (size_t i = 0; i + 0xB0u <= lbin_size; i += 2u) {
        if (memcmp(lbin_item + i, sig, 16u) == 0) {
            found = i;
            break;
        }
    }
    if (found == (size_t)-1) return -1;

    /* Exact layout verified in DUCKPLAY.BFF duck5.bin @ 0x20768..0x20817:
     *   +0x00: ydt[0], +0x10: ydt[1], +0x20: ydt[2], +0x30: fat_ydt[0..2],
     *   +0x40: ydt[3], +0x50: fat_ydt[3],
     *   +0x60: cdt[0..1], +0x70: cdt[2], +0x80: fat_cdt[0..2],
     *   +0x90: cdt[3], +0xA0: fat_cdt[3]. */
    read_be16_row(lbin_item + found + 0x00u, out->ydt[0]);
    read_be16_row(lbin_item + found + 0x10u, out->ydt[1]);
    read_be16_row(lbin_item + found + 0x20u, out->ydt[2]);
    read_be16_row(lbin_item + found + 0x30u, out->fat_ydt[0]);
    memcpy(out->fat_ydt[1], out->fat_ydt[0], sizeof(out->fat_ydt[0]));
    memcpy(out->fat_ydt[2], out->fat_ydt[0], sizeof(out->fat_ydt[0]));
    read_be16_row(lbin_item + found + 0x40u, out->ydt[3]);
    read_be16_row(lbin_item + found + 0x50u, out->fat_ydt[3]);

    read_be16_row(lbin_item + found + 0x60u, out->cdt[0]);
    memcpy(out->cdt[1], out->cdt[0], sizeof(out->cdt[0]));
    read_be16_row(lbin_item + found + 0x70u, out->cdt[2]);
    read_be16_row(lbin_item + found + 0x80u, out->fat_cdt[0]);
    memcpy(out->fat_cdt[1], out->fat_cdt[0], sizeof(out->fat_cdt[0]));
    memcpy(out->fat_cdt[2], out->fat_cdt[0], sizeof(out->fat_cdt[0]));
    read_be16_row(lbin_item + found + 0x90u, out->cdt[3]);
    read_be16_row(lbin_item + found + 0xA0u, out->fat_cdt[3]);
    out->from_duckplay = 1;
    return 0;
}

static const int16_t k_ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
    724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
    3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static const int8_t k_ima_idx[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static int16_t ima_expand_nibble(int nibble, int *pred, int *idx) {
    int step = k_ima_step[*idx];
    int diff = step >> 3;
    if (nibble & 1) diff += step >> 2;
    if (nibble & 2) diff += step >> 1;
    if (nibble & 4) diff += step;
    if (nibble & 8) *pred -= diff;
    else            *pred += diff;
    *pred = clamp_int(*pred, -32768, 32767);
    *idx = clamp_int(*idx + k_ima_idx[nibble & 15], 0, 88);
    return (int16_t)*pred;
}

size_t bt_dk3_decode_packet(const uint8_t *pkt, size_t pkt_size, int16_t *out_stereo, size_t max_frames) {
    if (!pkt || pkt_size < 16u || !out_stereo || max_frames == 0) return 0;

    int sum_pred  = rd_le16s(pkt + 10);
    int diff_pred = rd_le16s(pkt + 12);
    int sum_idx   = clamp_int(pkt[14], 0, 88);
    int diff_idx  = clamp_int(pkt[15], 0, 88);

    size_t pos = 16u;
    int top_nib = 0;
    uint8_t cur_byte = 0;
    size_t frames = 0;

    #define NEXT_NIB(dst_var) do { \
        if (!top_nib) { \
            if (pos >= pkt_size) goto dk3_done; \
            cur_byte = pkt[pos++]; \
            (dst_var) = (cur_byte >> 4) & 0x0F; \
            top_nib = 1; \
        } else { \
            (dst_var) = cur_byte & 0x0F; \
            top_nib = 0; \
        } \
    } while (0)

    while (frames + 1u < max_frames) {
        int n0, n1, n2;
        NEXT_NIB(n0);
        int sum0 = ima_expand_nibble(n0, &sum_pred, &sum_idx);
        NEXT_NIB(n1);
        int diff = ima_expand_nibble(n1, &diff_pred, &diff_idx);
        int l0 = clamp_int(sum0 + diff, -32768, 32767);
        int r0 = clamp_int(sum0 - diff, -32768, 32767);
        out_stereo[frames * 2u]      = (int16_t)l0;
        out_stereo[frames * 2u + 1u] = (int16_t)r0;
        frames++;

        NEXT_NIB(n2);
        int sum1 = ima_expand_nibble(n2, &sum_pred, &sum_idx);
        int l1 = clamp_int(sum1 + diff, -32768, 32767);
        int r1 = clamp_int(sum1 - diff, -32768, 32767);
        out_stereo[frames * 2u]      = (int16_t)l1;
        out_stereo[frames * 2u + 1u] = (int16_t)r1;
        frames++;
    }
    #undef NEXT_NIB
dk3_done:
    return frames;
}

/* Duck TrueMotion 1 codebook (DUCKPLAY.BFF LBIN @ 0x20974..0x20C9C, 808 bytes) */
static const uint8_t tm1_cb_raw[808] = {
    0x08, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x08, 0x10, 0x00, 0x00, 0x00, 0x08,
    0x01, 0x00, 0x00, 0x00, 0x08, 0x00, 0x10, 0x00, 0x00, 0x08, 0x00, 0x01, 0x00, 0x00, 0x08, 0x00,
    0x00, 0x10, 0x00, 0x08, 0x00, 0x00, 0x01, 0x00, 0x08, 0x00, 0x00, 0x00, 0x10, 0x08, 0x00, 0x00,
    0x00, 0x01, 0x06, 0x00, 0x00, 0x00, 0x06, 0x10, 0x00, 0x00, 0x06, 0x01, 0x00, 0x00, 0x06, 0x00,
    0x10, 0x00, 0x06, 0x00, 0x01, 0x00, 0x06, 0x00, 0x00, 0x01, 0x06, 0x00, 0x00, 0x10, 0x06, 0x00,
    0x00, 0x02, 0x06, 0x00, 0x00, 0x20, 0x06, 0x20, 0x10, 0x00, 0x06, 0x00, 0x02, 0x01, 0x06, 0x00,
    0x20, 0x10, 0x06, 0x02, 0x01, 0x00, 0x06, 0x11, 0x00, 0x00, 0x06, 0x00, 0x20, 0x00, 0x06, 0x00,
    0x02, 0x00, 0x06, 0x20, 0x00, 0x00, 0x06, 0x01, 0x10, 0x00, 0x06, 0x02, 0x00, 0x00, 0x06, 0x01,
    0x00, 0x02, 0x06, 0x10, 0x00, 0x20, 0x06, 0x00, 0x01, 0x02, 0x06, 0x10, 0x01, 0x00, 0x06, 0x00,
    0x10, 0x20, 0x06, 0x10, 0x10, 0x00, 0x06, 0x10, 0x00, 0x01, 0x06, 0x20, 0x00, 0x10, 0x06, 0x02,
    0x00, 0x01, 0x06, 0x01, 0x01, 0x00, 0x06, 0x01, 0x00, 0x10, 0x06, 0x00, 0x11, 0x00, 0x06, 0x10,
    0x00, 0x02, 0x06, 0x00, 0x01, 0x10, 0x06, 0x00, 0x00, 0x11, 0x06, 0x10, 0x00, 0x10, 0x06, 0x01,
    0x00, 0x01, 0x06, 0x00, 0x00, 0x22, 0x06, 0x02, 0x01, 0x01, 0x06, 0x10, 0x20, 0x10, 0x06, 0x01,
    0x02, 0x01, 0x06, 0x20, 0x10, 0x10, 0x06, 0x01, 0x00, 0x20, 0x06, 0x00, 0x10, 0x01, 0x06, 0x21,
    0x10, 0x00, 0x06, 0x10, 0x02, 0x01, 0x06, 0x12, 0x01, 0x00, 0x06, 0x01, 0x20, 0x10, 0x06, 0x01,
    0x02, 0x00, 0x06, 0x10, 0x20, 0x00, 0x06, 0x00, 0x10, 0x02, 0x06, 0x00, 0x01, 0x20, 0x06, 0x00,
    0x02, 0x21, 0x06, 0x00, 0x02, 0x20, 0x06, 0x00, 0x00, 0x12, 0x06, 0x00, 0x00, 0x21, 0x06, 0x20,
    0x11, 0x00, 0x06, 0x00, 0x01, 0x01, 0x06, 0x11, 0x10, 0x00, 0x06, 0x00, 0x20, 0x12, 0x06, 0x00,
    0x20, 0x11, 0x06, 0x20, 0x10, 0x02, 0x06, 0x02, 0x01, 0x20, 0x06, 0x00, 0x22, 0x11, 0x06, 0x00,
    0x10, 0x10, 0x06, 0x02, 0x11, 0x00, 0x06, 0x00, 0x21, 0x10, 0x06, 0x00, 0x02, 0x03, 0x06, 0x20,
    0x10, 0x01, 0x06, 0x00, 0x12, 0x01, 0x04, 0x11, 0x00, 0x04, 0x00, 0x22, 0x04, 0x20, 0x00, 0x04,
    0x01, 0x10, 0x04, 0x02, 0x20, 0x04, 0x00, 0x20, 0x04, 0x02, 0x00, 0x04, 0x10, 0x01, 0x04, 0x00,
    0x11, 0x04, 0x02, 0x01, 0x04, 0x02, 0x21, 0x04, 0x00, 0x02, 0x04, 0x20, 0x02, 0x04, 0x01, 0x01,
    0x04, 0x10, 0x10, 0x04, 0x10, 0x02, 0x04, 0x22, 0x00, 0x04, 0x10, 0x00, 0x04, 0x01, 0x00, 0x04,
    0x21, 0x00, 0x04, 0x12, 0x00, 0x04, 0x00, 0x10, 0x04, 0x20, 0x12, 0x04, 0x01, 0x11, 0x04, 0x00,
    0x01, 0x04, 0x01, 0x02, 0x04, 0x11, 0x02, 0x04, 0x11, 0x01, 0x04, 0x10, 0x20, 0x04, 0x20, 0x01,
    0x04, 0x22, 0x11, 0x04, 0x00, 0x12, 0x04, 0x20, 0x10, 0x04, 0x22, 0x01, 0x04, 0x01, 0x20, 0x04,
    0x00, 0x21, 0x04, 0x10, 0x11, 0x04, 0x21, 0x10, 0x04, 0x10, 0x22, 0x04, 0x02, 0x03, 0x04, 0x12,
    0x01, 0x04, 0x20, 0x11, 0x04, 0x11, 0x10, 0x04, 0x20, 0x30, 0x04, 0x11, 0x20, 0x04, 0x02, 0x10,
    0x04, 0x22, 0x10, 0x04, 0x11, 0x11, 0x04, 0x30, 0x20, 0x04, 0x30, 0x00, 0x04, 0x01, 0x22, 0x04,
    0x01, 0x12, 0x04, 0x02, 0x11, 0x04, 0x03, 0x02, 0x04, 0x03, 0x00, 0x04, 0x10, 0x21, 0x04, 0x12,
    0x20, 0x04, 0x00, 0x00, 0x04, 0x12, 0x21, 0x04, 0x21, 0x11, 0x04, 0x02, 0x22, 0x04, 0x10, 0x12,
    0x04, 0x31, 0x00, 0x04, 0x20, 0x20, 0x04, 0x00, 0x03, 0x04, 0x02, 0x02, 0x04, 0x22, 0x20, 0x04,
    0x01, 0x21, 0x04, 0x21, 0x02, 0x04, 0x21, 0x12, 0x04, 0x11, 0x22, 0x04, 0x00, 0x30, 0x04, 0x12,
    0x11, 0x04, 0x20, 0x22, 0x04, 0x31, 0x20, 0x04, 0x21, 0x30, 0x04, 0x22, 0x02, 0x04, 0x22, 0x22,
    0x04, 0x20, 0x31, 0x04, 0x13, 0x02, 0x04, 0x03, 0x10, 0x04, 0x11, 0x12, 0x04, 0x00, 0x13, 0x04,
    0x21, 0x01, 0x04, 0x12, 0x03, 0x04, 0x13, 0x00, 0x04, 0x13, 0x10, 0x04, 0x02, 0x13, 0x04, 0x30,
    0x01, 0x04, 0x12, 0x10, 0x04, 0x22, 0x13, 0x04, 0x03, 0x12, 0x04, 0x31, 0x01, 0x04, 0x30, 0x22,
    0x04, 0x00, 0x31, 0x04, 0x01, 0x31, 0x04, 0x02, 0x23, 0x04, 0x01, 0x30, 0x04, 0x11, 0x21, 0x04,
    0x22, 0x21, 0x04, 0x01, 0x13, 0x04, 0x10, 0x03, 0x04, 0x22, 0x03, 0x04, 0x30, 0x21, 0x04, 0x21,
    0x31, 0x04, 0x33, 0x00, 0x04, 0x13, 0x12, 0x04, 0x11, 0x31, 0x04, 0x30, 0x02, 0x04, 0x12, 0x02,
    0x04, 0x11, 0x13, 0x04, 0x12, 0x22, 0x04, 0x20, 0x32, 0x04, 0x10, 0x13, 0x04, 0x22, 0x31, 0x04,
    0x21, 0x20, 0x04, 0x01, 0x33, 0x04, 0x33, 0x10, 0x04, 0x20, 0x13, 0x04, 0x31, 0x22, 0x04, 0x13,
    0x30, 0x04, 0x01, 0x03, 0x04, 0x11, 0x33, 0x04, 0x20, 0x21, 0x04, 0x13, 0x31, 0x04, 0x03, 0x22,
    0x04, 0x31, 0x02, 0x04, 0x00, 0x24, 0x02, 0x00, 0x02, 0x10, 0x02, 0x20, 0x02, 0x30, 0x02, 0x40,
    0x02, 0x50, 0x02, 0x60, 0x02, 0x01, 0x02, 0x11, 0x02, 0x21, 0x02, 0x31, 0x02, 0x41, 0x02, 0x51,
    0x02, 0x61, 0x02, 0x02, 0x02, 0x12, 0x02, 0x22, 0x02, 0x32, 0x02, 0x42, 0x02, 0x52, 0x02, 0x62,
    0x02, 0x03, 0x02, 0x13, 0x02, 0x23, 0x02, 0x33, 0x02, 0x43, 0x02, 0x53, 0x02, 0x63, 0x02, 0x04,
    0x02, 0x14, 0x02, 0x24, 0x02, 0x34, 0x02, 0x44, 0x02, 0x54, 0x02, 0x64, 0x02, 0x05, 0x02, 0x15,
    0x02, 0x25, 0x02, 0x35, 0x02, 0x45, 0x02, 0x55, 0x02, 0x65, 0x02, 0x06, 0x02, 0x16, 0x02, 0x26,
    0x02, 0x36, 0x02, 0x46, 0x02, 0x56, 0x02, 0x66
};

typedef struct {
    uint8_t count;
    uint8_t pairs[4][2];
} tm1_cb_entry;

static void tm1_build_cb(tm1_cb_entry cb[256]) {
    size_t p = 0;
    for (int i = 0; i < 256; ++i) {
        uint8_t nibbles = tm1_cb_raw[p++];
        size_t cnt = (size_t)(nibbles / 2u);
        if (cnt > 4u) cnt = 4u;
        cb[i].count = (uint8_t)cnt;
        size_t nbytes = ((size_t)nibbles + 1u) / 2u;
        for (size_t k = 0; k < cnt && k < 4u; ++k) {
            uint8_t b = tm1_cb_raw[p + k];
            cb[i].pairs[k][0] = (uint8_t)(b >> 4);
            cb[i].pairs[k][1] = (uint8_t)(b & 0x0Fu);
        }
        p += nbytes;
    }
}

static uint32_t tm1_count_norm_pairs(const tm1_cb_entry cb[256], const uint8_t *buf, uint32_t len) {
    uint32_t i = 0, total = 0;
    while (i < len) {
        uint8_t b = buf[i++];
        if (b == 0u) {
            if (i < len) {
                uint8_t b2 = buf[i++];
                if (cb[b2].count > 0u) total += (uint32_t)(cb[b2].count - 1u);
            }
        } else {
            total += cb[b].count;
        }
    }
    return total;
}

typedef struct {
    const tm1_cb_entry *cb;
    const uint8_t *buf;
    uint32_t len;
    uint32_t pos;
    uint8_t q_pairs[4][2];
    uint8_t q_fat[4];
    uint8_t q_idx;
    uint8_t q_len;
} tm1_stream;

static int tm1_refill(tm1_stream *s) {
    if (s->pos >= s->len) return 0;
    uint8_t code = s->buf[s->pos++];
    if (code == 0u) {
        if (s->pos >= s->len) return 0;
        uint8_t b2 = s->buf[s->pos++];
        const tm1_cb_entry *e = &s->cb[b2];
        s->q_len = e->count;
        s->q_idx = 0;
        for (uint8_t k = 0; k < e->count; ++k) {
            s->q_pairs[k][0] = e->pairs[k][0];
            s->q_pairs[k][1] = e->pairs[k][1];
            s->q_fat[k] = (k == 0u) ? 1u : 0u;
        }
    } else {
        const tm1_cb_entry *e = &s->cb[code];
        s->q_len = e->count;
        s->q_idx = 0;
        for (uint8_t k = 0; k < e->count; ++k) {
            s->q_pairs[k][0] = e->pairs[k][0];
            s->q_pairs[k][1] = e->pairs[k][1];
            s->q_fat[k] = 0u;
        }
    }
    return s->q_len > 0u;
}

static int tm1_next_pair(tm1_stream *s, uint8_t *a, uint8_t *b) {
    while (s->q_idx >= s->q_len) {
        if (!tm1_refill(s)) {
            *a = 0;
            *b = 0;
            return 0;
        }
    }
    *a = s->q_pairs[s->q_idx][0];
    *b = s->q_pairs[s->q_idx][1];
    s->q_idx++;
    return 1;
}

static int tm1_peek_fat(tm1_stream *s, uint8_t *a, uint8_t *b) {
    if (s->q_idx < s->q_len) {
        if (!s->q_fat[s->q_idx]) return 0;
        *a = s->q_pairs[s->q_idx][0];
        *b = s->q_pairs[s->q_idx][1];
        s->q_idx++;
        return 1;
    }
    if (s->pos + 1u < s->len && s->buf[s->pos] == 0u) {
        if (tm1_refill(s) && s->q_idx < s->q_len && s->q_fat[s->q_idx]) {
            *a = s->q_pairs[s->q_idx][0];
            *b = s->q_pairs[s->q_idx][1];
            s->q_idx++;
            return 1;
        }
    }
    return 0;
}

static uint32_t tm1_pack_c(int32_t r, int32_t b) {
    uint32_t d = (uint32_t)(r * 0x0400 + b);
    return d + (d << 16);
}

static uint32_t tm1_pack_y(int32_t y0, int32_t y1) {
    uint32_t d0 = (uint32_t)(y0 * 0x0421);
    uint32_t d1 = (uint32_t)(y1 * 0x0421);
    return d0 + (d1 << 16);
}

static uint32_t tm1_next_c(tm1_stream *s, const int16_t cdt[8]) {
    uint8_t a = 0, b = 0;
    if (!tm1_next_pair(s, &a, &b)) return 0u;
    uint32_t delta = tm1_pack_c(cdt[a & 7u], cdt[b & 7u]);
    while (tm1_peek_fat(s, &a, &b)) {
        delta += tm1_pack_c((int32_t)cdt[a & 7u] * 5, (int32_t)cdt[b & 7u] * 5);
    }
    return delta;
}

static uint32_t tm1_next_y(tm1_stream *s, const int16_t ydt[8]) {
    uint8_t a = 0, b = 0;
    if (!tm1_next_pair(s, &a, &b)) return 0u;
    uint32_t delta = tm1_pack_y(ydt[a & 7u], ydt[b & 7u]);
    while (tm1_peek_fat(s, &a, &b)) {
        delta += tm1_pack_y((int32_t)ydt[a & 7u] * 5, (int32_t)ydt[b & 7u] * 5);
    }
    return delta;
}

static uint32_t rgb24_pair_to_555(const uint8_t *rgb) {
    uint32_t p0 = (((uint32_t)(rgb[0] >> 3) & 31u) << 10) |
                  (((uint32_t)(rgb[1] >> 3) & 31u) << 5)  |
                  ((uint32_t)(rgb[2] >> 3) & 31u);
    uint32_t p1 = (((uint32_t)(rgb[3] >> 3) & 31u) << 10) |
                  (((uint32_t)(rgb[4] >> 3) & 31u) << 5)  |
                  ((uint32_t)(rgb[5] >> 3) & 31u);
    return p0 | (p1 << 16);
}

static void rgb555_pair_to_24(uint32_t v, uint8_t *rgb) {
    uint32_t p0 = v & 0xFFFFu;
    uint32_t p1 = (v >> 16) & 0xFFFFu;
    uint8_t r0 = (uint8_t)((p0 >> 10) & 31u);
    uint8_t g0 = (uint8_t)((p0 >> 5) & 31u);
    uint8_t b0 = (uint8_t)(p0 & 31u);
    uint8_t r1 = (uint8_t)((p1 >> 10) & 31u);
    uint8_t g1 = (uint8_t)((p1 >> 5) & 31u);
    uint8_t b1 = (uint8_t)(p1 & 31u);
    rgb[0] = (uint8_t)((r0 << 3) | (r0 >> 2));
    rgb[1] = (uint8_t)((g0 << 3) | (g0 >> 2));
    rgb[2] = (uint8_t)((b0 << 3) | (b0 >> 2));
    rgb[3] = (uint8_t)((r1 << 3) | (r1 >> 2));
    rgb[4] = (uint8_t)((g1 << 3) | (g1 >> 2));
    rgb[5] = (uint8_t)((b1 << 3) | (b1 >> 2));
}

static void decode_tm1_frame(bt_duck_avi *avi, const uint8_t *data, uint32_t size) {
    if (!avi->frame_rgb || !data || size < 14u) return;

    /* No-op frame (comp == 0): keep previous frame untouched */
    if (data[1] == data[2] && data[2] == data[3]) return;

    static tm1_cb_entry cb[256];
    static int cb_init = 0;
    if (!cb_init) {
        tm1_build_cb(cb);
        cb_init = 1;
    }

    uint32_t hdr_len = 0u;
    switch (data[0] & 3u) {
        case 1u: hdr_len = 14u; break;
        case 2u: hdr_len = 22u; break;
        case 3u: hdr_len = 24u; break;
        default: return;
    }
    if (size <= hdr_len) return;

    unsigned w = avi->width;
    unsigned h = avi->height;
    unsigned w2 = w / 2u;
    if (w2 == 0u || h == 0u || w2 > 1024u) return;

    /* 5-bit RGB555 delta tables for TM1 16-bit */
    int16_t ydt15[8];
    int16_t cdt15[8];
    for (int i = 0; i < 8; ++i) {
        ydt15[i] = (int16_t)(avi->tables.ydt[0][i] >> 1);
        cdt15[i] = avi->tables.cdt[0][i];
    }

    unsigned mb_cols = w / 4u;
    unsigned mb_rows = h / 4u;
    unsigned mb_stride = (mb_cols + 7u) / 8u;
    uint32_t mb_size = (uint32_t)(mb_rows * mb_stride);
    uint32_t total_mbs = (uint32_t)(mb_cols * mb_rows);
    uint32_t total_key_pairs = (uint32_t)(w2 * (h + h / 2u));

    int is_key = (avi->frames_decoded == 0u);
    if (!is_key && size >= hdr_len + mb_size) {
        uint32_t n_hl = tm1_count_norm_pairs(cb, data + hdr_len, size - hdr_len);
        uint32_t coded = 0u;
        const uint8_t *mb = data + hdr_len;
        for (unsigned r = 0; r < mb_rows; ++r) {
            for (unsigned c = 0; c < mb_cols; ++c) {
                if (((mb[r * mb_stride + (c / 8u)] >> (c & 7u)) & 1u) == 0u) {
                    coded++;
                }
            }
        }
        if (n_hl >= total_key_pairs && n_hl <= total_key_pairs + 16u && coded < total_mbs) {
            is_key = 1;
        }
    }

    const uint8_t *mb_bits = NULL;
    uint32_t off = hdr_len;
    if (!is_key) {
        if (size < hdr_len + mb_size) return;
        mb_bits = data + off;
        off += mb_size;
    }

    tm1_stream s;
    memset(&s, 0, sizeof(s));
    s.cb = cb;
    s.buf = data + off;
    s.len = size - off;

    uint32_t vert_pred[1024];
    memset(vert_pred, 0, w2 * sizeof(uint32_t));

    for (unsigned y = 0; y < h; ++y) {
        uint32_t hor_pred = 0u;
        int is_even_row = ((y & 1u) == 0u);
        unsigned mb_row = y / 4u;
        uint8_t *row_rgb = avi->frame_rgb + ((size_t)y * w) * 3u;

        for (unsigned x2 = 0; x2 < w2; ++x2) {
            if (mb_bits) {
                unsigned mb_col = x2 / 2u;
                uint8_t bit = (uint8_t)((mb_bits[mb_row * mb_stride + (mb_col / 8u)] >> (mb_col & 7u)) & 1u);
                if (bit == 1u) {
                    uint32_t prev_px = rgb24_pair_to_555(row_rgb + (size_t)x2 * 6u);
                    hor_pred = prev_px - vert_pred[x2];
                    vert_pred[x2] = prev_px;
                    continue;
                }
            }
            if (is_even_row) {
                hor_pred += tm1_next_c(&s, cdt15);
            }
            hor_pred += tm1_next_y(&s, ydt15);
            vert_pred[x2] += hor_pred;
            rgb555_pair_to_24(vert_pred[x2], row_rgb + (size_t)x2 * 6u);
        }
    }
}

static void push_frame(bt_duck_avi *avi, const uint8_t *vdata, uint32_t vsize,
                       const uint8_t *adata, uint32_t asize) {
    if (avi->frame_count >= avi->frame_cap) {
        size_t ncap = avi->frame_cap ? avi->frame_cap * 2u : 256u;
        bt_avi_frame *nf = (bt_avi_frame *)realloc(avi->frames, ncap * sizeof(bt_avi_frame));
        if (!nf) return;
        avi->frames = nf;
        avi->frame_cap = ncap;
    }
    avi->frames[avi->frame_count].video_data = vdata;
    avi->frames[avi->frame_count].video_size = vsize;
    avi->frames[avi->frame_count].audio_data = adata;
    avi->frames[avi->frame_count].audio_size = asize;
    avi->frame_count++;
}

int bt_duck_avi_open_tables(bt_duck_avi *avi, const uint8_t *blob, size_t blob_size,
                            const bt_duck_tm1_tables *tables) {
    if (!avi || !blob || blob_size < 64u) return -1;
    memset(avi, 0, sizeof(*avi));
    if (memcmp(blob, "RIFF", 4) != 0 || memcmp(blob + 8, "AVI ", 4) != 0) return -1;

    if (tables) avi->tables = *tables;
    else bt_duck_tables_defaults(&avi->tables);

    avi->blob = blob;
    avi->blob_size = blob_size;
    avi->width = 280u;
    avi->height = 152u;
    avi->us_per_frame = 66667u;
    avi->pcm_rate = 44100u;
    avi->pcm_channels = 2u;

    size_t pos = 12u;
    size_t total_audio_bytes = 0;

    while (pos + 8u <= blob_size) {
        const uint8_t *ch = blob + pos;
        uint32_t csz = rd_le32(ch + 4);
        size_t cend = pos + 8u + csz;
        if (cend > blob_size) cend = blob_size;

        if (memcmp(ch, "LIST", 4) == 0 && pos + 12u <= blob_size) {
            const uint8_t *ltype = ch + 8;
            if (memcmp(ltype, "hdrl", 4) == 0) {
                size_t p = pos + 12u;
                int in_auds = 0;
                while (p + 8u <= cend) {
                    uint32_t ssz = rd_le32(blob + p + 4);
                    if (memcmp(blob + p, "avih", 4) == 0 && p + 48u <= cend) {
                        avi->us_per_frame = rd_le32(blob + p + 8);
                        avi->width        = rd_le32(blob + p + 40);
                        avi->height       = rd_le32(blob + p + 44);
                    } else if (memcmp(blob + p, "LIST", 4) == 0 && p + 12u <= cend) {
                        p += 12u;
                        continue;
                    } else if (memcmp(blob + p, "strh", 4) == 0 && p + 20u <= cend) {
                        if (memcmp(blob + p + 8, "vids", 4) == 0) {
                            memcpy(avi->vcodec, blob + p + 12, 4);
                            avi->vcodec[4] = '\0';
                            in_auds = 0;
                        } else if (memcmp(blob + p + 8, "auds", 4) == 0) {
                            in_auds = 1;
                        }
                    } else if (memcmp(blob + p, "strf", 4) == 0 && in_auds && p + 20u <= cend) {
                        avi->audio_tag    = rd_le16(blob + p + 8);
                        avi->pcm_channels = rd_le16(blob + p + 10);
                        avi->pcm_rate     = rd_le32(blob + p + 12);
                    }
                    p += 8u + ssz + (ssz & 1u);
                }
            } else if (memcmp(ltype, "movi", 4) == 0) {
                size_t p = pos + 12u;
                const uint8_t *pending_audio = NULL;
                uint32_t pending_audio_sz = 0;
                while (p + 8u <= cend) {
                    uint32_t ssz = rd_le32(blob + p + 4);
                    if (memcmp(blob + p, "LIST", 4) == 0 && p + 12u <= cend) {
                        p += 12u;
                        continue;
                    }
                    if (p + 8u + ssz > cend) break;
                    if (memcmp(blob + p, "01wb", 4) == 0) {
                        pending_audio = blob + p + 8u;
                        pending_audio_sz = ssz;
                        total_audio_bytes += ssz;
                        if (avi->frame_count == 0) {
                            push_frame(avi, NULL, 0, pending_audio, pending_audio_sz);
                            pending_audio = NULL;
                            pending_audio_sz = 0;
                        }
                    } else if (memcmp(blob + p, "00dc", 4) == 0 || memcmp(blob + p, "00db", 4) == 0) {
                        push_frame(avi, blob + p + 8u, ssz, pending_audio, pending_audio_sz);
                        pending_audio = NULL;
                        pending_audio_sz = 0;
                    }
                    p += 8u + ssz + (ssz & 1u);
                }
            }
        }
        pos = cend + (csz & 1u);
    }

    if (avi->width == 0 || avi->width > 640u || avi->height == 0 || avi->height > 480u) {
        bt_duck_avi_close(avi);
        return -1;
    }

    /* Sanitize A/V sync after hdrl parse (INTRO2 / Duck-family @ ~15 fps / 44.1 kHz) */
    if (avi->us_per_frame == 0u || avi->us_per_frame > 1000000u)
        avi->us_per_frame = 66667u;
    if (avi->audio_tag == 0x0062u) {
        /* Saturn DK3 Duck AVIs are always stereo 44100 Hz */
        avi->pcm_rate = 44100u;
        if (avi->pcm_channels == 0u) avi->pcm_channels = 2u;
    } else {
        if (avi->pcm_rate == 0u) avi->pcm_rate = 44100u;
        if (avi->pcm_channels == 0u) avi->pcm_channels = 2u;
    }

    avi->rgba = (uint8_t *)calloc(BT_FB_W * BT_FB_H, 4u);
    avi->frame_rgb_size = (size_t)avi->width * avi->height * 3u;
    avi->frame_rgb = (uint8_t *)calloc(avi->frame_rgb_size, 1u);
    if (!avi->rgba || !avi->frame_rgb) {
        bt_duck_avi_close(avi);
        return -1;
    }

    if (avi->audio_tag == 0x0062u && total_audio_bytes > 0) {
        /* DK3 expands to ~4/3 stereo frames/byte; 2x bytes is a safe upper bound */
        size_t est_frames = total_audio_bytes * 2u;
        if (est_frames < 1024u) est_frames = 1024u;
        avi->pcm = (int16_t *)malloc(est_frames * 2u * sizeof(int16_t));
        if (avi->pcm) {
            size_t total_frames = 0;
            for (unsigned i = 0; i < avi->frame_count; ++i) {
                if (avi->frames[i].audio_data && avi->frames[i].audio_size >= 16u) {
                    size_t avail = est_frames - total_frames;
                    if (avail < 2u) break;
                    size_t got = bt_dk3_decode_packet(avi->frames[i].audio_data,
                                                      avi->frames[i].audio_size,
                                                      avi->pcm + total_frames * 2u, avail);
                    total_frames += got;
                }
            }
            /* pcm_samples = interleaved int16 count (L+R), stereo pairs = total_frames */
            avi->pcm_samples = total_frames * 2u;
        }
    }

    return (avi->frame_count > 0) ? 0 : -1;
}

int bt_duck_avi_open(bt_duck_avi *avi, const uint8_t *blob, size_t blob_size) {
    return bt_duck_avi_open_tables(avi, blob, blob_size, NULL);
}

void bt_duck_avi_close(bt_duck_avi *avi) {
    if (!avi) return;
    free(avi->frames);
    free(avi->rgba);
    free(avi->frame_rgb);
    free(avi->pcm);
    memset(avi, 0, sizeof(*avi));
}

int bt_duck_avi_step(bt_duck_avi *avi) {
    if (!avi || !avi->rgba || avi->cur_frame >= avi->frame_count) {
        if (avi) avi->done = 1;
        return 1;
    }

    while (avi->cur_frame < avi->frame_count && !avi->frames[avi->cur_frame].video_data) {
        avi->cur_frame++;
    }
    if (avi->cur_frame >= avi->frame_count) {
        avi->done = 1;
        return 1;
    }

    const bt_avi_frame *fr = &avi->frames[avi->cur_frame++];
    decode_tm1_frame(avi, fr->video_data, fr->video_size);
    avi->frames_decoded++;

    memset(avi->rgba, 0, BT_FB_W * BT_FB_H * 4u);
    int ox = ((int)BT_FB_W - (int)avi->width) / 2;
    int oy = ((int)BT_FB_H - (int)avi->height) / 2;
    for (unsigned y = 0; y < avi->height; ++y) {
        int dy = oy + (int)y;
        if (dy < 0 || dy >= (int)BT_FB_H) continue;
        for (unsigned x = 0; x < avi->width; ++x) {
            int dx = ox + (int)x;
            if (dx < 0 || dx >= (int)BT_FB_W) continue;
            const uint8_t *s = avi->frame_rgb + ((size_t)y * avi->width + x) * 3u;
            uint8_t *d = avi->rgba + ((size_t)dy * BT_FB_W + (size_t)dx) * 4u;
            d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255u;
        }
    }
    return 0;
}
