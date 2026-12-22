/* tools/soak: PC machine for play-through tests (docs/SOAK.md).
 * usage: vh DATA_DIR SCRIPT [KEY=VALUE ...]     exit code: 0 script finished, 3 host check, 4 main() returned, 5 script timeout, 6 hang (game watchdog), 1 ASan/UBSan
 * One thread runs at a time and time is a counter, so a run is repeatable; a thread gives way only where it waits (disc, semaphore, sleep, lock). */
#include "kos.h"
#undef printf
#undef __asm__
#include <stdarg.h>
#include <ctype.h>
#include <execinfo.h>
#include "fakevmu.h"
uint8_t host_sq[32] __attribute__((aligned(32)));
static float mtx[4][4]; float (*host_m)[4] = mtx;
int host_demo, host_poke, host_time = -1, host_unlock;
int viewer_main(void);
static uint8_t vram[8 << 20];
static double clk, dog; static const char *stage = "start"; static int frame, bad_v, over, checks;
static const char *data;
static uint32_t rd = 77; static double rnd1(void) { rd ^= rd << 13; rd ^= rd >> 17; rd ^= rd << 5; return (rd >> 1) / 2147483648.0; }      /* another for the machine */
static void finish(int code); static void where(void);
static void check(const char *f, ...) { va_list a; va_start(a, f); if(checks++ < 40) { fprintf(stdout, "CHECK [%.2f] stage %s: ", clk, stage); vfprintf(stdout, f, a); fputc('\n', stdout); where(); } va_end(a); }
static void where(void) { void *p[14]; int n = backtrace(p, 14); fputs("  at", stdout); for(int i = 2; i < n - 3; i++) fprintf(stdout, " %lx", (long)p[i] - 1); fputc('\n', stdout); }      /* addr.sh turns them into names */

/* ---------------------------------------------------------------- threads */
#define NT 6
static struct { pthread_cond_t cv; double wake; semaphore_t *on; int used; } T[NT];
static pthread_mutex_t big = PTHREAD_MUTEX_INITIALIZER; static int cur, nth = 1; static __thread int me;
static void turn(void) {                                /* give way until T[me].wake; the earliest one runs */
    int b = -1;
    for(int i = 0; i < nth; i++) if(T[i].used && !T[i].on && (b < 0 || T[i].wake < T[b].wake || (T[i].wake == T[b].wake && b == me))) b = i;
    if(b < 0) { fprintf(stdout, "HANG [%.2f] stage %s: every thread waits for a semaphore\n", clk, stage); finish(6); }
    if(T[b].wake > clk) clk = T[b].wake;
    if(b != me) { cur = b; pthread_cond_signal(&T[b].cv); while(cur != me) pthread_cond_wait(&T[me].cv, &big); }
    if(dog && clk > dog && !me) { fprintf(stdout, "HANG [%.2f] stage %s: watchdog\n", clk, stage); where(); finish(6); }
}
static void rest(double t) { T[me].wake = clk + t; turn(); }
void thd_pass(void) { rest(1e-4); }
void thd_sleep(int ms) { rest(ms / 1000.0); }
int host_sem_init(semaphore_t *s, int n) { s->n = n; return 0; }
int host_sem_wait(semaphore_t *s) { while(s->n <= 0) { T[me].on = s; turn(); } s->n--; return 0; }
int host_sem_signal(semaphore_t *s) { s->n++; for(int i = 0; i < nth; i++) if(T[i].on == s) { T[i].on = NULL; T[i].wake = clk; break; } return 0; }
int mutex_lock(mutex_t *m) { while(m->owner) rest(2e-4); m->owner = me + 1; return 0; }
int mutex_unlock(mutex_t *m) { if(m->owner != me + 1) check("unlock of a lock of thread %d", m->owner - 1); m->owner = 0; return 0; }
typedef struct { void *(*f)(void *); void *a; int n; } born_t;
static void *entry(void *p) { born_t b = *(born_t *)p; free(p); me = b.n; pthread_mutex_lock(&big); while(cur != me) pthread_cond_wait(&T[me].cv, &big); b.f(b.a); T[me].used = 0; T[me].on = NULL;
    int k = -1; for(int i = 0; i < nth; i++) if(T[i].used && !T[i].on && (k < 0 || T[i].wake < T[k].wake)) k = i;
    if(k >= 0) { cur = k; pthread_cond_signal(&T[k].cv); } pthread_mutex_unlock(&big); return NULL; }
