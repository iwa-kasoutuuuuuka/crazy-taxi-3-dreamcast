/* diag.c - see diag.h and docs/DIAG.md */
#include <kos.h>
#include "pvr_internal.h"                           /* KallistiOS' own, for __wrap_pvr_sync_reg_buffer() */
#include <assert.h>
#include <errno.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <dc/cdrom.h>
#include <dc/flashrom.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/maple/purupuru.h>
#include <dc/vblank.h>
#include <dc/vmufs.h>
#include <kos/dbgio.h>
#include "crash.h"
#include "diag.h"
#include "pads.h"
#include "qr.h"
#include "ja.h"
#include "measure_data.h"

#define WHITE  0xffff
#define YELLOW 0xffe0
#define GREY   0xad55
#define RED    0xfb2c
#define COLS   48                                       /* letters in a line of a page */
#define ROWS   18
static const char build[] = __DATE__ " " __TIME__;
static const char *const place_name[DIAG_PLACES] = { "AC", "LV", "SA", "1-F" };
static diag_calls_t cb;
static uint64_t now_us(void) { return timer_us_gettime64(); }

/* ---------------------------------------------------------------- log: the last lines in RAM; the serial port gets them without anybody waiting for it */
#define LINES  40
#define LINE   96
#define SERIAL 8192
static char line_text[LINES][LINE];
static uint16_t line_sec[LINES];
static unsigned nlines;                                 /* written so far */
static char part[LINE];
static int npart;
static uint8_t serial[SERIAL];
static volatile unsigned ser_in, ser_out;
static int quiet;
static int direct;                                      /* crashed: no interrupts any more */

static void keep_line(void) {
    part[npart] = 0; npart = 0;
    while(part[0] == ' ' && part[1] == ' ') memmove(part, part + 1, strlen(part));
    if(!part[0] || !strncmp(part, "STEP ", 5) || !strncmp(part, "CRASH: ", 7) || !strncmp(part, "QR: ", 4) || !strncmp(part, "MEAS ", 5) || (!strncmp(part, "CT3DC: ", 7) && strstr(part, "fps cpu"))) return;     /* these are on their own pages */
    memcpy(line_text[nlines % LINES], part, LINE);
    line_sec[nlines++ % LINES] = (uint16_t)(now_us() / 1000000);
}
static void drain(void) {                               /* as much as fits into the 16 bytes of the transmitter */
    volatile uint8_t *data = (volatile uint8_t *)0xffe8000c;
    volatile uint16_t *status = (volatile uint16_t *)0xffe80010, *count = (volatile uint16_t *)0xffe8001c;
    while(ser_out != ser_in && (*count >> 8 & 31) < 16) { *data = serial[ser_out++ % SERIAL]; *status &= 0xff9f; }
}
static void ser_put(uint8_t c) {
    if(quiet && !direct) return;
    for(int i = 0; ser_in - ser_out >= SERIAL && i < 100000; i++) drain();      /* full: wait as KallistiOS does, nothing gets lost */
    if(ser_in - ser_out >= SERIAL) ser_out++;
    serial[ser_in++ % SERIAL] = c;
}
static int log_write(const uint8_t *s, int n, int xlat) {
    int old = irq_disable();
    for(int i = 0; i < n; i++) {
        if(s[i] == '\n' && xlat) ser_put('\r');
        ser_put(s[i]);
        if(s[i] == '\n') keep_line(); else if(s[i] >= 32 && s[i] < 127 && npart < LINE - 1) part[npart++] = s[i];
    }
    drain();
    for(int i = 0; direct && ser_out != ser_in && i < 10000000; i++) drain();
    irq_restore(old);
    return n;
}
static int log_char(int c) { uint8_t b = c; return log_write(&b, 1, 0); }
void diag_quiet(void) { quiet = 1; }
static int yes(void) { return 1; }
static int zero(void) { return 0; }
static int zero1(int m) { (void)m; return 0; }
static int none(void) { errno = EAGAIN; return -1; }
static int none2(uint8_t *d, int n) { (void)d; (void)n; errno = EAGAIN; return -1; }
static dbgio_handler_t log_dev = { "diag", yes, zero, zero, zero1, none, log_char, zero, log_write, none2 };

/* ---------------------------------------------------------------- before main(): one colour for the whole screen per step (table in docs/DIAG.md) */
static void screen_color(uint32_t a, uint32_t b, uint32_t c) {              /* three words again and again, straight into the picture on show */
    volatile uint32_t *p = (volatile uint32_t *)(0xa5000000u + (PVR_GET(PVR_FB_ADDR) & 0x7ffffc));
    static const int words[4] = { 320 * 480, 320 * 480, 480 * 480, 640 * 480 };                 /* 16, 16, 24, 32 bits */
    int n = words[PVR_GET(PVR_FB_CFG_1) >> 2 & 3];
    for(int i = 0; i < n; i += 3) { p[i] = a; p[i + 1] = b; p[i + 2] = c; }
#ifdef DIAG_HOLD                                        /* test: long enough for a picture */
    for(volatile int i = 0; i < DIAG_HOLD; i++) ;
#endif
}
static void early(void) {                               /* before the variables are cleared: only registers and initialised data */
    dbgio_handlers[2] = &log_dev;                       /* instead of "scif" */
    switch(PVR_GET(PVR_FB_CFG_1) >> 2 & 3) {            /* blue; the start program left its own kind of picture */
        case 3: screen_color(0xff, 0xff, 0xff); break;
        case 2: screen_color(0xff0000ff, 0x00ff0000, 0x0000ff00); break;
        default: screen_color(0x001f001f, 0x001f001f, 0x001f001f);
    }
}
KOS_INIT_EARLY(early);

void __real_fs_iso9660_init(void); void __wrap_fs_iso9660_init(void);
void __real_vmu_fs_init(void);     void __wrap_vmu_fs_init(void);
void __real_maple_wait_scan(void); void __wrap_maple_wait_scan(void);
void __wrap_fs_iso9660_init(void) { screen_color(0xf81ff81f, 0xf81ff81f, 0xf81ff81f); __real_fs_iso9660_init(); }
void __wrap_vmu_fs_init(void)     { screen_color(0xffe0ffe0, 0xffe0ffe0, 0xffe0ffe0); __real_vmu_fs_init(); }
void __wrap_maple_wait_scan(void) { screen_color(0x07e007e0, 0x07e007e0, 0x07e007e0); __real_maple_wait_scan(); }

/* ---------------------------------------------------------------- things that go wrong without a crash */
static int bad_files, no_mem, disc_errors;
static char last_file[40], bad_file[40];
static uint32_t mem_size, mem_from;
static int hide_city;                                   /* test: the city file is "missing" */

file_t diag_opened(const char *fn, file_t f) {
    if(hide_city && strstr(fn, "/ac.pak") && f != FILEHND_INVALID) { fs_close(f); f = FILEHND_INVALID; }
    if(!strncmp(fn, "/cd/", 4)) {
        snprintf(last_file, sizeof(last_file), "%s", fn);
        /* the Crazy X stages have no .cam; a missing .pak stops the game anyway */
        if(f == FILEHND_INVALID && strcmp(fn, "/cd/start.txt") && strcmp(fn, "/cd/pad.bin") && strncmp(fn, "/cd/x", 5)) { bad_files++; memcpy(bad_file, last_file, sizeof(bad_file)); printf("NOT ON DISC: %s\n", fn); }
    }
    return f;
}
/* the last requests that failed. The streamer of the city tries again and again with parts of different size: at most 3 places for one address */
static struct { uint32_t size, from; int n, last, sec; } mem_lost[8];
static void mem_keep(uint32_t size, uint32_t from) {
    int k = -1, own = -1, same = 0, old = 0, irq = irq_disable();
    for(int i = 0; i < 8 && k < 0; i++) {
        if(mem_lost[i].last < mem_lost[old].last) old = i;      /* an empty one has 0 */
        if(!mem_lost[i].n || mem_lost[i].from != from) continue;
        if(mem_lost[i].size == size) k = i;
        if(!same++ || mem_lost[i].last < mem_lost[own].last) own = i;
    }
    if(k < 0) { k = same < 3 ? old : own; mem_lost[k].size = size; mem_lost[k].from = from; mem_lost[k].n = 0; }
    mem_lost[k].n++; mem_lost[k].last = no_mem; mem_lost[k].sec = (int)(now_us() / 1000000);
    irq_restore(irq);
}
/* the k-th of them, the newest first. -1 = no more */
static int mem_nth(int k) {
    for(int i = 0; i < 8; i++) { int newer = 0; for(int j = 0; j < 8; j++) newer += mem_lost[j].last > mem_lost[i].last; if(mem_lost[i].n && newer == k) return i; }
    return -1;
}
static void out_of_memory(size_t n, uint32_t from) {
    static uint64_t said;
    char s[64];
    no_mem++; mem_size = n; mem_from = from; mem_keep(n, from);
    if(said && now_us() - said < 1000000) return;       /* the city streamer may try again every frame */
    said = now_us();
    int k = snprintf(s, sizeof(s), "OUT OF MEMORY: %lu bytes for %08lx\n", (unsigned long)n, (unsigned long)from);
    log_write((const uint8_t *)s, k, 1);
}
extern int ra_give(size_t need) __attribute__((weak));       /* viewer/readahead.c: what was read ahead makes room for what is needed now */
extern int city_give(void) __attribute__((weak));     /* viewer.c: only while a round is loaded, a part of the city that is already there */
/* what the city gives, the reading ahead may take at once: it gives it back again */
#define AGAIN(p, n, call) do { while(!p && ra_give && ra_give(n)) p = call; while(!p && city_give && city_give()) { p = call; while(!p && ra_give && ra_give(n)) p = call; } } while(0)
#define FROM ((uint32_t)__builtin_return_address(0))
void *__real_malloc(size_t n);             void *__wrap_malloc(size_t n);
void *__real_calloc(size_t n, size_t m);   void *__wrap_calloc(size_t n, size_t m);
void *__real_memalign(size_t a, size_t n); void *__wrap_memalign(size_t a, size_t n);
void *__wrap_malloc(size_t n)             { void *p = __real_malloc(n);      if(n) AGAIN(p, n, __real_malloc(n)); if(!p && n) out_of_memory(n, FROM); return p; }
void *__wrap_calloc(size_t n, size_t m)   { void *p = __real_calloc(n, m);   if(n && m) AGAIN(p, n * m, __real_calloc(n, m)); if(!p && n && m) out_of_memory(n * m, FROM); return p; }
void *__wrap_memalign(size_t a, size_t n) { void *p = __real_memalign(a, n); if(n) AGAIN(p, n, __real_memalign(a, n)); if(!p && n) out_of_memory(n, FROM); return p; }

/* disc: every command of the file system comes through here */
typedef struct { uint32_t bytes, busy, max, reads; } disc_t;
static disc_t disc_sec, disc_run;                       /* this second; since driving began */
static void disc_add(disc_t *d, uint32_t n, uint32_t us) { d->bytes += n; d->busy += us; d->reads++; if(us > d->max) d->max = us; }
static int disc_speed(const disc_t *d) { return d->busy ? (int)(d->bytes * (1000000.0f / 1024.0f) / d->busy) : 0; }    /* KB/s while reading */
/* what the drive needs for a command = a + sectors * b; a for a command that goes on where the one before ended, and for one somewhere else. Least squares over all since power on */
static struct { int n; int64_t x, y, xx, xy; } fit[2];
static int disc_next = -1;
static disc_t disc_load; static int loading;            /* only the commands of the loading */
static void disc_fit(int *kbs, int *next, int *jump) {  /* KB/s, 1/10 ms */
    float xx = 0, xy = 0;
    for(int i = 0; i < 2; i++) if(fit[i].n) { xx += (float)fit[i].xx - (float)fit[i].x * fit[i].x / fit[i].n; xy += (float)fit[i].xy - (float)fit[i].x * fit[i].y / fit[i].n; }
    float b = xx > 0 ? xy / xx : 0;                     /* us for a sector */
    *kbs = b > 1 ? (int)(2e6f / b) : 0;
    int *o[2] = { jump, next };
    for(int i = 0; i < 2; i++) *o[i] = fit[i].n ? (int)(((float)fit[i].y - b * (float)fit[i].x) / fit[i].n / 100.0f) : 0;
}
/* the failed commands: one line for all that come one after the other for the same place. In the code of the measuring run: the first one and the longest row of the others */
#define DISC_ROWS 2
static struct { int sector, cnt, err, n; uint32_t us; } disc_row[DISC_ROWS + 1];     /* the last: the one that goes on now */
static void disc_failed(int sector, int cnt, uint32_t us, int err) {
    typeof(disc_row[0]) *a = disc_row, *b = &disc_row[DISC_ROWS];
    if(b->sector != sector || b->cnt != cnt) { b->sector = sector; b->cnt = cnt; b->err = err; b->n = 0; b->us = 0; }
    b->n++; if(us > b->us) b->us = us;
    if(!a[0].n || (a[0].sector == sector && a[0].cnt == cnt)) a[0] = *b;
    else if(b->n >= a[1].n || (a[1].sector == sector && a[1].cnt == cnt)) a[1] = *b;
}
void diag_disc(int sector, int cnt, uint32_t us, int err) {
    if(err) { disc_errors++; printf("DISC ERROR %d at sector %d, %d sectors, %lu ms\n", err, sector, cnt, (unsigned long)us / 1000); }
    int old = irq_disable();
    disc_add(&disc_sec, err ? 0 : cnt * 2048, us); disc_add(&disc_run, err ? 0 : cnt * 2048, us);
    if(loading) disc_add(&disc_load, err ? 0 : cnt * 2048, us);
    if(!err && us < 1000000) { int k = sector == disc_next; fit[k].n++; fit[k].x += cnt; fit[k].y += us; fit[k].xx += cnt * cnt; fit[k].xy += (int64_t)cnt * us; }      /* longer ones are accidents: they are in MAX */
    if(err) disc_failed(sector, cnt, us, err); else disc_row[DISC_ROWS].cnt = 0;       /* a good one ends the row */
    disc_next = err ? -1 : sector + cnt;
    irq_restore(old);
}

static int free_ram(void) {
    struct mallinfo m = mallinfo();
    return (int)(_arch_mem_top - THD_KERNEL_STACK_SIZE - (uint32_t)mm_sbrk(0)) + m.fordblks;
}

/* ---------------------------------------------------------------- numbers */
typedef struct { int secs, frames, slow, lowfps, maxframe, gpumax, verts, vbuf, load_ms, ram, vram; float us, wait, gpu; disc_t disc, load; } stat_t;       /* lowfps in 1/10 */
typedef struct { diag_sec_t s; float fps, cpu, wait, gpu, gpumax; int maxframe, disc_ms, t; } rec_t;
#define WORST 24
static stat_t sums[DIAG_PLACES];
static rec_t worst[WORST];                              /* slowest first */
static int nworst;
static diag_sec_t cur;                                  /* the last second, also for the crash screen */
static uint64_t t_frame, t_sec, t_ready, t_load;
static int skip = 1;                                    /* the time since the last second is not a drive */
static struct { int frames, slow, maxframe, vbuf; uint32_t gpu, gpumax; } f;
/* the measuring run, further down */
int diag_test, diag_var;
static int meas;                                        /* it was chosen, not the four long drives of !b */
static struct { int load, kb, longest; } m_leg[M_LEGS];
static int m_now, m_vram, m_ram;                        /* which leg */
uint32_t diag_wait_us;

