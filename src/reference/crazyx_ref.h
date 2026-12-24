/* クレイジーX 全25ステージの進行。0..10 は組A(docs/CRAZYX.md、前の版と同じ)、11..24 は残りの14ステージ(docs/CRAZYX2.md)
   game_ref.h の GameIn / GameOut / GDest / GCust と game_inside などをそのまま使う(game_ref.c も一緒にリンクする)。
   .gam は使わない。表は crazyx_tab.h に入っている。メモリ確保なし、float と int のみ。 */
#ifndef CRAZYX_REF_H
#define CRAZYX_REF_H
#include "game_ref.h"
#include "crazyx_obj.h"

#define CX_STAGES 25
/* 進行の種類。FARE=客を届ける(1-D も) */
enum { CXR_FARE, CXR_LEAP, CXR_BAT, CXR_OBJ, CXR_RING, CXR_LOGS, CXR_OBJ_FARE, CXR_BELT, CXR_PINS, CXR_CHECK, CXR_TOUR, CXR_FREE };
/* 記録と大きな表示の種類 (0x1A2828) */
enum { CXK_TIME = 2, CXK_METRE = 3, CXK_POINT = 6 };
typedef struct {
    const char *file, *name;      /* build/work_cx/<file>.pak など / 元の名前 */
    int stage, time, need;        /* ステージ番号(0x2BA390)、制限フレーム数、届ける人数 */
    int axis; float limit;        /* 失敗の線: 0=なし 1=|x|>limit 2=y<limit */
    int why;                      /* その時の理由番号 */
    float start[3]; int yaw;
    int dest0, ndest, cust0, ncust, way0, nway;
    int rule, kind, goal;         /* CXR_*、CXK_*、目標 (1-A は 40000 = 400.00 m) */
    int city;                     /* 0..2 = 街のデータを使う (3-A 3-B S-S。file は街の名前)、-1 = 専用コース */
} CxStage;

enum { CX_READY, CX_RUN, CX_FAIL, CX_CLEAR };         /* 0x2C28A4 */

typedef struct {
    int state;                    /* CX_* */
    int why;                      /* 失敗の理由: 1=時間切れ 2,3=落下 4=場外 */
    int need, left;               /* 必要な人数、残り人数 (1-I と 2-I は画面に出す) */
    int elapsed;                  /* 記録になる経過フレーム。降車中は止まる */
    int record;                   /* 成功した時の記録値: 分*10000 + 秒*100 + 1/100秒。短いほど上位 */
    int frames;                   /* 成功・失敗してからのフレーム数 */
    int retry;                    /* 1=「もう一度」のメニューを出してよい (失敗から180フレーム) */
    int falling;                  /* 1=落下で失敗した。元はカメラを切り替える (0x2B98AC=7) */
    /* ここから追加。cx_step でも書く */
    int kind;                     /* record の種類 CXK_*。CXK_TIME だけ小さい方が上、他は大きい方が上 */
    int value, goal;              /* 途中経過と目標: 1-A・1-B は 1/100 m、1-H は点、数を減らすステージは残り/全部。goal=0 なら出さない */
    int sector[6], sector_goal[6];/* 3-A の区間の時刻 (フレーム)。-1 = まだ */
    int hold;                     /* 3-B・S-S: 1=次の目的地の合図、2=着いた後で停止中 */
    int dens;                     /* このフレームに 0x86300 へ渡す数。0 でなければ drive_traffic_ease(dens) */
    int slow;                     /* 1=丸太に当たった。drive_slow() を呼ぶ */
    uint8_t on[4]; float push[4][2]; /* on=2: 動く床。車輪ごとの x, z のずれ。毎フレーム drive_floor(floor, on, push) を呼ぶ */
    int floor;                    /* 0x21CC0C。2 = 属性25の面は on=2 の車輪だけに有る(2-A は足場の外で落ちる)。0 = ただの地面 */
    int strike;                   /* 2-F: このフレームに列を全部倒した=2、一部=1 */
    int group, down;              /* 2-F: 画面に出す列 0..6 (-1=なし)、倒れたピンのビット */
    int clock;                    /* 1-D: drive_fall_clock() に渡す。0=走行中でない 1=時計が動いている 2=止まっている */
} CxOut;

enum { CX_LANES = 10 };                /* 2-F: ピンは7列。元の表は10個ずつ (63e13) */
typedef struct {
    const CxStage *s; GameCfg cfg;
    int phase, counter, clock_mode, time, drive;                /* 2bb310 2bb314 2bb320 2bb32c 21c878 */
    int state, elapsed, why, frames, falling;                   /* 2c28a4 2c2878 2c2a68 2c2a5c */
    int count, carrying, ride, combo;                           /* 2bf138 2bb324 2bb364 2bb160 */
    int near_snd, end_snd;
    uint8_t slot[8]; int parity, boarding, cust, cstate, anim;  /* 2bf140 2c16d4 2c1224 */
    int nidx, wrong, straight; uint16_t arrow; float pulse;
    int air_cnt, air_lv, air_bad, drift_cnt, drift_lv;
    /* ここから追加 */
    CxObjs *ob; const GameData *gd;                             /* cx_bind で渡す */
    int left, value, hold, timer, cur, dens, strike;            /* 2c287c 2c2878 2c287c 2c29bc 2c2860 */
    int sector[6]; uint8_t done[40]; int nline;                 /* 2c2880 2c2908/2c2930 */
    uint8_t pin[70], shown[CX_LANES]; int group, gtimer, gcount[CX_LANES], leftSeen;    /* 2c95c8 2c28a8 2c2830 2c29c4 2c2838 */
    uint8_t on[4]; float push[4][2]; int floor;
} CxGame;

void cx_game(const CxGame *g, Game *v);                         /* 専用コースの客を pasStep に渡すための Game (使われる欄だけ) */
const CxStage *cx_stage(int i);                                 /* 0..CX_STAGES-1。範囲外は NULL */
int  cx_by_stage(int st);                                       /* 元のステージ番号 0..24 (1-A 1-B … S-S の順) → 番号。無ければ -1 */
/* cfg は board_frames, alight_frames, ext_anim, driver だけ使う。NULL で標準。戻り値0=成功 */
int  cx_init(CxGame *g, int i, const GameCfg *cfg);
/* 1フレーム。o はアーケードと同じ意味(お金の項目は0)。x は NULL でもよい */
void cx_step(CxGame *g, const GameIn *in, GameOut *o, CxOut *x);
/* 下に面が無くて車が戻された時(drive_step が1を返した時)に、cx_step の前に呼ぶ。落下の線があるステージでは落下の失敗になる */
void cx_fell(CxGame *g);
/* 物のあるステージ(CXR_BAT OBJ RING LOGS OBJ_FARE)は ob、街のステージ(TOUR FREE)は gd を cx_init の後に渡す。w は地面となぞり。使わない物は NULL */
void cx_bind(CxGame *g, CxObjs *ob, const CxWorld *w, const GameData *gd, uint32_t seed);
/* cx_step の全ステージ版。car = 車輪と当たりの情報。物も中で動かす(描く物は g->ob->draw、音は o->sound に足す)。
   組A のステージでは cx_step と同じ結果になる */
void cx_step2(CxGame *g, const GameIn *in, const CxCar *car, GameOut *o, CxOut *x);
void cx_pin(CxGame *g, int i);                                  /* 2-F: ピン i (0..69) が倒れた */
int  cx_record(int frames);                                     /* 0x695e0 */
void cx_arrow_target(const CxGame *g, const float car[3], const GDest *t, float out[3]);   /* 検証用に公開 */
#endif