void *thd_create(bool d, void *(*f)(void *), void *a) { pthread_t t; born_t *b = malloc(sizeof *b); (void)d; if(nth >= NT) return NULL; b->f = f; b->a = a; b->n = nth; pthread_cond_init(&T[nth].cv, NULL); T[nth].used = 1; T[nth].wake = clk; T[nth].on = NULL; nth++; pthread_create(&t, NULL, entry, b); pthread_detach(t); return b; }
void host_watchdog(int s) { dog = s ? clk + s : 0; }
void host_stage(const char *n) { stage = n; }
uint64_t timer_us_gettime64(void) { return (uint64_t)(clk * 1e6); }

/* ---------------------------------------------------------------- RAM: what lives, by caller; limit and failures */
void *__real_malloc(size_t); void *__real_calloc(size_t, size_t); void *__real_memalign(size_t, size_t); void __real_free(void *);
#define NB (1 << 16)
static struct { void *p; size_t n; void *who; } B[NB]; static size_t live, peak, ram_limit = (16u << 20) - 1420000 - 65536 - 400000; static int nlive; static double fail_mem; static int fail_after = -1, mem_failed;      /* 16 MB - program - KOS start - thread stacks and drivers (estimate) */
static unsigned slot_of(void *p) { return (unsigned)(((uintptr_t)p >> 4) * 2654435761u >> 16) & (NB - 1); }
static int refuse(size_t n) { if(fail_after > 0 && !--fail_after) { fail_after = -1; goto no; } if(fail_mem > 0 && rnd1() < fail_mem) goto no; if(live + n > ram_limit) { fprintf(stdout, "OUT OF RAM [%.2f] %zu + %zu\n", clk, live, n); goto no; } return 0;
no: mem_failed++; fprintf(stdout, "NOMEM [%.2f] stage %s: %zu bytes refused\n", clk, stage, n); where(); return 1; }
static void *note(void *p, size_t n, void *who) { if(!p) return p; unsigned i = slot_of(p); while(B[i].p && B[i].p != (void *)1) i = (i + 1) & (NB - 1); B[i].p = p; B[i].n = n; B[i].who = who; live += n + 8; nlive++; if(live > peak) peak = live; return p; }
void *__wrap_malloc(size_t n) { return refuse(n) ? NULL : note(__real_malloc(n), n, __builtin_return_address(0)); }
void *__wrap_calloc(size_t a, size_t b) { return refuse(a * b) ? NULL : note(__real_calloc(a, b), a * b, __builtin_return_address(0)); }
void *__wrap_memalign(size_t a, size_t n) { return refuse(n) ? NULL : note(__real_memalign(a, n), n, __builtin_return_address(0)); }
void __wrap_free(void *p) { if(!p) return; unsigned i = slot_of(p), k = 0; while(B[i].p && B[i].p != p && k++ < NB) i = (i + 1) & (NB - 1); if(B[i].p == p) { live -= B[i].n + 8; nlive--; B[i].p = (void *)1; } __real_free(p); }
struct mallinfo __wrap_mallinfo(void) { struct mallinfo m = { 0 }; m.uordblks = (int)live; return m; }
typedef struct { void *who; size_t n; int k; } site_t;
static int by_site(site_t *o) { int n = 0; for(int i = 0; i < NB; i++) if((uintptr_t)B[i].p > 1) { int j = 0; while(j < n && o[j].who != B[i].who) j++; if(j == n) { if(n == 256) continue; o[n].who = B[i].who; o[n].n = 0; o[n++].k = 0; } o[j].n += B[i].n; o[j].k++; } return n; }

