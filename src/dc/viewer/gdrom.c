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

/* ---------------------------------------------------------------- the fast start and its way back.  docs/LOAD.md
 * KallistiOS waits for a read without any limit. While the fast start runs every command has one: KallistiOS asks for its state in a loop or, during a DMA, in every vertical blank, always
 * through syscall_gdrom_check_command (-Wl,--wrap). After 5 s the command is broken off, a second later the drive is reset; whoever waits gets an error, never "all is well".
 * A BIOS call that does not come back cannot be ended from here: the watchdog of crash.c then shows where, and to hold X at the next start */
#define LIMIT      5000                                 /* ms */
#define LIMIT_INIT 12000                                /* KallistiOS itself gives up after 10 s */
static volatile int on, fresh, cmd, broken; static volatile uint32_t since, limit; static const char *volatile slow;
uint32_t __real_syscall_gdrom_send_command(uint32_t c, void *p);
uint32_t __wrap_syscall_gdrom_send_command(uint32_t c, void *p);
int __real_syscall_gdrom_check_command(uint32_t h, int32_t st[4]);
int __wrap_syscall_gdrom_check_command(uint32_t h, int32_t st[4]);
#ifdef CT3_FAULT                                        /* tools/load/build.sh FAULT=n:k, at the k-th read: 1 = a read that never ends; 2 = nor does it end when broken off; 3 = wrong data; 4 = the first k resets fail; 5 = the first k times the table of contents fails; 6 = a call that does not come back; 7 = the same without interrupts */
#define FAKE 7777
static int f_reads, f_live, f_at, f_sent;
static int f_send(uint32_t c) {
    if(!on) return 0;
    if(c == CMD_DMAREAD) f_at = ++f_reads;
    if((CT3_FAULT == 1 || CT3_FAULT == 2) && c == CMD_DMAREAD && f_reads == CT3_FAULT_AT) { f_live = 1; return FAKE; }
    if(((CT3_FAULT == 4 && c == CMD_INIT) || (CT3_FAULT == 5 && c == CMD_GETTOC2)) && f_sent++ < CT3_FAULT_AT) return FAKE;
    if(CT3_FAULT == 7 && c == CMD_DMAREAD && f_reads == CT3_FAULT_AT) irq_disable();
    if(CT3_FAULT >= 6 && c == CMD_DMAREAD && f_reads == CT3_FAULT_AT) for(;;) __asm__ volatile("nop");
    return 0;
}
static int f_check(int32_t *st) { if(f_live) return PROCESSING; st[0] = 0; return CT3_FAULT < 3 ? NO_ACTIVE : FAILED; }
int __real_syscall_gdrom_abort_command(uint32_t h);
int __wrap_syscall_gdrom_abort_command(uint32_t h);
int __wrap_syscall_gdrom_abort_command(uint32_t h) { if(h != FAKE) return __real_syscall_gdrom_abort_command(h); if(CT3_FAULT == 1) f_live = 0; return 0; }
void __real_syscall_gdrom_reset(void);
void __wrap_syscall_gdrom_reset(void);
void __wrap_syscall_gdrom_reset(void) { f_live = 0; __real_syscall_gdrom_reset(); }
#endif
uint32_t __wrap_syscall_gdrom_send_command(uint32_t c, void *p) {
    int h = 0;
#ifdef CT3_FAULT
    h = f_send(c);
#endif
    if(!h) h = (int)__real_syscall_gdrom_send_command(c, p);
    if(on && h > 0) { cmd = h; broken = 0; since = (uint32_t)timer_ms_gettime64(); limit = c == CMD_INIT ? LIMIT_INIT : LIMIT; }
    return (uint32_t)h;
}
int __wrap_syscall_gdrom_check_command(uint32_t h, int32_t st[4]) {
    const int mine = (int)h > 0 && (int)h == cmd;
    if(mine) {                                          /* also when the logo has begun meanwhile */
        uint32_t t = (uint32_t)timer_ms_gettime64() - since;
        if(!broken && t > limit) { broken = 1; boot_slow("NO ANSWER FROM THE DRIVE"); syscall_gdrom_abort_command(h); syscall_gdrom_exec_server(); }
        else if(broken == 1 && t > limit + 1000) { broken = 2; syscall_gdrom_reset(); syscall_gdrom_init(); }
    }
    int r;
#ifdef CT3_FAULT
    if(h == FAKE) r = f_check(st); else
#endif
    r = __real_syscall_gdrom_check_command(h, st);
    if(mine && broken == 2) r = FAILED;                 /* after the reset nobody knows it any more */
    if(r == BUSY || r == PROCESSING || r == STREAMING || !mine) return r;
    if(broken) { st[0] = 0; r = FAILED; }               /* "not active" would count as read */
    cmd = 0;
    return r;
}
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
#ifdef CT3_FAULT
    if(CT3_FAULT == 3 && r == ERR_OK && f_at == CT3_FAULT_AT && !f_sent++) for(int k = 0; k < n; k++) ((uint8_t *)buf)[k * 2048 + 164] ^= 0x10;
#endif
    if(r != ERR_OK) boot_slow("A READ FAILED");
    diag_disc(sector, n, (uint32_t)(timer_us_gettime64() - t), r == ERR_OK ? 0 : r);
    if(l) mutex_unlock(&one);
    return r;
}
int ra_drive(void *buf, int sector, int n, int mode) {
    int r = one_read(buf, sector, n, mode);
    for(int i = 0; r != ERR_OK && i < 6 && !irq_inside_int(); i++) {
        crash_watchdog(60);                             /* the main thread may be waiting for this read: not a hang */
        thd_sleep(10 << i);
        if(i > 1 || r == ERR_DISC_CHG) cdrom_reinit();
        if(disc_give_up()) break;
        r = one_read(buf, sector, n, mode);
    }
    return r == ERR_OK ? ERR_OK : ERR_SYS;
}