static void new_second(uint64_t t) { memset(&f, 0, sizeof(f)); memset(&disc_sec, 0, sizeof(disc_sec)); diag_wait_us = 0; t_sec = t; skip = 0; }
/* A late picture: the screen turned and there was no new one, so the one before stayed. Counted from the screen's own counters. The time between two calls of the loop is no measure: the loop waits for the
 * graphics chip in its middle, so a picture that takes 1 ms longer to send than the one before comes 1 ms later through here, and is still shown in time (docs/DIAG.md). Those were most of the late ones until
 * the 14th set. After a break nothing is on its way to the screen: the first pictures only fill the queue */
typedef struct { int base, rest; } turns_t;
static turns_t turns_drive, turns_meas;
static int late_now(turns_t *w, const pvr_stats_t *p) {     /* turns without a new picture since the last call */
    int d = (int)(p->vbl_count - p->frame_count), n = d - w->base;
    if(w->rest > 0) { w->rest--; w->base = d; return 0; }
    if(n <= 0) return 0;                                /* below 0: an interrupt between the two numbers */
    w->base = d;
    return n;
}
void diag_break(void) { turns_drive.rest = 4; t_frame = 0; }
static void count_frame(uint64_t t) {
    pvr_stats_t p;
    int us = (int)(t - t_frame), ok = pvr_get_stats(&p) >= 0, late = ok ? late_now(&turns_drive, &p) : 0;
    if(t_frame) { f.frames++; if(late) f.slow++; if(us > f.maxframe) f.maxframe = us; }
    t_frame = t;
    if(!ok) return;
    uint32_t g = (uint32_t)(p.rnd_last_time / 1000);
    f.gpu += g; if(g > f.gpumax) f.gpumax = g;
    if((int)p.vtx_buffer_used > f.vbuf) f.vbuf = p.vtx_buffer_used;
}

/* a slow second; seconds next to each other count as one place */
static void remember(const rec_t *r) {
    int i = 0;
    while(i < nworst && !(worst[i].s.place == r->s.place && abs(worst[i].t - r->t) < 4)) i++;
    if(i < nworst) { if(worst[i].fps <= r->fps) return; }
    else if(nworst < WORST) i = nworst++;
    else { i = WORST - 1; if(worst[i].fps <= r->fps) return; }
    for(; i > 0 && worst[i - 1].fps > r->fps; i--) worst[i] = worst[i - 1];
    worst[i] = *r;
}

/* ---------------------------------------------------------------- numbers over the picture: one 512 x 128 texture, one rectangle, 5 lines of 42 letters */
#define OV_COLS 42
#define OV_ROWS 5
#define OV_SIZE (2048 + 256 * 64)
static int ov_on, ov_dirty;
static uint8_t *ov_buf;
static pvr_ptr_t ov_tex;
static char ov_text[OV_ROWS][OV_COLS];                  /* what the texture shows: only new letters are drawn */

static uint32_t spread(uint32_t v) { uint32_t r = 0; for(int i = 0; i < 6; i++) r |= (v >> i & 1) << (2 * i); return r; }
static void ov_line(int row, int hue, const char *fmt, ...) {
    char s[OV_COLS + 1];
    va_list a;
    va_start(a, fmt); vsnprintf(s, sizeof(s), fmt, a); va_end(a);
    int n = strlen(s);
    if(!ov_buf) return;
    for(int c = 0; c < OV_COLS; c++) {
        char ch = c < n ? s[c] : ' ';
        if(ov_text[row][c] == ch) continue;
        ov_text[row][c] = ch;
        const uint8_t *g = crash_glyph(ch);
        for(int k = 0; k < 12; k++, g += 3) {           /* two rows of 12 bits -> six blocks of 2 x 2 */
            uint32_t p = g[0] << 4 | g[1] >> 4, q = (g[1] & 15) << 8 | g[2], y = spread(row * 12 + k);
            for(int j = 0; j < 6; j++) {
                uint32_t x = c * 6 + j, b = 10 - 2 * j, u = p >> b, d = q >> b;
                ov_buf[2048 + (x >> 6 << 12 | spread(x & 63) << 1 | y)] = hue << 4 | (u >> 1 & 1) | (d >> 1 & 1) << 1 | (u & 1) << 2 | (d & 1) << 3;
            }
        }
    }
    ov_dirty = 1;
}
static void ov_switch(int on) {
    ov_on = 0;
    if(!on) { if(ov_tex) pvr_mem_free(ov_tex); free(ov_buf); ov_tex = NULL; ov_buf = NULL; return; }
    if(!ov_buf) ov_buf = memalign(32, OV_SIZE);
    if(!ov_tex) ov_tex = pvr_mem_malloc(OV_SIZE);
    if(!ov_buf || !ov_tex) { printf("DIAG no room for the overlay\n"); ov_switch(0); return; }
    memset(ov_buf, 0, OV_SIZE); memset(ov_text, 0, sizeof(ov_text));
    for(int i = 0; i < 32; i++) for(int k = 0; k < 4; k++) ((uint16_t *)ov_buf)[i * 4 + k] = i >> k & 1 ? (i & 16 ? YELLOW : WHITE) : 0;
    ov_line(0, 1, "BUILD %s", build);
    ov_on = 1;
}
static void ov_numbers(const rec_t *r) {
    const diag_sec_t *s = &r->s;
    ov_line(0, 1, "%-4s%4.1fFPS MAX%4dMS GPU%5.1f (MAX%5.1f)", r->s.place >= 0 ? place_name[r->s.place] : s->name, (double)r->fps, r->maxframe / 1000, (double)r->gpu, (double)r->gpumax);
    ov_line(1, 0, "CPU%4.1f WAIT%4.1f ST%4.1f VTX%5d VB%4dK", (double)r->cpu, (double)r->wait, s->step_us * 0.001, s->verts, f.vbuf >> 10);
    if(s->pvrerr && (r->t & 1)) ov_line(2, 1, "PVR %d %d %d %d %d %d", s->pvr[0], s->pvr[1], s->pvr[2], s->pvr[3], s->pvr[4], s->pvr[5]);     /* every other second, as there are only five lines */
    else ov_line(2, 0, "RAM%5dK VRAM%5dK SOUND%5luK DROP%d", free_ram() >> 10, (int)(pvr_mem_available() >> 10), (unsigned long)snd_mem_available() >> 10, s->dropped);
    ov_line(3, 0, "DISC%5dKB/S MAX%4dMS WANT%3d MUSIC%5d", disc_speed(&disc_sec), r->disc_ms, s->pending, s->music_ms);
    ov_line(4, 0, "POS%7d%6d%7d %3dKM BAD%d,%d,%d", s->pos[0], s->pos[1], s->pos[2], s->kmh, bad_files, no_mem, disc_errors + s->failed);
}
static void ov_upload(void) { if(ov_dirty && ov_tex) { pvr_txr_load(ov_buf, ov_tex, OV_SIZE); ov_dirty = 0; } }

void diag_draw(pvr_dr_state_t *dr) {
    if(!ov_on) return;
    pvr_poly_cxt_t c;
    pvr_poly_hdr_t h, *o = (pvr_poly_hdr_t *)pvr_dr_target(*dr);
    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_VQ_ENABLE | PVR_TXRFMT_TWIDDLED, 512, 128, ov_tex, PVR_FILTER_NONE);
    c.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&h, &c);
    memcpy(o, &h, 32);
    pvr_dr_commit(o);
    for(int i = 0; i < 4; i++) {
        pvr_vertex_t *v = pvr_dr_target(*dr);
        v->flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v->x = i & 1 ? 572 : 68; v->y = i & 2 ? 456 : 336; v->z = 2000.0f; v->u = i & 1 ? 504.0f / 512.0f : 0; v->v = i & 2 ? 120.0f / 128.0f : 0; v->argb = 0xffffffff; v->oargb = 0;
        pvr_dr_commit(v);
    }
}

void diag_second(const diag_sec_t *s) {
    uint64_t t = now_us();
    rec_t r;
    cur = *s;
    if(skip || diag_test || !f.frames || t <= t_sec) { new_second(t); return; }      /* the numbers of the measuring run are its own */
    float us = (float)(t - t_sec), n = f.frames;
    memset(&r, 0, sizeof(r));
    r.s = *s; r.fps = n * 1e6f / us; r.wait = diag_wait_us * 0.001f / n; r.cpu = us * 0.001f / n - r.wait; r.gpu = f.gpu * 0.001f / n; r.gpumax = f.gpumax * 0.001f;
    r.maxframe = f.maxframe; r.disc_ms = disc_sec.max / 1000; r.t = (int)(t / 1000000);
    if(s->place >= 0 && s->place < DIAG_PLACES) {
        stat_t *a = &sums[s->place];
        int tenth = (int)(r.fps * 10.0f);
        remember(&r);
        if(!a->secs++ || tenth < a->lowfps) a->lowfps = tenth;
        a->frames += f.frames; a->slow += f.slow; a->us += us; a->wait += diag_wait_us; a->gpu += f.gpu;
        if(f.maxframe > a->maxframe) a->maxframe = f.maxframe;
        if((int)f.gpumax > a->gpumax) a->gpumax = f.gpumax;
        if(s->verts > a->verts) a->verts = s->verts;
        if(f.vbuf > a->vbuf) a->vbuf = f.vbuf;
        a->disc = disc_run;
    }
    if(ov_on) ov_numbers(&r);                           /* walks through the heap: not when nobody looks */
    new_second(t);
}

void diag_load(int on, int place) {
    if(on) { t_load = now_us(); memset(&disc_load, 0, sizeof(disc_load)); loading = 1; return; }
    loading = 0;
    if(diag_test) {
        int fr = free_ram(), v = pvr_mem_available();
        m_leg[m_now].load = (int)((now_us() - t_load) / 1000); m_leg[m_now].kb = disc_load.bytes >> 10; m_leg[m_now].longest = disc_load.max / 1000;
        if(!m_ram || fr < m_ram) m_ram = fr;
        if(!m_vram || v < m_vram) m_vram = v;
        printf("MEAS load %d %d ms\n", m_now, m_leg[m_now].load);
    }
    else if(place >= 0 && place < DIAG_PLACES) {
        int fr = free_ram(), v = pvr_mem_available();
        stat_t *a = &sums[place];
        a->load_ms = (int)((now_us() - t_load) / 1000); a->load = disc_load;
        if(!a->ram || fr < a->ram) a->ram = fr;
        if(!a->vram || v < a->vram) a->vram = v;
        printf("DIAG %s loaded in %d ms, free RAM %d VRAM %d sound %lu\n", place_name[place], a->load_ms, fr, v, (unsigned long)snd_mem_available());
        int k, n, j; disc_fit(&k, &n, &j);
        printf("DIAG drive %d KB/s, next %d jump %d x 0.1 ms, %d commands; loading %lu KB %d KB/s max %lu ms\n", k, n, j, fit[0].n + fit[1].n, (unsigned long)disc_load.bytes >> 10, disc_speed(&disc_load), (unsigned long)disc_load.max / 1000);
    }
    memset(&disc_run, 0, sizeof(disc_run));
    skip = 1; diag_break();
}

/* ---------------------------------------------------------------- error interrupts of the PVR: which are real, and where they come
 * 0x0203 "tile lists full" came once in every two pictures on the console, with nothing drawn too (docs/CONSOLE13.md). pvr_sync_reg_buffer() of KallistiOS moves the TA to the lists of the next picture:
 * it writes the new end first and TA_INIT last. From the upper 4 MB to the lower ones the position of the TA lies behind the new end until then, though nothing overflows. The handler of KallistiOS clears
 * the bits of the error events after it has run the handlers of the list events, in the same interrupt: such a false alarm is seen a few microseconds after the change */
/* What fills that tile. viewer.c calls diag_mark() in front of every kind of thing of the translucent list: the place in the vertex buffer where it begins. Two pictures: the one that is drawn, the one that is sent */
enum { TILE_KINDS = 10, TILE_SITES = 8, TILE_SCANS = 12 };              /* measure.py has their names: MARKS */
typedef struct { uint32_t base, from[TILE_KINDS]; int x, z; } marks_t;
typedef struct { int kind, n, kind2, tris, x, z, secs; uint32_t place; } site_t;  /* the fullest kind and its triangles, the second, all, where the car was, in how many looked at seconds */
static marks_t marks[2]; static int marks_at, nsite, scans, scan_sec = -1; static site_t site[TILE_SITES];
static struct { uint32_t at; int n, low, full; } sw;    /* the last change: when, us; to the lower lists; the lists of the picture before it were really full */
static int pvr_low, pvr_false, pvr_us;                  /* changes to the lower lists, false alarms, the longest time between the two, us */
static struct { int n, low, soon, full, kb; } pvr_real; /* 0x0203 that is not explained: how often, then the first one: lower lists, soon after a change, sw.full, position from the start of the lists */
#define PVR_AT 12
typedef struct { const char *stage; uint32_t place; int kind, n, sec, last, secs, x, z, pics, pic, tile, tris, pcs; } pvr_at_t;       /* kind: 0..5; how often, first and last second since power on, in how many seconds;
    * in how many pictures, the last of them; at the first one the fullest tile of the translucent list (y * 20 + x), its triangles and pointers */
static pvr_at_t pvr_at[PVR_AT];
static int played;                                      /* diag_driving when the controller was read last */
static uint32_t opb_pos(void) { uint32_t o = PVR_GET(PVR_TA_OPB_POS); return o < PVR_GET(PVR_TA_OPB_START) ? o << 2 : o; }      /* counts words, if the names in pvr_misc.c are right */
#define OPB_NEAR 256                                    /* two of the largest blocks */
void __real_pvr_sync_reg_buffer(void); void __wrap_pvr_sync_reg_buffer(void);
void __wrap_pvr_sync_reg_buffer(void) {                 /* in an interrupt, once for every picture */
    if(pvr_state.valid) {
        const volatile pvr_ta_buffers_t *b = pvr_state.ta_buffers + pvr_state.ta_target;
        sw.low = b->opb < PVR_GET(PVR_TA_OPB_START); sw.full = opb_pos() + OPB_NEAR > PVR_GET(PVR_TA_OPB_END); sw.n++; pvr_low += sw.low;
        if((diag_var & DIAG_ORDER) && sw.low) {         /* only in the measuring run: the position goes down first, while the end is still the high one. Same registers, same order, only without the ends */
            PVR_SET(PVR_TA_OPB_START, b->opb); PVR_SET(PVR_TA_OPB_INIT, b->opb + b->opb_size); PVR_SET(PVR_TA_VERTBUF_START, b->vertex);
            PVR_SET(PVR_TA_INIT, PVR_TA_INIT_GO); (void)PVR_GET(PVR_TA_INIT);
        }
        sw.at = (uint32_t)now_us();
        for(int i = 0; i < 2; i++) if(marks[i].base == b->vertex) marks[i].base = 0;         /* a new picture goes there: menus set no marks */
    }
    __real_pvr_sync_reg_buffer();
}
/* Triangles of one word that the chip keeps: the culling of their header takes the others out before the ISP cache, also the small ones (twice the area up to FPU_CULL_VAL; docs/PVR_NOTES.md) */
static int tile_kept(const uint32_t *p, uint32_t w, float small) {
    const int size = (int)(w >> 21 & 7) + 3, sets = w >> 31 ? (int)(w >> 25 & 15) + 1 : 1; int n = 0;
    for(int s = 0; s < sets; s++, p += 3 + 3 * size) {
        const int cull = (int)(*p >> 27 & 3); const uint32_t mask = w >> 31 ? 32 : w >> 25 & 63;         /* bit 5 = the first triangle */
        if(!cull) { n += __builtin_popcount(mask); continue; }
        for(int i = 0; i < 6; i++) if(mask >> (5 - i) & 1) {
            float v[3][2];
            for(int k = 0; k < 3; k++) { union { uint32_t i; float f; } x = { p[3 + (i + k) * size] }, y = { p[4 + (i + k) * size] }; v[k][0] = x.f; v[k][1] = y.f; }
            float d = (v[1][0] - v[0][0]) * (v[2][1] - v[0][1]) - (v[1][1] - v[0][1]) * (v[2][0] - v[0][0]); if(i & 1) d = -d;
            n += cull == 1 ? d > small || d < -small : cull == 2 ? d > small : d < -small;
        }
    }
    return n;
}
/* The translucent list of the picture that is being drawn, read where the TA left it: one word for every piece of a strip and tile. 1xx = other than a strip, 111 = link to the next block or the end.
 * par: where the triangles are, NULL = count the culled ones too. Only tiles that could be the fullest are looked at closely. About 1 ms, 3 at most, and only when something new went wrong: for the 12 lines of pvr_at[] */
