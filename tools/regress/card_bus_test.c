/* card_bus_test.c - blocks of a memory card over a model of the bus (card_test.sh). maple_queue.c, maple_irq.c and vmu.c are those of KallistiOS, unchanged; with card_io.c around
 * them the second time. One "vertical blank" is 1 ms here instead of 16.7, the waiting times are shortened as much.
 * The model of the card is made after the description of the protocol, it is not a real card: how often one says "again" or keeps silent nobody has measured. */
#include <kos.h>
#include <errno.h>
#include <time.h>
#include <dc/maple.h>
#include <dc/maple/vmu.h>
#include "progress.h"
void card_io_count(ProgIo *p) __attribute__((weak)); void card_io_irq(maple_state_t *s) __attribute__((weak));
#define SCALE 16
/* ---- irq_disable, genwait: one lock */
static pthread_mutex_t L = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP; static pthread_cond_t cv; static __thread int in_irq; static long wakes; static void *woken;
static __thread int deep; uint32_t irq_disable(void) { pthread_mutex_lock(&L); deep++; return 0; } void irq_restore(uint32_t o) { (void)o; deep--; pthread_mutex_unlock(&L); } int irq_inside_int(void) { return in_irq; } int malloc_irq_safe(void) { return 1; }
static int give; /* the thread loses the processor between the queue and the sleep */
int genwait_wait(void *o, const char *m, int ms, void *cb) {
    (void)m; (void)cb; int held = deep; if(give && !held) usleep(3000);      /* with the interrupts off it cannot lose it */
    struct timespec t; clock_gettime(CLOCK_REALTIME, &t); long ns = t.tv_nsec + (long)ms * 1000000 / SCALE; t.tv_sec += ns / 1000000000; t.tv_nsec = ns % 1000000000;
    if(!held) pthread_mutex_lock(&L); long w = wakes; int r = 0; while(!(wakes != w && woken == o) && r != ETIMEDOUT) r = pthread_cond_timedwait(&cv, &L, &t); if(!held) pthread_mutex_unlock(&L); return r ? -1 : 0;
}
void genwait_wake_all(void *o) { wakes++; woken = o; pthread_cond_broadcast(&cv); }
void thd_sleep(int ms) { usleep((unsigned)ms * 1000 / SCALE); }
int maple_driver_detach(int p, int u) { (void)p; (void)u; return -1; } int maple_driver_attach(maple_frame_t *f) { (void)f; return -1; } int maple_driver_reg(maple_driver_t *d) { (void)d; return 0; } int maple_driver_unreg(maple_driver_t *d) { (void)d; return 0; } int maple_driver_foreach(maple_driver_t *d, int (*f)(maple_device_t *)) { (void)d; (void)f; return 0; }
const char *maple_perror(int r) { (void)r; return ""; } maple_device_t *maple_enum_type(int n, uint32_t f) { (void)n; (void)f; return NULL; }
maple_state_t maple_state; static maple_device_t card; static uint32_t dma[4096]; static int started;
maple_device_t *maple_enum_dev(int p, int u) { return !p && u == 1 && card.valid ? &card : NULL; }
void maple_dma_addr(void *p) { (void)p; } void maple_dma_start(void) { started = 1; } uint8_t maple_addr(int p, int u) { return (uint8_t)(p << 6 | (u ? 1 << (u - 1) : 0x20)); }
void maple_dma_irq_hnd(uint32_t code, void *data);
/* ---- the card */
static uint8_t mem[256][512], part[512]; static int again, silent, refuse, commands, garbled, dead; static volatile int stop;
static void bus(void) {                                           /* answers every command that was sent */
    for(uint32_t *p = dma; ; ) {
        uint32_t n = p[0] & 255, last = p[0] >> 31, cmd = p[2] & 255; uint8_t *to = (uint8_t *)(uintptr_t)p[1]; const uint32_t *a = p + 3; int8_t r = MAPLE_RESPONSE_OK; int words = 0; uint32_t d[130];
        if(n && cmd != MAPLE_COMMAND_DEVINFO) {
            int b = (int)(a[1] >> 24), ph = (int)(a[1] >> 8 & 255); commands++;
            if(dead) r = MAPLE_RESPONSE_NONE; else if(silent > 0) { silent--; r = 99; }
            else if(again > 0) { again--; r = MAPLE_RESPONSE_AGAIN; }
            else if(a[0] != MAPLE_FUNC_MEMCARD) { garbled++; r = MAPLE_RESPONSE_BADFUNC; }
            else if(refuse > 0) { refuse--; r = MAPLE_RESPONSE_FILEERR; }
            else if(cmd == MAPLE_COMMAND_BREAD) { r = MAPLE_RESPONSE_DATATRF; words = 130; d[0] = a[0]; d[1] = a[1]; memcpy(d + 2, mem[b], 512); }
            else if(cmd == MAPLE_COMMAND_BWRITE) { memcpy(part + 128 * ph, a + 2, 128); if(ph == 3) memcpy(mem[b], part, 512); }
        } else r = MAPLE_RESPONSE_NONE;
        if(r != 99) { memcpy(to + 4, d, (size_t)words * 4); to[1] = 0; to[2] = 1; to[3] = (uint8_t)words; to[0] = (uint8_t)r; }
        else return;                                              /* the transfer never ends for this one: no interrupt */
        if(last) break;
        p += 3 + n;
    }
    maple_state.dma_in_progress = 0; in_irq = 1; if(card_io_irq) card_io_irq(&maple_state); /* as pads.c */ maple_dma_irq_hnd(0, &maple_state); in_irq = 0;
}
static void *vblank(void *x) {
    (void)x; while(!stop) { usleep(1000); pthread_mutex_lock(&L); in_irq = 1; if(!started) maple_queue_flush(); in_irq = 0; if(started) { started = 0; bus(); maple_state.dma_in_progress = 0; } else if(card_io_irq) card_io_irq(&maple_state);      /* the controllers are asked in every picture */ pthread_mutex_unlock(&L); } return NULL; }
