/* tools/regress: the PC machine of the regression check (docs/REGRESS.md). Based on tools/soak/host/host.c.
 * usage: vh DATA OUT SCRIPT|- [KEY=VALUE ...]     exit: 0 end reached, 3 a check failed, 4 main() returned, 5 script stuck, 6 hang, 7 end reached, but rounds were refused and left out (script.h, back), 1 ASan
 *   start=ac     the disc's start.txt          frames=N   stop after N pictures         shots=150,300   pictures of these frames
 *   ram=N        heap limit                    dump=1     also write NAME.ta and NAME.vram for every picture
 *   who=N:ADDR   write OUT/who.txt: who sent what is in the fullest tile of the translucent list, for pictures with N triangles or more there (tilewho.h)
 *   put=x,y,z,dx,dz   the first start of the drive is there and not where the game wants it
 *   tiles=1      also write OUT/tiles.txt: how full the fullest tile of the translucent and of the cut-out list is, a line per picture. Without it too: tile_max, tile_max_at, tile_160, tile_170 in OUT/stat.txt and a line TILE for
 *                every scene with more than 160 translucent triangles in one tile (tileload.h; the console reports 0x0200 above about 170), and OUT/tile.txt: every picture above 140 (picture, seconds, that count, with the culled ones, tile, car, most of them with one texture word, game steps since the picture before (0: pause, free view, menus), culling mode of the city, 3 = normal (Y in the free view changes it))
 *   fps=N        pictures at that rate; the controller answers 60 times a second no matter how long a picture takes, sounds have a length. Without it: 1/30 s of waiting per picture, as always
 *     input=FILE   what the player does, by time: lines "STEP BUTTONS JOYX LTRIG RTRIG" (BUTTONS as in the scripts, - = none), valid from that 1/60 s after the first step of the drive on
 *     stepinput=FILE   the same, but the lines count the steps of the drive and not the time: such a drive repeats exactly (tools/clear)
 *     jitter=MS    the clock is read up to so much later in some pictures     rnd=MS  render time the chip reports     stepshots=7,19   pictures after these steps (7+12k exist at 60, 30, 20 and 15)
 *     steps=N      stop after N steps      writes OUT/steps.txt (car, traffic) and OUT/events.txt (sounds, display, game), a line per game step: tools/regress/fps.py compares two of them
 * built with -DSOAK (tools/soak/build_host.sh) also: failread= shortread= failopen= failnth= failfile=NAME:N slow= missing= failmem= failmemnth= failvram= pads=N (0 = the controller is pulled out) idlepad= lid= lidread=N:S deaf=1 stall=N card0=... (docs/SOAK.md)
 *   cardN=plug unplug pull freeN rderr ok wrerrN garble empty swap verN   memory card N; swap = another card in its place, ver = number of the format     cardfile=FILE   card 0 from that file, and back at the end
 *   clear=VALUE  the Crazy X stage counts as cleared with that record (steps, cm or points)     earn=CENTS  the round in the city ends with that sum     timeup=CENTS  the clock runs out in the next step, with that sum: TIME UP and all that follows     (the results are the game's own, src/ knows nothing of it: ld --wrap)
 *   carddelay=US every call for the memory card takes that long     cardlog=1  a line for every write (HOST card), and one for every save with the pictures that did not say so
 * One thread runs at a time and time is a counter, so a run repeats exactly. Writes OUT/trace.txt (a line per frame), OUT/stat.txt, OUT/NAME.ppm. */
#include "kos.h"
#undef printf
#undef __asm__
#include <stdarg.h>
#include <ctype.h>
#include <time.h>
#include <errno.h>
#include <execinfo.h>
#include "fakevmu.h"
#include "movie.h"
#include "soft.h"
uint8_t host_sq[32] __attribute__((aligned(32)));
static float mtx[4][4]; float (*host_m)[4] = mtx;
int host_demo, host_poke, host_time = -1, host_unlock;
int viewer_main(void); void drive_pose(float p[3], float r[3][3]); void prog_unlock_all(void);
static uint8_t vram[8 << 20], ta[8 << 20]; static uint32_t pal[1024]; static int pt_ref = 128; static float bg[3];
static double clk, clk_max = 4000; static int frame, bad_v, over, checks, nframes = 1 << 30, dump; static const char *data, *out, *start = "---";
static FILE *trace, *f_step, *f_ev;
static double t0; static double fps_n, jitter, in_t, vb; static int in_v; static int gsteps, step_max, rnd_us, sshots[256], nsshots;      /* fps=: host_steps.h */
static void finish(int code);
#ifdef AGAIN
static void ag_picture(void);
#endif
static void where(void) { void *p[14]; int n = backtrace(p, 14); fputs("  at", stdout); for(int i = 2; i < n - 3; i++) fprintf(stdout, " %lx", (long)p[i] - 1); fputc('\n', stdout); }
#ifdef SOAK
static int deaf, stall; static double lid_until, lid_s; static int lid_n;      /* lidread=N:S: the lid opens for S seconds in the N-th read from now on; deaf: the game hears no button, 1 = never, 2 = at the title after a round it refused, 3 = at the choice of the driver; stall: the n-th opening of a file from now on never comes back */
void host_disc_wait(void);
static int pad_gone; static double slow_max, fail_read, short_read, fail_open, fail_mem, fail_vram, dog; static char missing[256], fail_file[40]; static int fail_file_n, fail_nth = -1, fail_after = -1, io_failed, npad = 1, idle_pad; static const char *stage = "start";
static uint32_t rd = 77; static double rnd1(void) { rd ^= rd << 13; rd ^= rd >> 17; rd ^= rd << 5; return (rd >> 1) / 2147483648.0; } static void seed(double n) { rd = 77u ^ ((uint32_t)n * 2654435761u); if(!rd) rd = 77; }
void host_watchdog(int n) { dog = n ? clk + n : 0; }
void host_stage(const char *n) { stage = n; }
#else
static void seed(double n) { (void)n; }
#endif
static void check(const char *f, ...) { va_list a; va_start(a, f); if(checks++ < 40) { fprintf(stdout, "CHECK [%.2f] ", clk); vfprintf(stdout, f, a); fputc('\n', stdout); where(); } va_end(a); }

