/* KallistiOS mounts the low-density area of a GD-ROM (35 MB, 80 MB with 2048-byte tracks at most). Our images keep everything in
 * track 3 like the original discs: the linker sends the file system's cdrom_read_toc here (-Wl,--wrap=cdrom_read_toc). */
#include <kos.h>
#include <dc/cdrom.h>
#include <dc/syscalls.h>
#include "crash.h"
#include "diag.h"
#include "disc.h"
#include "readahead.h"
int __real_cdrom_read_toc(CDROM_TOC *t, bool high);
int __wrap_cdrom_read_toc(CDROM_TOC *t, bool high);
static CDROM_TOC toc0; static int toc_there;             /* the file system and disc.c ask for the same one again: nothing for the drive to do beside its reads */
int __wrap_cdrom_read_toc(CDROM_TOC *t, bool high) {
    int st, type, r = ERR_OK;
    if(!high && toc_there && boot_fast()) { *t = toc0; return ERR_OK; }
    if(high || cdrom_get_status(&st, &type) < 0 || type != CD_GDROM || __real_cdrom_read_toc(t, true) != ERR_OK || !cdrom_locate_data_track(t)) r = __real_cdrom_read_toc(t, high);
    if(!high && r == ERR_OK && boot_fast()) { toc0 = *t; toc_there = 1; }
    return r;
}

/* ---------------------------------------------------------------- every command of the drive (-Wl,--wrap=syscall_gdrom_send_command, syscall_gdrom_check_command).  docs/LOAD.md
 * The BIOS tells once how a command ended, afterwards only "no such command", and KallistiOS takes that for success: during a DMA the interrupt hears the answer, the thread it wakes asks
 * again, and a read broken off by the lid counts as good. Here the last answer is kept with its number and given again.
 * KallistiOS also waits for ever. After the limit the command is broken off, a second later the drive is reset; whoever waits gets an error and tries again (ra_drive).
 * One command at a time: KallistiOS holds its lock from the sending to the end. No streams (CMD_*_STREAM) in this program: they would need another limit.
 * A BIOS call that does not come back cannot be ended from here */
#define LIMIT      20000                                /* ms, and 4 for every sector: 0.5 MB/s */
#define LIMIT_FAST 5000                                 /* while the fast start runs: the old order is quicker than waiting on */
#define LIMIT_INIT 8000                                 /* and the second for the reset: KallistiOS gives up after 10 s, breaks off with its lock held, which takes the lock again, and hangs */
static volatile uint32_t cmd, since, limit, end_cmd, seen_ms, turns; static volatile int broken, was_reset, end_r; static int32_t end_st[4];
uint32_t __real_syscall_gdrom_send_command(uint32_t c, void *p);
uint32_t __wrap_syscall_gdrom_send_command(uint32_t c, void *p);
int __real_syscall_gdrom_check_command(uint32_t h, int32_t st[4]);
int __wrap_syscall_gdrom_check_command(uint32_t h, int32_t st[4]);
/* the first command comes before main() with interrupts off: the clock of KallistiOS then runs through the same second again and again */
static uint32_t clock_ms(void) {
    uint32_t t = (uint32_t)timer_ms_gettime64(), s = seen_ms;
    if(t < s && s - t > 500) turns += 1000;             /* less: an interrupt has looked meanwhile */
    seen_ms = t;
    return t + turns;
}
uint32_t __wrap_syscall_gdrom_send_command(uint32_t c, void *p) {
    cmd = end_cmd = 0;                                  /* the numbers begin again after a reset */
    uint32_t h = __real_syscall_gdrom_send_command(c, p);
    if((int)h > 0) {
        broken = 0; since = clock_ms();
        limit = c == CMD_INIT ? LIMIT_INIT : (boot_fast() ? LIMIT_FAST : LIMIT) + (c == CMD_DMAREAD || c == CMD_PIOREAD ? 4 * ((const uint32_t *)p)[1] : 0);
        cmd = h;
    }
    return h;
}
int __wrap_syscall_gdrom_check_command(uint32_t h, int32_t st[4]) {      /* also in the interrupt */
    const int mine = h && h == cmd;
    if(mine) {
        uint32_t t = clock_ms() - since;
        if(t > 3000) crash_patience(30);                /* this wait has its own end */
        if(!broken && t > limit) { broken = 1; boot_slow("NO ANSWER FROM THE DRIVE"); syscall_gdrom_abort_command(h); syscall_gdrom_exec_server(); }
        else if(broken == 1 && t > limit + 1000) { broken = 2; was_reset = 1; syscall_gdrom_reset(); syscall_gdrom_init(); }
    }
    int irq = irq_disable(), r;                         /* between the answer and its place here nobody else may ask */
    if(h && h == end_cmd) { memcpy(st, end_st, sizeof(end_st)); r = end_r; }
    else {
        r = __real_syscall_gdrom_check_command(h, st);
        if(mine && broken == 2) r = FAILED;             /* after the reset nobody knows it any more */
        if(mine && r != BUSY && r != PROCESSING && r != STREAMING) {
            if(broken) { st[0] = 0; r = FAILED; }       /* broken off: not read, whatever the BIOS says */
            memcpy(end_st, st, sizeof(end_st)); end_r = r; end_cmd = h; cmd = 0;
        }
    }
    irq_restore(irq);
    return r;
}

