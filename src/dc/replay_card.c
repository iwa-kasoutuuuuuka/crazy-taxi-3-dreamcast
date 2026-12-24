/* replay_card.c - replay_card.h と docs/REPLAY2.md を参照 */
#include <kos.h>
#include <dc/maple.h>
#include <dc/maple/vmu.h>
#include <dc/vmufs.h>
#include <dc/vmu_pkg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "progress.h"
#include "replay_card.h"

#define FREE_BLK 0xfffcu
#define LAST_BLK 0xfffau
#define DIR_MAX  16                                               /* 目次のブロック数の上限(普通は13) */
#define SAVE_ONE 4                                                /* CT3_SAVE.A と .B の1本分 */
#define SLOW_MS 400                                               /* 1ブロックにこれより長くかかったら、カードが替わっていないか調べる */
_Static_assert(sizeof(vmu_root_t) == 512 && sizeof(vmu_dir_t) == 32 && sizeof(vmu_hdr_t) == 128, "memory card layout");

enum { OP_LIST, OP_SAVE, OP_LOAD, OP_DELETE };
/* st: 0 空き、1 スレッドが使用中、2 済み。1 の間、B に触るのはスレッドだけ(done と cancel を除く) */
static struct { int op, slot; char name[13]; RpyRec rec; uint32_t date; RcErr err; RcList list; uint8_t *buf; size_t len; } B;
static int st, done, total, cancel;

/* ================= スレッド側 ================= */
static struct { vmu_root_t root; uint16_t fat[256], old[256]; vmu_dir_t dir[DIR_MAX * 16]; uint8_t blk[512], back[512]; } M;
static maple_device_t *V;

static maple_device_t *dev(int slot) { maple_device_t *v = maple_enum_dev(slot >> 1, (slot & 1) + 1); return v && (v->info.functions & MAPLE_FUNC_MEMCARD) ? v : NULL; }
static RcErr gone(RcErr e) { return dev(B.slot) == V ? e : RC_REMOVED; }
static int rd(unsigned b, void *to) { return b < 256 && (vmu_block_read(V, (uint16_t)b, to) == 0 || (thd_sleep(20), dev(B.slot) == V && vmu_block_read(V, (uint16_t)b, to) == 0)); }
static int isStopped(void) { return __atomic_load_n(&cancel, __ATOMIC_RELAXED); }
static void step(void) { __atomic_store_n(&done, done + 1, __ATOMIC_RELAXED); }