/* ---------------------------------------------------------------- threads: the game's pthread calls end here (ld --wrap) */
#define NT 8
int __real_pthread_mutex_lock(pthread_mutex_t *);
static struct { pthread_cond_t cv; double wake; void *on; int used; } T[NT];
static pthread_mutex_t big = PTHREAD_MUTEX_INITIALIZER; static int cur, nth = 1; static __thread int me;
static void turn(void) {
    int b = -1;
    for(int i = 0; i < nth; i++) if(T[i].used && !T[i].on && (b < 0 || T[i].wake < T[b].wake || (T[i].wake == T[b].wake && b == me))) b = i;
    if(b < 0) { fprintf(stdout, "HANG [%.2f] every thread waits for a semaphore\n", clk); finish(6); }
    if(T[b].wake > clk) clk = T[b].wake;
    if(clk > clk_max) { fprintf(stdout, "HANG [%.2f] too long\n", clk); where(); finish(6); }
    if(b != me) { cur = b; pthread_cond_signal(&T[b].cv); while(cur != me) pthread_cond_wait(&T[me].cv, &big); }
#ifdef SOAK
    if(dog && clk > dog && !me) { fprintf(stdout, "HANG [%.2f] stage %s: watchdog\n", clk, stage); where(); finish(6); }
#endif
}
static void rest(double t) { T[me].wake = clk + t; turn(); }
int __wrap_sched_yield(void) { rest(1e-4); return 0; }
int __wrap_usleep(useconds_t u) { rest(u * 1e-6); return 0; }
void thd_sleep(int ms) { rest(ms / 1000.0); }
int __wrap_sem_init(sem_t *s, int shared, unsigned n) { (void)shared; memset(s, 0, sizeof *s); *(int *)s = (int)n; return 0; }
int __wrap_sem_wait(sem_t *s) { while(*(volatile int *)s <= 0) { T[me].on = s; turn(); } --*(int *)s; return 0; }
int __wrap_sem_trywait(sem_t *s) { if(*(int *)s <= 0) { errno = EAGAIN; return -1; } --*(int *)s; return 0; }
int __wrap_sem_post(sem_t *s) { ++*(int *)s; for(int i = 0; i < nth; i++) if(T[i].on == s) { T[i].on = NULL; T[i].wake = clk; break; } return 0; }
int __wrap_pthread_mutex_lock(pthread_mutex_t *m) { while(*(volatile int *)m) rest(2e-4); *(int *)m = me + 1; return 0; }
int __wrap_pthread_mutex_unlock(pthread_mutex_t *m) { if(*(int *)m != me + 1) check("unlock of a lock of thread %d", *(int *)m - 1); *(int *)m = 0; return 0; }
typedef struct { void *(*f)(void *); void *a; int n; } born_t;
static void *entry(void *p) { born_t b = *(born_t *)p; me = b.n; __real_pthread_mutex_lock(&big); while(cur != me) pthread_cond_wait(&T[me].cv, &big); b.f(b.a); T[me].used = 0; T[me].on = NULL;
    int k = -1; for(int i = 0; i < nth; i++) if(T[i].used && !T[i].on && (k < 0 || T[i].wake < T[k].wake)) k = i;
    if(k >= 0) { cur = k; pthread_cond_signal(&T[k].cv); } __real_pthread_mutex_unlock(&big); return NULL; }
static born_t born[NT];      /* not malloc: the refusals are meant for the game */
void *thd_create(bool d, void *(*f)(void *), void *a) { pthread_t t; born_t *b; (void)d; if(nth >= NT) return NULL; b = &born[nth]; b->f = f; b->a = a; b->n = nth; pthread_cond_init(&T[nth].cv, NULL); T[nth].used = 1; T[nth].wake = clk; T[nth].on = NULL; nth++; pthread_create(&t, NULL, entry, b); pthread_detach(t); return b; }
uint64_t timer_us_gettime64(void) { return (uint64_t)(clk * 1e6 + (fps_n > 0 ? 5 : 0)); }
time_t __wrap_time(time_t *t) { time_t v = 1000000000 + (time_t)clk; if(t) *t = v; return v; }

/* ---------------------------------------------------------------- RAM */
void *__real_malloc(size_t); void *__real_calloc(size_t, size_t); void *__real_memalign(size_t, size_t); void __real_free(void *);
#define NB (1 << 16)
static struct { void *p; size_t n; void *who; } B[NB]; static size_t live, peak, ram_limit = 14 << 20; static int nlive, mem_failed;
static unsigned slot_of(void *p) { return (unsigned)(((uintptr_t)p >> 4) * 2654435761u >> 16) & (NB - 1); }
static int refuse(size_t n) {
#ifdef SOAK
    if((fail_after > 0 && !--fail_after) || (fail_mem > 0 && rnd1() < fail_mem)) { mem_failed++; fprintf(stdout, "NOMEM [%.2f] stage %s: %zu bytes refused on purpose\n", clk, stage, n); where(); return 1; }
#endif
    if(live + n <= ram_limit) return 0; mem_failed++; fprintf(stdout, "NOMEM [%.2f] %zu bytes refused, %zu in use\n", clk, n, live); where(); return 1; }
static void *note(void *p, size_t n, void *who) { if(!p) return p; unsigned i = slot_of(p); while(B[i].p && B[i].p != (void *)1) i = (i + 1) & (NB - 1); B[i].p = p; B[i].n = n; B[i].who = who; live += n + 8; nlive++; if(live > peak) peak = live; return p; }
void *__wrap_malloc(size_t n) { return refuse(n) ? NULL : note(__real_malloc(n), n, __builtin_return_address(0)); }
void *__wrap_calloc(size_t a, size_t b) { return refuse(a * b) ? NULL : note(__real_calloc(a, b), a * b, __builtin_return_address(0)); }
extern int city_give(void) __attribute__((weak));
static int frag, frag_n;                                /* frag=N: a large block finds its room only after N parts of the city were given back */
static int city_file(void); static size_t hole;          /* hole=N: as after hours of play: no piece of N bytes or more in one while a city is loaded, from its traffic on. Above 440000: the large files, which have their own place on the console */
void *__wrap_memalign(size_t a, size_t n) { if(hole && n >= hole && n < 440000 && city_file()) { mem_failed++; fprintf(stdout, "NOMEM [%.2f] %zu bytes: no such hole\n", clk, n); return NULL; }
    if(frag && n >= 64000 && city_give) for(int k = 0; k < frag && city_give(); k++) frag_n++;
    return refuse(n) ? NULL : note(__real_memalign(a, n), n, __builtin_return_address(0)); }
