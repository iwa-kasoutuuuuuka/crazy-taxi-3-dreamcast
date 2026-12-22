/* dest.c - dest.h と docs/DEST.md を参照。番地は元の default.xbe */
#include <kos.h>
#include <malloc.h>
#include <string.h>
#include "dest.h"
#include "dest_data.h"
#include "ui.h"

static struct { uint32_t tcw, tsp; pvr_ptr_t mem; } T[DEST_TEX];
static int ready;

int dest_loaded(void) { return ready; }
void dest_free(void) {
    for(int i = 0; i < DEST_TEX; i++) if(T[i].mem) pvr_mem_free(T[i].mem);
    memset(T, 0, sizeof T); ready = 0;
}
static int pow2(uint32_t v) { return v >= 8 && v <= 1024 && !(v & (v - 1)); }
int dest_load_mem(const void *image, size_t size) {               /* 確かめ方は window.c と同じ */
    const uint8_t *b = image; const uint32_t *h = image;
    if(!b || size < 64 || memcmp(b, "CTUI", 4) || h[1] != 1 || h[2] != DEST_TEX || h[3] || h[4] != DEST_DATA_ID || h[6] != size || h[5] > size || (h[5] & 31) || h[5] < 32 + 32 * DEST_TEX) return 0;
    for(int i = 0; i < DEST_TEX; i++) { const uint32_t *e = h + 8 + 8 * i; if(!(e[0] >> 30 & 1) || !pow2(e[1]) || !pow2(e[2]) || (e[3] & 31) || e[3] < h[5] || e[3] > size || e[4] > size - e[3] || e[4] < 2048 + e[1] * e[2] / 4) return 0; }
    dest_free();
    for(int i = 0; i < DEST_TEX; i++) {
        const uint32_t *e = h + 8 + 8 * i;
        if(!(T[i].mem = pvr_mem_malloc((e[4] + 31) & ~31u))) { dest_free(); return 0; }
        pvr_txr_load(b + e[3], T[i].mem, e[4]);
        T[i].tcw = e[0] | (((uint32_t)(uintptr_t)T[i].mem & 0x7fffff) >> 3); T[i].tsp = (uint32_t)(__builtin_ctz(e[1]) - 3) << 3 | (uint32_t)(__builtin_ctz(e[2]) - 3);
    }
    ready = 1;
    return 1;
}
int dest_load_file(const char *fn) {
    if(ready) return 1;
    file_t f = fs_open(fn, O_RDONLY); int ok = 0;
    if(f == FILEHND_INVALID) return 0;
    size_t n = fs_total(f); void *b = n > 64 && n < (1u << 18) ? memalign(32, (n + 31) & ~(size_t)31) : NULL;
    if(b && fs_read(f, b, n) == (ssize_t)n) ok = dest_load_mem(b, n);
    free(b); fs_close(f);
    return ok;
}

int dest_count(int c) { return c >= 0 && c < 3 ? DCOUNT[c] : 0; }
int dest_number(int c, int row) { return row < 0 || row >= dest_count(c) ? 0 : c == 1 ? DLV[row] : row; }

static void part(int id, float x, float y, uint32_t c) { const int t = DSPR[id].tex; ui_put(T[t].tcw, T[t].tsp, x, y, DSPR[id].w, DSPR[id].h, DSPR[id].x, DSPR[id].y, DSPR[id].w, DSPR[id].h, c); }
static void text(float x, float y, uint32_t c, const char *s) {   /* 書体 9、字の間 -2 */
    const int t = DSPR[D_FONT].tex;
    for(; *s; s++) {
        if(*s <= 32 || *s >= 127) { x += DF_SPACE - 2; continue; }
        const int k = *s - 33;
        if(DGLYPH[k].w) ui_put(T[t].tcw, T[t].tsp, x, y, DGLYPH[k].w, DF_H, DSPR[D_FONT].x + DGLYPH[k].x, DSPR[D_FONT].y + DGLYPH[k].y, DGLYPH[k].w, DF_H, c);
        x += (float)DGLYPH[k].adv - 2;
    }
}
void dest_draw(int c, int row, int blink, float photo_x) {
    const int n = dest_count(c), d = dest_number(c, row); const uint32_t red = 0xffff0000u;
    if(!ready || !n) return;
    part(D_MAP0A + 2 * c, 282, 48, 0xffffffffu); part(D_MAP0B + 2 * c, 282, 304, 0xffffffffu);      /* 0x6B190 */
    for(int i = 0; i < n; i++) if(i != d) part(D_OFF, DPOS[c][i].x, DPOS[c][i].y, 0xffffffffu);     /* 0x710E0 */
    part(D_ON, DPOS[c][d].x, DPOS[c][d].y, 0xffffffffu);
    ui_photo(0, DEST_PHOTO(c, d), photo_x, 47, 128);
    ui_line(90.23f, 205.23f, 271.13f, 205.23f, 1.5f, red);        /* 0x6B240: (-4.56 .69 -10) (-.97 .69 -10) から丸へ */
    ui_line(271.13f, 205.23f, DPOS[c][d].lx * .125f, DPOS[c][d].ly * .125f, 1.5f, red);
    for(int i = 0; i < 10 && row + i < n; i++) text(95, 190 + 20.0f * (float)i, i ? (uint32_t)(255 - 25 * i) << 24 | 0xffffff : 0xfffff800u, ui_dest_name(c, dest_number(c, row + i)));
    if(blink < 30) { if(row > 0) part(D_UP, 78, 188, 0xff000000u); if(row < n - 1) part(D_DOWN, 78, 371, 0xff000000u); }
}
