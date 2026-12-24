/* PC test of src/dc/movie.c with a small model of KallistiOS (clock, disc with speed and seek time, texture memory, threads run in turn).
   movie_test DIR OUTDIR : every .ctm of DIR; writes one CRC per shown picture for movie_test.py. The real machine is NOT tested. */
#include <kos.h>
#include <dirent.h>
#include <unistd.h>
#include "audio.h"
#include "movie.h"
static double now_us; static int fails, bad;
#define CK(x) do { if(!(x)) { fails++; printf("  FAILED: %s (line %d)\n", #x, __LINE__); } } while(0)
uint64_t timer_us_gettime64(void) { return (uint64_t)now_us; }
/* ---- texture memory */
static struct { uint8_t *p; size_t n; } T[8]; static size_t vram, vram_max; static int novram;
pvr_ptr_t pvr_mem_malloc(size_t n) { if(novram && !--novram) return NULL; if(n & 31) bad++; for(int i = 0; i < 8; i++) if(!T[i].p) { T[i].p = memalign(32, n); memset(T[i].p, 0xEE, n); T[i].n = n; vram += n; if(vram > vram_max) vram_max = vram; return T[i].p; } return NULL; }
void pvr_mem_free(pvr_ptr_t p) { for(int i = 0; i < 8; i++) if(T[i].p == p) { free(p); T[i].p = NULL; vram -= T[i].n; return; } bad++; }
static size_t moved;
void pvr_txr_load(const void *s, pvr_ptr_t d, uint32_t n) { if((n & 31) || ((uintptr_t)d & 31) || ((uintptr_t)s & 3)) bad++; memcpy(d, s, n); moved += n; }
/* ---- disc */
typedef struct { uint8_t *d; size_t n, at; } F; static F file; static size_t budget = ~(size_t)0; static volatile int refuse; static int fail_at, opens; static uint32_t maxread;
file_t fs_open(const char *p, int m) { (void)p; (void)m; if(!file.d) return -1; opens++; file.at = 0; return 3; }
int fs_close(file_t f) { (void)f; opens--; return 0; }
size_t fs_total(file_t f) { (void)f; return file.n; }
off_t fs_seek(file_t f, off_t o, int w) { (void)f; (void)w; file.at = o; return o; }
ssize_t fs_read(file_t f, void *b, size_t n) { (void)f; if((uintptr_t)b & 31) bad++; if(fail_at && file.at > file.n / 2) { refuse = fail_at; fail_at = 0; } if(refuse) { if(refuse > 0) refuse--; file.at += n / 2; return -1; } if(n > budget) return -1; budget -= n; if(n > maxread) maxread = n; if(file.at + n > file.n) n = file.n - file.at; memcpy(b, file.d + file.at, n); file.at += n; return n; }
/* ---- sound: a clock that starts in aud_update */
static aud_read_fn srd; static void *su; static double s0; static uint32_t soff, slen; static uint8_t sb[AUD_READ_MAX] __attribute__((aligned(32)));
int aud_stream_open(int s, aud_read_fn r, void *u, int v) { (void)v; uint32_t h[16] __attribute__((aligned(32))); if(s != 1 || r(u, 0, h, 64)) return -1; if(memcmp(h, "CTBM", 4)) { return -1; } srd = r; su = u; soff = 2048; slen = 2048 + h[2] * h[3] * 2048; s0 = 0; return 0; }
int aud_stream_fill(int s) { (void)s; if(!srd || soff >= slen) return 0; uint32_t n = slen - soff < AUD_READ_MAX ? slen - soff : AUD_READ_MAX; CK(!srd(su, soff, sb, n)); soff += n; return 1; }
void aud_update(void) { if(srd && !s0) s0 = now_us; }
void aud_stream_close(int s) { (void)s; srd = NULL; s0 = 0; }
static int froze; void aud_stream_freeze(int s, int on) { CK(s == 1); froze += on ? 1 : -1; }
/* ---- memory in pieces: no piece larger than most */
static size_t most; static int took, gave;
static void *take(size_t n) { void *p = n > most ? NULL : memalign(32, n); took += p != NULL; return p; }
static void give(void *p) { gave++; free(p); }
/* ---- movie_play: real threads, the clock advances one screen frame per pvr_wait_ready */
cont_state_t pad; static int tick_n, press; static void tick(void) { tick_n++; pad.buttons = tick_n < 20 || tick_n == press ? 8 : 0; }
/* the lid is open for `open` s from the 60th picture of the screen on: reads fail from a little earlier on, the tick comes back when it is closed */
static double open_s; static void lid(void) { tick_n++; if(tick_n == 57) refuse = -1; if(tick_n == 60) { movie_pause(1); now_us += open_s * 1e6; refuse = 0; movie_pause(0); } }
int pvr_wait_ready(void) { now_us += 16683; usleep(150); return 0; }
int nprim; void pvr_prim(const void *p, size_t n) { (void)p; (void)n; nprim++; }
static uint32_t ctab[256]; static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) { while(n--) c = ctab[(c ^ *p++) & 255] ^ c >> 8; return c; }
static uint32_t rnd_ = 7; static uint32_t rnd(void) { rnd_ ^= rnd_ << 13; rnd_ ^= rnd_ >> 17; rnd_ ^= rnd_ << 5; return rnd_; }
static uint32_t inside(uint32_t w, uint32_t h, uint32_t tw, uint32_t th, uint32_t i) { uint32_t s = (tw < th ? tw : th) / 2, q = i / (s * s) * s, x = 0, y = 0; i %= s * s; for(int b = 0; b < 10; b++) { y |= (i >> 2 * b & 1) << b; x |= (i >> (2 * b + 1) & 1) << b; } if(tw > th) x += q; else y += q; return x < w / 2 && y < h / 2; }
static uint32_t texcrc(const movie_t *m) { movie_tex t; if(movie_texture(m, &t)) return 0; uint32_t c = crc(~0u, t.ptr, 2048); static uint8_t *map; static int kw, kh; uint32_t n = t.tw * t.th / 4; if(kw != t.w || kh != t.h) { map = realloc(map, n); for(uint32_t i = 0; i < n; i++) map[i] = inside(t.w, t.h, t.tw, t.th, i); kw = t.w; kh = t.h; } const uint8_t *p = (uint8_t *)t.ptr + 2048; for(uint32_t i = 0; i < n; i += 32) if(map[i]) c = crc(c, p + i, 32); return ~c; }
typedef struct { int res, shown, first, last, mono; double start, worst; movie_stat st; } R;
/* the game loop: 60 frames per second; the disc works alongside. speed in bytes per us; stall: one break of `stall` us at second `at`; cost = CPU time per frame */
static R run(movie_t *m, double speed, double seek, double at, double stall, double cost, FILE *out, double limit) {
    R r = { 0, 0, -1, -1, 1, 0, 0, { 0 } }; double t0 = now_us, disc = now_us + seek, frame = now_us; int stalled = 0;
    while(!r.res) {
        frame += 16683; double t = frame - 16683 + cost; if(t < now_us) t = now_us;
        while(disc <= t && movie_room(m)) { size_t b = file.at; if(movie_fill(m) < 0) break; disc += (file.at - b) / speed; if(!stalled && stall > 0 && r.start && disc > r.start + at * 1e6) { stalled = 1; disc += stall; } }
        if(!movie_room(m) && disc < t) disc = t;
        now_us = t; aud_update(); r.res = movie_frame(m); int s = movie_shown(m);
        if(s >= 0 && !r.start) r.start = now_us;
        if(s != r.last && s >= 0) { if(s < r.last) r.mono = 0; r.shown++; if(r.first < 0) r.first = s; r.last = s; if(out) fprintf(out, "%d %08x\n", s, texcrc(m)); }
        if(r.start && s0) { double want = (now_us - s0) * 30000 / 1001 / 1e6 - s; if(!r.res && want > r.worst) r.worst = want; }
        if(now_us < frame) now_us = frame;
        if(now_us - t0 > limit) break; }
    movie_stats(m, &r.st); r.start -= t0; return r; }
