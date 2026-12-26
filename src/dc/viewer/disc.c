/* disc.c - see disc.h. Linked in front of KallistiOS with -Wl,--wrap=cdrom_get_status,--wrap=cdrom_reinit.
 * The file system asks for the drive's state in every vertical blank and forgets all open files when it has once heard "open": city, music and voices
 * would be dead until the console is switched off. It does not hear of it here. When the same disc comes back every file is where it was. */
#ifdef _arch_dreamcast                         /* the PC has empty versions in the header */
#include <kos.h>
#include <dc/cdrom.h>
#include "crash.h"
#include "disc.h"
#include "readahead.h"

int __real_cdrom_get_status(int *status, int *type);
int __wrap_cdrom_get_status(int *status, int *type);
int __real_cdrom_reinit(void);
int __wrap_cdrom_reinit(void);
int __real_cdrom_read_sectors_ex(void *buf, int sector, int n, int mode);

static int armed, base;
static uint32_t id;                             /* of the volume descriptor: name, size and date of the image */
static volatile int lost, seen;
static kthread_t *main_thd;
static mutex_t lock = MUTEX_INITIALIZER;
static void (*show)(const char *), (*leave)(void);

static int away(int status) { return status == CD_STATUS_OPEN || status == CD_STATUS_NO_DISC; }

/* 0 = cannot be read */
static uint32_t fingerprint(int again) {
    static uint8_t sec[2048] __attribute__((aligned(32)));
    uint32_t h = 0;
    mutex_lock(&lock);
    for(int k = 0; k < 3 && !h; k++) {
        if(k) thd_sleep(50);
        if((again ? __real_cdrom_read_sectors_ex(sec, base + 16, 1, CDROM_READ_DMA) : cdrom_read_sectors_ex(sec, base + 16, 1, CDROM_READ_DMA)) != ERR_OK) continue;       /* the first time readahead.c has it */
        h = 2166136261u;
        for(int i = 0; i < 2048; i++) h = (h ^ sec[i]) * 16777619u;
        if(!h) h = 1;
    }
    mutex_unlock(&lock);
    return h;
}

void disc_init(void (*s)(const char *), void (*l)(void)) {
    CDROM_TOC toc;
    show = s; leave = l; main_thd = thd_get_current();
    if(cdrom_read_toc(&toc, false) != ERR_OK || !(base = (int)cdrom_locate_data_track(&toc)) || !(id = fingerprint(0))) { printf("CT3DC: disc not watched\n"); return; }
    armed = 1;
}
int disc_lost(void) { return lost; }
int disc_give_up(void) { return lost && thd_get_current() != main_thd; }

/* mostly called from the vertical blank interrupt of fs_iso9660.c */
int __wrap_cdrom_get_status(int *status, int *type) {
    int st = -1, r = __real_cdrom_get_status(&st, type);
    if(armed && r >= 0) {
        if(!away(st)) seen = 0; else { if(++seen > 2) lost = 1; st = CD_STATUS_PAUSED; }
    }
    if(status) *status = st;
    return r;
}

/* gdrom.c calls this between two tries of a failed read. The main thread waits here for the disc, others get the error and ask again later */
int __wrap_cdrom_reinit(void) {
    if(boot_fresh()) return ERR_OK;
    int r = __real_cdrom_reinit();
    if(!armed) return r;
    if(r == ERR_OK) { uint32_t v = fingerprint(1); if(!v || v == id) return r; }
    else if(r != ERR_NO_DISC) return r;
    lost = 1;
    if(thd_get_current() != main_thd) return ERR_NO_DISC;
    disc_wait();
    return ERR_OK;
}

static int start_held(void) {
    int b = 0;
    MAPLE_FOREACH_BEGIN(MAPLE_FUNC_CONTROLLER, cont_state_t, c)
        if(c) b |= c->buttons & CONT_START;
    MAPLE_FOREACH_END()
    return b != 0;
}

void disc_wait(void) {
    int up = 0;
    crash_stage("no disc"); printf("CT3DC: the disc is gone\n");
    for(int n = 1; ; n++) {
        show("NO DISC. PUT IT BACK   START:SYSTEM MENU");
        if(!start_held()) up = 1; else if(up) leave();
        int st = -1;
        if(n % 30) continue;
        crash_watchdog(60);                     /* both calls wait for the command of another thread, up to 11 s */
        if((__real_cdrom_get_status(&st, NULL) >= 0 && (away(st) || st == CD_STATUS_BUSY))) continue;
        if(__real_cdrom_reinit() != ERR_OK) continue;
        uint32_t v = fingerprint(1);
        if(!v) continue;
        if(v != id) { for(int i = 0; i < 180; i++) show("THIS IS ANOTHER DISC"); leave(); }
        seen = 0; lost = 0; printf("CT3DC: the disc is back\n");
        show(NULL);
        return;
    }
}
#endif