static __attribute__((noinline)) void tile_scan(const uint32_t *vr, const uint32_t *par, float small, uint32_t at, uint32_t step, int tiles, pvr_at_t *a) {
    int left = 4000, close = 400;                       /* words: ends in any case. Without words for a close look the count is one with the culled ones */
    for(int t = 0; t < tiles; t++) {
        int n = 0, m = 0;
        for(int pass = 0; pass < 2; pass++) {
            const uint32_t *q = vr + ((at + step * (uint32_t)t) >> 2); int all = n;
            if(pass) { if(!par || n <= a->tris || m > close) break; close -= m; n = 0; }
            while(pass || left-- > 0) {
                const uint32_t w = *q++;
                if(w >> 29 == 7) { if(w >> 28 & 1) break; q = vr + ((w & 0xfffffc) >> 2); continue; }
                if(!pass) { m++; n += w >> 31 ? (int)(w >> 25 & 15) + 1 : __builtin_popcount(w >> 25 & 63); }
                else { n += tile_kept(par + (w & 0x1fffff), w, small); if(--all < 0) break; }
            }
        }
        if(n > a->tris) { a->tris = n; a->pcs = m; a->tile = t; }
    }
}
/* what fills that tile: see marks[] */
void diag_mark_car(int x, int z) {                      /* a new picture: its translucent list begins */
    marks_t *m = &marks[marks_at ^= 1];
    m->base = PVR_GET(PVR_TA_VERTBUF_START); m->x = x; m->z = z; for(int i = 0; i < TILE_KINDS; i++) m->from[i] = ~0u;
}
void diag_mark(int kind) { marks_t *m = &marks[marks_at]; m->from[kind] = PVR_GET(PVR_TA_VERTBUF_POS) - (m->base & 0xf00000); }
/* the triangles of one tile that the chip keeps, by kind: the mark right before a strip is the one it belongs to */
static __attribute__((noinline)) void tile_who(const uint32_t *vr, const uint32_t *par, float small, uint32_t at, const marks_t *m, int *count) {
    const uint32_t *q = vr + (at >> 2); int left = 1200;
    while(left-- > 0) {
        const uint32_t w = *q++; int kind = 0; uint32_t best = 0;
        if(w >> 29 == 7) { if(w >> 28 & 1) break; q = vr + ((w & 0xfffffc) >> 2); continue; }
        const uint32_t o = (w & 0x1fffff) << 2;
        for(int i = 1; i < TILE_KINDS; i++) if(m->from[i] <= o && m->from[i] >= best) { best = m->from[i]; kind = i; }
        count[kind] += tile_kept(par + (w & 0x1fffff), w, small);
    }
}
static void site_add(const int *count, uint32_t place, int x, int z) {
    site_t s = { .place = place, .x = x, .z = z, .secs = 1 }; int k, b = -1;
    for(int i = 0; i < TILE_KINDS; i++) { s.tris += count[i]; if(count[i] > s.n) { s.n = count[i]; s.kind = i; } }
    for(int i = 0; i < TILE_KINDS; i++) if(i != s.kind && count[i] > (b < 0 ? 0 : count[b])) b = i;
    s.kind2 = b < 0 ? 0 : b;
    for(k = 0; k < nsite; k++) if(site[k].kind == s.kind && site[k].place == place && abs(site[k].x - x) < 1024 && abs(site[k].z - z) < 1024) break;
    if(k == TILE_SITES) return;
    if(k < nsite) { s.secs += site[k].secs; if(site[k].tris >= s.tris) { site[k].secs = s.secs; return; } } else nsite++;
    site[k] = s;
}
static int site_nth(int k) {                            /* the k-th: most seconds first. -1 = no more */
    int used = 0, best = -1;
    for(int i = 0; i <= k; i++) { best = -1; for(int j = 0; j < nsite; j++) if(!(used >> j & 1) && (best < 0 || site[j].secs > site[best].secs)) best = j; if(best < 0) break; used |= 1 << best; }
    return best;
}
static volatile int probing, probed;                    /* cache_test(): its errors are wanted, they do not count as errors of the game */
int diag_pvr_err(int kind) {                            /* in an interrupt: whole numbers, no memory, nothing printed */
    if(probing && !kind) { probed++; return 0; }
    const uint32_t t64 = (uint32_t)now_us(), us = t64 - sw.at;
    if(kind == 3) {
        const uint32_t pos = opb_pos();
        if(sw.n && sw.low && !sw.full && us < 200 && pos + OPB_NEAR <= PVR_GET(PVR_TA_OPB_END)) { pvr_false++; if((int)us > pvr_us) pvr_us = (int)us; return 0; }
        if(!pvr_real.n++) { pvr_real.low = !(PVR_GET(PVR_TA_OPB_START) & 0x400000); pvr_real.soon = us < 200; pvr_real.full = sw.full; pvr_real.kb = (int)(pos - PVR_GET(PVR_TA_OPB_START)) >> 10; }
    }
    const char *s = loading ? "load" : diag_test ? "measure" : crash_now();
    if(!strcmp(s, "stream") || !strcmp(s, "draw") || !strcmp(s, "drive")) s = played ? "drive" : "demo";       /* demo: also a replay, the end and the pause */
    uint32_t place = 0; int sec = (int)(now_us() / 1000000), k;
    const int in = s[0] == 'd' || s[0] == 'l' || (s[0] == 'm' && s[2] == 'a');      /* only then the last numbers of the game belong to it */
    for(int i = 0; in && cur.name && i < 3 && cur.name[i]; i++) place |= (uint32_t)(uint8_t)cur.name[i] << 8 * i;
    for(k = 0; k < PVR_AT && pvr_at[k].n; k++) if(pvr_at[k].kind == kind && pvr_at[k].place == place && !strcmp(pvr_at[k].stage, s)) break;
    if(k == PVR_AT) return 1;                           /* the total still counts */
    pvr_at_t *a = &pvr_at[k];
    if(a->pic != sw.n) { a->pic = sw.n; a->pics++; }
    const int again = !kind && a->n && scan_sec != sec && scans < TILE_SCANS;    /* the later ones, too, but not more than one in a second */
    if(!a->n++ || again) { const volatile pvr_ta_buffers_t *b = pvr_state.ta_buffers + (pvr_state.ta_target ^ pvr_state.vbuf_doublebuf); union { uint32_t i; float f; } small = { PVR_GET(PVR_OBJECT_CLIP) }; pvr_at_t one = { 0 }; tile_scan((const uint32_t *)PVR_RAM_BASE, (const uint32_t *)(PVR_RAM_BASE | (b->vertex & 0xf00000)), small.f, b->opb_addresses[2], (uint32_t)pvr_state.opb_size[2], pvr_state.tw * pvr_state.th, &one);
        if(!kind) { int count[TILE_KINDS] = { 0 }; const marks_t *m = &marks[marks[0].base != b->vertex]; scan_sec = sec; scans++;
            if(m->base == b->vertex && b->vertex) { tile_who((const uint32_t *)PVR_RAM_BASE, (const uint32_t *)(PVR_RAM_BASE | (b->vertex & 0xf00000)), small.f, b->opb_addresses[2] + (uint32_t)pvr_state.opb_size[2] * (uint32_t)one.tile, m, count); site_add(count, place, m->x, m->z); } }
        if(!again) { a->tile = one.tile; a->tris = one.tris; a->pcs = one.pcs;
        a->stage = s; a->place = place; a->kind = kind; a->sec = sec; a->last = -1; if(in) { a->x = cur.pos[0]; a->z = cur.pos[2]; } } }
    if(a->last != sec) { a->last = sec; a->secs++; }
    return 1;
}
static int pvr_nth(int k) {                             /* the k-th to tell of: the first one that came, then the most frequent. -1 = no more */
    int used = 0, best = pvr_at[0].n ? 0 : -1;
    for(int i = 1; i <= k && best >= 0; i++) { used |= 1 << best; best = -1; for(int j = 0; j < PVR_AT; j++) if(pvr_at[j].n && !(used >> j & 1) && (best < 0 || pvr_at[j].n > pvr_at[best].n)) best = j; }
    return best;
}

/* ---------------------------------------------------------------- pages: straight into the picture on show, only changed lines are drawn */
static char row_text[ROWS][COLS + 1];
static uint16_t row_color[ROWS];
static void page_clear(uint16_t color) { crash_clear(color); memset(row_text, 0, sizeof(row_text)); }
static void put(int row, uint16_t color, const char *fmt, ...) {
    char s[COLS + 1];
    va_list a;
    if(row >= ROWS) return;
    va_start(a, fmt); vsnprintf(s, sizeof(s), fmt, a); va_end(a);
    if(!strcmp(s, row_text[row]) && row_color[row] == color) return;
    crash_box(32, 24 + 24 * row, COLS * 12, 24, 0);
    crash_text(32, 24 + 24 * row, 1, color, s);
    strcpy(row_text[row], s); row_color[row] = color;
}

static struct { const char *name; int ms; } boot[16];
static int nboot;
static int seq_speed, seek_ms, seek_max;                /* disc test of the benchmark; times in 1/10 ms */
static int benched;

static const char *cable(void) {
    switch(vid_check_cable()) { case CT_VGA: return "VGA"; case CT_RGB: return "RGB"; case CT_COMPOSITE: return "COMPOSITE"; default: return "NONE?"; }
}
static int flash_region;                                /* read once in diag_start(): the flash ROM shares the bus with the disc drive, and its calls take no lock against a transfer of the disc thread */
static const char *region(void) {
    switch(flash_region) { case FLASHROM_REGION_JAPAN: return "JAPAN"; case FLASHROM_REGION_US: return "US"; case FLASHROM_REGION_EUROPE: return "EUROPE"; default: return "UNKNOWN"; }
}
static void page_result(void) {
    put(1, GREY, "PLACE  FPS  LOW SLOW%%  CPU WAIT  GPU GMAX  LOAD");
    for(int i = 0; i < DIAG_PLACES; i++) {
        const stat_t *a = &sums[i];
        if(!a->secs) { put(2 + 2 * i, GREY, "%-4s   -", place_name[i]); continue; }
        float n = a->frames;
        put(2 + 2 * i, YELLOW, "%-5s%5.1f%5.1f%5.1f%6.1f%5.1f%5.1f%5.1f%5.1fS", place_name[i], (double)(n * 1e6f / a->us), a->lowfps * 0.1, (double)(a->slow * 100.0f / n),
            (double)((a->us - a->wait) * 0.001f / n), (double)(a->wait * 0.001f / n), (double)(a->gpu * 0.001f / n), a->gpumax * 0.001, a->load_ms * 0.001);
        put(3 + 2 * i, WHITE, "%4dS VTX%6d VB%4dK DISC%5dKB/S MAX%4dMS", a->secs, a->verts, a->vbuf >> 10, disc_speed(&a->disc), (int)(a->disc.max / 1000));
    }
    int ram = 0, vram = 0;
    for(int i = 0; i < DIAG_PLACES; i++) if(sums[i].ram) { if(!ram || sums[i].ram < ram) ram = sums[i].ram; if(!vram || sums[i].vram < vram) vram = sums[i].vram; }
    put(10, WHITE, "FREE RAM %dK VRAM %dK SND %luK %s %s", ram >> 10, vram >> 10, (unsigned long)snd_mem_available() >> 10, cable(), region());
    put(11, WHITE, "DISC TEST: %dKB/S SEEK %d.%dMS MAX %d.%dMS", seq_speed, seek_ms / 10, seek_ms % 10, seek_max / 10, seek_max % 10);
    put(12, cur.pvrerr || cur.late || cur.dropped || disc_errors || cur.failed ? RED : WHITE, "ERRORS PVR%d LATE%d DROP%d DISC%d BAD%d GAPS%d", cur.pvrerr, cur.late, cur.dropped, disc_errors, cur.failed, cur.held);
    char s[4][16]; int k, n, j;
    for(int i = 0; i < DIAG_PLACES; i++) { const stat_t *a = &sums[i]; if(a->load.reads) snprintf(s[i], sizeof(s[i]), "%luK/%lu", (unsigned long)a->load.bytes >> 10, (unsigned long)a->load.max / 1000); else strcpy(s[i], "-"); }
    put(13, WHITE, "LOAD KB/MAX MS %s %s %s %s", s[0], s[1], s[2], s[3]);
    disc_fit(&k, &n, &j);
    put(16, YELLOW, "DRIVE %dKB/S NEXT %d.%dMS JUMP %d.%dMS N%d", k, n / 10, abs(n % 10), j / 10, abs(j % 10), fit[0].n + fit[1].n);
    if(cur.pvrerr && !bad_files) put(14, RED, "PVR %d %d %d %d %d %d", cur.pvr[0], cur.pvr[1], cur.pvr[2], cur.pvr[3], cur.pvr[4], cur.pvr[5]);
    else put(14, bad_files ? RED : WHITE, "MISSING FILES %d %s", bad_files, bad_file);
    put(15, no_mem ? RED : WHITE, "OUT OF MEMORY %d (%lu FOR %08lx)", no_mem, (unsigned long)mem_size, (unsigned long)mem_from);
}
static void page_memory(void) {
    put(1, GREY, "   BYTES  WANTED BY  TIMES  LAST, SECOND");
    for(int k = 0, i; k < 8; k++) if((i = mem_nth(k)) >= 0) put(3 + k, WHITE, "%8lu  %08lx %7d %8d", (unsigned long)mem_lost[i].size, (unsigned long)mem_lost[i].from, mem_lost[i].n, mem_lost[i].sec);
    put(12, RED, "OUT OF MEMORY %d TIMES IN %d S", no_mem, (int)(now_us() / 1000000));
    put(13, WHITE, "FREE NOW %dK", free_ram() >> 10);
}
static void page_worst(int from) {
    for(int i = 0; i < 8; i++) {
        const rec_t *r = &worst[from + i];
        if(from + i >= nworst) { put(1 + 2 * i, GREY, "%2d -", from + i + 1); continue; }
        put(1 + 2 * i, YELLOW, "%2d%5.1fFPS%5dMS CPU%5.1f WAIT%5.1f GPU%5.1f", from + i + 1, (double)r->fps, r->maxframe / 1000, (double)r->cpu, (double)r->wait, (double)r->gpu);
        put(2 + 2 * i, WHITE, "   %-3s%7d%5d%7d V%5d C%d/%d W%d D%d", place_name[r->s.place], r->s.pos[0], r->s.pos[1], r->s.pos[2], r->s.verts, r->s.cars, r->s.people + r->s.things, r->s.pending, r->disc_ms);
    }
}
static void page_boot(void) {
    put(1, GREY, "START-UP: TIME WHEN EACH STEP BEGAN");
    for(int i = 0; i < nboot; i++) put(2 + i, i == nboot - 1 ? YELLOW : WHITE, "%6d.%03d  %s", boot[i].ms / 1000, boot[i].ms % 1000, boot[i].name);
}
/* the log as lines of the screen, the newest at the bottom, "below" lines under the last one shown; returns how many lines there are */
#define LOGROWS 16
#define LOGCOLS (COLS - 5)
static int log_rows(int first, int below, int n) {
    unsigned a = nlines > LINES ? nlines - LINES : 0;
    int total = 0, r = 0;
    for(unsigned i = a; i < nlines; i++) total += strlen(line_text[i % LINES]) > LOGCOLS ? 2 : 1;
    int top = total - below - n, off = first - (top > 0 ? top : 0);
    for(unsigned i = a; i < nlines; i++) {
        const char *s = line_text[i % LINES];
        int k = strlen(s) > LOGCOLS ? 2 : 1;
        uint16_t c = strstr(s, "OUT OF MEM") || strstr(s, "NOT ON DISC") || strstr(s, "ERROR") ? RED : WHITE;
        for(int j = 0; j < k; j++, r++) {
            if(r < top || r >= top + n) continue;
            if(j) put(r + off, c, "     %.*s", LOGCOLS, s + LOGCOLS); else put(r + off, c, "%4d %.*s", line_sec[i % LINES], LOGCOLS, s);
        }
    }
    return total;
}

