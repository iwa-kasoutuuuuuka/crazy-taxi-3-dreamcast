/* 1-F だけに出る、自車を狙って寄ってくる車 53台(とトラックの荷台6台)。説明: docs/CRAZYX.md
   車の状態と描画(tfParts)は traffic_ref.h のまま。crazyx_rush.c は中で traffic_ref.c を取り込むので、
   traffic_ref.c の代わりに crazyx_rush.c をリンクする(両方リンクすると二重定義になる)。街の一般車もそのまま動く。 */
#ifndef CRAZYX_RUSH_H
#define CRAZYX_RUSH_H
#include "traffic_ref.h"
int  rushInit(Traffic *t, TfGround ground, void *user, uint32_t seed);                          /* .trf は不要。ground は必須。1=成功 */
/* tfSpawn / tfMove の代わり。順番も同じ: rushSpawn → hitFrame → rushMove */
void rushSpawn(Traffic *t, const float pos[3], int yaw);
void rushMove(Traffic *t, const float pos[3], const float vel[3], int can_drive);               /* 自車の位置・速度。can_drive=0 の間は動かない */
#endif
