#ifndef BT_BFF_H
#define BT_BFF_H

#include <stddef.h>
#include <stdint.h>

/*
 * Bug Too! BFF (Bug File Format) container parser and 0x060085D0 LZ/RLE decompressor.
 *
 * Verified from 0.BIN @ 0x06016AA0 (bff_dispatch) and 0x060085D0 (decomp):
 *   - Each chunk begins with a 208-byte (0xD0) big-endian header:
 *       char     tag[4];     // PRGB, SNDD, BACK, AIAI, BMAP, BUGG, MAGG, SUPR,
 *                            // ACTR, LBIN, PAUS, PASS, PLAY, PSPS
 *       uint32_t count;      // number of sub-items (0..50)
 *       uint32_t sizes[50];  // byte size of each sub-item
 *   - Followed immediately by sum(sizes[0..count-1]) payload bytes.
 *   - File terminates with "EBFFEBFF" (8 bytes).
 */

#define BFF_CHUNK_HDR_SIZE 0xD0u
#define BFF_MAX_SUBITEMS   50u
#define BFF_MAX_CHUNKS     128u

typedef struct {
    char tag[5];
    uint32_t count;
    const uint8_t *items[BFF_MAX_SUBITEMS];
    uint32_t sizes[BFF_MAX_SUBITEMS];
    size_t file_offset;
} bt_bff_chunk;

typedef struct {
    bt_bff_chunk chunks[BFF_MAX_CHUNKS];
    size_t chunk_count;
    int has_ebff;
    size_t bytes_consumed;
} bt_bff_archive;

/* Parse an in-memory BFF buffer. Returns 0 on clean EBFF-terminated parse. */
int bt_bff_parse(const uint8_t *data, size_t size, bt_bff_archive *out);

/* Find the Nth chunk matching 4-char tag (0-based occurrence). NULL if absent. */
const bt_bff_chunk *bt_bff_find(const bt_bff_archive *arch, const char tag[4], size_t occurrence);

/*
 * Exact native implementation of 0.BIN FUN_060085d0 (used by PRGB, BMAP, and GRA sprites).
 * Control byte c:
 *   c == 0x00       : end of stream
 *   0x01 .. 0x3F    : literal run of c bytes
 *   0x40 .. 0x7F    : RLE repeat of (c - 0x40) copies of next byte
 *   0x80 .. 0xFF    : LZ back-reference: b = *src++;
 *                     len  = b & 0x1F;
 *                     dist = (((c << 8) | b) & 0x7FE0) >> 5;
 * Returns decompressed byte count, or 0 on error/overflow.
 */
size_t bt_decomp_85d0(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

#endif