static RcErr mount(void) {
    unsigned i;
    if(!(V = dev(B.slot))) return RC_NOCARD;
    if(!rd(255, &M.root)) return gone(RC_IO);
    for(i = 0; i < 16; i++) if(M.root.magic[i] != 0x55) return RC_FORMAT;
    if(M.root.fat_size != 1 || M.root.fat_loc > 255 || M.root.dir_size < 1 || M.root.dir_size > DIR_MAX || M.root.dir_loc > 255 || M.root.dir_loc + 1 < M.root.dir_size || M.root.blk_cnt < 1 || M.root.blk_cnt > 241) return RC_FORMAT;
    if(!rd(M.root.fat_loc, M.fat)) return gone(RC_IO);
    for(i = 0; i < M.root.dir_size; i++) if(!rd(M.root.dir_loc - i, M.dir + 16 * i)) return gone(RC_IO);
    memcpy(M.old, M.fat, sizeof M.old);
    return RC_OK;
}
static int entries(void) { return M.root.dir_size * 16; }
static int find(const char *name) { for(int i = 0; i < entries(); i++) if(M.dir[i].filetype && !strncmp(M.dir[i].filename, name, 12)) return i; return -1; }
static int freeBlocks(void) { int n = 0; for(int i = 0; i < M.root.blk_cnt; i++) n += M.fat[i] == FREE_BLK; return n; }
static int room(void) {                                           /* まだ無い分を残す。1本が大きければ (まれに 5)、もう1本も同じになる分を残す */
    int n = freeBlocks(), a = find("CT3_SAVE.A"), b = find("CT3_SAVE.B"), sa = a < 0 ? 0 : M.dir[a].filesize, sb = b < 0 ? 0 : M.dir[b].filesize, one = sa > sb ? sa : sb;
    if(one < SAVE_ONE) one = SAVE_ONE;
    n -= 2 * one - sa - sb; return n < 0 ? 0 : n;
}
/* ファイルのブロックを順に list へ。目次の長さと合わなければ 0 */
static int chain(const vmu_dir_t *d, uint8_t *list) {
    unsigned b = d->firstblk; int n;
    if(d->filesize < 1 || d->filesize > M.root.blk_cnt) return 0;
    for(n = 0; n < d->filesize; n++) { if(b >= M.root.blk_cnt || M.fat[b] == FREE_BLK) return 0; list[n] = (uint8_t)b; b = M.fat[b]; }
    return b == LAST_BLK ? n : 0;
}
static RcErr headOf(const RpyHead *h, size_t room_bytes) {
    if(memcmp(h->magic, "CTRP", 4)) return RC_BROKEN;
    if(h->version > 1) return RC_NEWER;
    return h->version != 1 || h->size < RPY_HEAD || h->size > room_bytes || h->blocks < 1 || h->end < h->first ? RC_BROKEN : RC_OK;
}
static RcErr doList(void) {
    RcList *L = &B.list; uint8_t bl[256]; RcErr e;
    memset(L, 0, sizeof *L);
    if((e = mount()) != RC_OK) return e;
    L->free_blocks = freeBlocks(); L->room = room();
    for(int i = 0; i < entries(); i++) {
        const vmu_dir_t *d = &M.dir[i]; RcItem *q; RpyHead h; int car, rider, stage, night;
        if(!d->filetype || strncmp(d->filename, "CT3RPY.", 7)) continue;
        if(isStopped()) return RC_CANCEL;
        if(L->count == RC_ITEMS) { L->more++; continue; }
        q = &L->item[L->count++]; memcpy(q->name, d->filename, 12); q->blocks = d->filesize; q->stage = -1; q->err = RC_BROKEN;
        if(chain(d, bl) < 3) continue;
        if(!rd(bl[1], M.blk)) { if(dev(B.slot) != V) return RC_REMOVED; continue; }
        memcpy(&h, M.blk + RC_HDR - 512, sizeof h);
        if((q->err = headOf(&h, (size_t)d->filesize * 512 - RC_HDR)) != RC_OK) continue;
        rcUnpack(h.user, &car, &rider, &stage, &night, &q->date);
        q->ticks = (int)(h.end - h.first); q->city = h.city < 0 || h.city > 2 ? 0 : h.city; q->score = h.score; q->car = car; q->rider = rider; q->stage = stage; q->night = night;
    }
    return RC_OK;
}
static uint16_t crc16(uint16_t n, const uint8_t *p, size_t len) {         /* vmu_pkg.c と同じ */
    while(len--) { n ^= (uint16_t)(*p++ << 8); for(int c = 0; c < 8; c++) n = (uint16_t)(n & 0x8000 ? n << 1 ^ 0x1021 : n << 1); }
    return n;
}
/* ファイルの i 番目のブロックを M.blk に作る */
static void piece(const vmu_hdr_t *h, int i) {
    size_t at = (size_t)i * 512, k = 0; const uint8_t *icon; prog_icon(&icon);
    memset(M.blk, 0, 512);
    if(at < sizeof *h) { memcpy(M.blk, h, sizeof *h); k = sizeof *h; }
    if(at + k < RC_HDR) { size_t n = RC_HDR - at - k; if(n > 512 - k) n = 512 - k; memcpy(M.blk + k, icon + at + k - sizeof *h, n); k += n; }
    if(k < 512) rpySaveRead(&B.rec, at + k - RC_HDR, M.blk + k, 512 - k);
}
/* まだ同じカードで、誰も FAT と目次を変えていないか */
static RcErr same(void) {
    if(dev(B.slot) != V) return RC_REMOVED;
    if(!rd(M.root.fat_loc, M.back)) return gone(RC_IO);
    if(memcmp(M.back, M.old, 512)) return RC_CHANGED;
    for(int i = 0; i < M.root.dir_size; i++) {
        if(!rd(M.root.dir_loc - (unsigned)i, M.back)) return gone(RC_IO);
        if(memcmp(M.back, M.dir + 16 * i, 512)) return RC_CHANGED;
    }
    return RC_OK;
}
static int wr1(unsigned b, const void *from) { return dev(B.slot) == V && vmu_block_write(V, (uint16_t)b, from) == 0 && rd(b, M.back) && !memcmp(M.back, from, 512); }      /* 書いて、読んで確かめる */
static int wr(unsigned b, const void *from) {
    for(int k = 0; k < 3 && dev(B.slot) == V; k++) if(wr1(b, from)) return 1;
    return 0;
}
static RcErr doSave(void) {
    static vmu_hdr_t h; const uint8_t *icon; const RpyRec *r = &B.rec; const size_t len = rpySaveSize(r); const int n = rcBlocks(len); uint8_t bl[256]; int i, k, e, car, rider, stage, night; uint32_t date; RcErr err; vmu_dir_t *d; vmu_dir_t keep[16];
    static const char *const city[3] = { "WEST COAST", "GLITTER OASIS", "SMALL APPLE" };
    if(!len || n > 255) return RC_FULL;
    if((err = mount()) != RC_OK) return err;
    if(n > room()) return RC_FULL;
    for(e = 0; e < entries() && M.dir[e].filetype; e++) {}
    if(e == entries()) return RC_FULL;
    for(i = 0; i < 1000; i++) { memcpy(B.name, "CT3RPY.", 7); B.name[7] = (char)('0' + i / 100); B.name[8] = (char)('0' + i / 10 % 10); B.name[9] = (char)('0' + i % 10); B.name[10] = 0; if(find(B.name) < 0) break; }
    if(i == 1000) return RC_FULL;
    for(k = 0, i = M.root.blk_cnt - 1; i >= 0 && k < n; i--) if(M.fat[i] == FREE_BLK) bl[k++] = (uint8_t)i;       /* データは上から(KallistiOS と同じ) */
    if(k < n) return RC_FULL;
    /* 見出し */
    rcUnpack(r->user, &car, &rider, &stage, &night, &date);
    memset(&h, 0, sizeof h); memset(h.desc_short, ' ', sizeof h.desc_short); memset(h.desc_long, ' ', sizeof h.desc_long);
    memcpy(h.desc_short, "CRAZY TAXI 3", 12);
    { char s[48]; int t = (int)rpyRecTicks(r) / 60; k = snprintf(s, sizeof s, "REPLAY %s %d:%02d", stage >= 0 ? "CRAZY X" : city[r->city < 0 || r->city > 2 ? 0 : r->city], t / 60, t % 60); memcpy(h.desc_long, s, (size_t)(k > 32 ? 32 : k)); }
    strcpy(h.app_id, "CT3DC REPLAY"); h.icon_cnt = 1; h.data_len = (uint32_t)len; memcpy(h.icon_pal, prog_icon(&icon), sizeof h.icon_pal);
    { uint16_t c = 0; size_t all = RC_HDR + len; for(i = 0; i < n; i++) { size_t q = all - (size_t)i * 512; if(isStopped()) return RC_CANCEL; piece(&h, i); c = crc16(c, M.blk, q > 512 ? 512 : q); } h.crc = c; }
    /* 中身。まだどこからも指されていない */
    for(i = 0; i < n; i++) {
        uint64_t t0; int good, tries = 0;
        if(isStopped()) return RC_CANCEL;
        do {
            t0 = timer_ms_gettime64(); piece(&h, i); good = wr1(bl[i], M.blk);
            if((!good || timer_ms_gettime64() - t0 > SLOW_MS) && (err = same()) != RC_OK) return err;       /* 素早い差し替え: 別のカードには書かない */
        } while(!good && ++tries < 3);
        if(!good) return gone(RC_IO);
        step();
    }
    if((err = same()) != RC_OK) return err;
    /* ここから先は止めない: FAT、目次 */
    for(i = 0; i < n; i++) M.fat[bl[i]] = i + 1 < n ? bl[i + 1] : LAST_BLK;
    memcpy(keep, M.dir + e / 16 * 16, sizeof keep);
    d = &M.dir[e]; memset(d, 0, sizeof *d); d->filetype = 0x33; d->firstblk = bl[0]; memcpy(d->filename, B.name, 12); vmufs_dir_fill_time(d); d->timestamp.cent = 0x20; d->filesize = (uint16_t)n; d->dirty = 0;
    if(!wr(M.root.fat_loc, M.fat)) { if(dev(B.slot) == V) wr(M.root.fat_loc, M.old); return gone(RC_IO); }
    if(!wr(M.root.dir_loc - (unsigned)e / 16, M.dir + e / 16 * 16)) {     /* 目次に入らなければ、ブロックを空きに戻す */
        if(dev(B.slot) == V) { wr(M.root.dir_loc - (unsigned)e / 16, keep); wr(M.root.fat_loc, M.old); }
        return gone(RC_IO);
    }
    return RC_OK;
}
static RcErr doDelete(void) {
    uint8_t bl[256]; RcErr err; int e, n;
    if((err = mount()) != RC_OK) return err;
    if((e = find(B.name)) < 0) return RC_GONE;
    if(!(n = chain(&M.dir[e], bl))) return RC_BROKEN;             /* FAT と合わない。ほかのファイルを傷つけないよう、触らない */
    memset(&M.dir[e], 0, sizeof M.dir[e]);                        /* 目次が先: 途中で抜かれても、残るのは使われないブロックだけ */
    if(!wr(M.root.dir_loc - (unsigned)e / 16, M.dir + e / 16 * 16)) return gone(RC_IO);
    while(n > 0) M.fat[bl[--n]] = FREE_BLK;
    return wr(M.root.fat_loc, M.fat) ? RC_OK : gone(RC_IO);
}
static RcErr doLoad(void) {
    uint8_t bl[256]; RpyHead h; RcErr err; int e, n;
    if((err = mount()) != RC_OK) return err;
    if((e = find(B.name)) < 0) return RC_GONE;
    if((n = chain(&M.dir[e], bl)) < 3) return RC_BROKEN;
    __atomic_store_n(&total, n, __ATOMIC_RELAXED);
    if(!(B.buf = memalign(32, (size_t)n * 512))) return RC_MEM;
    for(int i = 0; i < n; i++) { if(isStopped()) return RC_CANCEL; if(!rd(bl[i], B.buf + i * 512)) return gone(RC_IO); step(); }
    memcpy(&h, B.buf + RC_HDR, sizeof h);
    if((err = headOf(&h, (size_t)n * 512 - RC_HDR)) == RC_OK) B.len = h.size;
    return err;
}
static void work(void *arg) {
    (void)arg; vmufs_mutex_lock();
    B.err = B.op == OP_LIST ? doList() : B.op == OP_SAVE ? doSave() : B.op == OP_LOAD ? doLoad() : doDelete();
    vmufs_mutex_unlock();
    if(B.err != RC_OK && B.buf) { free(B.buf); B.buf = NULL; }
    __atomic_store_n(&st, 2, __ATOMIC_RELEASE);
}

