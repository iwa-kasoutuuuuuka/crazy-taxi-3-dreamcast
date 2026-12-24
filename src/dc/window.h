/* window.h - 一時停止の窓 (0x738E0) とクレイジーXの地図 (0x6C7D0)。説明: docs/ENDING.md
 * 素材は tools/dc/convert_window.py の pause.pak (起動時に読んで持ち続ける、VRAM 10 KB) と map.pak (メニューの間だけ、36 KB)、convert_cabbie.py の cabbie.pak (地図を開いた時から、126 KB)。色表を使わない。
 * 描く関数は半透明リストだけを使い、送ったバイト数を返す。押されたボタンは UI_BTN_*。 */
#ifndef WINDOW_H
#define WINDOW_H
#include <kos.h>
#include <stddef.h>
#include <stdint.h>

enum { WIN_PAUSE, WIN_MAP, WIN_CABBIE, WIN_SETS };
int  win_load_file(int set, const char *fn);                      /* 1=成功。描画中のフレームが終わってから呼ぶ。読み込み済みなら何もしない */
int  win_load_mem(int set, const void *image, size_t size);       /* 32バイト境界。読み込み後は捨ててよい */
void win_free(int set);
int  win_loaded(int set);

/* ---- 一時停止。走行中は EXIT RETRY MENU VIBRATION、リプレイは EXIT / RESTART REPLAY / SAVE / MENU */
enum { PAUSE_STAY, PAUSE_EXIT, PAUSE_RETRY, PAUSE_MENU, PAUSE_AGAIN, PAUSE_SAVE, PAUSE_VIBRATION };       /* AGAIN = リプレイを初めから。VIBRATION = p->vibration が変わった */
typedef struct { int replay, can_save, vibration, cursor, ask, no, blink, sound; } pause_t;     /* replay 2 = CRAZY DRIVIN' の終わりの窓 (0x73AF0): SAVE、AGAIN、MENU だけを返す。ask 1..4 = 確認の窓、sound = 鳴らす音の番号 (0 = なし) */
void pause_init(pause_t *p, int replay, int can_save, int vibration);       /* can_save = 0: SAVE は灰色で、選べない */
int  pause_step(pause_t *p, uint32_t pressed, int frames);        /* 描画1回ごと。frames = 進んだ 1/60 秒の数。戻り値 PAUSE_* */
int  pause_draw(const pause_t *p, pvr_dr_state_t *dr);

int  loading_draw(pvr_dr_state_t *dr);                            /* NOW LOADING の文字 (0x5E2A0)。読み込み中の動画 (0x243A0) と一緒に出す */
extern int press_steps;                                          /* 0x215598: PRESS START を出す所(題名、街の動画、デモ)で進めるステップ数。0 に戻るのは題名の始め (0x1175C) と街の動画の始め (0x1164D) だけ */
int  press_draw(int step, pvr_dr_state_t *dr);                /* PRESS START。半透明リスト。step = press_steps */
int  replay_draw(pvr_dr_state_t *dr);                             /* 右上の REPLAY。HUD の素材を載せないデモ用 (viewer.c の replay_text と同じ形) */

/* ---- 地図。番号はどれもステージ 0..24 (1-A..1-L 2-A..2-J 3-A 3-B S-S)、25 = EXIT、26 = CABBIE、27 = CAB (乗り物の行。MAP_RIDES がある時だけ)。open / cleared はステージ番号のビット */
#define MAP_EXIT 25
enum { MAP_CABBIE = MAP_EXIT + 1, MAP_CAB, MAP_PLACES };
#define MAP_RIDES (1u << 31)                                      /* map_move の open に足す: 乗り物を選べる */
int  map_move(int stage, uint32_t pressed, uint32_t open);        /* 上下左右の行き先。元と同じ表 (0x19DC00)。開いていない丸は飛ばす。行の値を左右で変えるのは呼ぶ側 */
int  map_draw(int stage, uint32_t open, uint32_t cleared, int brief, float *z, pvr_dr_state_t *dr);        /* brief = 1: RULE / ADVICE の窓の枠も描く (文は呼ぶ側)。z = 描き始める奥行き、終わりの値が返る */
int  cabbie_draw(int cab, int steps, float *z, pvr_dr_state_t *dr);       /* 免許証 (0x60110) と経歴 (0x60220)。cab = 街の順 (AC LV SA) の運転手 0..11、steps = 選んでからのステップ数 (右から滑り込む) */
#endif
