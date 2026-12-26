/* bigscreen.c - see bigscreen.h.  File format: docs/MOVIE.md chapter 2 */
#include <kos.h>
#include <stdlib.h>
#include <string.h>
#include "bigscreen.h"
#ifdef _arch_dreamcast
#include "pvr_internal.h"                                   /* KallistiOS' own (Makefile) */
static __attribute__((noinline)) int gpu_drawing(void) { return pvr_state.render_busy; }      /* a function of its own: tools/hw/sh4sim.c answers for it */
#else
static int gpu_drawing(void) { return 0; }                  /* PC */
#define irq_disable() 0
#define irq_restore(i) ((void)(i))
#endif

#define SIZE   128
#define CELLS  (SIZE / 2 * SIZE / 2)                        /* one byte per 2x2 texels */
#define GROUPS (CELLS / 16)
#define TABLE  2048
#define NEAR_BY 1500.0f                                     /* a screen is about 19 lines high there */
#define TCW_FILM 0x58000000u                                /* VQ, YUV422, twiddled, no mipmaps */

typedef struct { char magic[4]; uint16_t ver, ndict, w, h, tw, th; uint32_t frames, fn, fd, ao, al, vo, vl, maxp, pre; } hdr;
typedef struct { uint32_t size, flags, nraw, ndict; } pkt;

bigscreen_stat bigscreen_st;
static uint8_t *film;                                       /* pictures only, checked when they are complete */
static volatile uint32_t have; static uint32_t whole, film_at;      /* bytes in RAM, of so many; where they begin in the file */
static char film_fn[24]; static file_t film_fd = FILEHND_INVALID;
static uint32_t frames, next, at;                           /* next: picture to be decoded, at: where it is */
static uint32_t img[(TABLE + CELLS) / 4] __attribute__((aligned(32)));
static uint32_t dict[512];
static uint8_t *tex;
static int where, dirty;                                    /* dirty: 1 indices, 2 table too */
static float due, rate;                                     /* pictures owed, pictures per 1/60 s */
static int bad;                                             /* reads that failed one after the other, of this film */

/* centre, radius, direction it faces: the meshes of v2/lv.pak and v2/sa.pak that use the texture */
static const struct { float p[3], r, nx, nz; } LV[] = {
    { { -490, 103, -13374 }, 60, .8f, -.6f }, { { -486, 103, -13292 }, 60, .9f, .4f }, { { -554, 103, -13247 }, 60, .1f, 1 },
    { { 930, 130, -9213 }, 75, 1, .1f }, { { 874, 130, -9102 }, 75, .6f, .8f }, { { -707, 89, -708 }, 54, .8f, .6f }, { { 648, 111, -659 }, 62, -.7f, .7f },
    { { 469, 118, -1099 }, 62, 0, -1 }, { { 469, 118, -1083 }, 62, 0, 1 }, { { 2674, 118, -370 }, 62, -1, 0 }, { { 2690, 118, -370 }, 62, 1, 0 },
    { { 574, 126, 470 }, 49, -.6f, -.8f }, { { 1209, 166, -4028 }, 69, -.7f, -.7f } },
  SA[] = {
    { { -3584, 158, -3756 }, 55, .1f, -1 }, { { -3244, 170, -4154 }, 186, -1, 0 }, { { -3817, 98, -4020 }, 58, .8f, -.6f }, { { -3800, 98, -3961 }, 58, 1, .1f },
    { { -3669, 101, -5026 }, 59, -1, .3f }, { { -2795, 185, -5213 }, 81, .1f, -1 } };

int bigscreen_source(int city) { return city == 1 ? 114 : city == 2 ? 626 : -1; }

static int seen(const float *e, const float *f) {
    const int n = where == 1 ? (int)(sizeof(LV) / sizeof(LV[0])) : (int)(sizeof(SA) / sizeof(SA[0]));
    for(int i = 0; i < n; i++) {
        const __typeof__(LV[0]) *s = where == 1 ? &LV[i] : &SA[i];
        float x = s->p[0] - e[0], y = s->p[1] - e[1], z = s->p[2] - e[2], q = x * x + y * y + z * z, a;
        if(q > (NEAR_BY + s->r) * (NEAR_BY + s->r) || x * s->nx + z * s->nz > s->r) continue;
        a = x * f[0] + y * f[1] + z * f[2] + 1.5f * s->r;  /* inside a cone of 45 degrees, the corner of the picture */
        if(a > 0 && a * a * 2.0f > q) return 1;
    }
    return 0;
}

