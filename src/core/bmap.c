#include "bmap.h"
#include "bff.h"
#include "prgb.h"
#include <math.h>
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

static int16_t rd_be16s(const uint8_t *p) {
    return (int16_t)rd_be16(p);
}

int bt_bmap_decode(const uint8_t *item, size_t item_size, bt_bmap *out) {
    if (!item || !out || item_size <= 0x18u) return -1;
    memset(out, 0, sizeof(*out));

    uint32_t comp_sz = rd_be32(item);
    if (comp_sz == 0 || 0x18u + comp_sz > item_size) return -1;
    memcpy(out->name, item + 12, 12);
    out->name[12] = '\0';

    const size_t max_dec = 1536u * 1024u;
    uint8_t *dec = (uint8_t *)malloc(max_dec);
    if (!dec) return -1;
    size_t dec_len = bt_decomp_85d0(item + 0x18u, comp_sz, dec, max_dec);
    if (dec_len < 0x60u) {
        free(dec);
        return -1;
    }

    uint32_t apc_off = rd_be32(dec + 0x0Cu);
    uint32_t apc_sz  = rd_be32(dec + 0x10u);
    if (apc_off >= 0x20u && apc_sz >= 4u && (size_t)apc_off + apc_sz <= dec_len) {
        const uint8_t *apc = dec + apc_off;
        uint32_t scnt = rd_be32(apc);
        if (scnt > 0 && 4u + (size_t)scnt * 20u <= apc_sz && scnt <= 2048u) {
            out->spawns = (bt_apc_spawn *)malloc((size_t)scnt * sizeof(bt_apc_spawn));
            if (out->spawns) {
                out->spawn_count = scnt;
                for (uint32_t i = 0; i < scnt; ++i) {
                    const uint8_t *sp = apc + 4u + (size_t)i * 20u;
                    out->spawns[i].actor_id = rd_be32(sp + 0);
                    out->spawns[i].flags    = rd_be32(sp + 4);
                    out->spawns[i].x        = (float)rd_be32s(sp + 8)  / 65536.0f;
                    out->spawns[i].y        = (float)rd_be32s(sp + 12) / 65536.0f;
                    out->spawns[i].z        = (float)rd_be32s(sp + 16) / 65536.0f;
                }
            }
        }
    }

    uint32_t bum_off = rd_be32(dec + 0x20u);
    if (bum_off + 0x2Cu > dec_len) {
        bt_bmap_free(out);
        free(dec);
        return -1;
    }

    const uint8_t *bum = dec + bum_off;
    size_t bum_len = dec_len - bum_off;

    out->grid_x = rd_be16(bum + 0x00);
    out->grid_z = rd_be16(bum + 0x02);
    uint32_t quad_off = rd_be32(bum + 0x04);
    uint32_t quad_cnt = rd_be32(bum + 0x08);
    uint32_t vtx_off  = rd_be32(bum + 0x14);
    uint32_t vtx_cnt  = rd_be32(bum + 0x18);
    uint32_t tex_off  = rd_be32(bum + 0x1C);
    uint32_t tex_cnt  = rd_be32(bum + 0x20);
    uint32_t pal_off  = rd_be32(bum + 0x24);

    if (quad_cnt == 0 || vtx_cnt == 0 ||
        (size_t)quad_off + (size_t)quad_cnt * 20u > bum_len ||
        (size_t)vtx_off + (size_t)vtx_cnt * 14u > bum_len ||
        (size_t)tex_off + (size_t)tex_cnt * 12u > bum_len) {
        bt_bmap_free(out);
        free(dec);
        return -1;
    }

    /* Load 2D spatial grid at +0x2C (verified across all 6 worlds: grid_x * grid_z uint16_be) */
    size_t grid_cells = (size_t)out->grid_x * (size_t)out->grid_z;
    if (grid_cells > 0 && 0x2Cu + grid_cells * 2u <= quad_off) {
        out->cell_grid = (uint16_t *)malloc(grid_cells * sizeof(uint16_t));
        if (out->cell_grid) {
            for (size_t i = 0; i < grid_cells; ++i) {
                out->cell_grid[i] = rd_be16(bum + 0x2Cu + i * 2u);
            }
        }
    }

    uint32_t pal_cols = (pal_off < bum_len) ? (uint32_t)((bum_len - pal_off) / 2u) : 0u;
    if (pal_cols > 2048u) pal_cols = 2048u;
    out->pal_count = pal_cols;
    if (pal_cols > 0u) {
        for (uint32_t i = 0; i < pal_cols; ++i) {
            bt_rgb555_to_rgba(rd_be16(bum + pal_off + i * 2u), out->palette[i]);
        }
        for (uint32_t i = pal_cols; i < 2048u; ++i) {
            out->palette[i][0] = 0; out->palette[i][1] = 0;
            out->palette[i][2] = 0; out->palette[i][3] = 255u;
        }
    } else {
        out->pal_count = 256u;
        for (unsigned i = 0; i < 256u; ++i) {
            out->palette[i][0] = (uint8_t)i;
            out->palette[i][1] = (uint8_t)i;
            out->palette[i][2] = (uint8_t)i;
            out->palette[i][3] = 255u;
        }
    }

    out->verts = (bt_bmap_vert *)malloc((size_t)vtx_cnt * sizeof(bt_bmap_vert));
    out->quads = (bt_bmap_quad *)malloc((size_t)quad_cnt * sizeof(bt_bmap_quad));
    out->textures = (bt_bmap_tex *)calloc(tex_cnt > 0 ? tex_cnt : 1u, sizeof(bt_bmap_tex));
    if (!out->verts || !out->quads || !out->textures) {
        bt_bmap_free(out);
        free(dec);
        return -1;
    }

    out->vert_count = vtx_cnt;
    out->quad_count = quad_cnt;
    out->tex_count = tex_cnt;

    out->min_x = 32767; out->max_x = -32768;
    out->min_y = 32767; out->max_y = -32768;
    out->min_z = 32767; out->max_z = -32768;
    for (uint32_t i = 0; i < vtx_cnt; ++i) {
        const uint8_t *vp = bum + vtx_off + (size_t)i * 14u;
        int16_t x = rd_be16s(vp + 0);
        int16_t y = rd_be16s(vp + 2);
        int16_t z = rd_be16s(vp + 4);
        out->verts[i].x = x;
        out->verts[i].y = y;
        out->verts[i].z = z;
        if (x < out->min_x) out->min_x = x;
        if (x > out->max_x) out->max_x = x;
        if (y < out->min_y) out->min_y = y;
        if (y > out->max_y) out->max_y = y;
        if (z < out->min_z) out->min_z = z;
        if (z > out->max_z) out->max_z = z;
    }

    for (uint32_t i = 0; i < quad_cnt; ++i) {
        const uint8_t *qp = bum + quad_off + (size_t)i * 20u;
        out->quads[i].v[0] = rd_be16(qp + 0);
        out->quads[i].v[1] = rd_be16(qp + 2);
        out->quads[i].v[2] = rd_be16(qp + 4);
        out->quads[i].v[3] = rd_be16(qp + 6);
        out->quads[i].nx = rd_be16s(qp + 8);
        out->quads[i].ny = rd_be16s(qp + 10);
        out->quads[i].nz = rd_be16s(qp + 12);
        out->quads[i].attr14 = rd_be16(qp + 14);
        out->quads[i].flags16 = rd_be16(qp + 16);
        out->quads[i].tex_id = qp[18];
        out->quads[i].flags = qp[19];
    }

    for (uint32_t ti = 0; ti < tex_cnt; ++ti) {
        const uint8_t *tp = bum + tex_off + (size_t)ti * 12u;
        uint16_t pal_bank = rd_be16(tp + 0);
        uint16_t ttype = rd_be16(tp + 2);
        uint32_t doff = rd_be32(tp + 8);
        uint32_t next_off = (ti + 1u < tex_cnt) ? rd_be32(bum + tex_off + (size_t)(ti + 1u) * 12u + 8u) : pal_off;
        size_t span = (next_off > doff && next_off <= bum_len) ? (size_t)(next_off - doff) : 0u;

        unsigned r_sum = 0, g_sum = 0, b_sum = 0, cnt = 0;
        bt_bmap_tex *T = &out->textures[ti];
        T->w = 64u;
        T->h = 64u;
        T->pixels_rgba = (uint8_t *)malloc(64u * 64u * 4u);

        int is_8bpp = (ttype == 1u || span >= 4096u);
        uint32_t bank_base_4 = (uint32_t)pal_bank * 16u;
        uint32_t bank_base_8 = (uint32_t)pal_bank * 256u;
        uint32_t pmax = (out->pal_count > 0u) ? out->pal_count : 256u;
        if (T->pixels_rgba && span >= 256u && (size_t)doff + span <= bum_len) {
            const uint8_t *td = bum + doff;
            for (unsigned y = 0; y < 64u; ++y) {
                for (unsigned x = 0; x < 64u; ++x) {
                    uint32_t idx = 0u;
                    if (is_8bpp) {
                        size_t o = (size_t)y * 64u + x;
                        if (o < span) idx = (bank_base_8 + td[o]) % pmax;
                    } else {
                        size_t o = ((size_t)y * 64u + x) / 2u;
                        if (o < span) {
                            uint8_t byte = td[o];
                            uint8_t nib = ((x & 1u) == 0) ? (uint8_t)(byte >> 4) : (uint8_t)(byte & 0x0Fu);
                            idx = (bank_base_4 + nib) % pmax;
                        }
                    }
                    const uint8_t *c = out->palette[idx];
                    uint8_t *dst = T->pixels_rgba + ((size_t)y * 64u + x) * 4u;
                    dst[0] = c[0]; dst[1] = c[1]; dst[2] = c[2]; dst[3] = 255u;
                    r_sum += c[0]; g_sum += c[1]; b_sum += c[2]; cnt++;
                }
            }
        }
        if (cnt > 0) {
            T->avg_rgba[0] = (uint8_t)(r_sum / cnt);
            T->avg_rgba[1] = (uint8_t)(g_sum / cnt);
            T->avg_rgba[2] = (uint8_t)(b_sum / cnt);
            T->avg_rgba[3] = 255u;
        } else {
            T->avg_rgba[0] = (uint8_t)(90u + (ti * 37u) % 140u);
            T->avg_rgba[1] = (uint8_t)(70u + (ti * 53u) % 140u);
            T->avg_rgba[2] = (uint8_t)(60u + (ti * 71u) % 140u);
            T->avg_rgba[3] = 255u;
        }
    }

    free(dec);
    out->valid = 1;
    return 0;
}

