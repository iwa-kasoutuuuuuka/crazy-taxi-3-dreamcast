/* evenclock_test.c - src/dc/viewer/evenclock.c on top of KallistiOS's own reading functions (cut out of timer.c by evenclock_test.sh), on a made-up TMU2.
 * The registers are found by their ADDRESS, as on the chip: the first version of evenclock.c read the wrong ones and passed a test that had replaced them by name.
 * Time only passes when a register is read: every order of reading, underflow and interrupt comes up, with the interrupts on and off.
 *   t [0|1]   0 = as the chip (12468721 ticks from underflow to underflow), 1 = as Flycast 2.7 (12468720, and the flag is raised by the read that sees it) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "kos.h"
static int mode; static uint64_t PERIOD = 12468721;
static uint64_t T; static unsigned step = 1; static int off, flag; static uint64_t under;
static irq_handler hnd;
static uint32_t timer_ms_counter, timer_ms_countdown = 12468720;
static uint32_t rnd(void) { static uint32_t r = 1; r ^= r << 13; r ^= r >> 17; return r ^= r << 5; }
static void pass(uint64_t n) { T += n; if(T / PERIOD != under) { under = T / PERIOD; flag = 1; } if(flag && !off) hnd(0x440, 0, 0); }
static uint32_t reg(uint32_t a, int size) {
    pass(step ? rnd() % (step + 1) : 0);
    switch(a - 0xffd80000u) {
        case 0x20: return 12468720;                                          /* TCOR2 */
        case 0x24: return size == 4 ? (uint32_t)((mode ? 12468719 : 12468720) - T % PERIOD) : 0;     /* TCNT2; in halves: Flycast answers 0 */
        case 0x28: return 0x20 | (flag ? 0x100 : 0);                         /* TCR2 */
    }
    printf("FAILED: register %08x\n", a); exit(1);
}
uint32_t rd32(uint32_t a) { return reg(a, 4); } uint16_t rd16(uint32_t a) { return (uint16_t)reg(a, 2); }
static void kos_handler(irq_t c, irq_context_t *x, void *d) { (void)c; (void)x; (void)d; timer_ms_counter++; flag = 0; }
int __real_irq_set_handler(irq_t c, irq_handler h, void *d) { (void)d; if(c == 0x440) hnd = h; return 0; }
#include "kos_part.h"                           /* registers, timer_getticks, timer_ns_gettime, timer_ms_gettime64, timer_us_gettime64 */

uint64_t __wrap_timer_ns_gettime64(void); uint64_t __wrap_timer_us_gettime64(void);
#ifdef HOOK                                     /* the version that took the interrupt and the ms over */
int __wrap_irq_set_handler(irq_t, irq_handler, void *); uint64_t __wrap_timer_ms_gettime64(void);
#define START __wrap_irq_set_handler(0x440, kos_handler, 0)
#define MS __wrap_timer_ms_gettime64            /* what genwait.c and thread.c get */
#else
#define START __real_irq_set_handler(0x440, kos_handler, 0)
#define MS timer_ms_gettime64
#endif
static int bad; static const char *part = "";
#define BAD(...) do { if(!bad++) { printf("FAILED (%s): ", part); printf(__VA_ARGS__); printf("\n"); } } while(0)
static uint64_t last, reads, edge;
static uint64_t real_ns(uint64_t t) { return (uint64_t)((__uint128_t)t * 1000000000u / PERIOD); }
static void look(void) {
    uint64_t t0 = T, u0 = under, n = __wrap_timer_ns_gettime64(), lo = real_ns(t0), hi = real_ns(T);
    if(n + 200 < lo || n > hi + 200) BAD("%llu ns, it was %llu to %llu", (unsigned long long)n, (unsigned long long)lo, (unsigned long long)hi);
    if(n < last) BAD("back from %llu to %llu", (unsigned long long)last, (unsigned long long)n);
    last = n; reads++; edge += under != u0;
    unsigned s = step; step = 0; if(__wrap_timer_us_gettime64() != __wrap_timer_ns_gettime64() / 1000) BAD("us and ns"); step = s;
}
int main(int c, char **v) {
    mode = c > 1 && atoi(v[1]); PERIOD -= mode; START;
    /* waits of pvr_wait_ready(): 100 ms allowed, the picture is there after 0 to 16 ms, the scheduler looks every ms */
    part = "waits"; step = 1; int late = 0;
    for(int i = 0; i < 3600; i++) {
        uint64_t until = MS() + 100, end = T + rnd() % 200000;
        for(int hit = 0; T < end; ) { pass(12469); if(!hit && MS() >= until) { late++; hit = 1; } }
        pass(rnd() % 100000);
    }
    if(late) BAD("%d of 3600 waits over although none took more than 16 ms", late);
    part = "reading";
    for(step = 1; step <= 4096; step = step * 3 + 1)            /* up to 0.3 ms between two reads */
        for(int s = 0; s < 40; s++) {
            while(PERIOD - T % PERIOD < step * 20) pass(1000);
            uint64_t to = (T / PERIOD + 1) * PERIOD;            /* the underflow, with and without interrupts */
            off = s & 1; pass(to - T - step * 12 - rnd() % (step * 6 + 1));
            while(T < to + step * 40) look();
            off = 0; pass(0); look();
            for(int i = 0; i < 3000; i++) { pass(rnd() % 4000); look(); }
        }
    if(edge < 100) BAD("the underflow was not met");
    part = "pieces"; int64_t d[2][2] = { { 1 << 30, 0 }, { 1 << 30, 0 } }; step = 0;
    for(int k = 0; k < 2; k++) for(uint64_t i = 0, p = 0, q; i <= 6000; i++, p = q) { pass(124687); q = k ? __wrap_timer_us_gettime64() : timer_us_gettime64(); int64_t e = (int64_t)(q - p); if(i) { if(e < d[k][0]) d[k][0] = e; if(e > d[k][1]) d[k][1] = e; } }
    if(d[1][1] - d[1][0] > 2) BAD("10 ms are read as %lld to %lld us", (long long)d[1][0], (long long)d[1][1]);
    printf("%s: %llu readings over %llu s, %llu across the underflow; false timeouts %d of 3600; 10 ms are %lld to %lld us (KallistiOS: %lld to %lld)  %s\n", mode ? "Flycast" : "chip", (unsigned long long)reads, (unsigned long long)(T / PERIOD),
           (unsigned long long)edge, late, (long long)d[1][0], (long long)d[1][1], (long long)d[0][0], (long long)d[0][1], bad ? "FAILED" : "OK");
    return bad != 0;
}
