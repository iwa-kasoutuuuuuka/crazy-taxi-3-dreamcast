/* readahead.c - see readahead.h */
#ifndef CT3_HOST                                        /* the PC version of the game reads its files directly, readahead.h */
#include <kos.h>
#include <dc/cdrom.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "readahead.h"
#include "unlz.h"
#if defined(_arch_dreamcast)
#pragma GCC optimize("Os")                              /* only the unpacking has to be fast; 5 KB of RAM */
#endif

#define SEC    2048
#define BLOCK  64                                       /* sectors: one command, 128 KB. Longer ones would keep music and voices waiting */
#define HEAD   64                                       /* volume descriptors and directories, 55 sectors now; twice as many are read if the directory is longer */
#define BLOCKS 224
#define ROOM   (1536 * 1024)                            /* main RAM that is never used for reading ahead */
#define QUIET  100                                      /* ms without anybody else at the drive before the thread begins on its own account */

#define ONCE   (RA_CITY | RA_COMMON | RA_DRIVER | RA_OLD)
enum { FREE, QUEUED, LOADING, READY };
typedef struct { uint32_t sec, seq; uint64_t left; uint8_t *mem; uint8_t n, state, tag, k, zip, easy : 1, grp : 7; int16_t ent; uint32_t from; } block_t;     /* easy: RA_EASY; grp: number in G, 0 = the memory is its own. k sectors at from: where it lies on the disc, zip = packed; ent: in start.lz. left: sectors nobody has read yet; tag 0 while LOADING = dropped */
typedef struct { char name[24]; uint32_t sec, size; } entry_t;
/* start.lz (tools/load/pack.c): blocks of the files that are read ahead, packed, those of one place one after the other; a block may be there several times. Without it everything comes from the files */
typedef struct { uint16_t file; uint8_t unit, n; uint32_t at; } ent_t;       /* file: number in cat; at: sector << 8 | sectors */
static ent_t *ents;
static int nent;
static uint32_t lz_sec, head;                           /* where the drive stands */
static uint8_t *flat; static uint32_t flat_sec; static int flat_busy;      /* the last block of the menus that was read in parts, unpacked */

static block_t B[BLOCKS];
/* In a hurry one command reads several blocks that lie one behind the other on the disc: each command costs 1.8 ms and more, and in start.lz a block is 75 KB on the average. They share one
 * piece of memory, which goes when the last one of them goes */
#define RUN    112                                      /* sectors of such a command. The main thread waits for all of it */
#define RUNS   16                                       /* and blocks */
#define GROUPS 48
static struct { uint8_t *mem; uint16_t refs, k; } G[GROUPS + 1];                  /* 0 = none */
static entry_t *cat;
static int ncat, hurry, hold, eager, stuck, alive, bad, lost, want;       /* want: others at the drive now */
#define LATE 0x40000000u                                /* in seq */
static uint32_t seq, t_sec = 64, t_us = 100000, n_ram, n_drive;                    /* sectors and time of the last commands; sectors given from RAM, read by others themselves */
static uint64_t last_other;
static kthread_t *me; static int first;                 /* the thread; first = it comes before the main thread */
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
/* The place of the three large files of a city (.pvs, .wal, .cl2, 0.3 to 1.4 MB each): as large as they are together where they are largest, 3.1 MB, and there for the whole run of the
 * program. After two or three cities the free memory lay in so many pieces that none of them found room any more (docs/LOAD.md). What a smaller city leaves over is for the voices, and
 * before a drive the files read ahead lie in it */
#define CLAIMS 32
static uint8_t *hall;
static size_t hall_size;
static struct { uint8_t *p; size_t n; } claimed[CLAIMS];
static int in_hall(const uint8_t *p) { return p && p >= hall && p < hall + hall_size; }
static uint8_t *hall_find(size_t n, int blocks) {       /* first fit; blocks = 0: what was read ahead does not count, it can move */
    for(int k = -1; k < CLAIMS + (blocks ? BLOCKS : 0); k++) {
        uint8_t *p = k < 0 ? hall : k < CLAIMS ? claimed[k].p + claimed[k].n : in_hall(B[k - CLAIMS].mem) ? B[k - CLAIMS].mem + B[k - CLAIMS].k * SEC : NULL;
        if(!hall || (k >= 0 && k < CLAIMS && !claimed[k].p) || !p || n > (size_t)(hall + hall_size - p)) continue;
        int ok = 1;
        for(int i = 0; ok && i < CLAIMS; i++) if(claimed[i].p && claimed[i].p < p + n && p < claimed[i].p + claimed[i].n) ok = 0;
        for(int i = 0; ok && blocks && i < BLOCKS; i++) if(in_hall(B[i].mem) && B[i].mem < p + n && p < B[i].mem + B[i].k * SEC) ok = 0;
        if(ok) return p;
    }
    return NULL;
}
static void put(block_t *b) {                           /* its memory */
    if(b->grp) { if(!--G[b->grp].refs) { free(G[b->grp].mem); G[b->grp].mem = NULL; } }
    else if(!in_hall(b->mem)) free(b->mem);
    b->mem = NULL; b->grp = 0;
}
static void clear(block_t *b) { put(b); b->state = FREE; stuck = 0; }
static block_t *at(uint32_t sec) { for(int i = 0; i < BLOCKS; i++) if(B[i].state && sec - B[i].sec < B[i].n) return &B[i]; return NULL; }
/* sectors from sec on that belong to no block, at most n */
static uint32_t gap(uint32_t sec, uint32_t n) { for(int i = 0; i < BLOCKS; i++) if(B[i].state && B[i].sec > sec && B[i].sec - sec < n) n = B[i].sec - sec; return n; }
static uint64_t bits(uint32_t from, uint32_t n) { return (n >= 64 ? ~0ull : (1ull << n) - 1) << from; }