void __wrap_free(void *p) { if(!p) return; unsigned i = slot_of(p), k = 0; while(B[i].p && B[i].p != p && k++ < NB) i = (i + 1) & (NB - 1); if(B[i].p == p) { live -= B[i].n + 8; nlive--; B[i].p = (void *)1; } __real_free(p); }
void *__wrap_realloc(void *p, size_t n) { if(!p) return refuse(n) ? NULL : note(__real_malloc(n), n, __builtin_return_address(0)); unsigned i = slot_of(p), k = 0; while(B[i].p && B[i].p != p && k++ < NB) i = (i + 1) & (NB - 1); if(!n) { __wrap_free(p); return NULL; } size_t o = B[i].p == p ? B[i].n : 0; if(refuse(n)) return NULL; void *q = note(__real_malloc(n), n, __builtin_return_address(0)); if(q) { memcpy(q, p, o < n ? o : n); __wrap_free(p); } return q; }
struct mallinfo __wrap_mallinfo(void) { struct mallinfo m = { 0 }; m.uordblks = (int)live; return m; }
typedef struct { void *who; size_t n; int k; } site_t;
static int by_site(site_t *o) { int n = 0; for(int i = 0; i < NB; i++) if((uintptr_t)B[i].p > 1) { int j = 0; while(j < n && o[j].who != B[i].who) j++; if(j == n) { if(n == 256) continue; o[n].who = B[i].who; o[n].n = 0; o[n++].k = 0; } o[j].n += B[i].n; o[j].k++; } return n; }

/* ---------------------------------------------------------------- disc */
static double seek_s = 0.03, rate = 3.0e6; static int nfd, fd_max, nopen, nread, nseek; static long long rbytes;
static struct { int on; off_t next; int got; char name[40]; } F[1024];
static int city_file(void) { for(int i = 0; i < 1024; i++) if(F[i].on && F[i].got && (!strcmp(F[i].name, "ac.pak") || !strcmp(F[i].name, "lv.pak") || !strcmp(F[i].name, "sa.pak"))) return 1; return 0; }
file_t fs_open(const char *n, int f) {
    char b[600]; const char *s = strrchr(n, '/') + 1; (void)f; int h;
    rest(seek_s);
#ifdef SOAK
    if(stall > 0 && !--stall) for(fprintf(stdout, "STALL [%.2f] %s\n", clk, s); ; ) rest(.1);
    if(clk < lid_until) { if(me) return -1; host_disc_wait(); }
    if((*missing && strstr(missing, s)) || (fail_open > 0 && rnd1() < fail_open)) { io_failed++; fprintf(stdout, "DISC [%.2f] open %s refused\n", clk, s); return -1; }
    if(!strcmp(s, "start.txt") && !strcmp(start, "---")) return -1;
#endif
    if(!strcmp(s, "start.txt")) { h = fileno(tmpfile()); if(write(h, start, strlen(start)) < 0) return -1; lseek(h, 0, SEEK_SET); }
    else { snprintf(b, sizeof b, "%s/%s", data, s); h = open(b, O_RDONLY); }
    if(h >= 0) { nopen++; if(++nfd > fd_max) fd_max = nfd; if(nfd > 8) check("%d files open, KallistiOS allows 8", nfd); F[h].on = 1; F[h].got = 0; if(!strcmp(s, "trafcar.pak")) for(int i = 0; i < 1024; i++) F[i].got = 1; F[h].next = -1; snprintf(F[h].name, 40, "%s", s); } else fprintf(stdout, "NOFILE %s\n", s);
    return h;
}
static int okf(file_t f, const char *w) { if(f < 0 || f > 1023 || !F[f].on) { check("%s of a file that is not open (%d)", w, f); return 0; } return 1; }
void fs_close(file_t f) { if(!okf(f, "close")) return; F[f].on = 0; nfd--; close(f); }
off_t fs_seek(file_t f, off_t o, int w) { return okf(f, "seek") ? lseek(f, o, w) : -1; }
ssize_t fs_read(file_t f, void *b, size_t n) {
    if(!okf(f, "read")) return -1;
    off_t p = lseek(f, 0, 1); int far = F[f].next != p; nread++; nseek += far; double t = (far ? seek_s : 0) + n / rate; size_t half = n / 2; ssize_t a = 0, c;
#ifdef SOAK
    if(slow_max > 0) t += rnd1() * slow_max;
    if(lid_n > 0 && !--lid_n) lid_until = clk + lid_s;
    if(clk < lid_until) { if(me) { rest(.004); return -1; } host_disc_wait(); }      /* as gdrom.c and disc.c: the main thread waits for the disc in the middle of a read, the others get an error at once */
#endif
    rest(t / 2);
    if(!okf(f, "read (closed meanwhile)")) return -1;
#ifdef SOAK
    if((*fail_file && !strcmp(fail_file, F[f].name) && !--fail_file_n) || (fail_nth > 0 && !--fail_nth) || (fail_read > 0 && rnd1() < fail_read)) { io_failed++; fprintf(stdout, "DISC [%.2f] stage %s read error in %s\n", clk, stage, F[f].name); return -1; }
    if(short_read > 0 && n > 2 && rnd1() < short_read) { io_failed++; fprintf(stdout, "DISC [%.2f] stage %s short read in %s\n", clk, stage, F[f].name); n = (size_t)(rnd1() * n); half = n / 2; }
#endif
    if(lseek(f, 0, 1) != p) check("file position of %s moved during a read", F[f].name);
    if(half) a = read(f, b, half);
    rest(t / 2);
    if(!okf(f, "read (closed meanwhile)")) return -1;
    c = read(f, (char *)b + half, n - half); if(c < 0) c = 0; rbytes += a + c; F[f].next = p + a + c;
    return a + c;
}
size_t fs_total(file_t f) { if(!okf(f, "size")) return 0; off_t c = lseek(f, 0, 1), e = lseek(f, 0, 2); lseek(f, c, 0); return e; }