/* ---------------------------------------------------------------- disc */
static double seek_s = 0.15, rate = 1.0e6, slow_max, fail_read, short_read, fail_open; static char missing[256]; static char fail_file[40]; static int fail_file_n; static int io_failed, nfd, fd_max, fail_nth = -1;
static struct { int on; double pos; char name[40]; } F[1024];
file_t fs_open(const char *n, int f) {
    char b[600]; const char *s = strrchr(n, '/') + 1; (void)f;
    rest(seek_s);
    if((*missing && strstr(missing, s)) || (fail_open > 0 && rnd1() < fail_open)) { io_failed++; fprintf(stdout, "DISC [%.2f] open %s refused\n", clk, s); return -1; }
    snprintf(b, sizeof b, "%s/%s", data, s);
    int h = open(b, O_RDONLY);
    if(h >= 0) { if(++nfd > fd_max) fd_max = nfd; if(nfd > 8) check("%d files open, KallistiOS allows 8", nfd); F[h].on = 1; snprintf(F[h].name, 40, "%s", s); }
    return h;
}
static int okf(file_t f, const char *w) { if(f < 0 || f > 1023 || !F[f].on) { check("%s of a file that is not open (%d)", w, f); return 0; } return 1; }
void fs_close(file_t f) { if(!okf(f, "close")) return; F[f].on = 0; nfd--; close(f); }
off_t fs_seek(file_t f, off_t o, int w) { return okf(f, "seek") ? lseek(f, o, w) : -1; }
ssize_t fs_read(file_t f, void *b, size_t n) {
    if(!okf(f, "read")) return -1;
    off_t at = lseek(f, 0, 1); double t = seek_s + n / rate; if(slow_max > 0) t += rnd1() * slow_max;
    size_t half = n / 2; ssize_t a = 0, c;
    rest(t / 2);
    if(!okf(f, "read (closed meanwhile)")) return -1;
    if((*fail_file && !strcmp(fail_file, F[f].name) && !--fail_file_n) || (fail_nth > 0 && !--fail_nth) || (fail_read > 0 && rnd1() < fail_read)) { io_failed++; fprintf(stdout, "DISC [%.2f] stage %s read error in %s\n", clk, stage, F[f].name); return -1; }
    if(short_read > 0 && n > 2 && rnd1() < short_read) { io_failed++; fprintf(stdout, "DISC [%.2f] stage %s short read in %s\n", clk, stage, F[f].name); n = (size_t)(rnd1() * n); half = n / 2; }
    if(lseek(f, 0, 1) != at) check("file position of %s moved during a read", F[f].name);
    if(half) a = read(f, b, half);
    rest(t / 2);
    if(!okf(f, "read (closed meanwhile)")) return -1;
    c = read(f, (char *)b + half, n - half);
    return a + (c > 0 ? c : 0);
}
size_t fs_total(file_t f) { if(!okf(f, "size")) return 0; off_t c = lseek(f, 0, 1), e = lseek(f, 0, 2); lseek(f, c, 0); return e; }

