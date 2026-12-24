#include <math.h>
#include <string.h>
#include "col2.h"

/* file header; all sections start on 4 bytes, sec[] = byte offsets from the start of the file */
typedef struct {
    char magic[4]; int32_t bytes, x0, z0, nx, cells, faces; float size;
    int32_t maxCell, shift, planes; uint16_t scale, block;
    uint32_t sec[8]; float bounce[27];
} C2Head;
typedef char c2_head_check[sizeof(C2Head) <= COL2_HEAD ? 1 : -1];
typedef char c2_face_check[sizeof(COL2_FACE) == 76 ? 1 : -1];
enum { C2_BLOCK = 16 };

size_t col2_file_size(const void *p) { const C2Head *h = p; return memcmp(h->magic, "CTC2", 4) ? 0 : (size_t)h->bytes; }
size_t col2_cache_size(const void *p, int slots) { return (size_t)((const C2Head *)p)->maxCell * (size_t)slots * sizeof(COL2_FACE); }

int col2_open(Col2 *c, const void *file, size_t len, void *cache, size_t cacheBytes) {
    const C2Head *h = file; const uint8_t *b = file; int i;
    memset(c, 0, sizeof *c);
    if (((uintptr_t)file | (uintptr_t)cache) & 3 || len < COL2_HEAD || memcmp(h->magic, "CTC2", 4) || h->bytes < COL2_HEAD || len < (size_t)h->bytes
        || h->block != C2_BLOCK || !h->scale || h->maxCell <= 0) return 0;
    for (i = 0; i < 8; i++) if (h->sec[i] & 3 || h->sec[i] > (uint32_t)h->bytes) return 0;
    c->slots = (int32_t)(cacheBytes / ((size_t)h->maxCell * sizeof(COL2_FACE)));
    if (c->slots > COL2_MAX_SLOTS) c->slots = COL2_MAX_SLOTS;
    if (c->slots < 2) return 0;
    c->x0 = h->x0; c->z0 = h->z0; c->nx = h->nx; c->count = h->cells; c->faces = h->faces; c->size = h->size; c->bounce = h->bounce;
    c->maxCell = h->maxCell; c->shift = h->shift; c->planes = h->planes; c->scale = 1.f / (float)h->scale; c->cache = cache;
    c->bits = (const uint32_t *)(b + h->sec[0]); c->rank = (const uint16_t *)(b + h->sec[1]); c->list = (const uint16_t *)(b + h->sec[2]); c->data = b + h->sec[3];
    c->base = (const int32_t *)(b + h->sec[4]); c->vert = (const uint16_t *)(b + h->sec[5]); c->face = (const uint16_t *)(b + h->sec[6]); c->plane = (const uint32_t *)(b + h->sec[7]);
    for (i = 0; i < COL2_MAX_SLOTS; i++) c->slot[i].cell = -1;
    return 1;
}

