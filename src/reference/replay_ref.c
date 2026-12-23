/* replay_ref.c - リプレイの記録・再生・再生用カメラ。使い方は replay_ref.h、説明と検証は docs/REPLAY.md
 * 記録の形式は自作。カメラは元の 0x12300, 0x12590, 0x12AD0, 0x4F2C0, 0x4F480, 0x4F740, 0x4FB40 と、結果をなめらかにする 0x15730, 0x15820, 0x15D30, 0x15FB0 の移植。
 * DC 側は -ffast-math なので、有限かどうかは整数のビットで調べる。 */
#include "replay_ref.h"
#include <math.h>
#include <string.h>

_Static_assert(sizeof(RpyBlock) == 28 && sizeof(RpyHead) == RPY_HEAD && sizeof(RpyTrack) == 16, "file layout");
#define PI2 6.283185f
#define NV 24                           /* 0-2 位置、3-16 小さい値、17 状態、18 残り時間、19 路面、20-23 aux */
#define NR 17                           /* 差を可変長で書く欄の数 */
static const uint8_t width[NV] = {27,27,27, 13,13,13, 7,7,7,7, 11,11, 9, 4,4, 9, 4, 0,0,0,0,0,0,0};
/* 欄: 位置x16 / 角度÷8 / サスペンションx16 / 車軸rpm÷16 / rpm÷128 / 滑りx15 / 舵÷128 / accel÷16 */

#ifndef RPY_ENC
#define RPY_ENC RPY_LINAUX             /* 書く時の aux の予測。付属の .rpy は 0(-DRPY_ENC=0、convert_replay.py)で作ってある。読む側は区画の印で両方読める */
#endif

static uint32_t bitsOf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static int finite32(float f) { return (bitsOf(f) & 0x7f800000u) != 0x7f800000u; }
static int32_t toInt(float v, float lim) { v = v > lim ? lim : v < -lim ? -lim : v; return (int32_t)(v < 0 ? v - .5f : v + .5f); }
static int32_t clampi(int32_t v, int32_t a, int32_t b) { return v < a ? a : v > b ? b : v; }
static int32_t wrap13(int32_t v) { return (int32_t)(((uint32_t)v + 0x1000u) & 0x1fffu) - 0x1000; }
static int wrap16(int32_t v) { return (int16_t)(uint16_t)v; }

static uint32_t crcRun(uint32_t c, const uint8_t *p, size_t n) {
    static const uint32_t t[16] = {0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,0xedb88320u,0xf00f9344u,0xd6d6a3e8u,0xcb61b38cu,0x9b64c2b0u,0x86d3d2d4u,0xa00ae278u,0xbdbdf21cu};
    while (n--) { c ^= *p++; c = c >> 4 ^ t[c & 15]; c = c >> 4 ^ t[c & 15]; }
    return c;
}

/* ================================================================ 記録 */
static uint8_t *blockAt(const uint8_t *mem, uint32_t cap, uint32_t head, uint32_t i) { uint32_t k = head + i; return (uint8_t *)(uintptr_t)mem + (size_t)(k >= cap ? k - cap : k) * RPY_BLOCK; }
typedef struct { uint8_t *p; uint32_t bit, end; int over; } Bits;
static void put(Bits *b, uint32_t v, int n) {   /* 上位から。先は0で埋めてある */
    if (b->over || b->bit + (uint32_t)n > b->end) { b->over = 1; return; }
    while (n > 0) {
        int room = 8 - (int)(b->bit & 7), k = n < room ? n : room; uint32_t q = v >> (n - k) & ((1u << k) - 1u);
        b->p[b->bit >> 3] |= (uint8_t)(q << (room - k)); b->bit += (uint32_t)k; n -= k;
    }
}
static uint32_t get(Bits *b, int n) {
    uint32_t v = 0;
    if (b->over || b->bit + (uint32_t)n > b->end) { b->over = 1; return 0; }
    while (n > 0) {
        int room = 8 - (int)(b->bit & 7), k = n < room ? n : room;
        v = v << k | ((uint32_t)b->p[b->bit >> 3] >> (room - k) & ((1u << k) - 1u)); b->bit += (uint32_t)k; n -= k;
    }
    return v;
}
/* 適応 Rice 符号。大きさの平均 m(16倍)から k を決める */
static int riceK(int32_t m) { int k = 0; m >>= 4; while (m > 0 && k < 24) { m >>= 1; k++; } return k; }
static void riceMean(int32_t *m, uint32_t z) { int32_t q = z > 0xfffffu ? 0xfffff : (int32_t)z; *m += (q * 16 - *m) / 4; }
static void ricePut(Bits *b, int32_t v, int32_t *m) {
    uint32_t z = (uint32_t)v << 1 ^ (v < 0 ? 0xffffffffu : 0u), q; int k = riceK(*m);
    q = z >> k; riceMean(m, z);
    if (q < 12) { put(b, (1u << (q + 1)) - 2u, (int)q + 1); if (k) put(b, z & ((1u << k) - 1u), k); }
    else { put(b, 0xfffu, 12); put(b, z, 32); }
}
static int32_t riceGet(Bits *b, int32_t *m) {
    uint32_t q = 0, z; int k = riceK(*m);
    while (q < 12 && get(b, 1)) q++;
    z = q < 12 ? q << k | (k ? get(b, k) : 0) : get(b, 32);
    riceMean(m, z); return (int32_t)(z >> 1 ^ (0u - (z & 1u)));
}
static int isAngle(int i) { return i >= 3 && i < 6; }
static int isSigned(int i) { return i < 3 || i == 10 || i == 11 || i == 12 || i == 15; }
static int32_t predict(int i, const int32_t *p1, const int32_t *p2) {   /* 位置と角度は等速、ほかは同じ値 */
    if (i < 3) return (int32_t)(2u * (uint32_t)p1[i] - (uint32_t)p2[i]);
    return isAngle(i) ? p1[i] + wrap13(p1[i] - p2[i]) : p1[i];
}
static void quantize(const RpyCar *c, int32_t *v) {
    int i;
    for (i = 0; i < 3; i++) { v[i] = toInt(c->pos[i] * 16.f, 6.5e7f); v[3+i] = (int32_t)((((uint32_t)c->rot[i] + 4u) >> 3) & 0x1fffu); }
    for (i = 0; i < 4; i++) v[6+i] = clampi(toInt(c->sus[i] * 16.f, 127.f), 0, 127);
    for (i = 0; i < 2; i++) { v[10+i] = clampi(toInt(c->axle[i] * .0625f, 1023.f), -1023, 1023); v[13+i] = clampi(toInt(c->slip[i] * 15.f, 15.f), 0, 15); }
    v[12] = toInt(c->rpm * .0078125f, 255.f); v[15] = clampi(toInt((float)c->steer * .0078125f, 255.f), -255, 255); v[16] = clampi(c->accel, 0, 255) >> 4;
    v[17] = clampi(c->gear, 0, 7) | clampi(c->dash, 0, 7) << 3 | clampi(c->hop, 0, 7) << 6 | (c->grounded != 0) << 9 | clampi(c->brake, 0, 255) >> 4 << 10;
    v[18] = clampi(c->dashLeft, 0, 255);
    for (v[19] = 0, i = 0; i < 4; i++) v[19] |= (c->attr[i] < 0 || c->attr[i] > 30 ? 31 : c->attr[i]) << (5 * i);
    for (i = 0; i < RPY_AUX; i++) v[20+i] = c->aux[i];
}
static const int rawBits[NV - NR] = {14, 8, 20, 32, 32, 32, 32};
/* 残り時間は1標本ごとに間隔の分だけ減ると予測する。aux は前と同じだけ変わると予測する(時計を入れても大きくならない)。lin=0 は2026-12-22の初めの版のファイル: aux は同じ値と予測 */
static int32_t guess(int i, const int32_t *p1, const int32_t *p2, int step, int lin) { return i == 18 ? (p1[18] > step ? p1[18] - step : 0) : i >= 20 && lin ? (int32_t)(2u * (uint32_t)p1[i] - (uint32_t)p2[i]) : p1[i]; }
static void encode(Bits *b, const int32_t *v, RpyRec *r, int key, uint32_t hit) {
    int i, any = 0;
    if (key) {
        for (i = 0; i < NR; i++) put(b, (uint32_t)v[i] & ((1u << width[i]) - 1u), width[i]);
        for (i = NR; i < NV; i++) put(b, (uint32_t)v[i], rawBits[i-NR]);
    } else {
        for (i = 0; i < NR; i++) { int32_t d = (int32_t)((uint32_t)v[i] - (uint32_t)predict(i, r->p1, r->p2)); ricePut(b, isAngle(i) ? wrap13(d) : d, &r->mean[i]); }
        for (i = NR; i < NV; i++) any |= v[i] != guess(i, r->p1, r->p2, r->step, RPY_ENC);
        put(b, (uint32_t)any, 1);
        if (any) for (i = NR; i < NV; i++) { int d = v[i] != guess(i, r->p1, r->p2, r->step, RPY_ENC); put(b, (uint32_t)d, 1); if (d) put(b, (uint32_t)v[i], rawBits[i-NR]); }
    }
    put(b, hit != 0, 1); if (hit) put(b, hit & 15u, 4);
}
static RpyBlock *openBlock(RpyRec *r) { return (RpyBlock *)(void *)blockAt(r->mem, r->cap, r->head, r->count - 1); }
static int newBlock(RpyRec *r, uint32_t tick, int flags) {
    RpyBlock *b; int i;
    if (r->count == r->cap) {
        if (r->mode == RPY_STOP) { r->full = 1; r->open = 0; return 0; }
        r->head = r->head + 1 == r->cap ? 0 : r->head + 1; r->count--;
    }
    r->count++; b = openBlock(r); memset(b, 0, RPY_BLOCK);
    b->tick = tick; b->tail = (uint8_t)r->step; b->flags = (uint8_t)(flags | RPY_ENC); b->car = (int8_t)r->last.car; b->cam = r->cam; b->track = r->track; memcpy(b->camPos, r->camPos, 12);
    r->bit = sizeof(RpyBlock) * 8; r->open = 1; r->n = 0;
    for (i = 0; i < NV; i++) r->mean[i] = 16 * 8;
    return 1;
}
static void emit(RpyRec *r, uint32_t tick, int gap, int cut, uint32_t hit) {     /* r->last を書く */
    int32_t v[NV], keep[NV]; int pass; quantize(&r->last, v);
    if (cut || !r->open || r->n >= RPY_MAXN) if (!newBlock(r, tick, cut ? 1 : 0)) return;
    for (pass = 0; pass < 2; pass++) {
        RpyBlock *b = openBlock(r); Bits s; s.p = (uint8_t *)b; s.bit = r->bit; s.end = RPY_BLOCK * 8; s.over = 0;
        memcpy(keep, r->mean, sizeof keep); encode(&s, v, r, r->n == 0, hit);
        if (!s.over) {
            memcpy(r->p2, r->n ? r->p1 : v, sizeof r->p2); memcpy(r->p1, v, sizeof r->p1);
            r->bit = s.bit; b->n = (uint16_t)++r->n; if (r->n > 1) b->tail = (uint8_t)gap; b->bytes = (s.bit + 7) >> 3;
            if (gap != r->step) r->open = 0;           /* 間隔が違うのは区画の最後だけ */
            return;
        }
        { uint32_t used = (r->bit + 7) >> 3; if (r->bit & 7) ((uint8_t *)b)[r->bit >> 3] &= (uint8_t)(0xff00u >> (r->bit & 7)); memset((uint8_t *)b + used, 0, RPY_BLOCK - used); }
        memcpy(r->mean, keep, sizeof keep);
        if (!newBlock(r, tick, 0)) return;
    }
}
int rpyRecInit(RpyRec *r, void *mem, size_t bytes, int mode) {
    memset(r, 0, sizeof *r); if (!mem || (uintptr_t)mem & 3 || bytes / RPY_BLOCK < 2) return 0;
    r->mem = mem; r->cap = (uint32_t)(bytes / RPY_BLOCK > 0x100000 ? 0x100000 : bytes / RPY_BLOCK); r->mode = mode; r->step = RPY_STEP; return (int)r->cap;
}
void rpyRecTick(RpyRec *r, const RpyCar *c, int cut) {
    RpyCar q = *c; float *f[4]; int cnt[4] = {3, 4, 2, 1}, i, k; uint32_t old = r->hits;
    if (!r->mem || r->full) return;
    f[0] = q.pos; f[1] = q.sus; f[2] = q.axle; f[3] = &q.rpm;
    { const float *g[4]; g[0] = r->last.pos; g[1] = r->last.sus; g[2] = r->last.axle; g[3] = &r->last.rpm;
      for (i = 0; i < 4; i++) for (k = 0; k < cnt[i]; k++) if (!finite32(f[i][k])) { f[i][k] = g[i][k]; r->bad++; } }
    for (k = 0; k < 2; k++) if (!finite32(q.slip[k])) { q.slip[k] = 0; r->bad++; }
    q.car = clampi(q.car, 0, 14);
    if (!r->have) cut = 1;
    else if (!cut) { float d = 0; for (i = 0; i < 3; i++) d += (q.pos[i] - r->last.pos[i]) * (q.pos[i] - r->last.pos[i]); cut = q.car != r->last.car || !(d < 80.f * 80.f); }
    if (cut) {
        if (r->have && r->wait) emit(r, r->tick - 1, r->wait, 0, old);
        r->last = q; r->hits = 0; emit(r, r->tick, r->step, 1, q.hit); r->wait = 0;
    } else {
        r->last = q; r->hits |= q.hit;
        if (++r->wait >= r->step) { emit(r, r->tick, r->step, 0, r->hits); r->wait = 0; r->hits = 0; }
    }
    r->have = 1; r->tick++;
}
void rpyRecEnd(RpyRec *r) { if (r->mem && r->have && r->wait && !r->full) { emit(r, r->tick - 1, r->wait, 0, r->hits); r->wait = 0; r->hits = 0; } }

