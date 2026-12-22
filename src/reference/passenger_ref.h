/* Crazy Taxi 3 (Xbox default.xbe 0x95EA0-0x9F7B0 と声 0x82300-0x8C630) の客。C99、OS呼び出しなし、メモリ確保なし。説明: docs/PASSENGER.md
 * 1組 = PgGroup(元の客オブジェクト 0x59690 の +20 から)。進み方は game_ref が決め、ここは体の動きと「終わった」の合図、声の番号を出す。
 * 行列は chars.h と同じ 4行3列、行ベクトル。角度は65536で1周。1フレーム=1/60秒。モーションファイルが読めていなくても進む(長さは passenger_tab.h)。 */
#ifndef PASSENGER_REF_H
#define PASSENGER_REF_H
#include "prp.h"

enum { PG_PARTY = 4, PG_PATH = 35, PG_EVENTS = 48 };
enum { PG_WAIT = 1, PG_BOARDING = 3, PG_RIDING = 7, PG_ALIGHTING = 9, PG_ANGRY = 11, PG_GONE = 12 };    /* PgGroup.state (元の番号)。PG_ANGRY = 遅いと怒っている */

/* ---- 出来事。step のたびに w->ev[0..nev) へ順に入る。声の扱いは src/dc/voice.c */
enum {
    PG_EV_STOP,         /* id = 止める相手 1 運転手 | 2 客 | 4 案内 (0x82360)。待ち行列も空にする */
    PG_EV_WAIT,         /* 前に頼んだ声が終わるまで次を待つ (0x8AB30) */
    PG_EV_DELAY,        /* id フレーム待ってから次へ (0x82870) */
    PG_EV_DRIVER,       /* 運転手の声 id (0x826F0) */
    PG_EV_PASS,         /* 乗客の声 id。slot 0..3、seat 0..5 (0x827B0) */
    PG_EV_PASS3D,       /* 同じだが *at の位置で鳴る (0x82820) */
    PG_EV_WORLD,        /* 路上の客の声 id、*at の位置。空いた枠があればすぐ鳴らし、列に入れない (0x82480) */
    PG_EV_SOUND,        /* 効果音 id (0xAxxxx)、*at の位置 */
    PG_EV_BOARD,        /* 運転手: 乗る客を見る (0x8D590)。以下は運転手の動きのきっかけ */
    PG_EV_TIP,          /* 0x8D690 */
    PG_EV_FAREWELL,     /* id, id2 = モーション、slot = 評価 (0x8D6B0)。id2 = 0xFFFFFFFF は無し */
    PG_EV_LATE,         /* 0x8D750 (モーション 39878) */
    PG_EV_NUDGE,        /* slot = 0/1 (0x8D7C0) */
    PG_EV_ALONE,        /* 誰も居なくなった (0x8D730) */
    PG_EV_PROP          /* 持ち物が動き始める (0x975C0)。id = モーション、id2 = 0x5000xxx、slot = 0 普通 1 拡大も使う 2 形が6つを回る、*at = 車から見た置き場所 float[4][3] (このステップの間だけ有効) */
};
typedef struct { uint8_t op, slot, seat, special; uint32_t id, id2; const float *at; } PgEvent;     /* special: 種別106の声(別の再生方法) */

typedef struct {                    /* 自車。番地は physics_ref.c の Car と同じ */
    float m[4][3];                  /* +D0..+108 */
    float pos[3], foot[3];          /* +84。foot = 4輪の +5C の平均 */
    int32_t yaw; float speed;       /* +94, +180 */
    uint32_t hit;                   /* 21C840 前のフレームの衝突の印 */
    int32_t ride, slow;             /* 2BB364, 2BB36C (GameOut.ride, Game.slow) */
    uint8_t reverse, playing;       /* 2D3540==2 (後退中の姿勢)。playing: 時計が動いている (2BB320==1) */
    uint8_t driver_talks, pass_talks;       /* 声が鳴っているか (voice.c の vo_driver_busy, vo_pass_busy) */
} PgCar;

typedef struct {                    /* 1人を描くための値。姿勢 = motion を time で評価し、next があれば blend で混ぜ、off を CH0..2 に足し、rot を CH7, 8, 11 に足す */
    uint32_t motion, next; float time, next_time, blend;    /* next = 0xFFFFFFFF なら混ぜない。モーション番号は (街, 番号) で一意 */
    float root[4][3];               /* 世界座標。ct_pose の root にそのまま渡す */
    float off[3]; int32_t rot[3];
    int16_t type; uint8_t in_car, shown;    /* type: 人物の種別 45..106。shown = 0 は描かない */
} PgPose;

typedef struct {                    /* 0x4B70 の288バイトのうち使う物 */
    uint32_t motion, next; float time, speed, next_time, blend, step; uint8_t loop, blending, done, wrap, to_hip;     /* +00..+34。to_hip = 0x9B930 */
    float m[4][3];                  /* +40、位置は +70 */
    int16_t type, sub, index, seat, new_seat, danger, tip, tip_combo;      /* +10 +80 +82 +84 +86 +A4 +A6 +A8 */
    float hip[3], n[3], walk;       /* +88 +94 +A0 */
    float sway[3], sway_v[3]; int32_t rot[3], rot_v[3];     /* +B0 +BC +C8.. */
    uint32_t go, after; int32_t prop, sound, prop_t; float home[3]; int32_t count, delay; uint32_t fl;   /* +E0 +E4 +E8 +EC +F0 +FC +100 +104 */
    PgPose pose;
} PgPerson;

