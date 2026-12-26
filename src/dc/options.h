/* options.h - OPTIONS、SOUND、CONTROLLER SETTING、RECORDS、SAVE & LOAD の画面。説明: docs/OPTIONS.md
 * 素材は build/data/ui2/opt.pak だけ (tools/dc/convert_ui2.py)。ui.c の素材は要らないので、開く前に UI_SET_MENU を解放してよい。
 * 記録と設定は progress.h の物を直接読み書きする。1 ステップ = 1/60 秒、ボタンは UI_BTN_*、音は MENU_SND_* (ui.h)。 */
#ifndef OPTIONS_H
#define OPTIONS_H
#include <kos.h>
#include <stddef.h>
#include "ui.h"
#include "progress.h"

int  opt_load_file(const char *fn);                               /* 1=成功。描画中のフレームが終わってから呼ぶ */
int  opt_load_mem(const void *image, size_t size);                /* 32バイト境界。読み込み後は捨ててよい */
void opt_free(void);                                              /* 色表は組 42..47 だけを使う。ほかの pak とは重ならない */
int  opt_loaded(void);

enum { OPT_OPTIONS, OPT_SOUND, OPT_CONTROL, OPT_RECORDS, OPT_SAVE };
enum { OPT_EV_NONE, OPT_EV_EXIT, OPT_EV_APPLY };                  /* EXIT = メニューへ戻る。APPLY = 設定が変わった: 音量をその場で合わせる */
typedef struct {
    int screen, cursor, frame, sound;                             /* sound = このステップで鳴らす音 MENU_SND_* */
    int first, rule, stage;                                       /* 最初に開いた画面、記録画面で見ている遊び方とステージ (偶数) */
    int slot, ask, yes, cards;                                    /* SAVE & LOAD: 選んだスロット、確認の種類 (0 なし 1 上書き 2 読込)、はい、見えているカード */
    int changed;                                                  /* OPTIONS を開いてから設定が変わった */
    SaveOpt undo;                                                 /* B で戻す値 */
    int loads; SaveOpt kept;                                      /* prog_diag()->loads と、その時の prog_opt_kept()。画面を開いている間に、後から見えたカードを読んだら、戻す値も新しくする */
} options_t;
void opt_init(options_t *o, int screen);                          /* OPT_OPTIONS / OPT_RECORDS / OPT_SAVE */
int  opt_step(options_t *o, uint32_t pressed);                    /* prog_step() と同じステップで呼ぶ。戻り値 OPT_EV_* */
int  opt_draw(const options_t *o, pvr_dr_state_t *dr, int list);  /* list = UI_OP / UI_PT / UI_TR。3つのリストすべてで呼ぶ。送ったバイト数を返す */
void opt_notice_draw(void);                                       /* prog_notice() の文を画面の下に出す。UI_SET_MENU がある時に ui_begin(dr, UI_TR) と ui_end の間で */
#endif