static uint32_t endTick(const RpyBlock *b, int32_t step) { return b->n < 2 ? b->tick : b->tick + (uint32_t)(b->n - 2) * (uint32_t)step + b->tail; }
/* ほかの車の節: 見出し16バイト {"RPYA", u16 版 = 1, u16 0, u32 区画の数, u32 0} と、1,024B の区画。古い読み手は後ろの節を読まない */
#define RPA_HEAD 16
static uint32_t firstTick(const RpyRec *r) { return ((const RpyBlock *)(const void *)blockAt(r->mem, r->cap, r->head, 0))->tick; }
static uint32_t actSkip(const RpyRec *r) {                    /* 車の記録より前だけの区画は保存しない */
    const RpaRec *a = r->acts; uint32_t i = 0, t = firstTick(r) / RPA_STEP;
    while (i + 1 < a->count && ((const RpaBlock *)(const void *)rpaBlock(a->mem, a->cap, a->head, i + 1))->first <= t) i++;
    return i;
}
static uint32_t actBlocks(const RpyRec *r) { return r->acts && r->acts->mem && r->count ? r->acts->count - actSkip(r) : 0; }
/* 線路の上の物の節: 車の区画の後に、見出し16バイト {"RPYT", u16 版 = 1, u16 0, u32 点の数, u16 線の点の数 x2} と8バイトの点。車の節がある時だけ。前の版の読み手は、余りとして読まない */
typedef struct { RptKey pre[RPT_PRE]; uint32_t n, skip, all, h[4]; } Rails;
static uint32_t rails(const RpyRec *r, Rails *o) {              /* 節の長さ。0 = なし */
    const RptRec *t = r->acts && r->count ? r->acts->rail : 0; o->all = 0; if (!t || !t->k || !t->count) return 0;
    o->n = rptCut(t, firstTick(r) / RPA_STEP, o->pre, &o->skip); o->all = o->n + t->count - o->skip; if (!o->all) return 0;
    o->h[0] = 0x54595052u; o->h[1] = 1; o->h[2] = o->all; o->h[3] = (uint32_t)t->len[0] | (uint32_t)t->len[1] << 16; return (uint32_t)(sizeof o->h + o->all * sizeof(RptKey));
}
static const uint8_t *railPiece(const RpyRec *r, const Rails *o, size_t off, size_t *k) {      /* 節の off から先の、続いた k バイト */
    const RptRec *t = r->acts->rail; size_t i, in; if (off < sizeof o->h) { *k = sizeof o->h - off; return (const uint8_t *)o->h + off; }
    off -= sizeof o->h; i = off / sizeof(RptKey); in = off % sizeof(RptKey); if (i < o->n) { *k = o->n * sizeof(RptKey) - off; return (const uint8_t *)o->pre + off; }
    i = t->head + o->skip + (i - o->n); if (i >= t->cap) i -= t->cap;
    { size_t end = t->head + t->count, run = i >= t->head && end > t->cap ? t->cap - i : (end > t->cap ? end - t->cap : end) - i; *k = run * sizeof(RptKey) - in; } return (const uint8_t *)(t->k + i) + in;
}
/* 出来事の節とピンの節: 後ろに、見出し16バイトと中身。どの節が無くてもよい。前の版の読み手は余りとして読み飛ばす
 * {"RPYO", u32 版 = 1, u32 語の数, u32 乱数の種}、4バイトの語   {"RPYP", u32 版 = 1, u32 点の数, u32 0}、14バイトの点、4バイト境界までの0
 * {"RPYS", u32 版 = 1, u32 数, u32 0}、8バイトの RpyKnock(時刻の順)
 * {"RPYK", u32 版 = 1, u32 バイト数, u32 0}、控え1つ(sky_play.h の SkyKey)。初めの区画が捨てられた記録だけ */
