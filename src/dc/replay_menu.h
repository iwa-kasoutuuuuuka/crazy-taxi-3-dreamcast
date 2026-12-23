/* replay_menu.h - リプレイの保存、一覧、再生、削除の画面。説明: docs/REPLAY2.md
 * 素材は UI_SET_MENU だけ。1ステップ = 1/60秒。カードの読み書きは待たない。 */
#ifndef REPLAY_MENU_H
#define REPLAY_MENU_H
#include <stddef.h>
#include <stdint.h>
#include "replay_ref.h"
enum { RM_NONE, RM_EXIT, RM_PLAY };                               /* PLAY = rmFile() にファイルがある */
void rmInit(const RpyRec *last);                                  /* last = 直前のプレイ(rpyRecEnd 済み)。NULL = なし。画面を閉じるまで中身を変えない */
int  rmStep(uint32_t pressed, int *sound);                        /* pressed = UI_BTN_*、sound = MENU_SND_*。prog_step() と同じステップで呼ぶ */
uint32_t rmVoice(void);                                           /* 案内の声。0 = なし。読むと消える */
int  rmFast(void);                                                /* 1 = 一覧: 押し続けると 6 ステップごと (menu_fast と同じ) */
void rmDraw(void);                                                /* 3つのリストすべてで、ui_begin と ui_end の間 */
int  rmQuit(void);                                                /* 途中でやめる(ソフトリセット)。0 = カードの仕事がまだ記録を読んでいる。1 になるまで毎フレーム呼ぶ */
uint32_t rmTest(int frame);                                       /* 自己試験で押すボタン。frame は画面を開いてからの数 */
int  rmNumber(void);                                               /* その番号 0..999 (CT3RPY.nnn)、-1 = 不明 */
void *rmFile(const void **rpy, size_t *len);                      /* 戻り値を free する。rpy は rpyOpen で開ける事を確かめてある */
#endif
