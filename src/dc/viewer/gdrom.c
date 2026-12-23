/* KallistiOS mounts the low-density area of a GD-ROM (35 MB, 80 MB with 2048-byte tracks at most). Our images keep everything in
 * track 3 like the original discs: the linker sends the file system's cdrom_read_toc here (-Wl,--wrap=cdrom_read_toc). */
#include <kos.h>
#include <dc/cdrom.h>
#include "crash.h"
#include "diag.h"
#include "disc.h"
#include "readahead.h"
int __real_cdrom_read_toc(CDROM_TOC *t, bool high);
int __wrap_cdrom_read_toc(CDROM_TOC *t, bool high);
int __wrap_cdrom_read_toc(CDROM_TOC *t, bool high) {
    int st, type;
    if(!high && cdrom_get_status(&st, &type) >= 0 && type == CD_GDROM && __real_cdrom_read_toc(t, true) == ERR_OK && cdrom_locate_data_track(t)) return ERR_OK;
    return __real_cdrom_read_toc(t, high);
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