#define RPO_MAGIC 0x4F595052u
#define RPN_MAGIC 0x50595052u
#define RPS_MAGIC 0x53595052u
#define RPK_MAGIC 0x4B595052u
#define RPK_MAX 4096
#define RPO_MAX 768
#define RPN_MAX 1600
#define TAIL 9
typedef struct { uint32_t h[4][4], zero; struct { const uint8_t *p; size_t n; } part[TAIL]; size_t size; } Tail;
/* 初めの標本までに済んでいる、一番新しい控え */
static const uint8_t *keepOf(const RpyRec *r) {
    uint32_t i, first; if (!r->keep || !r->count || !r->keeps || r->keeps > r->keepCap || r->keepSize < 4 || r->keepSize > RPK_MAX || r->keepSize & 3) return NULL;
    first = ((const RpyBlock *)(const void *)blockAt(r->mem, r->cap, r->head, 0))->tick; if (!first) return NULL;
    for (i = r->keeps; i-- > 0; ) { const uint8_t *k = (const uint8_t *)r->keep + (size_t)((r->keepHead + i) % r->keepCap) * r->keepSize; uint32_t step; memcpy(&step, k, 4); if (step <= first + 1) return k; }
    return NULL;
}
static size_t tail(const RpyRec *r, Tail *t) {
    int e = r->ev && r->count && r->evs && r->evs <= RPO_MAX, p = r->pin && r->count && r->pins && r->pins <= RPN_MAX, i; memset(t, 0, sizeof *t);
    if (e) { t->h[0][0] = RPO_MAGIC; t->h[0][1] = 1; t->h[0][2] = r->evs; t->h[0][3] = r->evSeed; t->part[0].p = (const uint8_t *)t->h[0]; t->part[0].n = 16; t->part[1].p = (const uint8_t *)r->ev; t->part[1].n = (size_t)r->evs * 4; }
    if (p) { t->h[1][0] = RPN_MAGIC; t->h[1][1] = 1; t->h[1][2] = r->pins; t->part[2].p = (const uint8_t *)t->h[1]; t->part[2].n = 16; t->part[3].p = (const uint8_t *)r->pin; t->part[3].n = (size_t)r->pins * 14; t->part[4].p = (const uint8_t *)&t->zero; t->part[4].n = r->pins & 1 ? 2 : 0; }
    if (r->knock && r->count && r->knocks && r->knocks <= RPS_MAX) { t->h[2][0] = RPS_MAGIC; t->h[2][1] = 1; t->h[2][2] = r->knocks; t->part[5].p = (const uint8_t *)t->h[2]; t->part[5].n = 16; t->part[6].p = (const uint8_t *)r->knock; t->part[6].n = (size_t)r->knocks * sizeof(RpyKnock); }
    { const uint8_t *k = keepOf(r); if (k) { t->h[3][0] = RPK_MAGIC; t->h[3][1] = 1; t->h[3][2] = r->keepSize; t->part[7].p = (const uint8_t *)t->h[3]; t->part[7].n = 16; t->part[8].p = k; t->part[8].n = r->keepSize; } }
    for (i = 0; i < TAIL; i++) t->size += t->part[i].n;
    return t->size;
}
int rpyRecFit(RpyRec *d, const RpyRec *r, size_t bytes) {
    uint32_t keep = bytes > RPY_HEAD ? (uint32_t)((bytes - RPY_HEAD) / RPY_BLOCK) : 0, cut = r->count > keep ? r->count - keep : 0;
    for (;; cut++) {                    /* 新しい所を残すほど、ほかの車の区画も減る */
        *d = *r; if (r->pins > bytes / 28) d->pins = 0;      /* ピンだけで半分を超えるなら、車を優先する */
        if (r->knocks > bytes / 128) { d->knocks = (uint32_t)(bytes / 128); d->knock = r->knock + (r->knocks - d->knocks); }      /* 触れた所は 16 分の 1 まで、新しい方 */
        if (r->cap) d->head = (r->head + cut) % r->cap;
        d->count -= cut; if (!d->count || rpySaveSize(d) <= bytes) return (int)d->count;
    }
}
uint32_t rpyRecTicks(const RpyRec *r) { return r->count ? endTick((const RpyBlock *)(const void *)blockAt(r->mem, r->cap, r->head, r->count - 1), r->step) - ((const RpyBlock *)(const void *)blockAt(r->mem, r->cap, r->head, 0))->tick : 0; }
static size_t withActs(const RpyRec *r) { uint32_t a = actBlocks(r); return r->count ? RPY_HEAD + (size_t)r->count * RPY_BLOCK + (a ? RPA_HEAD + (size_t)a * RPA_BLOCK : 0) : 0; }
size_t rpySaveSize(const RpyRec *r) { Rails t; Tail z; return withActs(r) + (actBlocks(r) ? rails(r, &t) : 0) + tail(r, &z); }
size_t rpySaveRead(const RpyRec *r, size_t off, void *buf, size_t n) {
    size_t three = withActs(r), done = 0; uint8_t *o = buf; const uint32_t na = actBlocks(r); Rails rl; Tail tl; const size_t nr = na ? rails(r, &rl) : 0, ne = tail(r, &tl), total = three + nr + ne; const uint32_t skip = na ? actSkip(r) : 0; const size_t two = RPY_HEAD + (size_t)r->count * RPY_BLOCK;
    uint32_t ah[4] = { 0x41595052u, 1, na, 0 };
    if (off >= total) return 0;
    if (n > total - off) n = total - off;
    if (off < RPY_HEAD) {
        RpyHead h; uint32_t c, i; size_t k = RPY_HEAD - off < n ? RPY_HEAD - off : n;
        memset(&h, 0, sizeof h); memcpy(h.magic, "CTRP", 4); h.size = (uint32_t)total; h.version = 1; h.step = (uint16_t)r->step; h.city = r->city; h.mode = r->gameMode; h.score = r->score;
        h.first = ((const RpyBlock *)(const void *)blockAt(r->mem, r->cap, r->head, 0))->tick; h.end = endTick((const RpyBlock *)(const void *)blockAt(r->mem, r->cap, r->head, r->count - 1), r->step);
        h.blocks = r->count; memcpy(h.user, r->user, sizeof h.user);
        c = crcRun(0xffffffffu, (const uint8_t *)&h, RPY_HEAD); for (i = 0; i < r->count; i++) c = crcRun(c, blockAt(r->mem, r->cap, r->head, i), RPY_BLOCK);
        if (na) { c = crcRun(c, (const uint8_t *)ah, RPA_HEAD); for (i = 0; i < na; i++) c = crcRun(c, rpaBlock(r->acts->mem, r->acts->cap, r->acts->head, skip + i), RPA_BLOCK); }
        { size_t q, l; const uint8_t *b; for (q = 0; q < nr; q += l) { b = railPiece(r, &rl, q, &l); c = crcRun(c, b, l); } }
        for (i = 0; i < TAIL; i++) c = crcRun(c, tl.part[i].p, tl.part[i].n);
        h.crc = ~c; memcpy(o, (const uint8_t *)&h + off, k); done = k;
    }
    while (done < n) {
        size_t q = off + done - RPY_HEAD, in = q % RPY_BLOCK, k = RPY_BLOCK - in; if (k > n - done) k = n - done;
        if (off + done >= three + nr) { int i = 0; q = off + done - three - nr; while (q >= tl.part[i].n) q -= tl.part[i++].n; k = tl.part[i].n - q; if (k > n - done) k = n - done; memcpy(o + done, tl.part[i].p + q, k); done += k; continue; }
        if (off + done >= three) { const uint8_t *b = railPiece(r, &rl, off + done - three, &k); if (k > n - done) k = n - done; memcpy(o + done, b, k); done += k; continue; }
        if (off + done >= two) {
            q = off + done - two; if (q < RPA_HEAD) { k = RPA_HEAD - q; if (k > n - done) k = n - done; memcpy(o + done, (const uint8_t *)ah + q, k); done += k; continue; }
            q -= RPA_HEAD; in = q % RPA_BLOCK; k = RPA_BLOCK - in; if (k > n - done) k = n - done;
            memcpy(o + done, rpaBlock(r->acts->mem, r->acts->cap, r->acts->head, skip + (uint32_t)(q / RPA_BLOCK)) + in, k); done += k; continue;
        }
        memcpy(o + done, blockAt(r->mem, r->cap, r->head, (uint32_t)(q / RPY_BLOCK)) + in, k); done += k;
    }
    return n;
}

