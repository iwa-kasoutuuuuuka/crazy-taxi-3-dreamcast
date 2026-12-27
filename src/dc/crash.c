#include <kos.h>
#include <assert.h>
#include <dc/biosfont.h>
#include <dc/syscalls.h>
#include <dc/vblank.h>
#include "crash.h"

#define TOP 0x8d000000u                         /* end of the 16 MB */
extern char _executable_start, _etext;

static uint8_t font[95][36];
static const char *volatile stage = "start", *volatile before = "-";
static jmp_buf *trap;
static kthread_t *trap_thd;
static char why[96];
static volatile int dog;
static int ready, shown;
static kthread_t *main_thd;
void (*crash_more)(int step, const irq_context_t *c);
void (*crash_words)(void);

void crash_stage(const char *name) { before = stage; stage = name; }
const char *crash_now(void) { return stage; }
void crash_watchdog(int seconds) { dog = seconds * 60; }
void crash_patience(int seconds) { if(dog && dog < seconds * 60) dog = seconds * 60; }
void crash_trap(jmp_buf *j) { trap = j; trap_thd = thd_get_current(); }
const char *crash_why(void) { return why; }

/* ---------------------------------------------------------------- picture */
static volatile uint16_t *front(void) { return (volatile uint16_t *)(0xa5000000u + (*(volatile uint32_t *)0xa05f8050u & 0x7ffffc)); }

void crash_clear(uint16_t color) {
    volatile uint32_t *p = (volatile uint32_t *)front();
    for(int i = 0; i < 640 * 480 / 2; i++) p[i] = (uint32_t)color << 16 | color;
}

void crash_box(int x, int y, int w, int h, uint16_t color) {
    volatile uint16_t *fb = front();
    for(int j = y < 0 ? 0 : y; j < y + h && j < 480; j++) for(int i = x < 0 ? 0 : x; i < x + w && i < 640; i++) fb[j * 640 + i] = color;
}
const uint8_t *crash_glyph(int c) { return font[c > 32 && c < 127 ? c - 32 : 0]; }

void crash_text(int x, int y, int scale, uint16_t color, const char *s) {
    volatile uint16_t *fb = front();
    for(; *s; s++, x += 12 * scale) {
        const uint8_t *g = font[*s > 32 && *s < 127 ? *s - 32 : 0];
        if(x < 0 || x + 12 * scale > 640) return;
        for(int r = 0; r < 24 * scale; r++) {
            int k = r / scale, b = k / 2 * 3, w = k & 1 ? (g[b + 1] & 15) << 8 | g[b + 2] : g[b] << 4 | g[b + 1] >> 4;
            if(y + r < 0 || y + r >= 480) continue;
            for(int c = 0; c < 12 * scale; c++) if(w >> (11 - c / scale) & 1) fb[(y + r) * 640 + x + c] = color;
        }
    }
}

/* ---------------------------------------------------------------- report */
static const char *cause(uint32_t c) {
    switch(c) {
        case EXC_DATA_ADDRESS_READ: return "BAD ADDRESS (READ)";
        case EXC_DATA_ADDRESS_WRITE: return "BAD ADDRESS (WRITE)";
        case EXC_ILLEGAL_INSTR: case EXC_SLOT_ILLEGAL_INSTR: return "ILLEGAL INSTRUCTION";
        case EXC_GENERAL_FPU: case EXC_SLOT_FPU: case EXC_FPU: return "FPU EXCEPTION";
        case EXC_DTLB_MISS_READ: case EXC_DTLB_MISS_WRITE: case EXC_DTLB_PV_READ: case EXC_DTLB_PV_WRITE: return "NO MEMORY THERE";
        case EXC_DOUBLE_FAULT: return "FAULT IN AN INTERRUPT";
        default: return "UNEXPECTED EXCEPTION";
    }
}

