/* replay_ref.h - リプレイの記録・再生・再生用カメラ。説明: docs/REPLAY.md
 * 元のゲームは入力だけを記録して計算し直す(0x7A300)。DC の物理は記録と少しでも違うと別の走りになるので、ここでは車の動きそのものを記録する。
 * 単位: 1ティック=1/60秒、約10=1m、角度65536=1周、+Yが上、車の前=(sin,0,cos)。C99、float のみ、malloc・OS呼び出し・大域変数なし。 */
#ifndef REPLAY_REF_H
#define REPLAY_REF_H
#include <stddef.h>
#include <stdint.h>
#include "replay_act.h"

#define RPY_BLOCK 1024                  /* 1区画のバイト数。区画ごとに単独で復号できる */
#define RPY_MAXN  96                    /* 1区画の最大標本数 */
#define RPY_STEP  4                     /* 標本の間隔(ティック) */
#define RPY_COARSE 8                    /* 小さいファイル用の間隔。rpyRecInit の直後に r->step へ入れる。形式は同じで、見出しの step が違う */
#define RPY_AUX   4                     /* 呼ぶ側が自由に使える値。例: 客、所持金、残り時間 */
#define RPY_HEAD  64                    /* ファイルの見出し */

enum { RPY_LINAUX = 2 };                /* RpyBlock.flags: aux を等速で予測して書いた区画 */
enum { RPY_HIT_CAR = 1, RPY_HIT_PROP = 2, RPY_HIT_POLE = 4, RPY_HIT_WALL = 8 };

/* ある瞬間の車。記録では入力、再生では出力 */
typedef struct {
    int32_t car;                        /* 運転手または車種 0〜14。変わると場面の切れ目になる */
    float pos[3]; int32_t rot[3];       /* 物理の原点と pitch, yaw, roll */
    float sus[4], axle[2];              /* サスペンションの位置、前後の車軸の rpm */
    float rpm, slip[2];
    int32_t steer, accel, brake;        /* accel, brake: 0〜255 */
    int32_t gear, dash, dashLeft, hop, grounded, attr[4];
    uint32_t hit;                       /* RPY_HIT_*。再生では、その瞬間を通った時だけ立つ */
    int32_t aux[RPY_AUX];
    /* 以下は再生側が位置から計算する。記録では読まない */
    float vel[3], speed; int32_t heading, yawRate;      /* 1ティックあたり */
    float spin[2];                      /* 車輪の回転(ラジアン)。rpyAdvance だけが進める */
} RpyCar;

/* 車が何かに触れた所(0x43390、0x269A7)。火花と音のため。続く間は 1 つにまとめる */
#define RPS_MAX 1024
enum { RPS_LOUD = 128 };
typedef struct { uint32_t t; int8_t p[3]; uint8_t n; } RpyKnock;       /* t = 初めのティック << 8 | 長さ-1、p = 描く車から見た位置 x2、n = 1 ティックの火花の数(63 まで) | RPS_LOUD = 音も出る */
typedef struct { RpyKnock *k; int32_t cap, n, lost; } RpsRec;          /* cap は 16 以上。溢れたら古い方から捨てる */
void rpsRecAdd(RpsRec *r, uint32_t tick, const float p[3], int sparks, int loud);
int  rpsFind(const RpyKnock *k, int n, uint32_t from, uint32_t to, const RpyKnock **o, int max);    /* from..to(両端を含む)に掛かる物 */

/* 区画の見出し。続けて符号化した標本 */
typedef struct {
    uint32_t tick;                      /* 最初の標本の時刻 */
    uint16_t n; uint8_t tail, flags;    /* 標本数、最後の間隔(1〜間隔)、bit0=場面の始まり、bit1=RPY_LINAUX */
    int8_t car; uint8_t cam; uint16_t track;    /* 車種、カメラ RPC_*、カメラの線の番号+1 */
    float camPos[3];                    /* RPC_FIXED の位置 */
    uint32_t bytes;                     /* 使ったバイト数(見出しを含む) */
} RpyBlock;

typedef struct {
    char magic[4]; uint32_t size, crc;  /* CTRP、全体の長さ、見出し(crc=0)以降全部の CRC32 */
    uint16_t version, step;
    int32_t city, mode, score;          /* score, user は呼ぶ側の値 */
    uint32_t first, end, blocks;        /* 最初の時刻、最後の標本の時刻、区画の数 */
    uint32_t trackOff, tracks;          /* カメラの線。無ければ0 */
    uint32_t user[4];
} RpyHead;
typedef struct { uint32_t tick, first; uint16_t n, step; float fov; } RpyTrack;    /* 続けて f32×6(視点、注視点)の列 */