/* ---------------------------------------------------------------- the fast start and its way back.  docs/LOAD.md
 * Whatever goes wrong while it runs - no answer, an error, a wrong sum - ends it: boot_slow, and main() does everything once more in the old order.
 * If a BIOS call does not come back the watchdog of crash.c shows where, and to hold X at the next start */
static volatile int on, fresh; static const char *volatile slow;
static int x_held(void) {                               /* about 40 ms: the controllers answer in the vertical blank */
    int b = 0;
    for(int k = 0; k < 2; k++) {
        thd_sleep(20);
        MAPLE_FOREACH_BEGIN(MAPLE_FUNC_CONTROLLER, cont_state_t, c)
            if(c) b |= c->buttons & CONT_X;
        MAPLE_FOREACH_END()
    }
    return b;
}
void boot_begin(void) {
    if(x_held()) { slow = "X HELD"; return; }
    on = 1; crash_hint = "NEXT TIME HOLD X FROM THE START ON"; crash_watchdog(30);
}
void boot_slow(const char *why) { if(on && !slow) { slow = why; fresh = toc_there = 0; } }
int  boot_fast(void) { return on && !slow; }
int  boot_failed(void) { return on && slow; }
int  boot_slowed(void) { return slow != NULL; }
void boot_ready(void) { if(boot_fast()) fresh = 1; }
int  boot_fresh(void) { int r = fresh && boot_fast(); fresh = 0; return r; }
void boot_end(void) {
    if(slow) printf("CT3DC: slow start: %s\n", slow); else printf("CT3DC: fast start\n");
    on = fresh = 0; crash_hint = "";
}

/* ---------------------------------------------------------------- every command of the drive (-Wl,--wrap=syscall_gdrom_send_command, syscall_gdrom_check_command).  docs/LOAD.md
 * The BIOS tells once how a command ended, afterwards only "no such command", and KallistiOS takes that for success: during a DMA the interrupt hears the answer, the thread it wakes asks
 * again, and a read broken off by the lid counts as good. Here the last answer is kept with its number and given again.
 * KallistiOS also waits for ever. After the limit the command is broken off, a second later the drive is reset; whoever waits gets an error and tries again (ra_drive).
 * One command at a time: KallistiOS holds its lock from the sending to the end. No streams (CMD_*_STREAM) in this program: they would need another limit.
 * A BIOS call that does not come back cannot be ended from here */
