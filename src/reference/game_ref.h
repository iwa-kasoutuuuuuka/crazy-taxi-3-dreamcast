/* Crazy Taxi 3 アーケードルール(モード0)の進行。描画と音は含まない。説明: docs/GAME.md
   データは tools/dc/convert_game.py が作る build/data/{ac,lv,sa}.gam。メモリ確保なし、float と int のみ。
   単位: 約10で1m、1フレーム=1/60秒、角度は65536で1周、お金はセント。 */
#ifndef GAME_REF_H
#define GAME_REF_H
#include <stdint.h>

/* ---- .gam ---- */
typedef struct { float c[3], r; int16_t line, idx; uint16_t vfirst; uint8_t nv, id; } GDest;             /* 24B */
typedef struct { uint16_t first, n; int16_t num, next[3], prev[3], zone; } GLine;                         /* 20B */
typedef struct { float pos[3], D[3]; uint16_t id; uint8_t type, nd[3]; int8_t dest[3][4]; uint16_t pad; } GCust; /* 44B。D=時間帯別の経路距離 */
typedef struct { int32_t len[14]; float g0[14][2][3], g1[14][2][3]; } GRing;                              /* ACのみ使用 */
typedef struct {
    char magic[4]; int32_t city, ndest, nvert, nline, npoint, ncust[2];
    float step, gap, arrow_step; uint32_t o_dest, o_vert, o_line, o_point, o_cust[2], o_ring, o_way; int32_t pad;
} GamHeader;                                                                                              /* 80B */
typedef struct { const GamHeader *h; const GDest *dest; const float (*vert)[3]; const GLine *line; const float (*point)[3]; const GCust *cust[2]; const GRing *ring; const float (*way)[3]; } GameData;

enum { GP_COUNTDOWN, GP_CRUISE, GP_BOARDING, GP_CARRY, GP_ALIGHT, GP_FLEE, GP_OVER, GP_RESULT };
enum { GA_NONE, GA_ARROW, GA_STOP, GA_OTHER_LAYER };          /* 矢印 / 停車標識 / 上下の別の層 */
enum { GR_SLOW, GR_NORMAL, GR_SPEEDY };                       /* 運賃の評価 */
#define G_MAXCUST 512
#define G_MAXNEAR 32
#define G_MAXSND 24
#define G_MAXTIP 32

typedef struct {
    float pos[3], speed;          /* 車の位置。speed = 前進速度(符号可、1フレームの移動量、21c9a0) */
    float velocity;               /* 速度ベクトルの長さ。ドリフト判定用 */
    int yaw, heading, roll;       /* 車体の向き / 進行方向 / 左右の傾き (物理の 21c8b4 / 21c930 / 21c8b8) */
    int yaw_rate;                 /* 1フレームの回転量 (21c9dc) */
    uint8_t wheels_air;           /* 空中にある車輪の数 0..4 */
    uint8_t on_ground;            /* 21cc08 */
    uint8_t air_contact;          /* 空中で壁や物に触れた (21c840 & 0x80fffffe) */
    uint8_t crash;                /* 強い衝突。コンボが切れる (0x75f45) */
    uint8_t other_layer;          /* 目的地の上下の別の層にいる (223590) */
    uint8_t board_done;           /* 乗車アニメーション終了。cfg.ext_anim=1 の時だけ使う */
    uint8_t alight_done;          /* 降車・逃走アニメーション終了。同上 */
    float near_miss;              /* 他車すり抜けの速さ値 (交通の +0x74、最大2.5)。0=なし */
    uint8_t arrow_key;            /* 1=矢印の指し方を替えるボタンが今押された (元は White、0x3d156) */
} GameIn;

typedef struct { int idx, type, state, ring, people, mood; uint32_t color; float pos[3], radius, dist; } GNear;   /* state: 1待ち 3/4停車成立。ring=輪を描く */
typedef struct {
    int phase, can_drive;         /* can_drive=0: 車を止める (カウントダウン、乗車中、降車中、終了後) */
    int near_n; GNear near_[G_MAXNEAR];
    int aboard, cust, cust_type;  /* 乗っている人数、客番号(-1=なし)、客の種類 */
    int dest, dest_verts; const float (*dest_poly)[3]; float dest_pos[3], dest_radius, dest_dist; int inside;
    int arrow_mode, arrow_yaw; float arrow_scale, arrow_rgb[3];   /* arrow_yaw は世界座標の向き atan2(dx,dz) */
    int time, ride, countdown;    /* 残りフレーム */
    int fare, tip, total;         /* 表示中の運賃+チップ、未合算のチップ、合計 (セント) */
    int tip_kind, tip_level;      /* tip_now の技 0 すり抜け 1 ジャンプ 2 ドリフト (0x553C0 の第1引数)、段階 (コインの色) */
    int combo, tip_now, tip_combo;/* このフレームに発生したチップ(1人分)とその時のコンボ */
    int rating;                   /* このフレームに出た評価。-1=なし、-2=時間切れで逃げられた */
    int money_state, money_count; float money_timer;   /* HUD運賃機械の状態 (2bb208)、9と10で数える数 (2bb210)、板の動き (2bb158) */
    int hint;                     /* 1=客を拾え 2=逆走 (表示中) */
    int rank, served, fares;      /* rank: 0..10 (10=免許なし)、運んだ人数、完了した運賃の数 */
    int nsound; uint32_t sound[G_MAXSND];  /* 0x11090 に渡る効果音番号。0x01xxxxxx は音声 (0x82330) */
} GameOut;

