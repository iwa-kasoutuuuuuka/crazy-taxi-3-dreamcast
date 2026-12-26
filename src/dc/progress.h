/* progress.h - 進み具合: 設定、記録と順位、開放、起動時の読込と自動保存。説明: docs/OPTIONS.md
 * VMU の読み書きは専用のスレッドが行う。ここの関数は待たない (prog_stop だけ例外)。全部メインスレッドから呼ぶこと。
 * 運転手の番号は menu_t.driver と同じ (AC 0-3, SA 4-7, LV 8-11)。乗り物 0 車 1 自転車 2 ベビーカー 3 馬車。 */
#ifndef PROGRESS_H
#define PROGRESS_H
#include <stdint.h>
#include "save_ref.h"
#include "game_ref.h"

/* ---- 起動と保存 */
enum { PROG_SLOTS = 8 };                                          /* 0..7 = A1 A2 B1 .. D2 */
typedef enum {
    PROG_LOADING,                                                 /* 起動時の読込中。設定は既定値 */
    PROG_OK,                                                      /* slot に自動保存する */
    PROG_NOCARD,                                                  /* メモリーカードがない。保存なしで続ける。見えるようになったら自動で読む */
    PROG_REMOVED,                                                 /* 使っていたカードが抜かれた。同じ内容のカードが戻れば自動で続ける */
    PROG_FULL,                                                    /* 空きが足りない (はじめは 8 ブロック要る)。次の変更か、リプレイを消した後にもう一度試す */
    PROG_BROKEN,                                                  /* セーブが壊れている。確認なしには上書きしない */
    PROG_NEWER,                                                   /* 新しい版のセーブ。上書きしない */
    PROG_OTHER,                                                   /* 別の内容のセーブが入ったカードに替わった。確認なしには上書きしない */
    PROG_IO                                                       /* 読み書きに失敗した。間をあけて試し続ける */
} ProgState;
enum { PROG_EV_LOADED = 1, PROG_EV_SAVED = 2, PROG_EV_FAILED = 4, PROG_EV_SCANNED = 8 };   /* LOADED の時は音量などを設定し直す */
int  prog_start(void);                                            /* 既定値にして、スレッドを作り、全スロットからの読込を始める。1=成功 (0 でも保存なしで遊べる) */
int  prog_step(void);                                             /* 1/60秒ごと。戻り値 PROG_EV_* の和 */
void prog_stop(void);                                             /* 書込が終わるのを待ってスレッドを終える。本体のメニューへ戻る前に */
const SaveData *prog_data(void);
SaveOpt *prog_opt(void);                                          /* 書き換えたら、決まった所で prog_touch()。それまでの値は保存しない */
const SaveOpt *prog_opt_kept(void);                               /* 決まっている設定。画面で回している途中の値は入らない */
void prog_touch(void);                                            /* 設定が決まったので保存してほしい。変わった項目は、後から読んだカードの値より優先する */
void prog_hold(int on);                                           /* 1 の間は自動保存を始めない (始まった物は続く) */
ProgState prog_state(void);
int  prog_slot(void);                                             /* 使用中のスロット。-1 = なし */
int  prog_busy(void);                                             /* 0 なし、1 読込中、2 書込中 (カードを抜かないよう表示する) */
int  prog_saving(void);                                           /* 1 = 「抜かないで」の文を出す間: 書込中、手で頼まれた書込の前、書いた後の少しの間 */
int  prog_dirty(void);                                            /* 保存していない変更がある */
int  prog_call(void (*fn)(void *arg), void *arg);                 /* カードを触る別の仕事(リプレイ)を同じスレッドで1つ実行する。1 = 受け付けた。その間、自動保存は待つ */
const uint16_t *prog_icon(const uint8_t **icon);                  /* カードの絵: 色表16個と、4bpp 512バイト */
const char *prog_slot_name(int slot);                             /* "A1" など */
const char *prog_notice(void);                                    /* 画面に出す文。NULL = なし。知らせは、呼ばれている (= 画面に出ている) 間だけ時間が減る */
/* 電源を入れてからの様子。SAVE & LOAD の画面の下の1行 */
typedef struct { unsigned bad_read, bad_write, stuck; } ProgIo;                           /* card_io.c、実機だけ: 失敗したブロックの読み取り (やり直しで直った分も)、書き込み、列に残った命令を外した回数 */
typedef struct { int looks, load, store, loads, saves, fails; } ProgDiag;                 /* カードを探した回数、最後の読込と保存の結果 (SaveVmu、-1 = まだ)、成功した読込と保存、失敗した保存 */
const ProgDiag *prog_diag(void);
const char *prog_diag_text(void);