/* every packet once, so that decode() needs no tests */
static int check(const uint8_t *p, uint32_t len, uint32_t n) {
    static uint8_t cnt[256];
    for(int i = 0; i < 256; i++) { cnt[i] = 0; for(int k = 0; k < 4; k++) { int c = i >> (2 * k) & 3; cnt[i] += c == 3 ? 1 : c ? 16 : 0; } }
    for(uint32_t i = 0; i < n; i++) {
        pkt k;
        uint32_t a = 0, b = 0, t;
        if(len < sizeof(k)) return 0;
        memcpy(&k, p, sizeof(k)); t = sizeof(k) + (k.flags & 1 ? TABLE + 2048 : 0);
        if(k.size > len || k.size & 3 || k.nraw > CELLS / 4 || k.ndict > CELLS / 4 || k.size != ((t + k.nraw * 4 + GROUPS + k.ndict + 3) & ~3u) || (!i && !(k.flags & 1))) return 0;
        const uint8_t *c = p + t + k.nraw * 4;
        for(int g = 0; g < GROUPS; g++) { a += cnt[c[g]] & 15; b += cnt[c[g]] >> 4; }
        if(a != k.nraw || b != k.ndict) return 0;
        p += k.size; len -= k.size;
    }
    return 1;
}

static void decode(void) {
    const pkt *p = (const pkt *)(film + at);
    const uint8_t *q = (const uint8_t *)(p + 1), *c, *e;
    const uint32_t *raw;
    uint32_t *o = img + TABLE / 4;
    if(p->flags & 1) { memcpy(img, q, TABLE); memcpy(dict, q + TABLE, sizeof(dict)); q += TABLE + sizeof(dict); dirty = 2; }
    else if(!dirty) dirty = 1;
    raw = (const uint32_t *)q; c = q + p->nraw * 4; e = c + GROUPS;
    for(int i = 0; i < GROUPS; i++, o += 4) {
        uint32_t k = *c++;
        if(!k) continue;
        for(int j = 0; j < 4; j++, k >>= 2) switch(k & 3) { case 1: o[j] = dict[*e++]; break; case 2: o[j] = dict[256 + *e++]; break; case 3: o[j] = *raw++; break; }
    }
    at += p->size;
    if(++next >= frames) next = at = 0;
}

static void load(void) {
    if(dirty == 2) pvr_txr_load(img, tex, TABLE);
    pvr_txr_load(img + TABLE / 4, tex + TABLE, CELLS);
    dirty = 0;
}

void *(*bigscreen_room)(size_t n); void (*bigscreen_free)(void *p);
static void drop(void) { if(film && bigscreen_free) bigscreen_free(film); else free(film); film = NULL; }
int bigscreen_open(const char *path, int city, uint32_t *tcw, void *vram, uint32_t bytes) {
    hdr h;
    uint32_t n = 0;
    uint8_t *sec;
    file_t f;
    int ok = 0;
    bigscreen_close();
    if(bigscreen_source(city) < 0 || !vram || bytes < BIGSCREEN_BYTES) return 0;
    if((f = fs_open(path, O_RDONLY)) == FILEHND_INVALID) { printf("CT3DC: no %s\n", path); return 0; }
    if((sec = memalign(32, 2048)) && fs_read(f, sec, 2048) == 2048) {
        memcpy(&h, sec, sizeof(h)); n = h.vl;
        ok = !memcmp(h.magic, "CTMV", 4) && h.ver == 1 && h.ndict == 512 && h.w == SIZE && h.h == SIZE && h.tw == SIZE && h.th == SIZE && h.frames && h.fd && h.fn <= h.fd * 60 &&
             h.vo >= 2048 && n >= sizeof(pkt) && n <= 1024 * 1024 && fs_total(f) >= (size_t)h.vo + n;
    }
    free(sec);
    uint32_t some = (h.vo + n < BIGSCREEN_FIRST ? h.vo + n : BIGSCREEN_FIRST) - h.vo;
    if(ok && (ok = h.vo < BIGSCREEN_FIRST && (film = bigscreen_room ? bigscreen_room((n + 31) & ~31u) : memalign(32, (n + 31) & ~31u)) != NULL)) ok = fs_seek(f, h.vo, SEEK_SET) == (off_t)h.vo && fs_read(f, film, some) == (ssize_t)some && check(film, some, 1);
    fs_close(f);
    if(!ok) { printf("CT3DC: cannot use %s\n", path); drop(); return 0; }
    memset(&bigscreen_st, 0, sizeof(bigscreen_st)); bigscreen_st.ram = n;
    frames = h.frames; next = at = 0; where = city; tex = vram; due = 0; rate = (float)h.fn / ((float)h.fd * 60.0f);
    decode(); load();
    *tcw = TCW_FILM;
    have = some; whole = n; film_at = h.vo; snprintf(film_fn, sizeof(film_fn), "%s", path);
#ifndef _arch_dreamcast
    while(bigscreen_more(1)) ;                              /* PC: at once, every run the same */
#endif
    return 1;
}

