/* traffic_ref.h - 一般車(CT3 Xbox default.xbe 0x87440 ほか)の参照実装。説明: docs/TRAFFIC.md
 * 単位: 約10=1m、1ステップ=1/60秒、角度65536=1周、+Yが上、前=(sin,0,cos)。C99、float のみ、malloc・OS呼び出しなし。 */
#ifndef TRAFFIC_REF_H
#define TRAFFIC_REF_H
#include <stddef.h>
#include <stdint.h>

#define TF_MAX 100              /* 同時に存在できる台数(荷台を含む) */
#define TF_MAX_LINES 330
#define TF_MAX_SIG 512          /* 一度に赤になる点の数。表 tfCross の1都市分より多い */
#define TF_MAX_OCC 1300         /* 占有表の語数。ac=全線の (点数+31)/32 の合計 */
#define TF_TYPES 35             /* 0..24=車、25,26=トラック24の荷台、27..34=置いてあるだけの物(CRAZY X) */

typedef struct { float x, y, z; } TfVec;

/* hit_ref.c の Orient, HitObj と同じ並び。&car->hit を (HitObj *) として渡せる。hit.type には hull を入れてある */
typedef struct { TfVec fwd, up, angVel; int32_t near50; float closing, lateral; } TfOrient;
typedef struct { TfVec pos, disp; float dist, push; uint32_t hit, near, group; TfOrient *o; int32_t type; } TfHit;

/* .trf。tools/dc/convert_traffic.py が作る。4バイト境界に置き、走行中は動かさない */
typedef struct { char magic[4]; uint32_t size; int32_t city, lines, points; uint32_t lineOff, pointOff, reserved; } TfHead;
typedef struct {
    float org[3], scale, radius;        /* 点 = org + s16*scale。radius は org から最も遠い点まで */
    uint32_t first, flags;
    uint16_t link[4];                   /* 次0、次1、前、隣の車線。0=なし */
    uint16_t n, occ;                    /* 点数、占有表の先頭の語 */
} TfLine;

enum { TF_ALIVE = 1, TF_FAST = 2, TF_DYNAMIC = 4, TF_INHIT = 8, TF_PARKED = 0x10, TF_TUMBLE = 0x20, TF_TILTED = 0x40, TF_TRAILER = 0x100, TF_KEEP = 0x200, TF_BRAKE = 0x400,
       TF_NEXT1 = 0x800, TF_LANE_L = 0x1000, TF_LANE_R = 0x2000, TF_LANE = 0x3000, TF_CHOSEN = 0x4000, TF_BLINK1 = 0x8000, TF_BLINK2 = 0x10000, TF_LIGHTS = 0x40000 };

typedef struct {
    TfHit hit; TfOrient o;              /* 向きは o.fwd, o.up */
    TfVec pos, vel, normal, target;
    int32_t serial, type, color, variant;       /* color=車体色(パレット番号、-1=なし)、variant=追加部品の番号(-1=なし) */
    uint32_t flags; int32_t reason;     /* reason: 0=通常 1,2,3=減速 4=直前に車 5=自車などが近い 6=後退 */
    int32_t line, idx;
    int32_t swayPitch, swayRoll;        /* 車体だけの揺れ(16ビット角) */
    float mass, speed, accel, brake, maxAccel, wantSpeed, groundY;
    int32_t dir, steer, contacts, stuck, hitTimer, laneTimer; uint32_t cornerMask;
    int32_t owner;                      /* 荷台: 引く車の番号 */
    float wheel;                        /* E8 車輪の回転(ラジアン) */
    int32_t horn;                       /* 120 次の警笛までのステップ */
    float bob;                          /* 108 車体だけの上下の揺れ。荷台の連結点も一緒に動く */
} TfCar;

/* 地面: pos の高さ以下で最も高い面(tol まで上も可)。戻り値は属性、無ければ -1。*y と *n に書く */
typedef int (*TfGround)(void *user, const TfVec *pos, float tol, float *y, TfVec *n);