void bt_bmap_free(bt_bmap *bm) {
    if (!bm) return;
    if (bm->textures) {
        for (uint32_t i = 0; i < bm->tex_count; ++i) {
            free(bm->textures[i].pixels_rgba);
        }
        free(bm->textures);
    }
    free(bm->cell_grid);
    free(bm->verts);
    free(bm->quads);
    free(bm->spawns);
    memset(bm, 0, sizeof(*bm));
}

static void check_quad_floor(const bt_bmap *bm, uint32_t qi, float wx, float wz,
                             float max_y, float *best_y, int *found) {
    if (qi >= bm->quad_count) return;
    const bt_bmap_quad *q = &bm->quads[qi];
    if (q->v[0] >= bm->vert_count || q->v[1] >= bm->vert_count ||
        q->v[2] >= bm->vert_count || q->v[3] >= bm->vert_count) {
        return;
    }
    const bt_bmap_vert *v0 = &bm->verts[q->v[0]];
    const bt_bmap_vert *v1 = &bm->verts[q->v[1]];
    const bt_bmap_vert *v2 = &bm->verts[q->v[2]];
    const bt_bmap_vert *v3 = &bm->verts[q->v[3]];

    int16_t qminx = v0->x, qmaxx = v0->x;
    int16_t qminz = v0->z, qmaxz = v0->z;
    int16_t qminy = v0->y, qmaxy = v0->y;
    const bt_bmap_vert *vs[3] = { v1, v2, v3 };
    for (int k = 0; k < 3; ++k) {
        if (vs[k]->x < qminx) qminx = vs[k]->x;
        if (vs[k]->x > qmaxx) qmaxx = vs[k]->x;
        if (vs[k]->z < qminz) qminz = vs[k]->z;
        if (vs[k]->z > qmaxz) qmaxz = vs[k]->z;
        if (vs[k]->y < qminy) qminy = vs[k]->y;
        if (vs[k]->y > qmaxy) qmaxy = vs[k]->y;
    }
    if (qmaxx - qminx < 16 || qmaxz - qminz < 16) return;
    if (qmaxy - qminy > 64) return;
    if (wx >= (float)qminx - 8.0f && wx <= (float)qmaxx + 8.0f &&
        wz >= (float)qminz - 8.0f && wz <= (float)qmaxz + 8.0f) {
        float fy = (float)qmaxy;
        if (fy <= max_y + 48.0f && fy > *best_y) {
            *best_y = fy;
            *found = 1;
        }
    }
}

