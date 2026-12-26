/* fault.c - never in the game: build.sh FAULT=n:k[:place] puts it between gdrom.c and the BIOS, below everything of KallistiOS.
 * At the k-th read command (DMA or PIO) after the place began - a name of crash_stage: movie, menu, car, stream ...; none = from the start on. Several: FAULT=10:3:menu,car,stream
 *   1 no answer until it is broken off     2 no answer, only a reset helps     3 wrong data, "completed"
 *   4 the first k INIT fail                5 the first k tables of contents fail
 *   6 the call does not come back          7 the same with interrupts off
 *  13 for 0.6 s every command over the place of the k-th fails at once, before the drive begins ("busy", then "failed"); the others work: the 15th test on the console (docs/LOAD.md)
 *  10 error "no disc" in the middle       11 error "disc changed" in the middle    12 INIT without end, at the first k
 * As the BIOS does it: a final state is told once, then "no such command". Half of the sectors are not there and full of EE; trace.c calls fault_look() after every read that KallistiOS calls good */
#include <kos.h>
#include <dc/cdrom.h>
#include <dc/syscalls.h>
#define FAKE 7777
uint32_t __real_syscall_gdrom_send_command(uint32_t c, void *p); int __real_syscall_gdrom_check_command(uint32_t h, int32_t st[4]);
uint32_t fault_send(uint32_t c, void *p); int fault_check(uint32_t h, int32_t st[4]); void fault_stage(const char *s); void fault_look(const void *buf, int sector, int r);
static const char places[] = CT3_FAULT_PLACE;
static volatile int armed = sizeof(places) == 1, seen, reads, live, told, spoil; static volatile unsigned t0; static int sector, count, code; static uint8_t *to; static const char *where = "start";
static int kind(int n) { return CT3_FAULT == n; }
static void fill(void) { for(int i = 0; i < count; i++) if(i >= count / 2) for(int k = 0; k < 2048; k += 4) *(volatile uint32_t *)(((uint32_t)to & 0x1fffffff) + 0xa0000000u + i * 2048 + k) = 0xeeeeeeee; spoil = 1; }
void fault_stage(const char *s) {
    const char *p = strstr(places, s); size_t n = strlen(s); static unsigned done; unsigned bit = p ? 1u << ((p - places) & 31) : 0;
    if(!p || !n || (p > places && p[-1] != ',') || (p[n] && p[n] != ',') || done & bit) return;
    done |= bit; where = s; reads = 0; armed = 1;
}
uint32_t fault_send(uint32_t c, void *p) {
    int rd = c == CMD_DMAREAD || c == CMD_PIOREAD, *a = p;
    if(armed && (((kind(4) || kind(12)) && c == CMD_INIT) || (kind(5) && c == CMD_GETTOC2))) {
        if(++seen > CT3_FAULT_AT) armed = 0; else { live = kind(12) ? 1 : 0; told = 0; code = 0; t0 = (unsigned)timer_ms_gettime64(); return FAKE; }
    }
    if(kind(13) && rd) {
        static unsigned from; unsigned t = (unsigned)timer_ms_gettime64();
        if(!from && armed && ++reads == CT3_FAULT_AT) { armed = 0; from = t; sector = a[0]; printf("FAULT 13 in %s, sector %d, %d of them\n", where, a[0], a[1]); }
        if(from && t - from < 600 && a[0] <= sector && sector < a[0] + a[1]) { live = 5; told = 0; code = 3; t0 = t; return FAKE; }
        return __real_syscall_gdrom_send_command(c, p);
    }
    if(armed && rd && !kind(4) && !kind(5) && !kind(12) && ++reads == CT3_FAULT_AT) {
        armed = 0; sector = a[0]; count = a[1]; to = (uint8_t *)a[2]; t0 = (unsigned)timer_ms_gettime64(); told = 0;
        if(kind(3)) { live = 3; return __real_syscall_gdrom_send_command(c, p); }
        if(kind(7)) irq_disable();
        if(kind(6) || kind(7)) for(;;) __asm__ volatile("nop");
        fill(); live = kind(1) ? 1 : kind(2) ? 2 : 4; code = kind(10) ? 2 : 6;
        return FAKE;
    }
    return __real_syscall_gdrom_send_command(c, p);
}
int fault_check(uint32_t h, int32_t st[4]) {
    if(h != FAKE) {
        int r = __real_syscall_gdrom_check_command(h, st);
        if(live == 3 && r == COMPLETED) { live = 0; spoil = 2; for(int k = 0; k < count; k++) *(volatile uint8_t *)(((uint32_t)to & 0x1fffffff) + 0xa0000000u + k * 2048 + 164) ^= 0x10; }
        return r;
    }
    memset(st, 0, 16);
    if(live == 4 && (unsigned)timer_ms_gettime64() - t0 > 30) live = 0;
    if(live == 5) { if((unsigned)timer_ms_gettime64() - t0 < 2) return BUSY; live = 0; }
    if(live) return PROCESSING;
    if(told++) return NO_ACTIVE;
    st[0] = code; return FAILED;
}
int __real_syscall_gdrom_abort_command(uint32_t h); int __wrap_syscall_gdrom_abort_command(uint32_t h);
int __wrap_syscall_gdrom_abort_command(uint32_t h) { if(h != FAKE) return __real_syscall_gdrom_abort_command(h); if(live == 1) { live = 0; told = 1; } return 0; }
void __real_syscall_gdrom_reset(void); void __wrap_syscall_gdrom_reset(void);
void __wrap_syscall_gdrom_reset(void) { live = 0; told = 1; __real_syscall_gdrom_reset(); }
#ifdef ALONE                                            /* a gdrom.c without the wrappers, to see what happened before */
uint32_t __wrap_syscall_gdrom_send_command(uint32_t c, void *p); uint32_t __wrap_syscall_gdrom_send_command(uint32_t c, void *p) { return fault_send(c, p); }
int __wrap_syscall_gdrom_check_command(uint32_t h, int32_t st[4]); int __wrap_syscall_gdrom_check_command(uint32_t h, int32_t st[4]) { return fault_check(h, st); }
#endif
/* the first read that covers the place again */
void fault_look(const void *buf, int s, int r) {
    if(!spoil || !buf || s > sector + count / 2 || kind(3)) return;
    if(r != ERR_OK) { printf("FAULT %d in %s, sector %d, %d of them: the reader gets error %d after %u ms\n", CT3_FAULT, where, sector, count, r, (unsigned)timer_ms_gettime64() - t0); return; }
    if(s != sector) return;
    const uint32_t *w = (const uint32_t *)((const uint8_t *)buf + (count / 2) * 2048); int bad = 1;
    for(int k = 0; k < 512; k++) bad &= w[k] == 0xeeeeeeee;
    printf("FAULT %d in %s, sector %d, %d of them: %s after %u ms\n", CT3_FAULT, where, sector, count, bad ? "WRONG DATA KEPT" : "read again, good", (unsigned)timer_ms_gettime64() - t0); spoil = 0;
}