/* ---------------------------------------------------------------- the same numbers as QR codes (qr.c), so that nobody has to read them off a photo; tools/dc/read_qr.py makes tables of them */
#define QR_VER  15                                      /* 77 squares + the white border = 85, 5 pixels each: 425 of the 432 rows that every TV shows; 412 letters */
#define QR_PART 8                                       /* codes at most */
static char qr_text[2048];                              /* whole lines */
static int qr_len, qr_limit, qr_parts, qr_time;
static uint16_t qr_from[QR_PART + 1];
/* one line. A dot stays only between two digits and "@" and "://" go: a phone must not take any of it for an address. What does not fit is left out as a whole */
static void qr_say(const char *fmt, ...) {
    static char s[128];
    va_list a;
    va_start(a, fmt); vsnprintf(s, sizeof(s), fmt, a); va_end(a);
    int n = strlen(s);
    if(qr_len + n + 1 > qr_limit) return;
    for(int i = 0; i < n; i++) {
        char c = s[i];
        if(c == '.' && !(i && s[i - 1] >= '0' && s[i - 1] <= '9' && s[i + 1] >= '0' && s[i + 1] <= '9')) c = '_';
        if(c == '@' || (c == ':' && s[i + 1] == '/')) c = '_';
        qr_text[qr_len++] = c < 32 || c > 126 ? '?' : c;
    }
    qr_text[qr_len++] = '\n';
}
static void qr_cut(void) {                              /* into parts of whole lines, each with a line in front of it: every photo is of use alone */
    int room = qr_room(QR_VER) - 20, n = 0, from = 0;
    while(from < qr_len && n < QR_PART) {
        int e = qr_len;
        if(e - from > room) for(e = from + room; e > from + 1 && qr_text[e - 1] != '\n'; e--) ;
        qr_from[n++] = from; from = e;
    }
    qr_from[n] = from; qr_parts = n;
}
/* text straight into the picture on show, beside the code: 11 letters a line */
static int qr_show(const char *text, int len, int max_ver, int pixels) {
    int s = qr_make(text, len, max_ver), all = s + 8, x0 = 32, y0;
    if(!s) return 0;
    while(all * (pixels + 1) <= 432) pixels++;
    y0 = 24 + (432 - all * pixels) / 2;
    crash_box(x0, y0, all * pixels, all * pixels, WHITE);
    for(int y = 0; y < s; y++) for(int x = 0; x < s; ) {
        int e = x;
        while(e < s && qr_dark(e, y)) e++;
        if(e > x) crash_box(x0 + (x + 4) * pixels, y0 + (y + 4) * pixels, (e - x) * pixels, pixels, 0); else e++;
        x = e;
    }
    return 1;
}
static void qr_side(int row, uint16_t color, const char *s) { crash_text(474, 24 + 24 * row, 1, color, s); }
static void page_qr(int k) {
    static char s[QR_VER * 32];
    int n = snprintf(s, 24, "CT3 %d/%d T%d\n", k + 1, qr_parts, qr_time), m = qr_from[k + 1] - qr_from[k];
    memcpy(s + n, qr_text + qr_from[k], m);
    if(!qr_show(s, n + m - 1, QR_VER, 5)) qr_side(2, RED, "NO CODE");
    snprintf(s, 24, "QR %d OF %d", k + 1, qr_parts); qr_side(0, YELLOW, s);
    qr_side(2, WHITE, "ONE PHOTO"); qr_side(3, WHITE, "OF EACH"); qr_side(4, WHITE, "PLEASE");
    qr_side(14, GREY, "LEFT/RIGHT"); qr_side(15, GREY, "   PAGE"); qr_side(16, GREY, "B: BACK");
}
/* the names of the numbers are in the line above them; read_qr.py knows both kinds of lines by the first word */
static void qr_collect(void) {
    qr_len = 0; qr_limit = sizeof(qr_text); qr_time = (int)(now_us() / 1000000);
    qr_say("BUILD %s", build);
    qr_say("KIND %s CABLE %s REGION %s", benched ? "BENCHMARK" : "RESULT", cable(), region());
    qr_say("PLACE SEC FPS LOW SLOW%% CPU WAIT GPU GMAX MAX LOAD VTX VB DISC READ");
    int ram = 0, vram = 0;
    for(int i = 0; i < DIAG_PLACES; i++) {
        const stat_t *a = &sums[i];
        if(a->ram) { if(!ram || a->ram < ram) ram = a->ram; if(!vram || a->vram < vram) vram = a->vram; }
        if(!a->secs) continue;
        float n = a->frames;
        qr_say("%s %d %.1f %.1f %.1f %.1f %.1f %.1f %.1f %d %d %d %d %d/%d %lu/%lu", place_name[i], a->secs, (double)(n * 1e6f / a->us), a->lowfps * 0.1, (double)(a->slow * 100.0f / n), (double)((a->us - a->wait) * 0.001f / n),
            (double)(a->wait * 0.001f / n), (double)(a->gpu * 0.001f / n), a->gpumax * 0.001, a->maxframe / 1000, a->load_ms, a->verts, a->vbuf >> 10, disc_speed(&a->disc), (int)(a->disc.max / 1000), (unsigned long)a->load.bytes >> 10, (unsigned long)a->load.max / 1000);
    }
    int k, n, j;
    disc_fit(&k, &n, &j);
    qr_say("DRIVE KBS %d NEXT %.1f JUMP %.1f N %d", k, n * 0.1, j * 0.1, fit[0].n + fit[1].n);
    if(seq_speed) qr_say("DISCTEST KBS %d SEEK %.1f MAX %.1f", seq_speed, seek_ms * 0.1, seek_max * 0.1);
    qr_say("LOWEST RAM %d VRAM %d SOUND %lu", ram >> 10, vram >> 10, (unsigned long)snd_mem_available() >> 10);
    qr_say("ERRORS PVR %d LATE %d DROP %d DISC %d BAD %d GAPS %d", cur.pvrerr, cur.late, cur.dropped, disc_errors, cur.failed, cur.held);
    if(cur.pvrerr) qr_say("PVR %d %d %d %d %d %d", cur.pvr[0], cur.pvr[1], cur.pvr[2], cur.pvr[3], cur.pvr[4], cur.pvr[5]);
    if(pvr_low) qr_say("PVRSW %d OF %d US %d", pvr_false, pvr_low, pvr_us);     /* false alarms 0x0203, see diag_pvr_err() */
    for(int k = 0, i; k < 6 && (i = pvr_nth(k)) >= 0; k++) { const pvr_at_t *a = &pvr_at[i]; qr_say("PVRAT %d %s %.4s N %d SEC %d TO %d IN %d X %d Z %d PICS %d TILE %d %d TRIS %d IN %d", a->kind, a->stage, a->place ? (const char *)&a->place : "-", a->n, a->sec, a->last, a->secs, a->x, a->z, a->pics, a->tile % 20, a->tile / 20, a->tris, a->pcs); }
    for(int k = 0, i; k < 6 && (i = site_nth(k)) >= 0; k++) qr_say("TILEBY %.4s KIND %d N %d THEN %d OF %d X %d Z %d SECS %d", site[i].place ? (const char *)&site[i].place : "-", site[i].kind, site[i].n, site[i].kind2, site[i].tris, site[i].x, site[i].z, site[i].secs);
    qr_say("MISSING %d %s", bad_files, bad_file);
    qr_say("NOMEM %d SIZE %lu FOR %08lx", no_mem, (unsigned long)mem_size, (unsigned long)mem_from);
    qr_say("SLOWEST PLACE FPS MAX CPU WAIT GPU X Y Z VTX CARS OBJ WANT DISC SEC");
    for(int i = 0; i < nworst && i < 12; i++) {
        const rec_t *r = &worst[i];
        qr_say("%d %s %.1f %d %.1f %.1f %.1f %d %d %d %d %d %d %d %d %d", i + 1, place_name[r->s.place], (double)r->fps, r->maxframe / 1000, (double)r->cpu, (double)r->wait, (double)r->gpu, r->s.pos[0], r->s.pos[1], r->s.pos[2], r->s.verts, r->s.cars, r->s.people + r->s.things, r->s.pending, r->disc_ms, r->t);
    }
    for(int k = 0, i; k < 8; k++) if((i = mem_nth(k)) >= 0) qr_say("NOMEM SIZE %lu FOR %08lx TIMES %d SEC %d", (unsigned long)mem_lost[i].size, (unsigned long)mem_lost[i].from, mem_lost[i].n, mem_lost[i].sec);
    for(int i = 0; i < nboot; i++) qr_say("BOOT %d %s", boot[i].ms, boot[i].name);
    int bad = 0;
    for(unsigned i = nlines; i > 0 && i + LINES > nlines && bad < 4; i--) { const char *s = line_text[(i - 1) % LINES]; if(strstr(s, "OUT OF MEM") || strstr(s, "NOT ON DISC") || strstr(s, "ERROR")) { qr_say("LOG %d %.80s", line_sec[(i - 1) % LINES], s); bad++; } }
    qr_cut();
    if(!quiet) for(int i = 0; i < qr_len; ) { char *e = memchr(qr_text + i, '\n', qr_len - i); printf("QR: %.*s\n", (int)(e - qr_text) - i, qr_text + i); i = (int)(e - qr_text) + 1; }
}
/* the crash: one code with what the photos 1 and 3 say. Whole numbers only (printf takes memory for others). The most important lines first, the rest as far as there is room */
static void crash_qr(void) {
    qr_len = 0; qr_limit = qr_room(QR_MAX_VER);
    qr_say("CT3 STOP T%d", (int)(now_us() / 1000000));
    qr_say("BUILD %s", build);
    crash_tell(qr_say);
    qr_say("NOMEM %d SIZE %lu FOR %08lx", no_mem, (unsigned long)mem_size, (unsigned long)mem_from);
    qr_say("AT %.12s X %d Y %d Z %d SEG %d KMH %d", cur.name ? cur.name : "NOWHERE", cur.pos[0], cur.pos[1], cur.pos[2], cur.seg, cur.kmh);
    qr_say("ERRORS PVR %d LATE %d DISC %d BAD %d", cur.pvrerr, cur.late, disc_errors, cur.failed);
    if(cur.pvrerr) qr_say("PVR %d %d %d %d %d %d", cur.pvr[0], cur.pvr[1], cur.pvr[2], cur.pvr[3], cur.pvr[4], cur.pvr[5]);
    if(bad_files) qr_say("MISSING %d %s", bad_files, bad_file);
    qr_say("FILE %s", last_file);
    if(nlines) qr_say("LOG %d %.60s", line_sec[(nlines - 1) % LINES], line_text[(nlines - 1) % LINES]);
    qr_show(qr_text, qr_len - 1, QR_MAX_VER, 4);
}

/* ---------------------------------------------------------------- the measuring run: the car is put on the places of measure_data.h (tools/dc/measure.py makes it), full throttle, one step in every picture, so
 * that the console computes exactly what the model computed. Then one page: a verdict, the numbers beside those of the model, one QR code with everything (letters: tools/dc/measure.py) */
#define M_STEPS  110                                    /* on every place */
#define M_SETTLE 20                                     /* the first ones do not count: the streets are read, other cars appear */
#define M_LAST   170                                    /* s; later than this no other city is loaded */
#define M_END    190                                    /* s; later than this no other place */
static struct { int n, late, cpumax, gpumax, err; uint32_t cpu, gpu; } m_got[M_SPOTS];
/* The pictures that lie furthest above the mean of their place, and what the disc thread and the game step took in them, us. KallistiOS adds up the time of a thread at every change of threads, with the clock
 * of 80 ns; the disc thread does not run while this is read, so its sum is complete. What it took during the wait for the graphics chip is taken off, as the wait is */
#define M_OVERS 2
static struct { int spot, over, disc, step; } m_over[M_OVERS];         /* spot: + 1 */
static struct { uint16_t cpu, disc, step; } ov_one[M_STEPS - M_SETTLE];
static uint32_t disc_t0, disc_w0, disc_w; kthread_t *diag_disc_thd;
static uint32_t disc_us(void) { if(!diag_disc_thd) return 0; irq_disable_scoped(); return (uint32_t)(diag_disc_thd->cpu_time.total / 1000); }
void diag_test_disc(int when) { uint32_t t = disc_us(); if(!when) { disc_t0 = t; disc_w = 0; } else if(when == 1) disc_w0 = t; else disc_w = t - disc_w0; }
static __attribute__((noinline)) void m_overs(int spot, int n) {        /* all n pictures of a place are there */
    const int mean = (int)(m_got[spot].cpu / n);
    for(int i = 0; i < n; i++) {
        int v = ov_one[i].cpu - mean, k = M_OVERS;
        while(k > 0 && v > m_over[k - 1].over) k--;     /* begins with 0: a picture below the mean is never one */
        if(k == M_OVERS) continue;
        for(int j = M_OVERS - 1; j > k; j--) m_over[j] = m_over[j - 1];
        m_over[k].spot = spot + 1; m_over[k].over = v; m_over[k].disc = ov_one[i].disc; m_over[k].step = ov_one[i].step;
    }
}
/* After the places of some cities (M_TESTED): the one with the most PVR errors again and again, each time drawn in another way: as always, nothing translucent, another order of the registers at the change of the
 * tile lists, nothing at all. measure.py knows the order. Up to the 13th set there were eight ways, and the two modules of the video memory changed places (no difference: docs/CONSOLE13.md). Since version 7 no city is in M_TESTED: 0x0203 is explained (docs/CONSOLE14.md) */
