#include "sprite_gra.h"
#include "bff.h"
#include "prgb.h"
#include <stdlib.h>
#include <string.h>

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int32_t rd_be32s(const uint8_t *p) {
    return (int32_t)rd_be32(p);
}

static uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void parse_seq_section(const uint8_t *seq, size_t seq_sz, bt_sprite_pack *out) {
    if (!seq || seq_sz < 8u) return;
    uint32_t nseq = rd_be32(seq);
    if (nseq == 0 || nseq > 256u || 4u + (size_t)nseq * 4u > seq_sz) return;

    out->seqs = (bt_spr_seq *)calloc(nseq, sizeof(bt_spr_seq));
    if (!out->seqs) return;
    out->seq_count = nseq;

    for (uint32_t i = 0; i < nseq; ++i) {
        uint32_t off = rd_be32(seq + 4u + (size_t)i * 4u);
        if (off >= seq_sz) continue;
        bt_spr_seq *S = &out->seqs[i];
        size_t pos = off;
        while (pos + 4u <= seq_sz && S->step_count < BT_SEQ_MAX_STEPS) {
            uint16_t fr = rd_be16(seq + pos);
            uint16_t tk = rd_be16(seq + pos + 2u);
            pos += 4u;
            if (fr == 0xFFFFu) break;
            if (tk == 0u) tk = 1u;
            if (fr < out->frame_count) {
                S->steps[S->step_count].frame = fr;
                S->steps[S->step_count].ticks = tk;
                S->step_count++;
                S->total_ticks += tk;
            }
        }
    }
}

static void parse_col_section(const uint8_t *col, size_t col_sz, bt_sprite_pack *out) {
    if (!col || col_sz < 8u || out->frame_count == 0) return;
    uint32_t nfr = rd_be32(col);
    if (nfr == 0 || nfr > 2048u || 4u + (size_t)nfr * 4u > col_sz) return;

    out->cols = (bt_col_box *)calloc(out->frame_count, sizeof(bt_col_box));
    if (!out->cols) return;

    uint32_t limit = nfr < out->frame_count ? nfr : out->frame_count;
    for (uint32_t i = 0; i < limit; ++i) {
        uint32_t off = rd_be32(col + 4u + (size_t)i * 4u);
        if ((size_t)off + 28u > col_sz) continue;
        uint32_t box_cnt = rd_be32(col + off);
        if (box_cnt == 0 || box_cnt > 16u) continue;
        /* Confirmed in BUG.COL: box_cnt u32, followed by (x0, y1, z0, x1, y0, z1) in 16.16 fixed-point */
        float a = (float)rd_be32s(col + off + 4u)  / 65536.0f;
        float b = (float)rd_be32s(col + off + 8u)  / 65536.0f;
        float c = (float)rd_be32s(col + off + 12u) / 65536.0f;
        float d = (float)rd_be32s(col + off + 16u) / 65536.0f;
        float e = (float)rd_be32s(col + off + 20u) / 65536.0f;
        float f = (float)rd_be32s(col + off + 24u) / 65536.0f;
        out->cols[i].min_x = a < d ? a : d;
        out->cols[i].max_x = a > d ? a : d;
        out->cols[i].min_y = e < b ? e : b;
        out->cols[i].max_y = e > b ? e : b;
        out->cols[i].min_z = c < f ? c : f;
        out->cols[i].max_z = c > f ? c : f;
        out->cols[i].valid = 1;
    }
}