int bigscreen_more(int go) {
    if(!film || have >= whole || bad > 3) return 0;
    if(!go) return 1;
    uint32_t n = whole - have;
    if(n > 65536) n = 65536;
    if(film_fd == FILEHND_INVALID) film_fd = fs_open(film_fn, O_RDONLY);
    if(film_fd == FILEHND_INVALID || fs_seek(film_fd, film_at + have, SEEK_SET) != (off_t)(film_at + have) || fs_read(film_fd, film + have, n) != (ssize_t)n) { bad++; return 1; }
    bad = 0;
    if(have + n == whole && !check(film, whole, frames)) { printf("CT3DC: cannot use %s\n", film_fn); bad = 9; return 1; }     /* it stands still */
    have += n;
    if(have >= whole) { fs_close(film_fd); film_fd = FILEHND_INVALID; }
    return 1;
}
void bigscreen_close(void) { if(film_fd != FILEHND_INVALID) { fs_close(film_fd); film_fd = FILEHND_INVALID; } drop(); have = whole = 0; dirty = bad = 0; }

void bigscreen_frame(const float eye[3], const float fwd[3], int steps) {
    uint64_t t;
    uint32_t d;
    if(!film || have < whole || steps <= 0 || !seen(eye, fwd)) return;      /* the film stands still while nobody looks */
    due += rate * (float)steps;
    if(due < 1.0f) return;
    due -= 1.0f;
    if(due > 1.0f) due = 1.0f;                              /* below 15 frames/s the film slows down */
    t = timer_us_gettime64();
    decode();
    d = (uint32_t)(timer_us_gettime64() - t); bigscreen_st.dec_us += d; bigscreen_st.pictures++;
    if(d > bigscreen_st.dec_max) bigscreen_st.dec_max = d;
}

int bigscreen_late(void) { return film && dirty == 2; }
void bigscreen_upload(void) {
    uint64_t t;
    uint32_t d;
    if(!film || !dirty) return;
    t = timer_us_gettime64();
    /* the last frame may still be rendering from this texture.  New indices with the old table: at worst part of the screen is one picture ahead.
       A new table (every 10 pictures or so) would show wrong colours: it stays here until nothing is being drawn, wait_pvr() asks again.  Never pvr_wait_render_done(): the end of a
       picture wakes nobody, the game went on with the next tick of the clock, up to 10 ms later (SMALL APPLE 2 of the 14th set: 3.25 ms too long).  The drawing begins in an interrupt */
    if(dirty == 2) {
        int busy, irq = irq_disable();
        if(!(busy = gpu_drawing())) load();
        irq_restore(irq);
        if(busy) { bigscreen_st.waits++; return; }
    }
    else load();
    bigscreen_st.loads++;
    d = (uint32_t)(timer_us_gettime64() - t); bigscreen_st.load_us += d;
    if(d > bigscreen_st.load_max) bigscreen_st.load_max = d;
}
