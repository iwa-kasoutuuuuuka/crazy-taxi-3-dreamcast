/* evenclock.c - microseconds and nanoseconds without the jump of KallistiOS. Linked in front of it with -Wl,--wrap (Makefile).
 * kernel/timer.c lets TMU2 underflow every 199499520 / 16 ticks and calls that a second, but takes a tick for 80 ns: a second is over after 0.9975 s and the
 * missing 2.5 ms come at once with the next one. Whatever was measured across that moment was 2.5 ms too long, once a second (docs/CONSOLE10.md: most of the maxima).
 * Here the part below the second is stretched to a whole one. Counter, flag and interrupt stay the business of timer.c. The milliseconds are left as they are: all waits
 * and timeouts of KallistiOS are made of them, and 2.5 ms do not matter there. */
#ifdef _arch_dreamcast                         /* the PC has its own clock */
#include <kos.h>
#include <arch/timer.h>

#define SHORT 997497680ull                      /* ns that timer.c counts in a second: 12468721 ticks */
#define MORE ((uint32_t)((1000000000ull << 32) / SHORT - (1ull << 32)))         /* what is missing, per ns, 32 binary places */

static inline uint32_t get(uint32_t *ns) { uint32_t s, n; timer_ns_gettime(&s, &n); *ns = n + (uint32_t)((uint64_t)n * MORE >> 32); return s; }

uint64_t __wrap_timer_ns_gettime64(void); uint64_t __wrap_timer_us_gettime64(void);
uint64_t __wrap_timer_ns_gettime64(void) { uint32_t n, s = get(&n); return (uint64_t)s * 1000000000u + n; }
uint64_t __wrap_timer_us_gettime64(void) { uint32_t n, s = get(&n); return (uint64_t)s * 1000000u + n / 1000u; }
#endif
