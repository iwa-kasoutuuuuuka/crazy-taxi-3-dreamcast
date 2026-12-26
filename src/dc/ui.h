/* ui.h - 画面表示: HUD、題名、選択画面、結果。元の座標と根拠は docs/UI.md、素材は tools/dc/convert_ui.py。
 * 座標は 640x480 の画素、色は ARGB(乗算前)、1ステップ = 1/60秒、お金はセント、角度は 65536 で1周。 */
#ifndef UI_H
#define UI_H
#include <kos.h>
#include <stddef.h>
#include <stdint.h>

/* ---- 素材。pak ごとに読み込み、解放する。解放と差し替えは描画中のフレームが終わってから (pvr_wait_ready の後、リストの外) */
enum { UI_SET_HUD, UI_SET_OVER, UI_SET_MENU, UI_SET_TITLE, UI_SET_SELECT, UI_SET_RESULT, UI_SETS };
extern void *(*ui_room)(size_t n); extern void (*ui_room_free)(void *p);     /* where ui_load_file puts a file while it unpacks it, on 32 bytes: select.pak is 1.1 MB. NULL = memalign, free */
int  ui_load_file(int set, const char *fn);                       /* 1=成功。0 なら何も残らない */
int  ui_load_mem(int set, const void *image, size_t size);        /* 32バイト境界。読み込み後は捨ててよい */
void ui_free(int set);
int  ui_loaded(int set);
void ui_palette(void);                                            /* 色表を書き直す。ほかの処理が色表を壊した時だけ */

/* ---- 描画の土台。リストを開いてから ui_begin、閉じる前に ui_end */
enum { UI_OP, UI_PT, UI_TR };                                     /* PVR_LIST_OP_POLY / PT / TR に対応 */
void ui_begin(pvr_dr_state_t *dr, int list);
int  ui_end(void);                                                /* 送ったバイト数 (頂点バッファの見積もり用) */
enum { UI_LEFT, UI_CENTER, UI_RIGHT };
enum { UI_F_SMALL = 9, UI_F_BIG = 14 };                         /* HUD の素材に入っている字 (F_9, F_14) */
int  ui_text_width(int font, const char *s, float scale, float spacing);
void ui_text(int font, float x, float y, int align, float scale, float spacing, uint32_t top, uint32_t bottom, const char *s);
void ui_put(uint32_t tcw, uint32_t tsp, float x, float y, float w, float h, float sx, float sy, float sw, float sh, uint32_t c);     /* 別の素材の一部を置く (乗算済み、ja.h の ja_put_t) */
float ui_slide(int i, int right, int frame, float stop);         /* メニューの i 番目の行 (左から、右から) が入って来る時の x (0x6A800) */
float ui_pulse(int frame);                                       /* 選んだ行の帯の濃さ (0x61210) */
void ui_line(float x0, float y0, float x1, float y1, float width, uint32_t c);          /* 太さのある線。半透明リスト */
void ui_photo(int slot, int dest, float x, float y, float size);  /* 目的地の写真を縁なしで置く。hud_landmark の番号が合う時だけ */
const char *ui_dest_name(int city, int d);                        /* 目的地の名前。無ければ "" */
extern int ui_missing;                                            /* 素材が未読込で描けなかった数 (検査用) */

