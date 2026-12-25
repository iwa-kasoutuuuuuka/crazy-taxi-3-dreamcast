/* trace.c - measuring only, never in the game: build.sh puts trace_read and trace_open between gdrom.c and KallistiOS.
 * Prints every command that reaches the drive; tools/load/model.py turns the list into seconds.
 *   @R start_us sector count end_us thread    @S time_us stage    @O time_us file    @H time_us heap_used heap_top vram_free
 * DRIVE 1 = every command also takes as long as the assumed GD-ROM drive, 2 = GDEMU as it was assumed before it was measured (now the slow card), 3 = that at half the speed, 4 = GDEMU as measured on the
 * console (docs/CONSOLE13.md); LAG=n: every n-th command 1.5 s longer: the emulator itself knows no seeks and has one fixed time per command.
 * The numbers are the same as in model.py. Flycast itself needs 17 ms and more for every DMA command, 1.9 MB/s: with a DRIVE the data comes by PIO, which costs it nothing, and the time is made here.
 * A command begins when the BIOS is asked for the second time, by the waiting thread or in the picture interrupt (cdrom.c): with the processor taken that is later than the drive is ready. The end of a command comes as an interrupt, as on the console: who gets the processor then is up to KallistiOS */
#include <kos.h>
#include <dc/vblank.h>
#include <malloc.h>
#include <unistd.h>
#include <string.h>
#ifndef DRIVE
#define DRIVE 0
#endif
static uint64_t lost;                                   /* time spent on printing does not count: 87 us a character */
static unsigned now(void) { return (unsigned)(timer_us_gettime64() - lost); }
#define PRINT(...) do { uint64_t t_ = timer_us_gettime64(); printf(__VA_ARGS__); fflush(stdout); lost += timer_us_gettime64() - t_; } while(0)
#if DRIVE
static int head = -1;
static unsigned ready;                                  /* us until the drive has found the place; the rest is the transfer */
static unsigned cost(int s, int n) {
    float gap = (float)(s - head), t;
#if DRIVE == 1
    float r2 = 1.0f + 1.25f * (float)(s - 45150) / 504150.0f, rate = 1.2e6f * __builtin_sqrtf(r2 < 1 ? 1 : r2);
    if(head < 0) t = 0.4f;
    else if(gap >= 0 && gap <= 128) t = 0.002f + gap * 2048.0f / rate;          /* read over the gap */
    else { float d = gap < 0 ? -gap : gap; t = 0.2f + 0.2f * __builtin_sqrtf(d / 504150.0f); }
#else
#if DRIVE == 4                                          /* measured: 3459 KB/s, +1.8 ms the next one, +4.4 ms somewhere else (the 13th test, over all commands of the game) */
    float rate = 3459.0f * 1024.0f; t = gap == 0 ? 0.0018f : 0.0044f;
#elif DRIVE == 3                                          /* half the speed */
    float rate = 0.75e6f; t = gap == 0 ? 0.002f : 0.02f;
#else
    float rate = 1.5e6f; t = gap == 0 ? 0.001f : 0.01f;
#endif
#ifdef LAG                                              /* every LAG-th command needs 1.5 s more */
    static int k; if(++k % LAG == 0) { t += 1.5f; printf("LAG at %d\n", s); }
#endif
#endif
    ready = (unsigned)(t * 1e6f);
    return (unsigned)((float)n * 2048.0f / rate * 1e6f);
}
#endif
#if DRIVE
/* until the clock says so: TMU1 (nobody else uses it) wakes the thread as the interrupt of the DMA does in cdrom.c. thd_sleep would only look every 10 ms */
static semaphore_t due = SEM_INITIALIZER(0); static volatile uint64_t due_at; static volatile int due_on;
static void due_arm(void) { uint64_t t = timer_us_gettime64(); uint32_t us = due_at > t ? (uint32_t)(due_at - t) : 0; if(us > 500000) us = 500000; if(us < 20) us = 20; timer_prime(TMU1, 1000000 / us + 1, true); timer_start(TMU1); }
static void due_irq(irq_t c, irq_context_t *x, void *d) {
    (void)c; (void)x; (void)d; timer_stop(TMU1); timer_clear(TMU1);
    if(timer_us_gettime64() + 20 < due_at) due_arm(); else if(due_on) { due_on = 0; sem_signal(&due); thd_schedule(1, 0); }
}
static volatile uint64_t found_at, begun_at;
static void due_vbl(uint32_t e, void *d) { uint64_t t = timer_us_gettime64(); (void)e; (void)d; if(!begun_at && t >= found_at) begun_at = t; if(due_on && t > due_at + 1000) { due_on = 0; sem_signal(&due); } }      /* the alarm is lost when the main thread sets up the sound meanwhile (fast start): timer_spin_sleep of KallistiOS takes TMU1 */
static void wait_found(uint64_t t) {
    static int set; if(!set) { set = 1; irq_set_handler(EXC_TMU1_TUNI1, due_irq, NULL); vblank_handler_add(due_vbl, NULL); }
    found_at = t; begun_at = 0;
    void ra_slow(void) __attribute__((weak));
    while(!begun_at) { if(ra_slow && timer_us_gettime64() + ready > t + 8000) ra_slow(); thd_pass(); int o = irq_disable(); uint64_t x = timer_us_gettime64(); if(!begun_at && x >= t) begun_at = x; irq_restore(o); }
}
static void wait_until(uint64_t t) {
    if(t <= timer_us_gettime64() + 20) return;
    due_at = t; due_on = 1; due_arm(); sem_wait(&due);
}
#endif
int __real_cdrom_read_sectors_ex(void *b, int s, int n, int mode); int trace_read(void *b, int s, int n, int mode);
#ifdef LID      /* LID=1: the lid is open for 3 s, 0.7 s after the beginning of the logo, the menu, a loading, and 6 s into a drive. disc.c and gdrom.c see it */
#include <dc/cdrom.h>
static volatile uint64_t lid_from, lid_to;
static int lid(void) { uint64_t t = timer_us_gettime64(); return t >= lid_from && t < lid_to; }
static void lid_plan(const char *s) {
    static const char *const at[4] = { "movie", "menu", "car", "drive" }; static int done;
    for(int i = 0; i < 4; i++) if(!strcmp(s, at[i]) && !(done >> i & 1) && timer_us_gettime64() > lid_to) { done |= 1 << i; lid_from = timer_us_gettime64() + (i == 3 ? 6000000 : 700000); lid_to = lid_from + 3000000; printf("LID opens in %s\n", s); }
}
int __real_cdrom_get_status(int *s, int *t); int lid_get_status(int *s, int *t);
int lid_get_status(int *s, int *t) { int r = __real_cdrom_get_status(s, t); if(lid() && s) *s = CD_STATUS_OPEN; return r; }
int __real_cdrom_reinit(void); int lid_reinit(void);
int lid_reinit(void) { return lid() ? ERR_NO_DISC : __real_cdrom_reinit(); }
int lid_read_sectors_ex(void *b, int s, int n, int mode);
int lid_read_sectors_ex(void *b, int s, int n, int mode) { return lid() ? ERR_NO_DISC : __real_cdrom_read_sectors_ex(b, s, n, mode); }
#endif
#ifdef CT3_FAULT
void fault_look(const void *buf, int sector, int r), fault_stage(const char *s);
#endif
int trace_read(void *b, int s, int n, int mode) {
    unsigned t = now();
#ifdef LID
    if(lid()) { PRINT("LID read refused, thread %d\n", (int)thd_get_id(thd_get_current())); return ERR_NO_DISC; }
#endif
#if DRIVE
    static mutex_t one = MUTEX_INITIALIZER;
    mutex_lock(&one);
    uint64_t begin = timer_us_gettime64();
    unsigned c = cost(s, n);
#ifdef CT3_FAULT                                        /* the failures are those of a DMA */
    int r = __real_cdrom_read_sectors_ex(b, s, n, mode);
#else
    int r = __real_cdrom_read_sectors_ex(b, s, n, CDROM_READ_PIO);
#endif
    if(r == ERR_OK && mode == CDROM_READ_DMA) dcache_purge_range((uintptr_t)b, (size_t)n * 2048);
    wait_found(begin + ready); wait_until(begun_at + c); head = s + n;
    mutex_unlock(&one);
#else
    int r = __real_cdrom_read_sectors_ex(b, s, n, mode);
#endif
#ifdef CT3_FAULT
    fault_look(b, s, r);
#endif
    PRINT("@R %u %d %d %u %d\n", t, s, n, now(), (int)thd_get_id(thd_get_current()));
    return r;
}
/* streaming: distance to the nearest chunk that is not there (viewer.c stream(), put in by build.sh) and the least music in the buffers, per second */
#include "sound.h"
void trace_near(float d, float ahead); static float near_all = 1e9f, near_front = 1e9f; static int music = 99999;
void trace_near(float d, float ahead) { if(d < near_all) near_all = d; if(ahead > 0 && d < near_front) near_front = d; }
void trace_cut(int end);            /* time a cut of a replay takes */
void trace_cut(int end) { static unsigned t; if(!end) t = now(); else PRINT("@C %u %u\n", t, now() - t); }
static void second(void) {
    static unsigned t; int m = sound_ms();
    if(m < music) music = m;
    if(now() - t < 1000000) return;
    t = now(); PRINT("@N %u %d %d %d\n", t, (int)near_front, (int)near_all, music); near_all = near_front = 1e9f; music = 99999;
}
#ifdef VOICE
static void *voices(void *p) {      /* a line of speech about every 2 s from somewhere in a big file */
    static uint8_t b[16384] __attribute__((aligned(32))); unsigned r = 1;
    (void)p; thd_sleep(3000);
    file_t f = fs_open("/cd/pass.vox", O_RDONLY);
    for(;;) { r = r * 1664525u + 1013904223u; thd_sleep(1000 + (r >> 16) % 2000); uint64_t t = timer_us_gettime64(); fs_seek(f, 65536 + ((r >> 8) % 11000) * 2048, SEEK_SET); fs_read(f, b, 14336); PRINT("@V %u %u\n", now(), (unsigned)(timer_us_gettime64() - t)); }
}
#endif
void __real_crash_stage(const char *s); void __wrap_crash_stage(const char *s);
void __wrap_crash_stage(const char *s) {
    static const char *last; static unsigned t0;
#ifdef LID
    lid_plan(s);
#endif
#ifdef CT3_FAULT
    fault_stage(s);
#endif
    if(!strcmp(s, "stream")) {
        second();
#ifdef VOICE
        static int v; if(!v++) thd_create(true, voices, NULL);
#endif
    }
    int play = !strcmp(s, "drive") || !strcmp(s, "stream") || !strcmp(s, "draw");
    if((!play || !last || strcmp(last, "play")) && (!last || strcmp(last, s))) PRINT("@S %u %s\n", now(), play ? "play" : s);
    if(!play || !last || strcmp(last, "play") || now() - t0 > 5000000) { struct mallinfo m = mallinfo(); t0 = now(); PRINT("@H %u %u %lu %lu\n", t0, (unsigned)m.uordblks, (unsigned long)sbrk(0) - 0x8c000000u, (unsigned long)pvr_mem_available()); }
    last = play ? "play" : s;
    __real_crash_stage(s);
}
file_t __real_fs_open(const char *fn, int mode); file_t trace_open(const char *fn, int mode);
file_t trace_open(const char *fn, int mode) { PRINT("@O %u %s\n", now(), fn); return __real_fs_open(fn, mode); }
