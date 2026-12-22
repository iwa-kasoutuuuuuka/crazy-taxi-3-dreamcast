/* readahead.c - see readahead.h */
#ifndef CT3_HOST                                        /* the PC version of the game reads its files directly, readahead.h */
#include <kos.h>
#include <dc/cdrom.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "readahead.h"

#define SEC    2048
#define BLOCK  64                                       /* sectors: one command, 128 KB. Longer ones would keep music and voices waiting */
#define HEAD   96                                       /* volume descriptors and directories, about 41 sectors now */
#define BLOCKS 224
#define ROOM   (1536 * 1024)                            /* main RAM that is never used for reading ahead */
#define QUIET  100                                      /* ms without anybody else at the drive before the thread begins on its own account */

#define ONCE   (RA_CITY | RA_DRIVER | RA_OLD)
enum { FREE, QUEUED, LOADING, READY };
typedef struct { uint32_t sec, seq; uint64_t left; uint8_t *mem; uint8_t n, state, tag; } block_t;     /* left: sectors nobody has read yet; tag 0 while LOADING = dropped */
typedef struct { char name[24]; uint32_t sec, size; } entry_t;

static block_t B[BLOCKS];
static entry_t *cat;
static int ncat, hurry, hold, stuck, alive, bad, lost, want;       /* want: others at the drive now */
static uint32_t seq, n_ram, n_drive;                    /* sectors given from RAM, read by others themselves */
static uint64_t last_other;
static mutex_t lock = MUTEX_INITIALIZER;
static condvar_t change = COND_INITIALIZER;

int __wrap_cdrom_read_sectors_ex(void *buf, int sector, int n, int mode);

static size_t room(void) {
#ifdef _arch_dreamcast
    return mallinfo().fordblks + (_arch_mem_top - 128 * 1024 - (uint32_t)sbrk(0));
#else
    extern size_t pc_room(void);
    return pc_room();
#endif
}
/* own memory: without the net of diag.c, which would come back here (ra_give) with the lock held */
#ifdef _arch_dreamcast
void *__real_memalign(size_t a, size_t n);
#else
#define __real_memalign memalign
#endif
static void clear(block_t *b) { free(b->mem); b->mem = NULL; b->state = FREE; stuck = 0; }
static block_t *at(uint32_t sec) { for(int i = 0; i < BLOCKS; i++) if(B[i].state && sec - B[i].sec < B[i].n) return &B[i]; return NULL; }
/* sectors from sec on that belong to no block, at most n */
static uint32_t gap(uint32_t sec, uint32_t n) { for(int i = 0; i < BLOCKS; i++) if(B[i].state && B[i].sec > sec && B[i].sec - sec < n) n = B[i].sec - sec; return n; }
static uint64_t bits(uint32_t from, uint32_t n) { return (n >= 64 ? ~0ull : (1ull << n) - 1) << from; }

/* one command for somebody else than the thread; with the lock, gives it back meanwhile */
static int other(void *buf, uint32_t sec, uint32_t n, int mode) {
    want++; mutex_unlock(&lock);
    int r = ra_drive(buf, (int)sec, (int)n, mode);
    mutex_lock(&lock);
    if(!--want) cond_broadcast(&change);
    last_other = timer_ms_gettime64(); n_drive += n;
    return r;
}

int __wrap_cdrom_read_sectors_ex(void *buf, int sector, int count, int mode) {
    uint32_t sec = (uint32_t)sector, n = (uint32_t)count;
    uint8_t *o = buf;
    int r = ERR_OK;
    if(!alive || irq_inside_int()) return ra_drive(buf, sector, count, mode);
    mutex_lock(&lock);
    while(n && r == ERR_OK) {
        block_t *b = at(sec);
        uint32_t m;
        if(b && b->state == READY) {
            uint32_t k = sec - b->sec;
            m = b->n - k; if(m > n) m = n;
            memcpy(o, b->mem + k * SEC, m * SEC); n_ram += m;
            if(b->tag & ONCE) { b->left &= ~bits(k, m); if(!b->left) clear(b); }
        }
        else if(b && (b->state == LOADING || (hurry && !stuck && !hold))) { cond_wait(&change, &lock); continue; }
        else {
            /* not begun: take it out of the list and read it straight to where it belongs, unless only a part is wanted now or it is to be kept */
            if(b && (!(b->tag & ONCE) || b->sec != sec || b->n > n) && (b->mem = __real_memalign(32, b->n * SEC))) {
                b->state = LOADING;
                r = other(b->mem, b->sec, b->n, CDROM_READ_DMA);
                if(r != ERR_OK || !b->tag) clear(b); else b->state = READY;
                cond_broadcast(&change);
                continue;
            }
            if(b) clear(b);
            for(uint32_t p = b ? b->sec + b->n : sec; (b = at(p)) && b->state == QUEUED && b->tag & ONCE && p + b->n <= sec + n; p += b->n) clear(b);
            m = gap(sec, n);
            r = other(o, sec, m, mode);
        }
        sec += m; n -= m; o += m * SEC;
    }
    mutex_unlock(&lock);
    return r;
}