void rpsRecAdd(RpsRec *r, uint32_t tick, const float p[3], int sparks, int loud) {
    RpyKnock q; int i, k; if (!r->k || r->cap < 16 || tick > 0xffffffu || sparks < 1) return;
    q.t = tick << 8; q.n = (uint8_t)((sparks > 63 ? 63 : sparks) | (loud ? RPS_LOUD : 0));
    for (i = 0; i < 3; i++) { float v = p[i] * 2.f; if (!(v > -127.f)) v = -127.f; if (v > 127.f) v = 127.f; q.p[i] = (int8_t)(v < 0 ? v - .5f : v + .5f); }
    for (k = r->n - 1; k >= 0 && k >= r->n - 8; k--) {              /* こすり続けている所を伸ばす。2 単位まで動いてもよい */
        RpyKnock *o = &r->k[k]; uint32_t len = (o->t & 255u) + 1u;
        if (o->n != q.n || (o->t >> 8) + len != tick || len > 255u) continue;
        for (i = 0; i < 3 && o->p[i] - q.p[i] <= 4 && q.p[i] - o->p[i] <= 4; i++) ;
        if (i == 3) { o->t++; return; }
    }
    if (r->n >= r->cap) { int cut = r->cap / 8; memmove(r->k, r->k + cut, (size_t)(r->n - cut) * sizeof *r->k); r->n -= cut; r->lost += cut; }
    r->k[r->n++] = q;
}
int rpsFind(const RpyKnock *k, int n, uint32_t from, uint32_t to, const RpyKnock **o, int max) {
    int lo = 0, hi = n, c = 0;
    while (lo < hi) { int m = (lo + hi) / 2; if ((k[m].t >> 8) + 255u < from) lo = m + 1; else hi = m; }
    for (; lo < n && c < max && k[lo].t >> 8 <= to; lo++) if ((k[lo].t >> 8) + (k[lo].t & 255u) >= from) o[c++] = &k[lo];
    return c;
}

/* ================================================================ 再生 */
static const RpyBlock *blk(const RpyPlay *p, uint32_t i) { return (const RpyBlock *)(const void *)blockAt(p->mem, p->cap, p->head, i); }
static int start(RpyPlay *p) {
    uint32_t i, prev = 0;
    if (!p->count) return 0;
    for (i = 0; i < p->count; i++) {
        const RpyBlock *b = blk(p, i);
        if (b->n < 1 || b->n > RPY_MAXN || b->tail < 1 || b->tail > p->step || b->bytes < sizeof(RpyBlock) || b->bytes > RPY_BLOCK || b->tick > 0xffffffu || (i && b->tick <= prev)) return 0;
        if (b->car < 0 || b->car > 14 || b->cam >= RPC_COUNT || b->track > p->tracks || !finite32(b->camPos[0]) || !finite32(b->camPos[1]) || !finite32(b->camPos[2])) return 0;
        prev = endTick(b, p->step);
    }
    p->first = blk(p, 0)->tick; p->end = prev; p->tick = (float)p->first; p->cacheBlock[0] = p->cacheBlock[1] = 0xffffffffu; p->scene = -1; return 1;
}
int rpyOpen(RpyPlay *p, const void *file, size_t len) {
    const RpyHead *h = file; RpyHead z; const uint8_t *f = file; uint32_t i, k, c; size_t need;
    memset(p, 0, sizeof *p); if (!file || (uintptr_t)file & 3 || len < RPY_HEAD) return 0;
    if (memcmp(h->magic, "CTRP", 4) || h->version != 1 || (h->step != RPY_STEP && h->step != RPY_COARSE) || h->size != len || h->blocks < 1 || h->blocks > (len - RPY_HEAD) / RPY_BLOCK) return 0;
    z = *h; z.crc = 0; c = crcRun(0xffffffffu, (const uint8_t *)&z, RPY_HEAD); if (~crcRun(c, f + RPY_HEAD, len - RPY_HEAD) != h->crc) return 0;
    need = RPY_HEAD + (size_t)h->blocks * RPY_BLOCK;
    if (h->tracks) {
        if (h->trackOff != need || h->tracks > 256 || (len - need) / sizeof(RpyTrack) < h->tracks) return 0;
        p->track = (const RpyTrack *)(const void *)(f + need); p->tracks = h->tracks; need += h->tracks * sizeof(RpyTrack);
        p->trackPt = (const float *)(const void *)(f + need); p->trackPts = (uint32_t)((len - need) / 24);
        for (i = 0; i < p->tracks; i++) { const RpyTrack *t = &p->track[i]; if (t->n < 1 || t->step < 1 || t->first > p->trackPts || t->n > p->trackPts - t->first || !finite32(t->fov)) return 0; }
        for (k = 0; k < p->trackPts * 6; k++) if (!finite32(p->trackPt[k])) return 0;
    }
    else if (len - need >= RPA_HEAD) {
        const uint32_t *a = (const uint32_t *)(const void *)(f + need);
        if (a[0] == 0x41595052u && a[1] == 1 && a[2] && (len - need - RPA_HEAD) / RPA_BLOCK >= a[2]) { p->act = f + need + RPA_HEAD; p->acts = p->actCap = a[2];
            need += RPA_HEAD + (size_t)a[2] * RPA_BLOCK; a = (const uint32_t *)(const void *)(f + need);
            if (len - need >= 16 && a[0] == 0x54595052u && a[1] == 1 && a[2] && (len - need - 16) / sizeof(RptKey) >= a[2]) { p->rail = (const RptKey *)(const void *)(f + need + 16); p->rails = p->railCap = a[2]; p->railLen[0] = (int32_t)(a[3] & 0xffff); p->railLen[1] = (int32_t)(a[3] >> 16); need += 16 + (size_t)a[2] * sizeof(RptKey); } }
    }
    if (!h->tracks) {
        const uint32_t *a = (const uint32_t *)(const void *)(f + need);
        if (len - need >= 20 && a[0] == RPO_MAGIC && a[1] == 1 && a[2] && a[2] <= RPO_MAX && (len - need - 16) / 4 >= a[2]) { p->ev = a + 4; p->evs = a[2]; p->evSeed = a[3]; need += 16 + (size_t)a[2] * 4; a += 4 + a[2]; }
        if (len - need >= 20 && a[0] == RPN_MAGIC && a[1] == 1 && a[2] && a[2] <= RPN_MAX && (len - need - 16) / 14 >= a[2]) { p->pin = (const uint16_t *)(const void *)(a + 4); p->pins = a[2]; { size_t q = 16 + (((size_t)a[2] * 14 + 3) & ~(size_t)3); if (q > len - need) q = len - need; need += q; a = (const uint32_t *)(const void *)(f + need); } }
        if (len - need >= 24 && a[0] == RPS_MAGIC && a[1] == 1 && a[2] && a[2] <= RPS_MAX && (len - need - 16) / sizeof(RpyKnock) >= a[2]) { p->knock = (const RpyKnock *)(const void *)(a + 4); p->knocks = a[2]; need += 16 + (size_t)a[2] * sizeof(RpyKnock); a += 4 + a[2] * 2; }
        if (len - need >= 20 && a[0] == RPK_MAGIC && a[1] == 1 && a[2] && a[2] <= RPK_MAX && !(a[2] & 3) && len - need - 16 >= a[2]) { p->keep = a + 4; p->keepSize = a[2]; p->keepCap = p->keeps = 1; }
    }
    p->mem = f + RPY_HEAD; p->cap = p->count = h->blocks; p->step = h->step; p->city = h->city; p->mode = h->mode; p->score = h->score; memcpy(p->user, h->user, sizeof p->user);
    if (start(p)) return 1;
    p->count = 0; return 0;
}
int rpyOpenRec(RpyPlay *p, const RpyRec *r) {
    memset(p, 0, sizeof *p); if (!r->mem || !r->count) return 0;
    p->mem = r->mem; p->cap = r->cap; p->head = r->head; p->count = r->count; p->step = r->step; p->city = r->city; p->mode = r->gameMode; p->score = r->score; memcpy(p->user, r->user, sizeof p->user);
    { Tail t; tail(r, &t); if (t.part[1].n) { p->ev = r->ev; p->evs = r->evs; p->evSeed = r->evSeed; } if (t.part[3].n) { p->pin = r->pin; p->pins = r->pins; } if (t.part[6].n) { p->knock = r->knock; p->knocks = r->knocks; } if (t.part[8].n) { p->keep = r->keep; p->keepSize = r->keepSize; p->keepCap = r->keepCap; p->keepHead = r->keepHead; p->keeps = r->keeps; } }
    if (r->acts && r->acts->mem && r->acts->count) { p->act = r->acts->mem; p->actCap = r->acts->cap; p->actHead = r->acts->head; p->acts = r->acts->count;
        { const RptRec *t = r->acts->rail; if (t && t->k && t->count) { p->rail = t->k; p->railCap = t->cap; p->railHead = t->head; p->rails = t->count; p->railLen[0] = t->len[0]; p->railLen[1] = t->len[1]; } } }
    return start(p);
}
static const RpySample *samples(RpyPlay *p, uint32_t bi, int *n) {      /* 区画を復号する。直前の2つを残す */
    int slot = (int)(bi & 1), i, k; int32_t v[NV], p1[NV], p2[NV], mean[NV]; const RpyBlock *b; Bits s;
    if (p->cacheBlock[slot] == bi) { *n = p->cacheN[slot]; return p->cache[slot]; }
    b = blk(p, bi); s.p = (uint8_t *)(uintptr_t)b; s.bit = sizeof(RpyBlock) * 8; s.end = b->bytes * 8; s.over = 0; memset(p1, 0, sizeof p1); memset(p2, 0, sizeof p2);
    for (i = 0; i < NV; i++) mean[i] = 16 * 8;
    for (k = 0; k < b->n && k < RPY_MAXN; k++) {
        RpySample *o = &p->cache[slot][k]; uint32_t hit;
        if (!k) {
            for (i = 0; i < NR; i++) { uint32_t q = get(&s, width[i]); v[i] = isSigned(i) && q >> (width[i] - 1) ? (int32_t)(q - (1u << width[i])) : (int32_t)q; }
            for (i = NR; i < NV; i++) v[i] = (int32_t)get(&s, rawBits[i-NR]);
        } else {
            for (i = 0; i < NR; i++) { int32_t q = (int32_t)((uint32_t)predict(i, p1, p2) + (uint32_t)riceGet(&s, &mean[i])); v[i] = isAngle(i) ? q & 0x1fff : i < 3 ? clampi(q, -65000000, 65000000) : clampi(q, -4096, 4096); }
            { int any = (int)get(&s, 1); for (i = NR; i < NV; i++) { v[i] = guess(i, p1, p2, p->step, b->flags & RPY_LINAUX); if (any && get(&s, 1)) v[i] = (int32_t)get(&s, rawBits[i-NR]); } }
        }
        hit = get(&s, 1) ? get(&s, 4) : 0;
        if (s.over) break;
        memcpy(p2, k ? p1 : v, sizeof p2); memcpy(p1, v, sizeof p1);
        for (i = 0; i < 3; i++) o->pos[i] = v[i];
        for (i = 3; i < NR; i++) o->s[i-3] = (int16_t)v[i];
        for (i = NR; i < NV; i++) o->g[i-NR] = v[i];
        o->hit = hit;
    }
    if (!k) { memset(&p->cache[slot][0], 0, sizeof(RpySample)); k = 1; }
    p->cacheBlock[slot] = bi; p->cacheN[slot] = k; *n = k; return p->cache[slot];
}
static uint32_t findBlock(const RpyPlay *p, float t) {
    uint32_t lo = 0, hi = p->count - 1;
    while (lo < hi) { uint32_t m = (lo + hi + 1) >> 1; if ((float)blk(p, m)->tick <= t) lo = m; else hi = m - 1; }
    return lo;
}
static float timeOf(const RpyPlay *p, const RpyBlock *b, int i) { return i && i == b->n - 1 ? (float)endTick(b, p->step) : (float)(b->tick + (uint32_t)i * (uint32_t)p->step); }
/* 前後の標本。場面の外なら0 */
static int step1(RpyPlay *p, uint32_t *b, int *i, int dir) {
    if (dir > 0) { if (*i + 1 < blk(p, *b)->n) { ++*i; return 1; } if (*b + 1 >= p->count || blk(p, *b + 1)->flags & 1) return 0; ++*b; *i = 0; return 1; }
    if (*i > 0) { --*i; return 1; }
    if (*b == 0 || blk(p, *b)->flags & 1) return 0;
    --*b; *i = blk(p, *b)->n - 1; return 1;
}
static RpySample fetch(RpyPlay *p, uint32_t b, int i, float *t) { int n; const RpySample *s = samples(p, b, &n); *t = timeOf(p, blk(p, b), i); return s[i < n ? i : n - 1]; }
static int32_t sceneOf(const RpyPlay *p, uint32_t b) { while (b > 0 && !(blk(p, b)->flags & 1)) b--; return (int32_t)b; }
static float angOf(float rad) { return rad * 10430.378f; }

