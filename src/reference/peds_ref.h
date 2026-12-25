/* Crazy Taxi 3 (Xbox default.xbe 0x73B80-0x753D0) の歩行者。C99、OS呼び出しなし、メモリ確保なし。説明: docs/PEDS.md */
#ifndef PEDS_REF_H
#define PEDS_REF_H
#include "prp.h"

enum { PED_MAX = 160, PED_SPAWNERS = 100, PED_VISIBLE = 20 };
enum { PED_FULL_SHADOW = 1, PED_BILLBOARD = 2 };                    /* PedDraw.flags */

typedef struct {                    /* 0x2C3888、元と同じ並びではない */
    PrpVec home, pos, vel, slope;   /* slope = 影を寝かせる向き(0x8A9E0) */
    int32_t angle, spawner;
    int16_t type;                   /* -1 = 空き。人物 w(25+type) */
    uint8_t shadow, set, idx, idle, status, falling;    /* set 0 = 待機, 1 = よける。status 1,2 = 人物 3,4 = 板 0,5 = 消す */
    int32_t frames; float time, speed, dist2;
} Ped;
typedef struct { int32_t region; const PrpSpawn *rec; int16_t active; } PedSpawner;

typedef struct {                    /* 自車とカメラ。CAR+番地は physics_ref.c の Car と同じ */
    PrpVec car;                     /* +84 colPos ではなく pos */
    int32_t yaw, heading;           /* +94 rot[1]、+110 heading */
    float speed;                    /* +180 */
    int32_t rYaw, rRoll;            /* +1BC, +1BE */
    PrpVec cam; float camFwdX, camFwdZ;     /* カメラの位置と、向きの水平成分(長さ1) */
    int32_t aboard;                 /* [2D3548]+20 乗っている客の数。居なければ0 */
} PedInput;

typedef struct {
    const PrpHead *h; PrpGround ground; void *user;
    int32_t region, nvis; int16_t vis[PED_VISIBLE];                 /* 0x223570, 0x2234F0 */
    int32_t cursor, load, phase, voice, target; uint32_t rng;       /* 2C3880 2C3884 2C770C 2C8200 2C3878 1CE3A0 */
    int32_t max;                    /* 同時に出す最大数(PED_MAX以下)。元は160 */
    float full2, drop2;             /* 人物で描く距離^2 90000、消す距離^2 2250000 */
    uint32_t sound; PrpVec soundPos;        /* このフレームに出す声(0 = 無し) */
    int32_t count, peak, overflow, groundCalls;
    PedSpawner sp[PED_SPAWNERS]; Ped ped[PED_MAX];
} Peds;

typedef struct {
    float m[4][3];                  /* 行ベクトル world = v*m。x, y, z 軸、位置。人物はそのまま ct_pose の root、板は板の頂点に掛ける */
    int32_t type;                   /* 人物 w(25+type) = p(25+type)、CT_RIG_FK39 */
    uint32_t motion; float time;    /* fcvdata.bin 内の番地(chars.h の ct_motion_find の番号)と時刻 */
    uint16_t chunk; uint8_t flags;  /* 板: .prp のチャンク番号(PRP_NOCHUNK = 描く物が無い)。人物: 影のチャンク番号 */
    PrpVec slope;                   /* PED_FULL_SHADOW の時、影の面の向き */
} PedDraw;

int  pedsInit(Peds *p, const void *table, size_t len, PrpGround ground, void *user);    /* 1 = 成功 */
void pedsReset(Peds *p);                                        /* 全員消して最初から */
void pedsStep(Peds *p, const PedInput *in);                     /* 1フレーム(1/60秒)。0x2E6F0 の車の分 + 0x749F0 */
int  pedsVisible(const Peds *p, const PedInput *in, PedDraw *out, int max);     /* 描く物の数。近い順ではない */
void pedShadow(const PedDraw *d, float hipX, float hipZ, float m[4][3]);        /* 影の行列。hip = 動きの CH 0, 2 */
int  pedsRegionAt(const Peds *p, const PrpVec *at);              /* 0x2E2E0: 場所の地区、-1 = 無し */
int  pedsSeen(const Peds *p, int region);                       /* 1 = 車の居る地区か、そこから見える地区 */
/* WEST COAST の丘のテニスコート 8 面で打ち合う 2 人組 (0x8A620 0x8A530 0x8A640)。上の表とは別で、いつも居る */
enum { PAIRS = 8 };
typedef struct { int32_t t, phase; uint32_t motion[2]; } PedPair;               /* +48 +4C +38。phase 0..3 = 打つ、-1 = よけている、-2 = 居ない */
void pairsInit(PedPair p[PAIRS]);
void pairsStep(PedPair p[PAIRS], const PrpVec *car, const PrpVec *vel, int (*seen)(const float c[3], float r));     /* seen: 1 = カメラに入っている */
int  pairsVisible(const PedPair p[PAIRS], const PrpVec *cam, float far, PedDraw *out, int max);       /* far より近い人。元に距離の限りは無い */
extern const uint32_t pedMotion[20];                            /* 0..15 待機(1A3C00)、16..19 よける(1A3C40) */
/* 部品(検査用) */
void pedsRegion(Peds *p, const PrpVec *car);
void pedsLoad(Peds *p);
int  pedsSpawn(Peds *p, const PedInput *in);
#endif
