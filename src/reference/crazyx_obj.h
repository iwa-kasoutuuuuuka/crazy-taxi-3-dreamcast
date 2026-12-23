/* クレイジーX 残り14ステージの、当てる物・動く物。説明: docs/CRAZYX2.md
   crazyx_ref.c(進行)から使う。メモリ確保なし、広域変数なし、float と int のみ。単位は約10=1m、60フレーム/秒、角度65536=1周。 */
#ifndef CRAZYX_OBJ_H
#define CRAZYX_OBJ_H
#include <stdint.h>
#define CXO_MAX 176              /* 同時の物。最大は 1-K の丸太+破片 */
#define CXO_DRAW 208             /* 1フレームの描画数の上限。超えた分は出さない */
#define CXO_SND 12
#define CXO_FX 8
#define CXO_HIT 8                 /* 1ステップに当たる物 */

/* 1フレームに描く物。m は行ベクトル用の4x3(x軸 y軸 z軸 位置)。model は元の番号(0x2000000=bank23、0xA000000=bank25、0x500026A=丸い影) */
typedef struct { uint32_t model; float m[4][3], rgb[3]; uint8_t alpha, face, pad[2]; } CxDraw;   /* face=1: いつもカメラを向く板。cxo_face で m を作り直す */
typedef struct { int kind; float pos[3], size; } CxFx;                 /* 炎や煙の代わりに他の効果を使う時のための合図。kind=CXF_ */
enum { CXF_BOOM = 1, CXF_SMOKE };
/* 地面 0x2A2D0: 面があれば1で高さと法線。なぞり 0x2A520: p と d を書きかえ、当たった属性のビットを返す */
typedef struct {
    void *user;
    int (*ground)(void *user, const float p[3], float tol, float *y, float n[3]);
    unsigned (*sweep)(void *user, float p[3], float d[3], float radius);
} CxWorld;
typedef struct {                 /* 車。値は物理の後(drive_info) */
    float pos[3], vel[3];        /* 21c8a4 21c940 */
    float wheel[4][2];           /* 車輪の接地点 x, z (21c9e8 + 132*i + 0x5c, 0x64) */
    int attr[4];                 /* 車輪の下の面。-1=空中 */
    unsigned hit;                /* 21c890: 0以外=壁や車に当たった */
} CxCar;
typedef struct {
    uint8_t kind, type, state, rest; int timer;
    float p[3], v[3], s, lo, hi; int r[3], w[3], t; uint32_t model;
} CxObj;
typedef struct {
    int stage, n, left, started, value;      /* stage=2BA390 left=2c287c value=2c2878(距離や点) */
    int spawn, spawn_i, why; float dist;     /* 2c2a4c 2c2a50 2c29c0 2c2864 */
    uint32_t rnd, crt; int frame;            /* 1c9868 と C ライブラリの乱数、2ba378 */
    CxWorld w; CxObj o[CXO_MAX];
    int ndraw; CxDraw draw[CXO_DRAW];
    int nsound; uint32_t sound[CXO_SND]; int nfx; CxFx fx[CXO_FX];
    /* 車への返事。その後の drive_step で使う */
    int slow;                                /* 1=丸太に当たった。車軸の回転と前進速度を0.2倍にし、速度を向きから作り直す */
    uint8_t on[4]; float push[4][2];         /* on=2: 動く床。車輪ごとの x, z のずれ */
    /* 記録と再生(crazyx_play.c)。told=0: ふつうの判定。このステップで当たった物を hit に書く。told=1: 判定せず、hit にある物だけを当てる。番号は cxo_id */
    int logs, told, nhit; uint8_t hit[CXO_HIT];
    int nodraw;                              /* 1 = draw は要らない(再生が控えから進め直す途中のステップ) */
} CxObjs;

void cxo_init(CxObjs *b, int stage, const CxWorld *w, uint32_t seed);
void cxo_begin(CxObjs *b);                                             /* 0x69EE0 の後、最初の 0x69F10 で物を置く部分 */
void cxo_step(CxObjs *b, const CxCar *c, int clock_mode, int running);  /* 0x884C0。描画の表も作る。running = 2c28a4==1 */
void cxo_face(CxDraw *d, const float right[3], const float up[3], const float back[3]);
CxObj *cxo_log(CxObjs *b, float z, int type);                          /* 0x68EE0 */
void cxo_launch(CxObjs *b);                                            /* 1-B の発射の煙 0x685xx */
void cxo_sound(CxObjs *b, uint32_t id);
void cxo_logs(CxObjs *b);                                              /* 1-K の丸太の時刻表 0x69230。cxo_step の前に1回。crazyx_ref.c の CXR_LOGS と同じ */
/* 1-B: 球を打ってからのカメラ 0x65031〜0x6536A。毎フレーム cxo_step の後に呼ぶ。1 = eye から at を、縦の画角 fov 度で見る。0 = ふだんのカメラ */
typedef struct { int on; float eye[3], at[3], goal[3], v[3], fov; } CxCam;
int  cxo_camera(CxCam *k, const CxObjs *b);
CxObj *cxo_bat(CxObjs *b);                                               /* 1-B の球。無ければ NULL */
typedef struct { uint32_t id; float pos[3]; } CxLoop;                    /* 物について動く、鳴り続ける音 */
int cxo_loops(const CxObjs *b, const float car[3], CxLoop *l, int max);  /* 今鳴っているべき音。戻り値=数 */
#endif
