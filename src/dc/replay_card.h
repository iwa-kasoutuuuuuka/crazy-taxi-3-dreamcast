/* replay_card.h - リプレイをメモリーカードに置く。説明: docs/REPLAY2.md
 * カードを触るのは progress.c のスレッドだけ(prog_call)。ここの関数は全部メインスレッドから呼び、待たない。
 * 書き方: 空きブロックへ中身 → 読んで確かめる → FAT → 目次。FAT を書くまでは、抜いても止めてもカードの中身は前のまま。
 * CT3_SAVE.A/B の分(8ブロックのうち、まだ無い分)は必ず空けておく。 */
#ifndef REPLAY_CARD_H
#define REPLAY_CARD_H
#include <stddef.h>
#include <stdint.h>
#include "replay_ref.h"

#define RC_ITEMS 10                                               /* 1枚のカードで一覧に出す数 */
#define RC_HDR 640                                                /* VMU の見出し128 + 絵512。続けて .rpy */
typedef enum {
    RC_OK, RC_NOCARD, RC_REMOVED, RC_FORMAT,                      /* カードなし、途中で抜かれた、初期化されていない */
    RC_IO, RC_FULL, RC_CHANGED,                                   /* 読み書きの失敗、空き(か目次)が足りない、別のカードに替わった */
    RC_GONE, RC_BROKEN, RC_NEWER, RC_CANCEL, RC_MEM               /* ファイルが無い、壊れている、新しい版、止めた、メモリ不足 */
} RcErr;
typedef struct {
    char name[13]; RcErr err;                                     /* RC_OK、RC_BROKEN、RC_NEWER */
    int blocks, ticks, city, car, rider, stage, night, score; uint32_t date;     /* stage -1 = 街。date YYYYMMDD、0 = 不明 */
} RcItem;
typedef struct { RcErr err; int free_blocks, room, count, more; RcItem item[RC_ITEMS]; } RcList;      /* room = リプレイに使ってよいブロック数。more = 一覧に入らなかった数 */

/* RpyRec.user の使い方 */
uint32_t rcPack(int car, int rider, int stage, int night);        /* user[0]。user[1] は日付。rider = 運転手 0..11(car が 12..14 の時に要る) */
void rcUnpack(const uint32_t user[4], int *car, int *rider, int *stage, int *night, uint32_t *date);

int  rcCard(int slot);                                            /* 今カードが見えるか。0..7 = A1 A2 B1 .. D2 */
int  rcBlocks(size_t rpy);                                        /* .rpy の長さ -> ブロック数 */
size_t rcBytes(int blocks);                                       /* ブロック数 -> 入る .rpy の長さ */
/* 頼む。0 = 手がふさがっている(自動保存など)ので、次のフレームにもう一度 */
int  rcList(int slot);                                            /* 終わったら rcResult() */
int  rcSave(int slot, const RpyRec *r);                           /* r の中身の領域は、終わるまで変えない(記録を始めない) */
int  rcLoad(int slot, const char *name);                          /* 終わったら rcTake() */
int  rcDelete(int slot, const char *name);
int  rcStep(void);                                                /* 1フレームに1回。1 = 終わった(1回だけ) */
int  rcBusy(void);
void rcCancel(void);                                              /* 読み書きを止める。書込は FAT の前だけ止まる(それより後は最後まで書く) */
RcErr rcError(void);                                              /* 終わった仕事の結果 */
int  rcPercent(void);
const RcList *rcResult(void);
void *rcTake(const void **rpy, size_t *len);                      /* 読んだファイル。戻り値を free する。rpyOpen(rpy, len) は呼ぶ側 */
#endif
