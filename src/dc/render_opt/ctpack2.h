/* ctpack2.h - city pack version 2: same header, chunk directory and texture table as ctpack.h; only the chunks differ.
 * Specification: docs/RENDER.md.  Writer: tools/dc/convert_city2.py (from a version 1 pack). */
#ifndef CTPACK2_H
#define CTPACK2_H
#include "ctpack.h"
#define CTPK2_VERSION     2
#define CTPK2_CHUNK_MAGIC 0x324E4843u   /* "CHN2" */

typedef struct {                        /* 32 B */
    uint32_t magic;
    uint16_t mesh_count, op_count, pt_count, tr_count;      /* meshes are stored OP, PT, TR */
    uint32_t cluster_offset, vertex_offset;                 /* from the start of the chunk; vertices 32 B aligned */
    uint32_t cluster_count, vertex_count, size;
} ctpk2_chunk_t;

#define CTPK2_TWO_SIDED 1u
#define CTPK2_TEXTURED  2u
#define CTPK2_PAINT     4u              /* convert_parts2.py: the texture has colour variants, see cd_textures() */
#define CTPK2_PAINT1    8u              /* the same, but the colours start at paint 1 (2 or 3 colours, the taxi's is not among them) */
#define CTPK2_SWAP      CTPK2_PAINT     /* in a chunk of a city or stage, where nothing is painted: set by cd_swap_chunk(). Never in the file */
#define CTPK2_LIT       16u             /* moving things: the light of the place acts on it. In the file only a mark */
#define CTPK2_ZONES     64u             /* reserved = zones of the course in which the mesh is drawn, elsewhere others hide it (tools/gpu/leaf_zones.py) */
#define CTPK2_SUM       128u            /* picture + colour in place of picture * colour; reserved 1: a + b - a * b (tools/gpu/glass_sum.py) */
#define CTPK2_HUE       32u             /* set by cd_light_chunk(): argb of the vertices is a float brightness, the colour is tri_ratio << 16 | reserved */
typedef struct {                        /* 32 B = one cache line */
    int16_t  center[3];                 /* bounding sphere, chunk units */
    uint16_t radius;
    uint32_t tsp;                       /* complete PVR2 TSP word */
    uint32_t tcw;                       /* in the file: texture number; cd_fix_chunk() replaces it by the TCW word */
    uint32_t first_vertex;
    int8_t   u_exp, v_exp;              /* uv = stored * 2^exp */
    uint8_t  flags, z_bias;
    uint16_t first_cluster, cluster_count;
    uint16_t tri_ratio, reserved;       /* triangles = vertices * tri_ratio / 65536 (statistics only) */
} ctpk2_mesh_t;

typedef struct {                        /* 16 B; vertices of consecutive clusters follow each other */
    int16_t  center[3];
    uint16_t radius;
    int8_t   n[3];                      /* mean normal * 127 */
    uint8_t  spread;                    /* * 1/255: largest |triangle normal - n|; 255 with n = 0: never a back face */
    uint16_t offset;                    /* largest depth of a triangle plane behind the centre */
    uint16_t vertex_count;
} ctpk2_cluster_t;                      /* hidden when, with v = eye - center:  n.v + spread * |v| + offset < 0 */

typedef struct {                        /* 16 B, in strip order, no index list */
    int16_t  x, y, z;
    uint16_t cmd;                       /* upper half of the TA command: 0xE000, or 0xF000 for the last vertex of a strip */
    int16_t  u, v;
    uint32_t argb;
} ctpk2_vertex_t;

#define CTPK2_LIGHT_MAGIC 0x4554494Cu   /* "LITE" */
typedef struct {                        /* 32 B, on the first multiple of 32 behind the vertices of some chunks (tools/look/city_light.py): what the light does to them, for li_city() */
    uint32_t magic;
    uint16_t entries, zero;
    int16_t  light[6];                  /* the light its vertices have, * 256; in the file 0x7fff = that of the places they are at */
    uint32_t pad[3];
    struct { uint8_t s[3], a[3], d[3], t[3]; } e[];     /* r g b: colour = min(t, s + a * ambient + d * diffuse). Then one byte per vertex: its entry */
} ctpk2_light_t;

CTPK_ASSERT(sizeof(ctpk2_light_t) == 32, "light size");
CTPK_ASSERT(sizeof(ctpk2_chunk_t) == 32, "chunk2 size"); CTPK_ASSERT(sizeof(ctpk2_mesh_t) == 32, "mesh2 size");
CTPK_ASSERT(sizeof(ctpk2_cluster_t) == 16, "cluster size"); CTPK_ASSERT(sizeof(ctpk2_vertex_t) == 16, "vertex2 size");
#endif
