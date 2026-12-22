/* readahead.c on a PC: three readers against the read-ahead thread, everything compared with the image.  readahead_test IMAGE [SEED [LIMIT_KB]]; test.sh builds and runs it
 */
#include "kos.h"
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <malloc.h>
#include "readahead.h"
static FILE *img; static uint8_t *all; static uint32_t nsec; static pthread_mutex_t drv = PTHREAD_MUTEX_INITIALIZER; static size_t limit; static atomic_int fails, errs, reads, quit;
int __wrap_cdrom_read_sectors_ex(void *b, int s, int n, int mode);
size_t pc_room(void); size_t pc_room(void) { static atomic_uint k; return ++k / 8 % 4 == 3 ? 0 : limit; }       /* full now and then */
int cdrom_reinit(void) { return 0; } int cdrom_read_toc(CDROM_TOC *t, bool h) { (void)t; (void)h; return 0; } uint32 cdrom_locate_data_track(CDROM_TOC *t) { (void)t; return 45150; }
void thd_sleep(int ms) { struct timespec t = { 0, ms * 20000L }; nanosleep(&t, NULL); }
void *thd_create(bool d, void *(*f)(void *), void *a) { static pthread_t t; (void)d; pthread_create(&t, NULL, f, a); return &t; }
uint64_t timer_ms_gettime64(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 50000 + (uint64_t)t.tv_nsec / 20000; }
int ra_drive(void *b, int s, int n, int mode) {
    (void)mode; int r = 0;
    pthread_mutex_lock(&drv);
    if(s < 45150 || (uint32_t)(s - 45150 + n) > nsec) { printf("outside: %d %d\n", s, n); exit(1); }
    thd_sleep(1 + n / 16); reads++;
    if(rand() % 200 == 0) { r = ERR_SYS; errs++; memset(b, 0xEE, 100); } else memcpy(b, all + (size_t)(s - 45150) * 2048, (size_t)n * 2048);
    pthread_mutex_unlock(&drv);
    return r;
}
static const char *const F[] = { "ac.wal", "ac.pak", "ac.cl2", "ac.prp", "ac.trf", "ac.cam", "ac.sky", "ac.gam" };
static uint32_t S[8], L[8];
static void check(uint32_t s, uint32_t n) {
    uint8_t *b = memalign(32, n * 2048);
    int r; while((r = __wrap_cdrom_read_sectors_ex(b, (int)s, (int)n, 1)) != 0) ;
    if(memcmp(b, all + (size_t)(s - 45150) * 2048, n * 2048)) { printf("wrong data at %u, %u sectors\n", s, n); fails++; }
    free(b);
}
static void *reader(void *a) {
    unsigned sd = (unsigned)(size_t)a;
    while(!quit) {
        int f = rand_r(&sd) % 8; uint32_t at = 0;
        if(rand_r(&sd) % 3) { uint32_t n = 1 + rand_r(&sd) % 100, s = rand_r(&sd) % L[f]; if(n > L[f] - s) n = L[f] - s; check(S[f] + s, n); }
        else while(at < L[f] && !quit) { uint32_t n = 1 + rand_r(&sd) % 200; if(n > L[f] - at) n = L[f] - at; check(S[f] + at, n); at += n; }
    }
    return NULL;
}
int main(int c, char **v) {
    if(c < 2 || !(img = fopen(v[1], "rb"))) return 2;
    unsigned sd = c > 2 ? (unsigned)atoi(v[2]) : 1; srand(sd);
    nsec = 32000; all = malloc((size_t)nsec * 2048); if(!all || fread(all, 2048, nsec, img) != nsec) return 2;
    limit = (size_t)(c > 3 ? atoi(v[3]) : 6000) * 1024;
    ra_init();
    for(int i = 0; i < 8; i++) {                        /* the same directory by hand */
        const uint8_t *p = all + 16 * 2048, *d; uint32_t root = p[158] | p[159] << 8 | p[160] << 16, size = p[166] | p[167] << 8 | p[168] << 16; d = all + (root - 45000) * 2048;
        for(uint32_t k = 0; k < size; ) { uint32_t n = d[k]; if(!n) { k = (k / 2048 + 1) * 2048; continue; } char nm[40] = ""; memcpy(nm, d + k + 33, d[k + 32]); if(!strncasecmp(nm, F[i], strlen(F[i]))) { S[i] = (d[k + 2] | d[k + 3] << 8 | d[k + 4] << 16) + 150; L[i] = ((d[k + 10] | d[k + 11] << 8 | d[k + 12] << 16) + 2047) / 2048; } k += n; }
        if(S[i] - 45150 + L[i] > nsec) { L[i] = S[i] - 45150 < nsec ? nsec - (S[i] - 45150) : 1; if(S[i] - 45150 >= nsec) { S[i] = 45150 + 100; } }
        printf("%s %u %u\n", F[i], S[i], L[i]);
    }
    pthread_t t[3]; for(int i = 0; i < 3; i++) pthread_create(&t[i], NULL, reader, (void *)(size_t)(sd * 10 + i));
    for(int k = 0; k < 1500; k++) {
        int f = rand() % 8; uint32_t o = rand() % 4 ? 0 : (uint32_t)rand() % (L[f] * 2048), n = rand() % 3 ? 0 : 1 + (uint32_t)rand() % 700000;
        ra_want(F[f], o, n, 1 << rand() % 5);
        if(rand() % 4 == 0) ra_drop(1 << rand() % 6);
        if(rand() % 7 == 0) for(int i = rand() % 6; i; i--) ra_give();
        if(rand() % 6 == 0) ra_age();
        if(rand() % 5 == 0) ra_hurry(rand() % 2);
        if(rand() % 9 == 0) ra_hold(rand() % 3 == 0);
        thd_sleep(rand() % 300); if(k % 300 == 0) ra_print("test");
    }
    ra_hold(0); ra_hurry(1); ra_want("ac.wal", 0, 0, 2); quit = 1; for(int i = 0; i < 3; i++) pthread_join(t[i], NULL);
    if(limit < 1700 * 1024) { printf("fails %d (never room for the thread)\n", fails); return fails != 0; }
    ra_drop(63); ra_want("ac.wal", 0, 0, 2); for(int i = 0; !ra_ready("ac.wal", 0, 0); i++) { thd_sleep(1000); if(ra_lost() || !ra_busy()) ra_want("ac.wal", 0, 0, 2); /* one failed command: its block is dropped, whoever needs it asks again */ if(i > 5000) { printf("never ready\n"); return 1; } }
    int r0 = reads; check(S[0], L[0]); if(reads != r0) { printf("read again\n"); fails++; }
    if(ra_ready("ac.wal", 0, 0)) { printf("not given back\n"); fails++; }
    printf("fails %d, drive errors %d, commands %d\n", fails, errs, reads);
    return fails != 0;
}
