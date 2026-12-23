#ifndef COL2_H
#define COL2_H
#include <stddef.h>
#include <stdint.h>
/* Compact collision (.cl2, made by tools/dc/convert_col2.py, format in docs/COL2.md).  C99, no OS calls.
 * The caller reads the whole file into a 4-byte aligned buffer that stays in place; cells are decoded on demand into a small cache. */

/* Same layout as Face in src/reference/physics_ref.c.  When col2.c is #included after that file, define
 * COL2_FACE as Face first and no cast is needed. */
#ifndef COL2_FACE
typedef struct { float x, y, z; } C2Vec;
typedef struct { C2Vec n; float d, rad; C2Vec v[4]; int32_t attr; int32_t nv; } C2Face;
#define COL2_FACE C2Face
#endif

#define COL2_HEAD 192
#define COL2_SLOTS 64               /* decoded cells kept (3.6 KB each in lv, 7.2 KB in ac); a returned pointer stays valid until SLOTS-1 other cells have been asked for.  With 8, taxi, traffic and people pushed each other out in every step, with 32 still in the busiest streets */
#define COL2_MAX_SLOTS 64

typedef struct { int32_t cell, nGround, nAll; uint32_t used; } Col2Slot;
typedef struct {
    int32_t x0, z0, nx, count, faces, maxCell, shift, planes;   /* x0 .. count, size, bounce: as in World */
    float size, scale;
    const float *bounce;
    const uint32_t *bits; const uint16_t *rank, *list; const uint8_t *data;
    const int32_t *base; const uint16_t *vert, *face; const uint32_t *plane;
    COL2_FACE *cache; int32_t slots, last; uint32_t clock;
    Col2Slot slot[COL2_MAX_SLOTS];
    uint8_t hint[256];                                          /* cell & 255 -> slot in which such a cell was last: spares the search */
    uint32_t hits, decodes, decodedFaces;                       /* statistics */
} Col2;

size_t col2_file_size(const void *head);                        /* from the first COL2_HEAD bytes; 0 = not a .cl2 file */
size_t col2_cache_size(const void *head, int slots);            /* bytes for the decoded cells */
int col2_open(Col2 *c, const void *file, size_t len, void *cache, size_t cacheBytes);      /* both 4-byte aligned; 1 = ok */

/* Faces of grid cell idx (col + nx * row) in the original order, the first *nGround being the ones for the height search.
 * NULL = empty cell or idx out of range. */
const COL2_FACE *col2_cell(Col2 *c, int idx, int *nGround, int *nAll);
void col2_face(const Col2 *c, uint32_t id, COL2_FACE *out);     /* one face by number, not cached */
#endif
