/* tape.h - リプレイの表示 (0x54690 の帯、0x541D0 のカメラの案内)、終わりの言葉と声 (0x54BD0、0x54CC0)、走りの点 CRAZY LEVEL (0x5BA50..0x5BFA0)。説明: docs/REPLAY2.md 8
 * 素材は tools/dc/convert_tape.py の tape.pak。リプレイの間だけ VRAM に置く: 1 枚目 18 KB と、終わりの言葉 1 枚 10 KB。色表を使わない。 */
#ifndef TAPE_H
#define TAPE_H
#include <kos.h>
#include <stdint.h>
#include "game_ref.h"

/* ---- CRAZY LEVEL。記録の間、1/60 秒に 1 回 */
typedef struct { float level; int combo, kind, type, at, slow, now; int air, air_n, air_bad, drift, drift_n; float avg[3], acc[3]; unsigned hit; } level_t;
void level_start(level_t *l);
void level_step(level_t *l, const GameIn *in, const float vel[3], const float ahead[3], unsigned hit, int aboard);      /* hit = drive_info_t.hit、aboard = 乗っている人数 */

/* ---- RpyRec.user[2], user[3] の使い方。どちらも 0 = 古い記録か、最後まで走っていない */
void tape_pack(uint32_t user[4], int value, int end, int row);    /* value = CRAZY LEVEL か、クレイジーX の記録 (時間は prog_pack_time)。end = 時間切れかクリアの時刻 (ティック)、-1 = なし。row 0..2 = 3 分、5 分、10 分 */
int  tape_class(const uint32_t user[4], int stage);               /* 街 0..8、クレイジーX 0..5 (0x54BD0)。-1 = 言葉は出ない。stage -1 = 街 */

/* ---- 表示 */
typedef struct {
    int city, stage, kind, number;                                /* stage -1 = 街、0..24。kind = CXK_*。number = ファイルの番号、-1 = まだ保存していない */
    uint32_t user[4];                                             /* RpyPlay.user */
    int cls, word_t, blink, t;                                    /* word_t = 言葉が出てからのステップ数、-1 = まだ */
} tape_t;
int  tape_open(tape_t *t, const char *fn, int city, int stage, int kind, int number, const uint32_t user[4]);      /* 1 = 成功。描画中のフレームが終わってから呼ぶ */
void tape_free(void);
int  tape_loaded(void);
unsigned tape_voice(const tape_t *t);                             /* 終わりの言葉の声 */
unsigned tape_step(tape_t *t, int tick);                          /* 1 ステップごと。tick = リプレイの時刻。戻り値 = ここで言う声、0 = なし */
/* 半透明リストだけ。送ったバイト数を返す。hold = 時計が止まっている (GO の前)、over = 時間切れ、view = 選んでいるカメラ 0..5 = A B X Y R L、-1 = どれでもない */
int  tape_draw(const tape_t *t, int hold, int over, int view, pvr_dr_state_t *dr);
#endif
