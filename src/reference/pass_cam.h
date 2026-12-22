/* 客が乗り降りする間のカメラ (default.xbe 0x8FB90-0x91DC0、視点の番号 9 と 10)。C99、OS呼び出しなし。説明: docs/DETAIL.md
 * 動いている間は追従カメラを止め (drive_camera_hold)、pcStep の値で描く。終わると元の視点へ戻っているので、そのまま追従カメラを続ける。 */
#ifndef PASS_CAM_H
#define PASS_CAM_H
#include "passenger_ref.h"
/* from から from + d までの最初の壁か床。当たれば 1 で at に位置 (0x2A7D0) */
typedef int (*PcRay)(void *user, const float from[3], const float d[3], float at[3]);
typedef struct { float eye[3], target[3], eye_v[3], target_v[3], eye_goal[3], target_goal[3], roll, roll_goal, roll_v; } PcView;     /* 21A0A0.. */
typedef struct {
    int view, var, step, count, who;                        /* 2B98AC (0 = 追従カメラ、9 乗る、10 降りる) 2D35D4 2D35E0 2D35D8 2D35E4 */
    const PgGroup *g; PcView v; float eye_k[2], target_k[2];        /* 寄せる強さと勢いの残り (155F0 15610) */
    float save_eye[3], save_target[3]; uint32_t rng;        /* 2D35FC 2D35F0 */
    PcRay ray; PrpGround ground; void *user;
} PassCam;
void pcInit(PassCam *c, PcRay ray, PrpGround ground, void *user);
/* now = 追従カメラの今の値。w->ev を見て始める: PG_EV_BOARD で 9。降りる時は pcAlight を pgAlight と同じステップで呼ぶ。もう動いていれば何もしない (乗る方は 10 の間でも始まる) */
void pcBoard(PassCam *c, const PgGroup *g, const PcView *now);     /* 911B0 */
void pcAlight(PassCam *c, const PgGroup *g, const PcView *now);    /* 91220 */
/* 1/60秒ごと、pasStep の前。busy = 0 (乗り降りの場面が終わった) ならすぐ追従カメラへ戻る。1 = c->v で描く、0 = 追従カメラ */
int  pcStep(PassCam *c, const PgCar *car, int busy);
#endif