/* ---- SAVE & LOAD 画面用 */
typedef struct { int known, present, free_blocks; SaveVmu st; int same; } ProgSlot;     /* known=0 は調べている最中。same = 使用中のセーブと同じ中身 */
int  prog_card(int slot);                                         /* 今カードが見えるか */
void prog_scan(int slot);                                         /* 調べ始める。終わると PROG_EV_SCANNED */
const ProgSlot *prog_slot_info(int slot);
int  prog_save(int slot, int overwrite);                          /* 手動保存を頼む。overwrite=0 なら別の内容や壊れたセーブの上には書かない。0 = 手がふさがっている */
int  prog_load(int slot);                                         /* 手動読込を頼む。今の設定と記録は捨てる。成功すると PROG_EV_LOADED */

/* ---- 記録。街の rule は SAVE_NORMAL.. SAVE_ANOTHER。時間は 1/60 秒、距離は 1/100 m、1-H は回数 */
typedef struct {
    int pos;                                                      /* 自分の記録の中の位置。街 0..9、クレイジーX 0..4。-1 = 入らない */
    int rank;                                                     /* 元の順位表での順位。街 1..10 (0x7CC98)、クレイジーX 1..5 (0x7C580、見えない目標値も数える)。0 = 圏外 */
    int top100;                                                   /* 上位 100 での順位 1..99 (99 はそれより下も含む)。時間制とクレイジーX は 0 */
    int cls;                                                      /* 級 0..10 (game_rank)。クレイジーX は -1 */
    int first_clear;                                              /* クレイジーX: 初めてクリアした */
    int level_old, level_new;                                     /* 開放段階。増えたら知らせる */
} ProgResult;
void prog_arcade(int city, int rule, int cents, int driver, int vehicle, ProgResult *r);
void prog_crazy(int stage, int value, int driver, int vehicle, ProgResult *r);           /* クリアした時だけ呼ぶ */
int  prog_top100(int city, int another_day, int cents);           /* 走行中の HUD の順位 (hud_state_t.ranking) */
int  prog_crazy_rank(int stage, int pos);                         /* 記録画面に出す順位 */
int32_t prog_pack_time(int frames);                               /* 0x695E0: 分秒 1/100 の10進詰め (1分23秒45 = 12345) */
int  prog_rule(int minutes, int another_day);                     /* menu_t の答え -> SAVE_* */
int32_t prog_date(void);                                          /* YYYYMMDD。時計が 2000..2127 年でなければ 0 */

/* ---- 開放。設定 SaveOpt.locks (OPTIONS の STAGES & CABS): 0 全ステージと乗り物 12-14 を始めから選べる、1 元の条件 (docs/MODES.md)。
 * 記録と段階 (prog_level) はどちらでも同じに進み、切り替えても変わらない。CT3_UNLOCK_ALL はセーブが無い時の値: 1 (既定) なら locks = 0 */
#ifndef CT3_UNLOCK_ALL
#define CT3_UNLOCK_ALL 1
#endif
uint32_t prog_open_stages(void);                                  /* 選べるステージ。ビット 0..24。locks に従う */
uint32_t prog_cleared_stages(void);
int  prog_free_rides(void);                                       /* 乗り物 12-14 を選べる。locks に従う */
int  prog_dest_map(void);                                         /* 街の規則の画面に MAP (目的地の一覧) を出す。段階 1。locks に従う */
int  prog_level(void);                                            /* 0..4 */
int  prog_unlock_dest_list(void);                                 /* 段階 1 */
int  prog_unlock_vehicles(void);                                  /* 段階 2 */
int  prog_unlock_day(void);                                       /* 段階 3: menu_init の unlock_day */
int  prog_unlock_drivers(void);                                   /* 段階 4: menu_init の all_drivers */
int  prog_stage_open(int stage);
int  prog_stage_cleared(int stage);
void prog_unlock_all(void);                                       /* 元の隠しコマンド (0x604A0): 全ステージに運転手 13 の記録を書く */

/* ---- 設定 -> 規則と音 */
#define PROG_MAX_TIME 8
#define PROG_MAX_DIFF 8
void prog_game_cfg(GameCfg *c, int another_day, int driver);
int  prog_start_time(int rule);                                   /* 制限時間 (フレーム)。通常は設定 70..30 秒、時間制は 3/5/10 分 */
void prog_traffic(int arcade, int out[4]);                        /* 0x86340 の 4 値 (間隔の短縮の初め、上限、段を上げる周期、もう 1 つ)。arcade=0 は常に段 3 */
int  prog_bgm(int city, uint32_t rnd);                            /* 0 THE OFFSPRING 1 SILVER BULLIT 2 BAD RELIGION。SHUFFLE なら rnd で選ぶ */
enum { PROG_VOL_MUSIC, PROG_VOL_SE, PROG_VOL_VOICE };
int  prog_volume(int kind);                                       /* 0..255 (0x81C80: 255 * 値 / 8) */
typedef struct { int accel, brake, gear_d, gear_r, hop; } ProgPad;
void prog_pad(int rtrig, int ltrig, int a, int b, int y, ProgPad *p);     /* ボタン配置 A / B。引き金 0..255 */
#endif
