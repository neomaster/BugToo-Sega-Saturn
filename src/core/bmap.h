#ifndef BT_BMAP_H
#define BT_BMAP_H

#include <stddef.h>
#include <stdint.h>

/*
 * Bug Too! BMAP (.APC + .BUM) 3D World Mesh & Actor Placement loader + Z-buffer rasterizer.
 *
 * Verified from 0.BIN @ 0x06016CB0 (bff_BMAP), 0x06006048 (bmap_init), & 0x06006EE0:
 *   - Outer wrapper:
 *       +0x0C: apc_off, +0x10: apc_sz  (.APC actor placements: u32 count + count * 20 B)
 *       +0x20: bum_off                 (.BUM 3D world mesh)
 *   - .BUM header:
 *       +0x00: uint16 grid_x, uint16 grid_z (each block = 64 world units)
 *       +0x04: quads_off,  +0x08: quad_count  (20 bytes/quad)
 *       +0x14: verts_off,  +0x18: vert_count  (14 bytes/vert)
 *       +0x1C: tex_off,    +0x20: tex_count   (12 bytes/tex)
 *       +0x24: pal_off     (256 x RGB555 big-endian CRAM palette)
 *       +0x2C: cell_grid   (grid_x * grid_z uint16_be starting quad indices; 0xFFFF = empty;
 *                           each cell list terminates at quad with (flags & 0x80))
 */

typedef struct {
    int16_t x, y, z;
} bt_bmap_vert;

typedef struct {
    uint16_t v[4];
    int16_t nx, ny, nz;
    uint16_t attr14;
    uint16_t flags16;
    uint8_t tex_id;
    uint8_t flags;
} bt_bmap_quad;

typedef struct {
    uint32_t actor_id;
    uint32_t flags;
    float x, y, z;
} bt_apc_spawn;

typedef struct {
    uint8_t avg_rgba[4];
    uint8_t *pixels_rgba; /* 64x64 RGBA texture (default pal_bank, raw index 0 -> alpha=0) */
    uint8_t *indices;     /* 64x64 raw palette indices (0 = Saturn VDP1 transparent color-key) */
    uint16_t default_pal_bank;
    uint8_t is_8bpp;
    unsigned w, h;
} bt_bmap_tex;

typedef struct {
    char name[16];
    uint16_t grid_x;
    uint16_t grid_z;
    uint16_t *cell_grid; /* grid_x * grid_z entries; NULL if absent */
    bt_bmap_vert *verts;
    uint32_t vert_count;
    bt_bmap_quad *quads;
    uint32_t quad_count;
    bt_apc_spawn *spawns;
    uint32_t spawn_count;
    bt_bmap_tex *textures;
    uint32_t tex_count;
    uint8_t palette[2048][4];
    uint32_t pal_count;
    int16_t min_x, max_x;
    int16_t min_y, max_y;
    int16_t min_z, max_z;
    int valid;
} bt_bmap;

typedef struct {
    float cam_x, cam_y, cam_z;
    float yaw;
    float pitch;
    float fov;
    int wireframe;
} bt_bmap_camera;

int bt_bmap_decode(const uint8_t *item, size_t item_size, bt_bmap *out);
void bt_bmap_free(bt_bmap *bm);

int bt_bmap_floor_y(const bt_bmap *bm, float wx, float wz, float max_y, float *out_y);
int bt_bmap_raycast(const bt_bmap *bm,
                    float x0, float y0, float z0,
                    float x1, float y1, float z1,
                    float *out_t);
int bt_bmap_raycast_walls(const bt_bmap *bm,
                          float x0, float y0, float z0,
                          float x1, float y1, float z1,
                          float *out_t);
int bt_bmap_wall_blocked(const bt_bmap *bm,
                         float px, float py, float pz,
                         float nx, float nz,
                         float radius, float height);

int bt_bmap_project(const bt_bmap_camera *cam, unsigned fb_w, unsigned fb_h,
                    float wx, float wy, float wz, float *sx, float *sy, float *depth);

/* Shared helper to rasterize a single 3D quad with world offset into Z-buffered RGBA framebuffer. */
void bt_bmap_draw_quad_z(const bt_bmap_vert *verts, uint32_t vert_count,
                         const bt_bmap_quad *q,
                         const bt_bmap_tex *textures, uint32_t tex_count,
                         const bt_bmap_camera *cam,
                         float ox, float oy, float oz,
                         uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h);

/* Rasterize a single 3D quad using both textures and per-quad palette banks from bm. */
void bt_bmap_draw_quad_bm_z(const bt_bmap_vert *verts, uint32_t vert_count,
                            const bt_bmap_quad *q, const bt_bmap *bm,
                            const bt_bmap_camera *cam,
                            float ox, float oy, float oz,
                            uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h);

void bt_bmap_render_z(const bt_bmap *bm, const bt_bmap_camera *cam,
                      uint8_t *fb_rgba, float *zbuf, unsigned fb_w, unsigned fb_h);

void bt_bmap_render(const bt_bmap *bm, const bt_bmap_camera *cam,
                    uint8_t *fb_rgba, unsigned fb_w, unsigned fb_h);

#endif
