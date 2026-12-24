/* zones.c - see zones.h */
#include <stdlib.h>
#include <string.h>
#include "zones.h"

typedef struct { char magic[4]; uint32_t zones, objects, words; } head_t;
const uint32_t *zone_bits, *zone_own;
uint32_t *zone_asked;
float zone_y, zone_dy;
static head_t *zf;
static const float (*quad)[4][2], *grid, *high;
static const uint32_t *cell, *bits;
static const int16_t *list;
static int last = -1;
static uint32_t *now;                                           /* the list of this zone and what an earlier one has shown and is still in the picture: nothing vanishes before the eyes */
static float seen[2];                                           /* where the camera was when it was in a zone the last time */

void zones_free(void) { free(zf); free(now); zf = NULL; now = zone_asked = NULL; zone_bits = NULL; last = -1; }

int zones_set(void *file, size_t size, uint32_t objects) {
    zones_free();
    if(!file) return 0;
    head_t *h = file;
    size_t a = sizeof(*h) + 32u * (size >= sizeof(*h) ? h->zones : 0), b = a + 16 + 404;
    if(size < sizeof(*h) || memcmp(h->magic, "CTZN", 4) || h->objects != objects || h->words != (objects + 31) / 32 || h->zones > 4096 || size < b) { free(file); return 0; }
    quad = (const float (*)[4][2])(h + 1); grid = (const float *)((uint8_t *)file + a); cell = (const uint32_t *)(grid + 4); list = (const int16_t *)(cell + 101);
    if(cell[100] > 65536 || size != b + cell[100] * 2 + (size_t)h->zones * (h->words + 1) * 4) { free(file); return 0; }
    high = (const float *)(list + cell[100]); bits = (const uint32_t *)(high + h->zones);
    if(!(now = calloc(h->words, 8))) { free(file); return 0; }
    zone_asked = now + h->words;
    zf = h;
    return 1;
}

static int inside(const float (*q)[2], float x, float z) {      /* 0x2DD50 */
    float px = q[3][0] - x, pz = q[3][1] - z;
    for(int i = 0; i < 4; i++) {
        float cx = q[i][0] - x, cz = q[i][1] - z;
        if(cz * px - cx * pz < 0.0f) return 0;
        px = cx; pz = cz;
    }
    return 1;
}

int zones_at(const float eye[3]) {                              /* 0x2E2E0, 0x2E734 */
    zone_bits = NULL;
    if(!zf) return -1;
    float x = eye[0], z = eye[2], fx = (x - grid[0]) / grid[2], fz = (z - grid[1]) / grid[3];
    int i = fx < 0.0f ? 0 : fx >= 9.0f ? 9 : (int)fx, k = fz < 0.0f ? 0 : fz >= 9.0f ? 9 : (int)fz, found = -1;
    for(const int16_t *p = list + cell[i * 10 + k]; *p >= 0; p++) if(inside(quad[*p], x, z)) { found = *p; break; }
    float dx = x - seen[0], dz = z - seen[1];
    int jump = last < 0 || dx * dx + dz * dz > 400.0f * 400.0f;
    if(found >= 0) { last = found; seen[0] = x; seen[1] = z; }
    else if(jump) return last = -1;                             /* between the zones the last one stays, as in the original; not after a jump, though */
    const uint32_t *b = bits + (size_t)last * zf->words;
    for(uint32_t w = 0; w < zf->words; w++) { now[w] = b[w] | (jump ? 0 : zone_asked[w]); zone_asked[w] = 0; }
    zone_bits = now; zone_own = b; zone_y = eye[1]; zone_dy = high[last];
    return last;
}