/* ---------------------------------------------------------------- VRAM: best fit, 32 bytes in front of every block like pvr_mem_core.c */
static size_t vtop, vlimit, tn, vbytes, ta_max, vpeak, vlow; static double fail_vram;
static struct { uint32_t at, n, want; int used, seen; } blk[8192]; static int nblk, vfailed, in_scene, in_list, finished;
void pvr_init(pvr_init_params_t *p) { size_t opb = 0; for(int i = 0; i < 5; i++) opb += p->opb_sizes[i] * 4 * 300; vbytes = p->vertex_buf_size; vlimit = (8 << 20) - 2 * 640 * 480 * 2 - 2 * vbytes - 2 * opb * (1 + p->opb_overflow_count); vlow = vlimit; }
pvr_ptr_t pvr_mem_malloc(size_t want) {
    size_t n = ((want + 31) & ~31u) + 32; int b = -1;
    if(!nblk) { blk[0].at = 0; blk[0].n = vlimit; nblk = 1; }
    if(fail_vram > 0 && rnd1() < fail_vram) goto no;
    for(int i = 0; i < nblk; i++) if(!blk[i].used && blk[i].n >= n && (b < 0 || blk[i].n < blk[b].n)) b = i;
    if(b < 0) goto no;
    if(blk[b].n > n && nblk < 8192) { memmove(blk + b + 2, blk + b + 1, (nblk - b - 1) * sizeof(blk[0])); blk[b + 1].at = blk[b].at + n; blk[b + 1].n = blk[b].n - n; blk[b + 1].used = 0; blk[b].n = n; nblk++; }
    blk[b].used = 1; blk[b].want = want; blk[b].seen = -9; vtop += blk[b].n; if(vtop > vpeak) vpeak = vtop; if(vlimit - vtop < vlow) vlow = vlimit - vtop;
    memset(vram + blk[b].at, 0xE3, blk[b].n);
    return (void *)(uintptr_t)(0xa4000000u + blk[b].at + 32);
no: vfailed++; { size_t big_ = 0; for(int i = 0; i < nblk; i++) if(!blk[i].used && blk[i].n > big_) big_ = blk[i].n; fprintf(stdout, "NOVRAM [%.2f] stage %s: %zu bytes refused, free %zu, largest hole %zu\n", clk, stage, want, vlimit - vtop, big_); where(); }
    return NULL;
}
static int find(uint32_t a) { int lo = 0, hi = nblk - 1; while(lo <= hi) { int m = (lo + hi) / 2; if(a < blk[m].at) hi = m - 1; else if(a >= blk[m].at + blk[m].n) lo = m + 1; else return m; } return -1; }
void pvr_mem_free(pvr_ptr_t p) {
    uint32_t at = (uint32_t)(uintptr_t)p - 0xa4000000u - 32; int i = nblk ? find(at) : -1;
    if(i < 0 || blk[i].at != at || !blk[i].used) { check("pvr_mem_free of %p, not a live block", p); return; }
    if(in_scene) check("VRAM freed inside a scene");
    if(finished && blk[i].seen == frame - 1) check("VRAM freed before pvr_wait_ready although the last picture used it");
    blk[i].used = 0; vtop -= blk[i].n;
    if(i + 1 < nblk && !blk[i + 1].used) { blk[i].n += blk[i + 1].n; memmove(blk + i + 1, blk + i + 2, (nblk - i - 2) * sizeof(blk[0])); nblk--; }
    if(i && !blk[i - 1].used) { blk[i - 1].n += blk[i].n; memmove(blk + i, blk + i + 1, (nblk - i - 1) * sizeof(blk[0])); nblk--; }
}
size_t pvr_mem_available(void) { return vlimit - vtop; }
void pvr_txr_load(const void *s, pvr_ptr_t d, uint32_t n) {
    uint32_t a = (uintptr_t)d & 0x7fffff; int i = nblk ? find(a) : -1;
    n = n & ~31u;                                       /* only whole 32-byte blocks arrive */
    if(i < 0 || !blk[i].used || a + n > blk[i].at + blk[i].n) { check("texture of %u bytes to %06x: outside a live block", n, a); return; }
    memcpy(vram + a, s, n);
}
void pvr_dr_commit(void *p) {
    uint32_t *w = p; float *f = p;
    if(!in_list) check("vertex data outside a list");
    if((w[0] >> 29) == 7) { for(int i = 1; i < 6; i++) if(!(fabsf(f[i]) < 1e9f) || (i == 3 && f[i] <= 0)) { if(!bad_v++) check("bad vertex, word %d %g", i, f[i]); } }
    else if((w[0] >> 29) == 4 && (w[0] & 8)) {          /* textured: does the picture still exist? */
static int bad_t; uint32_t t = w[3], W = 8u << (w[2] >> 3 & 7), H = 8u << (w[2] & 7), px = 0, a = (t & 0x1fffff) << 3, n;       /* a mip chain may be stored without its head: look at the last byte */
        for(uint32_t x = W, y = H; ; x >>= 1, y >>= 1) { uint32_t k = x * y; px += t >> 30 & 1 ? (k / 4 ? k / 4 : 1) : (t >> 27 & 7) == 5 ? k / 2 : (t >> 27 & 7) == 6 ? k : k * 2; if(!(t >> 31) || x == 1 || y == 1) break; }
        n = px + (t >> 30 & 1 ? 2048 : 0); int i = nblk ? find(a + n - 1) : -1;
        if(i < 0 || !blk[i].used) { if(!bad_t++) check("texture at %06x + %u is not in a live block (tcw %08x)", a, n, t); } else blk[i].seen = frame;
        if(i < 0 || !blk[i].used) { if(!bad_t++) check("texture at %06x is not in a live block (tcw %08x)", a, w[3]); } else blk[i].seen = frame;
    }
    tn += 32;
}
void pvr_list_begin(int l) { (void)l; if(!in_scene || in_list) check("list opened outside a scene or inside a list"); in_list = 1; }
void pvr_list_finish(void) { if(!in_list) check("no open list"); in_list = 0; }
void pvr_scene_begin(void) { if(in_scene) check("scene inside a scene"); if(finished) check("scene without pvr_wait_ready"); in_scene = 1; tn = 0; }
static double step = 1 / 30.0; static int jitter, quiet, want_all;
void pvr_scene_finish(void) { if(!in_scene || in_list) check("scene closed wrongly"); in_scene = 0; finished = 1; if(tn > ta_max) ta_max = tn; if(tn > vbytes) { if(!over++) check("vertex buffer: %zu bytes", tn); } frame++; }
int pvr_wait_ready(void) { rest(jitter ? (1 + rnd1() * jitter) / 60 : step); finished = 0; return 0; }