#define T_STEPS  90
#define T_SETTLE 12
#define T_COUNT  4
static const uint8_t T_VAR[T_COUNT] = { 0, DIAG_NO_TR, DIAG_ORDER, DIAG_NO_OP | DIAG_NO_PT | DIAG_NO_TR };
typedef struct { int n, gpu, err[6], gone; } try_t;     /* gone: false alarms */
static try_t t_got[M_TRIES][T_COUNT];
static int t_at[M_TRIES], t_now, t_leg;                 /* the place; which way now, -1 = does not count */
static uint32_t t_kind[6]; static int t_false;          /* errors so far, false alarms so far */
static int m_vbuf, m_opb;                               /* the most bytes in the vertex buffer, and in the spare tile lists */
static void t_end(void) { diag_var = 0; t_now = -1; }
/* Once, before the first city: processor cycles x 10 of one 32-byte burst to the graphics chip, [0] vertices beside the picture, [1] small strips in it, one in every tile; and a copy of 2 KB to the sound memory, 1/10 us.
 * The shortest of eight parts: an interrupt or another thread does not count */
static int m_burst[2], m_sound, m_jump;
/* The clock of KallistiOS runs 0.25 % slow and jumps 2.5 ms ahead once a second (docs/CONSOLE10.md): how far it jumps when a second begins, 1/10 ms, 31 = 3.1 or more.
 * The shorter one of two, if the first was long: another thread may run in just that moment */
static __attribute__((noinline)) void clock_test(void) {
    m_jump = 31;
    for(int i = 0; i < 2 && m_jump > 15; i++) {
        uint64_t a = now_us(), b = a;
        while(b / 1000000 == a / 1000000) { a = b; b = now_us(); }
        int j = (int)(b - a + 50) / 100;
        if(j < m_jump) m_jump = j;
    }
    printf("MEAS clock jumps %d x 0.1 ms\n", m_jump);
}
static __attribute__((noinline)) void bus_test(void) {
    enum { PARTS = 8, STRIPS = 128 };
    void *b = memalign(32, 2048); uint32_t ram = snd_mem_malloc(2048), best = ~0u;
    if(b && ram) { memset(b, 0, 2048); for(int i = 0; i < PARTS; i++) { uint64_t t = timer_ns_gettime64(); spu_memload_sq(ram, b, 2048); uint32_t n = (uint32_t)(timer_ns_gettime64() - t); if(n < best) best = n; } }
    m_sound = b && ram ? (int)(best / 100) : 0;
    if(ram) snd_mem_free(ram);
    free(b);
    for(int in = 0; in < 2; in++) {
        pvr_dr_state_t dr; pvr_poly_cxt_t c; pvr_poly_hdr_t h;
        best = ~0u;
        if(cb.gpu_idle) cb.gpu_idle();
        pvr_scene_begin(); pvr_list_begin(PVR_LIST_OP_POLY); pvr_dr_init(&dr);
        pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY); c.gen.culling = PVR_CULLING_NONE; pvr_poly_compile(&h, &c);
        void *o = pvr_dr_target(dr); memcpy(o, &h, 32); pvr_dr_commit(o);
        for(int p = 0; p < PARTS; p++) {
            uint64_t t = timer_ns_gettime64();
            for(int i = 0; i < STRIPS; i++) {
                float x = in ? (float)(i % 20 * 32 + 8) : -200.0f, y = in ? (float)(i / 20 * 32 + 8) : -200.0f;
                for(int k = 0; k < 4; k++) {
                    pvr_vertex_t *v = pvr_dr_target(dr);
                    v->flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; v->x = k & 1 ? x + 8.0f : x; v->y = k & 2 ? y + 8.0f : y; v->z = 1.0f; v->u = v->v = 0; v->argb = 0xff000000; v->oargb = 0;
                    pvr_dr_commit(v);
                }
            }
            uint32_t n = (uint32_t)(timer_ns_gettime64() - t); if(n < best) best = n;
        }
        pvr_list_finish(); pvr_scene_finish();
        m_burst[in] = (int)(best * 2 / (STRIPS * 4));   /* ns -> cycles x 10 at 200 MHz */
    }
    printf("MEAS burst %d %d x 0.1 cycles, 2 KB to sound memory %d x 0.1 us\n", m_burst[0], m_burst[1], m_sound);
}
static int m_state;                                     /* 0 none, 1 in progress, 2 broken off, 3 finished */
static int m_cards, m_blocks, m_packs, m_secs, m_spot, m_step;
static uint64_t m_t0;
static uint16_t *m_frame(void) { return (uint16_t *)(0xa5000000u + (PVR_GET(PVR_FB_ADDR) & 0x7ffffc)); }
/* Does 0x0200 "ISP out of cache" spoil the picture? 8 tiles side by side, each with 160, 176, 256, 496 translucent triangles in random colours and depths over a solid face; the limit is 170 in a tile (docs/PVR_NOTES.md).
 * Every triangle lies in one quarter of its tile, so the same picture is drawn four times more with the triangles of one quarter only, 124 at most: below the limit. The pixels of that quarter must be the same as in the
 * whole picture. No model of the chip is needed. One more picture lacks one triangle in every tile: that must be seen, or the test says nothing. Two more: 160 triangles and 336 that the culling of their header takes out (too small, or the back): no error if those do not count. 63 pictures of 2 or 3 vertical blanks, about 3 s, after all the places:
 * what goes wrong here spoils no other number. A picture that does not end in 0.3 s ends the test */
#define C_KINDS 3                                       /* small triangles, large ones (30 layers deep), strips of 4 */
#define C_SIZES 4
#define C_TILES 8
#define C_X 256
#define C_Y 192
static const uint16_t C_SIZE[C_SIZES] = { 160, 176, 256, 496 };
static struct { int state, seen, part_err, cull_err[2], cull_wrong[2]; uint32_t cull_val; struct { int wrong, us, err; } at[C_KINDS][C_SIZES]; } c_got;      /* state: 0 not done, 1 a picture did not end, 2 done, 3 no memory; seen: pixels that differ without the one triangle */
static void c_vertex(pvr_dr_state_t *dr, float x, float y, float z, uint32_t argb, int end) {
    pvr_vertex_t *v = pvr_dr_target(*dr);
    v->flags = end ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; v->x = x; v->y = y; v->z = z; v->u = v->v = 0; v->argb = argb; v->oargb = 0; pvr_dr_commit(v);
}
static __attribute__((noinline)) int c_picture(int kind, int tris, int quarter, int without, int culled) {       /* quarter: -1 = all; culled: 1 = 336 small ones more, 2 = 336 seen from behind; 0 = it did not end. Then it is on show, and its errors have come */
    static const struct { uint8_t nv, alpha; float w, h; } K[C_KINDS] = { { 3, 0x80, 5, 5 }, { 3, 0x30, 13, 13 }, { 6, 0x60, 4, 6 } };
    static const int list[3] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY };
    const int nv = K[kind].nv; const float w = K[kind].w, h = K[kind].h, wide = nv > 3 ? 2 * w : w;
    const uint32_t shown = PVR_GET(PVR_FB_ADDR); pvr_dr_state_t dr;
    probed = 0; pvr_scene_begin(); pvr_dr_init(&dr);
    for(int l = 0; l < 3; l++) {
        pvr_poly_cxt_t c; pvr_poly_hdr_t hd;
        pvr_list_begin(list[l]); pvr_poly_cxt_col(&c, list[l]); c.gen.culling = PVR_CULLING_NONE; pvr_poly_compile(&hd, &c);
        void *o = pvr_dr_target(dr); memcpy(o, &hd, 32); pvr_dr_commit(o);
        if(!l) for(int j = 0; j < 4; j++) c_vertex(&dr, C_X - 8 + (j & 1) * 144, C_Y - 8 + (j >> 1) * 80, .5f, 0xff406080, j == 3);
        if(l == 2) for(int t = 0; t < C_TILES; t++) for(int i = 0; i < tris / (nv - 2); i++) {
            if((quarter >= 0 && (i & 3) != quarter) || i == without) continue;
            uint32_t r = (uint32_t)(i * C_TILES + t + 1) * 2654435761u; r ^= r >> 15; r *= 0x85ebca6bu; r ^= r >> 13;
            const float x = C_X + (t & 3) * 32 + (i & 1) * 16 + .15f + (r & 255) * (15.7f - wide) / 256, y = C_Y + (t >> 2) * 32 + (i >> 1 & 1) * 16 + .15f + (r >> 8 & 255) * (15.7f - h) / 256;
            const uint32_t col = (uint32_t)K[kind].alpha << 24 | ((r * 0xc2b2ae35u) >> 8);
            for(int j = 0; j < nv; j++) c_vertex(&dr, x + (nv > 3 ? j >> 1 : j & 1) * w, y + (nv > 3 ? j & 1 : j >> 1) * h, 1 + (float)((i * 37 + t) & 511) * .002f, col, j == nv - 1);
        }
        if(l == 2 && culled) {
            const float e = culled == 1 ? .9f : 12;     /* twice the area .81 and 144 */
            c.gen.culling = culled == 1 ? PVR_CULLING_SMALL : PVR_CULLING_CW; pvr_poly_compile(&hd, &c); o = pvr_dr_target(dr); memcpy(o, &hd, 32); pvr_dr_commit(o);
            for(int t = 0; t < C_TILES; t++) for(int i = 0; i < 336; i++) for(int j = 0; j < 3; j++)
                c_vertex(&dr, C_X + (t & 3) * 32 + 1.2f + (i * 7 % 18) + (j & 1) * e, C_Y + (t >> 2) * 32 + 1.2f + (i * 5 % 19) + (j >> 1) * e, 3 + i * .002f, 0xffffffff, j == 2);
        }
        pvr_list_finish();
    }
    pvr_scene_finish();
    const uint64_t t0 = now_us();
    while(PVR_GET(PVR_FB_ADDR) == shown) { if(now_us() - t0 > 300000) return 0; thd_pass(); }     /* put on show = drawn to its end. pvr_wait_ready() comes back when the drawing begins: version 7 heard every error one picture late */
    return 1;
}
static __attribute__((noinline)) int c_differ(const uint16_t *want, int quarter) {
    const uint16_t *fb = m_frame() + C_Y * 640 + C_X; int n = 0;
    for(int y = 0; y < 64; y++) for(int x = 0; x < 128; x++) if(quarter < 0 || (x >> 4 & 1) + (y >> 3 & 2) == quarter) n += fb[y * 640 + x] != want[y * 128 + x];
    return n;
}
static __attribute__((noinline)) void cache_test(void) {
    uint16_t *all = malloc(128 * 64 * 2);
    memset(&c_got, 0, sizeof(c_got)); c_got.cull_val = PVR_GET(PVR_OBJECT_CLIP); c_got.state = all ? 1 : 3;
    if(!all) return;
    if(cb.gpu_idle) cb.gpu_idle();
    thd_sleep(60);                                      /* the last picture of the game is on show */
    probing = 1;
    for(int k = 0; k < C_KINDS; k++) for(int s = 0; s < C_SIZES; s++) {
        pvr_stats_t p;
        if(!c_picture(k, C_SIZE[s], -1, -1, 0)) goto end;
        c_got.at[k][s].err = probed; c_got.at[k][s].us = pvr_get_stats(&p) < 0 ? 0 : (int)(p.rnd_last_time / 1000);
        const uint16_t *fb = m_frame() + C_Y * 640 + C_X;
        for(int y = 0; y < 64; y++) for(int x = 0; x < 128; x++) all[y * 128 + x] = fb[y * 640 + x];
        for(int q = 0; q < 4; q++) { if(!c_picture(k, C_SIZE[s], q, -1, 0)) goto end; c_got.part_err += probed; c_got.at[k][s].wrong += c_differ(all, q); }
        if(!k && !s) {
            if(!c_picture(0, C_SIZE[0], -1, 5, 0)) goto end;
            c_got.seen = c_differ(all, -1);
            for(int i = 0; i < 2; i++) { if(!c_picture(0, C_SIZE[0], -1, -1, i + 1)) goto end; c_got.cull_err[i] = probed; c_got.cull_wrong[i] = c_differ(all, -1); }
        }
        printf("MEAS cache kind %d triangles %d: errors %d, wrong pixels %d, %d us\n", k, C_SIZE[s], c_got.at[k][s].err, c_got.at[k][s].wrong, c_got.at[k][s].us);
    }
    c_got.state = 2;
end:
    if(c_got.state == 2) thd_sleep(20);
    probing = 0; free(all); printf("MEAS cache state %d, without one triangle %d pixels, errors below the limit %d; with 336 small ones errors %d wrong pixels %d, 336 backs %d %d; FPU_CULL_VAL %08lx\n", c_got.state, c_got.seen, c_got.part_err, c_got.cull_err[0], c_got.cull_wrong[0], c_got.cull_err[1], c_got.cull_wrong[1], (unsigned long)c_got.cull_val);
}
/* anything that went wrong on the graphics chip. 0x0200 alone (kind 0) is none: more than 170 translucent triangles in a tile, the picture stays right to the last pixel (set 17, docs/CONSOLE17.md).
 * Unless this console says otherwise: a picture of cache_test() that did not end, or that is right below the limit and wrong above it */
