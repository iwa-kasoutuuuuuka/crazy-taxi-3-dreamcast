/* Crazy Taxi 3 (Xbox default.xbe 0x8CB30-0x8E6E0, 0x8F390-0x8F410, 0x8FA60) の運転手の身振り。車 0..11。C99、OS呼び出しなし、メモリ確保なし。説明: docs/DETAIL.md
 * 運転手は PG_EV_BOARD 〜 PG_EV_ALONE の出来事で状態を変え、終わるとハンドルを握る姿勢へ15フレームで戻る。 */
#ifndef DRIVER_REF_H
#define DRIVER_REF_H
#include "passenger_ref.h"

enum { DR_STEER = 1, DR_REVERSE, DR_WAVE, DR_BOARD, DR_TIP, DR_BYE, DR_LATE, DR_NUDGE };      /* DrMan.state = 2D3540 */
typedef struct {
    uint32_t motion, next; float time, speed, next_time, blend, step; uint8_t blending, done;    /* 2D34C0。next は blending の間だけ有効 */
    int32_t state, sub, look, who, seen[8]; uint32_t bye, after;      /* 2D3540 2D3544 2D3550 2D3554 2D32D8 / 2D3554 2D3558 */
    int32_t empty; const PgGroup *g;                                  /* 空車の合図からの数 (2BB308)、前のステップの客 */
    uint32_t p_motion, p_next; float p_time, p_next_time, p_blend;    /* このステップで描く姿勢 (進める前の値)。p_next = 0xFFFFFFFF なら混ぜない */
    int (*frames)(void *user, uint32_t motion); void *user;           /* モーションのフレーム数。0 = 持っていない(すぐ終わる) */
    uint8_t voices;                                                   /* 1 = 乗る時のあいさつ (8BA80) と独り言も w->ev に足す */
} DrMan;

void drInit(DrMan *d, int (*frames)(void *, uint32_t), void *user);
/* 1/60秒ごと、pasStep(pgFrame と pgStep)の後、vo_events の前に1回。steer = 65536で1周、gear 0 = 後退、eye = カメラ。 */
void drStep(DrMan *d, PgWorld *w, int steer, int gear, const float eye[3]);
void drEmpty(DrMan *d);                                               /* 「客を拾え」の声 0x1010065 が鳴った時に呼ぶ。105フレーム後に手をかざして探す (0x576AE) */
#endif