void col2_face(const Col2 *c, uint32_t id, COL2_FACE *f) {
    static const uint8_t triple[4][3] = {{0, 1, 2}, {0, 1, 3}, {0, 2, 3}, {1, 2, 3}};
    const uint16_t *r = c->face + id * 5; uint32_t m = r[4], tri = m >> 5 & 1, mode = m >> 6 & 3; int i;
    float ax, ay, az, ux, uy, uz, vx, vy, vz, nx, ny, nz, k, r2 = 0; const uint8_t *t = triple[tri ? 3 : mode];
    f->attr = (int32_t)(m & 31); f->nv = tri ? 3 : 4;
    for (i = (int)tri; i < 4; i++) {        /* every coordinate is below 2^24 grid steps, so it is exact in a float */
        uint32_t v = r[i] | (m >> (9 + i) & 1) << 16; const int32_t *o = c->base + v / C2_BLOCK * 3; const uint16_t *p = c->vert + v * 3;
        f->v[i].x = (float)(o[0] + p[0]) * c->scale; f->v[i].y = (float)(o[1] + p[1]) * c->scale; f->v[i].z = (float)(o[2] + p[2]) * c->scale;
    }
    if (tri) {                              /* v0 = centroid, or the middle of the longest side */
        if (mode == 0) {
            k = 1.f / 3.f;
            f->v[0].x = (f->v[1].x + f->v[2].x + f->v[3].x) * k; f->v[0].y = (f->v[1].y + f->v[2].y + f->v[3].y) * k; f->v[0].z = (f->v[1].z + f->v[2].z + f->v[3].z) * k;
        } else {
            int a = (int)mode, b = mode == 3 ? 1 : a + 1;
            f->v[0].x = (f->v[a].x + f->v[b].x) * .5f; f->v[0].y = (f->v[a].y + f->v[b].y) * .5f; f->v[0].z = (f->v[a].z + f->v[b].z) * .5f;
        }
    }
    for (i = 1; i < 4; i++) {               /* rad = distance from v0 to the farthest corner */
        ux = f->v[i].x - f->v[0].x; uy = f->v[i].y - f->v[0].y; uz = f->v[i].z - f->v[0].z; k = ux * ux + uy * uy + uz * uz;
        if (k > r2) r2 = k;
    }
    f->rad = sqrtf(r2);
    if (m & 0x100) {                        /* stored plane {id, n, d}, sorted by id */
        int lo = 0, hi = c->planes - 1;
        while (lo < hi) { int q = (lo + hi) >> 1; if (c->plane[q * 5] < id) lo = q + 1; else hi = q; }
        if (hi >= 0 && c->plane[lo * 5] == id) { const float *q = (const float *)(const void *)(c->plane + lo * 5 + 1); f->n.x = q[0]; f->n.y = q[1]; f->n.z = q[2]; f->d = q[3]; return; }
    }
    ax = f->v[t[0]].x; ay = f->v[t[0]].y; az = f->v[t[0]].z;
    ux = f->v[t[1]].x - ax; uy = f->v[t[1]].y - ay; uz = f->v[t[1]].z - az;
    vx = f->v[t[2]].x - ax; vy = f->v[t[2]].y - ay; vz = f->v[t[2]].z - az;
    nx = vy * uz - vz * uy; ny = vz * ux - vx * uz; nz = vx * uy - vy * ux;
    k = nx * nx + ny * ny + nz * nz; k = k > 0 ? 1.f / sqrtf(k) : 0;
    f->n.x = nx * k; f->n.y = ny * k; f->n.z = nz * k; f->d = -(f->n.x * ax + f->n.y * ay + f->n.z * az);
}

/* a cell that is not where it was last; returns its slot, NULL = empty */
static __attribute__((noinline)) Col2Slot *col2_find(Col2 *c, int idx) {
    Col2Slot *s = c->slot, *old = s; COL2_FACE *out; const uint8_t *p; uint32_t w, below, id = 0; int i, n, g;
    w = c->bits[idx >> 5]; if (!(w >> (idx & 31) & 1)) return NULL;
    for (i = 0; i < c->slots; i++) {
        s = &c->slot[i]; if (s->cell == idx) break;
        if ((int32_t)(s->used - old->used) < 0) old = s;        /* least recently used; survives wrap-around of the clock */
    }
    if (i == c->slots) {
        below = w & ((1u << (idx & 31)) - 1); below -= below >> 1 & 0x55555555u; below = (below & 0x33333333u) + (below >> 2 & 0x33333333u);
        below = ((below + (below >> 4)) & 0x0f0f0f0fu) * 0x01010101u >> 24;
        p = c->data + ((uint32_t)c->list[c->rank[idx >> 5] + below] << c->shift);
        s = old; out = c->cache + (s - c->slot) * c->maxCell; g = p[0]; n = p[1]; p += 2;
        for (i = 0; i < n; i++) {
            if (i == 0 || i == g) { id = p[0] | (uint32_t)p[1] << 8; p += 2; }
            else if (p[0] < 128) id += *p++;
            else if (p[0] < 192) { id += (uint32_t)(p[0] & 63) << 8 | p[1]; p += 2; }
            else { id += (uint32_t)p[1] << 8 | p[2]; p += 3; }
            col2_face(c, id, out + i);
        }
        s->cell = idx; s->nGround = g; s->nAll = n; c->decodes++; c->decodedFaces += (uint32_t)n;
    }
    c->hint[idx & 255] = (uint8_t)(s - c->slot); return s;
}

const COL2_FACE *col2_cell(Col2 *c, int idx, int *nGround, int *nAll) {
    Col2Slot *s; int k;
    if (idx < 0 || idx >= c->count) return NULL;
    k = c->hint[idx & 255]; s = &c->slot[k];
    if (s->cell != idx) { if (!(s = col2_find(c, idx))) return NULL; k = (int)(s - c->slot); }
    s->used = ++c->clock; c->hits++;
    *nGround = s->nGround; *nAll = s->nAll; return c->cache + k * c->maxCell;
}
