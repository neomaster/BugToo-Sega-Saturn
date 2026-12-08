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
        T->indices = (uint8_t *)calloc(64u * 64u, 1u);

        int is_8bpp = (ttype == 1u || span >= 4096u);
        T->default_pal_bank = pal_bank;
        T->is_8bpp = (uint8_t)(is_8bpp ? 1u : 0u);
        uint32_t bank_base_4 = (uint32_t)pal_bank * 16u;
        uint32_t bank_base_8 = (uint32_t)pal_bank * 256u;
        uint32_t pmax = (out->pal_count > 0u) ? out->pal_count : 256u;
        if (T->pixels_rgba && span >= 256u && (size_t)doff + span <= bum_len) {
            const uint8_t *td = bum + doff;
            for (unsigned y = 0; y < 64u; ++y) {
                for (unsigned x = 0; x < 64u; ++x) {
                    uint8_t raw = 0u;
                    uint32_t idx = 0u;
                    if (is_8bpp) {
                        size_t o = (size_t)y * 64u + x;
                        if (o < span) {
                            raw = td[o];
                            idx = (bank_base_8 + (uint32_t)raw) % pmax;
                        }
                    } else {
                        size_t o = ((size_t)y * 64u + x) / 2u;
                        if (o < span) {
                            uint8_t byte = td[o];
                            raw = ((x & 1u) == 0u) ? (uint8_t)(byte >> 4) : (uint8_t)(byte & 0x0Fu);
                            idx = (bank_base_4 + (uint32_t)raw) % pmax;
                        }
                    }
                    if (T->indices) T->indices[(size_t)y * 64u + x] = raw;
                    const uint8_t *c = out->palette[idx];
                    uint8_t *dst = T->pixels_rgba + ((size_t)y * 64u + x) * 4u;
                    dst[0] = c[0];
                    dst[1] = c[1];
                    dst[2] = c[2];
                    dst[3] = (raw == 0u) ? 0u : 255u;
                    if (raw != 0u) {
                        r_sum += c[0];
                        g_sum += c[1];
                        b_sum += c[2];
                        cnt++;
                    }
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
            free(bm->textures[i].indices);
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

static int ray_tri_hit(float ox, float oy, float oz,
                       float dx, float dy, float dz,
                       const bt_bmap_vert *a,
                       const bt_bmap_vert *b,
                       const bt_bmap_vert *c,
                       float max_t, float *out_t) {
    float e1x = (float)b->x - (float)a->x;
    float e1y = (float)b->y - (float)a->y;
    float e1z = (float)b->z - (float)a->z;
    float e2x = (float)c->x - (float)a->x;
    float e2y = (float)c->y - (float)a->y;
    float e2z = (float)c->z - (float)a->z;

    float px = dy * e2z - dz * e2y;
    float py = dz * e2x - dx * e2z;
    float pz = dx * e2y - dy * e2x;
    float det = e1x * px + e1y * py + e1z * pz;
    if (fabsf(det) < 1e-6f) return 0;

    float inv_det = 1.0f / det;
    float tx = ox - (float)a->x;
    float ty = oy - (float)a->y;
    float tz = oz - (float)a->z;
    float u = (tx * px + ty * py + tz * pz) * inv_det;
    if (u < -0.01f || u > 1.01f) return 0;

    float qx = ty * e1z - tz * e1y;
    float qy = tz * e1x - tx * e1z;
    float qz = tx * e1y - ty * e1x;
    float v = (dx * qx + dy * qy + dz * qz) * inv_det;
    if (v < -0.01f || u + v > 1.01f) return 0;

    float t = (e2x * qx + e2y * qy + e2z * qz) * inv_det;
    if (t > 0.001f && t < max_t) {
        *out_t = t;
        return 1;
    }
    return 0;
}

static void raycast_quad(const bt_bmap *bm, uint32_t qi,
                         float ox, float oy, float oz,
                         float dx, float dy, float dz,
                         float rminx, float rmaxx,
                         float rminy, float rmaxy,
                         float rminz, float rmaxz,
                         int walls_only,
                         float *best_t, int *hit) {
    if (qi >= bm->quad_count) return;
    const bt_bmap_quad *q = &bm->quads[qi];
    if (walls_only && abs((int)q->ny) >= 180) return;
    if (q->v[0] >= bm->vert_count || q->v[1] >= bm->vert_count ||
        q->v[2] >= bm->vert_count || q->v[3] >= bm->vert_count) {
        return;
    }
    const bt_bmap_vert *v0 = &bm->verts[q->v[0]];
    const bt_bmap_vert *v1 = &bm->verts[q->v[1]];
    const bt_bmap_vert *v2 = &bm->verts[q->v[2]];
    const bt_bmap_vert *v3 = &bm->verts[q->v[3]];

    int16_t qminx = v0->x, qmaxx = v0->x;
    int16_t qminy = v0->y, qmaxy = v0->y;
    int16_t qminz = v0->z, qmaxz = v0->z;
    const bt_bmap_vert *vs[3] = { v1, v2, v3 };
    for (int k = 0; k < 3; ++k) {
        if (vs[k]->x < qminx) qminx = vs[k]->x;
        if (vs[k]->x > qmaxx) qmaxx = vs[k]->x;
        if (vs[k]->y < qminy) qminy = vs[k]->y;
        if (vs[k]->y > qmaxy) qmaxy = vs[k]->y;
        if (vs[k]->z < qminz) qminz = vs[k]->z;
        if (vs[k]->z > qmaxz) qmaxz = vs[k]->z;
    }
    if (walls_only && (qmaxy - qminy) <= 16) return;
    if ((float)qmaxx < rminx || (float)qminx > rmaxx ||
        (float)qmaxy < rminy || (float)qminy > rmaxy ||
        (float)qmaxz < rminz || (float)qminz > rmaxz) {
        return;
    }
    float t = *best_t;
    if (ray_tri_hit(ox, oy, oz, dx, dy, dz, v0, v1, v2, *best_t, &t)) {
        *best_t = t;
        *hit = 1;
    }
    if (ray_tri_hit(ox, oy, oz, dx, dy, dz, v0, v2, v3, *best_t, &t)) {
        *best_t = t;
        *hit = 1;
    }
}

static int bmap_raycast_impl(const bt_bmap *bm,
                             float x0, float y0, float z0,
                             float x1, float y1, float z1,
                             int walls_only,
                             float *out_t) {
    if (!bm || !bm->valid) return 0;
    float dx = x1 - x0;
    float dy = y1 - y0;
    float dz = z1 - z0;
    float rminx = (x0 < x1 ? x0 : x1) - 4.0f;
    float rmaxx = (x0 > x1 ? x0 : x1) + 4.0f;
    float rminy = (y0 < y1 ? y0 : y1) - 4.0f;
    float rmaxy = (y0 > y1 ? y0 : y1) + 4.0f;
    float rminz = (z0 < z1 ? z0 : z1) - 4.0f;
    float rmaxz = (z0 > z1 ? z0 : z1) + 4.0f;

    float best_t = 1.0f;
    int hit = 0;

    if (bm->cell_grid && bm->grid_x > 0 && bm->grid_z > 0) {
        int gx0 = (int)floorf(rminx / 64.0f) - 1;
        int gx1 = (int)floorf(rmaxx / 64.0f) + 1;
        int gz0 = (int)floorf(rminz / 64.0f) - 1;
        int gz1 = (int)floorf(rmaxz / 64.0f) + 1;
        if (gx0 < 0) gx0 = 0;
        if (gz0 < 0) gz0 = 0;
        if (gx1 >= (int)bm->grid_x) gx1 = (int)bm->grid_x - 1;
        if (gz1 >= (int)bm->grid_z) gz1 = (int)bm->grid_z - 1;
        for (int cz = gz0; cz <= gz1; ++cz) {
            for (int cx = gx0; cx <= gx1; ++cx) {
                uint16_t start_qi = bm->cell_grid[(size_t)cz * bm->grid_x + (size_t)cx];
                if (start_qi == 0xFFFFu) continue;
                for (uint32_t qi = start_qi; qi < bm->quad_count; ++qi) {
                    raycast_quad(bm, qi, x0, y0, z0, dx, dy, dz,
                                 rminx, rmaxx, rminy, rmaxy, rminz, rmaxz,
                                 walls_only, &best_t, &hit);
                    if ((bm->quads[qi].flags & 0x80u) != 0) break;
                }
            }
        }
    } else {
        for (uint32_t qi = 0; qi < bm->quad_count; ++qi) {
            raycast_quad(bm, qi, x0, y0, z0, dx, dy, dz,
                         rminx, rmaxx, rminy, rmaxy, rminz, rmaxz,
                         walls_only, &best_t, &hit);
        }
    }

    if (hit && out_t) *out_t = best_t;
    return hit;
}

int bt_bmap_raycast(const bt_bmap *bm,
                    float x0, float y0, float z0,
                    float x1, float y1, float z1,
                    float *out_t) {
    return bmap_raycast_impl(bm, x0, y0, z0, x1, y1, z1, 0, out_t);
}

int bt_bmap_raycast_walls(const bt_bmap *bm,
                          float x0, float y0, float z0,
                          float x1, float y1, float z1,
                          float *out_t) {
    return bmap_raycast_impl(bm, x0, y0, z0, x1, y1, z1, 1, out_t);
}

static int check_quad_wall(const bt_bmap *bm, uint32_t qi,
                           float nx, float py, float nz,
                           float radius, float height) {
    if (qi >= bm->quad_count) return 0;
    const bt_bmap_quad *q = &bm->quads[qi];
    if (abs((int)q->ny) >= 180) return 0;
    if (q->v[0] >= bm->vert_count || q->v[1] >= bm->vert_count ||
        q->v[2] >= bm->vert_count || q->v[3] >= bm->vert_count) {
        return 0;
    }
    const bt_bmap_vert *v0 = &bm->verts[q->v[0]];
    const bt_bmap_vert *v1 = &bm->verts[q->v[1]];
    const bt_bmap_vert *v2 = &bm->verts[q->v[2]];
    const bt_bmap_vert *v3 = &bm->verts[q->v[3]];

    int16_t qminx = v0->x, qmaxx = v0->x;
    int16_t qminy = v0->y, qmaxy = v0->y;
    int16_t qminz = v0->z, qmaxz = v0->z;
    const bt_bmap_vert *vs[3] = { v1, v2, v3 };
    for (int k = 0; k < 3; ++k) {
        if (vs[k]->x < qminx) qminx = vs[k]->x;
        if (vs[k]->x > qmaxx) qmaxx = vs[k]->x;
        if (vs[k]->y < qminy) qminy = vs[k]->y;
        if (vs[k]->y > qmaxy) qmaxy = vs[k]->y;
        if (vs[k]->z < qminz) qminz = vs[k]->z;
        if (vs[k]->z > qmaxz) qmaxz = vs[k]->z;
    }
    if (qmaxy - qminy <= 8) return 0;
    if ((float)qmaxy <= py + 16.0f || (float)qminy >= py + height) return 0;
    if (nx + radius > (float)qminx && nx - radius < (float)qmaxx &&
        nz + radius > (float)qminz && nz - radius < (float)qmaxz) {
        return 1;
    }
    return 0;
}

int bt_bmap_wall_blocked(const bt_bmap *bm,
                         float px, float py, float pz,
                         float nx, float nz,
                         float radius, float height) {
    if (!bm || !bm->valid) return 0;
    float t = 1.0f;
    if (bt_bmap_raycast(bm, px, py + 24.0f, pz, nx, py + 24.0f, nz, &t) ||
        bt_bmap_raycast(bm, px, py + 44.0f, pz, nx, py + 44.0f, nz, &t)) {
        return 1;
    }
    if (bm->cell_grid && bm->grid_x > 0 && bm->grid_z > 0) {
        int gx = (int)floorf(nx / 64.0f);
        int gz = (int)floorf(nz / 64.0f);
        for (int dz = -1; dz <= 1; ++dz) {
            int cz = gz + dz;
            if (cz < 0 || cz >= (int)bm->grid_z) continue;
            for (int dx = -1; dx <= 1; ++dx) {
                int cx = gx + dx;
                if (cx < 0 || cx >= (int)bm->grid_x) continue;
                uint16_t start_qi = bm->cell_grid[(size_t)cz * bm->grid_x + (size_t)cx];
                if (start_qi == 0xFFFFu) continue;
                for (uint32_t qi = start_qi; qi < bm->quad_count; ++qi) {
                    if (check_quad_wall(bm, qi, nx, py, nz, radius, height)) return 1;
                    if ((bm->quads[qi].flags & 0x80u) != 0) break;
                }
            }
        }
    } else {
        for (uint32_t qi = 0; qi < bm->quad_count; ++qi) {
            if (check_quad_wall(bm, qi, nx, py, nz, radius, height)) return 1;
        }
    }
    return 0;
}

static void bmap_world_to_view(const bt_bmap_camera *cam,
                               float wx, float wy, float wz,
                               float *vx, float *vy, float *vz) {
    float dx = wx - cam->cam_x;
    float dy = wy - cam->cam_y;
    float dz = wz - cam->cam_z;

    float cy = cosf(cam->yaw), syaw = sinf(cam->yaw);
    float cp = cosf(cam->pitch), sp = sinf(cam->pitch);

    float rx = dx * cy + dz * syaw;
    float rz = -dx * syaw + dz * cy;
    *vx = rx;
    *vy = dy * cp - rz * sp;
    *vz = dy * sp + rz * cp;
}

int bt_bmap_project(const bt_bmap_camera *cam, unsigned fb_w, unsigned fb_h,
                    float wx, float wy, float wz, float *sx, float *sy, float *depth) {
    float rx, ry, tz;
    bmap_world_to_view(cam, wx, wy, wz, &rx, &ry, &tz);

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
                           const bt_bmap_tex *tex, uint8_t shade,
                           const uint8_t (*palette)[4], uint32_t pal_count,
                           uint8_t pal_bank) {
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
    if (fabsf(area) < 0.25f) return;
    float inv_area = 1.0f / area;

    float iz0 = 1.0f / z0;
    float iz1 = 1.0f / z1;
    float iz2 = 1.0f / z2;
    float u0z = u0 * iz0, v0z = v0 * iz0;
    float u1z = u1 * iz1, v1z = v1 * iz1;
    float u2z = u2 * iz2, v2z = v2 * iz2;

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

            float iz = w0 * iz0 + w1 * iz1 + w2 * iz2;
            if (iz <= 1e-6f) continue;
            float pz = 1.0f / iz;
            size_t pidx = (size_t)py * w + (size_t)px;
            if (zbuf && pz >= zbuf[pidx]) continue;

            uint8_t r, g, b;
            if (tw > 0 && th > 0) {
                float uf = (w0 * u0z + w1 * u1z + w2 * u2z) * pz;
                float vf = (w0 * v0z + w1 * v1z + w2 * v2z) * pz;
                int iui = (int)(uf * (float)tw_mask + 0.5f);
                int ivi = (int)(vf * (float)th_mask + 0.5f);
                if (iui < 0) iui = 0; else if ((unsigned)iui > tw_mask) iui = (int)tw_mask;
                if (ivi < 0) ivi = 0; else if ((unsigned)ivi > th_mask) ivi = (int)th_mask;
                size_t tofs = (size_t)(unsigned)ivi * tw + (unsigned)iui;
                if (palette && pal_count > 0u && tex->indices) {
                    uint8_t raw = tex->indices[tofs];
                    if (raw == 0u) continue;
                    uint32_t base = (uint32_t)pal_bank * (tex->is_8bpp ? 256u : 16u);
                    const uint8_t *c = palette[(base + (uint32_t)raw) % pal_count];
                    r = (uint8_t)(((unsigned)c[0] * shade) >> 8);
                    g = (uint8_t)(((unsigned)c[1] * shade) >> 8);
                    b = (uint8_t)(((unsigned)c[2] * shade) >> 8);
                } else {
                    const uint8_t *tp = tex->pixels_rgba + tofs * 4u;
                    if (tp[3] == 0u) continue;
                    r = (uint8_t)(((unsigned)tp[0] * shade) >> 8);
                    g = (uint8_t)(((unsigned)tp[1] * shade) >> 8);
                    b = (uint8_t)(((unsigned)tp[2] * shade) >> 8);
                }
            } else if (tex) {
                r = (uint8_t)(((unsigned)tex->avg_rgba[0] * shade) >> 8);
                g = (uint8_t)(((unsigned)tex->avg_rgba[1] * shade) >> 8);
                b = (uint8_t)(((unsigned)tex->avg_rgba[2] * shade) >> 8);
            } else {
                r = shade; g = (uint8_t)(shade * 3 / 4); b = (uint8_t)(shade / 2);
            }
            if (zbuf) zbuf[pidx] = pz;
            uint8_t *dst = fb + pidx * 4u;
            dst[0] = r; dst[1] = g; dst[2] = b; dst[3] = 255u;
        }
    }
}

typedef struct {
    float vx, vy, vz, u, v;
} bmap_clip_vert;

static void draw_clipped_tri_z(const bmap_clip_vert tri[3],
                               const bt_bmap_camera *cam,
                               const bt_bmap_tex *tex, uint8_t shade,
                               const uint8_t (*palette)[4], uint32_t pal_count,
                               uint8_t pal_bank,
                               uint8_t *fb_rgba, float *zbuf,
                               unsigned fb_w, unsigned fb_h) {
    const float near_z = 16.0f;
    bmap_clip_vert poly[6];
    int n = 0;

    for (int i = 0; i < 3; ++i) {
        const bmap_clip_vert *cur = &tri[i];
        const bmap_clip_vert *nxt = &tri[(i + 1) % 3];
        int cin = (cur->vz >= near_z);
        int nin = (nxt->vz >= near_z);
        if (cin) poly[n++] = *cur;
        if (cin != nin) {
            float t = (near_z - cur->vz) / (nxt->vz - cur->vz);
            bmap_clip_vert mid;
            mid.vx = cur->vx + (nxt->vx - cur->vx) * t;
            mid.vy = cur->vy + (nxt->vy - cur->vy) * t;
            mid.vz = near_z;
            mid.u  = cur->u + (nxt->u - cur->u) * t;
            mid.v  = cur->v + (nxt->v - cur->v) * t;
            poly[n++] = mid;
        }
    }
    if (n < 3) return;

    float sx[6], sy[6], sz[6];
    int any_in = 0;
    int all_far = 1;
    for (int i = 0; i < n; ++i) {
        float inv = cam->fov / poly[i].vz;
        sx[i] = (float)fb_w * 0.5f + poly[i].vx * inv;
        sy[i] = (float)fb_h * 0.5f - poly[i].vy * inv;
        sz[i] = poly[i].vz;
        if (poly[i].vz <= 2800.0f) all_far = 0;
        if (sx[i] >= -64.0f && sx[i] < (float)fb_w + 64.0f &&
            sy[i] >= -64.0f && sy[i] < (float)fb_h + 64.0f) {
            any_in = 1;
        }
    }
    if (!any_in || all_far) return;

    for (int i = 1; i + 1 < n; ++i) {
        fill_tri_tex_z(fb_rgba, zbuf, fb_w, fb_h,
                       sx[0], sy[0], sz[0], poly[0].u, poly[0].v,
                       sx[i], sy[i], sz[i], poly[i].u, poly[i].v,
                       sx[i + 1], sy[i + 1], sz[i + 1], poly[i + 1].u, poly[i + 1].v,
                       tex, shade, palette, pal_count, pal_bank);
    }
}

static void bmap_draw_quad_pal_z(const bt_bmap_vert *verts, uint32_t vert_count,
                               const bt_bmap_quad *q,
                               const bt_bmap_tex *textures, uint32_t tex_count,
                               const uint8_t (*palette)[4], uint32_t pal_count,
                               const bt_bmap_camera *cam,
                               float ox, float oy, float oz,
                               uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h) {
    if (!verts || !q || !cam || !fb_rgba) return;
    if (q->v[0] >= vert_count || q->v[1] >= vert_count ||
        q->v[2] >= vert_count || q->v[3] >= vert_count) {
        return;
    }

    static const float ku[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
    static const float kv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    bmap_clip_vert qv[4];
    float zsum = 0.0f;
    int any_in_front = 0;
    for (int k = 0; k < 4; ++k) {
        const bt_bmap_vert *v = &verts[q->v[k]];
        bmap_world_to_view(cam, (float)v->x + ox, (float)v->y + oy, (float)v->z + oz,
                           &qv[k].vx, &qv[k].vy, &qv[k].vz);
        qv[k].u = ku[k];
        qv[k].v = kv[k];
        if (qv[k].vz >= 16.0f) any_in_front = 1;
        zsum += (qv[k].vz > 16.0f ? qv[k].vz : 16.0f);
    }
    if (!any_in_front) return;

    float z_avg = zsum * 0.25f;
    if (z_avg > 2800.0f) return;

    float nlen = sqrtf((float)q->nx * q->nx + (float)q->ny * q->ny + (float)q->nz * q->nz);
    float light = 0.78f;
    if (nlen > 1.0f) {
        float dot = (q->nx * 0.35f + fabsf((float)q->ny) * 0.85f + q->nz * 0.40f) / nlen;
        light = 0.55f + 0.45f * (dot > 0.0f ? dot : -dot * 0.35f);
    }
    float fog = 1.0f - (z_avg / 2400.0f);
    if (fog < 0.35f) fog = 0.35f;
    int sh = (int)(light * fog * 255.0f);
    if (sh < 48) sh = 48;
    if (sh > 255) sh = 255;
    uint8_t shade = (uint8_t)sh;
    const bt_bmap_tex *tex = (textures && q->tex_id < tex_count) ? &textures[q->tex_id] : NULL;
    uint8_t pal_bank = (uint8_t)(q->flags & 0x7Fu);

    bmap_clip_vert t0[3] = { qv[0], qv[1], qv[2] };
    bmap_clip_vert t1[3] = { qv[0], qv[2], qv[3] };
    draw_clipped_tri_z(t0, cam, tex, shade, palette, pal_count, pal_bank, fb_rgba, zbuf, fb_w, fb_h);
    draw_clipped_tri_z(t1, cam, tex, shade, palette, pal_count, pal_bank, fb_rgba, zbuf, fb_w, fb_h);

    if (cam->wireframe) {
        float sx[4], sy[4], sz[4];
        int all_ok = 1;
        for (int e = 0; e < 4; ++e) {
            if (qv[e].vz < 16.0f) { all_ok = 0; break; }
            float inv = cam->fov / qv[e].vz;
            sx[e] = (float)fb_w * 0.5f + qv[e].vx * inv;
            sy[e] = (float)fb_h * 0.5f - qv[e].vy * inv;
            sz[e] = qv[e].vz;
        }
        (void)sz;
        if (all_ok) {
            for (int e = 0; e < 4; ++e) {
                int n = (e + 1) & 3;
                draw_line(fb_rgba, fb_w, fb_h, (int)sx[e], (int)sy[e], (int)sx[n], (int)sy[n], 80, 240, 140);
            }
        }
    }
}

void bt_bmap_draw_quad_z(const bt_bmap_vert *verts, uint32_t vert_count,
                         const bt_bmap_quad *q,
                         const bt_bmap_tex *textures, uint32_t tex_count,
                         const bt_bmap_camera *cam,
                         float ox, float oy, float oz,
                         uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h) {
    bmap_draw_quad_pal_z(verts, vert_count, q, textures, tex_count, NULL, 0u,
                         cam, ox, oy, oz, fb_rgba, zbuf, fb_w, fb_h);
}

void bt_bmap_draw_quad_bm_z(const bt_bmap_vert *verts, uint32_t vert_count,
                            const bt_bmap_quad *q, const bt_bmap *bm,
                            const bt_bmap_camera *cam,
                            float ox, float oy, float oz,
                            uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h) {
    const bt_bmap_tex *textures = (bm && bm->valid) ? bm->textures : NULL;
    uint32_t tex_count = (bm && bm->valid) ? bm->tex_count : 0u;
    const uint8_t (*palette)[4] = (bm && bm->valid && bm->pal_count > 0u) ? bm->palette : NULL;
    uint32_t pal_count = (bm && bm->valid) ? bm->pal_count : 0u;
    bmap_draw_quad_pal_z(verts, vert_count, q, textures, tex_count, palette, pal_count,
                         cam, ox, oy, oz, fb_rgba, zbuf, fb_w, fb_h);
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
                    /* Backface check matching FUN_06006ee0 when flags16 bit 0x0200 (double-sided) is clear,
                     * with bit 0x0080 (DAT_06007174 = 0x0080) flipping the Z delta sign. */
                    if ((q->flags16 & 0x0200u) == 0u && q->v[0] < bm->vert_count) {
                        const bt_bmap_vert *v0 = &bm->verts[q->v[0]];
                        float vx = (float)v0->x - cam->cam_x;
                        float vy = (float)v0->y - cam->cam_y;
                        float vz = (float)v0->z - cam->cam_z;
                        if ((q->flags16 & 0x0080u) != 0u) vz = -vz;
                        float dot = vx * (float)q->nx + vy * (float)q->ny + vz * (float)q->nz;
                        if (dot <= -256.0f) {
                            if ((q->flags & 0x80u) != 0) break;
                            continue;
                        }
                    }
                    bmap_draw_quad_pal_z(bm->verts, bm->vert_count, q,
                                         bm->textures, bm->tex_count,
                                         bm->palette, bm->pal_count, cam,
                                         0.0f, 0.0f, 0.0f, fb_rgba, zbuf, fb_w, fb_h);
                    if ((q->flags & 0x80u) != 0) break;
                }
            }
        }
        return;
    }

    for (uint32_t i = 0; i < bm->quad_count; ++i) {
        bmap_draw_quad_pal_z(bm->verts, bm->vert_count, &bm->quads[i],
                             bm->textures, bm->tex_count,
                             bm->palette, bm->pal_count, cam,
                             0.0f, 0.0f, 0.0f, fb_rgba, zbuf, fb_w, fb_h);
    }
}

void bt_bmap_render(const bt_bmap *bm, const bt_bmap_camera *cam,
                    uint8_t *fb_rgba, unsigned fb_w, unsigned fb_h) {
    float *zbuf = (float *)malloc((size_t)fb_w * fb_h * sizeof(float));
    bt_bmap_render_z(bm, cam, fb_rgba, zbuf, fb_w, fb_h);
    free(zbuf);
}
