/* pvs.c - see pvs.h.
 * File: head_t; u16 per square of the grid: number of its first level + 1, 0 = not worked out; levels: heights between which the list holds, place of the list, bit 31 = last level of the square;
 * per chunk the place of its patterns (one bit per mesh, 1 = can be seen); lists: per chunk that can be seen u8 distance to the one before (127 = go on 127 without a chunk), + 128 = all of its meshes, else u8 pattern;
 * a CTV2 file: pattern 255 = the number follows as u16 (a chunk with more than 254 patterns) */
#include <stdlib.h>
#include <string.h>
#include "ctpack2.h"
#include "pvs.h"
#ifndef PVS_FREE                                        /* viewer.c: the file lies in the room for the large files */
#define PVS_FREE free
#endif
typedef struct { char magic[4]; uint32_t objects, size, levels, bits, bytes; float cell; int32_t x0, z0, nx, nz; } pvs_head_t;
typedef struct { int16_t lo, hi; uint32_t list; } pvs_level_t;
static pvs_head_t *pf;
static const uint16_t *v_grid;
static const pvs_level_t *v_level;
static const uint32_t *v_first;                                   /* objects + 1 */
static const uint8_t *v_bits, *v_lists;
static uint16_t *v_now;                                           /* per chunk: 0 = hidden, 1 = everything, else pattern + 1 */
static int v_last;

void pvs_free(void) { PVS_FREE(pf); free(v_now); pf = NULL; v_now = NULL; v_last = -1; }

int pvs_set(void *file, size_t size, uint32_t objects) {
    pvs_free();
    if(!file) return 0;
    pvs_head_t *h = file;
    if(size < sizeof(*h) || (memcmp(h->magic, "CTVS", 4) && memcmp(h->magic, "CTV2", 4)) || h->objects != objects || h->size != size || h->nx < 1 || h->nz < 1 || h->nx > 1024 || h->nz > 1024 || h->levels > 65000 || h->bits > size || h->bytes > size ||
       size != sizeof(*h) + (((size_t)h->nx * h->nz * 2 + 3) & ~(size_t)3) + h->levels * sizeof(pvs_level_t) + (objects + 1) * 4 + h->bits + h->bytes || !(v_now = malloc(objects * 2))) { PVS_FREE(file); return 0; }
    v_grid = (const uint16_t *)(h + 1); v_level = (const pvs_level_t *)((const uint8_t *)v_grid + (((size_t)h->nx * h->nz * 2 + 3) & ~(size_t)3)); v_first = (const uint32_t *)(v_level + h->levels);
    v_bits = (const uint8_t *)(v_first + objects + 1); v_lists = v_bits + h->bits;
    for(uint32_t i = 0; i < objects; i++) v_now[i] = 1;
    pf = h;
    return 1;
}

int pvs_at(const float eye[3]) {
    int found = -1;
    if(!pf) return -1;
    if(eye) {
        float s = 1.0f / pf->cell, x = eye[0] * s - pf->x0, z = eye[2] * s - pf->z0;
        if(x >= 0 && z >= 0 && x < pf->nx && z < pf->nz) {
            int k = v_grid[(int)z * pf->nx + (int)x] - 1;
            if(k >= 0) for(;; k++) {
                if(eye[1] >= v_level[k].lo && eye[1] <= v_level[k].hi) { found = k; break; }
                if(v_level[k].list >> 31) break;
            }
        }
    }
    if(found == v_last) return v_last;
    uint32_t was = v_last >= 0 ? v_level[v_last].list & 0x7fffffff : ~0u;
    v_last = found;
    if(found < 0) { for(uint32_t i = 0; i < pf->objects; i++) v_now[i] = 1; return -1; }
    if(was == (v_level[found].list & 0x7fffffff)) return v_last;    /* neighbours that share a list */
    const int wide = pf->magic[3] == '2';
    const uint8_t *p = v_lists + (v_level[found].list & 0x7fffffff), *const end = v_lists + pf->bytes;      /* a damaged file */
    memset(v_now, 0, pf->objects * 2);
    for(uint32_t c = 0; p < end && (c += *p & 127) < pf->objects; ) {
        uint32_t g = *p++, k = 0;
        if((g & 127) == 127) continue;
        if(!(g & 128) && (k = *p++) == 255 && wide) { k = p[0] | p[1] << 8; p += 2; }
        v_now[c] = k + 1;
    }
    return v_last;
}

int pvs_shown(int object) { return !pf || v_now[object]; }

int pvs_drawn(int object, const void *chunk, int mesh) {
    const ctpk2_chunk_t *c = chunk;
    if(!pf || c->magic == CTPK2_CHUNK_MAGIC || c->magic < 2) return 1;
    return v_bits[v_first[object] + (c->magic - 2) * ((c->mesh_count + 7) >> 3) + (mesh >> 3)] >> (mesh & 7) & 1;
}

/* A hidden mesh carries the mark CTPK2_ZONES, and cd_begin() was told that it is in no zone (cd_hide): the test of citydraw.c leaves it out.  A chunk remembers in its v_first word which pattern
 * it carries, so that the work is only done when the pattern changes, and only for chunks that are in the picture */
int pvs_chunk(int object, void *chunk, int whole) {
    ctpk2_chunk_t *c = chunk;
    if(!pf || !c) return 1;
    uint32_t k = whole ? 1 : v_now[object];
    if(!k) return 0;
    if((c->magic == CTPK2_CHUNK_MAGIC ? 1 : c->magic) == k) return 1;
    c->magic = k;
    ctpk2_mesh_t *m = (ctpk2_mesh_t *)(c + 1);
    int n = c->mesh_count;
    const uint8_t *b = k > 1 ? v_bits + v_first[object] + (k - 2) * ((n + 7) >> 3) : NULL;
    for(int i = 0; i < n; i++, m++) if(!b || b[i >> 3] >> (i & 7) & 1) m->flags &= ~CTPK2_ZONES; else m->flags |= CTPK2_ZONES;
    return 1;
}