static int m_pvr_bad(void) {
    int bad = c_got.state == 1;
    for(int i = 1; i < 6; i++) bad |= pvr_kind[i] != 0;
    for(int k = 0; k < C_KINDS; k++) for(int s = 1; s < C_SIZES; s++) bad |= !c_got.at[k][0].wrong && c_got.at[k][s].wrong;
    return bad;
}
/* the test in one word: 0 not done, 1 a picture did not end, 2 right to the last pixel, 3 no memory, 4 cannot be told, 5 wrong */
static int c_verdict(void) {
    int low = c_got.part_err > 0, quiet_ = 0, wrong = 0;
    if(c_got.state != 2) return c_got.state;
    for(int k = 0; k < C_KINDS; k++) { low |= c_got.at[k][0].wrong || c_got.at[k][0].err; for(int s = 1; s < C_SIZES; s++) { quiet_ |= !c_got.at[k][s].err; wrong |= c_got.at[k][s].wrong != 0; } }
    return !c_got.seen || low || quiet_ ? 4 : wrong ? 5 : 2;
}
static int m_say(int id, int x, int y, uint16_t color, uint16_t *buf, int stride) {        /* a line of measure_data.h in the language of the console; returns its width */
    int k = 2 * id + !ja_on();
    for(int j = 0; j < M_PIC_H; j++) for(int i = 0; i < M_PIC[k].w; i++) if(M_BITS[M_PIC[k].at + j * ((M_PIC[k].w + 7) >> 3) + (i >> 3)] >> (7 - (i & 7)) & 1) buf[(y + j) * stride + x + i] = color;
    return M_PIC[k].w;
}
int diag_note(const char *s, uint16_t *buf, int stride) {
    if(!meas || (strcmp(s, "MEASURING") && strcmp(s, "BENCHMARK") && strcmp(s, "LOADING"))) return 0;
    char q[8]; int k = m_now + 1 + (s[0] == 'B'); snprintf(q, sizeof(q), "%d/%d", k > M_LEGS ? M_LEGS : k, M_LEGS);
    int x = m_say(M_P_RUN, 0, 0, WHITE, buf, stride) + 12;
    for(int i = 0; q[i]; i++) { const uint8_t *g = crash_glyph(q[i]); for(int r = 0; r < 24; r++) { int b = r / 2 * 3, w = r & 1 ? (g[b + 1] & 15) << 8 | g[b + 2] : g[b] << 4 | g[b + 1] >> 4; for(int c = 0; c < 12; c++) if(w >> (11 - c) & 1) buf[r * stride + x + 12 * i + c] = YELLOW; } }
    return 1;
}
const float *diag_hold;
int diag_clock;
int diag_test_step(const float **at) {
    int first = 0, n = m_step++ - M_LEG[m_now].wait;
    for(int i = 0; i < m_now; i++) first += M_LEG[i].spots;
    m_spot = t_now = -1; diag_hold = NULL;
    if(n < 0) return -1;
    int k = n / M_STEPS, late = now_us() - m_t0 > M_END * 1000000ull;
    if(k < M_LEG[m_now].spots) {
        n %= M_STEPS;
        if(!n && k && late) { diag_jump = 1; return 0; }
        if(n >= M_SETTLE) m_spot = first + k;
    }
    else {
        n -= M_LEG[m_now].spots * M_STEPS; k = n / T_STEPS; n %= T_STEPS;
        if(!(M_TESTED >> m_now & 1) || k >= T_COUNT || (!n && late)) { t_end(); diag_jump = 1; return 0; }
        t_leg = __builtin_popcount(M_TESTED & ((1 << m_now) - 1));
        if(!n) {
            if(!k) { t_at[t_leg] = 0; for(int i = 1; i < M_LEG[m_now].spots; i++) if(m_got[first + i].err > m_got[first + t_at[t_leg]].err) t_at[t_leg] = i; }
            diag_var = T_VAR[k];
        }
        if(n >= T_SETTLE) t_now = k;
        k = t_at[t_leg];
    }
    *at = M_SPOT[first + k].at;
    for(int i = 0; i < M_HOLDS; i++) if(M_HOLD[i].spot == first + k) { diag_hold = M_HOLD[i].v; diag_clock = (int)diag_hold[DIAG_H_TIME] + n; }
    return n == 0 ? 1 : n == 1 ? 2 : 0;
}
static uint16_t u16(uint32_t v) { return v > 65535 ? 65535 : v; }
void diag_test_frame(uint32_t us, uint32_t step) {
    const uint32_t disc = disc_us() - disc_t0 - disc_w;
    pvr_stats_t p;
    const int late = pvr_get_stats(&p) < 0 ? 0 : late_now(&turns_meas, &p);
    int e[6], all = 0, v = (int)(PVR_GET(PVR_TA_VERTBUF_POS) - PVR_GET(PVR_TA_VERTBUF_START));
    uint32_t o = opb_pos(), o0 = PVR_GET(PVR_TA_OPB_INIT);
    int gone = pvr_false - t_false; t_false += gone;
    if(v > m_vbuf && v < 1 << 22) m_vbuf = v;
    if((int)(o - o0) > m_opb && o - o0 < 1 << 20) m_opb = (int)(o - o0);
    for(int i = 0; i < 6; i++) { uint32_t q = pvr_kind[i]; all += e[i] = q - t_kind[i]; t_kind[i] = q; }
    if((m_spot < 0 && t_now < 0) || diag_jump) return;
    int g = pvr_get_stats(&p) < 0 ? 0 : (int)(p.rnd_last_time / 1000);
    if(t_now >= 0) { try_t *w = &t_got[t_leg][t_now]; w->n++; w->gpu += g; w->gone += gone; for(int i = 0; i < 6; i++) w->err[i] += e[i]; return; }
    if(m_got[m_spot].n < M_STEPS - M_SETTLE) { ov_one[m_got[m_spot].n].cpu = u16(us); ov_one[m_got[m_spot].n].disc = u16(disc); ov_one[m_got[m_spot].n].step = u16(step); }
    m_got[m_spot].err += all;
    m_got[m_spot].n++; m_got[m_spot].cpu += us; m_got[m_spot].gpu += g; m_got[m_spot].late += late > 0;
    if((int)us > m_got[m_spot].cpumax) m_got[m_spot].cpumax = us;
    if(g > m_got[m_spot].gpumax) m_got[m_spot].gpumax = g;
    if(m_got[m_spot].n == M_STEPS - M_SETTLE) m_overs(m_spot, M_STEPS - M_SETTLE);
}
static int m_mean(int from, int n, int what) {          /* over places that have numbers, 1/100 ms: 0 measured cpu, 1 the model's, 2 and 3 the same of the graphics chip */
    int64_t s = 0; int k = 0;
    for(int i = from; i < from + n; i++) if(m_got[i].n) { k++; s += what == 0 ? m_got[i].cpu / m_got[i].n / 10 : what == 1 ? M_SPOT[i].cpu : what == 2 ? m_got[i].gpu / m_got[i].n / 10 : M_SPOT[i].gpu; }
    return k ? (int)(s / k) : 0;
}
/* Bits, packed: 31 of them in 6 digits to the base 36. measure.py knows the order */
static char m_code[512];
static int m_len, m_nbit; static uint32_t m_acc;
static __attribute__((noinline)) void m_put(int v, int digits) {
    for(int i = digits - 1; i >= 0; i--, v /= 36) m_code[m_len + i] = v % 36 < 10 ? '0' + v % 36 : 'A' + v % 36 - 10;
    m_len += digits;
}
static __attribute__((noinline)) void m_bits(int v, int n) {
    if(v < 0) v = 0;
    if(v >> n) v = (1 << n) - 1;
    while(n--) {
        m_acc = m_acc << 1 | (v >> n & 1);
        if(++m_nbit == 31) { if(m_len < (int)sizeof(m_code) - 12) m_put((int)m_acc, 6); m_acc = 0; m_nbit = 0; }
    }
}
static int m_float(int v) { int e = 0; while(v > 63) { v >>= 1; e++; } return e << 6 | v; }      /* 10 bits */
static __attribute__((noinline)) int m_rate(int err, int n) {                     /* errors per picture: 0 none, 1 = 1 in 90 pictures, 3 more = twice as many; 5 bits */
    int c = 1;
    if(!err || !n) return 0;
    for(float x = 90.0f * err / n, lim = 1.122462f; x > lim && c < 31; c++) lim *= 1.259921f;
    return c;
}
/* names of crash_stage() that can be sent; the first is all the others. measure.py has the same list */
static const char *const ERR_STAGE[] = { "?", "drive", "demo", "measure", "load", "menu", "movie", "options", "replay card", "result", "stage result", "notice", "game over", "leave city" };
#define M_ERRS 3
#define M_SITES 3
static int m_place(uint32_t p) {                        /* 0 none, 1 ac 2 lv 3 sa, 4..15 x1a..x1l, 16..27 x2a..x2l, 28 xac 29 xlv 30 xsa, 31 another one */
    const char a = p & 255, b = p >> 8 & 255, c = p >> 16 & 255;
    if(!p) return 0;
    if(a != 'x') return a == 'a' ? 1 : a == 'l' ? 2 : a == 's' ? 3 : 31;
    return b == 'a' ? 28 : b == 'l' ? 29 : b == 's' ? 30 : (b == '1' || b == '2') && c >= 'a' && c <= 'l' ? 4 + 12 * (b - '1') + c - 'a' : 31;
}
static __attribute__((noinline)) void m_collect(void) {
    int k, n, j, sum = 0, boots = nboot ? boot[nboot - 1].ms : 0;
    static const char mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char m[4] = { build[0], build[1], build[2], 0 };
    disc_fit(&k, &n, &j);
    m_len = 0; memcpy(m_code, "CT3M" M_VERSION, 5); m_len = 5; m_nbit = 0; m_acc = 0;
    m_bits(atoi(build + 7) - 2020, 5); m_bits((int)(strstr(mon, m) - mon) / 3 + 1, 4); m_bits(atoi(build + 4), 5); m_bits(atoi(build + 12) * 3600 + atoi(build + 15) * 60 + atoi(build + 18), 17);
    m_bits(M_ID, 21); m_bits(m_state, 2); m_bits(vid_check_cable(), 2); m_bits(flash_region, 2); m_bits(ja_on(), 1); m_bits(m_cards, 4); m_bits(m_blocks, 8); m_bits(m_packs, 3);
    m_bits(m_secs, 9); m_bits(boots / 100, 10); m_bits(seq_speed, 13); m_bits(seek_ms, 12); m_bits(seek_max, 14); m_bits(k, 13); m_bits(n, 10); m_bits(j, 12); m_bits(m_ram >> 10, 14); m_bits(m_vram >> 10, 13);
    m_bits(m_burst[0], 10); m_bits(m_burst[1], 10); m_bits(m_sound, 10); m_bits(m_jump, 5);
    for(int i = 0; i < 6; i++) m_bits(m_float((int)pvr_kind[i]), 10);
    m_bits(cur.late, 5); m_bits(cur.dropped, 5); m_bits(disc_errors, 5); m_bits(cur.failed, 5); m_bits(cur.held, 5); m_bits(bad_files, 5); m_bits(no_mem, 5);
    for(int i = 0; i < M_LEGS; i++) { m_bits(m_leg[i].load / 10, 12); m_bits(m_leg[i].kb / 16, 11); m_bits(m_leg[i].longest / 10, 8); }
    for(int i = 0; i < M_SPOTS; i++) {
        int c = m_got[i].n ? m_got[i].n : 1, a = (int)m_got[i].cpu / c, g = (int)m_got[i].gpu / c;
        m_bits((a + 12) / 25, 10); m_bits((m_got[i].cpumax - a + 75) / 150, 6); m_bits((g + 12) / 25, 10); m_bits((m_got[i].gpumax - g + 75) / 150, 6); m_bits(m_got[i].n ? 1 + m_got[i].late : 0, 7); m_bits(m_got[i].err > 0, 1);
    }
    for(int i = 0; i < DISC_ROWS; i++) {
        uint32_t u = disc_row[i].us / 100; int e = 0;   /* 1/10 ms: 0, 1, 2, 4, 8 .. */
        while(u) { e++; u >>= 1; }
        m_bits(disc_row[i].n, 4); m_bits(disc_row[i].err, 3); m_bits(disc_row[i].sector, 20); m_bits(disc_row[i].cnt, 8); m_bits(e, 5);
    }
    m_bits(c_verdict(), 3);
    for(int k = 0; k < M_SITES; k++) {                  /* what 0x0200 came from */
        const int i = site_nth(k); const site_t *s = &site[i < 0 ? 0 : i];
        m_bits(i < 0 ? 0 : s->secs, 4); m_bits(i < 0 ? 0 : s->kind, 4); m_bits(i < 0 ? 0 : s->n >> 2, 6); m_bits(i < 0 ? 0 : s->kind2, 4); m_bits(i < 0 ? 0 : s->tris >> 2, 7); m_bits(i < 0 ? 0 : m_place(s->place), 5);
        m_bits(i < 0 ? 0 : (s->x >> 8) + 64, 7); m_bits(i < 0 ? 0 : (s->z >> 8) + 64, 7);
    }
    for(int i = 0; i < __builtin_popcount(M_TESTED); i++) {
        m_bits(t_at[i], 3);
        for(int v = 0; v < T_COUNT; v++) {
            const try_t *t = &t_got[i][v];
            int rest = 0, done = t->n == T_STEPS - T_SETTLE;
            for(int q = 1; q < 6; q++) rest += t->err[q];
            m_bits(done ? 1 + t->gpu / t->n / 100 : 0, 8); m_bits(m_rate(t->gone, t->n), 5); m_bits(m_rate(t->err[0], t->n), 5); m_bits(m_rate(rest, t->n), 5);
        }
    }
    m_bits(m_vbuf >> 11, 10); m_bits(m_opb >> 10, 8);
    m_bits(m_float(pvr_false), 10); m_bits(pvr_low - pvr_false + 8, 8); m_bits(pvr_us, 8);      /* the difference: some at the start, before the interrupt was watched */
    m_bits(pvr_real.n > 0, 1); m_bits(pvr_real.low, 1); m_bits(pvr_real.soon, 1); m_bits(pvr_real.full, 1); m_bits(pvr_real.kb, 8);
    for(int i = 0; i < DIAG_PLACES; i++) { m_bits(m_float(sums[i].frames), 10); m_bits(m_float(sums[i].slow), 10); }        /* outside of the measuring run, since power on */
    for(int k = 0; k < M_ERRS; k++) {
        const int i = pvr_nth(k); const pvr_at_t *a = &pvr_at[i < 0 ? 0 : i]; int st = 0;
        for(int j = 1; j < (int)(sizeof(ERR_STAGE) / sizeof(*ERR_STAGE)); j++) if(a->stage && !strcmp(a->stage, ERR_STAGE[j])) st = j;
        m_bits(i < 0 ? 0 : a->kind + 1, 3); m_bits(i < 0 ? 0 : st, 4); m_bits(i < 0 ? 0 : m_place(a->place), 5); m_bits(i < 0 ? 0 : m_float(a->n), 10); m_bits(i < 0 ? 0 : a->sec >> 2, 8);
        m_bits(i < 0 ? 0 : (a->x >> 7) + 128, 8); m_bits(i < 0 ? 0 : (a->z >> 7) + 128, 8);
        m_bits(i < 0 ? 0 : m_float(a->pics), 10); m_bits(i < 0 ? 0 : a->tile, 9); m_bits(i < 0 ? 0 : a->tris, 9); m_bits(i < 0 ? 0 : a->pcs, 8);
    }
    for(int i = 0; i < M_OVERS; i++) { m_bits(m_over[i].spot, 5); m_bits((m_over[i].over + 125) / 250, 5); m_bits((m_over[i].disc + 125) / 250, 5); m_bits((m_over[i].step + 125) / 250, 5); }
    if(m_nbit) m_bits(0, 31 - m_nbit);
    for(int i = 0; i < m_len; i++) sum = (sum * 37 + m_code[i]) % 46649;
    m_put(sum, 3);
    printf("MEAS code %.*s\n", m_len, m_code);
}
static void m_page(void) {
    int pics = 0, late = 0, load = 0, bad = m_pvr_bad() || disc_errors || cur.failed || bad_files || no_mem;
    char s[COLS + 1];
    uint16_t *fb = m_frame();
    for(int i = 0; i < M_SPOTS; i++) { pics += m_got[i].n; late += m_got[i].late; }
    for(int i = 0; i < M_LEGS; i++) if(m_leg[i].load > load) load = m_leg[i].load;
    m_say(M_P_PHOTO, 32, 16, YELLOW, fb, 640);
    m_say(!pics ? M_P_NONE : late * 100 < pics ? M_P_FAST : late * 10 < pics ? M_P_ALMOST : M_P_SLOW, 32, 38, WHITE, fb, 640);
    if(bad) m_say(M_P_ERROR, 32, 60, RED, fb, 640);
    else if(m_state == 2 && pics) m_say(M_P_BROKEN, 32, 60, GREY, fb, 640);
    else if(load > 9000) m_say(M_P_CARD, 32, 60, GREY, fb, 640);
    else { snprintf(s, sizeof(s), "DISC %dKB/S SEEK %d.%dMS LOAD %d.%dS CARD%d VIB%d", seq_speed, seek_ms / 10, seek_ms % 10, load / 1000, load / 100 % 10, m_cards, m_packs); crash_text(32, 59, 1, GREY, s); }
    int q = qr_make(m_code, m_len, 13), y = 84, x = 32 + (q + 8) * 5 + 14, two = M_LEGS <= 6;       /* version 13 = 385 lines */
    if(q) {
        crash_box(32, y, (q + 8) * 5, (q + 8) * 5, WHITE);
        for(int b = 0; b < q; b++) for(int a = 0; a < q; a++) if(qr_dark(a, b)) crash_box(32 + (a + 4) * 5, y + (b + 4) * 5, 5, 5, 0);
    }
    crash_text(x, y, 1, GREY, "MS    CPU  GPU");
    for(int i = 0, from = 0; i < M_LEGS; from += M_LEG[i++].spots) {
        int c = m_mean(from, M_LEG[i].spots, 0), d = m_mean(from, M_LEG[i].spots, 1), g = m_mean(from, M_LEG[i].spots, 2), h = m_mean(from, M_LEG[i].spots, 3);
        if(c) snprintf(s, sizeof(s), "%-4s%5.1f%5.1f", M_LEG[i].name, c * 0.01, g * 0.01); else snprintf(s, sizeof(s), "%-4s    -    -", M_LEG[i].name);
        crash_text(x, y + 24 + (two ? 48 : 24) * i, 1, c * 10 > d * 11 || g * 10 > h * 13 ? RED : WHITE, s);
        if(c && two) { snprintf(s, sizeof(s), "   (%5.1f%5.1f)", d * 0.01, h * 0.01); crash_text(x, y + 48 + 48 * i, 1, GREY, s); }
    }
    m_say(M_P_BACK, x, y + 24 + (two ? 48 : 24) * M_LEGS, GREY, fb, 640);
}

