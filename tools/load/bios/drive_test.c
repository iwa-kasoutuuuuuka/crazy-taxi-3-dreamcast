/* drive_test.c - below cdrom_*: KallistiOS's own hardware/cdrom.c with gdrom.c and disc.c in front of a model of the BIOS and the drive. test.sh builds and starts it.
 * The model tells a final state once and then "no such command", as the BIOS and Flycast (gdrom_hle.cpp, GDROM_GET_CMD_STAT) do. An interrupt can come between any two calls.
 * Every fault at every millisecond of a command, DMA and PIO, main thread and another one: the reader has to get ERR_OK and the right data, and nothing may hang.
 * Then "again and again": random reads, a place (or all of the disc, or only long commands over it) fails for a random time, before the transfer begins or in it. Right data, nothing written beside the buffer,
 * how much longer than the fault the reader waited, and whether KallistiOS's signal for the end of a DMA is left over (then every later read asks in a loop instead of sleeping) */
#include <kos.h>
#include <setjmp.h>
#include <unistd.h>
#include <sys/wait.h>
#include "disc.h"
#define SECT 8
enum { GOOD, MEDIUM, CHANGED, LID, NEVER, NEVER2, NO_IRQ, SLOW, INIT_NEVER, INIT_NEVER2, EARLY, EARLY2, FAULTS };       /* 2: does not end when broken off, only after a reset */
static const char *const name[FAULTS] = { "good", "read error", "disc changed", "lid open for 3 s", "no answer", "no answer, breaking off does not help", "end without its interrupt", "12 s for a good read", "INIT without end", "INIT without end, breaking off does not help", "INIT without end before main()", "the same, breaking off does not help" };
static int fault, at_ms, armed_, inint, irq_off, early;
static uint64_t ms, lid_to;
static jmp_buf out;
static kthread_t th[2] = { { 1 }, { 2 } }; kthread_t *thd_current = &th[0];
static void (*vb)(uint32_t, void *); static asic_evt_handler dma_irq;
void drive_test_hook(void); int drive_test_left(void);
static struct { int on, sec, all, from_len, phase, err; uint64_t t0, len; int began, fails; } sp;       /* the place that fails */
/* ---- the drive */
static struct { int cmd, st, live, sent; uint32_t id, next; int32_t err; uint64_t t0; int sec, num; uint8_t *to; int bad, dead; } q = { .next = 2 };
static uint8_t byte(int sec, int i) { return (uint8_t)(sec * 31 + i * 7 + (i >> 8)); }
static void copy(int from, int to) { for(int s = from; s < to; s++) for(int i = 0; i < 2048; i++) q.to[s * 2048 + i] = byte(q.sec + s, i); }
static int open_(void) { return ms < lid_to; }
static int hits(void) { return sp.on && (sp.all || (q.sec <= sp.sec && sp.sec < q.sec + q.num)) && q.num >= sp.from_len && (!sp.began || ms - sp.t0 < sp.len); }
static void run(void) {
    if(q.st != PROCESSING) return;
    int rd = q.cmd == CMD_DMAREAD || q.cmd == CMD_PIOREAD, t = (int)(ms - q.t0), n = rd ? sp.on ? 3 + q.num * 65 / 100 : 2 + q.num * 4 : 5;
    int hit = armed_ && (fault >= INIT_NEVER ? q.cmd == CMD_INIT : rd);
    if(open_()) { if(t >= 2) { q.st = FAILED; q.err = 2; } return; }
    if(q.bad == 6) { if(t >= 2) { q.st = FAILED; q.err = 6; q.bad = 0; } return; }
    if(hit && t >= at_ms && fault != GOOD && fault != NO_IRQ && fault != SLOW) {
        if(q.live) return;                              /* hangs */
        if(rd) copy(0, at_ms * q.num / n);
        armed_ = 0;
        if(fault == MEDIUM || fault == CHANGED) { q.st = FAILED; q.err = fault == MEDIUM ? 3 : 6; }
        else if(fault == LID) { lid_to = ms + 3000; q.st = FAILED; q.err = 2; q.bad = 6; }
        else { q.live = fault == NEVER || fault == INIT_NEVER || fault == EARLY ? 1 : 2; armed_ = 1; }
        return;
    }
    if(rd && q.dead && t >= sp.phase) { if(sp.phase > 3) copy(0, sp.phase >= n ? q.num - 1 : (sp.phase - 3) * q.num / n); q.st = FAILED; q.err = sp.err; sp.fails++; return; }
    if(hit && fault == SLOW) n = 12000;
    if(t < n) return;
    if(rd) copy(0, q.num);
    q.st = COMPLETED;
    if(q.cmd == CMD_DMAREAD && !(hit && fault == NO_IRQ) && dma_irq) { int i = inint; inint = 1; dma_irq(0, NULL); inint = i; }
}
/* ---- time and interrupts */
static void tick(void) {
    ms++;
    if(ms % 16 == 0 && vb && !inint && !early) { inint = 1; vb(0, NULL); inint = 0; }
    if(ms > 200000) longjmp(out, 1);
}
static void between(void) { if(!inint && !irq_off) tick(); }
uint64_t timer_ms_gettime64(void) { return early && ms >= 1000 ? 1000 + ms % 1000 : ms; }       /* no interrupt: the second overflow is not counted any more */
int irq_inside_int(void) { return inint; }
int irq_disable(void) { int o = irq_off; irq_off = 1; return o; }
void irq_restore(int o) { irq_off = o; }
void thd_pass(void) { tick(); }
void thd_sleep(int n) { while(n--) tick(); }
int mutex_lock(mutex_t *m) { while(m->count) tick(); m->count = 1; return 0; }
int mutex_unlock(mutex_t *m) { m->count = 0; return 0; }
int mutex_lock_irqsafe(mutex_t *m) { if(inint && m->count) return -1; return mutex_lock(m); }
int mutex_unlock_as_thread(mutex_t *m, kthread_t *t) { (void)t; return mutex_unlock(m); }
int sem_wait(semaphore_t *s) { while(!s->count) tick(); s->count--; return 0; }
int sem_signal(semaphore_t *s) { s->count++; return 0; }
asic_evt_handler_entry_t asic_evt_set_handler(int e, asic_evt_handler h, void *d) { (void)d; if(e == ASIC_EVT_GD_DMA) dma_irq = h; return (asic_evt_handler_entry_t){ 0 }; }
int vblank_handler_add(void (*f)(uint32_t, void *), void *d) { (void)d; vb = f; return 1; }
/* ---- the BIOS */
uint32_t syscall_gdrom_send_command(uint32_t c, void *p) {
    between();
    if(q.st != NO_ACTIVE) return 0;
    q.cmd = (int)c; q.st = PROCESSING; q.err = 0; q.live = 0; q.t0 = ms; q.id = q.next++; q.sent++;
    if(c == CMD_DMAREAD || c == CMD_PIOREAD) { struct { int sec, num; void *to; int t; } *r = p; q.sec = r->sec; q.num = r->num; q.to = r->to; if((q.dead = hits()) && !sp.began) { sp.began = 1; sp.t0 = ms; } if(q.num < 1 || q.num > 128 || (c == CMD_DMAREAD && (uintptr_t)q.to & 31)) { printf("BAD ARGUMENTS %d sectors to %p\n", q.num, (void *)q.to); longjmp(out, 3); } }
    if(c == CMD_GETTOC2) { struct { int area; CDROM_TOC *t; } *r = p; memset(r->t, 0, sizeof(*r->t)); r->t->first = 3 << 16; r->t->last = 3 << 16; r->t->entry[2] = 4u << 28 | 45150; }
    return q.id;
}
void syscall_gdrom_exec_server(void) { between(); run(); }
int syscall_gdrom_check_command(uint32_t id, int32_t *s) {
    memset(s, 0, 16);
    int r = q.st;
    if(id != q.id || r == NO_ACTIVE) { between(); return NO_ACTIVE; }
    if(sp.on && r == PROCESSING && ms - q.t0 < 2) { between(); return BUSY; }           /* the drive looks for the place */
    if(r == FAILED) s[0] = q.err;
    if(r == FAILED || r == COMPLETED) q.st = NO_ACTIVE;                         /* told once */
    between();
    return r;
}
int syscall_gdrom_abort_command(uint32_t id) { between(); if(id == q.id && q.st == PROCESSING && q.live < 2) { if(q.live) armed_ = 0; q.st = NO_ACTIVE; } return 0; }
void syscall_gdrom_reset(void) { if(q.live) armed_ = 0; q.st = NO_ACTIVE; q.live = 0; }
void syscall_gdrom_init(void) { q.next = 2; q.id = 0; }                         /* the same numbers again */
int syscall_gdrom_check_drive(uint32_t *s) { s[0] = open_() ? CD_STATUS_OPEN : CD_STATUS_PAUSED; s[1] = CD_GDROM; return 0; }
int syscall_gdrom_sector_mode(uint32_t *s) { (void)s; return 0; }
int syscall_gdrom_dma_transfer(uint32_t a, const int32_t *b) { (void)a; (void)b; return -1; }
int syscall_gdrom_pio_transfer(uint32_t a, const int32_t *b) { (void)a; (void)b; return -1; }
int syscall_gdrom_dma_check(uint32_t a, size_t *b) { (void)a; (void)b; return -1; }
int syscall_gdrom_pio_check(uint32_t a, size_t *b) { (void)a; (void)b; return -1; }
void syscall_gdrom_dma_callback(uintptr_t a, void *b) { (void)a; (void)b; }
void syscall_gdrom_pio_callback(uintptr_t a, void *b) { (void)a; (void)b; }
/* ---- the rest of the game */
int ra_drive(void *buf, int sector, int n, int mode);
void ra_slow(void); void ra_slow(void) { }
void crash_watchdog(int s) { (void)s; }
void crash_patience(int s) { (void)s; }
void crash_stage(const char *s) { (void)s; }
const char *crash_hint;
void diag_disc(int s, int n, uint32_t us, int e) { (void)s; (void)n; (void)us; (void)e; }
file_t diag_opened(const char *fn, file_t f) { (void)fn; return f; }
file_t fs_open(const char *fn, int mode) { (void)fn; (void)mode; return -1; }
ssize_t fs_read(file_t f, void *b, size_t n) { (void)f; (void)b; (void)n; return -1; }
static void show(const char *s) { (void)s; tick(); }
static void leave(void) { longjmp(out, 2); }
static void iso_vblank(void) { int s, t; cdrom_get_status(&s, &t); }            /* as fs_iso9660.c */
static void (*cd_vb)(uint32_t, void *);
static void both(uint32_t e, void *d) { cd_vb(e, d); if(ms % 256 == 0) iso_vblank(); }

