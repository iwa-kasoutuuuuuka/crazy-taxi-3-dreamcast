/* ja.h - 日本語の案内文・説明・警告 (docs/SMALL.md A)。元と同じく、1文ずつの絵を貼る。素材は ja_menu.pak、ja_hud.pak、ja_card.pak (tools/dc/convert_ja.py)。
 * 元は Xbox の言語が日本語の時だけこれを使い、ほかの言語では英語にする (0x3EEFD)。ここでは本体の言語設定で決める。
 * 文は「今の英文」で引くので、呼ぶ側は英文を先に渡し、0 が返ったら英文をそのまま描けばよい。素材が無い時も 0 = 英文になる。 */
#ifndef JA_H
#define JA_H
#include <stdint.h>

enum { JA_MENU, JA_HUD, JA_CARD, JA_LOAD, JA_SETS };                       /* JA_CARD = リプレイの保存の画面 (その画面の間だけ、docs/DEST.md) */
int  ja_on(void);                                                 /* 1 = 本体の言語が日本語 */
void ja_force(int lang);                                          /* 試験用: 1 日本語、0 英語、-1 本体の設定 */
int  ja_load(int set);                                            /* 読み込み済みなら何もしない。JA_HUD と JA_CARD は日本語の時だけ読む。描画中のフレームが終わってから、リストの外で */
void ja_free(int set);

/* 絵の一部 (sx,sy,sw,sh 画素) を (x,y) へ同じ大きさで置く。半透明リストだけ。乗算済み */
typedef void (*ja_put_t)(uint32_t tcw, uint32_t tsp, float x, float y, float w, float h, float sx, float sy, float sw, float sh, uint32_t color);
typedef void (*ja_tile_t)(float x, float y);                      /* 案内の帯の1枚 (30x32) */

int  ja_help(const char *en, ja_tile_t tile, ja_put_t put);       /* 下の案内 (0x60690) */
int  ja_help_kind(int kind, ja_tile_t tile, ja_put_t put);        /* 0 上下/A 1 上下左右/A 2 上下/左右で設定 3 左右/A 8 上下左右 16 上下/B で戻る */
int  ja_text(const char *en, float x, float y, int align, uint32_t color, ja_put_t put);         /* align は UI_LEFT/CENTER/RIGHT。y は英文と同じ基準 */
int  ja_text_width(const char *en);                               /* 画素。0 = 日本語が無い (英文のまま) */
int  ja_hints(ja_put_t put);                                      /* 読み込み中の助言 2 行 (0x5E150)。英語の時も JA_LOAD の絵。0 = まだ無い */
enum { JA_W_PICKUP, JA_W_WRONG, JA_W_EXIT, JA_W_BRAKE };
int  ja_warn(int w, ja_put_t put);                                /* 走行中の警告 (0x53F90..0x541C0) */

/* リプレイの保存の画面 (replay_menu.c)。英文か英文の書式を渡すと、同じ順に % を持つ日本語が返る。無ければ英文のまま。
 * 0x80 以上の字は 1 つの絵 (0x80 = 1つ目) で、ui_panel_draw が並べる。絵は白い型なので、ほかの字と同じ色で塗れる */
const char *ja_card(const char *en);
int  ja_card_width(int ch);                                       /* 画素。0 = そんな絵は無い */
void ja_card_put(int ch, float x, float y, float scale, uint32_t color, ja_put_t put);
/* 下の1行の知らせ (viewer.c の note_text)。コントローラー、ディスク。絵はプログラムの中にあり、ディスクも VRAM も使わない。1 = buf (565、幅 stride、24行以上) に書いた */
int  ja_note(const char *en, uint16_t *buf, int stride);

/* クレイジーX の説明 (0x5F710)。id = 0..24 (1-A..1-L, 2-A..2-J, 3-A, 3-B, S-S)。見出しは絵なので英語の時も JA_MENU が要る。text = 英文を1行描く関数 */
typedef void (*ja_line_t)(float x, float y, const char *s);
void ja_brief(int id, int advice, int pad_b, ja_put_t put, ja_line_t text);
#endif
