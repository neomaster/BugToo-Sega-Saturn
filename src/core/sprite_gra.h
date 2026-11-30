#ifndef BT_SPRITE_GRA_H
#define BT_SPRITE_GRA_H

#include <stddef.h>
#include <stdint.h>

/*
 * Bug Too! Actor/Hero Sprite (.SPR -> .GRA/.SEQ/.COL/.PAL) decoder & blitter.
 *
 * Verified from 0.BIN @ 0x06016E40 (bff_ACTR) and DESERT1.BFF BUGG[0]:
 *   - Sub-item header (0x24 bytes): actor_id, type, flags, payload_size, name
 *   - Directory (at +0x24):
 *       .GRA (+0x0C off, +0x10 sz): frame table (20 B/frame) + FUN_060085d0 compressed 8bpp pixels
 *       .SEQ (+0x20 off, +0x24 sz): u32 seq_count + seq offsets + (u16 frame, u16 ticks) until 0xFFFF
 *       .COL (+0x34 off, +0x38 sz): u32 frame_count + frame offsets + 3D AABB in 16.16 fixed-point
 *       .PAL (+0x48 off, +0x4C sz): 256 x RGB555 big-endian CRAM colors (index 0 = transparent)
 */

#define BT_SEQ_MAX_STEPS 64

typedef struct {
    uint16_t w, h;
    uint16_t hotspot_x, hotspot_y;
    uint32_t unpacked_size;
    uint32_t pixel_offset;
    uint32_t mode;
} bt_spr_frame_info;

typedef struct {
    uint16_t frame;
    uint16_t ticks;
} bt_seq_step;

typedef struct {
    bt_seq_step steps[BT_SEQ_MAX_STEPS];
    uint16_t step_count;
    uint32_t total_ticks;
} bt_spr_seq;

typedef struct {
    float min_x, max_x;
    float min_y, max_y;
    float min_z, max_z;
    int valid;
} bt_col_box;

typedef struct {
    char name[16];
    uint32_t actor_id;
    uint32_t actor_type;
    uint32_t frame_count;
    bt_spr_frame_info *frames;
    uint32_t seq_count;
    bt_spr_seq *seqs;
    bt_col_box *cols; /* array of frame_count 3D AABBs from .COL */
    const uint8_t *pix_blob;
    size_t pix_blob_size;
    uint8_t *gra_copy;
    uint8_t palette[256][4];
    int valid;
} bt_sprite_pack;

int bt_sprite_load(const uint8_t *item, size_t item_size, bt_sprite_pack *out);
void bt_sprite_free(bt_sprite_pack *sp);

/* Resolve frame index for sequence seq_idx at animation tick (falls back safely if no .SEQ). */
uint32_t bt_sprite_seq_frame(const bt_sprite_pack *sp, uint32_t seq_idx, uint32_t tick);

/* Query real .COL 3D hitbox for frame_idx. Returns 1 if valid box present. */
int bt_sprite_col_box(const bt_sprite_pack *sp, uint32_t frame_idx, bt_col_box *out);

int bt_sprite_decode_frame(const bt_sprite_pack *sp, uint32_t frame_idx,
                           uint8_t *out_rgba, size_t out_cap);

void bt_sprite_blit_z(const bt_sprite_pack *sp, uint32_t frame_idx,
                      uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h,
                      int cx, int bottom_y, float depth, float scale, int flip_x);

void bt_sprite_blit(const bt_sprite_pack *sp, uint32_t frame_idx,
                    uint8_t *fb_rgba, unsigned fb_w, unsigned fb_h,
                    int cx, int bottom_y, float scale, int flip_x);

#endif