/* ---------------------------------------------------------------- VRAM: best fit, 32 bytes in front of every block like pvr_mem_core.c */
static size_t vtop, vlimit, tn, vbytes, ta_max, vlow, opb_room; static int ta_max_at;
static struct { uint32_t at, n; int used, seen; void *who; } blk[8192], low[8192]; static int nlow, low_at; static size_t low_hole, hole_min = 1u << 31; static int hole_at;
static size_t largest(void);
static int nblk, vfailed, in_scene, in_list, finished;
void pvr_init(pvr_init_params_t *p) { size_t opb = 0; for(int i = 0; i < 5; i++) opb += p->opb_sizes[i] * 4 * 300; vbytes = p->vertex_buf_size; vlimit = (8 << 20) - 2 * 640 * 480 * 2 - 2 * vbytes - 2 * opb * (1 + p->opb_overflow_count) - 14560; vlow = vlimit; opb_room = opb * p->opb_overflow_count; }      /* 14560: tile matrices */
pvr_ptr_t pvr_mem_malloc(size_t want) {
    size_t n = ((want + 31) & ~31u) + 32; int b = -1;
    if(!nblk) { blk[0].at = 0; blk[0].n = vlimit; nblk = 1; }
    for(int i = 0; i < nblk; i++) if(!blk[i].used && blk[i].n >= n && (b < 0 || blk[i].n < blk[b].n)) b = i;
#ifdef SOAK
    if(fail_vram > 0 && rnd1() < fail_vram) b = -1;
#endif
    if(b < 0) { size_t g = 0; for(int i = 0; i < nblk; i++) if(!blk[i].used && blk[i].n > g) g = blk[i].n; vfailed++; fprintf(stdout, "NOVRAM [%.2f] %zu bytes refused, free %zu, largest hole %zu\n", clk, want, vlimit - vtop, g); where(); return NULL; }
    if(blk[b].n > n && nblk < 8192) { memmove(blk + b + 2, blk + b + 1, (nblk - b - 1) * sizeof(blk[0])); blk[b + 1].at = blk[b].at + n; blk[b + 1].n = blk[b].n - n; blk[b + 1].used = 0; blk[b].n = n; nblk++; }
    blk[b].used = 1; blk[b].seen = -9; blk[b].who = __builtin_return_address(0); vtop += blk[b].n;
    if(vlimit - vtop < vlow) { vlow = vlimit - vtop; low_at = frame; low_hole = largest(); nlow = nblk; memcpy(low, blk, nblk * sizeof(blk[0])); }
    memset(vram + blk[b].at, 0xE3, blk[b].n);            /* a picture that was never loaded shows as noise of one colour */
    return (void *)(uintptr_t)(0xa4000000u + blk[b].at + 32);
}
static int find(uint32_t a) { int lo = 0, hi = nblk - 1; while(lo <= hi) { int m = (lo + hi) / 2; if(a < blk[m].at) hi = m - 1; else if(a >= blk[m].at + blk[m].n) lo = m + 1; else return m; } return -1; }
void pvr_mem_free(pvr_ptr_t p) {
    uint32_t a = (uint32_t)(uintptr_t)p - 0xa4000000u - 32; int i = nblk ? find(a) : -1;
    if(i < 0 || blk[i].at != a || !blk[i].used) { check("pvr_mem_free of %p, not a live block", p); return; }
    if(in_scene) check("VRAM freed inside a scene");
    if(finished && blk[i].seen == frame - 1) check("VRAM freed before pvr_wait_ready although the last picture used it");
    blk[i].used = 0; vtop -= blk[i].n;
    if(i + 1 < nblk && !blk[i + 1].used) { blk[i].n += blk[i + 1].n; memmove(blk + i + 1, blk + i + 2, (nblk - i - 2) * sizeof(blk[0])); nblk--; }
    if(i && !blk[i - 1].used) { blk[i - 1].n += blk[i].n; memmove(blk + i, blk + i + 1, (nblk - i - 1) * sizeof(blk[0])); nblk--; }
}
size_t pvr_mem_available(void) { return vlimit - vtop; }
static size_t largest(void) { size_t g = 0; for(int i = 0; i < nblk; i++) if(!blk[i].used && blk[i].n > g) g = blk[i].n; return g > 32 ? g - 32 : 0; }
void pvr_txr_load(const void *s, pvr_ptr_t d, uint32_t n) {
    uint32_t a = (uintptr_t)d & 0x7fffff; int i = nblk ? find(a) : -1; n &= ~31u;                 /* only whole 32-byte blocks arrive */
    if(i < 0 || !blk[i].used || a + n > blk[i].at + blk[i].n) { check("texture of %u bytes to %06x: outside a live block", n, a); return; }
    memcpy(vram + a, s, n);
}
void host_set(uint32_t r, uint32_t v) { if(r >= 0x1000 && r < 0x2000) pal[(r - 0x1000) / 4] = v; else if(r == 0x11c) pt_ref = v & 255; else { extern uint32_t soft_fog[]; if(r >= 0x200 && r < 0x400) soft_fog[(r - 0x200) / 4] = v; else if(r == 0xb8) soft_fog[128] = v; else if(r == 0xb0) soft_fog[129] = v; } }
void host_bg(float r, float g, float b) { bg[0] = r; bg[1] = g; bg[2] = b; }

/* ---------------------------------------------------------------- tile accelerator */
#include "tileload.h"
#include "tilewho.h"
static int hdrs, verts, tris[8], cur_l, strip, nheads, boxed; static int bad_t;
void pvr_dr_commit(void *p) {
    uint32_t *w = p; float *f = p; uint32_t kind = w[0] >> 29;
    if(!in_list) check("vertex data outside a list");
    if(tn + 32 <= sizeof ta) memcpy(ta + tn, p, 32);
    if(who_n) who_mark();
    tn += 32;
    if(kind == 7) {
        if(boxed) { check("vertex behind a user tile clip without a header"); boxed = 0; }
        for(int i = 1; i < 6; i++) if(!(fabsf(f[i]) < 1e9f) || (i == 3 && f[i] <= 0)) { if(!bad_v++) check("bad vertex, word %d %g", i, f[i]); }
        verts++; if(++strip > 2) tris[cur_l]++; if(w[0] >> 28 & 1) strip = 0;
    } else if(kind == 1) {                              /* user tile clip: tiles, the last ones belong to it */
        if(strip) check("user tile clip inside a strip"); boxed = 1;
        if((w[0] >> 24 != 0x24 && w[0] >> 24 != 0x20) || w[4] > w[6] || w[5] > w[7] || w[6] > 19 || w[7] > 14) check("user tile clip %08x: %u %u %u %u", w[0], w[4], w[5], w[6], w[7]);
    } else if(kind == 4) {
        if((w[0] >> 16 & 3) && ((w[0] >> 16 & 3) != 2 || !(w[0] >> 23 & 1) || !boxed)) check("header %08x wants a user tile clip", w[0]); boxed = 0;
        if(strip) check("strip not closed before a new header"); strip = 0; hdrs++; nheads++; cur_l = w[0] >> 24 & 7;
        if(w[0] & 8) {                                  /* textured: does the picture still exist? */
            uint32_t t = w[3], W = 8u << (w[2] >> 3 & 7), H = t >> 31 ? W : 8u << (w[2] & 7), px = 0, a = (t & 0x1fffff) << 3, fmt = t >> 27 & 7;
            for(uint32_t x = W, y = H; ; x >>= 1, y >>= 1) { uint32_t k = x * y; px += t >> 30 & 1 ? (k / 4 ? k / 4 : 1) : fmt == 5 ? k / 2 : fmt == 6 ? k : k * 2; if(!(t >> 31) || x == 1 || y == 1) break; }
            uint32_t n = px + (t >> 30 & 1 ? 2048 : 0), e = a + n - 1; int i = nblk ? find(e) : -1;     /* small tables are stored without their unused beginning: the last byte counts */
            if(i < 0 || !blk[i].used) { if(!bad_t++) check("texture at %06x + %u is not in a live block (tcw %08x)", a, n, t); } else blk[i].seen = frame;
        }
    } else if(kind) check("unknown TA command %08x", w[0]);
}
void pvr_list_begin(int l) { (void)l; if(!in_scene || in_list) check("list opened outside a scene or inside a list"); in_list = 1; }
void pvr_list_finish(void) { if(!in_list) check("no open list"); if(strip) { check("strip not closed at the end of a list"); strip = 0; } in_list = 0; }
void pvr_scene_begin(void) { if(in_scene) check("scene inside a scene"); if(finished) check("scene without pvr_wait_ready"); in_scene = 1; tn = 0; hdrs = verts = 0; memset(tris, 0, sizeof tris); }
static char want[40]; static int shots[64], nshots; static int nshot;
static void shot_name(const char *s) { snprintf(want, sizeof want, "%s", s); }
static void picture(void) {
    static uint8_t rgb[640 * 480 * 3]; char b[600]; FILE *f;
    soft_render(ta, tn < sizeof ta ? tn : sizeof ta, vram, pal, pt_ref, bg, rgb); nshot++;
    snprintf(b, sizeof b, "%s/%s.ppm", out, want); if((f = fopen(b, "wb"))) { fprintf(f, "P6\n640 480\n255\n"); fwrite(rgb, 1, sizeof rgb, f); fclose(f); }
    if(dump) { snprintf(b, sizeof b, "%s/%s.ta", out, want); if((f = fopen(b, "wb"))) { fwrite(ta, 1, tn, f); fclose(f); } snprintf(b, sizeof b, "%s/%s.vram", out, want); if((f = fopen(b, "wb"))) { fwrite(vram, 1, sizeof vram, f); fclose(f); } }
    *want = 0;
}
static long long sum_v, sum_t;
/* What the TA writes to VRAM: 12 bytes per piece of a strip (Strip_Len triangles) and 24 or 16 per vertex, and one pointer per piece and tile it touches; blocks of 32 (opaque) or 16 pointers.
 * [0] with the strip length of the headers, [1..4] as if all headers said 1, 2, 4, 6 */