int bt_bmap_floor_y(const bt_bmap *bm, float wx, float wz, float max_y, float *out_y) {
    if (!bm || !bm->valid || !out_y) return 0;
    int found = 0;
    float best_y = -1e9f;

    if (bm->cell_grid && bm->grid_x > 0 && bm->grid_z > 0) {
        int gx = (int)floorf(wx / 64.0f);
        int gz = (int)floorf(wz / 64.0f);
        for (int dz = -1; dz <= 1; ++dz) {
            int cz = gz + dz;
            if (cz < 0 || cz >= (int)bm->grid_z) continue;
            for (int dx = -1; dx <= 1; ++dx) {
                int cx = gx + dx;
                if (cx < 0 || cx >= (int)bm->grid_x) continue;
                uint16_t start_qi = bm->cell_grid[(size_t)cz * bm->grid_x + (size_t)cx];
                if (start_qi == 0xFFFFu) continue;
                for (uint32_t qi = start_qi; qi < bm->quad_count; ++qi) {
                    check_quad_floor(bm, qi, wx, wz, max_y, &best_y, &found);
                    if ((bm->quads[qi].flags & 0x80u) != 0) break;
                }
            }
        }
    } else {
        for (uint32_t i = 0; i < bm->quad_count; ++i) {
            check_quad_floor(bm, i, wx, wz, max_y, &best_y, &found);
        }
    }

    if (found) *out_y = best_y;
    return found;
}