/* ---- the cases, each with a limit: KallistiOS can hang */
static int kind, rv; static volatile int over; static uint8_t in[512], out[512];
static void *job(void *x) { (void)x; rv = kind ? vmu_block_write(&card, 7, out) : vmu_block_read(&card, 7, in); over = 1; return NULL; }
static const char *go(int k) {
    static char s[4][80]; static int n; pthread_t t; struct timespec a, b; char *o = s[n++ & 3]; kind = k; over = 0; memset(in, 0, 512); commands = 0; clock_gettime(CLOCK_MONOTONIC, &a);
    pthread_create(&t, NULL, job, NULL); for(int i = 0; i < 400 && !over; i++) usleep(5000);
    clock_gettime(CLOCK_MONOTONIC, &b); int ms = (int)((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000);
    if(!over) { snprintf(o, 80, "HANGS"); return o; }
    pthread_join(t, NULL); snprintf(o, 80, "%s%s", rv ? "fails" : memcmp(k ? mem[7] : in, k ? out : mem[7], 512) ? "WRONG DATA" : "good", give && ms * SCALE >= 100 * SCALE / 2 && ms > 25 ? ", slow" : ""); return o;
}
void fail_assert(const char *what) { printf("%s\n   ASSERTION: %s (the crash screen)\n", "", what); fflush(stdout); _exit(0); }
int main(int argc, char **argv) {
    static const char *const W[] = { "nothing wrong", "\"again\" once", "\"again\" for 3 pictures", "\"again\" for 9 pictures", "refused once", "refused 3 times", "one command without any answer", "the thread loses the processor before it sleeps", "card gone" };
    int c = atoi(argv[1]), k = atoi(argv[2]); (void)argc; pthread_t t; setvbuf(stdout, NULL, _IONBF, 0);
    pthread_cond_init(&cv, NULL); TAILQ_INIT(&maple_state.frame_queue); maple_state.dma_buffer = (uint8_t *)dma; maple_state.gun_port = -1;
    card.valid = true; card.unit = 1; card.info.functions = MAPLE_FUNC_MEMCARD; for(int i = 0; i < 512; i++) { mem[7][i] = (uint8_t)(i * 7 + 1); out[i] = (uint8_t)(i * 5 + 3); }
    pthread_create(&t, NULL, vblank, NULL); go(0);
    if(c == 1) again = 1; if(c == 2) again = 3; if(c == 3) again = 9; if(c == 4) refuse = 1; if(c == 5) refuse = 3; if(c == 6) silent = 1; if(c == 7) give = 1; if(c == 8) dead = 1;
    printf("%s, %s: ", W[c], k ? "writing" : "reading"); const char *r = go(k); printf("%s", r); if(!over) { printf("\n"); _exit(0); } if(garbled) printf(" (garbled commands seen)"); if(c == 8) dead = 0; give = 0;
    printf("; afterwards reading %s", go(0)); printf(", writing %s\n", go(1)); _exit(0);
}