/* ================= メイン側 ================= */
static int ask(int op, int slot, const char *name, int n) {
    if(rcBusy() || slot < 0 || slot > 7) return 0;
    if(prog_busy()) return 0;                                     /* 自動保存などが済むのを待つ */
    if(B.buf) { free(B.buf); B.buf = NULL; }
    B.op = op; B.slot = slot; B.err = RC_OK; if(name) snprintf(B.name, sizeof B.name, "%s", name);
    done = cancel = 0; total = n; st = 1;
    if(prog_call(work, NULL)) return 1;
    st = 0; return 0;
}
int rcCard(int s) { return s >= 0 && s < 8 && dev(s) != NULL; }
int rcBlocks(size_t rpy) { return (int)((rpy + RC_HDR + 511) / 512); }
size_t rcBytes(int blocks) { return blocks * 512 > RC_HDR ? (size_t)blocks * 512 - RC_HDR : 0; }
int rcList(int slot) { return ask(OP_LIST, slot, NULL, 1); }
int rcSave(int slot, const RpyRec *r) { if(rcBusy()) return 0; B.rec = *r; return ask(OP_SAVE, slot, NULL, rcBlocks(rpySaveSize(r))); }
int rcLoad(int slot, const char *name) { return ask(OP_LOAD, slot, name, 1); }
int rcDelete(int slot, const char *name) { return ask(OP_DELETE, slot, name, 1); }
int rcBusy(void) { return __atomic_load_n(&st, __ATOMIC_ACQUIRE) != 0; }
int rcStep(void) { if(__atomic_load_n(&st, __ATOMIC_ACQUIRE) != 2) return 0; st = 0; return 1; }
void rcCancel(void) { __atomic_store_n(&cancel, 1, __ATOMIC_RELAXED); }
RcErr rcError(void) { return B.err; }
int rcPercent(void) { int d = __atomic_load_n(&done, __ATOMIC_RELAXED), t = __atomic_load_n(&total, __ATOMIC_RELAXED); return t < 1 ? 0 : d >= t ? 100 : d * 100 / t; }
const RcList *rcResult(void) { return &B.list; }
void *rcTake(const void **rpy, size_t *len) { void *b = B.buf; *rpy = b ? B.buf + RC_HDR : NULL; *len = b ? B.len : 0; B.buf = NULL; return b; }

uint32_t rcPack(int car, int rider, int stage, int night) { return 1u << 31 | (uint32_t)(car & 15) | (uint32_t)((stage + 1) & 15) << 4 | (uint32_t)((stage + 1) >> 4 & 7) << 9 | (uint32_t)(night != 0) << 8 | (uint32_t)(rider & 15) << 12; }
void rcUnpack(const uint32_t u[4], int *car, int *rider, int *stage, int *night, uint32_t *date) {
    int ok = u[0] >> 31 != 0; *car = ok ? (int)(u[0] & 15) : 0; *stage = ok ? (int)((u[0] >> 4 & 15) | (u[0] >> 9 & 7) << 4) - 1 : -1; *night = ok && (u[0] >> 8 & 1); *date = ok ? u[1] : 0;
    if(*car > 14) *car = 0;
    *rider = ok ? (int)(u[0] >> 12 & 15) : 0; if(*rider > 11) *rider = 8;
}