/* ---- HUD。半透明リストだけを使う */
enum { HUD_WARN_NONE, HUD_WARN_PICKUP, HUD_WARN_WRONGWAY, HUD_WARN_EXIT, HUD_WARN_BRAKE };          /* 1,2 は GameOut.hint と同じ */
enum { HUD_RATE_NONE = -1, HUD_RATE_BAD = -2, HUD_RATE_SLOW = 0, HUD_RATE_NORMAL, HUD_RATE_SPEEDY };  /* GameOut.rating と同じ */
enum { HUD_MSG_NONE, HUD_MSG_HERE, HUD_MSG_WE, HUD_MSG_READY, HUD_MSG_GO, HUD_MSG_TIMEUP, HUD_MSG_GAMEOVER, HUD_MSG_CLASS };                  /* CLASS は UI_SET_OVER が要る。ほかは HUD か OVER のどちらか */
typedef struct {
    int   time;                     /* 残りフレーム。999秒で頭打ち、負は0 */
    int   clock_mode;               /* 0 = 秒 (通常)、1 = 分:秒"1/100 (3/5/10分営業) */
    int   clock_run;                /* 1 = 時計が進んでいる (2bb320 == 1)。残り10秒未満の数字はその間だけ点滅する (0x51d51) */
    int   total;                    /* 合計。0..99,999,999。負 = 出さない */
    int   money, money_count; float money_t;    /* GameOut.money_state, money_count, money_timer。RANKING は 2,9,10 の時だけ出る (0x562d1) */
    int   fare_on, fare;            /* 運賃機械を出すか (状態 2,3,6..10、0x55f8f)、運賃。0..9,999,999 */
    int   ranking;                  /* 0 = 出さない、1..99 */
    int   tip, combo, tip_kind;     /* このステップに発生したチップ(0=なし)、その時のコンボ、0 すり抜け 1 ジャンプ 2 ドリフト 3 Finish -1 言葉なし */
    int   tip_level, tip_count;     /* 技の段階 (コインの色: 1 銅 2 銀 3以上 金)、乗っている人数 (コインの数。Crazy X は 0 = 言葉だけ、0x55407) */
    int   rating;                   /* このステップに出た評価。HUD_RATE_* */
    int   cust_on, cust_time;       /* 客の残り時間(フレーム)を出すか */
    int   cust_fast, cust_slow;     /* 色の境目 (Game.fast, Game.slow) */
    int   cust_near;                /* 1 = cust_x/y は客の頭、cust_hx/hy は腰を投影した点 (0x98290 の動きをする)。0 = 前の置き方 */
    float cust_hx, cust_hy;
    float cust_x, cust_y;           /* 表示の基準点 = 客か車を画面に投影した点。両方0なら (420,250) */
    int   arrow_on, arrow_yaw;      /* 矢印。カメラから見た向き = 目標の向き - カメラの向き (0 = 奥) */
    float arrow_scale;              /* 0 = 自動 (遠い時 2.8、1800 未満は 3.8 +- 1 で脈打つ)。GameOut.arrow_scale を渡せる */
    float arrow_rgb[3];             /* 0..1。3つとも0なら距離から決める */
    int   city, ndest, dest[4];     /* 0 AC 1 LV 2 SA。まだ降りていない客の行き先 0..4 件 (先頭 = 今の行き先)。乗車中と降車中も入れておく */
    int   party, board;             /* 乗った時の人数 (2 以上は小さい写真の一覧)、1 = 乗車中 (写真を出したまま) */
    float dist[4];                  /* 目的地までの距離(ワールド単位、約10で1m) */
    int   chosen, reached;          /* 1 = reached に着いた: 写真が隠れてから大きな名前を出す (0x5B92D)。街では降り始めて60ステップ (0x5a298) */
    int   hard;                     /* ビット 0 = no arrows、1 = no destination mark、両方 = EXPERT の字 (0x569c5) */
    int   dest_key;                 /* 目的地の写真をもう一度出すボタンを押している (0x5b180、元は X) */
    int   gear;                     /* 1 = D、0 = R、-1 = 出さない */
    int   speed;                    /* km/h。0以上で右下に数字を出す。元のアーケードHUDには無いので普段は -1 */
    float sun[3], sun_amb[3], sun_dif[3];     /* コインの光 (0x5c380): 光へ向かう向き (カメラの空間) と強さ */
    int   warn, msg, cls;           /* HUD_WARN_*、HUD_MSG_*、cls = GameOut.rank (0..10) */
} hud_state_t;
void hud_reset(void);                                             /* 営業開始の時 */
void hud_step(const hud_state_t *s);                              /* 1/60秒ごとに1回。出来事 (tip, rating, chosen) はここで受け取る */
void hud_message(int msg, int frame);                             /* HUD_MSG_* だけを描く。ui_begin(dr, UI_TR) の後。hud_reset() までほかの HUD には使わない */
void hud_draw(const hud_state_t *s);                              /* 描画フレームごとに1回。ui_begin(dr, UI_TR) の後 */
void hud_solid(const hud_state_t *s);                             /* 行き先の写真とコインだけ。同じコマの hud_draw() の前に、ui_begin(dr, UI_OP) の後で。呼ばなければ hud_draw() が描く */
const float (*ui_arrow_model(int *n))[4][3];                      /* 物体164: 三角形ごとに3点と向き */
uint32_t hud_arrow_color(float dist, float rgb[3]);               /* 元の距離と色の表 */
/* 目的地の写真。land_{ac,lv,sa}.bin の 目的地番号*UI_LAND_SIZE から UI_LAND_SIZE バイト (CDの3セクター)。slot 0..3 は hud_state_t.dest の並び */
#define UI_LAND_SIZE 6144
int  hud_landmark(int slot, int dest, const void *data);          /* 32バイト境界。1=成功。リストの外で呼ぶ。dest が違う写真は表示されない */