static int row, quiet;
static const char *first_title = "", *first_detail = "";              /* the first failure, for crash_tell() */
static irq_context_t first;
static int first_regs;
static uint32_t first_calls[8];
static void line(uint16_t color, const char *fmt, ...) {
    static char s[128];
    va_list a;
    va_start(a, fmt); vsnprintf(s, sizeof(s), fmt, a); va_end(a);
    if(!quiet) dbgio_printf("CRASH: %s\n", s);
    s[49] = 0;
    crash_text(26, 20 + 24 * row++, 1, color, s);
}

static void registers(const char *title, const char *detail, const irq_context_t *c) {
    const uint16_t W = 0xffff, Y = 0xffe0;
    {
        crash_clear(0x8000);
        row = 0;
        line(Y, "CT3DC STOPPED: %s", title);
        line(Y, "STAGE  %s", stage);
        line(W, "BEFORE %s", before);
        for(int i = 0; *detail && i < 2; i++) { size_t n = strlen(detail); line(W, "%.49s", detail); detail += n < 49 ? n : 49; }
        if(c) {
            line(Y, "PC %08lx  PR %08lx  SR %08lx", c->pc, c->pr, c->sr);
            for(int i = 0; i < 16; i += 4) line(W, "R%-2d %08lx %08lx %08lx %08lx", i, c->r[i], c->r[i + 1], c->r[i + 2], c->r[i + 3]);
            line(W, "GBR %08lx  FPSCR %08lx", c->gbr, c->fpscr);
        }
        /* return addresses left on the stack: words that point behind a call instruction */
        uint32_t found[8], n = 0, p = c ? c->r[15] & ~3u : (uint32_t)__builtin_frame_address(0);
        for(uint32_t e = p + 8192; p >= 0x8c010000u && p < e && p < TOP && n < 8; p += 4) {
            uint32_t v = *(uint32_t *)p;
            if((v & 1) || v < (uint32_t)&_executable_start + 4 || v > (uint32_t)&_etext) continue;
            uint16_t op = *(uint16_t *)(v - 4);
            if((op & 0xf0ff) == 0x400b || (op & 0xf000) == 0xb000 || (op & 0xf0ff) == 0x0003) found[n++] = v;
        }
        line(Y, "CALLED FROM (SOME MAY BE STALE)");
        while(n < 8) found[n++] = 0;
        if(!quiet) for(n = 0; n < 8; n++) first_calls[n] = found[n];        /* later rounds find what the pages left on the stack */
        line(W, "%08lx %08lx %08lx %08lx", found[0], found[1], found[2], found[3]);
        line(W, "%08lx %08lx %08lx %08lx", found[4], found[5], found[6], found[7]);
    }
}
/* interrupts are off here; never returns. A second failure on the way (other pages) goes back to the first one and stays there */
static void __noreturn show(const char *title, const char *detail, const irq_context_t *c) {
    irq_disable();
#ifdef CT3_FINAL
    (void)title; (void)detail; (void)c; (void)registers; (void)quiet; (void)first_title; (void)first_detail; (void)first_regs; (void)first;
    if(!shown++ && crash_words) crash_words();
#else
    if(!shown++) {
        first_title = title; first_detail = detail; first_regs = c != NULL;
        if(c) first = *c;
        if(crash_more) crash_more(0, c);
        do {
            registers(first_title, first_detail, first_regs ? &first : NULL);
            quiet = 1;
            if(crash_more) crash_more(1, c);
        } while(crash_more);
    }
    else if(quiet) registers(first_title, first_detail, first_regs ? &first : NULL);
#endif
    for(;;) ;
}
void crash_tell(void (*say)(const char *fmt, ...)) {
    const uint32_t *k = first_calls;
    say("WHY %.40s", first_title);
    if(*first_detail) say("INFO %.90s", first_detail);
    say("STAGE %.24s", stage); say("BEFORE %.24s", before);
    if(first_regs) say("PC %08lx PR %08lx SR %08lx", first.pc, first.pr, first.sr);
    say("CALLS %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx", k[0], k[1], k[2], k[3], k[4], k[5], k[6], k[7]);
    if(first_regs) for(int i = 0; i < 16; i += 8) { const uint32_t *r = &first.r[i]; say("R%d %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx", i, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]); }
}
void crash_stop(const char *title, const char *detail) { show(title, detail, irq_inside_int() ? irq_get_context() : NULL); }

