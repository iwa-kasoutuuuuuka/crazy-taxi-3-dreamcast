/* Test program for movie.c: ac1 (YUV422 tables), ac1 (RGB565 tables), ac to the end, a missing file, then the two in-game screens from RAM. Results on the serial console. */
#include <kos.h>
#include <dc/sound/sound.h>
#include <malloc.h>
#include "audio.h"
#include "movie.h"
KOS_INIT_FLAGS(INIT_DEFAULT);
static int ticks;
static void tick(void) { ticks++; }
static void play(const char *fn) {
    movie_opts o = { CONT_START | CONT_A, 255, 0, 0, 0, 0, tick, 0 };
    uint32_t v0 = pvr_mem_available(), a0 = mallinfo().uordblks; uint64_t t = timer_ms_gettime64(); int r; movie_stat *s = &movie_last;
    ticks = 0; r = movie_play(fn, &o); t = timer_ms_gettime64() - t;
    printf("MOVIE %s res %d ms %lu frames %d shown %lu drop %lu late %lu wait %lu dec %lu/%lu us load %lu/%lu us low %lu ram %lu vram %lu leak %ld %ld holds %u\n", fn, r, (unsigned long)t, ticks, s->shown, s->dropped, s->late, s->waits,
           s->shown ? s->dec_us / s->shown : 0, s->dec_max, s->shown ? s->load_us / s->shown : 0, s->load_max, s->lowest, s->ram, s->vram, (long)(v0 - pvr_mem_available()), (long)(mallinfo().uordblks - a0), aud_underruns);
}
static movie_t *mem(const char *fn, void **keep) {
    file_t f = fs_open(fn, O_RDONLY); size_t n = f == FILEHND_INVALID ? 0 : fs_total(f); *keep = n ? memalign(32, n) : NULL;
    if(!*keep || fs_read(f, *keep, n) != (ssize_t)n) printf("MOVIE cannot read %s\n", fn);
    if(f != FILEHND_INVALID) fs_close(f);
    return *keep ? movie_open_mem(*keep, n) : NULL;
}
int main(void) {
    pvr_init_defaults(); pvr_set_bg_color(0, 0, 0.3f);
    printf("MOVIE sound %d, texture memory %lu\n", aud_init(), (unsigned long)pvr_mem_available());
    play("/cd/ac1.ctm"); movie_rgb565 = 1; play("/cd/ac1.ctm"); movie_rgb565 = 0; play("/cd/ac.ctm"); play("/cd/none.ctm");
    void *a, *b; movie_t *m = mem("/cd/scr_lv.ctm", &a), *n = mem("/cd/scr_sa.ctm", &b); int i; movie_stat s;
    for(i = 0; m && n; i++) {
        pvr_wait_ready(); movie_frame(m); movie_frame(n);
        pvr_scene_begin(); pvr_list_begin(PVR_LIST_OP_POLY); movie_draw(m, 40, 100, 256, 256, 1, 0xFFFFFFFF); movie_draw(n, 340, 100, 256, 256, 1, 0xFFFFFFFF); pvr_list_finish(); pvr_scene_finish();
        if(i == 600) { movie_stats(m, &s); printf("MOVIE screens shown %lu drop %lu dec %lu/%lu load %lu/%lu vram %lu\n", s.shown, s.dropped, s.dec_us / s.shown, s.dec_max, s.load_us / s.shown, s.load_max, s.vram); }
    }
    return 0;
}