/* the nearest copy in front of the drive */
static void locate(block_t *b) {
    b->from = b->sec; b->k = b->n; b->zip = 0;
    if(b->ent < 0 || !nent) return;
    const ent_t *q = &ents[b->ent];
    uint32_t best = 0xffffffff;
    for(int i = 0; i < nent; i++) if(ents[i].file == q->file && ents[i].unit == q->unit) {
        uint32_t s = lz_sec + (ents[i].at >> 8);
        if(s - head < best) { best = s - head; b->from = s; b->k = (uint8_t)ents[i].at; }
    }
    b->zip = b->k < b->n;
}
static int find_ent(int file, uint32_t unit) { for(int i = 0; i < nent; i++) if(ents[i].file == file && ents[i].unit == unit) return i; return -1; }
/* with the lock, gives it back meanwhile. A damaged block: from now on everything comes from the files */
static int unpack(block_t *b, void *to) {
    const uint8_t *z = b->mem; uint32_t n = b->n * SEC, k = b->k * SEC;
    b->state = LOADING; mutex_unlock(&lock);
    int ok = unlz(to, n, z, k) == n;
    mutex_lock(&lock);
    b->state = READY; cond_broadcast(&change);
    if(!ok) { printf("CT3DC: read ahead: a packed block is damaged\n"); nent = 0; clear(b); }
    return ok;
}

/* What lies in start.lz is in its file, too: when its place cannot be read, nobody waits long for it */
__attribute__((noinline)) static int patience(block_t *const *l, int n) { for(int i = 0; i < n; i++) if(l[i]->from == l[i]->sec) return RA_PATIENCE; return RA_BRIEF; }
/* the thread's command is over. An error: what lay in start.lz is in the list again, from its file; whoever needs the rest tries for himself.  (These are functions of their own because work() and
 * the one below have their places in the cache, places.ld: 32 bytes more there cost 16 KB) */
__attribute__((noinline)) static void over(block_t **l, int n, int r) {
    const int again = r != ERR_OK && patience(l, n) == RA_BRIEF;
    bad = r == ERR_OK ? 0 : again ? bad : bad + 1;
    for(int i = 0; i < n; i++) if(!l[i]->tag || (r != ERR_OK && !again)) clear(l[i]); else if(!again) l[i]->state = READY; else { put(l[i]); l[i]->ent = -1; l[i]->state = QUEUED; stuck = 0; }
}