static void sampleAt(RpyPlay *p, float t, RpyCar *c) {
    uint32_t b = findBlock(p, t), b2, b0, b3; int i, i2, i0, i3, k, has2; RpySample q0, q1, q2, q3; float t0, t1, t2, t3, u, dt, h00, h10, h01, h11, d00, d10, d01, d11, sp;
    const RpyBlock *B = blk(p, b);
    i = (int)((t - (float)B->tick) / (float)p->step); if (i > B->n - 1) i = B->n - 1;
    if (i < 0) i = 0;
    if (i && timeOf(p, B, i) > t) i--;
    if (i + 1 < B->n && timeOf(p, B, i + 1) <= t) i++;
    q1 = fetch(p, b, i, &t1); b2 = b; i2 = i; has2 = step1(p, &b2, &i2, 1);
    if (has2) q2 = fetch(p, b2, i2, &t2); else { q2 = q1; t2 = t1 + 1.f; }
    b0 = b; i0 = i; if (step1(p, &b0, &i0, -1)) q0 = fetch(p, b0, i0, &t0); else { q0 = q1; t0 = t1; }
    b3 = b2; i3 = i2; if (has2 && step1(p, &b3, &i3, 1)) q3 = fetch(p, b3, i3, &t3); else { q3 = q2; t3 = t2; }
    dt = t2 - t1; u = (t - t1) / dt; u = u < 0 ? 0 : u > 1.f ? 1.f : u;
    h00 = (1.f + 2.f*u) * (1.f - u) * (1.f - u); h10 = u * (1.f - u) * (1.f - u); h01 = u * u * (3.f - 2.f*u); h11 = u * u * (u - 1.f);
    d00 = 6.f*u*u - 6.f*u; d10 = 3.f*u*u - 4.f*u + 1.f; d01 = -d00; d11 = 3.f*u*u - 2.f*u;
    memset(c, 0, sizeof *c); c->car = B->car;
    for (k = 0; k < 6; k++) {           /* 位置と角度: 3次式(前後の標本から傾き) */
        float x0, x1, x2, x3, s01, s12, s23, m1, m2, v, d;
        if (k < 3) { x1 = 0; x0 = (float)(q0.pos[k] - q1.pos[k]) * .0625f; x2 = (float)(q2.pos[k] - q1.pos[k]) * .0625f; x3 = (float)(q3.pos[k] - q1.pos[k]) * .0625f; }
        else { x1 = 0; x0 = (float)wrap13(q0.s[k-3] - q1.s[k-3]) * 8.f; x2 = (float)wrap13(q2.s[k-3] - q1.s[k-3]) * 8.f; x3 = x2 + (float)wrap13(q3.s[k-3] - q2.s[k-3]) * 8.f; }
        s12 = (x2 - x1) / dt; s01 = t1 > t0 ? (x1 - x0) / (t1 - t0) : s12; s23 = t3 > t2 ? (x3 - x2) / (t3 - t2) : s12;
        m1 = t1 > t0 ? (s01 * dt + s12 * (t1 - t0)) / (t2 - t0) : s12; m2 = t3 > t2 ? (s12 * (t3 - t2) + s23 * dt) / (t3 - t1) : s12;
        v = h00*x1 + h10*dt*m1 + h01*x2 + h11*dt*m2; d = (d00*x1 + d01*x2) / dt + d10*m1 + d11*m2;
        if (k < 3) { c->pos[k] = (float)q1.pos[k] * .0625f + v; c->vel[k] = has2 ? d : 0; }
        else { c->rot[k-3] = (q1.s[k-3] * 8 + toInt(v, 65536.f)) & 0xffff; if (k == 4 && has2) c->yawRate = toInt(d, 32767.f); }
    }
#define LERP(j, f) (((float)q1.s[j] + (float)(q2.s[j] - q1.s[j]) * u) * (f))
    for (k = 0; k < 4; k++) c->sus[k] = LERP(3 + k, .0625f);
    for (k = 0; k < 2; k++) { c->axle[k] = LERP(7 + k, 16.f); c->slip[k] = LERP(10 + k, 1.f/15.f); }
    c->rpm = LERP(9, 128.f); c->steer = toInt(LERP(12, 128.f), 32767.f); c->accel = toInt(LERP(13, 17.f), 255.f);
    k = q1.g[0]; c->gear = k & 7; c->dash = k >> 3 & 7; c->hop = k >> 6 & 7; c->grounded = k >> 9 & 1; c->brake = (k >> 10 & 15) * 17;
    c->dashLeft = clampi(q1.g[1] - (int32_t)(t - t1), 0, 255);
    for (k = 0; k < 4; k++) { int a = q1.g[2] >> (5 * k) & 31; c->attr[k] = a == 31 ? -1 : a; }
    memcpy(c->aux, q1.g + 3, sizeof c->aux);
    /* 元の速さは水平の大きさで、車体と逆向きに進む時は負(heading は逆向きのまま) */
    { float yaw = (float)c->rot[1] * (PI2 / 65536.f), v2 = c->vel[0]*c->vel[0] + c->vel[2]*c->vel[2]; sp = sqrtf(v2);
      if (sinf(yaw) * c->vel[0] + cosf(yaw) * c->vel[2] < 0) sp = -sp;
      c->speed = sp; c->heading = v2 > .0025f ? (toInt(angOf(atan2f(c->vel[0], c->vel[2])), 65536.f) + (sp < 0 ? 0x8000 : 0)) & 0xffff : c->rot[1]; }
}
static int place(RpyPlay *p, float t, RpyCar *c) {
    int r = 0; int32_t s;
    if (!(t > (float)p->first)) { t = (float)p->first; r |= RPY_ATSTART; }
    if (!(t < (float)p->end)) { t = (float)p->end; r |= RPY_ATEND; }
    p->tick = t; s = sceneOf(p, findBlock(p, t)); if (s != p->scene) { p->scene = s; r |= RPY_CUT; }
    sampleAt(p, t, c); return r;
}
int rpySeek(RpyPlay *p, float tick, RpyCar *c) {
    int r; if (!p->count) { memset(c, 0, sizeof *c); return RPY_ATEND | RPY_ATSTART; }
    if (!finite32(tick)) tick = p->tick;
    r = place(p, tick, c); memcpy(c->spin, p->spin, 8); return r;
}
int rpyAdvance(RpyPlay *p, float ticks, RpyCar *c) {
    float t0 = p->tick, d; int r, k; uint32_t hit = 0;
    if (!p->count) { memset(c, 0, sizeof *c); return RPY_ATEND | RPY_ATSTART; }
    if (!finite32(ticks)) ticks = 0;
    r = place(p, t0 + ticks, c); d = p->tick - t0;
    if (d > 0 && d < 256.f) {           /* 通り過ぎた標本の当たりを集める */
        uint32_t b = findBlock(p, t0), e = findBlock(p, p->tick);
        for (; b <= e; b++) { int n, i; const RpySample *s = samples(p, b, &n); for (i = 0; i < n; i++) { float t = timeOf(p, blk(p, b), i); if (t > t0 && t <= p->tick) hit |= s[i].hit; } }
    }
    c->hit = hit; if (r & RPY_CUT) d = 0;
    for (k = 0; k < 2; k++) {           /* rpm → 1ティックに rpm/3600 回転 */
        float s = p->spin[k] + c->axle[k] * d * (PI2 / 3600.f); s -= PI2 * floorf(s / PI2); p->spin[k] = c->spin[k] = s >= 0 && s <= PI2 ? s : 0;
    }
    return r;
}
int rpyRecCopy(RpyRec *d, RpyPlay *p, int ticks) {
    RpyCar c; int r;
    if (!p->count) return 1;
    if (!d->have) { d->city = p->city; d->gameMode = p->mode; d->score = p->score; memcpy(d->user, p->user, sizeof d->user); d->ev = p->ev; d->evs = p->evs; d->evSeed = p->evSeed; d->pin = p->pin; d->pins = p->pins; d->knock = p->knock; d->knocks = p->knocks; d->keep = p->keep; d->keepSize = p->keepSize; d->keepCap = p->keepCap; d->keepHead = p->keepHead; d->keeps = p->keeps; rpySeek(p, (float)p->first, &c); rpyRecTick(d, &c, 1); }
    while (ticks-- > 0) {
        if (!(p->tick < (float)p->end)) { rpyRecEnd(d); return 1; }
        r = rpyAdvance(p, 1.f, &c); rpyRecTick(d, &c, r & RPY_CUT);
    }
    return 0;
}
const RpyBlock *rpyScene(const RpyPlay *p) { return p->count ? blk(p, p->scene < 0 ? 0 : (uint32_t)p->scene) : NULL; }

