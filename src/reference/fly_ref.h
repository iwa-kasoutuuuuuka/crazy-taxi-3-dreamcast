/* fly_ref.h - 空を飛ぶ物(CT3 Xbox default.xbe): 3都市のヘリコプター 0x362B0、LV の飛行機 0x352F0、AC のコースターの客 0x34930。説明: docs/RAIL.md
 * 行列は行ベクトル形式(x軸, y軸, z軸, 位置)。C99、float のみ、malloc・OS呼び出しなし。1ステップ=1/60秒 */
#ifndef FLY_REF_H
#define FLY_REF_H
#include <stdint.h>

typedef struct { uint32_t id; float m[4][3]; } FlyPart;         /* id: 上位8ビット=バンク(7, 20, 70-72)、下位=番号 */
#define FLY_PARTS 5
#define RIDER_KEYS 64
typedef struct { int32_t seg; float t; float key[16][3], last[3], dir[3], coef[3][4]; int32_t pose[3]; } FlyPath;       /* 16個の点を順に使う曲線の上 */
typedef struct {
    int32_t city, timer;                    /* ヘリ: -1 = まだ出ていない */
    float pos[3], vel[3], lift; int32_t rot[3], rate[2], rotor;
    FlyPath air, rail; uint32_t frame, seed; int32_t plane, riders;     /* 飛行機、コースターの客。plane: 0=未作成。riders: このステップで見える所にいる */
    int32_t told;                           /* リプレイ(sky_play.c): 0 = ヘリが居るかを自車との距離で決める。1 = 居ない、2 = 居る、+4 = 飛行機の次の点を point から取る、+8 = 飛行機を進めない */
    int32_t aim; float point[3];            /* このステップで、飛行機の次の点を自車の位置から決めた: 1 = 自車の先、2 = 90度曲がる。0 = 決めていない(乱数だけの点) */
} Fly;

void flyInit(Fly *f, int city, uint32_t seed);
void flyStep(Fly *f, const float player[3], const float ahead[3], int below, const float eye[3]);      /* eye: カメラ。 ahead: 自車の前方向(単位ベクトル)。below: SMALL APPLE の地下(0x223590 が0でない) */
int  flyParts(const Fly *f, FlyPart out[FLY_PARTS]);
/* 鳴らす物。0=ヘリ 1=飛行機。戻り値: 1=聞こえる(位置と速度を書く)。音はどちらも 0x90003、飛行機は速さ3.2倍 */
int  flySound(const Fly *f, int which, const float player[3], float pos[3], float vel[3]);
#endif