int bt_sprite_load(const uint8_t *item, size_t item_size, bt_sprite_pack *out) {
    if (!item || !out || item_size < 0x80u) return -1;
    memset(out, 0, sizeof(*out));

    out->actor_id   = rd_be32(item + 0);
    out->actor_type = rd_be32(item + 4);
    uint32_t payload_sz = rd_be32(item + 12);
    memcpy(out->name, item + 24, 12);
    out->name[12] = '\0';

    /* Type 3 = .3DD 3D model actor (not a 2D .GRA sprite sheet) */
    if (out->actor_type == 3u) return -1;

    const size_t base = 0x24u;
    if (base + payload_sz > item_size || payload_sz < 0x50u) return -1;
    const uint8_t *sub = item + base;

    uint32_t gra_off = rd_be32(sub + 0x0C);
    uint32_t gra_sz  = rd_be32(sub + 0x10);
    uint32_t seq_off = rd_be32(sub + 0x20);
    uint32_t seq_sz  = rd_be32(sub + 0x24);
    uint32_t col_off = rd_be32(sub + 0x34);
    uint32_t col_sz  = rd_be32(sub + 0x38);
    uint32_t pal_off = rd_be32(sub + 0x48);
    uint32_t pal_sz  = rd_be32(sub + 0x4C);

    if ((size_t)gra_off + gra_sz > payload_sz || gra_sz < 0x40u) return -1;

    if ((size_t)pal_off + pal_sz <= payload_sz && pal_sz >= 2u) {
        unsigned n = pal_sz / 2u;
        if (n > 256u) n = 256u;
        for (unsigned i = 0; i < n; ++i) {
            bt_rgb555_to_rgba(rd_be16(sub + pal_off + i * 2u), out->palette[i]);
        }
    }
    out->palette[0][3] = 0u;

    const uint8_t *gra = sub + gra_off;
    uint32_t pix_base = rd_be32(gra + 0x18);
    uint32_t nframes  = rd_be32(gra + 0x1C);
    uint32_t tbl_off  = rd_be32(gra + 0x24);

    if (nframes == 0 || nframes > 2048u || pix_base >= gra_sz ||
        (size_t)tbl_off + (size_t)nframes * 20u > gra_sz) {
        return -1;
    }

    out->frames = (bt_spr_frame_info *)malloc((size_t)nframes * sizeof(bt_spr_frame_info));
    out->gra_copy = (uint8_t *)malloc(gra_sz - pix_base);
    if (!out->frames || !out->gra_copy) {
        bt_sprite_free(out);
        return -1;
    }

    memcpy(out->gra_copy, gra + pix_base, gra_sz - pix_base);
    out->pix_blob = out->gra_copy;
    out->pix_blob_size = gra_sz - pix_base;
    out->frame_count = nframes;

    for (uint32_t i = 0; i < nframes; ++i) {
        const uint8_t *fe = gra + tbl_off + (size_t)i * 20u;
        out->frames[i].mode          = rd_be32(fe + 0);
        out->frames[i].unpacked_size = rd_be32(fe + 4);
        out->frames[i].pixel_offset  = rd_be32(fe + 8);
        out->frames[i].w             = rd_be16(fe + 12);
        out->frames[i].h             = rd_be16(fe + 14);
        out->frames[i].hotspot_x     = rd_be16(fe + 16);
        out->frames[i].hotspot_y     = rd_be16(fe + 18);
    }

    if ((size_t)seq_off + seq_sz <= payload_sz && seq_sz >= 8u) {
        parse_seq_section(sub + seq_off, seq_sz, out);
    }
    if ((size_t)col_off + col_sz <= payload_sz && col_sz >= 8u) {
        parse_col_section(sub + col_off, col_sz, out);
    }

    out->valid = 1;
    return 0;
}

void bt_sprite_free(bt_sprite_pack *sp) {
    if (!sp) return;
    free(sp->frames);
    free(sp->seqs);
    free(sp->cols);
    free(sp->gra_copy);
    memset(sp, 0, sizeof(*sp));
}

uint32_t bt_sprite_seq_frame(const bt_sprite_pack *sp, uint32_t seq_idx, uint32_t tick) {
    if (!sp || !sp->valid || sp->frame_count == 0) return 0u;
    if (sp->seqs && sp->seq_count > 0) {
        const bt_spr_seq *S = &sp->seqs[seq_idx % sp->seq_count];
        if (S->step_count > 0 && S->total_ticks > 0) {
            uint32_t t = tick % S->total_ticks;
            uint32_t acc = 0;
            for (uint16_t i = 0; i < S->step_count; ++i) {
                acc += S->steps[i].ticks;
                if (t < acc) return S->steps[i].frame;
            }
            return S->steps[S->step_count - 1u].frame;
        }
    }
    return (tick / 4u) % sp->frame_count;
}

int bt_sprite_col_box(const bt_sprite_pack *sp, uint32_t frame_idx, bt_col_box *out) {
    if (!sp || !sp->valid || !sp->cols || frame_idx >= sp->frame_count || !out) return 0;
    if (!sp->cols[frame_idx].valid) return 0;
    *out = sp->cols[frame_idx];
    return 1;
}

