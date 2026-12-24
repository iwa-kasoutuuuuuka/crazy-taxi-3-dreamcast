/* ctpack.h - Crazy Taxi 3 Dreamcast city pack (.pak), little-endian, version 1.
 * Specification: docs/DCPACK.md.  Writer: tools/dc/convert_city.py. */
#ifndef CTPACK_H
#define CTPACK_H

#include <stddef.h>
#include <stdint.h>

#define CTPK_MAGIC        0x4B505443u   /* "CTPK" */
#define CTPK_CHUNK_MAGIC  0x4B4E4843u   /* "CHNK" */
#define CTPK_VERSION      1
#define CTPK_SECTOR       2048
#define CTPK_NO_TEXTURE   0xFFFFu
#define CTPK_STRIP_END    0x8000u       /* bit 15 of an index: last vertex of the strip */
#define CTPK_INDEX_MASK   0x7FFFu

enum { CTPK_LIST_OP = 0, CTPK_LIST_PT = 1, CTPK_LIST_TR = 2 };

/* ctpk_mesh_t.uv_mode: same bit order as TSP bits 18..15 */
#define CTPK_UV_CLAMP_V   1
#define CTPK_UV_CLAMP_U   2
#define CTPK_UV_FLIP_V    4
#define CTPK_UV_FLIP_U    8

/* ctpk_mesh_t.flags */
#define CTPK_MESH_LIT 2u                /* moving things: the light of the place acts on it (light.h) */
#define CTPK_MESH_TWO_SIDED 1u          /* otherwise back faces are culled */
#define CTPK_MESH_RANGE_Z 4u            /* .sky only: reserved (if not 0) is about z, not x */
#define CTPK_MESH_LATTICE 8u            /* .sky only: walls of bars, drawn as polygons near the camera (scenery.c); 16: the second picture */
#define CTPK_MESH_LATTICE2 16u

typedef struct {
    uint32_t magic;
    uint16_t version, header_size;
    char     city[4];                   /* "ac", "lv", "sa", zero padded */
    uint32_t file_size;
    uint32_t chunk_count, chunk_dir_offset;
    uint32_t texture_count, texture_dir_offset;
    uint32_t texture_data_offset, texture_data_size;
    uint32_t chunk_data_offset;
    uint32_t max_chunk_size;            /* bytes, before sector padding */
    uint32_t max_chunk_meshes;
    uint32_t pt_alpha_ref;              /* value for the global punch-through reference */
    uint32_t texture_dir_size, chunk_dir_size;
    float    draw_distance;
    float    bbox_min[3], bbox_max[3];
    float    sun_dir[3], sun_scale, ambient_scale, emissive_scale;  /* baked in; information only */
    uint32_t reserved[3];
} ctpk_header_t;

typedef struct {
    float    origin[3], scale;          /* world = origin + pos * scale */
    float    half[3], radius;           /* box half size and bounding sphere, both around origin */
    uint32_t offset, size, id;          /* file offset (2048 aligned), size (32 aligned), Xbox object id */
    uint16_t mesh_count, object_index;
    uint32_t vertex_count, index_count, triangle_count, reserved;
} ctpk_dir_t;

typedef struct {
    uint32_t offset, size;              /* relative to texture_data_offset, offset 32 aligned */
    uint32_t tcw;                       /* PVR2 TCW with a zero address: OR in (vram_address & 0x7FFFFF) >> 3 */
    uint32_t reserved0;
    uint16_t width, height;
    uint16_t source_index;              /* entry in the original .art */
    uint16_t format;                    /* 0 ARGB1555, 1 RGB565, 2 ARGB4444 */
    uint8_t  vq, mipmapped;
    uint16_t mip_adjust;                /* TSP mip-map D adjust, unit 1/4 */
    uint32_t reserved1;
} ctpk_texture_t;