static size_t st_max[5], st_now[5], sp_max[5], sp_now[5]; static int st_at, sp_at;
static void stored(void) {
    static uint16_t cnt[5][3][300]; static const int SL[4] = { 1, 2, 4, 6 }; int st = -1, L = 2, li = 0, tex = 24, now[4] = { 0, 0, 19, 14 }, cl[4] = { 0, 0, 19, 14 }; size_t n = tn < sizeof ta ? tn : sizeof ta;
    memset(cnt, 0, sizeof cnt); memset(st_now, 0, sizeof st_now); memset(sp_now, 0, sizeof sp_now);
    for(size_t o = 0; o + 32 <= n; o += 32) {
        uint32_t w = *(uint32_t *)(ta + o);
        if(w >> 29 == 1) { for(int i = 0; i < 4; i++) now[i] = ((uint32_t *)(ta + o))[4 + i] & 63; continue; }
        if(w >> 29 == 4) { int l = w >> 24 & 7; if((w >> 16 & 3) == 2) memcpy(cl, now, sizeof cl); else { cl[0] = cl[1] = 0; cl[2] = 19; cl[3] = 14; } li = l == 0 ? 0 : l == 4 ? 1 : 2; if(w >> 23 & 1) L = SL[w >> 18 & 3]; tex = w >> 3 & 1 ? w >> 2 & 1 ? 28 : 24 : 16; st = -1; continue; }
        if(w >> 29 != 7) continue;
        if(st < 0) st = o / 32; if(!(w >> 28 & 1)) continue;
        int k = o / 32 - st - 1, per = tex;
        for(int c = 0; c < 5 && k > 0; c++) { int len = c ? SL[c - 1] : L;
            for(int g = 0; g < k; g += len) { int m = k - g < len ? k - g : len, any = 0; uint32_t row[15] = { 0 };
                for(int i = g; i < g + m; i++) { float *a = (float *)(ta + (st + i) * 32), *b = a + 8, *d = b + 8, x0 = fminf(a[1], fminf(b[1], d[1])), x1 = fmaxf(a[1], fmaxf(b[1], d[1])), y0 = fminf(a[2], fminf(b[2], d[2])), y1 = fmaxf(a[2], fmaxf(b[2], d[2]));
                    if(!(x1 >= 0 && x0 < 640 && y1 >= 0 && y0 < 480)) continue;
                    int a0 = x0 < 0 ? 0 : (int)x0 >> 5, a1 = x1 >= 640 ? 19 : (int)x1 >> 5, b0 = y0 < 0 ? 0 : (int)y0 >> 5, b1 = y1 >= 480 ? 14 : (int)y1 >> 5; any = 1;
                    if(a0 < cl[0]) a0 = cl[0]; if(b0 < cl[1]) b0 = cl[1]; if(a1 > cl[2]) a1 = cl[2]; if(b1 > cl[3]) b1 = cl[3]; if(a0 > a1) continue;
                    for(int y = b0; y <= b1; y++) row[y] |= (2u << a1) - (1u << a0); }
                if(any) { st_now[c] += 12 + (m + 2) * per; for(int y = 0; y < 15; y++) for(uint32_t q = row[y]; q; q &= q - 1) cnt[c][li][y * 20 + __builtin_ctz(q)]++; } } }
        st = -1;
    }
    for(int c = 0; c < 5; c++) { for(int l = 0; l < 3; l++) { int B = l ? 16 : 32; for(int i = 0; i < 300; i++) { int b = (cnt[c][l][i] + 1 + B - 2) / (B - 1); if(b > 1) sp_now[c] += (b - 1) * B * 4; } }
        if(st_now[c] > st_max[c]) { st_max[c] = st_now[c]; if(!c) st_at = frame + 1; } if(sp_now[c] > sp_max[c]) { sp_max[c] = sp_now[c]; if(!c) sp_at = frame + 1; } }
    size_t h = largest(); if(h < hole_min) hole_min = h, hole_at = frame + 1;
    if(sp_now[0] > opb_room) { static int said; if(!said++) check("tile lists: %zu bytes of spare blocks wanted, %zu there", sp_now[0], opb_room); }
}
uint32_t host_vbuf(void) { stored(); return (uint32_t)st_now[0]; }
static void memory_file(void) {
    char b[600]; snprintf(b, sizeof b, "%s/memory.txt", out); FILE *f = fopen(b, "w"); if(!f) return;
    fprintf(f, "stored %zu %zu %zu %zu %zu at %d\nspare %zu %zu %zu %zu %zu at %d\nspace %zu\nlowest %zu hole %zu at %d\nsmallest_hole_drawing %zu at %d\n", st_max[0], st_max[1], st_max[2], st_max[3], st_max[4], st_at, sp_max[0], sp_max[1], sp_max[2], sp_max[3], sp_max[4], sp_at, vlimit, vlow, low_hole, low_at, hole_min, hole_at);
    for(int i = 0; i < nlow; i++) if(low[i].used) fprintf(f, "blk %u %u %lx\n", low[i].at, low[i].n, (long)low[i].who); else fprintf(f, "hole %u %u\n", low[i].at, low[i].n);
    fclose(f);
}
static int card_log;
/* cardlog=1: is the warning on the screen in every picture that ends while the card is written? The line of viewer.c (note_draw) is found in what the chip got, the one of options.c by its question for the words */
#include "options.h"
static int words_asked;
const char *__real_prog_notice(void) __attribute__((weak)); const char *__wrap_prog_notice(void);
const char *__wrap_prog_notice(void) { const char *s = __real_prog_notice(); if(s && !strncmp(s, "Saving", 6) && (ui_loaded(UI_SET_MENU) || opt_loaded())) words_asked = 1; return s; }
static void wrote(int c, int whole) { fprintf(stdout, "HOST card %d %s at %.2f\n", c, whole ? "written" : "WRITTEN IN PART", clk); }
static void words(void) {
    static int on, n, without; static double from;
    if(!card_log) return;
    card_wrote = wrote; const int now = prog_busy() == 2; int say_ = words_asked; words_asked = 0;
    static const float at[3] = { 32, 440, 1000 }; uint32_t tcw = 0, w;      /* the place, and the words themselves in the texture the chip reads */
    static uint16_t want_[512 * 32]; static int made; int ja_note(const char *, uint16_t *, int); if(!made) { made = 1; if(!ja_note("SAVING. DO NOT REMOVE THE CARD OR TURN OFF", want_, 512)) printf("HOST no words for the saving in ja_data.h\n"); }
    for(size_t i = 0; now && !say_ && i + 32 <= tn; i += 32) { memcpy(&w, ta + i, 4); if(w >> 29 == 4) memcpy(&tcw, ta + i + 12, 4); else if(!memcmp(ta + i + 4, at, 12)) say_ = tcw && !memcmp(vram + ((tcw & 0x1fffff) << 3), want_, sizeof want_); }
    if(now) { if(!on) { on = 1; n = without = 0; from = clk; } n++; if(!say_) { without++; if(card_log > 1) fprintf(stdout, "HOST no words at %.2f\n", clk); } }
    else if(on) { on = 0; fprintf(stdout, "HOST save %.2f to %.2f, %d pictures, %d without words\n", from, clk, n, without); }
}
static FILE *f_tile; static int tl_max, tl_max_at, tl_160, tl_170;
extern int cd_cull; static int n_moved;                 /* steps of the car or of a replay since the last picture, steps.h */
static void tile_check(void) {
    const int moved = n_moved; n_moved = 0;
    static int last = -1000, most; const TileWorst w = tile_worst(ta, tn < sizeof ta ? tn : sizeof ta); float p[3], r[3][3];
    if(w.n > tl_max) tl_max = w.n, tl_max_at = frame + 1;
    if(w.n <= TILE_LOG) return;
    if(!f_tile) { char b[600]; snprintf(b, sizeof b, "%s/tile.txt", out); f_tile = fopen(b, "w"); }
    drive_pose(p, r); if(f_tile) fprintf(f_tile, "%d %.2f %d %d %d %d %.0f %.0f %.0f %d %08x %d %d\n", frame + 1, clk, w.n, w.ta, w.t % 20, w.t / 20, p[0], p[1], p[2], w.texn, w.tex, moved, cd_cull);
    if(w.n <= TILE_SAY) return;
    tl_170 += w.n > TILE_LIMIT; tl_160 += w.n > TILE_SAY; if(frame - last > 60) most = 0;            /* a new scene: not one in the 60 pictures before */
    if(w.n > most + 4) { fprintf(stdout, "TILE [%.2f] %d translucent triangles (%d with the culled ones) in tile %d,%d, picture %d, car %.0f %.0f %.0f, most (%d) with texture %08x\n", clk, w.n, w.ta, w.t % 20, w.t / 20, frame + 1, p[0], p[1], p[2], w.texn, w.tex); most = w.n; }
    last = frame;
}
void pvr_scene_finish(void) {
    words();
    float p[3], r[3][3]; int t = tris[0] + tris[4] + tris[2]; static double last;
    if(!in_scene || in_list) check("scene closed wrongly");
    in_scene = 0; finished = 1; stored(); tile_check(); who_picture(tn < sizeof ta ? tn : sizeof ta, frame + 1); if(tiles) tile_load(ta, tn < sizeof ta ? tn : sizeof ta, frame + 1, clk), fputc('\n', tiles); if(st_now[0] > ta_max) { ta_max = st_now[0]; ta_max_at = frame + 1; } if(st_now[0] > vbytes && !over++) check("vertex buffer overflow: %zu of %zu bytes", st_now[0], vbytes);
    frame++; sum_v += verts; sum_t += t; drive_pose(p, r);
    fprintf(trace, "%d %zu %d %d %d %d %d %.2f %.2f %.2f\n", frame, tn, hdrs, verts, tris[0], tris[4], tris[2], p[0], p[1], p[2]);
    for(int i = 0; i < nshots; i++) if(shots[i] == frame) snprintf(want, sizeof want, "%05d", frame);
    if(fps_n > 0) { static int before; for(int i = 0; i < nsshots; i++) if(sshots[i] == gsteps && gsteps != before) snprintf(want, sizeof want, "s%05d", gsteps); before = gsteps; }
#ifdef AGAIN
    ag_picture();
#endif
    if(*want) picture();
    /* how long loading takes must not change the sea and the lights: after the first picture that follows a load the clock jumps to a full 50 s */
    if(fps_n > 0) { if(gsteps == 1 && in_v < 2) {        /* the same time of day at every rate */
        double was = clk; clk = (floor(clk / 1000) + 1) * 1000; vb = clk + 1 / fps_n; in_t = clk - .1; (void)was;
#ifdef SOAK
        t0 += clk - was;                                /* the script has not waited all that time: its limit (timeout) ran out here */
#endif
    } }
#ifndef SOAK
    else if(clk - last > .5 && !card_log) clk = (floor(clk / 50) + 1) * 50;
#endif
    if(jitter > 0) { static uint32_t q = 7; q = q * 1103515245u + 12345u; rest(jitter * (q >> 16 & 255) / 255); }
    last = clk;
    if(frame >= nframes || (step_max && gsteps >= step_max)) finish(0);
}