/* ---------------------------------------------------------------- reports */
static site_t s0[256]; static int n0 = -1, titles; static size_t l0, v0; static int k0, f0;
static void mem_report(const char *why) {
    printf("MEM [%.2f] %s: heap %zu in %d, peak %zu, VRAM %zu, lowest free %zu, files %d (max %d)\n", clk, why, live, nlive, peak, vtop, vlow, nfd, fd_max);
}
static void at_title(void) { char b[40]; snprintf(b, sizeof b, "title %d", ++titles); mem_report(b); peak = live; vlow = vlimit - vtop; }
static void mark(int compare) {                         /* script: "base" ... "same": nothing may have grown in between */
    if(compare && n0 >= 0 && (live != l0 || vtop != v0 || nlive != k0 || nfd != f0)) {
        static site_t s[256]; int n = by_site(s);
        checks++; printf("GROWTH [%.2f]: heap %+ld, blocks %+d, VRAM %+ld, files %+d\n", clk, (long)live - (long)l0, nlive - k0, (long)vtop - (long)v0, nfd - f0);
        for(int i = 0; i < n; i++) { int j = 0; while(j < n0 && s0[j].who != s[i].who) j++; size_t o = j < n0 ? s0[j].n : 0; int k = j < n0 ? s0[j].k : 0; if(o != s[i].n) printf("  site %lx: %zu -> %zu bytes, %d -> %d blocks\n", (long)s[i].who, o, s[i].n, k, s[i].k); }
    } else if(compare) printf("SAME [%.2f]: heap %zu in %d, VRAM %zu\n", clk, live, nlive, vtop);
    n0 = by_site(s0); l0 = live; v0 = vtop; k0 = nlive; f0 = nfd;
}
static void finish(int code) {
    printf("HOST exit %d: %.1f s played, %d pictures, checks %d, max TA %zu of %zu, over %d, bad vertices %d, refused RAM %d VRAM %d disc %d\n", code, clk, frame, checks, ta_max, vbytes, over, bad_v, mem_failed, vfailed, io_failed);
    mem_report("end"); fflush(stdout); _exit(code ? code : checks ? 3 : 0);
}

