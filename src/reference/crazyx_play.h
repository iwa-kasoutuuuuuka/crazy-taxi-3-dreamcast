/* crazyx_play.h - リプレイの中の、クレイジーXの物(1-B 1-C 1-E 1-G 1-H 1-K 2-A)。説明: docs/CRAZYX2.md 8章、docs/REPLAY2.md
 * 元は入力から全部を計算し直す。ここでは「いつ、どれに当たったか」だけを記録し(RpyRec.ev)、物は crazyx_obj.c で計算し直す。
 * 記録の無い古いファイルでは、記録された車の位置から1回だけ探し、後は覚えておく。戻る時は CXP_EVERY ステップごとの控えから進め直す。malloc なし */
#ifndef CRAZYX_PLAY_H
#define CRAZYX_PLAY_H
#include <stddef.h>
#include "crazyx_obj.h"

/* 記録の1語 = 時刻(ティック)<<8 | 番号。番号 0〜0xDF: 当たった物(crazyx_obj.c の touch) */
#define CXE_WORDS 768                   /* 1ファイルの語の上限 */
enum { CXE_HITS = 0xE0, CXE_CUST = 0xE0, CXE_PIN = 0xE8, CXE_CAR = 0xF0, CXE_HELI, CXE_HELI_OFF, CXE_SHIP, CXE_PLANE, CXE_TURN, CXE_END = 0xFF };
#define CXE_MORE(id) ((id) == CXE_CAR ? 6 : (id) == CXE_PLANE || (id) == CXE_TURN ? 3 : 0)      /* 後に続く数(float)の個数 */
/* CXE_CUST+i: 客 i を降ろした(1-I の火が消える)。CXE_CAR: 続く6語は、直前の当たりの時の車の位置と速度。記録の車は間引かれ、当たった後の速さも混ざるので。CXE_END: ステージの終わり。
   都市(sky_play.h): CXE_HELI: ヘリコプターが出た、CXE_HELI_OFF: 消えた、CXE_SHIP: 周遊船が港へ戻った、
   CXE_PLANE・CXE_TURN: LV の飛行機の次の点を自車の位置から決めた(続く3語がその点。TURN は90度曲がる方) */
typedef struct { uint32_t w[CXE_WORDS]; int n; } CxEvents;
void cxeAdd(CxEvents *e, uint32_t tick, int id);
void cxePoint(CxEvents *e, uint32_t tick, int id, const float at[3]);
void cxeCar(CxEvents *e, uint32_t tick, const float pos[3], const float vel[3]);
void cxeDrop(CxEvents *e, uint32_t tick);               /* tick より前の出来事を捨てる */
int  cxeOk(const uint32_t *w, int n);                   /* 壊れていないか。時刻の順、番号、有限の値 */
uint32_t cxeWhen(const uint32_t *w, int n, int id);     /* 初めの時刻+1。無ければ0 */

#define CXP_HITS 160
#define CXP_KEYS 512
#define CXP_EVERY 16
typedef struct { int32_t step; uint8_t id, have; float pos[3], vel[3]; } CxpHit;    /* have: 車の位置が分かっている */
typedef struct {
    int32_t stage, first, at, known, end;               /* first: 記録の最初のステップ。at: 済んだ数。known: ここまでの当たりは hit にある。end: 走行の最後(0=分からない) */
    uint32_t seed; const CxWorld *w; float pos[3], vel[3];      /* 前に見た車 */
    CxpHit hit[CXP_HITS]; int32_t hits;
    uint8_t *mem; uint32_t cap, used; struct { int32_t step; uint32_t off; } key[CXP_KEYS]; int32_t keys, every;
    int32_t nsound; uint32_t sound[CXO_SND];            /* 今回の cxpGo で、初めて通ったステップの音 */
} CxPlay;
/* first: 記録の最初の時刻。ev, n: 当たりの記録(無ければ NULL, 0)。mem: 控えの場所(4バイト境界)。0 = この記録では物を出せない(最初が欠けた古いファイル) */
int  cxpOpen(CxPlay *p, CxObjs *b, int stage, const CxWorld *w, uint32_t seed, uint32_t first, const uint32_t *ev, int n, void *mem, size_t bytes);
void cxpGo(CxPlay *p, CxObjs *b, uint32_t tick, const float pos[3], const float vel[3]);      /* 時刻 tick の終わりの物。b->draw も */

/* ---- 2-F のピン。車との衝突は、当たった後の車しか記録に無いので計算し直せない。動いたピンの位置と向きを、折れ線で近似できる限り間を空けて記録する */
#define PIN_MAX 70
#define PIN_STEP 4                      /* 調べる間隔(ティック) */
#define PIN_PEND 7                      /* 点の間は最大 (PIN_PEND+1)*PIN_STEP ティック */
#define PIN_POINTS 1600                 /* 記録の上限。倒れた10本で 100〜200 点 */
typedef struct { uint16_t t, pin, p[3], q[2]; } PinKey;                 /* 時刻、番号、位置 1/4 単位、四元数の小さい3つ(10ビットずつ)+一番大きい物の番号 */
typedef struct { uint8_t there; float pos[3], fwd[3], up[3]; } PinPose;
typedef struct { PinKey *k; int32_t cap, n, lost; struct { PinKey last, pend[PIN_PEND]; int8_t npend, seen, still; } s[PIN_MAX]; } PinRec;
void pinRecInit(PinRec *r, void *mem, size_t bytes);
void pinRecTick(PinRec *r, uint32_t tick, const PinPose p[PIN_MAX]);    /* PIN_STEP ティックごと。there=0: 今は作られていない */
void pinRecEnd(PinRec *r);
typedef struct { const PinKey *k; int32_t n; int16_t first[PIN_MAX + 1], at[PIN_MAX]; uint16_t order[PIN_POINTS]; } PinPlay;
int  pinOpen(PinPlay *p, const void *k, uint32_t n);                    /* 1=成功。壊れていれば0 */
int  pinAt(PinPlay *p, int pin, float tick, PinPose *o);                /* 0=まだ動いていない */
#endif