int pvr_wait_ready(void) { double T = 1 / fps_n; if(fps_n <= 0) { rest(1 / 30.0); finished = 0; return 0; } if(vb < clk - 1e-9) vb += ceil((clk - vb) / T - 1e-6) * T; rest(vb > clk ? vb - clk : 0); vb += T; finished = 0; return 0; }
int pvr_wait_render_done(void) { rest(1 / 120.0); finished = 0; return 0; }

/* ---------------------------------------------------------------- reports */
static site_t s0[256]; static int n0 = -1, titles; static size_t l0, v0; static int k0, f0;
static void mem_report(const char *why) { printf("MEM %s: heap %zu in %d, peak %zu, VRAM %zu, lowest free %zu, files %d (max %d)\n", why, live, nlive, peak, vtop, vlow, nfd, fd_max); }
static void at_title(void) { char b[40]; snprintf(b, sizeof b, "title %d", ++titles); mem_report(b); }
static void mark(int compare) {
    if(compare && n0 >= 0 && (live > l0 || vtop > v0 || nlive > k0 || nfd > f0)) {
        static site_t s[256]; int n = by_site(s);
        checks++; printf("GROWTH heap %+ld, blocks %+d, VRAM %+ld, files %+d\n", (long)live - (long)l0, nlive - k0, (long)vtop - (long)v0, nfd - f0);
        for(int i = 0; i < n; i++) { int j = 0; while(j < n0 && s0[j].who != s[i].who) j++; size_t o = j < n0 ? s0[j].n : 0; if(o < s[i].n) printf("  site %lx: %zu -> %zu bytes\n", (long)s[i].who, o, s[i].n); }
    } else if(compare) printf("SAME heap %zu in %d, VRAM %zu\n", live, nlive, vtop);
    n0 = by_site(s0); l0 = live; v0 = vtop; k0 = nlive; f0 = nfd;
}
extern uint8_t card_mem[8][256][512];                   /* the blocks of the replays, fakevmu.c */
static char card_file[300];                             /* cardfile=: the card in the first place, kept for the next run */
static void finish(int code) {
    static int once; if(once++) _exit(code);
    if(*card_file) { FILE *f = fopen(card_file, "wb"); if(f) { fwrite(&C[0], sizeof C[0], 1, f); fwrite(card_mem[0], sizeof card_mem[0], 1, f); fclose(f); } }
    char b[600]; snprintf(b, sizeof b, "%s/stat.txt", out); FILE *f = fopen(b, "w"); code = code && code != 7 ? code : checks ? 3 : code;
    fprintf(f, "exit %d\nframes %d\nseconds %.2f\nchecks %d\nta_max %zu\nta_max_at %d\nta_size %zu\noverflow %d\nbad_vertices %d\nbad_textures %d\nram_refused %d\nvram_refused %d\nheap_peak %zu\nheap_end %zu\nvram_free_min %zu\nfiles_max %d\ndisc_opens %d\ndisc_reads %d\ndisc_seeks %d\ndisc_kb %lld\nverts_mean %lld\ntris_mean %lld\nshots %d\ntile_max %d\ntile_max_at %d\ntile_160 %d\ntile_170 %d\n",
        code, frame, clk, checks, ta_max, ta_max_at, vbytes, over, bad_v, bad_t, mem_failed, vfailed, peak, live, vlow, fd_max, nopen, nread, nseek, rbytes / 1024, sum_v / (frame ? frame : 1), sum_t / (frame ? frame : 1), nshot, tl_max, tl_max_at, tl_160, tl_170);
#ifdef SOAK
    fprintf(stdout, "HOST exit %d: %.1f s played, %d pictures, checks %d, max TA %zu of %zu, over %d, bad vertices %d, refused RAM %d VRAM %d disc %d, RAM peak %zu of %zu, VRAM lowest free %zu\n", code, clk, frame, checks, ta_max, vbytes, over, bad_v, mem_failed, vfailed, io_failed, peak, ram_limit, vlow);
#endif
    fclose(f); memory_file(); fclose(trace); if(tiles) fclose(tiles); if(f_tile) fclose(f_tile); if(f_step) { fclose(f_step); fclose(f_ev); } fflush(stdout); _exit(code);
}
#ifdef AGAIN
static int ag_set(const char *);
#endif
static double kv(const char *s); static void in_read(const char *fn); static int in_steps, bot_set(const char *);
static int set_machine(const char *s) {
    if(!strncmp(s, "seek=", 5)) seek_s = kv(s); else if(!strncmp(s, "rate=", 5)) rate = kv(s); else if(!strncmp(s, "ram=", 4)) ram_limit = (size_t)kv(s);
    else if(!strncmp(s, "log=", 4)) ; else if(!strncmp(s, "seed=", 5)) seed(kv(s)); else if(!strncmp(s, "dump=", 5)) dump = (int)kv(s); else if(!strncmp(s, "tiles=", 6)) { char b[600]; snprintf(b, sizeof b, "%s/tiles.txt", out); tiles = fopen(b, "w"); } else if(!strncmp(s, "frames=", 7)) nframes = (int)kv(s);
    else if(!strncmp(s, "who=", 4)) { char b[600]; const char *q = strchr(s, ':'); who_n = (int)kv(s); if(q) who_m = (void *)(uintptr_t)strtoull(q + 1, NULL, 16); snprintf(b, sizeof b, "%s/who.txt", out); who_f = fopen(b, "w"); }
    else if(!strncmp(s, "start=", 6)) start = s + 6;
    else if(!strncmp(s, "fps=", 4)) fps_n = kv(s); else if(!strncmp(s, "jitter=", 7)) jitter = kv(s) / 1000; else if(!strncmp(s, "steps=", 6)) step_max = (int)kv(s); else if(!strncmp(s, "rnd=", 4)) rnd_us = (int)(kv(s) * 1000); else if(!strncmp(s, "input=", 6)) in_read(s + 6); else if(!strncmp(s, "stepinput=", 10)) { in_read(s + 10); in_steps = 1; }
    else if(!strncmp(s, "stepshots=", 10)) { for(const char *q = s + 9; q && nsshots < 256; q = strchr(q + 1, ',')) sshots[nsshots++] = atoi(q + 1); }
    else if(!strncmp(s, "shots=", 6)) { for(const char *q = s + 5; q && nshots < 64; q = strchr(q + 1, ',')) shots[nshots++] = atoi(q + 1); }
    else if(!strncmp(s, "cardlog=", 8)) card_log = (int)kv(s);
    else if(!strncmp(s, "carddelay=", 10)) delay_us = (int)kv(s);                 /* microseconds: the memory card takes time, as a real one does */
#ifdef SOAK
    else if(!strncmp(s, "until=", 6)) clk_max = kv(s); else if(!strncmp(s, "slow=", 5)) slow_max = kv(s); else if(!strncmp(s, "failread=", 9)) fail_read = kv(s); else if(!strncmp(s, "failnth=", 8)) fail_nth = (int)kv(s);
    else if(!strncmp(s, "shortread=", 10)) short_read = kv(s); else if(!strncmp(s, "failopen=", 9)) fail_open = kv(s); else if(!strncmp(s, "failmem=", 8)) fail_mem = kv(s); else if(!strncmp(s, "frag=", 5)) frag = (int)kv(s); else if(!strncmp(s, "hole=", 5)) hole = (size_t)kv(s); else if(!strncmp(s, "failmemnth=", 11)) fail_after = (int)kv(s); else if(!strncmp(s, "failvram=", 9)) fail_vram = kv(s);
    else if(!strncmp(s, "failfile=", 9)) { snprintf(fail_file, 40, "%s", s + 9); char *q = strchr(fail_file, ':'); fail_file_n = q ? atoi(q + 1) : 1; if(q) *q = 0; }
    else if(!strncmp(s, "missing=", 8)) snprintf(missing, sizeof missing, "%s", s + 8); else if(!strncmp(s, "pads=", 5)) { npad = (int)kv(s); if(!npad) pad_gone = 1; } else if(!strncmp(s, "deaf=", 5)) deaf = (int)kv(s); else if(!strncmp(s, "stall=", 6)) stall = (int)kv(s); else if(!strncmp(s, "lidread=", 8)) { const char *q = strchr(s, ':'); lid_n = (int)kv(s); lid_s = q ? atof(q + 1) : 3; } else if(!strncmp(s, "idlepad=", 8)) idle_pad = (int)kv(s); else if(!strncmp(s, "vmudelay=", 9)) delay_us = (int)(kv(s) * 1e6);
#endif
    else if(!strncmp(s, "card", 4) && isdigit((unsigned char)s[4])) {
        card_t *c = &C[s[4] - '0']; const char *v = s + 6;
        if(!strcmp(v, "plug")) { c->pull = 0; c->plug = 1; } else if(!strcmp(v, "unplug")) c->plug = 0; else if(!strcmp(v, "pull")) c->pull = 1; else if(!strncmp(v, "free", 4)) c->freeb = atoi(v + 4); else if(!strcmp(v, "rderr")) c->rderr = 1; else if(!strcmp(v, "ok")) c->rderr = c->wrerr = 0;
        else if(!strncmp(v, "wrerr", 5)) c->wrerr = atoi(v + 5); else if(!strcmp(v, "garble")) for(int i = 0; i < 2; i++) { if(c->on[i]) memset(c->d[i] + 700, 0x5a, 64); } else if(!strcmp(v, "empty")) { memset(c->on, 0, sizeof c->on); c->freeb = 200; } else if(!strcmp(v, "swap")) { card_t t = C[0]; C[0] = C[1]; C[1] = t; C[0].plug = 1; C[1].plug = 0; }     /* another card in the same place; the first one waits in C[1] */
        else if(!strncmp(v, "ver", 3)) { for(int i = 0; i < 2; i++) if(c->on[i]) c->d[i][640 + 4] = (uint8_t)atoi(v + 3); }     /* number of the format */
        else return 0; }
    else if(!strncmp(s, "cardfile=", 9)) { snprintf(card_file, sizeof card_file, "%s", s + 9); FILE *f = fopen(card_file, "rb"); if(f) { if(fread(&C[0], sizeof C[0], 1, f) != 1) C[0] = (card_t){ .plug = 1, .freeb = 200 }; else if(fread(card_mem[0], sizeof card_mem[0], 1, f) != 1) memset(card_mem[0], 0, sizeof card_mem[0]); fclose(f); } }
#ifdef AGAIN
    else if(ag_set(s)) ;
#endif
    else return bot_set(s);
    return 1;
}
static const int want_all = 1;
#define LOGN (1 << 20)
#ifdef SOAK
#define LINES 20000
#else
#define LINES 4000
#endif
#include "script.h"
#include "steps.h"
#ifdef SOAK
void host_notex(int number, int who) { static uint8_t seen[8][2048]; if(who > 7 || number < 0 || number > 2047 || seen[who][number]) return; seen[who][number] = 1; check("mesh with a texture that is not loaded: number %d of pack %d", number, who); }
int host_pads_lost(void) { int r = pad_gone; pad_gone = 0; return r; }      /* pads.c: once, when the pad used last does not answer any more */
cont_state_t *host_pad(int p) { static cont_state_t none; if(!p) { script(); if(deaf == 1 || (deaf == 2 && back_k) || (deaf == 3 && screen_now == 3)) return &none; if(host_unlock) { prog_unlock_all(); host_unlock = 0; } } if(idle_pad && p == idle_pad) return &none; return p < npad ? &pad[p] : NULL; }
#else
#ifdef AGAIN
cont_state_t *host_pad(int p) { static cont_state_t s; if(p) return NULL; script(); if(host_unlock) { prog_unlock_all(); host_unlock = 0; } if(ag_on) { s = ag_at(ag_step + 1); return &s; } return &pad[0]; }
#else
cont_state_t *host_pad(int p) { if(p) return NULL; if(nin) return in_now(); if(nline) script(); if(host_unlock) { prog_unlock_all(); host_unlock = 0; } return &pad[0]; }
#endif
#endif
movie_stat movie_last;
int movie_play(const char *path, const movie_opts *o) { (void)path; if(frag && o && o->take) { void *p = o->take(318432); if(p) o->give(p); } return MOVIE_FAILED; }     /* tested on its own: tools/dc/movie_test.sh. frag: only its memory */

int main(int c, char **v) {
    if(c < 4) return 2;
    data = v[1]; out = v[2]; setvbuf(stdout, NULL, _IOLBF, 0); char b[600]; snprintf(b, sizeof b, "%s/trace.txt", out); if(!(trace = fopen(b, "w"))) return 2;
    if(strcmp(v[3], "-")) { FILE *f = fopen(v[3], "r"); if(!f) return 2; while(fgets(b, 512, f) && nline < LINES) { b[strcspn(b, "\r\n")] = 0; line[nline++] = strdup(b); } fclose(f); }
    for(int i = 4; i < c; i++) set(v[i]);
    T[0].used = 1; pthread_cond_init(&T[0].cv, NULL); __real_pthread_mutex_lock(&big);
    int r = viewer_main(); printf("MAIN RETURNED %d [%.2f]\n", r, clk); finish(4); return 4;
}
