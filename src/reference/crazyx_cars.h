/* 街に置かれた車(PEV、0x86690。3-A 3-B S-S と、街のふつうのモードにもいる)と、1-D の降ってくる車 (0x61C50)。説明: docs/CRAZYX2.md
   crazyx_cars.c は中で crazyx_rush.c(と traffic_ref.c)を取り込むので、crazyx_rush.c の代わりにリンクする。 */
#ifndef CRAZYX_CARS_H
#define CRAZYX_CARS_H
#include "crazyx_rush.h"
#define CARS_WAVES 36
#define TF_PLACED 0x80000               /* TfCar.flags に足す印。reason = 起点の番号 */
typedef struct { int city, timer, skipped; uint16_t at[CARS_WAVES]; } CxCars;      /* skipped = 型 27 以上(トレーラーハウスなど)で出さなかった数 */

void carsInit(CxCars *w, int city);     /* 0..2。tfInit の後。やり直しでも呼ぶ */
/* tfSpawn / tfMove の代わり。順番は同じ: carsSpawn → hitFrame → carsMove */
void carsSpawn(Traffic *t, CxCars *w, const float pos[3], const float vel[3], int yaw);
void carsMove(Traffic *t, CxCars *w);
/* 1-D。fallInit は rushInit と同じ引数。fallSpawn の clock: 0=走行中でない(出さない) 1=時計が動いている 2=止まっている(出すが間隔127) */
int  fallInit(Traffic *t, CxCars *w, TfGround ground, void *user, uint32_t seed);
void fallSpawn(Traffic *t, CxCars *w, const float pos[3], const float vel[3], int yaw, int clock);
#endif
