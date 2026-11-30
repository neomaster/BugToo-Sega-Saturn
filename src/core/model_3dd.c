#include "model_3dd.h"
#include <stdlib.h>
#include <string.h>

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static int16_t rd_be16s(const uint8_t *p) {
    return (int16_t)rd_be16(p);
}

int bt_model_3dd_load(const uint8_t *item, size_t item_size, bt_model_3dd *out) {
    if (!item || !out || item_size < 0x68u) return -1;
    memset(out, 0, sizeof(*out));

    uint32_t aid        = rd_be32(item + 0);
    uint32_t atype      = rd_be32(item + 4);
    uint32_t payload_sz = rd_be32(item + 12);
    if (atype != 3u) return -1;

    const size_t base = 0x24u;
    if (base + payload_sz > item_size || payload_sz < 0x44u) return -1;
    const uint8_t *sub = item + base;

    uint32_t qoff = rd_be32(sub + 0x00u);
    uint32_t qcnt = rd_be32(sub + 0x04u);
    uint32_t voff = rd_be32(sub + 0x08u);
    uint32_t vcnt = rd_be32(sub + 0x0Cu);

    if (qoff < 0x44u || qcnt == 0 || vcnt == 0 ||
        (size_t)qoff + (size_t)qcnt * 20u > payload_sz ||
        voff >= payload_sz) {
        return -1;
    }

    /* Handle exporter off-by-one vertex counts seen in SPACE1 spcplat8/9.3dd */
    uint32_t max_avail_verts = (uint32_t)((payload_sz - voff) / 14u);
    if (vcnt > max_avail_verts) vcnt = max_avail_verts;
    if (vcnt == 0) return -1;

    out->quads = (bt_bmap_quad *)malloc((size_t)qcnt * sizeof(bt_bmap_quad));
    out->verts = (bt_bmap_vert *)malloc((size_t)vcnt * sizeof(bt_bmap_vert));
    if (!out->quads || !out->verts) {
        bt_model_3dd_free(out);
        return -1;
    }

    out->actor_id = aid;
    memcpy(out->name, item + 24, 12);
    out->name[12] = '\0';
    out->quad_count = qcnt;
    out->vert_count = vcnt;

    for (uint32_t i = 0; i < qcnt; ++i) {
        const uint8_t *qp = sub + qoff + (size_t)i * 20u;
        out->quads[i].v[0] = rd_be16(qp + 0);
        out->quads[i].v[1] = rd_be16(qp + 2);
        out->quads[i].v[2] = rd_be16(qp + 4);
        out->quads[i].v[3] = rd_be16(qp + 6);
        out->quads[i].nx = rd_be16s(qp + 8);
        out->quads[i].ny = rd_be16s(qp + 10);
        out->quads[i].nz = rd_be16s(qp + 12);
        out->quads[i].tex_id = qp[18];
        out->quads[i].flags = qp[19];
        if (out->quads[i].v[0] >= vcnt || out->quads[i].v[1] >= vcnt ||
            out->quads[i].v[2] >= vcnt || out->quads[i].v[3] >= vcnt) {
            bt_model_3dd_free(out);
            return -1;
        }
    }

    out->min_x = 32767; out->max_x = -32768;
    out->min_y = 32767; out->max_y = -32768;
    out->min_z = 32767; out->max_z = -32768;
    for (uint32_t i = 0; i < vcnt; ++i) {
        const uint8_t *vp = sub + voff + (size_t)i * 14u;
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

    out->valid = 1;
    return 0;
}

void bt_model_3dd_free(bt_model_3dd *m) {
    if (!m) return;
    free(m->verts);
    free(m->quads);
    memset(m, 0, sizeof(*m));
}

int bt_model_3dd_top_y(const bt_model_3dd *m, float mx, float my, float mz,
                       float px, float pz, float max_y, float *out_y) {
    if (!m || !m->valid || !out_y) return 0;
    float x0 = mx + (float)m->min_x - 8.0f;
    float x1 = mx + (float)m->max_x + 8.0f;
    float z0 = mz + (float)m->min_z - 8.0f;
    float z1 = mz + (float)m->max_z + 8.0f;
    if (px < x0 || px > x1 || pz < z0 || pz > z1) return 0;

    float top_y = my + (float)m->max_y;
    if (top_y <= max_y + 40.0f) {
        *out_y = top_y;
        return 1;
    }
    return 0;
}

void bt_model_3dd_render_z(const bt_model_3dd *m, const bt_bmap *bm, const bt_bmap_camera *cam,
                           float wx, float wy, float wz,
                           uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h) {
    if (!m || !m->valid || !cam || !fb_rgba) return;
    const bt_bmap_tex *textures = (bm && bm->valid) ? bm->textures : NULL;
    uint32_t tex_count = (bm && bm->valid) ? bm->tex_count : 0u;
    for (uint32_t i = 0; i < m->quad_count; ++i) {
        bt_bmap_draw_quad_z(m->verts, m->vert_count, &m->quads[i],
                            textures, tex_count, cam,
                            wx, wy, wz, fb_rgba, zbuf, fb_w, fb_h);
    }
}