/* ---------------------------------------------------------------- crash screen: crash.c shows the registers, then these, again and again */
static void hold(int seconds) {                         /* without interrupts: count pictures of the TV */
    for(int i = 0; i < seconds * 60; i++) {
        for(int k = 0; k < 2000000 && (PVR_GET(PVR_SYNC_STATUS) & 0x2000); k++) ;
        for(int k = 0; k < 2000000 && !(PVR_GET(PVR_SYNC_STATUS) & 0x2000); k++) ;
    }
}
static int thread_row;
static int show_thread(kthread_t *t, void *u) {
    static const char *const st[5] = { "ZOMBIE", "RUNNING", "READY", "WAITING", "FINISHED" };
    (void)u;
    put(thread_row++, WHITE, "%-15.15s %-8s PC %08lx PR %08lx", t->label, (unsigned)t->state < 5 ? st[t->state] : "?", t->context.pc, t->context.pr);
    return 0;
}
static void crash_pages(int step, const irq_context_t *c) {
    (void)c;
    if(!step) { direct = 1; log_write((const uint8_t *)"\n", 1, 1); return; }
    crash_text(26, 20 + 24 * 18, 1, YELLOW, "PHOTO 1 OF 4   BUILD"); crash_text(26 + 21 * 12, 20 + 24 * 18, 1, YELLOW, build);
    hold(8);
    page_clear(0);
    put(0, YELLOW, "PHOTO 2 OF 4   LAST MESSAGES");
    log_rows(1, 0, ROWS - 1);
    hold(8);
    page_clear(0);
    put(0, YELLOW, "PHOTO 3 OF 4   BUILD %s", build);
    put(1, WHITE, "RUNNING FOR %d S, NOW %s", (int)(now_us() / 1000000), cur.name ? cur.name : "NOWHERE");
    put(2, WHITE, "POS %d %d %d SEG %d %dKM/H", cur.pos[0], cur.pos[1], cur.pos[2], cur.seg, cur.kmh);
    put(3, WHITE, "VTX %d WANTED %d CARS %d PEOPLE %d", cur.verts, cur.pending, cur.cars, cur.people);
    put(4, WHITE, "LAST FILE %s", last_file);
    put(5, bad_files ? RED : WHITE, "MISSING FILES %d %s", bad_files, bad_file);
    put(6, no_mem ? RED : WHITE, "OUT OF MEMORY %d (%lu FOR %08lx)", no_mem, (unsigned long)mem_size, (unsigned long)mem_from);
    put(7, disc_errors ? RED : WHITE, "DISC ERRORS %d  PVR ERRORS %d LATE %d", disc_errors, cur.pvrerr, cur.late);
    put(8, WHITE, "HEAP TOP %08lx  LIMIT %08lx", (unsigned long)(uintptr_t)mm_sbrk(0), (unsigned long)(_arch_mem_top - THD_KERNEL_STACK_SIZE));
    put(9, GREY, "THREADS");
    thread_row = 10;
    thd_each(show_thread, NULL);
    hold(8);
    page_clear(0);
    qr_side(0, YELLOW, "PHOTO"); qr_side(1, YELLOW, "4 OF 4"); qr_side(3, WHITE, "THE WHOLE"); qr_side(4, WHITE, "SQUARE,"); qr_side(5, WHITE, "SHARP,"); qr_side(6, WHITE, "PLEASE");
    crash_qr();
    hold(8);
}
void diag_stop(const char *title, const char *detail) { crash_stop(title, detail); }

/* KallistiOS would reboot or go back to the console's menu here */
void __wrap_arch_panic(const char *msg) __noreturn;
void __wrap_arch_abort(void) __noreturn;
void __wrap_arch_exit_handler(int code) __noreturn;
void __wrap_arch_panic(const char *msg) { crash_stop("KERNEL PANIC", msg); }
void __wrap_arch_abort(void) { crash_stop("ABORT", ""); }
void __wrap_arch_exit_handler(int code) { char s[32]; snprintf(s, sizeof(s), "EXIT CODE %d", code); crash_stop("PROGRAM ENDED", s); }

/* ---------------------------------------------------------------- test images: letters behind a '!' in the first 16 bytes of start.txt */
static char opt[16];
static int has_opt(char c) { return strchr(opt, c) != NULL; }
static void provoke(char c) {                           /* one of each kind, to see the crash screen */
    static semaphore_t never = SEM_INITIALIZER(0);
    printf("DIAG provoking %c\n", c);
    switch(c) {
        case '1': __asm__ volatile(".word 0xfffd"); break;
        case '2': assert(c == 0); break;
        case '3': arch_panic("test of the panic screen"); break;
        case '4': abort(); break;
        case '5': exit(3); break;
        case '6': for(volatile int i = 0; ; i++) ; break;
        case '7': sem_wait(&never); break;
        case '8': for(size_t n = 1 << 20; n >= 64; ) if(!malloc(n)) n >>= 1; break;     /* the game goes on without any memory */
    }
}
static void on_vblank(uint32_t code, void *data) {
    static int n;
    (void)code; (void)data;
    drain();
    if(has_opt('9') && t_ready && ++n == 60 * 25) __asm__ volatile(".word 0xfffd");      /* inside an interrupt */
}

/* ---------------------------------------------------------------- start */
void diag_boot(const char *step) {
    if(!step) { crash_watchdog(60); return; }
    crash_stage(step); crash_watchdog(60);
    printf("BOOT %s\n", step);
    if(nboot < 16) { boot[nboot].name = step; boot[nboot++].ms = (int)(now_us() / 1000); }
    if(nboot < 4) page_clear(0);                        /* then the picture on show stays the same (pvr_init was the last to change it): only new lines are drawn. A clearing is 600 KB */
    put(0, YELLOW, "CT3DC BUILD %s", build);
    page_boot();
    if(has_opt('B')) { crash_watchdog(5); for(;;) ; }
}
extern void ra_init(void) __attribute__((weak));       /* viewer/readahead.c: before the first file, so that the file system mounts the disc out of RAM */
void diag_start(void) {
    crash_init(); crash_more = crash_pages;
    flash_region = flashrom_get_region(); ja_on();       /* before there is a disc thread; ja_on() keeps the language */
    vblank_handler_add(on_vblank, NULL);
    diag_boot("DISC");                                  /* the first file of the disc */
    if(ra_init) ra_init();
    char b[17] = "";
    file_t fd = fs_open("/cd/start.txt", O_RDONLY);
    if(fd == FILEHND_INVALID) printf("NOT ON DISC: start.txt\n");
    else { ssize_t n = fs_read(fd, b, 16); fs_close(fd); b[n > 0 ? n : 0] = 0; }
    char *o = strchr(b, '!');
    if(o) for(int i = 0; o[i + 1] && o[i + 1] != '-'; i++) opt[i] = o[i + 1];
    hide_city = has_opt('M');
}

/* ---------------------------------------------------------------- pages */
static maple_device_t *pad_dev(void) { return maple_enum_type(0, MAPLE_FUNC_CONTROLLER); }
static cont_state_t pad_now(void) {
    maple_device_t *d = pad_dev();
    cont_state_t s = { 0 }, *p = d ? (cont_state_t *)maple_dev_status(d) : NULL;
    if(p) s = *p;
    return s;
}
static void pause16(void) { thd_sleep(16); if(cb.tick) cb.tick(); }
static void open_page(void) { if(cb.gpu_idle) cb.gpu_idle(); thd_sleep(60); page_clear(0); }      /* a finished picture is put on show at the next vertical blank */
static void close_page(void) {
    for(int i = 0; i < 300; i++) { cont_state_t s = pad_now(); if(!s.buttons && s.ltrig < 30 && s.rtrig < 30) break; pause16(); }
    skip = 1; t_frame = 0;
}

#define TOP_PAGES 5                                     /* without the codes, which come after the first page */
static void pages(int only) {                           /* only: after the benchmark; the test images then go on turning the pages */
    int page = 0, was = -1, frames = 0;
    const int mem = no_mem > 0;                         /* a page of its own behind the first one, only if there is something to tell */
    uint32_t old = ~0u;
    if(cur.place >= 0 && cur.name && sums[cur.place].ram) {
        int fr = free_ram(), v = pvr_mem_available();
        if(fr < sums[cur.place].ram) sums[cur.place].ram = fr;
        if(v < sums[cur.place].vram) sums[cur.place].vram = v;
    }
    qr_collect();
    open_page();
    for(;;) {
        int logs = 1;
        { int rows = 0; for(unsigned i = nlines > LINES ? nlines - LINES : 0; i < nlines; i++) rows += strlen(line_text[i % LINES]) > LOGCOLS ? 2 : 1; logs = (rows + LOGROWS - 1) / LOGROWS; if(!logs) logs = 1; }
        int all = page;                                 /* after a measuring run its page is the first one */
        if(m_state > 1) page--;
        const int count0 = TOP_PAGES + mem + qr_parts + logs, no = page, at_mem = mem && page == 1;
        int count = count0;
        if(mem && page > 1) page--;
        const int p0 = page > qr_parts ? page - qr_parts : 0;      /* p0 = the page without the codes */
        if(all != was) {
            page_clear(0); was = all;
            if(page < 0) m_page();
            else if(at_mem) { put(0, YELLOW, "MEMORY %d/%d  %s", no + 1, count0, build); page_memory(); put(17, GREY, "PHOTO PLEASE.  LEFT/RIGHT: PAGE  B: BACK"); }
            else if(page && !p0) page_qr(page - 1);
            else {
                put(0, YELLOW, "%s %d/%d  %s", p0 == 0 ? (benched ? "BENCHMARK" : "RESULT") : p0 < 4 ? "SLOWEST" : p0 == 4 ? "BOOT" : "LOG", no + 1, count, build);
                if(p0 == 0) page_result(); else if(p0 < 4) page_worst((p0 - 1) * 8); else if(p0 == 4) page_boot(); else log_rows(1, (p0 - TOP_PAGES) * LOGROWS, LOGROWS);
                put(17, GREY, page ? "PHOTO PLEASE.  LEFT/RIGHT: PAGE  B: BACK" : mem ? "PHOTO PLEASE.  RIGHT: MEMORY, QR CODES  B: BACK" : "PHOTO PLEASE.  RIGHT: QR CODES  B: BACK");
            }
        }
        page = all;
        if(m_state > 1) count++;
        pause16();
        cont_state_t s = pad_now();
        uint32_t p = s.buttons & ~old;
        old = s.buttons;
        if(has_opt('p') || has_opt('a')) { if(++frames % 200 == 0) p |= page == count - 1 && !only ? CONT_B : CONT_DPAD_RIGHT; }
        if(p & (CONT_DPAD_RIGHT | CONT_A)) page = (page + 1) % count;
        if(p & CONT_DPAD_LEFT) page = (page + count - 1) % count;
        if(p & (CONT_B | CONT_START)) break;
    }
    close_page();
}

