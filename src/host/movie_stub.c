/* PC viewer only: the parts of movie.c that viewer.c uses while loading, without pictures (movie.c itself is tested by tools/dc/movie_test.sh).
 * Takes and gives back the same memory, and touches the file, so that ASan sees wrong lifetimes */
#include <stdlib.h>
#include <string.h>
#include "movie.h"
struct movie { const unsigned char *d; uint32_t n, at; pvr_ptr_t t[2]; };
movie_t *movie_open_mem(const void *data, uint32_t len) {
    if(!data || ((uintptr_t)data & 31) || len < 2048 || memcmp(data, "CTM", 3)) return NULL;
    movie_t *m = calloc(1, sizeof(*m)); m->d = data; m->n = len; m->t[0] = pvr_mem_malloc(6144); m->t[1] = pvr_mem_malloc(6144); return m;
}
int movie_frame(movie_t *m) { static uint8_t b[6144]; memcpy(b, m->d + m->at, 2048); pvr_txr_load(b, m->t[m->at / 2048 & 1], 6144); m->at = m->at + 4096 <= m->n ? m->at + 2048 : 0; return 0; }
void movie_draw(movie_t *m, float x, float y, float w, float h, float z, uint32_t argb) { (void)x; (void)y; (void)w; (void)h; (void)z; (void)argb; if(!m->t[0]) abort(); }
void movie_pause(int on) { (void)on; }
void movie_close(movie_t *m) { pvr_mem_free(m->t[0]); pvr_mem_free(m->t[1]); free(m); }
