/* sky_play.h - リプレイの中の、街のヘリコプター・飛行機・船(fly_ref.c、boat_ref.c)。説明: docs/RAIL.md
 * どれも、同じ種と同じステップ数から同じ所を通る。自車で変わるのは、ヘリが出る時と消える時、周遊船の出直し、飛行機の次の点だけで、
 * それを出来事(crazyx_play.h の CXE_*)として記録する。変わった所と SKY_EVERY ステップごとに控えを取るので、戻しても同じ所にいる。
 * 出来事の無い古いファイルでは、記録された車から計算する(早送りの時など、飛行機は違う所を飛びうる) */
#ifndef SKY_PLAY_H
#define SKY_PLAY_H
#include "crazyx_play.h"
#include "fly_ref.h"
#include "boat_ref.h"
#define SKY_EVERY 80
#define SKY_KEYS 512
#define SKY_EVENTS 224
typedef struct { int32_t step, plane; uint32_t frame, seed; uint8_t f[offsetof(Fly, rail)], b[offsetof(Boats, hit)]; } SkyKey;
typedef struct {
    Fly f; Boats b; uint32_t seed; int32_t city, at, known, horn;       /* at: 済んだステップ。known: ここまでの出来事は ev にある。horn: 今回の skyGo で汽笛が鳴った */
    struct { int32_t step; uint16_t id, at; } ev[SKY_EVENTS]; int32_t evs; const uint32_t *w;       /* w: ファイルの出来事、NULL = 無い。at: 飛行機の点の場所 */
    SkyKey *key; int32_t cap, keys, every;
} SkyPlay;
/* 記録: flyStep と boatStep を1回ずつ済ませた後に。was: 前のステップの f->timer(初めは -1) */
void skyRecord(CxEvents *e, uint32_t tick, const Fly *f, const Boats *b, int32_t *was);
/* 記録の間の控え。記録は輪で、古い区画から消える。区画の始まりごとに1つ取っておけば、残った所の始まりから、初めから計算し直さずに再生できる */
typedef struct { SkyKey *k; int32_t cap, head, n; } SkyKept;            /* k: cap 個の場所。0 で初期化 */
void skyKeep(SkyKept *r, uint32_t step, const Fly *f, const Boats *b);  /* step ステップを済ませた後の姿。一杯なら古い物を捨てる */
const SkyKey *skyFrom(const SkyKept *r, uint32_t first);                /* 時刻 first から再生する時に使える一番新しい物。NULL = 無い */
int  skyKeyOk(const SkyKey *k, int city);                               /* ファイル(replay_ref.c の RPYK)から来た物が使えるか。形を変える時は RPYK の版も替える */
/* ev = NULL: 記録の無い古いファイル(距離から決める)。mem: 控え、SkyKey の並び。4バイト境界
 * from: skyFrom の物。NULL = 初めから first まで計算し直す(1分の分で実機約20〜65 ms の見込み)。idle: その間、512 ステップごとに呼ぶ。NULL でもよい */
int  skyOpen(SkyPlay *p, int city, uint32_t seed, uint32_t first, const uint32_t *ev, int n, const SkyKey *from, void *mem, size_t bytes, void (*idle)(void));
/* 時刻 tick の終わりの姿を f, b に入れる。b の押せる船の場所(moved)は、進む時は b の物を使い、戻る時は控えの物 */
void skyGo(SkyPlay *p, uint32_t tick, const float car[3], const float ahead[3], int below, const float eye[3], Fly *f, Boats *b);
#endif
