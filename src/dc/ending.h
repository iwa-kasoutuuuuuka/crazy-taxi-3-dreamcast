/* ending.h - 試合の後の画面: 開放の通知 4 種、エンディングのスタッフ名と献辞、クレイジーXの CLEARED / FAILED / Try again?。説明: docs/ENDING.md
 * 素材は tools/dc/convert_ending.py の note0..3.pak、roll.pak、stage.pak。色表を使わないので、ほかの pak と同時に載せてよい。
 * 音は番号を返すだけ (呼ぶ側が鳴らす)。1 ステップ = 1/60 秒。描く関数は opt_draw と同じ: list = UI_OP / UI_PT / UI_TR の 3 つで呼び、送ったバイト数を返す。 */
#ifndef ENDING_H
#define ENDING_H
#include <kos.h>
#include <stddef.h>
#include <stdint.h>

enum { END_NOTE0, END_NOTE1, END_NOTE2, END_NOTE3, END_ROLL, END_STAGE, END_SETS };
int  end_load_file(int set, const char *fn);                      /* 1=成功。描画中のフレームが終わってから呼ぶ */
int  end_load_mem(int set, const void *image, size_t size);       /* 32バイト境界。読み込み後は捨ててよい */
void end_free(int set);
int  end_loaded(int set);

/* ---- 開放の通知 (0x2BEC0)。kind = 上がる前の開放段階 0..3: 地図、乗り物、ANOTHER DAY、運転手 12 人。素材は END_NOTE0 + kind */
#define END_SND_LONG 0x101005Bu                                   /* この声だけは x0101005b.str。ほかの 0x101.... は say.vox、残りは note?.snd */
typedef struct { int kind, frame, nsnd; uint32_t snd[3]; } end_note_t;      /* snd = このステップで鳴らす音 */
void end_note_init(end_note_t *n, int kind);
int  end_note_step(end_note_t *n);                                /* 1 = 終わり (声の長さで決まる。元はボタンで飛ばせない) */
int  end_note_draw(const end_note_t *n, pvr_dr_state_t *dr, int list);

/* ---- エンディング (0x250D0)。END_* のリプレイの上にスタッフ名、終わると黒い画面に献辞 */
enum { END_SHOW_ROLL, END_SHOW_THANKS, END_SHOW_OVER };           /* THANKS の間は街を描かず、背景は黒 */
enum { END_EV_VOICE = 1, END_EV_QUIET = 2, END_EV_OVER = 4 };     /* 声 show.voice (x0<番号>.str)、音を全部止める、終わり */
typedef struct { int16_t line, y; int8_t phase; float alpha; } end_line_t;
typedef struct { int city, state, frame, count, next, wait; uint32_t voice; end_line_t line[32]; } end_show_t;
void end_show_init(end_show_t *s, int city);                      /* city 0 WC 1 GO 2 SA */
int  end_show_step(end_show_t *s, int start);                     /* start = START を押した。戻り値 END_EV_* の和。frame = リプレイの時刻と同じ数え方 */
int  end_show_draw(const end_show_t *s, pvr_dr_state_t *dr, int list);

/* ---- クレイジーX。運転手の番号は progress.h と同じ (AC 0-3, SA 4-7, LV 8-11) */
typedef struct { int stage, value, rank; struct { int32_t value; uint8_t cabbie, vehicle; } top[3]; } end_clear_t;      /* rank 1..5、0 = 圏外 */
void end_clear_init(end_clear_t *c, int stage, int value, int rank);        /* prog_crazy() の後で呼ぶ。上位 3 つを記録と目標値から作る */
uint32_t end_clear_voice(const end_clear_t *c);                   /* 0 コマ目に鳴らす声 */
#define END_CLEAR_FRAMES 300                                      /* ここまで見せて次へ (0x69EC5) */
int  end_clear_draw(const end_clear_t *c, int frame, pvr_dr_state_t *dr, int list);
/* 走行中の右上: 何をすればよいか、あと何人・何本。stage = 元の番号 0..24。value = 1-A・1-B は 1/100 m、1-H は点、ほかは残り。total = 全部の数。
 * sector = 3-A の時刻 (フレーム、-1 = まだ) と目標。pins = 2-F の図: -1 = 出さない、倒れたピンのビット、strike = 1 本も残らなかった */
typedef struct { int stage, value, total, pins, strike; const int *sector, *sector_goal; } end_goal_t;
int  end_goal_draw(const end_goal_t *g, pvr_dr_state_t *dr, int list);
uint32_t end_fail_voice(int why);                                 /* 20 コマ目に鳴らす声。why = 0x69480 の番号 0..7 */
#define END_FAIL_FRAMES 180                                       /* ここで Try again? を出す */
enum { END_SAY_ASK = 0x1010098, END_SAY_YES = 0x1010099, END_SAY_NO = 0x101009A, END_SAY_OVER = 0x101006F, END_SAY_TITLE = 0x101008B, END_SAY_TITLE2 = 0x101008C };
int  end_fail_draw(pvr_dr_state_t *dr, int list);
int  end_ask_draw(int cursor, int frame, pvr_dr_state_t *dr, int list);     /* 0 YES 1 NO */
#endif