int bt_bmap_project(const bt_bmap_camera *cam, unsigned fb_w, unsigned fb_h,
                    float wx, float wy, float wz, float *sx, float *sy, float *depth) {
    float dx = wx - cam->cam_x;
    float dy = wy - cam->cam_y;
    float dz = wz - cam->cam_z;

    float cy = cosf(cam->yaw), syaw = sinf(cam->yaw);
    float cp = cosf(cam->pitch), sp = sinf(cam->pitch);

    float rx = dx * cy + dz * syaw;
    float rz = -dx * syaw + dz * cy;
    float ry = dy * cp - rz * sp;
    float tz = dy * sp + rz * cp;

    if (tz < 12.0f) return 0;
    float inv = cam->fov / tz;
    if (sx) *sx = (float)fb_w * 0.5f + rx * inv;
    if (sy) *sy = (float)fb_h * 0.5f - ry * inv;
    if (depth) *depth = tz;
    return 1;
}

static void draw_line(uint8_t *fb, unsigned w, unsigned h,
                      int x0, int y0, int x1, int y1,
                      uint8_t r, uint8_t g, uint8_t b) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int steps = 0; steps < 640; ++steps) {
        if (x0 >= 0 && x0 < (int)w && y0 >= 0 && y0 < (int)h) {
            uint8_t *p = fb + ((size_t)y0 * w + (size_t)x0) * 4u;
            p[0] = r; p[1] = g; p[2] = b; p[3] = 255u;
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void fill_tri_tex_z(uint8_t *fb, float *zbuf, unsigned w, unsigned h,
                           float x0, float y0, float z0, float u0, float v0,
                           float x1, float y1, float z1, float u1, float v1,
                           float x2, float y2, float z2, float u2, float v2,
                           const bt_bmap_tex *tex, uint8_t shade) {
    float minxf = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    float maxxf = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    float minyf = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    float maxyf = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);

    int minx = (int)floorf(minxf);
    int maxx = (int)ceilf(maxxf);
    int miny = (int)floorf(minyf);
    int maxy = (int)ceilf(maxyf);
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= (int)w) maxx = (int)w - 1;
    if (maxy >= (int)h) maxy = (int)h - 1;
    if (minx > maxx || miny > maxy) return;

    float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (fabsf(area) < 0.5f) return;
    float inv_area = 1.0f / area;

    unsigned tw = (tex && tex->pixels_rgba && tex->w > 0) ? tex->w : 0u;
    unsigned th = (tex && tex->pixels_rgba && tex->h > 0) ? tex->h : 0u;
    unsigned tw_mask = tw > 0 ? (tw - 1u) : 0u;
    unsigned th_mask = th > 0 ? (th - 1u) : 0u;

    for (int py = miny; py <= maxy; ++py) {
        float fy = (float)py + 0.5f;
        for (int px = minx; px <= maxx; ++px) {
            float fx = (float)px + 0.5f;
            float w0 = ((x1 - fx) * (y2 - fy) - (y1 - fy) * (x2 - fx)) * inv_area;
            float w1 = ((x2 - fx) * (y0 - fy) - (y2 - fy) * (x0 - fx)) * inv_area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < -0.001f || w1 < -0.001f || w2 < -0.001f) continue;

            size_t pidx = (size_t)py * w + (size_t)px;
            float pz = w0 * z0 + w1 * z1 + w2 * z2;
            if (zbuf) {
                if (pz >= zbuf[pidx]) continue;
                zbuf[pidx] = pz;
            }

            uint8_t r, g, b;
            if (tw > 0 && th > 0) {
                unsigned tu = (unsigned)((int)((w0 * u0 + w1 * u1 + w2 * u2) * (float)tw_mask)) & tw_mask;
                unsigned tv = (unsigned)((int)((w0 * v0 + w1 * v1 + w2 * v2) * (float)th_mask)) & th_mask;
                const uint8_t *tp = tex->pixels_rgba + ((size_t)tv * tw + tu) * 4u;
                r = (uint8_t)(((unsigned)tp[0] * shade) >> 8);
                g = (uint8_t)(((unsigned)tp[1] * shade) >> 8);
                b = (uint8_t)(((unsigned)tp[2] * shade) >> 8);
            } else if (tex) {
                r = (uint8_t)(((unsigned)tex->avg_rgba[0] * shade) >> 8);
                g = (uint8_t)(((unsigned)tex->avg_rgba[1] * shade) >> 8);
                b = (uint8_t)(((unsigned)tex->avg_rgba[2] * shade) >> 8);
            } else {
                r = shade; g = (uint8_t)(shade * 3 / 4); b = (uint8_t)(shade / 2);
            }
            uint8_t *dst = fb + pidx * 4u;
            dst[0] = r; dst[1] = g; dst[2] = b; dst[3] = 255u;
        }
    }
}