typedef struct { int variant, difficulty, time_index, ext_anim, driver, work;   /* work=1: 3/5/10分営業 */ uint32_t seed; int board_frames, alight_frames, flee_frames; int no_arrow; /* 1=矢印、停車標識、逆走の警告を出さない (2c16d8、0x599db) */ } GameCfg;

typedef struct {
    GameData d; GameCfg cfg; uint32_t rnd;
    uint8_t slot[G_MAXCUST]; int parity, slot_frame, boarding;
    int phase, counter, clock_mode, time, time_add, elapsed; float prev[3];       /* 2bb310 2bb314 2bb320 2bb32c 2bb330 2bb328 */
    int carrying, ride, ride_run; float dist_acc; int n, n_flag, fares_flag;      /* 2bb324 2bb364 1cb98c 2bb358 2bb35c 2bb360 2bb374 */
    int cap, slow, fast, started, done, finished, hint_wait, hint_show;           /* 2bb368 2bb36c 2bb370 2bb37c 2bb378 2bb334 2bb380 2bb384 */
    float seg[3], seg_acc; int seg_ride;                                          /* 2bb388 2bb30c 2bb318 */
    int pend_fare, pend_tip, bonus, shown, total;                                 /* 2bb34c 2bb350 2bb348 2bb344 2bb340 */
    int near_snd, end_snd;                                                       /* 2bb448; 2bb168 */
    int mstate, mqueue, mcount, mwait; float mtimer;                              /* 2bb208 2bb20c 2bb210 2bb1f4 2bb158 */
    int combo; struct { int t, cents; } fly[G_MAXTIP];
    int air_cnt, air_lv, air_bad, drift_cnt, drift_lv;                            /* 2b8a10 2b89ac 2b8940 2b89a0 2b8980 */
    int cust, cstate, party, left, cur, hold, anim; int8_t cdest[4], alive[4]; int tslot; /* 客オブジェクト (0x59690) */
    int nline, nidx; uint16_t arrow; float pulse; int wrong, straight;       /* straight: 1=道でなく目的地をまっすぐ指す (2c16e8) */
    int served, result; int last_rating;
    int (*seen)(int region); int16_t region[G_MAXCUST];                          /* game_regions。seen=NULL なら距離だけ。[2bf140]+4 */
    float trip, trip_at[2], away[G_MAXCUST / 4];    /* 元コードに無い控え。車が動いた長さの合計と、客4人ごとに、合計がそこまで行かなければ誰も700以内に居ない値 */
} Game;

/* gam は4バイト境界に置く。cfg=NULL で標準 (難易度3、時間設定4=50秒)。戻り値0=成功 */
int  game_init(Game *g, const void *gam, const GameCfg *cfg, const float start[3]);
void game_step(Game *g, const GameIn *in, GameOut *out);
/* 客の居る地区 (0x5A431) を調べ、出る時に地区が見えるかも問う (0x5AB8B)。game_init の後に。at: 場所の地区、-1=無し。seen: 1=車の居る地区か、そこから見える地区 */
void game_regions(Game *g, int (*at)(const float pos[3]), int (*seen)(int region));
void game_cfg_default(GameCfg *c);

/* 検証用に公開 */
extern const float game_arrow_rgb[2][5][3];                                       /* 1cbb4c 道を指す時、1cbb88 目的地を指す時 */
int   game_data(GameData *d, const void *gam);
int   game_fare_time(float D, int difficulty, int elapsed);
int   game_fare_cents(float D);
void  game_limits(int n, int *cap, int *slow, int *fast);
int   game_rating(int left, int slow, int fast);
int   game_tip(int combo, int level);
int   game_rank(int total);
typedef struct { float y, v; uint32_t turn; } GMark;                       /* 待つ客の上で回る輪 (0x97CA0): 客からの高さ、上がる速さ、向き */
void  game_mark(GMark *m, int start);                                       /* start: 現れた時。それ以外は1ステップ */
uint32_t game_mark_rgb(int people, int mood);                               /* 色 (0x97C00) */
int   game_inside(const float p[3], const float (*v)[3], int n);
float game_nearest(const GameData *d, const float p[3], int *line, int *idx);
float game_route(const GameData *d, const float a[3], const float b[3]);
float game_locate(const GameData *d, const float p[3], int *line, int *idx);
int   game_arrow_target(const GameData *d, const float car[3], int line, int idx, int dest, float out[3]);
#endif