/* ---- メニュー。3つのリストすべてで menu_draw を呼ぶ */
#define UI_BTN_UP    1u
#define UI_BTN_DOWN  2u
#define UI_BTN_LEFT  4u
#define UI_BTN_RIGHT 8u
#define UI_BTN_A     16u
#define UI_BTN_B     32u
#define UI_BTN_START 64u
#define UI_BTN_X     128u
#define UI_BTN_Y     256u
#define UI_BTN_L     1024u                                      /* 引き金。menu_t.held だけに入る (元の White と Black の代わり) */
#define UI_BTN_R     2048u
#define UI_BTN_AGAIN 512u                                       /* 押し続けた方向の 2 回目から。長い一覧は端で止まる */
enum { MENU_TITLE, MENU_MODE, MENU_RULES, MENU_DRIVER, MENU_LOADING, MENU_STAGES, MENU_DEST, MENU_REPLAY, MENU_DRIVIN };      /* REPLAY = 0x6D2B0、DRIVIN = CRAZY DRIVIN' の設定 0x6F1E0 */
enum { MENU_EV_NONE, MENU_EV_START, MENU_EV_CRAZYX, MENU_EV_REPLAY, MENU_EV_OPTIONS, MENU_EV_RECORDS };   /* START 以外は行き先が未実装。画面はそのまま */
enum { MENU_SND_NONE, MENU_SND_MOVE, MENU_SND_OK, MENU_SND_CANCEL, MENU_SND_END };      /* END: 値がもう端 (0x3001E) */
typedef struct {
    int city, mode, minutes, another_day, driver, ride;                 /* 答え。city 0 AC 1 LV 2 SA、mode 0 通常ルール 1 時間制(minutes=3/5/10)、driver 0..11 (AC 0-3, SA 4-7, LV 8-11) */
    int screen, cursor, frame, all_drivers, unlock_day, sound;    /* sound = このステップで鳴らす音 */
    float car_x, car_v, name_x, name_v;
    int   leaving;                  /* 題名: デモの前に黒くなる何ステップ目か (0 = まだ、17 = 黒)。呼ぶ側が進める */
    int advice, pad_b;                                            /* クレイジーX の説明: 0 RULE、1 ADVICE (Y で切り替え)。pad_b = 操作の型 B (呼ぶ側が入れる) */
    uint32_t open, cleared; int rides;                            /* クレイジーX の選べるステージとクリアしたステージ (ビット)、乗り物 12-14 を選べる。呼ぶ側が毎ステップ入れる (progress.h の prog_open_stages など) */
    int dest, photo; uint32_t held;                               /* 街の MAP (dest.h)。呼ぶ側が毎ステップ入れる: dest = 開いていて素材もある、photo = 読み込めた写真 (DEST_PHOTO)、held = 押し続けている UI_BTN_* */
    int hold; float photo_x;
    const char *const *stages; int nstages, stage;                /* クレイジーX: 呼ぶ側が menu_init の後に名前を入れる。stage = 選んだ番号、-1 = 街 */
    const char *const *replays; int nreplays, kind;               /* リプレイの一覧。MENU_STAGES の画面を kind = 1 で使い、選ぶと stage = 番号で MENU_EV_REPLAY */
    int wait, waited;                                             /* 規則か運転手を決めた後、次へ進むまでのステップ数 (0 = 待っていない) と過ぎた数。その間ボタンは効かない */
    int talking, gesture;                                         /* talking = 案内の声が続いている (呼ぶ側が毎ステップ入れる)。gesture = 決めた運転手の身振りが始まってからのステップ数、0 = まだ */
    int hard;                                                     /* 運転手の画面で L か R を押しながら A: 1 = 矢印なし [+0xA5]、2 = 目的地の印なし [+0xA6] */
    int drivin, card;                                             /* CRAZY DRIVIN' (MENU_EV_START の時): 0 = ほかの遊び、1..5 = 出発点。card = replays の中のメモリーカードの行 (呼ぶ側が入れる)。DELETE で始めた時は drivin = -1 */
} menu_t;
void menu_open_drivin(menu_t *m, int replay);                     /* CRAZY DRIVIN' の設定から始める。replay = 1: 一つ前の画面の DELETE の行から */
void menu_open_replays(menu_t *m, int cursor);
void menu_open_stages(menu_t *m, int cursor);                     /* 題名を飛ばしてステージ選択から始める */
void stage_result_draw(const char *name, const char *line1, const char *line2, int cursor, int frame);      /* 独自の画面。UI_SET_MENU と UI_SET_RESULT。行は RETRY / STAGE SELECTION / EXIT */
void ui_panel_draw(const char *head, const char *const *row, int n, int cursor, const uint8_t *off, int frame, const char *l1, const char *l2, float part);      /* 独自の画面 (リプレイの保存)。UI_SET_MENU。off[i] = 選べない行、part = 進み具合 0..1 (負 = 出さない) */
void menu_init(menu_t *m, int unlock_day, int all_drivers);       /* unlock_day: ANOTHER DAY を出す、all_drivers: 12人から選ぶ */
int  menu_fast(const menu_t *m);                                  /* 1 = 一覧: 押し続けると 6 ステップごと (0x40220) */
int  menu_ready(const menu_t *m);                                 /* 0 = 行や車が滑っている間。元はボタンを見ない (0x3FF20) */
int  menu_step(menu_t *m, uint32_t pressed);                      /* 1/60秒ごと。pressed = 今押された UI_BTN_*。戻り値 MENU_EV_* */
void menu_draw(const menu_t *m);
int  menu_person(const menu_t *m);                                /* 見せる運転手 (画面の並び 0..11 = dNN.pak)、-1 = いない。規則を決めた後の待ちの間は、次の画面の最初の 1 人 */
int  menu_sets(int screen);                                       /* その画面に必要な素材のビット (1 << UI_SET_*) */

/* ---- 結果。UI_SET_MENU と UI_SET_RESULT。3つのリストすべてで呼ぶ */
typedef struct { int total, customers, cls, ranking, driver, timed, frame, state, t, count, wait, stopped, nsnd, heard; uint32_t snd[4]; } result_t;   /* cls 0..10 (GameOut.rank)、ranking 0 = 圏外、timed = WORK FOR n MINUTES。frame から後ろは result_step() が使う */
int  result_step(result_t *r, int button, int talking);           /* 1/60秒ごと。button = A か START が今押された。talking = 案内の声が続いている (音がなければいつも 0)。1 = 終わり。snd[0..nsnd-1] = この1ステップの音 */
enum { RES_SPIN = 1, RES_STILL, RES_HUSH, RES_READY = 0x2000000 };        /* 数字の回る音の始めと終わり、声を止める、次の声を用意する (番号の上位を 2 にしたもの)。ほかは原作の番号 */
void result_draw(const result_t *r);
#endif