void bt_bmap_draw_quad_z(const bt_bmap_vert *verts, uint32_t vert_count,
                         const bt_bmap_quad *q,
                         const bt_bmap_tex *textures, uint32_t tex_count,
                         const bt_bmap_camera *cam,
                         float ox, float oy, float oz,
                         uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h) {
    if (!verts || !q || !cam || !fb_rgba) return;
    if (q->v[0] >= vert_count || q->v[1] >= vert_count ||
        q->v[2] >= vert_count || q->v[3] >= vert_count) {
        return;
    }

    float qx[4], qy[4], qz[4];
    float zsum = 0.0f;
    int any_in = 0;
    for (int k = 0; k < 4; ++k) {
        const bt_bmap_vert *v = &verts[q->v[k]];
        if (!bt_bmap_project(cam, fb_w, fb_h,
                             (float)v->x + ox, (float)v->y + oy, (float)v->z + oz,
                             &qx[k], &qy[k], &qz[k]) || qz[k] > 1850.0f) {
            return;
        }
        zsum += qz[k];
        if (qx[k] >= -32.0f && qx[k] < (float)fb_w + 32.0f &&
            qy[k] >= -32.0f && qy[k] < (float)fb_h + 32.0f) {
            any_in = 1;
        }
    }
    if (!any_in) return;

    float z_avg = zsum * 0.25f;
    float nlen = sqrtf((float)q->nx * q->nx + (float)q->ny * q->ny + (float)q->nz * q->nz);
    float light = 0.78f;
    if (nlen > 1.0f) {
        float dot = (q->nx * 0.35f + fabsf((float)q->ny) * 0.85f + q->nz * 0.40f) / nlen;
        light = 0.55f + 0.45f * (dot > 0.0f ? dot : -dot * 0.35f);
    }
    float fog = 1.0f - (z_avg / 1900.0f);
    if (fog < 0.35f) fog = 0.35f;
    int sh = (int)(light * fog * 255.0f);
    if (sh < 48) sh = 48;
    if (sh > 255) sh = 255;
    uint8_t shade = (uint8_t)sh;
    const bt_bmap_tex *tex = (textures && q->tex_id < tex_count) ? &textures[q->tex_id] : NULL;

    fill_tri_tex_z(fb_rgba, zbuf, fb_w, fb_h,
                   qx[0], qy[0], qz[0], 0.0f, 0.0f,
                   qx[1], qy[1], qz[1], 1.0f, 0.0f,
                   qx[2], qy[2], qz[2], 1.0f, 1.0f, tex, shade);
    fill_tri_tex_z(fb_rgba, zbuf, fb_w, fb_h,
                   qx[0], qy[0], qz[0], 0.0f, 0.0f,
                   qx[2], qy[2], qz[2], 1.0f, 1.0f,
                   qx[3], qy[3], qz[3], 0.0f, 1.0f, tex, shade);

    if (cam->wireframe) {
        for (int e = 0; e < 4; ++e) {
            int n = (e + 1) & 3;
            draw_line(fb_rgba, fb_w, fb_h,
                      (int)qx[e], (int)qy[e], (int)qx[n], (int)qy[n],
                      80, 240, 140);
        }
    }
}