/* ================================================================ カメラ */
#define ANG 9.58738e-05f                /* 0x12A718 */
static const float frontOff[16][3] = {  /* 0x1C93B8: 車0〜11、12の後、12の前、13と14の前、13と14の後 */
    {0,8.4f,18.5f},{0,7.9f,18.1f},{0,7.8f,19.1f},{0,9.6f,15.6f},{0,8.4f,18.5f},{0,7.9f,18.1f},{0,7.8f,19.1f},{0,9.6f,15.6f},{0,8.6f,18.2f},{0,8.3f,18.7f},{0,8.4f,17.6f},{0,9.2f,20.2f},
    {0,11.4f,4.5f},{0,9.8f,15.2f},{0,15.3f,32.7f},{0,9,21}};
static const float sideOff[4][15][3] = {        /* 0x1C9490, 0x1C9548, 0x1C9600, 0x1C96B8 */
    {{0,1.5f,26},{0,1.5f,23},{0,1.5f,20},{0,1.5f,28},{0,1.5f,23},{0,1.5f,21},{0,1.5f,21},{0,1.5f,22},{0,1.5f,20},{0,1.5f,20},{0,1.5f,23},{0,1.5f,23},{0,1.5f,19},{0,1.5f,11},{0,2.5f,17}},
    {{11,.6f,4},{11.5f,.6f,0},{10.5f,.6f,1},{11.5f,.6f,3},{10.5f,.6f,1},{10.5f,.6f,1.5f},{11,.6f,-1},{10.5f,.6f,-2},{11.5f,.6f,-.5f},{11,.6f,1},{10.5f,.6f,1},{11,.6f,1},{3,.6f,-1.7f},{12,3.5f,-6.5f},{9.5f,3.5f,4}},
    {{0,1.5f,-28.5f},{0,1.5f,-23.5f},{0,1.5f,-28},{0,1.5f,-30},{0,1.5f,-23},{0,1.5f,-20},{0,1.5f,-28},{0,1.5f,-29},{0,1.5f,-21},{0,1.5f,-25},{0,1.5f,-24},{0,1.5f,-28},{0,1.5f,-22},{0,1,-13},{0,5.5f,-22}},
    {{11.5f,3,-5},{11,3,1},{10.5f,2,3},{11,4,-4},{11,2.5f,2},{11,4.5f,-2},{11,3,-2.5f},{10,5,-1},{11.5f,4.5f,-.5f},{11,3,-3.5f},{11.5f,3.5f,-1},{11,2.5f,1},{9.5f,3,0},{12,5,7},{9,4.5f,-6}}};
static float angf(int32_t a) { return (float)(a & 0xffff) * ANG; }
/* v * Rz(roll) * Rx(pitch) * Ry(yaw)。physics_ref.c の rotm と同じ */
static void rotm(const int32_t r[3], float m[3][3]) {
    float sx = sinf(angf(r[0])), cx = cosf(angf(r[0])), sy = sinf(angf(r[1])), cy = cosf(angf(r[1])), sz = sinf(angf(r[2])), cz = cosf(angf(r[2]));
    m[0][0] = cz*cy + sz*sx*sy; m[0][1] = sz*cx; m[0][2] = -cz*sy + sz*sx*cy; m[1][0] = -sz*cy + cz*sx*sy; m[1][1] = cz*cx; m[1][2] = sz*sy + cz*sx*cy; m[2][0] = cx*sy; m[2][1] = -sx; m[2][2] = cx*cy;
}
static void mulv(const float m[3][3], float x, float y, float z, float o[3]) { int i; for (i = 0; i < 3; i++) o[i] = x*m[0][i] + y*m[1][i] + z*m[2][i]; }
static void offset(const RpyCar *c, float x, float y, float z, float o[3]) { float m[3][3]; int i; rotm(c->rot, m); mulv((const float (*)[3])m, x, y, z, o); for (i = 0; i < 3; i++) o[i] += c->pos[i]; }
static float len3(const float a[3]) { return sqrtf(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]); }
static float dist3(const float a[3], const float b[3]) { float d[3]; int i; for (i = 0; i < 3; i++) d[i] = a[i] - b[i]; return len3(d); }
static int rnd(RpyCam *k) { k->seed = k->seed * 0x343fdu + 0x269ec3u; return (int)(k->seed >> 16 & 0x7fff); }       /* 0xE581F */

