/* replay_act.h - リプレイに添える、ほかの車の記録。説明: docs/REPLAY2.md
 * 4ティックごとに見て、直線で結んでも誤差が小さい所は書かない。1区画 1,024B は、始めに全部の車の位置があり、単独で復号できる。
 * 単位は replay_ref.h と同じ。C99、malloc・OS呼び出し・大域変数なし。復号は整数だけで進む(-ffast-math でも記録と同じ値)。 */
#ifndef REPLAY_ACT_H
#define REPLAY_ACT_H
#include <stddef.h>
#include <stdint.h>
#define RPA_BLOCK 1024
#define RPA_MAX  64                     /* 同時の台数。あふれた車は記録しない */
#define RPA_STEP 4
#define RPA_KEYS 420                    /* 1区画の点の数の上限 */
#define RPA_LIVES 160
enum { RPA_BRAKE = 1, RPA_BLINK1 = 2, RPA_BLINK2 = 4, RPA_LIGHTS = 8, RPA_FREE = 16 };      /* FREE: 転がっている。傾きも記録する */
typedef struct {
    int32_t id;                         /* 記録: 1台ごとに違う番号。再生: 0〜63 の枠 */
    uint8_t type, flags; int8_t variant; int16_t color;      /* variant -1〜14、color -1〜254 */
    float pos[3], fwd[3], up[3];        /* 再生で FREE でない車は fwd が水平、up が真上。地面に沿わせるのは呼ぶ側 */
    float vel[3];                       /* 再生だけ。1ティックあたり */
} RpaCar;
typedef struct { uint32_t first; uint16_t bytes, snap; int32_t org[3]; } RpaBlock;         /* first = 時刻/4、snap = 始めにいる台数 */
typedef struct {
    int32_t id; uint8_t on, seen, type, flags, now; int8_t variant; int16_t color;
    int32_t key[4], old[4], prev[4]; int8_t kq[4], pq[4]; int32_t kt, dt;       /* 最後の点、その1つ前との差、前の標本 */
    float lo[4], hi[4];                 /* 許される傾きの範囲 */
} RpaSlot;
/* ---- 線路の上の物。列車は線の上の位置だけ、転車台は向きだけを、4ティックごとに見て、直線で結べない所だけ書く。1点8バイト */
#define RPT_CH 10                       /* 0〜7 = 線*4 + 列車の番号、8, 9 = 転車台 */
#define RPT_ONE 1024                    /* 線の点の間隔をこれだけに分ける */
#define RPT_PRE (RPT_CH * 2)
enum { RPT_NEW = 1, RPT_GONE = 2, RPT_TURN = 4, RPT_JOIN = 8 };      /* NEW: 前の点とつながらない。TURN: v は向き(65536 = 1周)。線の上の位置は、前の TURN でない点のまま。JOIN: 線の終わりを越えた */
typedef struct { uint32_t at, v; } RptKey;                           /* at = 時刻/4 << 8 | flags << 4 | ch */
typedef struct { int32_t on, turn, v; uint32_t hold; float rate; } RptAt;     /* ある時刻の1つ。turn の時は hold = 線の上の位置。rate は再生だけ: 1ティックあたりの v */
typedef struct {
    RptKey *k; uint32_t cap, head, count, lost, last; int32_t have, len[2];      /* len: 線の点の数 */
    struct { int32_t on, turn, v, t, pv, seen; float lo, hi; } c[RPT_CH];      /* seen: 続けて見えた回数 */
} RptRec;
int  rptRecInit(RptRec *r, void *mem, size_t bytes, int len0, int len1);         /* 1 = 使える */
void rptRecTick(RptRec *r, uint32_t tick, const RptAt in[RPT_CH]);               /* rpaRecTick と同じ時に */
void rptRecEnd(RptRec *r);
uint32_t rptCut(const RptRec *r, uint32_t first, RptKey pre[RPT_PRE], uint32_t *skip);     /* 時刻/4 = first から先だけを残す: pre に始めの状態を書いてその数を返し、続きは skip 番目から */
typedef struct {
    const RptKey *k; uint32_t cap, head, count, pos; int32_t len[2]; float was; struct { int32_t a, b, u; } c[RPT_CH];      /* a: 今の点+1、b: その次+1、u: 線の上の最後の点+1。0 = なし */
} RptPlay;
int  rptOpen(RptPlay *p, const RptKey *k, uint32_t cap, uint32_t head, uint32_t count, int len0, int len1);      /* 1 = 使える */
void rptAt(RptPlay *p, float tick, RptAt out[RPT_CH]);

typedef struct {
    uint8_t *mem; uint32_t cap, head, count, last, at; int32_t have, used;       /* last = 前の標本の時刻/4、at = 区画の中で書いた時刻 */
    uint32_t keys, news, lost, dropped; /* 統計。lost = 枠や場所がなくて記録しなかった車、dropped = 捨てた古い区画 */
    RpaSlot s[RPA_MAX];
    const RptRec *rail;                 /* 一緒に保存する線路の上の物(rptRecEnd 済み)。NULL = なし。rpaRecInit の後に入れる */
} RpaRec;
int  rpaRecInit(RpaRec *r, void *mem, size_t bytes);                   /* mem は4バイト境界。区画の数、0 = 小さすぎる */
void rpaRecTick(RpaRec *r, uint32_t tick, const float eye[3], const RpaCar *c, int n);      /* tick が4の倍数の時だけ働く。eye = 自車。近い車ほど細かい */
void rpaRecStart(RpaRec *r, uint32_t tick, const float eye[3], const RpaCar *c, int n);     /* 同じ事を分けて: Start、次の3ステップに More。c はそれまで変えない(変える前に Flush) */
void rpaRecMore(RpaRec *r);
void rpaRecFlush(RpaRec *r);
void rpaRecEnd(RpaRec *r);                                             /* 再生と保存の前に */

typedef struct { int32_t p[4]; int8_t q[4]; uint16_t t; int16_t next; uint8_t flags; } RpaKey;
typedef struct { int16_t first, last, end; uint8_t slot, type; int8_t variant; int16_t color; } RpaLife;
typedef struct {
    const uint8_t *mem; uint32_t cap, head, count;
    uint32_t cached; int32_t nkey, nlife; RpaKey key[RPA_KEYS]; RpaLife life[RPA_LIVES];
} RpaPlay;
const uint8_t *rpaBlock(const uint8_t *mem, uint32_t cap, uint32_t head, uint32_t i);
int  rpaOpen(RpaPlay *p, const uint8_t *mem, uint32_t cap, uint32_t head, uint32_t count);  /* 1 = 使える */
int  rpaAt(RpaPlay *p, float tick, RpaCar *out, int max);              /* その時刻の車。台数 */
#endif