/* controller, cards, vibration, cable, sound */
static const struct { uint32_t bit; const char *name; } BTN[] = { { CONT_A, "A" }, { CONT_B, "B" }, { CONT_X, "X" }, { CONT_Y, "Y" }, { CONT_START, "START" }, { CONT_DPAD_UP, "UP" }, { CONT_DPAD_DOWN, "DOWN" }, { CONT_DPAD_LEFT, "LEFT" }, { CONT_DPAD_RIGHT, "RIGHT" } };
static void names(char *o, size_t n, uint32_t b) {
    size_t k = 0;
    o[0] = 0;
    for(size_t i = 0; i < sizeof(BTN) / sizeof(*BTN); i++) if(b & BTN[i].bit && k < n) k += snprintf(o + k, n - k, "%s ", BTN[i].name);
}
static sfxhnd_t tone(int hz) {                          /* 0.4 s, 8 bit, 11025 Hz */
    enum { N = 4416 };
    int8_t *b = memalign(32, N);
    if(!b) return SFXHND_INVALID;
    for(int i = 0; i < N; i++) { float e = i < 200 ? i / 200.0f : i > N - 400 ? (N - i) / 400.0f : 1.0f; b[i] = (int8_t)(100.0f * e * sinf(6.283185f * hz * i / 11025.0f)); }
    sfxhnd_t h = snd_sfx_load_raw_buf((char *)b, N, 11025, 8, 1);
    free(b);
    return h;
}
static void hardware(void) {
    char list[64], s[64];
    uint32_t seen = 0, old = ~0u;
    int lo[2] = { 0 }, hi[2] = { 0 }, trig[2] = { 0 }, held = 0, frames = 0, nvib = 0;
    open_page();
    if(cb.mute) cb.mute(1);
    put(0, YELLOW, "HARDWARE CHECK  %s", build);
    put(1, WHITE, "CABLE %s  REGION %s  SOUND FREE %luK", cable(), region(), (unsigned long)snd_mem_available() >> 10);
    int row = 9;
    maple_device_t *vib = NULL;
    for(int p = 0; p < MAPLE_PORT_COUNT; p++) for(int u = 0; u < MAPLE_UNIT_COUNT; u++) {
        maple_device_t *d = maple_enum_dev(p, u);
        if(!d) continue;
        s[0] = 0;
        if(d->info.functions & MAPLE_FUNC_MEMCARD) { crash_watchdog(20); snprintf(s, sizeof(s), " %d BLOCKS FREE", vmufs_free_blocks(d)); }
        if(d->info.functions & MAPLE_FUNC_PURUPURU) { nvib++; if(!vib) vib = d; snprintf(s, sizeof(s), " VIBRATION"); }
        if(row < 15) put(row++, WHITE, "%c%d %.20s%s", 'A' + p, u, d->info.product_name, s);
    }
    if(!nvib) put(15, GREY, "NO VIBRATION UNIT");
    sfxhnd_t low = tone(440), high = tone(880);
    put(7, low == SFXHND_INVALID || high == SFXHND_INVALID ? RED : WHITE, "X: SOUND LEFT (LOW)   Y: SOUND RIGHT (HIGH)");
    put(8, WHITE, "A: VIBRATION%s", vib ? "" : " (NONE FOUND)");
    put(17, GREY, "TRY EVERYTHING, THEN PHOTO.  HOLD B: BACK");
    while(held < 60) {
        cont_state_t c = pad_now();
        uint32_t p = c.buttons & ~old;
        old = c.buttons; seen |= c.buttons;
        if(has_opt('h')) { ++frames; if(frames % 120 == 40) p |= CONT_X; if(frames % 120 == 80) p |= CONT_Y; if(frames > 700) break; }
        if(c.joyx < lo[0]) lo[0] = c.joyx;
        if(c.joyx > hi[0]) hi[0] = c.joyx;
        if(c.joyy < lo[1]) lo[1] = c.joyy;
        if(c.joyy > hi[1]) hi[1] = c.joyy;
        if(c.ltrig > trig[0]) trig[0] = c.ltrig;
        if(c.rtrig > trig[1]) trig[1] = c.rtrig;
        put(2, pad_dev() ? WHITE : RED, pad_dev() ? "STICK X%5d Y%5d  L%4d R%4d" : "NO CONTROLLER", c.joyx, c.joyy, c.ltrig, c.rtrig);
        put(3, WHITE, "SEEN X%5d..%d Y%5d..%d L%d R%d", lo[0], hi[0], lo[1], hi[1], trig[0], trig[1]);
        names(list, sizeof(list), c.buttons); put(4, YELLOW, "NOW  %s", list);
        names(list, sizeof(list), seen); put(5, WHITE, "SEEN %s", list);
        int ch = 0;
        if(p & CONT_X && low != SFXHND_INVALID) ch = snd_sfx_play(low, 220, 0);
        if(p & CONT_Y && high != SFXHND_INVALID) ch = snd_sfx_play(high, 220, 255);
        if(ch < 0) put(16, RED, "NO FREE SOUND CHANNEL"); else if(p & (CONT_X | CONT_Y)) put(16, WHITE, "SOUND %s SENT, CHANNEL %d", p & CONT_X ? "LEFT" : "RIGHT", ch);
        if(p & CONT_A && vib) purupuru_rumble_raw(vib, 0x11u | 7u << 12 | 40u << 16 | 1u << 24);
        held = c.buttons & CONT_B ? held + 1 : 0;
        pause16();
    }
    if(vib) purupuru_rumble_raw(vib, 0x10u);
    if(low != SFXHND_INVALID) snd_sfx_unload(low);
    if(high != SFXHND_INVALID) snd_sfx_unload(high);
    if(cb.mute) cb.mute(0);
    close_page();
}

/* ---------------------------------------------------------------- benchmark: 60 s of self-driving in each place, always the same car and route */
static int bench, leg;                                  /* 0 off, 1 asked for, 2 running */
static uint64_t leg_end;
int diag_jump;
int diag_bench_on(void) { return bench != 0; }

extern void ra_drop(int tags) __attribute__((weak));
static void disc_test(void) {
    enum { BIG = 128 * 1024, N = 24, SEEKS = 24 };
    file_t fd = fs_open("/cd/sa.pak", O_RDONLY);
    uint8_t *b = memalign(32, BIG);
    seq_speed = seek_ms = seek_max = 0;
    if(ra_drop) ra_drop(2 | 4);                         /* RA_CITY | RA_DRIVER of viewer/readahead.h: what is there already would be measured as very fast */
    if(fd != FILEHND_INVALID && b) {
        int size = fs_total(fd), ok = 1;
        fs_read(fd, b, 2048);                           /* the way there does not count */
        uint64_t t = now_us();
        for(int i = 0; i < N; i++) ok &= fs_read(fd, b, BIG) == BIG;
        if(ok) seq_speed = (int)(N * (BIG / 1024) * 1e6f / (float)(now_us() - t));
        uint32_t r = 12345, sum = 0;
        for(int i = 0; i < SEEKS; i++) {
            r = r * 1103515245u + 12345u;
            t = now_us();
            fs_seek(fd, (int)((r >> 8) % (uint32_t)(size / 2048 - 1)) * 2048, SEEK_SET); fs_read(fd, b, 2048);
            uint32_t us = (uint32_t)(now_us() - t);
            sum += us; if((int)us / 100 > seek_max) seek_max = us / 100;
        }
        seek_ms = sum / SEEKS / 100;
    }
    if(fd != FILEHND_INVALID) fs_close(fd);
    free(b);
    printf("DIAG disc %d KB/s, seek %d (max %d) x 0.1 ms\n", seq_speed, seek_ms, seek_max);
}
extern int cx_by_stage(int);
static int m_next(int *city, int *stage) {
    if(bench == 1) {
        bench = 2; m_now = -1; m_state = 1; m_t0 = now_us(); m_ram = m_vram = m_cards = m_blocks = m_packs = 0;
        memset(m_got, 0, sizeof(m_got)); memset(m_leg, 0, sizeof(m_leg)); memset(t_got, 0, sizeof(t_got)); memset(t_at, 0, sizeof(t_at)); m_vbuf = m_opb = 0; memset(m_over, 0, sizeof(m_over)); ov_switch(0);
        for(int p = 0; p < MAPLE_PORT_COUNT; p++) for(int u = 0; u < MAPLE_UNIT_COUNT; u++) {
            maple_device_t *d = maple_enum_dev(p, u);
            if(!d) continue;
            if(d->info.functions & MAPLE_FUNC_MEMCARD && !m_cards++) { crash_watchdog(20); m_blocks = vmufs_free_blocks(d); }
            if(d->info.functions & MAPLE_FUNC_PURUPURU && !m_packs++) { purupuru_rumble_raw(d, 0x11u | 7u << 12 | 40u << 16 | 1u << 24); thd_sleep(700); purupuru_rumble_raw(d, 0x10u); }
        }
        crash_watchdog(60); disc_test(); crash_watchdog(60); bus_test(); clock_test();
    }
    t_end();                                            /* also after the B button */
    m_now++; m_step = 0; m_spot = -1; diag_test = 1;
    if(m_state == 1 && (m_now >= M_LEGS || (m_now && now_us() - m_t0 > M_LAST * 1000000ull))) m_state = 3;
    if(m_state > 1) {
        if(m_state == 3 && !has_opt('x')) { crash_watchdog(60); cache_test(); crash_watchdog(60); }
        diag_test = bench = meas = 0; m_secs = (int)((now_us() - m_t0) / 1000000);
        for(int i = 0; i < M_SPOTS; i++) if(m_got[i].n) printf("MEAS spot %d cpu %d max %d gpu %d max %d late %d of %d\n", i, (int)(m_got[i].cpu / m_got[i].n), m_got[i].cpumax, (int)(m_got[i].gpu / m_got[i].n), m_got[i].gpumax, m_got[i].late, m_got[i].n);
        for(int i = 0; i < M_TRIES; i++) for(int v = 0; v < T_COUNT; v++) { const try_t *t = &t_got[i][v]; if(t->n) printf("MEAS try %d place %d way %d: %d pictures gpu %d errors %d %d %d %d %d %d false %d\n", i, t_at[i], v, t->n, t->gpu / t->n, t->err[0], t->err[1], t->err[2], t->err[3], t->err[4], t->err[5], t->gone); }
        for(int i = 0; i < M_OVERS; i++) printf("MEAS over spot %d by %d disc %d step %d\n", m_over[i].spot - 1, m_over[i].over, m_over[i].disc, m_over[i].step);
        printf("MEAS vertex buffer %d of %d, spare tile lists %d\n", m_vbuf, (int)(PVR_GET(PVR_TA_VERTBUF_END) - PVR_GET(PVR_TA_VERTBUF_START)), m_opb);
        m_collect();
        if(has_opt('x')) { fflush(stdout); for(int i = 0; ser_out != ser_in && i < 10000000; i++) drain(); exit(0); }      /* the model of tools/hw has what it needs */
        pages(1);
        return 0;
    }
    *city = M_LEG[m_now].city; *stage = M_LEG[m_now].stage < 0 ? -1 : cx_by_stage(M_LEG[m_now].stage);
    return 1;
}
int diag_bench_next(int *city, int *stage) {
    diag_jump = 0; leg_end = 0;
    if(meas) return m_next(city, stage);
    if(bench == 1) { bench = 2; leg = -1; benched = 1; memset(sums, 0, sizeof(sums)); nworst = 0; disc_test(); }
    if(++leg >= DIAG_PLACES) {
        for(int i = 0; i < DIAG_PLACES; i++) if(sums[i].secs) printf("DIAG result %s fps %d low %d slow %d of %d cpu %d wait %d gpu %d max %d us, verts %d load %d ms\n", place_name[i], (int)(sums[i].frames * 1e7f / sums[i].us), sums[i].lowfps, sums[i].slow, sums[i].frames,
            (int)((sums[i].us - sums[i].wait) / sums[i].frames), (int)(sums[i].wait / sums[i].frames), (int)(sums[i].gpu / sums[i].frames), sums[i].gpumax, sums[i].verts, sums[i].load_ms);
        bench = 0; pages(1);
        return 0;
    }
    *city = leg < 3 ? leg : 0; *stage = leg < 3 ? -1 : 0;
    printf("DIAG benchmark part %d\n", leg);
    return 1;
}

void diag_ready(const diag_calls_t *c) {
    cb = *c; t_ready = now_us();
    if(has_opt('b')) bench = 1;
    if(has_opt('m')) { bench = meas = 1; m_now = -1; }
    if(has_opt('o')) ov_switch(1);
#ifdef DIAG_TIMING                                      /* test: what the module itself and the serial port cost */
    static char b[601];
    memset(b, '.', 600);
    uint64_t t0 = now_us(); dbgio_scif.write_buffer((uint8_t *)b, 600, 1);
    uint64_t t1 = now_us(); log_write((uint8_t *)b, 600, 1); log_char(10);
    uint64_t t2 = now_us(); for(int i = 0; i < 1000; i++) { cont_state_t in = { 0 }; diag_pad(&in); }
    uint64_t t3 = now_us();
    diag_sec_t q = { .name = "?" };
    int was = ov_on; ov_on = 0;
    uint64_t t4a = now_us(); for(int i = 0; i < 1000; i++) { f.frames = 60; q.kmh = i; diag_second(&q); }
    uint64_t t4 = now_us(); ov_on = was;
    for(int i = 0; i < 100; i++) free_ram();
    uint64_t t5 = now_us(); ov_switch(1); for(int i = 0; i < 10; i++) { rec_t r = { .s = q, .fps = i * 1.7f, .cpu = i * 2.3f }; r.s.pos[0] = i * 777; r.s.verts = 1234 * i; ov_numbers(&r); ov_upload(); }
    printf("DIAG TIMING 600 letters: KallistiOS %d us, here %d us; frame %d ns, second %d ns, heap %d us, overlay text %d us\n", (int)(t1 - t0), (int)(t2 - t1), (int)(t3 - t2), (int)(t4 - t4a), (int)(t5 - t4) / 100, (int)(now_us() - t5) / 10);
    uint64_t t6 = now_us(); qr_make(b, qr_room(QR_VER), QR_VER);
    uint64_t t7 = now_us(); qr_show(b, qr_room(QR_VER), QR_VER, 5);
    printf("DIAG TIMING QR code %d us, with the drawing %d us\n", (int)(t7 - t6), (int)(now_us() - t7));
    ov_switch(0); nworst = 0; skip = 1; t_frame = 0;
#endif
}

int diag_driving;
void diag_pad(cont_state_t *in) {
    static uint32_t old;
    static uint64_t t_place;
    uint64_t t = now_us();
    played = diag_driving;
    uint32_t dpad = in->buttons & (CONT_DPAD_UP | CONT_DPAD_DOWN | CONT_DPAD_LEFT | CONT_DPAD_RIGHT), press = 0;
    if(has_opt('c') && t_ready) {                       /* test: a player presses the combinations */
        static uint64_t t0;
        if(!t0) t0 = t;
        int s = (int)((t - t0) / 500000);
        static int step;                                /* films do not ask the controller: at the next chance */
        if((step == 0 && s >= 10) || (step == 2 && s >= 24)) { in->ltrig = in->rtrig = 255; in->buttons |= step ? CONT_DPAD_RIGHT : CONT_DPAD_UP; dpad = in->buttons; step++; }
        else if(step == 1) step = 2;
    }
    count_frame(t);
    ov_upload();
    if(ov_on && t - t_sec > 1500000) {                  /* menus */
        diag_sec_t s = { .place = -1, .name = "MENU", .pvrerr = cur.pvrerr, .late = cur.late, .failed = cur.failed, .held = cur.held };
        memcpy(s.pvr, cur.pvr, sizeof(s.pvr));
        diag_second(&s);
    }
    /* driving: the cross steers, also with both pedals down. Only up and down belong to this file then */
    uint32_t mine = CONT_DPAD_UP | CONT_DPAD_DOWN | (diag_driving && !has_opt('c') ? 0 : CONT_DPAD_LEFT | CONT_DPAD_RIGHT);
    if(in->ltrig > 128 && in->rtrig > 128) { press = dpad & ~old & mine; in->buttons &= ~mine; }
    old = dpad;
    if(opt[0] && t_place && t - t_place > 7000000) {   /* test images: once */
        t_place = 0;
        if(has_opt('p')) press = CONT_DPAD_DOWN;
        if(has_opt('h')) press = CONT_DPAD_LEFT;
        for(char k = '1'; k <= '8'; k++) if(has_opt(k)) provoke(k);
    }
    else if(opt[0] && !t_place) { static int once; if(!once++) t_place = t; }
    if(bench == 2) {                                    /* nobody else drives; START = next part */
        static uint32_t was;
        if(!leg_end) { leg_end = t + (has_opt('s') ? 15 : 60) * 1000000ull; if(meas && cb.note) cb.note("MEASURING"); }
        if(t > leg_end || (in->buttons & ~was & CONT_START && !meas)) diag_jump = 1;
        if(meas && (in->buttons & CONT_B || (has_opt('q') && t - m_t0 > 40000000))) {      /* q: a test image */
            m_state = 2; diag_jump = 1; }
        was = in->buttons;
        memset(in, 0, sizeof(*in));
    }
    if(!press) return;
    if(press & CONT_DPAD_UP) { if(cb.gpu_idle) cb.gpu_idle(); ov_switch(!ov_on); }
    else if(press & CONT_DPAD_DOWN) pages(0);
    else if(press & CONT_DPAD_LEFT) hardware();
    else if(!bench) { bench = meas = 1; m_now = -1; diag_jump = 1; close_page(); }
    pads_drop();
    memset(in, 0, sizeof(*in));
}