enum { M_LOOK = 2, M_BODY = 1, M_EYE = 5, M_ARM = 6 };                                  /* 元の [0x21A118] */
static void setLook(RpyCam *k, const float e[3], const float t[3], int roll) { memcpy(k->eye, e, 12); memcpy(k->target, t, 12); k->ang[2] = roll & 0xffff; k->spring = M_LOOK; }     /* 0x15370 */
static void setEye(RpyCam *k, const float e[3], const float t[3]) {                      /* 0x15470 */
    if (k->spring != M_EYE) { memset(k->eyeVel, 0, 12); memset(k->targetVel, 0, 12); memset(k->angVel, 0, 12); }
    memcpy(k->eyeGoal, e, 12); memcpy(k->targetGoal, t, 12); k->angGoal[2] = 0; k->spring = M_EYE;
}
static void setArm(RpyCam *k, const float t[3], int pitch, int yaw, int roll, float dist) {     /* 0x15520 */
    if (k->spring != M_ARM) { memset(k->angVel, 0, 12); memset(k->targetVel, 0, 12); }
    memcpy(k->targetGoal, t, 12); k->angGoal[0] = pitch; k->angGoal[1] = yaw; k->angGoal[2] = roll; k->dist = dist; k->spring = M_ARM;
}
static void gains(RpyCam *k, float eg, float ek, float tg, float tk) { k->gain[0] = eg; k->gain[1] = ek; k->gain[2] = tg; k->gain[3] = tk; }
static void springV(float x[3], float v[3], const float goal[3], float g, float keep) { int i; for (i = 0; i < 3; i++) { v[i] = v[i]*keep + (goal[i] - x[i])*g; x[i] += v[i]; } }
static void springA(RpyCam *k, int i) { k->angVel[i] = (int32_t)((float)k->angVel[i] * k->angGain[1] + (float)wrap16(k->angGoal[i] - k->ang[i]) * k->angGain[0]); k->ang[i] = (k->ang[i] + k->angVel[i]) & 0xffff; }
static void lookAxis(RpyCam *k) {                                                       /* 0x14F40 の後に Z 回転 */
    float z[3], x[3], y[3], l, s = sinf(angf(k->ang[2])), c = cosf(angf(k->ang[2])); int i;
    for (i = 0; i < 3; i++) z[i] = k->eye[i] - k->target[i];
    l = len3(z); if (!(l > 1e-6f)) { z[0] = z[1] = 0; z[2] = l = 1.f; }
    for (i = 0; i < 3; i++) z[i] /= l;
    l = sqrtf(z[0]*z[0] + z[2]*z[2]); if (l > 1e-6f) { x[0] = z[2]/l; x[2] = -z[0]/l; } else { x[0] = 1.f; x[2] = 0; }
    x[1] = 0; y[0] = z[1]*x[2]; y[1] = z[2]*x[0] - z[0]*x[2]; y[2] = -z[1]*x[0];
    for (i = 0; i < 3; i++) { k->axis[0][i] = x[i]*c - y[i]*s; k->axis[1][i] = x[i]*s + y[i]*c; k->axis[2][i] = z[i]; }
    k->roll = k->ang[2];
}
static void bodyAxis(RpyCam *k) {       /* 角度で向きを決める視点。注視点とrollも作る */
    float *z = k->axis[2], l, x0, x2, y0, y1, y2; int i;
    rotm(k->ang, k->axis);
    if (k->spring == M_ARM) for (i = 0; i < 3; i++) k->eye[i] = k->target[i] + z[i] * k->dist;
    else for (i = 0; i < 3; i++) k->target[i] = k->eye[i] - z[i] * 20.f;
    l = sqrtf(z[0]*z[0] + z[2]*z[2]); if (!(l > 1e-6f)) { k->roll = 0; return; }
    x0 = z[2]/l; x2 = -z[0]/l; y0 = z[1]*x2; y1 = l; y2 = -z[1]*x0;
    k->roll = toInt(angOf(atan2f(-(k->axis[0][0]*y0 + k->axis[0][1]*y1 + k->axis[0][2]*y2), k->axis[0][0]*x0 + k->axis[0][2]*x2)), 65536.f) & 0xffff;
}
static void apply(RpyCam *k) {          /* 0x16330 */
    if (k->spring == M_EYE) { springV(k->eye, k->eyeVel, k->eyeGoal, k->gain[0], k->gain[1]); springV(k->target, k->targetVel, k->targetGoal, k->gain[2], k->gain[3]); springA(k, 2); }
    if (k->spring == M_ARM) { int i; springV(k->target, k->targetVel, k->targetGoal, k->gain[2], k->gain[3]); for (i = 0; i < 3; i++) springA(k, i); }
    if (k->spring == M_ARM || k->spring == M_BODY) bodyAxis(k); else lookAxis(k);
}
static float zoom(const RpyCam *k) { float f = (400.f - k->far) * .00125f; return f < 0 ? 0 : f; }