/* ---- 記録 */
enum { RPY_RING = 0, RPY_STOP = 1 };    /* 溢れた時: 古い区画から捨てる / 記録を止める(元のゲームと同じ) */
typedef struct {
    uint8_t *mem; uint32_t cap, head, count; int32_t mode, full;       /* 区画の数、最も古い区画、使用中、溢れ方、止まったか */
    uint32_t tick, bit; int32_t open, n, have, wait;
    RpyCar last; uint32_t hits;
    int32_t p1[24], p2[24], mean[24]; int32_t next[24];
    int32_t city, gameMode, score; uint32_t user[4];
    uint8_t cam; float camPos[3]; uint16_t track; uint32_t bad;        /* bad: 有限でない値を直した回数 */
    int32_t step;
    const uint32_t *ev; uint32_t evs, evSeed;      /* 一緒に保存する出来事(crazyx_play.h の CxEvents)と、物の乱数の種。evs = 0: なし。rpyRecInit の後に入れる */
    const uint16_t *pin; uint32_t pins;            /* 2-F のピンの点(PinKey)。pins = 0: なし */
    const RpyKnock *knock; uint32_t knocks;        /* 触れた所(RpsRec の中身)。knocks = 0: なし */
    const void *keep; uint32_t keepSize, keepCap, keepHead, keeps;      /* 区画の始まりの控えの輪(sky_play.h の SkyKept)。1個 keepSize バイト、初めの4バイトは済んだステップの数。初めが切れた記録を保存する時、残った所より前の一番新しい物を1つだけ書く。keeps = 0: なし */
    const RpaRec *acts;                 /* 一緒に保存するほかの車(rpaRecEnd 済み)。NULL = なし */
} RpyRec;
int  rpyRecInit(RpyRec *r, void *mem, size_t bytes, int mode);         /* mem は4バイト境界。使える区画の数。0=小さすぎる */
void rpyRecTick(RpyRec *r, const RpyCar *c, int cut);                  /* 毎ティック1回、物理と衝突の後。cut=1: 続きではない(復帰、場面替え) */
void rpyRecEnd(RpyRec *r);                                             /* 最後の標本を書く。再生と保存の前に必ず呼ぶ */
int  rpyRecFit(RpyRec *d, const RpyRec *r, size_t bytes);              /* 保存した長さが bytes 以下になるよう、新しい方だけを残した写し(中身の領域は共有。保存と再生だけに使う)。0=入らない */
uint32_t rpyRecTicks(const RpyRec *r);                                 /* 長さ(1/60秒) */
size_t rpySaveSize(const RpyRec *r);                                   /* 保存するファイルの長さ */
size_t rpySaveRead(const RpyRec *r, size_t off, void *buf, size_t n);  /* ファイルの一部を作る(大きな作業領域が要らない)。戻り値は書いたバイト数 */

/* ---- 再生 */
typedef struct { int32_t pos[3]; int16_t s[14]; int32_t g[7]; uint32_t hit; } RpySample;
typedef struct {
    const uint8_t *mem; uint32_t cap, head, count, first, end; int32_t step;
    const RpyTrack *track; const float *trackPt; uint32_t tracks, trackPts;
    int32_t city, mode, score; uint32_t user[4];
    const uint8_t *act; uint32_t actCap, actHead, acts;     /* ほかの車の区画。rpaOpen へ渡す。acts = 0: 記録されていない(古いファイル) */
    float tick, spin[2]; int32_t scene;         /* 今の時刻、今の場面の最初の区画 */
    uint32_t cacheBlock[2]; int32_t cacheN[2]; RpySample cache[2][RPY_MAXN];
    const RptKey *rail; uint32_t railCap, railHead, rails; int32_t railLen[2];      /* 線路の上の物。rptOpen へ渡す。rails = 0: 記録されていない */
    const uint32_t *ev; uint32_t evs, evSeed;       /* 出来事の記録。evs = 0: 記録されていない。中身は cxeOk で調べる */
    const uint16_t *pin; uint32_t pins;             /* ピンの点。中身は pinOpen で調べる */
    const RpyKnock *knock; uint32_t knocks;         /* 触れた所。rpsFind へ渡す */
    const void *keep; uint32_t keepSize, keepCap, keepHead, keeps;      /* 控え。ファイルなら1個だけ。keeps = 0: 無い(初めから残っている物と、古いファイル)。中身は skyKeyOk で調べる */
} RpyPlay;
enum { RPY_CUT = 1, RPY_ATEND = 2, RPY_ATSTART = 4 };
int  rpyOpen(RpyPlay *p, const void *file, size_t len);                /* 1=成功。file は再生中も残す。4バイト境界 */
int  rpyOpenRec(RpyPlay *p, const RpyRec *r);                          /* 記録したメモリをそのまま再生 */
int  rpySeek(RpyPlay *p, float tick, RpyCar *out);                     /* 任意の時刻へ。戻り値は RPY_* */
int  rpyAdvance(RpyPlay *p, float ticks, RpyCar *out);                 /* ticks だけ進める(1=等速、4=早送り、負=戻し)。端で止まる */
int  rpyRecCopy(RpyRec *d, RpyPlay *p, int ticks);                     /* p の続きを記録 d へ書き直す(間隔を替える時)。1回に ticks まで進め、終わると1(rpyRecEnd 済み)。初めは p を開き、rpyRecInit(d) の後に d->tick = p->first */
const RpyBlock *rpyScene(const RpyPlay *p);                            /* 今の場面のカメラの指定 */