static void *work(void *p) {
    (void)p;
    mutex_lock(&lock);
    for(;;) {
        block_t *b = NULL;
        for(int i = 0; i < BLOCKS; i++) if(B[i].state == QUEUED && (!b || (B[i].tag == RA_DRIVER) > (b->tag == RA_DRIVER) || ((B[i].tag == RA_DRIVER) == (b->tag == RA_DRIVER) && B[i].seq < b->seq))) b = &B[i];
        if(!b || want) { cond_wait(&change, &lock); continue; }
        int wait = hold || (!hurry && b->tag != RA_SCENE && timer_ms_gettime64() - last_other < QUIET);
        if(!wait && (room() < (b->tag & (RA_DRIVER | RA_SCENE) ? ROOM * 2 / 3 : ROOM) + BLOCK * SEC || !(b->mem = __real_memalign(32, b->n * SEC)))) {       /* go on when something has been given back */
            if(!stuck) { stuck = 1; cond_broadcast(&change); }
            wait = 1;
        }
        if(wait) { mutex_unlock(&lock); thd_sleep(20); mutex_lock(&lock); continue; }
        stuck = 0; b->state = LOADING;
        mutex_unlock(&lock);
        int r = ra_drive(b->mem, (int)b->sec, b->n, CDROM_READ_DMA);
        mutex_lock(&lock);
        bad = r == ERR_OK ? 0 : bad + 1;
        if(r != ERR_OK || !b->tag) clear(b); else b->state = READY;     /* after an error whoever needs it tries for himself */
        if(bad > 1) lost = 1;
        if(bad > 1) for(int i = 0; i < BLOCKS; i++) if(B[i].state == QUEUED) clear(&B[i]);      /* the disc is gone: nobody shall wait for all of them, one after the other */
        cond_broadcast(&change);
    }
    return NULL;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
void ra_init(void) {
    CDROM_TOC toc;
    uint32_t base;
    if(alive || (cdrom_read_toc(&toc, false) != ERR_OK && (cdrom_reinit() != ERR_OK || cdrom_read_toc(&toc, false) != ERR_OK)) || !(base = cdrom_locate_data_track(&toc))) return;
    uint8_t *h = memalign(32, HEAD * SEC);
    if(!h) return;
    if(ra_drive(h, (int)(base + 16), HEAD, CDROM_READ_DMA) != ERR_OK || memcmp(h, "\1CD001", 6)) { free(h); return; }
    uint32_t root = le32(h + 158), size = le32(h + 166), from = root + 150 - (base + 16);
    if(from >= HEAD || size > (HEAD - from) * SEC) { free(h); printf("CT3DC: read ahead: the directory is too long\n"); return; }      /* everything as without this file */
    for(int pass = 0; pass < 2; pass++) {
        const uint8_t *d = h + from * SEC;
        int k = 0;
        for(uint32_t i = 0; i + 34 < size; ) {
            uint32_t n = d[i], l = d[i + 32];
            if(!n) { i = (i / SEC + 1) * SEC; continue; }
            if(!(d[i + 25] & 2) && l > 1 && l < sizeof(cat->name) + 2) {
                if(pass) {
                    entry_t *e = &cat[k];
                    uint32_t j = 0;
                    for(; j < l && j < sizeof(e->name) - 1 && d[i + 33 + j] != ';'; j++) { char c = (char)d[i + 33 + j]; e->name[j] = c >= 'A' && c <= 'Z' ? c + 32 : c; }
                    e->name[j] = 0; e->sec = le32(d + i + 2) + 150; e->size = le32(d + i + 10);
                }
                k++;
            }
            i += n;
        }
        ncat = k;
        if(!pass && !(cat = malloc((size_t)(k + 1) * sizeof(*cat)))) { ncat = 0; free(h); return; }
    }
    B[0] = (block_t){ base + 16, seq++, 0, h, HEAD, READY, RA_KEEP };       /* the file system mounts the disc out of this one, too */
    for(int i = 0; i < ncat; i++) if(cat[i].sec < base + 16 + B[0].n && cat[i].sec > base + 16) B[0].n = (uint8_t)(cat[i].sec - (base + 16));
    alive = 1;
    if(!thd_create(true, work, NULL)) alive = 0;
    printf("CT3DC: read ahead: %d files\n", ncat);
}

/* the sectors of a part of a file */
static int span(const char *name, uint32_t off, uint32_t len, uint32_t *first, uint32_t *end, uint32_t *start) {
    for(int i = 0; i < ncat; i++) if(!strcmp(cat[i].name, name)) {
        uint32_t size = cat[i].size;
        if(off >= size) return 0;
        if(!len || len > size - off) len = size - off;
        *start = cat[i].sec; *first = cat[i].sec + off / SEC; *end = cat[i].sec + (off + len + SEC - 1) / SEC;
        return 1;
    }
    return 0;
}
int ra_want(const char *name, uint32_t off, uint32_t len, int tag) {
    uint32_t s, e, start;
    if(!alive || !span(name, off, len, &s, &e, &start)) return 0;
    mutex_lock(&lock);
    while(s < e) {
        block_t *b = at(s);
        if(b) { if(b->tag != RA_KEEP) b->tag = (uint8_t)tag; s = b->sec + b->n; continue; }
        uint32_t n = BLOCK - (s - start) % BLOCK;
        if(n > e - s) n = e - s;
        n = gap(s, n);
        for(b = B; b < B + BLOCKS && b->state; b++) ;
        if(b == B + BLOCKS) break;                      /* too much: the rest is read the usual way */
        *b = (block_t){ s, seq++, bits(0, n), NULL, (uint8_t)n, QUEUED, (uint8_t)tag };
        s += n;
    }
    cond_broadcast(&change);
    mutex_unlock(&lock);
    return 1;
}
int ra_ready(const char *name, uint32_t off, uint32_t len) {
    uint32_t s, e, start;
    if(!alive || !span(name, off, len, &s, &e, &start)) return 0;
    mutex_lock(&lock);
    while(s < e) { const block_t *b = at(s); if(!b || b->state != READY) break; s = b->sec + b->n; }
    mutex_unlock(&lock);
    return s >= e;
}
int ra_busy(void) {
    int n = 0;
    mutex_lock(&lock);
    if(!stuck) for(int i = 0; i < BLOCKS; i++) n |= B[i].state == QUEUED || B[i].state == LOADING;
    mutex_unlock(&lock);
    return n;
}
void ra_drop(int tags) {
    mutex_lock(&lock);
    for(int i = 0; i < BLOCKS; i++) if(B[i].state && B[i].tag & tags) { if(B[i].state == LOADING) B[i].tag = 0; else clear(&B[i]); }
    cond_broadcast(&change);
    mutex_unlock(&lock);
}
/* the program itself has no memory left: gives one block back, the last one in memory first so that one large piece comes free. 0 = there is nothing to give */
int ra_give(void) {
    block_t *b = NULL;
    if(!alive || irq_inside_int()) return 0;
    mutex_lock(&lock);
    for(int i = 0; i < BLOCKS; i++) if(B[i].state == READY) {
        int k = !(B[i].tag & (RA_KEEP | RA_MENU)), o = b && !(b->tag & (RA_KEEP | RA_MENU));
        if(!b || k > o || (k == o && B[i].mem > b->mem)) b = &B[i];
    }
    if(b) { clear(b); cond_broadcast(&change); }
    mutex_unlock(&lock);
    return b != NULL;
}
int ra_lost(void) { mutex_lock(&lock); int r = lost; lost = 0; mutex_unlock(&lock); return r; }
void ra_age(void) { mutex_lock(&lock); for(int i = 0; i < BLOCKS; i++) if(B[i].tag == RA_SCENE) B[i].tag = RA_OLD; mutex_unlock(&lock); }
static void set(int *flag, int on) { mutex_lock(&lock); *flag = on; cond_broadcast(&change); mutex_unlock(&lock); }
void ra_hurry(int on) { set(&hurry, on); }
void ra_hold(int on) { set(&hold, on); }
void ra_print(const char *when) {
    int q = 0, r = 0;
    mutex_lock(&lock);
    for(int i = 0; i < BLOCKS; i++) { if(B[i].state == QUEUED) q += B[i].n; if(B[i].state == READY) r += B[i].n; }
    unsigned long a = n_ram * 2, b = n_drive * 2;
    mutex_unlock(&lock);
    printf("AHEAD %s: in RAM %d KB, to come %d KB; given from RAM %lu KB, read the usual way %lu KB, room %lu KB\n", when, r * 2, q * 2, a, b, (unsigned long)room() / 1024);
}
#else
typedef int readahead_empty;
#endif