/* one command for somebody else than the thread; with the lock, gives it back meanwhile */
static int other(void *buf, uint32_t sec, uint32_t n, int mode, int ms) {
    want++; head = sec + n; mutex_unlock(&lock);
    int r = ra_drive_for(buf, (int)sec, (int)n, mode, ms);
    mutex_lock(&lock);
    if(!--want) cond_broadcast(&change);
    last_other = timer_ms_gettime64(); n_drive += n;
    return r;
}
/* b has its memory */
__attribute__((noinline)) static void fetch(block_t *b) {
    b->state = LOADING;
    const int r = other(b->mem, b->from, b->k, CDROM_READ_DMA, patience(&b, 1));
    if(r != ERR_OK || !b->tag) clear(b); else b->state = READY;
    cond_broadcast(&change);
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
            const uint8_t *from = b->mem;
            if(b->zip && m == b->n && !((uintptr_t)o & 3)) { if(!unpack(b, o)) continue; from = NULL; }        /* all of it: straight to its place */
            else if(b->zip) {
                uint8_t *raw = b->tag & ONCE ? __real_memalign(32, b->n * SEC) : NULL;
                if(raw) { if(unpack(b, raw)) { put(b); b->mem = raw; b->zip = 0; b->k = b->n; } else free(raw); continue; }
                if(flat_sec != b->sec) {
                    if(flat_busy) { cond_wait(&change, &lock); continue; }
                    uint32_t s = b->sec;
                    flat_busy = 1; flat_sec = 0;
                    int ok = unpack(b, flat);
                    flat_busy = 0; if(ok) flat_sec = s;
                    cond_broadcast(&change); if(!ok) continue;
                }
                from = flat;
            }
            if(from) memcpy(o, from + k * SEC, m * SEC);
            n_ram += m;
            if(!b->tag) clear(b);                       /* dropped while it was unpacked */
            else if(b->tag & ONCE) { b->left &= ~bits(k, m); if(!b->left) clear(b); }
        }
        else if(b && (b->state == LOADING || (hurry && !stuck && !hold))) { cond_wait(&change, &lock); continue; }
        else {
            /* not begun: take it out of the list and read it straight to where it belongs, unless only a part is wanted now or it is to be kept */
            if(b) locate(b);
            if(b && (b->zip || !(b->tag & ONCE) || b->sec != sec || b->n > n) && (b->mem = __real_memalign(32, b->k * SEC))) {
                fetch(b);                               /* after an error the rest of this loop tries the file itself */
                continue;
            }
            if(b) clear(b);
            for(uint32_t p = b ? b->sec + b->n : sec; (b = at(p)) && b->state == QUEUED && b->tag & ONCE && p + b->n <= sec + n; p += b->n) clear(b);
            m = gap(sec, n);
            r = other(o, sec, m, mode, RA_PATIENCE);
        }
        sec += m; n -= m; o += m * SEC;
    }
    mutex_unlock(&lock);
    return r;
}

/* sums of what the fast start reads (pack.c), behind the table of start.lz */
static struct { uint32_t sec, n, sum; } sums[12]; static int nsum;
static uint32_t sum_of(uint32_t h, const uint8_t *m, uint32_t bytes) { const uint32_t *p = (const void *)m; for(uint32_t i = bytes / 4; i; i--) h = (h << 5 | h >> 27) + *p++; return h; }
/* what has come with block b: 0 = wrong. A part of a file is looked at when all of it is there; with the lock */
static int right(const block_t *b) {
    for(int i = 0; i < nsum; i++) {
        uint32_t s = sums[i].sec, e = s + sums[i].n, h = 0;
        if(b->sec >= e || b->sec + b->n <= s) continue;
        while(s < e) {
            const block_t *q = at(s);
            if(!q || q->state != READY || q->zip) break;
            uint32_t n = q->sec + q->n - s; if(n > e - s) n = e - s;
            h = sum_of(h, q->mem + (s - q->sec) * SEC, n * SEC); s += n;
        }
        if(s == e && h != sums[i].sum) return 0;
    }
    return 1;
}
static void drop(int tags) { for(int i = 0; i < BLOCKS; i++) if(B[i].state && B[i].tag & tags) { if(B[i].state == LOADING) B[i].tag = 0; else clear(&B[i]); } }
/* In a hurry the thread comes before the main thread, which unpacks and builds meanwhile: as its equal it got the processor up to 10 ms after the end of a command, and as late again for
 * the second question the BIOS needs before the drive begins: 10 ms per command lost.  Not for long: a drive that does not begin within RUSH ms (gdrom.c) lets the others go on */
static void rush(int on) { if(on != first) { first = on; thd_set_prio(me, on ? PRIO_DEFAULT - 1 : PRIO_DEFAULT); } }
void ra_slow(void) { if(first && thd_get_current() == me) rush(0); }

static block_t *next(const uint8_t *not) {              /* the queued one whose turn it is */
    block_t *b = NULL;
    for(int i = 0; i < BLOCKS; i++) if(B[i].state == QUEUED && !(not && not[i]) && (!b || (B[i].tag == RA_DRIVER) > (b->tag == RA_DRIVER) || ((B[i].tag == RA_DRIVER) == (b->tag == RA_DRIVER) && B[i].seq < b->seq))) b = &B[i];
    return b;
}
/* b, which has its place, and what comes after it if that is the next on the disc too: with one piece of memory for all of them. How many; 1 = only b, without memory */
__attribute__((cold)) static int run_of(block_t *b, block_t **l) {
    uint8_t in[BLOCKS] = { 0 };
    uint32_t k = b->k, was = head;
    int n = 1, g = 0;
    l[0] = b; in[b - B] = 1;
    for(block_t *q; n < RUNS && (q = next(in)); n++) {
        head = b->from + k; locate(q);
        if(q->from != b->from + k || k + q->k > RUN) break;
        k += q->k; in[q - B] = 1; l[n] = q;
    }
    head = was;
    if(n < 2) return 1;
    uint8_t *m = b->tag & (RA_CITY | RA_COMMON | RA_DRIVER | RA_SCENE) ? hall_find(k * SEC, 1) : NULL;
    if(!m) {
        for(g = 1; g <= GROUPS && G[g].mem; ) g++;
        if(g > GROUPS || room() < ROOM + (size_t)k * SEC || !(m = __real_memalign(32, k * SEC))) return 1;
        G[g].mem = m; G[g].refs = (uint16_t)n; G[g].k = (uint16_t)k;
    }
    for(int i = 0; i < n; i++) { l[i]->mem = m; l[i]->grp = g & 127; m += l[i]->k * SEC; }
    return n;
}