int bt_sprite_decode_frame(const bt_sprite_pack *sp, uint32_t frame_idx,
                           uint8_t *out_rgba, size_t out_cap) {
    if (!sp || !sp->valid || frame_idx >= sp->frame_count || !out_rgba) return -1;
    const bt_spr_frame_info *fi = &sp->frames[frame_idx];
    size_t npix = (size_t)fi->w * fi->h;
    if (npix == 0 || npix * 4u > out_cap || fi->pixel_offset >= sp->pix_blob_size) return -1;

    /* Saturn SH-2 FUN_060085d0 writes to scratch without a dst_cap check; the original
     * Realtime Associates packer emits a 1-byte trailing 0x00 overshoot on ~18% of mode=3
     * sprites (including 42/68 bugtext.spr glyphs and 16/16 HauntFce.spr frames). */
    size_t idx_cap = npix + 64u;
    uint8_t *idx = (uint8_t *)malloc(idx_cap);
    if (!idx) return -1;

    size_t avail = sp->pix_blob_size - fi->pixel_offset;
    size_t got = 0;
    if (fi->mode == 0u) {
        got = (avail >= npix) ? npix : 0u;
        if (got) memcpy(idx, sp->pix_blob + fi->pixel_offset, npix);
    } else {
        got = bt_decomp_85d0(sp->pix_blob + fi->pixel_offset, avail, idx, idx_cap);
    }
    if (got < npix) {
        free(idx);
        return -1;
    }

    for (size_t i = 0; i < npix; ++i) {
        uint8_t c = idx[i];
        memcpy(out_rgba + i * 4u, sp->palette[c], 4u);
    }
    free(idx);
    return 0;
}

void bt_sprite_blit_z(const bt_sprite_pack *sp, uint32_t frame_idx,
                      uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h,
                      int cx, int bottom_y, float depth, float scale, int flip_x) {
    if (!sp || !sp->valid || !fb_rgba || frame_idx >= sp->frame_count) return;
    const bt_spr_frame_info *fi = &sp->frames[frame_idx];
    if (fi->w == 0 || fi->h == 0 || fi->w > 256 || fi->h > 256) return;

    size_t cap = (size_t)fi->w * fi->h * 4u;
    uint8_t *tmp = (uint8_t *)malloc(cap);
    if (!tmp) return;
    if (bt_sprite_decode_frame(sp, frame_idx, tmp, cap) != 0) {
        free(tmp);
        return;
    }

    if (scale < 0.2f) scale = 0.2f;
    if (scale > 3.0f) scale = 3.0f;
    int dw = (int)((float)fi->w * scale);
    int dh = (int)((float)fi->h * scale);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    int x0 = cx - (int)((float)fi->hotspot_x * scale);
    int y0 = bottom_y - (int)((float)fi->hotspot_y * scale);
    float biased_depth = depth - 18.0f;

    for (int dy = 0; dy < dh; ++dy) {
        int py = y0 + dy;
        if (py < 0 || py >= (int)fb_h) continue;
        int sy = (dy * (int)fi->h) / dh;
        for (int dx = 0; dx < dw; ++dx) {
            int px = x0 + dx;
            if (px < 0 || px >= (int)fb_w) continue;
            size_t pidx = (size_t)py * fb_w + (size_t)px;
            if (zbuf && biased_depth >= zbuf[pidx]) continue;
            int sx = (dx * (int)fi->w) / dw;
            if (flip_x) sx = (int)fi->w - 1 - sx;
            const uint8_t *src = tmp + ((size_t)sy * fi->w + (size_t)sx) * 4u;
            if (src[3] == 0) continue;
            if (zbuf) zbuf[pidx] = biased_depth;
            uint8_t *dst = fb_rgba + pidx * 4u;
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = 255u;
        }
    }
    free(tmp);
}

void bt_sprite_blit(const bt_sprite_pack *sp, uint32_t frame_idx,
                    uint8_t *fb_rgba, unsigned fb_w, unsigned fb_h,
                    int cx, int bottom_y, float scale, int flip_x) {
    bt_sprite_blit_z(sp, frame_idx, fb_rgba, NULL, fb_w, fb_h, cx, bottom_y, 0.0f, scale, flip_x);
}