/* ---- カメラ */
typedef struct {                        /* どの関数も NULL でよい */
    void *user;
    int  (*ground)(void *u, const float p[3], float tol, float *y);    /* p の下の地面。無ければ0 */
    void (*sweep)(void *u, float p[3], float d[3], float radius, int bounce);   /* 0x2A520 */
    int  (*cast)(void *u, const float p[3], const float d[3], float *t);        /* 0x2A7D0。当たれば1と割合 */
    int  (*path)(void *u, const float p[3], float out[3]);             /* 最も近い道の点 0x4F120。無ければ0 */
} RpyWorld;
enum { RPC_CHASE, RPC_SPIN, RPC_RANDOM, RPC_FIXED, RPC_PATH,           /* 追従、回る(0x12300)、道端の手持ち風(0x12590)、固定(0x12AD0)、決まった線(0x513E0) */
       RPC_FRONT, RPC_BACK, RPC_SIDE, RPC_ORBIT, RPC_ROAD, RPC_AIM, RPC_COUNT };/* 車の前(0x4F2C0)、その後ろ向き、車体に付けた6か所(0x4F480)、周回(0x4F740)、道の先(0x4FB40)、1-B の球(rpyCamAim だけが選ぶ) */
enum { RPK_UP = 1, RPK_DOWN = 2, RPK_LEFT = 4, RPK_RIGHT = 8 };
typedef struct {
    int32_t view, sub, init, spring;    /* sub: RPC_SIDE 0〜5、RPC_ROAD の高さ 0〜3、RPC_ORBIT の止め方 bit0,1 */
    float eye[3], target[3], fov;       /* 結果。fov は縦の角度(度) */
    float axis[3][3]; int32_t roll;     /* カメラの右・上・後ろの向き。roll は camera_ref.c の Cam.roll と同じ意味 */
    float eyeVel[3], targetVel[3], eyeGoal[3], targetGoal[3], gain[4], dist, fix[3];
    int32_t ang[3], angVel[3], angGoal[3]; float angGain[2];
    float a[3], b[3], far, height; int32_t r[6]; uint32_t seed;
} RpyCam;
void rpyCamInit(RpyCam *k, uint32_t seed);
void rpyCamView(RpyCam *k, int view, int sub);                         /* 視点を替える。同じ視点でも初期化し直す */
void rpyCamScene(RpyCam *k, const RpyPlay *p);                         /* 付属リプレイ: rpyAdvance が RPY_CUT を返した時に呼ぶ */
void rpyCamKey(RpyCam *k, unsigned press);                             /* RPK_*。元の十字キーの働き */
/* 0x65066: 1-B の球を車の20上から見る。球が飛ぶ間、毎ティック rpyCamStep の前に呼ぶ。画角とばねは前の視点(0x4F2C0)のまま。やめる時は rpyCamView */
void rpyCamAim(RpyCam *k, const float ball[3], const float car[3]);
/* 1/60秒に1回。1=結果あり、0=RPC_CHASE なので camera_ref.c を使う */
int  rpyCamStep(RpyCam *k, const RpyCar *c, const RpyPlay *p, const RpyWorld *w);
#endif