typedef struct {
    PgPerson p[PG_PARTY]; uint8_t who[PG_PARTY];    /* who[i] = 並び i の人。降りる順に並べ替わる */
    int32_t count, first, state, next, result, dest, timer, scare; uint32_t fl; float drop[3];       /* +20 +24 +28 +2C +30 +32 +70 +74 +78 +58 */
    uint8_t done;                   /* 1 = 今の動作が終わった (元の 78 の 8)。pgBoard, pgAlight, pgFlee が 0 に戻す */
} PgGroup;

typedef struct { uint32_t id; int32_t delay; const float *at; uint8_t seat, is3d; } PgPend;
typedef int (*PgRay)(void *user, const float from[3], const float dir[3]);     /* from から dir までに壁があれば 1 (0x2A7D0)。NULL = 壁なし */
typedef struct {
    int32_t ride;                   /* 12..14 = その乗り物。タクシーは 0 (pgInit が 0 にする。後から入れる)。13 は客が逆向きに座る */
    int32_t city, driver; uint32_t rng; PrpGround ground; PgRay ray; void *user; float seat[6][3];    /* driver 0..11: the person, 0 = AXEL (0x2D34D0 - 1), not the number of the taxi: ct_person() in chars.h */
    PgCar car; float q[3], dv[3], dd[3], path[PG_PATH][3]; int32_t started, scare; uint32_t hit;
    PgGroup *aboard;                /* 2D3548 */
    PgPend pend[PG_PARTY]; int32_t special;
    PgEvent ev[PG_EVENTS]; int32_t nev, lost;
} PgWorld;

void pgInit(PgWorld *w, int city, int driver, uint32_t seed, const float seat[6][3], PrpGround ground, PgRay ray, void *user);     /* seat = ct_passenger_seat(車, 0..5) の位置 (0x97740) */
void pgFrame(PgWorld *w, const PgCar *car);                 /* 毎フレーム最初に1回。出来事を空にし、自車の進路を予想する (0x8CC30, 0x8D0A0) */
void pgPlace(PgWorld *w, PgGroup *g, int type, int n, const float pos[3], int notice);  /* 路上に置く (0x99190)。notice = 0 はタクシーに反応しない */
void pgStep(PgWorld *w, PgGroup *g);                        /* 毎フレーム、各組に1回 (0x9F6E0) */
void pgBoard(PgWorld *w, PgGroup *g, int dest);             /* 乗り始める。g->done が 1 になったら board_done */
void pgAlight(PgWorld *w, PgGroup *g, int rating, int dest, int next_dest);     /* 1人降りる。rating 0 遅い 1 普通 2 早い (GameOut.rating)。g->done が alight_done。next_dest は残った人の行き先(居なければ -1) */
void pgFlee(PgWorld *w, PgGroup *g);                        /* 時間切れ。飛び降りて逃げ、g->done が alight_done */
void pgTip(PgWorld *w, int tip, int combo);                 /* チップの身振り (0x96AD0)。tip 0..3 */
/* 3-B と S-S (0x9E8D0): 助手席の芸人が、着くたびに客を消して次の客を出す */
void pgGuest(PgWorld *w, PgGroup *g, int type, int dest);   /* 後席に現れて行き先を指す (0x990E0, 0x9DD0C)。g は pgPlace 済み。あとは pgStep */
void pgPlay(PgPerson *p, uint32_t motion, float t, float blend);            /* 0x960F0 */
void pgSeated(PgWorld *w, PgPerson *p, int seat);           /* 席にいる1人を pose に出して1フレーム進める */
void pgThrown(PgWorld *w, PgGroup *g, PgPerson *out);       /* 客を out に写して放り出す: 0x1842C の105から (0x9DC30)。声も出す (0x8BA20) */
int  pgWalking(const PgGroup *g);                           /* 降りた人がまだ歩いているか。0 なら組を捨ててよい */
int  pgFrames(int city, uint32_t motion);                   /* モーションのフレーム数。0 = 知らない番号 */
void pgDriverTalk(PgWorld *w, int empty);                   /* 運転手の独り言 0x8AD10 / 空車 0x8AD90 */
/* passenger_voice.c。番地は元の関数 */
uint32_t pgRand(PgWorld *w);
void pgEmit(PgWorld *w, int op, int slot, int seat, uint32_t id, uint32_t id2, const float *at);
enum { PV_NOTICE, PV_LEFT, PV_EVADE };
void pvStreet(PgWorld *w, PgPerson *p, int what);           /* 8ADD0 8AE40 8AEB0 */
void pvDest(PgWorld *w, PgGroup *g);                        /* 8AEF0 */
int  pvPlaceNamed(const PgWorld *w, int dest);              /* 1A7F68 の先頭の語 */
void pvScare(PgWorld *w, PgGroup *g, int kind);             /* 8B0F0 */
void pvPoint(PgWorld *w, PgGroup *g, int dir);              /* 8B2E0 */
void pvTip(PgWorld *w, PgGroup *g, int tip);                /* 8B460 */
void pvLate(PgWorld *w, PgGroup *g, int what);              /* 8B9F0 */
void pvAlight(PgWorld *w, PgGroup *g, int crazy);           /* 8C560 */
void pvBump(PgWorld *w, int kind);                          /* 8AB80 */
enum { PV_D_DEST, PV_D_POINT, PV_D_SCARE, PV_D_TIP };
void pvDriver(PgWorld *w, int what, int solo);              /* 8AC00 8AC50 8AC90 8ACD0 */
#endif
