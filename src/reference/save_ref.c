/* save_ref.h を参照。 */
#include <string.h>
#include "save_ref.h"

/* 既定値 0x12A778 (0x14450 が写す)。攻略順の表 0x5F390、段階 0x5F5A0、比較の向き 0x1A2828+8。 */
static const SaveOpt DEF = { 4, 3, 3, { 0, 1, 2 }, 7, 4, 6, 0, 1, 0, { 0 } };

static uint32_t crc32(uint32_t c, const uint8_t *p, size_t n) {
    c = ~c;
    while(n--) { c ^= *p++; for(int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}
static void put(uint8_t **p, uint32_t v, int n) { while(n--) { *(*p)++ = (uint8_t)v; v >>= 8; } }
static uint32_t get(const uint8_t **p, int n) { uint32_t v = 0; for(int i = 0; i < n; i++) v |= (uint32_t)*(*p)++ << 8 * i; return v; }
/* CRC の欄 (12..15) を除いた全体 */
static uint32_t sum(const uint8_t *b, size_t n) { return crc32(crc32(0, b, 12), b + SAVE_HEAD, n - SAVE_HEAD); }

static int opt_ok(const SaveOpt *o) {
    return o->time_setting <= 8 && o->time_difficulty <= 8 && o->traffic_difficulty <= 8 && o->bgm[0] <= 3 && o->bgm[1] <= 3 && o->bgm[2] <= 3
        && o->vol_music <= 8 && o->vol_se <= 8 && o->vol_voice <= 8 && o->vibration <= 1 && o->locks <= 1;
}
static int empty(const SaveRec *r) { return r->cabbie == SAVE_EMPTY; }
/* 日付は 2000/1/1 からの番号 1..47616 にする (どの月も 31 日と数える)。0 = 不明 */
static int date_pack(int32_t d, uint32_t *out) {
    int y = d / 10000, m = d / 100 % 100, a = d % 100;
    *out = 0;
    if(d == 0) return 1;
    if(d < 0 || y < 2000 || y > 2127 || m < 1 || m > 12 || a < 1 || a > 31) return 0;
    *out = (uint32_t)(((y - 2000) * 12 + m - 1) * 31 + a);
    return 1;
}
#define DATES (128u * 12 * 31)
static int32_t date_open(uint32_t v) { return v ? (int32_t)((2000 + (v - 1) / 372) * 10000 + ((v - 1) / 31 % 12 + 1) * 100 + (v - 1) % 31 + 1) : 0; }
static const SaveRec NONE = { -1, 0, SAVE_EMPTY, 0 };
/* 版 1 の記録: 値 n B、日付 2B (年-2000 << 9 | 月 << 5 | 日)、運転手 | 乗り物 << 4 */
static int rec_get(const uint8_t **p, SaveRec *r, int n) {
    uint32_t v = get(p, n), a = get(p, 2), b = get(p, 1), chk;
    r->value = (int32_t)(v & 0x7FFFFFFF); r->cabbie = b & 15; r->vehicle = b >> 4 & 3;
    r->date = a ? (int32_t)((2000 + (a >> 9)) * 10000 + (a >> 5 & 15) * 100 + (a & 31)) : 0;
    if(b >> 6 || v >> 31 || r->cabbie > SAVE_CHEAT || !date_pack(r->date, &chk) || (a && !chk)) return 0;
    if(empty(r)) { if(v || a || r->vehicle) return 0; *r = NONE; }
    return 1;
}

/* ================= 版 2 の表 =================
   日付: 一番古い番号 16bit、幅 5bit。記録ごとには 0 = 不明、ほかは一番古い日からの差 + 1。
   表 (街 15、クレイジーX 25): 件数 4bit、クレイジーXだけ「この後に隠しコマンドの記録」1bit。1 件以上なら、並び 1bit、値の幅 5bit、最初の値。
   2 件以上なら、差の幅 5bit、残りの差 (並び = 1 なら順位どおりに並んでいるので上の行との差、0 なら値そのもの)。
   続けて記録ごとに、日付と、運転手 * 4 + 乗り物 6bit。ビットは下の桁から詰め、最後のバイトの余りは 0。 */
typedef struct { uint8_t *w; const uint8_t *r; size_t at, end; int bad; } Bits;     /* at、end はビット */
static void bput(Bits *b, uint32_t v, int n) {
    if(b->at + (size_t)n > b->end) { b->bad = 1; return; }
    for(int i = 0; i < n; i++, b->at++) b->w[b->at >> 3] |= (uint8_t)((v >> i & 1) << (b->at & 7));
}
static uint32_t bget(Bits *b, int n) {
    uint32_t v = 0;
    if(b->at + (size_t)n > b->end) { b->bad = 1; return 0; }
    for(int i = 0; i < n; i++, b->at++) v |= (uint32_t)(b->r[b->at >> 3] >> (b->at & 7) & 1) << i;
    return v;
}
static int width(uint32_t v) { int n = 0; while(v) { n++; v >>= 1; } return n; }
typedef struct { uint32_t first; int w; } Days;
static int is_cheat(const SaveRec *r, int lower) { return r->cabbie == SAVE_CHEAT && !r->vehicle && !r->date && r->value == (lower ? 0xFFFFFF : 0); }     /* prog_unlock_all が書く形 */

/* stage -1 = 街 */
static int table_put(Bits *b, const SaveRec *t, int rows, int stage, const Days *day) {
    const SaveRec *q[SAVE_PLACES]; int n = 0, cheat = 0, order = 1, w = 0, lower = stage >= 0 && save_lower_better(stage);
    for(int i = 0; i < rows; i++) if(!empty(&t[i])) q[n++] = &t[i];
    if(stage >= 0 && n && is_cheat(q[n - 1], lower)) { cheat = 1; n--; }
    for(int i = 0; i < n; i++) {
        if(q[i]->value < 0 || (stage >= 0 && q[i]->value > 0xFFFFFF) || q[i]->cabbie > SAVE_CHEAT || q[i]->vehicle > 3) return 0;
        if(i && (lower ? q[i]->value < q[i - 1]->value : q[i]->value > q[i - 1]->value)) order = 0;
    }
    bput(b, (uint32_t)n, 4); if(stage >= 0) bput(b, (uint32_t)cheat, 1);
    if(!n) return 1;
#define STEP(i) (uint32_t)(!order ? q[i]->value : lower ? q[i]->value - q[i - 1]->value : q[i - 1]->value - q[i]->value)
    bput(b, (uint32_t)order, 1); bput(b, (uint32_t)width((uint32_t)q[0]->value), 5); bput(b, (uint32_t)q[0]->value, width((uint32_t)q[0]->value));
    if(n > 1) {
        for(int i = 1; i < n; i++) if(width(STEP(i)) > w) w = width(STEP(i));
        bput(b, (uint32_t)w, 5); for(int i = 1; i < n; i++) bput(b, STEP(i), w);
    }
    for(int i = 0; i < n; i++) {
        uint32_t d;
        if(!date_pack(q[i]->date, &d)) return 0;
        bput(b, d ? d - day->first + 1 : 0, day->w); bput(b, (uint32_t)(q[i]->cabbie << 2 | q[i]->vehicle), 6);
    }
    return 1;
}
static int table_get(Bits *b, SaveRec *t, int rows, int stage, const Days *day) {
    int n = (int)bget(b, 4), cheat = stage >= 0 && bget(b, 1), lower = stage >= 0 && save_lower_better(stage), order, w; int64_t v;
    if(b->bad || n + cheat > rows) return 0;
    if(cheat) t[n] = (SaveRec){ lower ? 0xFFFFFF : 0, 0, SAVE_CHEAT, 0 };
    if(!n) return 1;
    order = (int)bget(b, 1); w = (int)bget(b, 5); v = bget(b, w); t[0].value = (int32_t)v; w = n > 1 ? (int)bget(b, 5) : 0;
    for(int i = 0; ; ) {
        if(v < 0 || v > (stage >= 0 ? 0xFFFFFF : 0x7FFFFFFF)) return 0;
        t[i].value = (int32_t)v;
        if(++i == n) break;
        uint32_t s = bget(b, w); v = !order ? (int64_t)s : lower ? v + s : v - s;
    }
    for(int i = 0; i < n; i++) {
        uint32_t d = bget(b, day->w), c = bget(b, 6);
        if(d) d += day->first - 1;
        if(d > DATES || c >> 2 > SAVE_CHEAT || c >> 2 == SAVE_EMPTY) return 0;
        t[i].date = date_open(d); t[i].cabbie = (uint8_t)(c >> 2); t[i].vehicle = c & 3;
    }
    return !b->bad;
}

void save_default(SaveData *d) {
    memset(d, 0, sizeof *d);
    d->opt = DEF;
    for(int i = 0; i < SAVE_CITIES * SAVE_RULES * SAVE_PLACES; i++) d->arcade[i / (SAVE_RULES * SAVE_PLACES)][i / SAVE_PLACES % SAVE_RULES][i % SAVE_PLACES] = NONE;
    for(int i = 0; i < SAVE_STAGES * SAVE_RANKS; i++) d->crazy[i / SAVE_RANKS][i % SAVE_RANKS] = NONE;
}

static int days(const SaveRec *r, int n, uint32_t *lo, uint32_t *hi) {
    uint32_t d;
    for(int i = 0; i < n; i++) if(!empty(&r[i])) { if(!date_pack(r[i].date, &d)) return 0; if(d && d < *lo) *lo = d; if(d > *hi) *hi = d; }
    return 1;
}
size_t save_encode(const SaveData *d, uint8_t *buf, size_t cap) {
    const SaveOpt *o = &d->opt;
    uint8_t *p = buf;
    uint32_t lo = DATES + 1, hi = 0;
    Bits b = { buf, NULL, (SAVE_HEAD + 16) * 8, 0, 0 };
    Days day;
    size_t n;
    if(cap > SAVE_MAX) cap = SAVE_MAX;
    if(cap < SAVE_HEAD + 16 || !opt_ok(o)) return 0;
    b.end = cap * 8; memset(buf, 0, cap);
    if(!days(&d->arcade[0][0][0], SAVE_CITIES * SAVE_RULES * SAVE_PLACES, &lo, &hi) || !days(&d->crazy[0][0], SAVE_STAGES * SAVE_RANKS, &lo, &hi)) return 0;
    day.first = hi ? lo : 0; day.w = hi ? width(hi - lo + 1) : 0;
    bput(&b, day.first, 16); bput(&b, (uint32_t)day.w, 5);
    for(int c = 0; c < SAVE_CITIES; c++) for(int m = 0; m < SAVE_RULES; m++) if(!table_put(&b, d->arcade[c][m], SAVE_PLACES, -1, &day)) return 0;
    for(int s = 0; s < SAVE_STAGES; s++) if(!table_put(&b, d->crazy[s], SAVE_RANKS, s, &day)) return 0;
    if(b.bad) return 0;
    n = (b.at + 7) >> 3;
    memcpy(p, "CT3S", 4); p += 4; put(&p, SAVE_VER, 2); put(&p, (uint32_t)n, 2); put(&p, d->serial, 4); put(&p, 0, 4);
    put(&p, o->time_setting, 1); put(&p, o->time_difficulty, 1); put(&p, o->traffic_difficulty, 1);
    for(int i = 0; i < 3; i++) put(&p, o->bgm[i], 1);
    put(&p, o->vol_music, 1); put(&p, o->vol_se, 1); put(&p, o->vol_voice, 1); put(&p, o->pad_layout, 1); put(&p, o->vibration, 1); put(&p, o->locks, 1);
    for(int i = 0; i < 4; i++) put(&p, o->spare[i], 1);
    p = buf + 12; put(&p, sum(buf, n), 4);
    return n;
}

SaveErr save_decode(SaveData *out, const uint8_t *buf, size_t len) {
    SaveData t, *d = &t;
    SaveOpt *o = &t.opt;
    const uint8_t *p = buf + 4;
    uint32_t ver, n, crc;
    if(!buf || len < SAVE_HEAD) return SAVE_SHORT;
    if(memcmp(buf, "CT3S", 4)) return SAVE_MAGIC;
    ver = get(&p, 2); n = get(&p, 2);
    if(ver > SAVE_VER) return SAVE_NEWER;
    if(ver < 1 || (ver == 1 ? n != SAVE_V1 : n < SAVE_HEAD + 16 || n > SAVE_MAX)) return SAVE_LENGTH;
    if(len < n) return SAVE_SHORT;
    save_default(d);
    d->serial = get(&p, 4); crc = get(&p, 4);
    if(crc != sum(buf, n)) return SAVE_CRC;
    o->time_setting = get(&p, 1); o->time_difficulty = get(&p, 1); o->traffic_difficulty = get(&p, 1);
    for(int i = 0; i < 3; i++) o->bgm[i] = get(&p, 1);
    o->vol_music = get(&p, 1); o->vol_se = get(&p, 1); o->vol_voice = get(&p, 1); o->pad_layout = get(&p, 1); o->vibration = get(&p, 1); o->locks = get(&p, 1) == 1;                        /* 知らない値は 0 とみなす: 記録は捨てない */
    for(int i = 0; i < 4; i++) o->spare[i] = get(&p, 1);
    if(!opt_ok(o)) return SAVE_RANGE;
    if(ver == 1) {                                                                /* 街の 6〜10 位は空のまま */
        for(int c = 0; c < SAVE_CITIES; c++) for(int m = 0; m < SAVE_RULES; m++) for(int r = 0; r < 5; r++) if(!rec_get(&p, &d->arcade[c][m][r], 4)) return SAVE_RANGE;
        for(int s = 0; s < SAVE_STAGES; s++) for(int r = 0; r < 5; r++) if(!rec_get(&p, &d->crazy[s][r], 3)) return SAVE_RANGE;
    } else {
        Bits b = { NULL, buf, (SAVE_HEAD + 16) * 8, n * 8, 0 };
        Days day;
        day.first = bget(&b, 16); day.w = (int)bget(&b, 5);
        if(day.w > 16 || day.first > DATES || (day.w && !day.first)) return SAVE_RANGE;
        for(int c = 0; c < SAVE_CITIES; c++) for(int m = 0; m < SAVE_RULES; m++) if(!table_get(&b, d->arcade[c][m], SAVE_PLACES, -1, &day)) return SAVE_RANGE;
        for(int s = 0; s < SAVE_STAGES; s++) if(!table_get(&b, d->crazy[s], SAVE_RANKS, s, &day)) return SAVE_RANGE;
        if(b.end - b.at > 7 || bget(&b, (int)(b.end - b.at))) return SAVE_RANGE;
    }
    *out = t;
    return SAVE_OK;
}

int save_pick(SaveData *d, const uint8_t *a, size_t alen, const uint8_t *b, size_t blen, SaveErr *ea, SaveErr *eb) {
    SaveData t;
    save_default(d);
    *ea = save_decode(d, a, alen);
    *eb = save_decode(&t, b, blen);
    if(*eb != SAVE_OK) return *ea == SAVE_OK ? 0 : -1;
    if(*ea == SAVE_OK && (int32_t)(t.serial - d->serial) <= 0) return 0;          /* 差で比べるので一周しても正しい */
    *d = t;
    return 1;
}

int save_lower_better(int stage) { return stage != 0 && stage != 1 && stage != 7; }  /* 距離 2 つと輪くぐりだけ大きいほど上 */

int save_insert(SaveRec *t, int n, const SaveRec *r, int lower) {
    int i = 0;
    while(i < n && !empty(&t[i]) && (lower ? t[i].value <= r->value : t[i].value >= r->value)) i++;
    if(i == n) return -1;
    memmove(t + i + 1, t + i, (size_t)(n - 1 - i) * sizeof *t);
    t[i] = *r;
    return i;
}

int save_cleared(const SaveData *d, int s) {
    for(int r = 0; r < SAVE_RANKS; r++) if(!empty(&d->crazy[s][r])) return 1;
    return 0;
}
static uint32_t mask(const SaveData *d) { uint32_t m = 0; for(int s = 0; s < SAVE_STAGES; s++) m |= (uint32_t)save_cleared(d, s) << s; return m; }
/* 必要なステージの集合。0 = 最初から選べる */
static const uint32_t NEED[SAVE_STAGES] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    3u << 0, 3u << 1, 3u << 2, 3u << 3, 3u << 4, 3u << 6, 3u << 7, 3u << 8, 3u << 9, 3u << 10,          /* 2-A..2-J (1-F と 1-G の組は無い) */
    1u << 12 | 1u << 13 | 1u << 14 | 1u << 17 | 1u << 18 | 1u << 19,                                    /* 3-A */
    1u << 14 | 1u << 15 | 1u << 16 | 1u << 19 | 1u << 20 | 1u << 21,                                    /* 3-B */
    3u << 22 };                                                                                         /* S-S */
int save_open(const SaveData *d, int s) { return (mask(d) & NEED[s]) == NEED[s]; }

int save_level(const SaveData *d) {
    static const uint32_t G[4] = { 0xFFF, 0x3FF000, 3u << 22, 1u << 24 };
    uint32_t m = mask(d);
    int n = 0;
    while(n < 4 && (m & G[n]) == G[n]) n++;
    return n;
}