static void resume(void) { jmp_buf *j = trap; trap = NULL; longjmp(*j, 1); }

static void on_exception(irq_t code, irq_context_t *c, void *data) {
    static char d[64];
    (void)data;
    snprintf(d, sizeof(d), "EVENT %03x  ADDRESS %08lx", (unsigned)code, *(volatile uint32_t *)0xff00000c);
    if(trap && code != EXC_DOUBLE_FAULT && thd_get_current() == trap_thd) {
        snprintf(why, sizeof(why), "%s PC %08lx", cause(code), c->pc);
        dbgio_printf("CRASH: caught in stage %s: %s, %s\n", stage, why, d);
        c->pc = (uint32_t)resume;
        return;
    }
    show(cause(code), d, c);
}

static void on_assert(const char *file, int ln, const char *expr, const char *msg, const char *func) {
    static char d[160];
    const char *f = strrchr(file, '/');
    snprintf(d, sizeof(d), "%s:%d %s() %s %s", f ? f + 1 : file, ln, func ? func : "?", expr, msg ? msg : "");
    if(trap && !irq_inside_int() && thd_get_current() == trap_thd) {
        snprintf(why, sizeof(why), "ASSERT %.80s", d);
        dbgio_printf("CRASH: caught in stage %s: %s\n", stage, d);
        resume();
    }
    show("ASSERT FAILED", d, irq_inside_int() ? irq_get_context() : NULL);
}

const char *crash_hint = "";
static __attribute__((noinline)) void hang(void) {      /* by itself: on_vblank has its place in the cache (places.ld) */
    static char waits[84];                              /* line() cuts after 49 letters: the hint has the second line */
    snprintf(waits, sizeof(waits), *crash_hint ? "%-49s%s" : "%s%s", "THE MAIN THREAD WAITS HERE:", crash_hint);
    if(main_thd && thd_get_current() != main_thd) show("NO PROGRESS (HANG)", waits, &main_thd->context);      /* it sleeps, the interrupted thread is only the idle one */
    show("NO PROGRESS (HANG)", crash_hint, irq_get_context());
}
static void on_vblank(uint32_t code, void *data) {
    (void)code; (void)data;
    if(dog && !--dog) hang();
}

void crash_init(void) {
    static const irq_t list[] = { EXC_DATA_ADDRESS_READ, EXC_DATA_ADDRESS_WRITE, EXC_ILLEGAL_INSTR, EXC_SLOT_ILLEGAL_INSTR, EXC_GENERAL_FPU, EXC_SLOT_FPU, EXC_FPU,
        EXC_DTLB_MISS_READ, EXC_DTLB_MISS_WRITE, EXC_DTLB_PV_READ, EXC_DTLB_PV_WRITE, EXC_INITIAL_PAGE_WRITE, EXC_DOUBLE_FAULT, EXC_UNHANDLED_EXC };
    if(ready++) return;
    main_thd = thd_get_current();
    while(syscall_font_lock()) thd_pass();                                       /* the font ROM shares a bus with the disc drive */
    for(int i = 1; i < 95; i++) memcpy(font[i], bfont_find_char(i + 32), 36);  /* slot 0 stays empty = space */
    syscall_font_unlock();
    for(size_t i = 0; i < sizeof(list) / sizeof(*list); i++) irq_set_handler(list[i], on_exception, NULL);
    assert_set_handler(on_assert);
    vblank_handler_add(on_vblank, NULL);
}