#define LIMIT      20000                                /* ms, and 4 for every sector: 0.5 MB/s */
#define LIMIT_INIT 8000                                 /* and the second for the reset: KallistiOS gives up after 10 s, breaks off with its lock held, which takes the lock again, and hangs */
static volatile uint32_t cmd, since, limit, end_cmd, seen_ms, turns; static volatile int broken, was_reset, end_r; static int32_t end_st[4];
uint32_t __real_syscall_gdrom_send_command(uint32_t c, void *p);
uint32_t __wrap_syscall_gdrom_send_command(uint32_t c, void *p);
int __real_syscall_gdrom_check_command(uint32_t h, int32_t st[4]);
int __wrap_syscall_gdrom_check_command(uint32_t h, int32_t st[4]);
/* the first command comes before main() with interrupts off: the clock of KallistiOS then runs through the same second again and again */
static uint32_t clock_ms(void) {
    uint32_t t = (uint32_t)timer_ms_gettime64(), s = seen_ms;
    if(t < s && s - t > 500) turns += 1000;             /* less: an interrupt has looked meanwhile */
    seen_ms = t;
    return t + turns;
}
uint32_t __wrap_syscall_gdrom_send_command(uint32_t c, void *p) {
    cmd = end_cmd = 0;                                  /* the numbers begin again after a reset */
    uint32_t h = __real_syscall_gdrom_send_command(c, p);
    if((int)h > 0) {
        broken = 0; since = clock_ms();
        limit = c == CMD_INIT ? LIMIT_INIT : LIMIT + (c == CMD_DMAREAD || c == CMD_PIOREAD ? 4 * ((const uint32_t *)p)[1] : 0);
        cmd = h;
    }
    return h;
}
int __wrap_syscall_gdrom_check_command(uint32_t h, int32_t st[4]) {      /* also in the interrupt */
    const int mine = h && h == cmd;
    if(mine) {
        uint32_t t = clock_ms() - since;
        if(t > 3000) crash_patience(30);                /* this wait has its own end */
        if(!broken && t > limit) { broken = 1; syscall_gdrom_abort_command(h); syscall_gdrom_exec_server(); }
        else if(broken == 1 && t > limit + 1000) { broken = 2; was_reset = 1; syscall_gdrom_reset(); syscall_gdrom_init(); }
    }
    int irq = irq_disable(), r;                         /* between the answer and its place here nobody else may ask */
    if(h && h == end_cmd) { memcpy(st, end_st, sizeof(end_st)); r = end_r; }
    else {
        r = __real_syscall_gdrom_check_command(h, st);
        if(mine && broken == 2) r = FAILED;             /* after the reset nobody knows it any more */
        if(mine && r != BUSY && r != PROCESSING && r != STREAMING) {
            if(broken) { st[0] = 0; r = FAILED; }       /* broken off: not read, whatever the BIOS says */
            memcpy(end_st, st, sizeof(end_st)); end_r = r; end_cmd = h; cmd = 0;
        }
    }
    irq_restore(irq);
    return r;
}

/* The file system's block cache is not safe with two threads: a read takes a block number under the lock and copies from the block after giving the lock
 * back; the disc thread and the game thread both read files.  One of them at a time (-Wl,--wrap=fs_open, fs_read) */
static mutex_t disc_lock = RECURSIVE_MUTEX_INITIALIZER;
file_t __real_fs_open(const char *fn, int mode);
file_t __wrap_fs_open(const char *fn, int mode);
file_t __wrap_fs_open(const char *fn, int mode) {
    mutex_lock(&disc_lock);
    file_t f = diag_opened(fn, __real_fs_open(fn, mode));
    mutex_unlock(&disc_lock);
    return f;
}
ssize_t __real_fs_read(file_t f, void *buf, size_t n);
ssize_t __wrap_fs_read(file_t f, void *buf, size_t n);
ssize_t __wrap_fs_read(file_t f, void *buf, size_t n) {
    mutex_lock(&disc_lock);
    ssize_t r = __real_fs_read(f, buf, n);
    mutex_unlock(&disc_lock);
    return r;
}

/* KallistiOS gives up at the first failed command, and one failed read while a city is loaded ends the program.  Try again; the drive is initialised anew
 * from the third time on.  Never answer "disc changed" or "no disc": the block cache would then lock its own mutex a second time and hang */
int __real_cdrom_read_sectors_ex(void *buf, int sector, int n, int mode);
static int one_read(void *buf, int sector, int n, int mode) {      /* with its time for diag.c */
    static mutex_t one = MUTEX_INITIALIZER;             /* KallistiOS lets the threads wait inside: that is not the drive's time */
    int l = !irq_inside_int();
    if(l) mutex_lock(&one);
    uint64_t t = timer_us_gettime64();
    int r = __real_cdrom_read_sectors_ex(buf, sector, n, mode);
    if(r != ERR_OK) boot_slow("A READ FAILED");
    if(broken) printf("CT3DC: the drive did not answer%s\n", broken > 1 ? ", reset" : "");
    diag_disc(sector, n, (uint32_t)(timer_us_gettime64() - t), r == ERR_OK ? 0 : r);
    if(l) mutex_unlock(&one);
    return r;
}
int ra_drive(void *buf, int sector, int n, int mode) {
    int r = one_read(buf, sector, n, mode);
    for(int i = 0; r != ERR_OK && i < 6 && !irq_inside_int(); i++) {
        crash_watchdog(60);                             /* the main thread may be waiting for this read: not a hang */
        thd_sleep(10 << i);
        if(i > 1 || r == ERR_DISC_CHG || was_reset) { was_reset = 0; cdrom_reinit(); }
        if(disc_give_up()) break;
        r = one_read(buf, sector, n, mode);
    }
    return r == ERR_OK ? ERR_OK : ERR_SYS;
}
