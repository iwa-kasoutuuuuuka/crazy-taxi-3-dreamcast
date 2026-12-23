/* Crazy Taxi 3 (Xbox default.xbe 0x7EC50-0x81440) の街路の小物。C99、OS呼び出しなし、メモリ確保なし。説明: docs/PEDS.md */
#ifndef PROPS_REF_H
#define PROPS_REF_H
#include "prp.h"

enum { PROP_SLOTS = 192, PROP_FRAGS = 96, PROP_MAX = PROP_SLOTS + PROP_FRAGS, PROP_GROUPS = 40, PROP_EVENTS = 8 };

/* hit_ref.c の Orient、HitObj と同じ並び。&p->prop[i].hit をそのまま HitObj* として渡せる */
typedef struct { PrpVec fwd, up, angVel; int32_t near50; float closing, lateral; } PropOrient;
typedef struct { PrpVec pos, vel; float dist, push; uint32_t hit, near, group; PropOrient *o; int32_t cls; } PropHit;

typedef struct {
    PropHit hit; PropOrient o;
    PrpVec prev, slope;             /* +5C 前の速度、+68 影を寝かせる向き */
    float groundY;                  /* +74 */
    int16_t state;                  /* +7C: -1 未作成, -2 壊れて無くなった, 0 静止, 1..5 動いている */
    uint8_t type, variant;          /* 種類(壊れると変わる)、+80 */
    uint16_t chunk; int16_t group;  /* .prp のチャンク番号、組の番号(破片は -1) */
    uint32_t item;                  /* 置き場所の番号(破片は 0) */
} Prop;

/* 押し出し 0x28540: IKENAI_SP の壁と柱から半径 r の外へ pos を動かす。propsWalls か、同じ働きの関数。NULL = 壁なし */
typedef void (*PropWalls)(void *user, PrpVec *pos, float r);
enum { PROP_EV_HIT, PROP_EV_BREAK };         /* 当たった音、壊れた(type は壊れる前の種類) */
typedef struct { int32_t kind; uint32_t sound; PrpVec pos; uint8_t type; } PropEvent;

typedef struct {
    const PrpHead *h; PrpGround ground; PropWalls walls; void *user, *wallUser;
    float make2, drop, draw;        /* 作る距離^2 3240000 (1800)、消す距離 2000、描く距離 1000 */
    uint32_t rng; PrpVec lastN;     /* 1C9868、最後に見つけた地面の法線 */
    int32_t perFrame;               /* 1組で1フレームに作る数。元は1 */
    int32_t nEvent; PropEvent event[PROP_EVENTS];
    int32_t alive, frags, peak, fragPeak, fragSeq, waits, dropped, groundCalls;     /* waits = 枠が無くて組を作れなかった回数、dropped = 捨てた破片 */
    uint32_t fragAge[PROP_FRAGS];
    struct { int16_t group, first, count; } act[PROP_GROUPS]; int32_t nact;
    Prop prop[PROP_MAX];            /* 先頭 PROP_SLOTS 個が組の分、残りが破片 */
} Props;

typedef struct { float m[4][3]; uint16_t chunk; uint8_t type, moving; float groundY; PrpVec slope; } PropDraw;  /* world = v*m。moving なら影 0x500026A を groundY+0.1 に描く */

int  propsInit(Props *p, const void *table, size_t len, PrpGround ground, void *user, PropWalls walls, void *wallUser);   /* 1 = 成功 */
void propsRemake(Props *p, Prop *q);                                /* q を、作った時の姿に戻す(リプレイ用) */
void propsReset(Props *p);                                          /* 全部消して最初から */
void propsGroups(Props *p, const PrpVec *car);                      /* 0x7FBA0: 車の更新の後、hitFrame の前 */
int  propsSlots(const Props *p);                                 /* 組の枠のうち、使っている物の終わり */
int  propsHitList(Props *p, PropHit **out, int max);                /* hitFrame へ足す物の一覧 */
void propsStep(Props *p, const PrpVec *car);                        /* hitFrame の後。0x7F9C0 と破片 0x7FE90 */
int  propsVisible(const Props *p, const PrpVec *cam, PropDraw *out, int max);
void propShadow(const Prop *q, float m[4][3]);

/* .wal(tools/dc/convert_walls.py)の壁と柱で 0x28540 を行う。user = .wal の先頭(4バイト境界) */
void propsWalls(void *wal, PrpVec *pos, float r);
#endif