typedef struct {
    const TfHead *h; const TfLine *line; const int16_t *pt;
    TfGround ground; void *user;        /* ground=NULL なら線の高さと傾きを地面として使う */
    int32_t city, lines, count, frame, serial;
    uint32_t seed;
    TfVec player, center; float radius; /* 1300 */
    int32_t dens, densMin, densMax, densStep, densPeriod;       /* 難易度による間隔の短縮 0x86340 */
    int32_t parity, occWords, groundCalls, maxCars;             /* maxCars: TF_MAX 以下へ下げてよい */
    uint8_t order[TF_MAX], nFree, freeList[TF_MAX];
    uint32_t occ[TF_MAX_OCC], seg[2][TF_MAX_LINES][5];
    TfCar car[TF_MAX];
    int32_t honk; uint32_t hornSeed;    /* このステップで警笛を鳴らした車の番号 + 1(0 = なし)。乱数は車の動きと別 */
    int32_t sigLeft, sigTurn;           /* 信号: 次に変わるまでのステップと、変わった回数 */
    int32_t riding, under;              /* 呼ぶ側が入れる: 客を乗せている、地下(0x223590 == 2)に居る */
    int32_t rideStep, ridePeriod, rideAdd;      /* 客を乗せている間の、間隔の短縮 2D1E34 2D1E50 2D1E5C */
    /* ここから下は元コードに無い控え。同じ計算をくり返さないためだけにあり、結果は変わらない */
    TfVec trackAt; float trip, awake[TF_MAX_LINES], calm[TF_MAX_LINES];             /* spawnAll: center が動いた長さの合計。線は、合計が awake を超えるまで半径の外にあり、calm を超えるまでどの区間も半径の境を越えない */
    int32_t half;                       /* 呼ぶ側が tfInit の後に入れる: 1 = 車を4ステップのうち2ステップだけで出す。元は毎ステップ(0x87520)。CRAZY X の記録した走り(3-A 3-B S-S)はこれで作った */
    int32_t sigKey, nSig; uint16_t sig[TF_MAX_SIG];             /* signals: 今の赤の点(占有表のビットの番号)。sigKey は組の番号 + 2、全部赤は 1 */
} Traffic;

uint32_t tfHornSound(int type);          /* 警笛の番号 0x10200xx(表 0x1A3608)、0 = なし */
int  tfInit(Traffic *t, const void *trf, size_t len, TfGround ground, void *user, uint32_t seed);       /* 1=成功 */
/* 自車の位置・速度・向きを渡して1ステップ進める。衝突処理(0x272A0)は tfStep の「前半」と「後半」の間:
 *   tfSpawn(...);  hitFrame(...);  tfMove(t);      tfStep は間を空けずに両方を呼ぶだけ */
void tfSpawn(Traffic *t, const float pos[3], const float vel[3], int yaw);
void tfMove(Traffic *t);
void tfEase(Traffic *t, int n);         /* 車に当たった時など、間隔の短縮を n だけ変える */
void tfShow(TfCar *c, int type, int color, int variant, uint32_t flags);                 /* リプレイ: 記録から作る車。位置と向きは呼ぶ側が入れる。範囲外の値は直す */
void tfStep(Traffic *t, const float pos[3], const float vel[3], int yaw);
/* 車は t->car[t->order[0 .. t->count-1]] */
void tfPoint(const Traffic *t, int line, int i, TfVec *out);
float tfHalfLength(int type);
void tfMark(Traffic *t, int line, int i);       /* 占有表へ記入(線路の車両が道をふさぐ時。rail_ref.c)。i < 0 は終わりから数える */
uint32_t tfOccupied(const Traffic *t, int line, int i, int count);

/* 描画。m は chars.h と同じ行ベクトル形式(x軸, y軸, z軸, 位置)。pak のモデルは dir.id == id を探し、
 * 頂点 = origin + pos*scale を m で変換する。テクスチャ番号は、ctpk_texture_t.reserved1 の下位8ビットが0でなければ slot を足す */
#define TF_PARTS 8
typedef struct { uint32_t id; int32_t slot; float m[4][3]; } TfPart;
int tfParts(const TfCar *c, int far, TfPart out[TF_PARTS]);     /* 部品数。far=1 は車輪込みの1モデル */
int tfColorSlot(int type, int color);
uint32_t tfLamp(const TfCar *c, uint32_t frame);        /* 灯のモデルの番号、0 = なし。車体と同じ行列で描く。frame = 1/60 秒の数 */
float tfFlares(const TfCar *c, float f, const float cam[3], const float m[4][3], float out[2][3]);  /* 夜の遠い車の前の灯: 円2つの中心と大きさ(半径は 2 倍)、0 = なし */
#endif
