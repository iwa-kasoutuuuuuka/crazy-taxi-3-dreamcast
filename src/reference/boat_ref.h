/* boat_ref.h - 水の上の物(CT3 Xbox default.xbe): 係留された船 0x32090(3都市)、周遊船 0x38810(LV, SA)。説明: docs/RAIL.md
 * C99、float のみ、malloc・OS呼び出しなし。1ステップ=1/60秒 */
#ifndef BOAT_REF_H
#define BOAT_REF_H
#include "traffic_ref.h"
#include "fly_ref.h"

#define BOAT_PUSH 9             /* 押せる船(種類0-4)の数の最大 */
#define BOAT_HITS 6             /* 1ステップに衝突へ出す数。自車の近くだけ */
#define BOAT_PARTS 34

typedef void (*BoatWalls)(void *user, float pos[3], float r);    /* 0x28540。NULL = 壁なし */
typedef struct {
    int32_t city, first, n, near; uint32_t frame;       /* near: 係留地から4000以内 */
    float moved[BOAT_PUSH][2];                          /* 押せる船の今の x, z。種類0-4の順 */
    float at[3], vel[3], turn, throttle, screw; int32_t rot[3], angle, timer, horn;      /* 周遊船。horn: このステップで汽笛を鳴らす */
    TfHit hit[BOAT_HITS]; TfOrient o[BOAT_HITS]; int16_t who[BOAT_HITS]; int32_t hits;
    float was[2]; int32_t held;
} Boats;

void boatInit(Boats *b, int city);
void boatStep(Boats *b, const float eye[3]);            /* 1ステップに1回、boatHits の前 */
int  boatHits(Boats *b, const float car[3], TfHit **list);       /* hitFrame へ足す物。BOAT_HITS 個まで */
void boatMoved(Boats *b, TfGround ground, void *user, BoatWalls walls, void *wallUser);      /* hitFrame の後: 押された船 */
int  boatParts(const Boats *b, const float eye[3], int zone, FlyPart *out);     /* BOAT_PARTS 個まで。zone: カメラの区域 [0x223570] */
#endif
