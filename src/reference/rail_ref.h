/* rail_ref.h - 線路の上を走る物(CT3 Xbox default.xbe 0x4CEF0 ほか)の参照実装: 路面電車(AC)、列車(LV, SA)、AC の転車台。説明: docs/RAIL.md
 * 単位は traffic_ref.h と同じ。C99、float のみ、malloc・OS呼び出しなし。 */
#ifndef RAIL_REF_H
#define RAIL_REF_H
#include "traffic_ref.h"
#include "replay_act.h"

#define RAIL_LINES 2
#define RAIL_SLOTS 4            /* 1本の線にいる列車の数 */
#define RAIL_CARS 6             /* 1編成の車両数 */
#define RAIL_LIVE 4             /* 同時に実体を持つ編成。元は車全体で100台まで */
#define RAIL_OCC 64             /* 占有表の語数/線 */
#define RAIL_SAYS 8

/* 線の表。tools/dc/convert_rail.py が作る。4バイト境界に置き、走行中は動かさない */
typedef struct { char magic[4]; uint32_t size; int32_t city, lines; } RailHead;         /* magic "CTRL" */
typedef struct { float org[3], scale; uint32_t pointOff; uint16_t id, n, speed; uint8_t next, prev; uint32_t pad; } RailLine;    /* 点 = org + s16*scale。next, prev は 0 からの番号 */

typedef struct { uint32_t sound; TfVec pos; } RailSay;
typedef struct { int32_t line, slot, n; uint32_t state; TfCar car[RAIL_CARS]; } RailTrain;      /* line < 0 = 空き。car[0] が先頭。hit は毎歩 hitFrame へ渡す */
typedef struct { TfVec at; int32_t angle, goal, busy, turning, flip; } RailTable;

typedef struct {
    const RailHead *h; const RailLine *line; Traffic *t; TfGround ground; void *user; int32_t city, frame;
    uint32_t occ[RAIL_LINES][RAIL_OCC];
    struct { int32_t near, counter, idx[RAIL_SLOTS], train[RAIL_SLOTS], wait[7]; } l[RAIL_LINES];       /* train: live[] の番号、-1 = 遠くにいて実体が無い。wait: 駅に止まっている残り */
    RailTrain live[RAIL_LIVE];
    RailTable table[2]; int32_t tables, turned;     /* turned: 回っている転車台、-1 = 無し(音 0x90007) */
    RailSay say[RAIL_SAYS]; int32_t says; uint32_t seed;
} Rail;

int railInit(Rail *r, const void *ral, size_t len, Traffic *t, TfGround ground, void *user);       /* 1=成功。t は信号と占有表に使う。NULL でもよい */
/* tfSpawn の後、hitFrame の前 */
void railSpawn(Rail *r, const float player[3], int hidden);     /* hidden: 自車が線路から見えない区域にいる(元の [0x223554])。編成を消す */
void railMove(Rail *r);         /* tfMove の後 */
/* リプレイ。元は入力から計算し直すので電車も記録の時と同じ所に来る。ここでは先頭の位置を記録し、後ろの車両は同じ計算でつなぐ */
void railGet(const Rail *r, RptAt out[RPT_CH]);     /* railMove の後: 記録する物 */
void railPlay(Rail *r, const RptAt in[RPT_CH]);     /* railSpawn と railMove の代わりに、hitFrame の前 */
void railPoint(const Rail *r, int line, int i, TfVec *out);
int  railSound(const Rail *r, const float ear[3], const RailTrain **t, const TfCar **c);   /* 鳴らす走行音: 一番近い車。番号(0x90006, 5, 4)、0=無し */
#endif