static void goalSpin(RpyCam *k, const RpyCar *c) {                                      /* 0x12300 */
    float t[3]; int yaw = (int)angOf(atan2f(-k->axis[0][2], k->axis[2][2]));      /* 視点から見る向き 0x21A0C8 */
    t[0] = c->pos[0]; t[1] = c->pos[1] + 5.f; t[2] = c->pos[2];
    if (k->init) { memcpy(k->target, t, 12); k->ang[0] = 0x2000; k->ang[1] = -c->rot[1] & 0xffff; k->ang[2] = 0; k->spring = 3; k->angGain[0] = .9f; k->angGain[1] = .1f; k->gain[2] = .9f; k->gain[3] = .1f; k->init = 0; }
    setArm(k, t, 0, yaw + 0x60, 0, 60.f);
}
static void goalRandom(RpyCam *k, const RpyCar *c, const RpyWorld *w) {                 /* 0x12590 */
    float *A = k->a, *B = k->b, T[3], y, v[3], m[3][3]; int i;
    if (k->far > 500.f) k->init = 1;
    if (k->init) {
        offset(c, 0, 5.f, 0, A); v[0] = ((float)rnd(k) * 3.05185e-05f - .5f) * 68.f; v[1] = ((float)rnd(k) * 3.05185e-05f - .5f) * 16.f; v[2] = (float)rnd(k) * .00082399976f + 27.f;
        rotm(c->rot, m); mulv((const float (*)[3])m, v[0], v[1], v[2], B);
        if (w && w->sweep) w->sweep(w->user, A, B, 5.f, 1); else for (i = 0; i < 3; i++) A[i] += B[i];
        { float s = (float)rnd(k) * 3.05185e-05f + 2.f; for (i = 0; i < 3; i++) B[i] = c->vel[i] * s; }
        setLook(k, A, c->pos, 0); k->gain[0] = .9f; k->gain[1] = .2f;
        i = rnd(k) & 0x7fff; k->r[0] = (i & 0x4000 ? i - 0x8000 : i) >> 2; i = rnd(k) & 0x7fff; k->r[1] = (i & 0x4000 ? i - 0x8000 : i) >> 8; k->r[2] = rnd(k) & 3; k->init = 0;
    }
    for (i = 0; i < 3; i++) B[i] *= .98f;
    if (w && w->sweep) w->sweep(w->user, A, B, 5.f, 0); else for (i = 0; i < 3; i++) A[i] += B[i];
    if (w && w->ground) {               /* 0x28540(見えない壁から離す)は省いた */
        if (w->ground(w->user, A, 5.f, &y)) { if (A[1] - 5.f < y) A[1] = y + 5.f; if (A[1] - 100.f > y) A[1] = y + 100.f; } else k->init = 1;
    }
    offset(c, 0, 5.f, k->r[2] & 2 ? 20.f : 0, T);
    k->r[0] += k->r[1]; if (k->r[0] < -0x1800 || k->r[0] > 0x1800) k->r[1] += k->r[1] < 0 ? 1 : k->r[1] > 0 ? -1 : 0;
    setLook(k, A, T, k->r[0]); k->fov = k->r[2] & 1 ? zoom(k) * 28.f + 27.f : 43.f;
}
static void goalFixed(RpyCam *k, const RpyCar *c) {                                     /* 0x12AD0 */
    float t[3], e[3], d[3], m[3][3], l[3]; int i; memcpy(t, c->pos, 12); t[1] += 8.f; memcpy(e, k->fix, 12);
    rotm(c->rot, m); for (i = 0; i < 3; i++) d[i] = e[i] - c->pos[i];
    for (i = 0; i < 3; i++) l[i] = d[0]*m[i][0] + d[1]*m[i][1] + d[2]*m[i][2];
    if (fabsf(l[0]) < 12.f && l[1] > 0 && l[1] < 12.f && fabsf(l[2]) < 27.f) e[1] += 10.f;              /* 車が視点を踏む時 */
    if (k->init) { setLook(k, k->fix, t, 0); gains(k, .3f, 0, .3f, .3f); k->init = 0; }
    setEye(k, e, t); k->fov = (zoom(k) + 1.f) * 30.f;
}
static void goalBody(RpyCam *k, const RpyCar *c) {                                      /* 0x4F2C0 */
    int back = k->view == RPC_BACK, id = c->car < 0 || c->car > 14 ? 0 : c->car; const float *o = frontOff[id < 12 ? id : id == 12 ? 13 - back : 14 + back]; float t[3];
    if (k->init) { k->fov = 40.f; k->init = 0; }
    offset(c, o[0], o[1], back ? -o[2] : o[2], t);
    if (back) setArm(k, t, c->rot[0] + 0xfe80, c->rot[1], c->rot[2], 20.f); else setArm(k, t, 0xfe80 - c->rot[0], c->rot[1] + 0x8000, -c->rot[2], 20.f);
    k->angGain[0] = .98f; k->angGain[1] = .08f; k->gain[2] = 1.f; k->gain[3] = .08f;
}
static void goalSide(RpyCam *k, const RpyCar *c) {                                      /* 0x4F480 */
    static const uint8_t tab[6] = {0, 1, 1, 2, 3, 3}; int s = k->sub < 0 || k->sub > 5 ? 0 : k->sub, id = c->car < 0 || c->car > 14 ? 0 : c->car; const float *o = sideOff[tab[s]][id];
    if (k->init) { k->fov = 40.f; k->init = 0; }
    offset(c, s == 2 || s == 5 ? -o[0] : o[0], o[1], o[2], k->eye); k->spring = M_BODY;
    if (s < 3) { k->ang[0] = -c->rot[0]; k->ang[1] = c->rot[1] + 0x8000; k->ang[2] = -c->rot[2]; } else memcpy(k->ang, c->rot, 12);
}
static void goalOrbit(RpyCam *k, const RpyCar *c, const RpyWorld *w) {                  /* 0x4F740 */
    float t[3], d, o[3], m[3][3], h; int32_t a[3]; int amp;
    if (k->init) { k->fov = 65.f; k->r[1] = k->r[2] = 0; k->init = 0; }                 /* r[0] は前の値を引き継ぐ(元のとおり) */
    k->r[0] = (k->r[0] + 0x60) & 0xffff; if (!(k->sub & 1)) k->r[1] = (k->r[1] + 0x50) & 0xffff; if (!(k->sub & 2)) k->r[2] = (k->r[2] + 0x40) & 0xffff;
    amp = 0xe00 - (int)(sinf(angf(k->r[2])) * -3072.f); d = sinf(angf(k->r[1])) * 25.f + 45.f;
    a[0] = c->rot[0] - amp; a[1] = c->rot[1] + k->r[0]; a[2] = c->rot[2]; memcpy(t, c->pos, 12); t[1] += 10.f;
    rotm(a, m); mulv((const float (*)[3])m, 0, 0, d, o); if (w && w->cast && w->cast(w->user, t, o, &h)) d *= h;
    setArm(k, t, a[0], a[1], a[2], d); k->angGain[0] = .9f; k->angGain[1] = .1f; k->gain[2] = .9f; k->gain[3] = .1f;
}
static void roadPoint(RpyCam *k, const RpyCar *c, const RpyWorld *w, float ahead) {     /* 進む先へ壁に沿って伸ばし、近い道の点へ寄せる */
    float p[3], d[3]; int i; memcpy(p, c->pos, 12); d[0] = sinf(angf(c->heading)) * ahead; d[1] = 0; d[2] = cosf(angf(c->heading)) * ahead;
    if (w && w->sweep) w->sweep(w->user, p, d, 0, 1); else for (i = 0; i < 3; i++) p[i] += d[i];
    if (!(w && w->path && w->path(w->user, p, k->a))) memcpy(k->a, p, 12);
}
static void goalRoad(RpyCam *k, const RpyCar *c, const RpyWorld *w) {                   /* 0x4FB40 */
    static const float up[4] = {10, 20, 30, 40}; float e[3], q;
    if (k->init) { k->sub = 1; k->r[3] = 60; roadPoint(k, c, w, 285.f); memcpy(e, k->a, 12); e[1] += k->height; setLook(k, e, c->pos, 0); gains(k, 1.f, 0, .8f, .1f); k->init = 0; }
    k->height = up[k->sub & 3]; if (k->r[3] > 0) k->r[3]--;
    if ((dist3(k->a, c->pos) > 1000.f || fabsf(k->a[1] - c->pos[1]) > 190.f) && k->r[3] <= 0) { k->r[3] = 60; roadPoint(k, c, w, 950.f); setLook(k, k->a, c->pos, 0); }
    q = dist3(k->a, c->pos) - 50.f; if (q > 550.f) k->fov = 5.f; else if (q <= 0) k->fov = 50.f; else { q = (550.f - q) / 550.f; k->fov = q*q*45.f + 5.f; }
    memcpy(e, k->a, 12); e[1] += k->height; setEye(k, e, c->pos); gains(k, 1.f, 0, .8f, .2f);
}
static void onPath(RpyCam *k, const RpyPlay *p) {                                       /* 0x513E0 の結果を読む */
    const RpyBlock *b = p ? rpyScene(p) : NULL; const RpyTrack *t; const float *q; float u, w[4]; int i, j, n, id[4];
    if (!b || !b->track || b->track > p->tracks) return;
    t = &p->track[b->track - 1]; q = p->trackPt + t->first * 6u; n = t->n; u = (p->tick - (float)t->tick) / (float)t->step; u = u < 0 ? 0 : u > (float)(n - 1) ? (float)(n - 1) : u;
    j = (int)u; if (j > n - 2) j = n - 2;
    if (j < 0) j = 0;
    u -= (float)j;
    for (i = 0; i < 4; i++) id[i] = clampi(j - 1 + i, 0, n - 1) * 6;
    w[0] = -.5f*u*(1.f-u)*(1.f-u); w[1] = 1.f + u*u*(1.5f*u - 2.5f); w[2] = u*(.5f + u*(2.f - 1.5f*u)); w[3] = .5f*u*u*(u-1.f);
    if (n > 1 && j == 0) { w[1] += 2.f*w[0]; w[2] -= w[0]; w[0] = 0; }               /* 端の外の点は、まっすぐ伸ばした所 */
    if (n > 1 && j == n - 2) { w[2] += 2.f*w[3]; w[1] -= w[3]; w[3] = 0; }
    for (i = 0; i < 6; i++) { float v = q[id[0]+i]*w[0] + q[id[1]+i]*w[1] + q[id[2]+i]*w[2] + q[id[3]+i]*w[3]; if (i < 3) k->eye[i] = v; else k->target[i-3] = v; }
    k->ang[2] = 0; k->spring = M_LOOK; k->fov = t->fov; k->init = 0;
}
void rpyCamInit(RpyCam *k, uint32_t seed) { memset(k, 0, sizeof *k); k->seed = seed; k->fov = 60.f; k->target[2] = -1.f; k->axis[0][0] = k->axis[1][1] = k->axis[2][2] = 1.f; k->init = 1; k->far = 1.f; }
void rpyCamView(RpyCam *k, int view, int sub) { k->view = view < 0 || view >= RPC_COUNT ? RPC_CHASE : view; k->sub = view == RPC_SIDE ? clampi(sub, 0, 5) : sub & 3; k->init = 1; }
void rpyCamScene(RpyCam *k, const RpyPlay *p) { const RpyBlock *b = rpyScene(p); if (!b) return; rpyCamView(k, b->cam, 0); memcpy(k->fix, b->camPos, 12); }
void rpyCamKey(RpyCam *k, unsigned q) {
    if (k->view == RPC_SIDE) {
        if (q & RPK_UP) k->sub = 0; else if (k->sub <= 2) { if (q & RPK_LEFT) k->sub = 1; if (q & RPK_RIGHT) k->sub = 2; }
        if (q & RPK_DOWN) k->sub = 3; else if (k->sub >= 3) { if (q & RPK_LEFT) k->sub = 4; if (q & RPK_RIGHT) k->sub = 5; }
    } else if (k->view == RPC_ORBIT) { if (q & 12u) k->sub ^= 1; if (q & 3u) k->sub ^= 2; }
    else if (k->view == RPC_ROAD && !k->init) { if (q & RPK_UP) k->sub = (k->sub + 1) & 3; if (q & RPK_DOWN) k->sub = (k->sub - 1) & 3; }
}
void rpyCamAim(RpyCam *k, const float ball[3], const float car[3]) {                      /* 0x65066、0x651F0 */
    float x = ball[0] - car[0], y = ball[1] - (car[1] + 20.f), z = ball[2] - car[2], h = sqrtf(x*x + z*z);
    setArm(k, ball, (int)angOf(atan2f(y, h)), (int)angOf(atan2f(-x, -z)), 0, sqrtf(h*h + y*y)); k->view = RPC_AIM; k->init = 0;
}
static void goal(RpyCam *k, const RpyCar *c, const RpyWorld *w) {
    switch (k->view) {
    case RPC_SPIN: goalSpin(k, c); break;       case RPC_RANDOM: goalRandom(k, c, w); break;
    case RPC_FIXED: goalFixed(k, c); break;     case RPC_FRONT: case RPC_BACK: goalBody(k, c); break;
    case RPC_SIDE: goalSide(k, c); break;       case RPC_ORBIT: goalOrbit(k, c, w); break;
    case RPC_ROAD: goalRoad(k, c, w); break;    default: break;
    }
}
/* 元の1フレームは「寄せる → 描く → 車を動かす → 次の目標」なので、描く車とカメラの目標は同じ時刻の車から決まる。ここでは車を渡して 目標 → 寄せる の順 */
int rpyCamStep(RpyCam *k, const RpyCar *c, const RpyPlay *p, const RpyWorld *w) {
    if (k->view == RPC_CHASE) return 0;
    if (k->view == RPC_PATH) { onPath(k, p); lookAxis(k); }
    else {
        int init = k->init, i; goal(k, c, w);
        if (init && k->spring == M_ARM && dist3(k->target, c->pos) > 200.f) {          /* 遠くの場面へ移った時は、ばねで引きずらない(元に無い処理) */
            memcpy(k->target, k->targetGoal, 12); memset(k->targetVel, 0, 12); for (i = 0; i < 3; i++) { k->ang[i] = k->angGoal[i] & 0xffff; k->angVel[i] = 0; }
        }
        apply(k);
    }
    k->far = dist3(k->eye, k->target);
    return 1;
}
