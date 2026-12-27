/* final.c - in the finished version (make FINAL=1) in place of diag.c and qr.c: nothing to measure, no pages, no numbers. What stays is what the game itself needs from there (docs/FINAL.md):
 * memory that is given back when an allocation fails, a serial port that nobody waits for, and a few plain words when the program cannot go on */
#include <kos.h>
#include <errno.h>
#include <string.h>
#include <dc/flashrom.h>
#include <kos/dbgio.h>
#include "crash.h"
#include "diag.h"
#include "ja.h"
#include "final_text.h"

/* tools/setup/build_viewer.sh keeps the program under this name */
static const char build[] = __DATE__ " " __TIME__;

/* ---------------------------------------------------------------- printf: KallistiOS would wait for the serial port, 87 us for a letter, with or without a cable */
static int yes(void) { return 1; }
static int zero(void) { return 0; }
static int zero1(int m) { (void)m; return 0; }
static int none(void) { errno = EAGAIN; return -1; }
static int none2(uint8_t *d, int n) { (void)d; (void)n; errno = EAGAIN; return -1; }
static int put1(int c) { (void)c; return 1; }
static int put2(const uint8_t *s, int n, int xlat) { (void)s; (void)xlat; return n; }
static dbgio_handler_t no_dev = { build, yes, zero, zero, zero1, none, put1, zero, put2, none2 };

static void early(void) {                               /* before main(), before the variables are cleared: black instead of what the start program left on show */
    dbgio_handlers[2] = &no_dev;                        /* instead of "scif" */
    volatile uint32_t *p = (volatile uint32_t *)(0xa5000000u + (PVR_GET(PVR_FB_ADDR) & 0x7ffffc));
    static const int words[4] = { 320 * 480, 320 * 480, 480 * 480, 640 * 480 };                 /* 16, 16, 24, 32 bits */
    for(int i = 0, n = words[PVR_GET(PVR_FB_CFG_1) >> 2 & 3]; i < n; i++) p[i] = 0;
}
KOS_INIT_EARLY(early);

/* ---------------------------------------------------------------- memory, as in diag.c */
extern int ra_give(size_t need) __attribute__((weak));       /* viewer/readahead.c: what was read ahead makes room for what is needed now */
extern int city_give(void) __attribute__((weak));     /* viewer.c: only while a round is loaded, a part of the city that is already there */
#define AGAIN(p, n, call) do { while(!p && ra_give && ra_give(n)) p = call; while(!p && city_give && city_give()) { p = call; while(!p && ra_give && ra_give(n)) p = call; } } while(0)
void *__real_malloc(size_t n);             void *__wrap_malloc(size_t n);
void *__real_calloc(size_t n, size_t m);   void *__wrap_calloc(size_t n, size_t m);
void *__real_memalign(size_t a, size_t n); void *__wrap_memalign(size_t a, size_t n);
void *__wrap_malloc(size_t n)             { void *p = __real_malloc(n);      if(n) AGAIN(p, n, __real_malloc(n)); return p; }
void *__wrap_calloc(size_t n, size_t m)   { void *p = __real_calloc(n, m);   if(n && m) AGAIN(p, n * m, __real_calloc(n, m)); return p; }
void *__wrap_memalign(size_t a, size_t n) { void *p = __real_memalign(a, n); if(n) AGAIN(p, n, __real_memalign(a, n)); return p; }

/* ---------------------------------------------------------------- the end: KallistiOS would reboot or go back to the console's menu, crash.c calls this instead of its numbers. Interrupts are off */
static int japanese;
static void words(void) {
    volatile uint16_t *fb = (volatile uint16_t *)(0xa5000000u + (PVR_GET(PVR_FB_ADDR) & 0x7ffffc));
    crash_clear(0);
    for(int k = 0; k < 3; k++) {
        const int i = k + (japanese ? 0 : 3), w = F_PIC[i].w, x0 = (640 - w) / 2, y0 = 180 + 40 * k + (k == 2 ? 24 : 0);
        for(int y = 0; y < F_ROW; y++) for(int x = 0; x < w; x++) if(F_BITS[F_PIC[i].at + y * (w >> 3) + (x >> 3)] >> (7 - (x & 7)) & 1) fb[(y0 + y) * 640 + x0 + x] = 0xffff;
    }
}
void __wrap_arch_panic(const char *msg) __noreturn;
void __wrap_arch_abort(void) __noreturn;
void __wrap_arch_exit_handler(int code) __noreturn;
void __wrap_arch_panic(const char *msg) { crash_stop("KERNEL PANIC", msg); }
void __wrap_arch_abort(void) { crash_stop("ABORT", ""); }
void __wrap_arch_exit_handler(int code) { (void)code; crash_stop("PROGRAM ENDED", ""); }

/* ---------------------------------------------------------------- start */
static int steps;
void diag_boot(const char *step) {                      /* the picture on show stays black until the first one of the game */
    crash_watchdog(60);
    if(step && ++steps < 4) crash_clear(0);
}
extern void ra_init(void) __attribute__((weak));       /* viewer/readahead.c: before the first file, so that the file system mounts the disc out of RAM */
void diag_start(void) {
    crash_init(); crash_words = words;
    japanese = ja_on();                                 /* before there is a disc thread; ja_on() keeps the language */
    diag_boot("DISC");
    if(ra_init) ra_init();
    char b[16];
    file_t fd = fs_open("/cd/start.txt", O_RDONLY);     /* the first file: the disc is mounted here, in the main thread */
    if(fd != FILEHND_INVALID) { fs_read(fd, b, sizeof(b)); fs_close(fd); }
}