void bt_bmap_render_z(const bt_bmap *bm, const bt_bmap_camera *cam,
                      uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h) {
    if (!bm || !bm->valid || !cam || !fb_rgba) return;

    if (zbuf) {
        size_t npix = (size_t)fb_w * fb_h;
        for (size_t i = 0; i < npix; ++i) zbuf[i] = 1e9f;
    }

    /* Spatial grid culling aligned with 0.BIN FUN_06006ee0 */
    if (bm->cell_grid && bm->grid_x > 0 && bm->grid_z > 0) {
        float fx = cam->cam_x + sinf(cam->yaw) * 420.0f;
        float fz = cam->cam_z + cosf(cam->yaw) * 420.0f;
        int cgx = (int)floorf(fx / 64.0f);
        int cgz = (int)floorf(fz / 64.0f);
        int rad_cells = 22;
        for (int dz = -rad_cells; dz <= rad_cells; ++dz) {
            int cz = cgz + dz;
            if (cz < 0 || cz >= (int)bm->grid_z) continue;
            for (int dx = -rad_cells; dx <= rad_cells; ++dx) {
                int cx = cgx + dx;
                if (cx < 0 || cx >= (int)bm->grid_x) continue;
                uint16_t start_qi = bm->cell_grid[(size_t)cz * bm->grid_x + (size_t)cx];
                if (start_qi == 0xFFFFu) continue;
                for (uint32_t qi = start_qi; qi < bm->quad_count; ++qi) {
                    const bt_bmap_quad *q = &bm->quads[qi];
                    /* Backface check matching FUN_06006ee0 when flags16 bit 0x0200 (double-sided) is clear */
                    if ((q->flags16 & 0x0200u) == 0u && q->v[0] < bm->vert_count) {
                        const bt_bmap_vert *v0 = &bm->verts[q->v[0]];
                        float vx = (float)v0->x - cam->cam_x;
                        float vy = (float)v0->y - cam->cam_y;
                        float vz = (float)v0->z - cam->cam_z;
                        float dot = vx * (float)q->nx + vy * (float)q->ny + vz * (float)q->nz;
                        if (dot <= -256.0f) {
                            if ((q->flags & 0x80u) != 0) break;
                            continue;
                        }
                    }
                    bt_bmap_draw_quad_z(bm->verts, bm->vert_count, q,
                                        bm->textures, bm->tex_count, cam,
                                        0.0f, 0.0f, 0.0f, fb_rgba, zbuf, fb_w, fb_h);
                    if ((q->flags & 0x80u) != 0) break;
                }
            }
        }
        return;
    }

    for (uint32_t i = 0; i < bm->quad_count; ++i) {
        bt_bmap_draw_quad_z(bm->verts, bm->vert_count, &bm->quads[i],
                            bm->textures, bm->tex_count, cam,
                            0.0f, 0.0f, 0.0f, fb_rgba, zbuf, fb_w, fb_h);
    }
}

void bt_bmap_render(const bt_bmap *bm, const bt_bmap_camera *cam,
                    uint8_t *fb_rgba, unsigned fb_w, unsigned fb_h) {
    float *zbuf = (float *)malloc((size_t)fb_w * fb_h * sizeof(float));
    bt_bmap_render_z(bm, cam, fb_rgba, zbuf, fb_w, fb_h);
    free(zbuf);
}