static int npad = 1, idle_pad;
static double kv(const char *s);
static int set_machine(const char *s) {
    if(!strncmp(s, "seed=", 5)) { rd = ((uint32_t)kv(s) * 2654435761u | 1) * 31 | 1; } else if(!strncmp(s, "fps=", 4)) step = 1 / kv(s); else if(!strncmp(s, "jitter=", 7)) jitter = (int)kv(s);
    else if(!strncmp(s, "seek=", 5)) seek_s = kv(s); else if(!strncmp(s, "rate=", 5)) rate = kv(s); else if(!strncmp(s, "slow=", 5)) slow_max = kv(s);
    else if(!strncmp(s, "failread=", 9)) fail_read = kv(s); else if(!strncmp(s, "failnth=", 8)) fail_nth = (int)kv(s); else if(!strncmp(s, "shortread=", 10)) short_read = kv(s); else if(!strncmp(s, "failopen=", 9)) fail_open = kv(s);
    else if(!strncmp(s, "failfile=", 9)) { snprintf(fail_file, 40, "%s", s + 9); char *q = strchr(fail_file, ':'); fail_file_n = q ? atoi(q + 1) : 1; if(q) *q = 0; }     /* failfile=trafcar.pak:4 = its 4th read */
    else if(!strncmp(s, "missing=", 8)) snprintf(missing, sizeof missing, "%s", s + 8);
    else if(!strncmp(s, "failmem=", 8)) fail_mem = kv(s); else if(!strncmp(s, "failmemnth=", 11)) fail_after = (int)kv(s); else if(!strncmp(s, "ram=", 4)) ram_limit = (size_t)kv(s); else if(!strncmp(s, "failvram=", 9)) fail_vram = kv(s);
    else if(!strncmp(s, "log=", 4)) want_all = (int)kv(s); else if(!strncmp(s, "pads=", 5)) npad = (int)kv(s); else if(!strncmp(s, "idlepad=", 8)) idle_pad = (int)kv(s);
    else if(!strncmp(s, "vmudelay=", 9)) delay_us = (int)(kv(s) * 1e6);
    else if(!strncmp(s, "card", 4) && isdigit((unsigned char)s[4])) {      /* card0=plug ... */
        card_t *c = &C[s[4] - '0']; const char *v = s + 6;
        if(!strcmp(v, "plug")) c->plug = 1; else if(!strcmp(v, "unplug")) c->plug = 0; else if(!strcmp(v, "pull")) c->pull = 1; else if(!strncmp(v, "free", 4)) c->freeb = atoi(v + 4); else if(!strcmp(v, "rderr")) c->rderr = 1; else if(!strcmp(v, "ok")) c->rderr = c->wrerr = 0;
        else if(!strncmp(v, "wrerr", 5)) c->wrerr = atoi(v + 5); else if(!strcmp(v, "garble")) for(int i = 0; i < 2; i++) memset(c->d[i] + 700, 0x5a, 64); else if(!strcmp(v, "empty")) { c->on[0] = c->on[1] = 0; c->freeb = 200; } else return 0;
    } else return 0;
    return 1;
}
#define LOGN (1 << 20)
#define LINES 20000
#include "script.h"
void host_notex(int number, int who) {                  /* a mesh wants a picture that was never loaded */
    static uint8_t seen[8][2048]; if(who > 7 || number > 2047 || seen[who][number]) return; seen[who][number] = 1;
    check("mesh with a texture that is not loaded: number %d of pack %d", number, who);
}
cont_state_t *host_pad(int p) { static cont_state_t none; if(p == 0) script(); if(idle_pad && p == idle_pad) return &none; return p < npad ? &pad[p] : NULL; }

#include "movie.h"
movie_stat movie_last;
int movie_play(const char *path, const movie_opts *o) { (void)path; (void)o; return MOVIE_FAILED; }     /* tested on its own: tools/dc/movie_test.sh */

int main(int c, char **v) {
    if(c < 3) return 2;
    data = v[1]; setvbuf(stdout, NULL, _IOLBF, 0); (void)quiet;
    FILE *f = fopen(v[2], "r"); char b[512]; if(!f) return 2;
    while(fgets(b, sizeof b, f) && nline < 20000) { b[strcspn(b, "\r\n")] = 0; line[nline++] = __real_malloc(strlen(b) + 1); strcpy(line[nline - 1], b); } fclose(f);
    for(int i = 3; i < c; i++) set(v[i]);
    T[0].used = 1; pthread_cond_init(&T[0].cv, NULL); pthread_mutex_lock(&big);
    int r = viewer_main(); printf("MAIN RETURNED %d [%.2f] stage %s\n", r, clk, stage); finish(4); return 4;
}
