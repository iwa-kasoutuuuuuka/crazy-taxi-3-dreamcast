/* sky_play.h - リプレイの中の、街のヘリコプター・飛行機・船(fly_ref.c、boat_ref.c)。説明: docs/RAIL.md
 * どれも、同じ種と同じステップ数から同じ所を通る。自車で変わるのは、ヘリが出る時と消える時、周遊船の出直し、飛行機の次の点だけで、
 * それを出来事(crazyx_play.h の CXE_*)として記録する。変わった所と SKY_EVERY ステップごとに控えを取るので、戻しても同じ所にいる。
 * 出来事の無い古いファイルでは、記録された車から計算する(早送りの時など、飛行機は違う所を飛びうる) */
#ifndef SKY_PLAY_H
#define SKY_PLAY_H
#include "crazyx_play.h"
#include "fly_ref.h"
#include "boat_ref.h"
#define SKY_EVERY 160
#define SKY_KEYS 256
#define SKY_EVENTS 224
typedef struct { int32_t step, plane; uint32_t frame, seed; uint8_t f[offsetof(Fly, rail)], b[offsetof(Boats, hit)]; } SkyKey;
typedef struct {
    Fly f; Boats b; uint32_t seed; int32_t city, at, known, horn;       /* at: 済んだステップ。known: ここまでの出来事は ev にある。horn: 今回の skyGo で汽笛が鳴った */
    struct { int32_t step; uint16_t id, at; } ev[SKY_EVENTS]; int32_t evs; const uint32_t *w;       /* w: ファイルの出来事、NULL = 無い。at: 飛行機の点の場所 */
    SkyKey *key; int32_t cap, keys, every;
} SkyPlay;
/* 記録: flyStep と boatStep を1回ずつ済ませた後に。was: 前のステップの f->timer(初めは -1) */
void skyRecord(CxEvents *e, uint32_t tick, const Fly *f, const Boats *b, int32_t *was);
/* ev = NULL: 記録の無い古いファイル(距離から決める)。mem: 控え、SkyKey の並び。4バイト境界 */
int  skyOpen(SkyPlay *p, int city, uint32_t seed, uint32_t first, const uint32_t *ev, int n, void *mem, size_t bytes);
/* 時刻 tick の終わりの姿を f, b に入れる。b の押せる船の場所(moved)は、進む時は b の物を使い、戻る時は控えの物 */
void skyGo(SkyPlay *p, uint32_t tick, const float car[3], const float ahead[3], int below, const float eye[3], Fly *f, Boats *b);
#endif