typedef struct {
    uint32_t magic;
    uint16_t mesh_count, op_count, pt_count, tr_count;   /* meshes are stored OP, PT, TR */
    uint32_t vertex_offset, index_offset;                /* from the start of the chunk */
    uint32_t vertex_count, index_count;
    uint32_t size;
} ctpk_chunk_t;

typedef struct {
    int16_t  center[3];                 /* bounding sphere in chunk units (multiply by scale) */
    uint16_t radius;
    float    u_scale, v_scale;          /* powers of two: uv = stored * scale */
    uint32_t first_vertex, first_index;
    uint16_t vertex_count, index_count; /* indices are relative to first_vertex */
    uint16_t texture;                   /* CTPK_NO_TEXTURE = untextured */
    uint8_t  list, src_blend, dst_blend;/* blend values = PVR2 encoding */
    uint8_t  tex_env;                   /* 0 replace, 1 modulate, 2 decal, 3 modulate alpha */
    uint8_t  uv_mode, z_bias;           /* z_bias 0..16, larger = nearer */
    uint16_t strip_count, triangle_count;
    uint32_t flags, reserved;           /* flags 1 two-sided, 2 lit; reserved: colour of a lit mesh, set by cd_ready_chunk(); in a .sky two int16: drawn while first <= camera - place < second (0 = always) */
} ctpk_mesh_t;

typedef struct {
    int16_t  x, y, z;
    uint16_t rgb565;
    int16_t  u, v;
    uint8_t  alpha;
    int8_t   nx, ny, nz;                /* normal * 127 */
} ctpk_vertex_t;
typedef uint32_t __attribute__((may_alias)) ctpk_argb_t;  /* the finished colour over alpha and normal of a vertex; memcpy() from there would be a call, the compiler sees a byte pointer */
#define CTPK_ARGB(v) (*(ctpk_argb_t *)(void *)&(v)->alpha)

#if defined(__cplusplus)
#define CTPK_ASSERT(c, m) static_assert(c, m)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define CTPK_ASSERT(c, m) _Static_assert(c, m)
#else
#define CTPK_CAT2(a, b) a##b
#define CTPK_CAT(a, b) CTPK_CAT2(a, b)
#define CTPK_ASSERT(c, m) typedef char CTPK_CAT(ctpk_assert_, __LINE__)[(c) ? 1 : -1]
#endif

CTPK_ASSERT(sizeof(ctpk_header_t) == 128, "header size");
CTPK_ASSERT(sizeof(ctpk_dir_t) == 64, "chunk directory entry size");
CTPK_ASSERT(sizeof(ctpk_texture_t) == 32, "texture entry size");
CTPK_ASSERT(sizeof(ctpk_chunk_t) == 32, "chunk header size");
CTPK_ASSERT(sizeof(ctpk_mesh_t) == 48, "mesh size");
CTPK_ASSERT(sizeof(ctpk_vertex_t) == 16, "vertex size");
CTPK_ASSERT(offsetof(ctpk_header_t, draw_distance) == 64, "draw_distance offset");
CTPK_ASSERT(offsetof(ctpk_dir_t, offset) == 32, "dir.offset offset");
CTPK_ASSERT(offsetof(ctpk_texture_t, width) == 16, "texture.width offset");
CTPK_ASSERT(offsetof(ctpk_chunk_t, vertex_offset) == 12, "chunk.vertex_offset offset");
CTPK_ASSERT(offsetof(ctpk_mesh_t, first_vertex) == 16, "mesh.first_vertex offset");
CTPK_ASSERT(offsetof(ctpk_mesh_t, texture) == 28, "mesh.texture offset");
CTPK_ASSERT(offsetof(ctpk_mesh_t, strip_count) == 36, "mesh.strip_count offset");
CTPK_ASSERT(offsetof(ctpk_mesh_t, flags) == 40, "mesh.flags offset");
CTPK_ASSERT(offsetof(ctpk_vertex_t, u) == 8, "vertex.u offset");

#endif