static void *work(void *p) {
    (void)p;
    static block_t *l[RUNS];
    me = thd_get_current();
    mutex_lock(&lock);
    for(;;) {
        if(boot_failed()) { drop(RA_COMMON); cond_broadcast(&change); }        /* nothing beside the setting up any more: everybody reads for himself, in the old order */
        block_t *b = next(NULL);
        int n = 1; uint32_t k = 0;
        if(!b || want) { cond_wait(&change, &lock); continue; }
        int wait = hold || (!hurry && !eager && b->tag != RA_SCENE && timer_ms_gettime64() - last_other < QUIET);
        if(!wait) locate(b);
        l[0] = b; if(!wait && hurry) n = run_of(b, l);
        if(!wait && !b->mem && b->tag & (RA_CITY | RA_COMMON | RA_DRIVER | RA_SCENE)) b->mem = hall_find(b->k * SEC, 1);
        if(!wait && !b->mem && (room() < (b->tag & (RA_DRIVER | RA_SCENE) ? ROOM * 2 / 3 : ROOM) + (size_t)b->k * SEC || !(b->mem = __real_memalign(32, b->k * SEC)))) {       /* go on when something has been given back */
            if(!stuck) { stuck = 1; cond_broadcast(&change); }
            wait = 1;
        }
        if(wait) { mutex_unlock(&lock); thd_sleep(20); mutex_lock(&lock); continue; }
        const int early = boot_fast();
        for(int i = 0; i < n; i++) { l[i]->state = LOADING; k += l[i]->k; }
        stuck = 0; head = b->from + k;
        rush(hurry);
        mutex_unlock(&lock);
        uint64_t t = timer_us_gettime64();
        int r = ra_drive_for(b->mem, (int)b->from, (int)k, CDROM_READ_DMA, patience(l, n));
        t = timer_us_gettime64() - t;
        rush(0);
        mutex_lock(&lock);
        t_sec += k; t_us += (uint32_t)t; if(t_sec > 1024) { t_sec /= 2; t_us /= 2; }
        over(l, n, r);
        if(early) for(int i = 0; i < n; i++) if(l[i]->state == READY && !right(l[i])) { boot_slow("WRONG DATA"); clear(l[i]); }      /* all of the command is READY first: a sum may go over two of its blocks. The logo may have begun: only the wrong one again */
        if(bad > 1) lost = 1;
        if(bad > 1) for(int i = 0; i < BLOCKS; i++) if(B[i].state == QUEUED) clear(&B[i]);      /* the disc is gone: nobody shall wait for all of them, one after the other */
        cond_broadcast(&change);
    }
    return NULL;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
/* the small files main() opens before the first picture lie side by side (tools/load/order.sh), the table of start.lz behind them: one command for all. On a disc in another order each is read by itself as before */
static const block_t *boot_run(void) {
    static const char *const fn[] = { "start.txt", "pad.bin", "pause.pak", "fx.pak", "start.lz" };
    uint32_t lo = ~0u, hi = 0;
    for(int i = 0; i < ncat; i++) for(int k = 0; k < 5; k++) if(!strcmp(cat[i].name, fn[k])) {
        uint32_t n = (cat[i].size + SEC - 1) / SEC;
        if(k == 4 && n > 16) n = 16;
        if(cat[i].sec < lo) lo = cat[i].sec;
        if(cat[i].sec + n > hi) hi = cat[i].sec + n;
    }
    if(hi <= lo || hi - lo > BLOCK || B[1].state) return NULL;
    uint8_t *m = memalign(32, (hi - lo) * SEC);
    if(!m) return NULL;
    if(ra_drive(m, (int)lo, (int)(hi - lo), CDROM_READ_DMA) != ERR_OK) { free(m); return NULL; }
    B[1] = (block_t){ .sec = lo, .seq = seq++, .left = bits(0, hi - lo), .mem = m, .n = (uint8_t)(hi - lo), .k = (uint8_t)(hi - lo), .state = READY, .tag = RA_OLD, .ent = -1 };       /* given back when the menus are asked for */
    return &B[1];
}
/* a wrong letter in the directory: "*" in the table is the sum over all files but those that every build changes */
static uint32_t name_sum(const char *s, uint32_t size) {
    uint32_t h = size;
    if(!strcmp(s, "1st_read.bin") || !strcmp(s, "start.txt") || !strcmp(s, "start.lz")) return 0;
    while(*s) h = (h << 5 | h >> 27) + (uint8_t)*s++ * 0x9E3779B1u;
    return h;
}
static __attribute__((noinline)) int open_lz(const block_t *run) {       /* 0 = wrong data in run. By itself: ra_init has its place in the cache (places.ld), and 8 bytes more there cost 16 KB */
    uint32_t *h, nf, ne, k;
    int c = 0;
    while(c < ncat && strcmp(cat[c].name, "start.lz")) c++;
    if(c == ncat || !(h = memalign(32, 16 * SEC))) return 1;
    /* the table is 9 sectors long */
    int ok = 1;
    if(run && cat[c].sec >= run->sec && cat[c].sec + 16 <= run->sec + run->n) memcpy(h, run->mem + (cat[c].sec - run->sec) * SEC, 16 * SEC);
    else ok = ra_drive(h, (int)cat[c].sec, 16, CDROM_READ_DMA) == ERR_OK;
    if(!ok || h[0] != 0x325a5443 || (k = h[3]) > 16 || (nf = h[1]) > 1024 || (ne = h[2]) > 4096 || 16 + nf * 28 + ne * 8 > k * SEC || !(ents = malloc((ne + 1) * sizeof(*ents)))) { free(h); return !run; }
    const uint8_t *f = (const uint8_t *)(h + 4), *e = f + nf * 28;
    for(uint32_t i = 0; i < ne; i++, e += 8) {
        ent_t *q = &ents[nent];
        memcpy(q, e, 8);
        if(q->file >= nf) continue;
        const uint8_t *g = f + q->file * 28;
        int j = 0;
        while(j < ncat && (strncmp(cat[j].name, (const char *)g, 24) || cat[j].size != le32(g + 24))) j++;
        uint32_t s = q->at >> 8, n = q->at & 255;
        if(j == ncat || !n || n > q->n || q->n > BLOCK || s < k || (s + n) * SEC > cat[c].size || (q->unit * BLOCK + q->n - 1u) * SEC >= cat[j].size) continue;
        q->file = (uint16_t)j; nent++;
    }
    int good = 1;
    const uint8_t *q = (const uint8_t *)(h + 4) + nf * 28 + ne * 8;
    if(q + 8 <= (const uint8_t *)h + k * SEC && le32(q) == 0x314d5553 && le32(q + 4) <= 12 && q + 12 + le32(q + 4) * 32 <= (const uint8_t *)h + k * SEC) {       /* "SUM1": name[20], from, bytes in whole sectors, sum; at last that of all before */
        uint32_t n = le32(q + 4), names = 0;
        good = le32(q + 8 + n * 32) == sum_of(0, (const uint8_t *)h, (uint32_t)(q + 8 + n * 32 - (const uint8_t *)h));
        q += 8;
        for(nsum = 0; good && n; n--, q += 32) if(!strcmp((const char *)q, "*")) names = le32(q + 28); else for(int j = 0; j < ncat; j++) if(!strncmp(cat[j].name, (const char *)q, 20)) { sums[nsum].sec = cat[j].sec + le32(q + 20) / SEC; sums[nsum].n = le32(q + 24) / SEC; sums[nsum++].sum = le32(q + 28); break; }
        for(int j = 0; j < ncat; j++) names -= name_sum(cat[j].name, cat[j].size);
        if(good && run) good = !names && right(run);
    }
    free(h);
    if(!good) { free(ents); ents = NULL; nent = nsum = 0; return !run; }       /* read by itself: as without start.lz */
    lz_sec = cat[c].sec;
    if(!(flat = memalign(32, BLOCK * SEC))) nent = 0;
    printf("CT3DC: read ahead: %d packed blocks\n", nent);
    return 1;
}
/* the fast start failed before anything was used: as if it had never been; the second ra_init() begins from nothing */
static void undo(const char *why) {
    boot_slow(why);
    for(int i = 0; i < 2; i++) if(B[i].state) clear(&B[i]);
    free(cat); cat = NULL; ncat = 0; free(ents); ents = NULL; nent = nsum = 0; free(flat); flat = NULL; free(hall); hall = NULL; hall_size = 0;
}
static int same(const uint8_t *p) { return p[0] == p[7] && p[1] == p[6] && p[2] == p[5] && p[3] == p[4]; }       /* ISO 9660 has these numbers in both orders */
void ra_init(void) {
    CDROM_TOC toc;
    uint32_t base;
    static int again;
    if(!again++) boot_begin(); else if(boot_fast()) return;
    const int fast = boot_fast();
    if(again == 1 && !fast) return;                     /* the slow one: main() comes back for it */
    if(fast && cdrom_reinit() != ERR_OK) { boot_slow("THE RESET FAILED"); return; }         /* the order of the file system: reset, table of contents, one sector, more */
    if(fast && (cdrom_read_toc(&toc, false) != ERR_OK || !cdrom_locate_data_track(&toc))) { boot_slow("NO TABLE OF CONTENTS"); return; }
    if(alive || ncat || (cdrom_read_toc(&toc, false) != ERR_OK && (cdrom_reinit() != ERR_OK || cdrom_read_toc(&toc, false) != ERR_OK)) || !(base = cdrom_locate_data_track(&toc))) return;
    uint8_t *h;
    uint32_t root, size, from, len = HEAD;
    if(fast) {
        if(!(h = memalign(32, SEC))) { boot_slow("NO MEMORY"); return; }
        int ok = ra_drive(h, (int)(base + 16), 1, CDROM_READ_DMA) == ERR_OK && !memcmp(h, "\1CD001", 6) && same(h + 158) && same(h + 166);
        free(h);
        if(!ok || !boot_fast()) { boot_slow("WRONG DATA"); return; }
    }
    for(;; len *= 2) {
        if(!(h = memalign(32, len * SEC))) { boot_slow("NO MEMORY"); return; }
        if(ra_drive(h, (int)(base + 16), (int)len, CDROM_READ_DMA) != ERR_OK || memcmp(h, "\1CD001", 6)) { free(h); boot_slow("WRONG DATA"); return; }
        root = le32(h + 158); size = le32(h + 166); from = root + 150 - (base + 16);
        if(len > HEAD || (from < len && size <= (len - from) * SEC)) break;
        free(h);
    }
    if(from >= len || size > (len - from) * SEC) { free(h); boot_slow("DIRECTORY"); printf("CT3DC: read ahead: the directory is too long\n"); return; }      /* everything as without this file */
    for(int pass = 0; pass < 2; pass++) {
        const uint8_t *d = h + from * SEC;
        int k = 0;
        for(uint32_t i = 0; i + 34 < size; ) {
            uint32_t n = d[i], l = d[i + 32];
            if(!n) { i = (i / SEC + 1) * SEC; continue; }
            if(fast && (!same(d + i + 2) || !same(d + i + 10))) { free(h); undo("WRONG DATA"); return; }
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
        if(!pass && !(cat = malloc((size_t)(k + 1) * sizeof(*cat)))) { ncat = 0; free(h); boot_slow("NO MEMORY"); return; }
    }
    B[0] = (block_t){ .sec = base + 16, .seq = seq++, .mem = h, .n = (uint8_t)len, .k = (uint8_t)len, .state = READY, .tag = RA_KEEP, .ent = -1 };       /* the file system mounts the disc out of this one, too */
    for(int i = 0; i < ncat; i++) if(cat[i].sec < base + 16 + B[0].n && cat[i].sec > base + 16) B[0].n = (uint8_t)(cat[i].sec - (base + 16));
    for(int i = 0; i < ncat; i++) {
        static const char *const ext[3] = { ".cl2", ".pvs", ".wal" };
        size_t l = strlen(cat[i].name), sum = 0;
        if(l < 5 || strcmp(cat[i].name + l - 4, ext[0])) continue;
        for(int k = 0; k < ncat; k++) for(int e = 0; e < 3; e++) if(strlen(cat[k].name) == l && !strncmp(cat[k].name, cat[i].name, l - 4) && !strcmp(cat[k].name + l - 4, ext[e])) sum += (cat[k].size + 95) & ~31u;
        if(sum > hall_size) hall_size = sum;
    }
    if(!hall_size || !(hall = memalign(32, hall_size))) hall_size = 0;
    const block_t *run = fast ? boot_run() : NULL;
    if(!open_lz(run) || (fast && !boot_fast())) { undo("WRONG DATA"); return; }
    boot_ready();
    /* open_lz: behind the place for the large files: the piece of boot_run() is given back.  boot_ready: only now, so that after a failure the file system begins with a reset of its own */
    alive = 1;
    if(!thd_create(true, work, NULL)) alive = 0;
    printf("CT3DC: read ahead: %d files\n", ncat);
}

/* the sectors of a part of a file */
static int span(const char *name, uint32_t off, uint32_t len, uint32_t *first, uint32_t *end, uint32_t *start) {      /* 1 + number in cat */
    for(int i = 0; i < ncat; i++) if(!strcmp(cat[i].name, name)) {
        uint32_t size = cat[i].size;
        if(off >= size) return 0;
        if(!len || len > size - off) len = size - off;
        *start = cat[i].sec; *first = cat[i].sec + off / SEC; *end = cat[i].sec + (off + len + SEC - 1) / SEC;
        return i + 1;
    }
    return 0;
}
int ra_want(const char *name, uint32_t off, uint32_t len, int tag) {
    uint32_t s, e, start, late = tag & RA_LATE ? LATE : 0;
    int c, x, easy = !!(tag & RA_EASY), pack = tag & RA_PACKED || tag != RA_SCENE;
    tag &= 127;
    if(!alive || !(c = span(name, off, len, &s, &e, &start))) return 0;
    mutex_lock(&lock);
    while(s < e) {
        block_t *b = at(s);
        if(b) { if(b->tag != RA_KEEP) b->tag = (uint8_t)tag; if(!late) b->seq &= ~LATE; s = b->sec + b->n; continue; }
        uint32_t n = BLOCK - (s - start) % BLOCK;
        if(n > e - s) n = e - s;
        n = gap(s, n); x = -1;
        if(pack && !((s - start) % BLOCK) && (x = find_ent(c - 1, (s - start) / BLOCK)) >= 0) {      /* scenes: unpacking would cost time while driving */
            if(ents[x].n < n || gap(s, ents[x].n) < ents[x].n) x = -1; else n = ents[x].n;
        }
        for(b = B; b < B + BLOCKS && b->state; b++) ;
        if(b == B + BLOCKS) break;                      /* too much: the rest is read the usual way */
        *b = (block_t){ .sec = s, .seq = seq++ | late, .left = bits(0, n), .n = (uint8_t)n, .k = (uint8_t)n, .state = QUEUED, .tag = (uint8_t)tag, .easy = easy & 1, .ent = (int16_t)x };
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
int ra_coming(const char *name, uint32_t off, uint32_t len) {
    uint32_t s, e, start;
    int r = 0;
    if(!alive || !span(name, off, len, &s, &e, &start)) return 0;
    mutex_lock(&lock);
    while(s < e && !r) { const block_t *b = at(s); if(b) { r = !stuck && (b->state == QUEUED || b->state == LOADING); s = b->sec + b->n; } else s += gap(s, e - s); }
    mutex_unlock(&lock);
    return r;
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
/* The program itself has no memory left for need bytes: gives back what lies side by side and is worth least, so that one piece as large as that comes free (WEST COAST after another city: one
 * after the other from the end it took 40 blocks until 0.3 MB lay in one piece, and the city was read a second time). If there is no such place, one block. 0 = there is nothing to give */
#ifdef _arch_dreamcast
/* free memory in front of (dir < 0) and behind a piece from malloc: its size stands in front of it, bit 0 = the one before is in use; a free one has its size at its end, too. A guess: another thread may be at work there */
static size_t beside(const uint8_t *mem, int dir) {
    const uint32_t *c = (const uint32_t *)(const void *)(mem - 8), top = (uint32_t)sbrk(0);
    if(dir < 0) return c[1] & 1 || c[0] > 16u << 20 ? 0 : c[0];
    uint32_t q = (uint32_t)c + (c[1] & ~3u);
    if(q & 7 || q + 16 > top || q < (uint32_t)c) return 0;
    uint32_t z = *(const uint32_t *)(q + 4) & ~3u;
    if(z < 16 || z > top - q) return 0;
    if(q + z >= top) return z + (_arch_mem_top - 128 * 1024 - top);
    return q + z + 8 > top || *(const uint32_t *)(q + z + 4) & 1 ? 0 : z;
}
#else
#define beside(mem, dir) ((size_t)0)
#endif
static uint32_t worth(const block_t *b) { return b->k * (b->easy ? 2u : b->tag & (RA_KEEP | RA_MENU) ? 6u : hurry ? 4u : 1u); }
/* the piece from malloc a block lies in */
static uint8_t *piece(const block_t *b) { return b->grp ? G[b->grp].mem : b->mem; }
static uint8_t *piece_end(const block_t *b) { return piece(b) + (b->grp ? G[b->grp].k : b->k) * SEC; }
static uint32_t piece_worth(const block_t *b) {         /* ~0 = the drive is still writing to it */
    uint32_t w = 0;
    if(!b->grp) return b->state == READY ? worth(b) : ~0u;
    for(int i = 0; i < BLOCKS; i++) if(B[i].state && B[i].grp == b->grp) { if(B[i].state != READY) return ~0u; w += worth(&B[i]); }
    return w;
}
__attribute__((cold)) int ra_give(size_t need) {
    static uint8_t u[BLOCKS];                           /* one block of each piece, by address */
    uint32_t least = ~0u;
    int n = 0, from = -1, to = -1;
    if(!alive || irq_inside_int()) return 0;
    mutex_lock(&lock);
    for(int i = 0; i < BLOCKS; i++) {
        const block_t *b = &B[i];
        if(b->state < LOADING || !b->mem || in_hall(b->mem)) continue;
        const uint8_t *m = piece(b); int k = n;
        while(k > 0 && piece(&B[u[k - 1]]) > m) k--;
        if(k > 0 && piece(&B[u[k - 1]]) == m) continue;
        memmove(u + k + 1, u + k, (size_t)(n++ - k)); u[k] = (uint8_t)i;
    }
    for(int a = 0; a < n; a++) {
        const uint8_t *m = piece(&B[u[a]]); const size_t front = beside(m, -1);
        uint32_t w = 0;
        for(int c = a; c < n; c++) {
            const uint32_t x = piece_worth(&B[u[c]]);
            const uint8_t *e = piece_end(&B[u[c]]);
            if(x == ~0u || (w += x) >= least) break;
            const size_t gap = beside(piece(&B[u[c]]), 1);
            if((size_t)(e - m) + front + gap >= need + 128) { least = w; from = a; to = c; break; }
            if(c + 1 < n && piece(&B[u[c + 1]]) > e + gap + 128) break;
        }
    }
    if(from < 0) {                                      /* the last one in memory, the menus after everything else */
        int menu = 1;
        for(int k = 0; k < n; k++) { const block_t *b = &B[u[k]]; const int q = !!(b->tag & (RA_KEEP | RA_MENU)); if(q <= menu && piece_worth(b) != ~0u) { from = to = k; menu = q; } }
    }
    for(int k = from; from >= 0 && k <= to; k++) {
        const int g = B[u[k]].grp;
        if(!g) clear(&B[u[k]]);
        else for(int i = 0; i < BLOCKS; i++) if(B[i].state && B[i].grp == g) clear(&B[i]);
    }
    if(from >= 0) cond_broadcast(&change);
    mutex_unlock(&lock);
    return from >= 0;
}
void *ra_claim(size_t n) {
    int c = 0;
    uint8_t *p = NULL;
    n = (n + 31) & ~(size_t)31;
    mutex_lock(&lock);
    while(c < CLAIMS && claimed[c].p) c++;
    if(n && c < CLAIMS && (p = hall_find(n, 0))) {
        claimed[c].p = p; claimed[c].n = n;             /* from here on the thread puts nothing there */
        for(int i = 0; i < BLOCKS; i++) {
            block_t *b = &B[i];
            while(in_hall(b->mem) && b->mem < p + n && p < b->mem + b->k * SEC) {
                if(b->state == LOADING) { cond_wait(&change, &lock); continue; }
                uint8_t *q = room() < (size_t)b->k * SEC + 256 * 1024 ? NULL : __real_memalign(32, b->k * SEC);
                if(q) { memcpy(q, b->mem, b->k * SEC); b->mem = q; } else { b->mem = NULL; b->state = QUEUED; stuck = 0; cond_broadcast(&change); }      /* no room now: it is read again when there is some. Nobody would ask for it a second time */
            }
        }
    }
    mutex_unlock(&lock);
    return p;
}
int ra_lend(void *p) {
    int r = 0;
    if(!in_hall(p)) return 0;
    mutex_lock(&lock);
    for(int i = 0; i < CLAIMS; i++) if(claimed[i].p == p) { claimed[i].p = NULL; r = 1; }
    stuck = 0; cond_broadcast(&change); mutex_unlock(&lock);
    return r;
}
void *ra_spare(size_t n, size_t left) { return left && room() < n + left ? NULL : __real_memalign(32, n); }
int ra_lost(void) { mutex_lock(&lock); int r = lost; lost = 0; mutex_unlock(&lock); return r; }
void ra_age(void) { mutex_lock(&lock); for(int i = 0; i < BLOCKS; i++) if(B[i].tag == RA_SCENE) B[i].tag = RA_OLD; mutex_unlock(&lock); }
static void set(int *flag, int on) { mutex_lock(&lock); *flag = on; cond_broadcast(&change); mutex_unlock(&lock); }
void ra_hurry(int on) { set(&hurry, on); }
void ra_hold(int on) { set(&hold, on); }
void ra_eager(int on) { set(&eager, on); }
uint32_t ra_mark(void) { return seq; }
float ra_time(uint32_t mark) {
    uint32_t n = 0;
    mutex_lock(&lock);
    if(!stuck) for(int i = 0; i < BLOCKS; i++) if((B[i].state == QUEUED || B[i].state == LOADING) && B[i].seq < mark) n += B[i].k;
    float r = (float)n * (float)t_us * 1e-6f / (float)t_sec;
    mutex_unlock(&lock);
    return r;
}
void ra_print(const char *when) {
    int q = 0, r = 0;
    mutex_lock(&lock);
    for(int i = 0; i < BLOCKS; i++) { if(B[i].state == QUEUED) q += B[i].n; if(B[i].state == READY) r += B[i].k; }
    unsigned long a = n_ram * 2, b = n_drive * 2;
    mutex_unlock(&lock);
    printf("AHEAD %s: in RAM %d KB, to come %d KB; given from RAM %lu KB, read the usual way %lu KB, room %lu KB\n", when, r * 2, q * 2, a, b, (unsigned long)room() / 1024);
}
#else
typedef int readahead_empty;
#endif
