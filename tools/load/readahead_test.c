/* readahead.c on a PC: three readers against the read-ahead thread, everything compared with the image.  readahead_test IMAGE [SEED [LIMIT_KB]]; test.sh builds and runs it
 * If the image has start.lz, packed blocks are taken from it; in the second half of seed 3 now and then one of them is destroyed. DECODE=1: only unlz.h with damaged data. CLAIM=1: only ra_claim() without room. BADTAB=1: a wrong letter in the table
 * BADSPOT=1: places of start.lz that never can be read, and one command in ten fails.  SEQ=1: the loads of the measuring run one after the other, each command of 1-F fails once
 * Every command: a buffer on 32 bytes, whole sectors of the disc, at most as long as readahead.c says, not over the end of start.lz; its buffer must belong to nobody else while the drive works on it */
#include "kos.h"
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <malloc.h>
#include "readahead.h"
#include "unlz.h"
static uint32_t lz0, lz1, packed; static atomic_int spoil, spoiled; static FILE *img; static uint8_t *all; static uint32_t nsec; static pthread_mutex_t drv = PTHREAD_MUTEX_INITIALIZER; static size_t limit; static atomic_int full; static atomic_int fails, errs, reads, quit;
int __wrap_cdrom_read_sectors_ex(void *b, int s, int n, int mode);
size_t pc_room(void); size_t pc_room(void) { static atomic_uint k; if(full) return full > 1 ? 0 : limit; return ++k / 8 % 4 == 3 ? 0 : limit; }       /* full now and then */
int cdrom_reinit(void) { return 0; } int cdrom_read_toc(CDROM_TOC *t, bool h) { (void)t; (void)h; return 0; } uint32 cdrom_locate_data_track(CDROM_TOC *t) { (void)t; return 45150; }
uint64_t timer_us_gettime64(void) { return timer_ms_gettime64() * 1000; }
void thd_sleep(int ms) { struct timespec t = { 0, ms * 20000L }; nanosleep(&t, NULL); }
void *thd_create(bool d, void *(*f)(void *), void *a) { static pthread_t t; (void)d; pthread_create(&t, NULL, f, a); return &t; }
uint64_t timer_ms_gettime64(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 50000 + (uint64_t)t.tv_nsec / 20000; }
/* FAST=1: the fast start until something goes wrong */
static atomic_int b_fast, b_slow; void boot_begin(void) { b_fast = getenv("FAST") != NULL; } void boot_slow(const char *w) { if(b_fast) { printf("slow: %s\n", w); b_fast = 0; b_slow = 1; } }
int boot_fast(void) { return b_fast; } int boot_failed(void) { return b_slow && b_slow++ < 9; } void boot_ready(void) {}
static atomic_int badspot, spotted; static int seq, seq_cmd, seq_fail = -1, seq_n; static struct { uint32_t s, n; } seq_c[64];
static int spot(uint32_t s, uint32_t n) { for(uint32_t k = s; k < s + n; k++) if(k >= lz0 + 16 && k < lz1 && (k - lz0) % 700 < 2) return 1; return 0; }
int ra_drive(void *b, int s, int n, int mode);
int ra_drive_for(void *b, int s, int n, int mode, int ms);
int ra_drive_for(void *b, int s, int n, int mode, int ms) {
    int r = 0; const uint8_t *const from = all + (size_t)(s - 45150) * 2048; const size_t len = (size_t)n * 2048;
    pthread_mutex_lock(&drv);
    if(s < 45150 || n < 1 || (uint32_t)(s - 45150 + n) > nsec) { printf("outside: %d %d\n", s, n); exit(1); }
    if((mode != CDROM_READ_DMA && mode != CDROM_READ_PIO) || (uintptr_t)b & 31 || n > (b_fast || (uint32_t)s < 45150 + 200 ? 256 : 200) || ((uint32_t)s < lz1 && (uint32_t)(s + n) > lz1) || (n > 112 && (uint32_t)s >= lz0 + 16 && (uint32_t)s < lz1)) { printf("bad arguments: %p %d %d %d\n", b, s, n, mode); exit(1); }
    memset(b, 0xEE, len);                               /* freed memory: the address sanitizer */
    if(seq) { if(seq_n < 64) { seq_c[seq_n].s = (uint32_t)s; seq_c[seq_n].n = (uint32_t)n; } seq_n++; if(seq_cmd++ == seq_fail) r = ERR_SYS; }
    else if(badspot && spot((uint32_t)s, (uint32_t)n)) { r = ERR_SYS; spotted++; }
    else if(!full && rand() % (badspot ? 10 : 200) == 0) { r = ERR_SYS; errs++; }
    if(seq) { struct timespec t = { 0, 20000L * (r ? ms : 2 + n * 65 / 100) }; nanosleep(&t, NULL); } else thd_sleep(r && badspot ? ms / 10 : 1 + n / 16);
    reads++;
    for(size_t i = 0; i < len; i += 64) if(((uint8_t *)b)[i] != 0xEE) { printf("somebody wrote into the buffer of a command: %d %d at %zu\n", s, n, i); exit(1); }
    if(!r) memcpy(b, from, len);
    if((uint32_t)s >= lz0 + 16 && (uint32_t)s < lz1) { packed++; if(spoil && rand() % 20 == 0) { memset(b, 0xEE, len); spoiled++; } }
    pthread_mutex_unlock(&drv);
    return r;
}
int ra_drive(void *b, int s, int n, int mode) { return ra_drive_for(b, s, n, mode, 700); }
static const char *const F[] = { "ac.wal", "ac.pak", "ac.cl2", "ac.prp", "ac.trf", "ac.cam", "ac.sky", "ac.gam" };
static uint32_t S[8], L[8];
/* unlz.h must never read or write outside, whatever it gets (address sanitizer), and undamaged blocks must come out */
static int decode(void) {
    const uint32_t *h = (const void *)(all + (lz0 - 45150) * 2048);
    const uint8_t *e = (const uint8_t *)(h + 4) + h[1] * 28; uint8_t *o = malloc(131072); int good = 0, bad = 0;
    for(uint32_t i = 0; i < h[2]; i++, e += 8) {
        uint32_t at, n = e[3]; memcpy(&at, e + 4, 4); uint32_t k = at & 255; at >>= 8;
        if(k == n || lz0 + at + k > 45150 + nsec) continue;
        uint8_t *z = malloc(k * 2048); memcpy(z, all + (size_t)(lz0 - 45150 + at) * 2048, k * 2048);
        if(unlz(o, 131072, z, k * 2048) != n * 2048) { printf("block %u\n", i); return 1; }
        for(int r = 0; r < 40; r++) { for(int q = 1 + rand() % 8; q; q--) z[rand() % 3 ? (uint32_t)rand() % (k * 2048) : (uint32_t)rand() % 8] ^= (uint8_t)(1 << rand() % 8); uint8_t *t = malloc(n * 2048); if(unlz(t, n * 2048, z, k * 2048)) good++; else bad++; free(t); }
        free(z);
    }
    printf("damaged blocks: %d noticed, %d not (only the bytes differ)\n", bad, good); free(o); return 0;
}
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
/* a file of the directory */
static uint32_t find(const char *name, uint32_t *n) {
    const uint8_t *p = all + 16 * 2048, *d; uint32_t root, size; memcpy(&root, p + 158, 4); memcpy(&size, p + 166, 4); d = all + (root - 45000) * 2048;
    for(uint32_t k = 0; k < size; k += d[k]) { if(!d[k]) { k = (k / 2048 + 1) * 2048; if(k >= size || !d[k]) break; } if(!strncasecmp((const char *)d + k + 33, name, strlen(name))) { uint32_t s; memcpy(&s, d + k + 2, 4); memcpy(n, d + k + 10, 4); return s + 150; } }
    return 0;
}
static int seq_load(int leg) {                          /* viewer.c ahead_load ... ahead_end: asks as it does, takes the files as main() does. ms */
    static const char *const L[9] = { "sa", "ac", "lv", "x1f", "x1a", "x2i", "x1c", "x1h", "x3b" };
    static const char *const A[] = { "%s.sky", "%s.cam", "%s.pak", "%s.zon", "%s.pvs", "%s.wal", "%s.cl2", "%s.lit", "%s.gam", "%s.trf", "%s.prp", "%s.run" };
    const char *w[40]; char fn[16][16]; int n = 0, k = 0, town = strlen(L[leg]) == 2;
    ra_drop(RA_SCENE | RA_OLD); ra_hurry(1); ra_drop(RA_CITY | (town ? 0 : RA_COMMON)); ra_drop(RA_DRIVER);
#define W(name, len, tag) do { if(ra_want(name, 0, len, tag)) w[n++] = name; } while(0)
    W("ja_load.pak", 0, RA_COMMON); if(town) W("traf.snd", 0, RA_COMMON); else W("x03020000.str", 0, RA_CITY);
    W("hud.pak", 0, RA_MENU); W("ja_hud.pak", 0, RA_MENU);
    for(int i = 0; i < 12; i++) { snprintf(fn[k], 16, A[i], L[leg]); W(fn[k], town && i == 2 ? 3 << 20 : 0, RA_CITY); k++; }
    if(town || leg == 3) W("trafcar.pak", 0, RA_COMMON); W("stage.pak", 0, RA_CITY);
    W("car08.pak", 0, RA_DRIVER); W("d00.pak", 0, RA_DRIVER); W("eng_axel.snd", 0, RA_DRIVER);
    uint64_t t = timer_ms_gettime64();
    for(int i = n - 3, j = 0; j < n; j++, i = i + 1 < n ? i + 1 : 0) {
        uint32_t len, s = find(w[i], &len); len = (len + 2047) / 2048; if(!s) { printf("no %s\n", w[i]); fails++; continue; }
        if(town && strstr(w[i], ".pak") && len > 1536) len = 1536;
        for(uint32_t o = 0; o < len; o += 200) check(s + o, len - o < 200 ? len - o : 200);
    }
    int ms = (int)(timer_ms_gettime64() - t);
    ra_hurry(0); ra_drop(RA_DRIVER | RA_CITY | RA_COMMON | RA_MENU);
    return ms;
}
static int sequence(void) {
    int cmds[9], good = 0, worst = 0;
    full = 1; seq = 1;
    for(int leg = 0; leg < 9; leg++) { seq_cmd = seq_n = 0; int ms = seq_load(leg); cmds[leg] = seq_cmd; uint32_t sum = 0; for(int i = 0; i < seq_n && i < 64; i++) sum += seq_c[i].n; printf("load %d: %d commands, %u KB, %d ms\n", leg, seq_cmd, sum * 2, ms); if(leg == 3) good = ms; }
    for(int i = 0; i < 4; i++) { int ms = seq_load(3); if(ms < good) good = ms; }
    for(int k = 0; k < cmds[3]; k++) { for(int leg = 0; leg < 3 && k < 2; leg++) seq_load(leg); seq_cmd = seq_n = 0; seq_fail = k; int ms = seq_load(3); seq_fail = -1; uint32_t sum = 0; for(int i = 0; i < seq_n && i < 64; i++) sum += seq_c[i].n; printf("1-F, command %d (%u, %u sectors) fails for good: + %d ms, %u KB, %d commands\n", k, seq_c[k].s, seq_c[k].n, ms - good, sum * 2, seq_n); if(ms - good > worst) worst = ms - good; }
    printf("fails %d, 1-F %d ms, longest delay %d ms\n", fails, good, worst);
    return fails != 0;
}
int main(int c, char **v) {
    if(c < 2 || !(img = fopen(v[1], "rb"))) return 2;
    unsigned sd = c > 2 ? (unsigned)atoi(v[2]) : 1; srand(sd);
    fseek(img, 0, SEEK_END); nsec = (uint32_t)(ftell(img) / 2048); rewind(img); all = malloc((size_t)nsec * 2048); if(!all || fread(all, 2048, nsec, img) != nsec) return 2;
    limit = (size_t)(c > 3 ? atoi(v[3]) : 6000) * 1024;
    { const uint8_t *p = all + 16 * 2048, *d; uint32_t root, size; memcpy(&root, p + 158, 4); memcpy(&size, p + 166, 4); d = all + (root - 45000) * 2048;
      for(uint32_t k = 0; k < size; k += d[k]) { if(!d[k]) { k = (k / 2048 + 1) * 2048; if(k >= size || !d[k]) break; } if(!strncasecmp((const char *)d + k + 33, "start.lz", 8)) { memcpy(&lz0, d + k + 2, 4); memcpy(&lz1, d + k + 10, 4); lz0 += 150; lz1 = lz0 + lz1 / 2048; } } }
    printf("start.lz: %u to %u\n", lz0, lz1);
    if(getenv("DECODE")) return lz0 ? decode() : 2;
    if(getenv("BADTAB") && lz0) all[(size_t)(lz0 - 45150) * 2048 + 16] ^= 1;       /* the table of start.lz came wrong, also in the slow start: everything has to come from the files */
    ra_init(); if(b_fast) printf("fast\n"); ra_init();
    for(int i = 0; i < 8; i++) {                        /* the same directory by hand */
        const uint8_t *p = all + 16 * 2048, *d; uint32_t root = p[158] | p[159] << 8 | p[160] << 16, size = p[166] | p[167] << 8 | p[168] << 16; d = all + (root - 45000) * 2048;
        for(uint32_t k = 0; k < size; ) { uint32_t n = d[k]; if(!n) { k = (k / 2048 + 1) * 2048; continue; } char nm[40] = ""; memcpy(nm, d + k + 33, d[k + 32]); if(!strncasecmp(nm, F[i], strlen(F[i]))) { S[i] = (d[k + 2] | d[k + 3] << 8 | d[k + 4] << 16) + 150; L[i] = ((d[k + 10] | d[k + 11] << 8 | d[k + 12] << 16) + 2047) / 2048; } k += n; }
        if(S[i] - 45150 + L[i] > nsec) { L[i] = S[i] - 45150 < nsec ? nsec - (S[i] - 45150) : 1; if(S[i] - 45150 >= nsec) { S[i] = 45150 + 100; } }
        printf("%s %u %u\n", F[i], S[i], L[i]);
    }
    if(getenv("CLAIM")) {                               /* the place for the large files is taken while there is no other room for what was read ahead into it: it must be read again by itself */
        size_t n = 8 << 20; void *p;
        full = 1; ra_hurry(1);
        while(n && !(p = ra_claim(n))) n -= 32768;      /* all of it */
        if(!n) { printf("no place\n"); return 1; }
        ra_lend(p); ra_want("ac.wal", 0, 0, 2);
        for(int i = 0; i < 3000 && !ra_ready("ac.wal", 0, 0); i++) thd_sleep(50);
        int was = ra_ready("ac.wal", 0, 0);
        full = 2; p = ra_claim(n); int gone = p && !ra_ready("ac.wal", 0, 0); ra_lend(p); full = 1;
        for(int i = 0; i < 3000 && !ra_ready("ac.wal", 0, 0); i++) thd_sleep(50);
        int again = ra_ready("ac.wal", 0, 0);
        printf("claim of %lu KB: %s, %s, %s\n", (unsigned long)(n >> 10), was ? "ready" : "NOT READY", gone ? "thrown out" : "NOT THROWN OUT", again ? "read again" : "NOT READ AGAIN");
        check(S[0], L[0]);
        return fails || !was || !gone || !again;
    }
    if(getenv("SEQ")) return sequence();
    badspot = getenv("BADSPOT") != NULL;
    pthread_t t[3]; for(int i = 0; i < 3; i++) pthread_create(&t[i], NULL, reader, (void *)(size_t)(sd * 10 + i));
    struct { uint8_t *p, v; size_t n; } C[8] = { 0 }; int claims = 0, lent = 0;      /* pieces of the room for large files: nobody may write to them between ra_claim and ra_lend */
    for(int k = 0; k < 1500; k++) {
        if(rand() % 6 == 0) {
            int c = rand() % 8;
            if(C[c].p) { for(size_t i = 0; i < C[c].n; i++) if(C[c].p[i] != (uint8_t)(C[c].v + i * 7)) { printf("claimed piece was written to\n"); fails++; break; } if(!ra_lend(C[c].p)) { printf("not taken back\n"); fails++; } C[c].p = NULL; lent++; }
            else if((C[c].p = ra_claim(C[c].n = 1 + (size_t)rand() % (rand() % 2 ? 66000 : 1400000)))) { C[c].v = (uint8_t)++claims; for(size_t i = 0; i < C[c].n; i++) C[c].p[i] = (uint8_t)(C[c].v + i * 7); }
        }
        if(k == 750 && sd == 3) spoil = 1;
        int f = rand() % 8; uint32_t o = rand() % 4 ? 0 : (uint32_t)rand() % (L[f] * 2048), n = rand() % 3 ? 0 : 1 + (uint32_t)rand() % 700000;
        ra_want(F[f], o, n, rand() % 9 ? 1 << rand() % 5 : RA_COMMON);
        if(rand() % 4 == 0) ra_drop(1 << rand() % 7);
        if(rand() % 7 == 0) for(int i = rand() % 6; i; i--) ra_give((size_t)rand() % 400000);
        if(rand() % 6 == 0) ra_age();
        if(rand() % 5 == 0) ra_hurry(rand() % 2);
        if(rand() % 9 == 0) ra_hold(rand() % 3 == 0);
        thd_sleep(rand() % 300); if(k % 300 == 0) ra_print("test");
    }
    if(ra_claim(64 << 20)) { printf("claimed too much\n"); fails++; }
    if(!claims || !lent || ra_lend(&claims)) { printf("claims %d, lent %d\n", claims, lent); fails++; }
    for(int c = 0; c < 8; c++) if(C[c].p) ra_lend(C[c].p);
    badspot = 0; ra_hold(0); ra_hurry(1); ra_want("ac.wal", 0, 0, 2); quit = 1; for(int i = 0; i < 3; i++) pthread_join(t[i], NULL);
    if(limit < 1700 * 1024) { printf("fails %d (never room for the thread)\n", fails); return fails != 0; }
    ra_drop(127); ra_want("ac.wal", 0, 0, 2); for(int i = 0; !ra_ready("ac.wal", 0, 0); i++) { thd_sleep(1000); if(ra_lost() || !ra_busy()) ra_want("ac.wal", 0, 0, 2); /* one failed command: its block is dropped, whoever needs it asks again */ if(i > 5000) { printf("never ready\n"); return 1; } }
    int r0 = reads; check(S[0], L[0]); if(reads != r0) { printf("read again\n"); fails++; }
    if(ra_ready("ac.wal", 0, 0)) { printf("not given back\n"); fails++; }
    printf("fails %d, drive errors %d, commands %d, packed %u, spoiled %d, bad places %d\n", fails, errs, reads, packed, spoiled, spotted);
    return fails != 0;
}
