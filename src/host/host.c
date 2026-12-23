/* usage: viewer_host DATA_DIR OUT_DIR CITY FRAMES DUMP_EVERY   (CITY replaces "ac") */
#include "kos.h"
#include <unistd.h>
#undef __asm__
#define READ_SEEK 0.15
#define READ_RATE 1.0e6
uint8_t host_sq[32] __attribute__((aligned(32)));
static float mtx[4][4]; float (*host_m)[4] = mtx;
static uint8_t vram[8 << 20], ta[8 << 20];
static size_t vtop, vlimit, tn, vbytes, ta_max;
static int frame, nframes, every, bad, over;
static const char *data, *out, *city;
static volatile double clk; static pthread_t mainthr;
int viewer_main(void);
static void wait_disc(double t) { if(pthread_equal(pthread_self(), mainthr)) clk += t; else { double e = clk + t; while(clk < e) usleep(20); } }
file_t fs_open(const char *n, int f) { char b[512]; const char *s = strrchr(n, '/') + 1; if(!strncmp(s, "ac.", 3)) snprintf(b, 512, "%s/%s%s", data, city, s + 2); else snprintf(b, 512, "%s/%s", data, s); return open(b, f); }
void fs_close(file_t f) { close(f); }
off_t fs_seek(file_t f, off_t o, int w) { return lseek(f, o, w); }
ssize_t fs_read(file_t f, void *b, size_t n) { wait_disc(READ_SEEK + n / READ_RATE); return read(f, b, n); }
size_t fs_total(file_t f) { off_t c = lseek(f, 0, 1), e = lseek(f, 0, 2); lseek(f, c, 0); return e; }
void pvr_init(pvr_init_params_t *p) {
    /* 2 framebuffers, 2 vertex buffers, 2 sets of bins incl. overflow (300 tiles) */
    size_t opb = 0; for(int i = 0; i < 5; i++) opb += p->opb_sizes[i] * 4 * 300;
    vbytes = p->vertex_buf_size; vlimit = (8 << 20) - 2 * 640 * 480 * 2 - 2 * vbytes - 2 * opb * (1 + p->opb_overflow_count);
}
static struct { uint32_t at, n; int used; } blk[8192];      /* VRAM in address order, first fit, neighbours joined */
static int nblk;
pvr_ptr_t pvr_mem_malloc(size_t n) {
    n = (n + 31) & ~31u;
    if(!nblk) { blk[0].at = 0; blk[0].n = vlimit; nblk = 1; }
    for(int i = 0; i < nblk; i++) if(!blk[i].used && blk[i].n >= n) {
        if(blk[i].n > n && nblk < 8192) { memmove(blk + i + 2, blk + i + 1, (nblk - i - 1) * sizeof(blk[0])); blk[i + 1].at = blk[i].at + n; blk[i + 1].n = blk[i].n - n; blk[i + 1].used = 0; blk[i].n = n; nblk++; }
        blk[i].used = 1; vtop += blk[i].n;
        return (void *)(uintptr_t)(0xa4000000u + blk[i].at);
    }
    return NULL;
}
void pvr_mem_free(pvr_ptr_t p) {
    uint32_t at = (uint32_t)(uintptr_t)p - 0xa4000000u;
    for(int i = 0; i < nblk; i++) if(blk[i].at == at && blk[i].used) {
        blk[i].used = 0; vtop -= blk[i].n;
        if(i + 1 < nblk && !blk[i + 1].used) { blk[i].n += blk[i + 1].n; memmove(blk + i + 1, blk + i + 2, (nblk - i - 2) * sizeof(blk[0])); nblk--; }
        if(i && !blk[i - 1].used) { blk[i - 1].n += blk[i].n; memmove(blk + i, blk + i + 1, (nblk - i - 1) * sizeof(blk[0])); nblk--; }
        return;
    }
    printf("ERROR: pvr_mem_free of %p\n", p); exit(3);
}
size_t pvr_mem_available(void) { return vlimit - vtop; }
void pvr_txr_load(const void *s, pvr_ptr_t d, uint32_t n) { memcpy(vram + ((uintptr_t)d & 0x7fffff), s, n); }
void pvr_dr_commit(void *p) {
    uint32_t *w = p; float *f = p;
    if((w[0] >> 29) == 7) for(int i = 1; i < 6; i++) if(!(fabsf(f[i]) < 1e9f) || (i == 3 && f[i] <= 0)) { if(!bad++) printf("BAD VERTEX frame %d word %d %g\n", frame, i, f[i]); }
    if(tn + 32 <= sizeof(ta)) memcpy(ta + tn, p, 32);
    tn += 32;
}
void pvr_list_begin(int l) { (void)l; }
void pvr_list_finish(void) { }
void pvr_scene_begin(void) { tn = 0; }
void pvr_scene_finish(void) {
    if(tn > ta_max) ta_max = tn;
    if(tn > vbytes) over++;
    if(frame % every == every - 1) { char b[512]; snprintf(b, 512, "%s/%s_%05d.ta", out, city, frame + 1); FILE *f = fopen(b, "wb"); fwrite(ta, 1, tn, f); fclose(f); }
    if(++frame >= nframes) {
        char b[512]; snprintf(b, 512, "%s/%s.vram", out, city); FILE *f = fopen(b, "wb"); fwrite(vram, 1, sizeof(vram), f); fclose(f);
        printf("HOST %s: frames %d, most sent to the TA %zu bytes (the buffer has %zu; it stores less than is sent), %d frames sent more, bad vertices %d, VRAM free %zu\n", city, frame, ta_max, vbytes, over, bad, vlimit - vtop);
        exit(bad != 0);          /* the exact room in the vertex buffer: tools/regress */
    }
}
void thd_sleep(int ms) { clk += ms / 1000.0; usleep(60); }
int pvr_wait_ready(void) { clk += 1 / 30.0; usleep(150); return 0; }
uint64_t timer_us_gettime64(void) { return (uint64_t)(clk * 1e6); }
void *thd_create(bool d, void *(*f)(void *), void *a) { pthread_t t; (void)d; pthread_create(&t, NULL, f, a); return (void *)1; }
int main(int c, char **v) { if(c < 6) return 2; data = v[1]; out = v[2]; city = v[3]; nframes = atoi(v[4]); every = atoi(v[5]); mainthr = pthread_self(); return viewer_main(); }

#include "movie.h"
movie_stat movie_last;
int movie_play(const char *path, const movie_opts *o) { (void)path; (void)o; return MOVIE_FAILED; }     /* tested on its own: tools/dc/movie_test.sh */