extern void boot_begin(void) __attribute__((weak));     /* the fast start: a limit of 5 s until the first fault */
typedef struct { int good, ms, sent, r, j, wrong; } result;
static result one_case(int f, int mode, int who, int a, int fast) {
    static uint8_t buf[SECT * 2048] __attribute__((aligned(32)));
    static volatile int r = -9, good = 1, wrong, j;
    static uint64_t t0;
    drive_test_hook(); cd_vb = vb; vb = both;
    disc_init(show, leave);
    if(fast) boot_begin();
    if(f < EARLY) cdrom_exec_cmd_timed(CMD_INIT, NULL, 10000);      /* the good one before main() */
    fault = f; at_ms = a; ms += (uint64_t)a * 5; armed_ = 1; q.sent = 0; t0 = ms;
    if(!(j = setjmp(out))) {
        early = f >= EARLY;
        if(early) cdrom_exec_cmd_timed(CMD_INIT, NULL, 10000); else if(f >= INIT_NEVER) cdrom_reinit();
        early = 0;
        for(int twice = 0; twice < 2; twice++) {        /* the read after it has to be right, too */
            memset(buf, 0xee, sizeof(buf)); thd_current = &th[who]; r = -9;
            /* the others ask again; the main thread waits for the disc */
            for(int k = 0; k < 40; k++) { r = ra_drive(buf, 45016, SECT, mode ? CDROM_READ_DMA : CDROM_READ_PIO); if(r == ERR_OK || !who) break; thd_sleep(200); if(disc_lost()) { thd_current = &th[0]; disc_wait(); thd_current = &th[1]; } }
            for(int s = 0; s < SECT; s++) for(int i = 0; i < 2048; i++) wrong += buf[s * 2048 + i] != byte(45016 + s, i);
            if(r != ERR_OK || wrong || (f == SLOW && q.sent != 1 + twice + fast)) good = 0;
        }
    } else good = 0;
    early = 0;
    return (result){ good, (int)(ms - t0), q.sent, r, j, wrong };
}
static int again_and_again(void) {
    static uint8_t mem[(128 + 2) * 2048] __attribute__((aligned(32)));
    static volatile int bad, left, runs; static volatile int over, over_n; static uint64_t t0;
    static const char *const what[3] = { "a place fails", "every read fails", "only long commands over a place fail" };
    static int sum; srand(20);
    drive_test_hook(); cd_vb = vb; vb = both; disc_init(show, leave);
    for(int kind = 0; kind < 3; kind++) {
        bad = left = runs = over = over_n = 0;
        for(int k = 0; k < 4000; k++) {
            const int n = kind == 2 ? 17 + rand() % 96 : 1 + rand() % 112, s = 45300 + rand() % 500000, who = rand() % 2, at = (1 + rand() % 60) * 32, pio = rand() % 8 == 0; uint8_t *const b = mem + at;
            sp = (__typeof__(sp)){ .on = 1, .sec = s + rand() % n, .all = kind == 1, .from_len = kind == 2 ? 17 : 1, .phase = rand() % 2 ? rand() % 3 : 3 + rand() % (n * 65 / 100 + 1), .err = rand() % 6 ? 3 : 6, .len = kind == 2 ? 1u << 30 : (uint64_t)(rand() % 640) };
            ms = 0; lid_to = 0; memset(mem, 0xee, sizeof(mem)); thd_current = &th[who]; t0 = ms; runs++;
            if(setjmp(out)) { bad++; printf("AGAIN: never came back\n"); return sum + 1; }
            const int r = ra_drive(b, s, n, pio ? CDROM_READ_PIO : CDROM_READ_DMA), took = (int)(ms - t0) - (3 + n * 65 / 100) - (kind == 2 ? 0 : (int)sp.len);
            int w = r != ERR_OK; for(int i = 0; i < n && !w; i++) for(int j = 0; j < 2048; j++) if(b[i * 2048 + j] != byte(s + i, j)) { w = 2; break; }
            for(uint8_t *p = mem; p < mem + sizeof(mem); p++) if((p < b || p >= b + n * 2048) && *p != 0xee) { w = 3; break; }
            if(w) { bad++; if(bad < 4) printf("AGAIN %s: result %d, wrong %d, %d sectors, fault of %d ms, %d failures\n", what[kind], r, w, n, (int)sp.len, sp.fails); }
            else { if(took > over) over = took; over_n += took; }
            for(int i = 0; i < 40; i++) tick();         /* two pictures */
            left += drive_test_left();
        }
        fprintf(stderr, "%-38s %4d of %4d wrong; waited longer than the fault: %d ms at most, %d on the average; signal left over %d times\n", what[kind], bad, runs, over, runs > bad ? over_n / (runs - bad) : 0, left);
        sum += bad + left;
    }
    sp.on = 0; return sum;
}
int main(int argc, char **argv) {
    int sum = 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    if(freopen("drive_log.txt", "w", stdout) == NULL) return 3;
    for(int fast = 0; fast < (boot_begin ? 2 : 1); fast++) for(int f = 0; f < FAULTS; f++) {
        int bad = 0, runs = 0, longest = 0;
        for(int mode = 0; mode < (f >= INIT_NEVER ? 1 : 2); mode++) for(int who = 0; who < (f >= INIT_NEVER ? 1 : 2); who++) for(int a = 0; a <= 36; a++) {
            result x = { 0 }; int p[2], st = 0;
            if(pipe(p)) return 3;
            pid_t c = fork();                           /* each case with fresh variables */
            if(!c) { x = one_case(f, mode, who, a, fast); if(write(p[1], &x, sizeof(x)) != sizeof(x)) _exit(4); _exit(0); }
            close(p[1]); ssize_t n = read(p[0], &x, sizeof(x)); close(p[0]); waitpid(c, &st, 0);
            if(n != sizeof(x) || st) x.good = 0;
            runs++; bad += !x.good; if(x.ms > longest) longest = x.ms;
            if(!x.good) printf("BAD %s%s, %s, thread %d, at %d ms: %sresult %d, %d wrong bytes, %d commands, %d ms, exit %d\n", fast ? "fast start: " : "", name[f], mode ? "DMA" : "PIO", who, a, x.j ? "never came back, " : "", x.r, x.wrong, x.sent, x.ms, st);
        }
        fprintf(stderr, "%s%-46s %3d of %3d wrong, longest %d ms\n", fast ? "fast start: " : "", name[f], bad, runs, longest); sum += bad;
    }
    { int p; pid_t c = fork(); if(!c) { int e = again_and_again() != 0; fflush(stdout); _exit(e); } waitpid(c, &p, 0); sum += p != 0; }
    return sum && (argc < 2 || strcmp(argv[1], "show")) ? 1 : 0;
}
