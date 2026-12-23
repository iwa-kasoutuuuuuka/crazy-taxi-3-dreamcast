/* save_ref.h を参照。 */
#include <string.h>
#include "save_ref.h"

/* 既定値 0x12A778 (0x14450 が写す)。攻略順の表 0x5F390、段階 0x5F5A0、比較の向き 0x1A2828+8。 */
static const SaveOpt DEF = { 4, 3, 3, { 0, 1, 2 }, 7, 4, 6, 0, 1, 0 };

static uint32_t crc32(uint32_t c, const uint8_t *p, size_t n) {
    c = ~c;
    while(n--) { c ^= *p++; for(int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}
static void put(uint8_t **p, uint32_t v, int n) { while(n--) { *(*p)++ = (uint8_t)v; v >>= 8; } }
static uint32_t get(const uint8_t **p, int n) { uint32_t v = 0; for(int i = 0; i < n; i++) v |= (uint32_t)*(*p)++ << 8 * i; return v; }
/* CRC の欄 (12..15) を除いた全体 */
static uint32_t sum(const uint8_t *b) { return crc32(crc32(0, b, 12), b + SAVE_HEAD, SAVE_SIZE - SAVE_HEAD); }

static int opt_ok(const SaveOpt *o) {
    return o->time_setting <= 8 && o->time_difficulty <= 8 && o->traffic_difficulty <= 8 && o->bgm[0] <= 3 && o->bgm[1] <= 3 && o->bgm[2] <= 3
        && o->vol_music <= 8 && o->vol_se <= 8 && o->vol_voice <= 8 && o->vibration <= 1 && o->locks <= 1;
}
static int empty(const SaveRec *r) { return r->cabbie == SAVE_EMPTY; }
/* 日付を 16bit に。年は 2000..2127 */
static int date_pack(int32_t d, uint32_t *out) {
    int y = d / 10000, m = d / 100 % 100, a = d % 100;
    *out = 0;
    if(d == 0) return 1;
    if(d < 0 || y < 2000 || y > 2127 || m < 1 || m > 12 || a < 1 || a > 31) return 0;
    *out = (uint32_t)((y - 2000) << 9 | m << 5 | a);
    return 1;
}
static int rec_put(uint8_t **p, const SaveRec *r, int n) {
    uint32_t date;
    if(empty(r)) { put(p, 0, n); put(p, 0, 2); put(p, SAVE_EMPTY, 1); return 1; }
    if(r->value < 0 || (n == 3 && r->value > 0xFFFFFF) || r->cabbie > SAVE_CHEAT || r->vehicle > 3 || !date_pack(r->date, &date)) return 0;
    put(p, (uint32_t)r->value, n); put(p, date, 2); put(p, (uint32_t)(r->cabbie | r->vehicle << 4), 1);
    return 1;
}
static const SaveRec NONE = { -1, 0, SAVE_EMPTY, 0 };
static int rec_get(const uint8_t **p, SaveRec *r, int n) {
    uint32_t v = get(p, n), a = get(p, 2), b = get(p, 1), chk;
    r->value = (int32_t)(v & 0x7FFFFFFF); r->cabbie = b & 15; r->vehicle = b >> 4 & 3;
    r->date = a ? (int32_t)((2000 + (a >> 9)) * 10000 + (a >> 5 & 15) * 100 + (a & 31)) : 0;
    if(b >> 6 || v >> 31 || r->cabbie > SAVE_CHEAT || !date_pack(r->date, &chk) || chk != a) return 0;
    if(empty(r)) { if(v || a || r->vehicle) return 0; *r = NONE; }
    return 1;
}

void save_default(SaveData *d) {
    memset(d, 0, sizeof *d);
    d->opt = DEF;
    for(int i = 0; i < SAVE_CITIES * SAVE_RULES * SAVE_RANKS; i++) d->arcade[i / (SAVE_RULES * SAVE_RANKS)][i / SAVE_RANKS % SAVE_RULES][i % SAVE_RANKS] = NONE;
    for(int i = 0; i < SAVE_STAGES * SAVE_RANKS; i++) d->crazy[i / SAVE_RANKS][i % SAVE_RANKS] = NONE;
}

size_t save_encode(const SaveData *d, uint8_t *buf, size_t cap) {
    const SaveOpt *o = &d->opt;
    uint8_t *p = buf;
    if(cap < SAVE_SIZE || !opt_ok(o)) return 0;
    memcpy(p, "CT3S", 4); p += 4; put(&p, SAVE_VER, 2); put(&p, SAVE_SIZE, 2); put(&p, d->serial, 4); put(&p, 0, 4);
    put(&p, o->time_setting, 1); put(&p, o->time_difficulty, 1); put(&p, o->traffic_difficulty, 1);
    for(int i = 0; i < 3; i++) put(&p, o->bgm[i], 1);
    put(&p, o->vol_music, 1); put(&p, o->vol_se, 1); put(&p, o->vol_voice, 1); put(&p, o->pad_layout, 1); put(&p, o->vibration, 1); put(&p, o->locks, 1);
    put(&p, 0, 4);                                                                /* 予備 4B */
    for(int c = 0; c < SAVE_CITIES; c++) for(int m = 0; m < SAVE_RULES; m++) for(int r = 0; r < SAVE_RANKS; r++) if(!rec_put(&p, &d->arcade[c][m][r], 4)) return 0;
    for(int s = 0; s < SAVE_STAGES; s++) for(int r = 0; r < SAVE_RANKS; r++) if(!rec_put(&p, &d->crazy[s][r], 3)) return 0;
    p = buf + 12; put(&p, sum(buf), 4);
    return SAVE_SIZE;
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
    if(ver != SAVE_VER || n != SAVE_SIZE) return SAVE_LENGTH;
    if(len < SAVE_SIZE) return SAVE_SHORT;
    memset(d, 0, sizeof *d);
    d->serial = get(&p, 4); crc = get(&p, 4);
    if(crc != sum(buf)) return SAVE_CRC;
    o->time_setting = get(&p, 1); o->time_difficulty = get(&p, 1); o->traffic_difficulty = get(&p, 1);
    for(int i = 0; i < 3; i++) o->bgm[i] = get(&p, 1);
    o->vol_music = get(&p, 1); o->vol_se = get(&p, 1); o->vol_voice = get(&p, 1); o->pad_layout = get(&p, 1); o->vibration = get(&p, 1); o->locks = get(&p, 1) == 1;                        /* 知らない値は 0 とみなす: 記録は捨てない */
    p += 4;
    if(!opt_ok(o)) return SAVE_RANGE;
    for(int c = 0; c < SAVE_CITIES; c++) for(int m = 0; m < SAVE_RULES; m++) for(int r = 0; r < SAVE_RANKS; r++) if(!rec_get(&p, &d->arcade[c][m][r], 4)) return SAVE_RANGE;
    for(int s = 0; s < SAVE_STAGES; s++) for(int r = 0; r < SAVE_RANKS; r++) if(!rec_get(&p, &d->crazy[s][r], 3)) return SAVE_RANGE;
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

int save_insert(SaveRec t[SAVE_RANKS], const SaveRec *r, int lower) {
    int i = 0;
    while(i < SAVE_RANKS && !empty(&t[i]) && (lower ? t[i].value <= r->value : t[i].value >= r->value)) i++;
    if(i == SAVE_RANKS) return -1;
    memmove(t + i + 1, t + i, (size_t)(SAVE_RANKS - 1 - i) * sizeof *t);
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