static void slurp(const char *fn) { FILE *f = fopen(fn, "rb"); if(!f) { printf("cannot open %s\n", fn); exit(1); } free(file.d); fseek(f, 0, 2); file.n = ftell(f); fseek(f, 0, 0); file.d = memalign(32, file.n + 32); if(fread(file.d, 1, file.n, f) != file.n) exit(1); fclose(f); }
static int over_n, over_at, over_bad; static void over(int step) { over_n++; over_bad |= step < over_at; over_at = step; }     /* movie_opts.over: once per frame, never backwards */
int main(int c, char **v) {
    (void)c; for(uint32_t i = 0; i < 256; i++) { uint32_t k = i; for(int j = 0; j < 8; j++) k = k & 1 ? k >> 1 ^ 0xEDB88320 : k >> 1; ctab[i] = k; }
    struct dirent *e; DIR *d = opendir(v[1]); char b[700], small[700] = ""; size_t sn = 1 << 30; if(!d) return 1;
    puts("file        start s  shown drop late  lowest KB | 1.0 MB/s + a 0.5 s stop: drop late behind | 0.55 MB/s: drop late behind (pictures)");
    while((e = readdir(d))) { size_t l = strlen(e->d_name); if(l < 5 || strcmp(e->d_name + l - 4, ".ctm")) continue; snprintf(b, 700, "%s/%s", v[1], e->d_name); slurp(b); if(file.n < sn && strncmp(e->d_name, "scr", 3) && strncmp(e->d_name, "load", 4)) { sn = file.n; strcpy(small, b); }
        uint32_t n; memcpy(&n, file.d + 16, 4); snprintf(b, 700, "%s/%s.crc", v[2], e->d_name); FILE *o = fopen(b, "w");
        if(!strncmp(e->d_name, "scr", 3)) { movie_t *m = movie_open_mem(file.d, file.n); CK(m); R r = run(m, 1, 0, 0, 0, 3000, NULL, 25e6); CK(r.res == 0 && r.st.dropped == 0 && r.st.late == 0 && r.shown > (int)n * 2 && !r.mono); movie_close(m); m = movie_open_mem(file.d, file.n); r = run(m, 1, 0, 0, 0, 3000, o, 10e6); CK(r.shown == (int)n); printf("%-11s from RAM, repeats: %d of %u pictures\n", e->d_name, r.shown, n); movie_close(m); fclose(o); continue; }
        movie_t *m = movie_open("x", 200); CK(m); R r = run(m, 1.0, 150000, 0, 0, 3000, o, 60e6); fclose(o); movie_close(m);
        CK(r.res == 1 && r.shown == (int)n && r.first == 0 && r.last == (int)n - 1 && r.st.dropped == 0 && r.st.late == 0); printf("%-11s %5.2f  %5d %4u %4u  %6u    |", e->d_name, r.start / 1e6, r.shown, r.st.dropped, r.st.late, r.st.lowest == ~0u ? 0 : r.st.lowest / 1000);
        m = movie_open("x", 200); r = run(m, 1.0, 150000, 1, 500000, 3000, NULL, 60e6); movie_close(m); CK(r.res == 1 && r.last == (int)n - 1 && r.mono); printf(" %4u %4u %4.1f |", r.st.dropped, r.st.late, r.worst);
        m = movie_open("x", 200); r = run(m, .55, 150000, 0, 0, 3000, NULL, 60e6); movie_close(m); CK(r.res == 1 && r.last == (int)n - 1 && r.mono); printf(" %4u %4u %4.1f   RAM %u KB, VRAM %u KB\n", r.st.dropped, r.st.late, r.worst, r.st.ram / 1024, r.st.vram / 1024);
        /* slow drawing: 20 frames per second must still end in time */
        m = movie_open("x", 200); double t = now_us; r = run(m, 1.0, 150000, 0, 0, 50000, NULL, 60e6); CK(r.res == 1 && r.last == (int)n - 1); CK(now_us - t < n * 33367. + 1.5e6); movie_close(m); }
    closedir(d); CK(!opens && !vram);
    { slurp(small); uint32_t n; memcpy(&n, file.d + 16, 4); movie_opts o = { 8, 255, 0, 0, 0, 0, tick, 0 }; /* held at the start, then pressed at frame 60 */
      tick_n = 0; press = 60; pad.buttons = 8; CK(movie_play("x", &o) == MOVIE_SKIPPED && tick_n == 60);
      tick_n = 0; press = 0; o.over = over; CK(movie_play("x", &o) == MOVIE_END && movie_last.shown + movie_last.dropped == n); o.over = NULL; CK(!over_bad && over_n > (int)n && over_at == (int)(n - 1) * 2); printf("movie_play: %u shown, %u dropped, %d screen frames\n", movie_last.shown, movie_last.dropped, tick_n);
      tick_n = 0; o.skip = 0; o.frames = 40; press = 30; CK(movie_play("x", &o) == MOVIE_END && movie_last.shown + movie_last.dropped <= 42);
      for(int k = 0; k < 3; k++) { o.frames = 0; o.tick = lid; tick_n = 0; open_s = (double[]){ 0, 5, 300 }[k]; double a = now_us; CK(movie_play("x", &o) == MOVIE_END && movie_last.shown + movie_last.dropped == n && movie_last.dropped < 6 && !froze); printf("lid open %.0f s: %u shown, %u dropped, %.1f s in all\n", open_s, movie_last.shown, movie_last.dropped, (now_us - a) / 1e6); }
      for(int k = 1; k < 8; k++) { refuse = 0; o.tick = NULL; fail_at = k; int r = movie_play("x", NULL); CK(r == (k <= 4 ? MOVIE_END : MOVIE_FAILED)); fail_at = 0; refuse = 0; }     /* a piece that is read at the 5th try, and one that never is */
      o.frames = 0; o.take = take; o.give = give; press = 0;
      static const uint32_t ring[4][2] = { { 2048, 1024 }, { 900, 768 }, { 330, 256 }, { 0, 256 } };      /* KB: largest piece, ring that is made then; the last one with memalign */
      for(int i = 0; i < 4; i++) { most = ring[i][0] * 1024; took = gave = 0; tick_n = 0; CK(movie_play("x", &o) == MOVIE_END && movie_last.shown + movie_last.dropped == n && took == (i < 3) && gave == took && movie_last.ram >= ring[i][1] * 1024 && movie_last.ram < ring[i][1] * 1024 + 262144); printf("ring %u KB: %u shown, %u late\n", ring[i][1], movie_last.shown, movie_last.late); }
      budget = file.n / 2; CK(movie_play("x", NULL) == MOVIE_FAILED); budget = ~(size_t)0; CK(!opens && !vram && !srd); CK(movie_play("x", NULL) == MOVIE_END); }
    /* damaged input: nothing may crash, hang or leak; the result is an ordinary error or a wrong picture */
    printf("damaged files, base %s\n", small); slurp(small); F good = file; int refused = 0, stopped = 0, played = 0; uint32_t vo; memcpy(&vo, good.d + 36, 4); file.d = NULL;
    for(int k = 0; k < 400; k++) { file.n = good.n; free(file.d); file.d = memalign(32, good.n + 32); memcpy(file.d, good.d, good.n);
        if(k % 4 == 0) { file.n = k % 8 ? rnd() % good.n : rnd() % 4096; }                                    /* cut short */
        else if(k % 4 == 1) for(uint32_t q = 1 + rnd() % 3; q--;) file.d[rnd() % 56] = rnd();                       /* header */
        else if(k % 4 == 2) for(uint32_t q = 1 + rnd() % 40; q--;) file.d[vo + rnd() % (good.n - vo)] = rnd();        /* pictures */
        else { uint32_t at = vo, z; for(uint32_t q = rnd() % 60; q--;) { memcpy(&z, file.d + at, 4); at += z; } file.d[at + rnd() % 16] = rnd(); }    /* packet header */
        budget = k % 7 == 6 ? rnd() % (good.n * 2) : ~(size_t)0; novram = k % 50 == 13 ? 1 + k % 3 : 0;
        movie_t *m = k % 5 == 4 ? movie_open_mem(file.d, file.n) : movie_open("x", 200); novram = 0; if(!m) { refused++; continue; }
        R r = run(m, 4, 1000, 0, 0, 3000, NULL, 30e6); if(r.res < 0) stopped++; else played++; movie_close(m); CK(!srd); }
    budget = ~(size_t)0; CK(!opens && !vram); free(file.d); file.d = NULL; CK(!movie_open("x", 0)); free(good.d);
    printf("refused %d, stopped %d, played to the end %d\nlargest read %u, VRAM at most %zu, model errors %d, failed checks %d\n", refused, stopped, played, maxread, vram_max, bad, fails); return fails || bad; }
