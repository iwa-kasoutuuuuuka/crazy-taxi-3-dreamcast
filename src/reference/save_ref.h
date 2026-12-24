/* セーブデータ (設定と記録) の読み書き。説明: docs/MODES.md 「セーブ」
   メモリ確保なし、整数のみ、エンディアン非依存。VMU への入出力は src/dc/save.c。
   元の C_TAXI03.SYS (6668B) と形式の互換はない。クレイジーXの開放状態は元と同じく記録から計算し、保存しない。
   単位: お金はセント、時間は 1/60 秒、距離は 1/100 単位。日付は YYYYMMDD (0 = 不明)。 */
#ifndef SAVE_REF_H
#define SAVE_REF_H
#include <stddef.h>
#include <stdint.h>

enum { SAVE_CITIES = 3, SAVE_RULES = 5, SAVE_STAGES = 25, SAVE_PLACES = 10, SAVE_RANKS = 5 };      /* 街は 10 位まで、クレイジーXは 5 位まで (元の表は 8 件だが、判定も画面も 5 位まで: 0x7C580) */
enum { SAVE_NORMAL, SAVE_WORK3, SAVE_WORK5, SAVE_WORK10, SAVE_ANOTHER };          /* arcade[都市][ここ] */
enum { SAVE_EMPTY = 12, SAVE_CHEAT = 13 };                                        /* cabbie の特別な値。13 は隠しコマンドによる開放 */

typedef struct { int32_t value, date; uint8_t cabbie, vehicle; } SaveRec;         /* cabbie 0..11、vehicle 0 車 1 自転車 2 ベビーカー 3 馬車 */
typedef struct {
    uint8_t time_setting, time_difficulty, traffic_difficulty;                    /* 0..8 */
    uint8_t bgm[SAVE_CITIES];                                                     /* 0..3 */
    uint8_t vol_music, vol_se, vol_voice;                                         /* 0..8 */
    uint8_t pad_layout, vibration;                                                /* 0..255 は移植側の配置番号、0/1 */
    uint8_t locks;                                                                /* 移植だけ: 0 始めから全部選べる、1 元の開放の条件。前は予備だったバイトなので、古いセーブは 0 と読める */
    uint8_t spare[4];                                                             /* 予備。0。この版が知らない値も、読んだまま書き戻す (後の版の設定を消さない) */
} SaveOpt;
typedef struct {
    uint32_t serial;                                                              /* 書くたびに +1。2 ファイルの新しい方を選ぶ */
    SaveOpt opt;
    SaveRec arcade[SAVE_CITIES][SAVE_RULES][SAVE_PLACES];
    SaveRec crazy[SAVE_STAGES][SAVE_RANKS];
} SaveData;

#define SAVE_VER    2                                                             /* 1 = 街が 5 位まで (console-test-1〜9)。読めるが、書くのは 2 だけ。1 までのプログラムは 2 を「新しい版」として断る */
#define SAVE_HEAD   16                                                            /* "CT3S" 版u16 全長u16 serial u32 CRC32 u32 */
#define SAVE_V1     (SAVE_HEAD + 16 + 3 * 5 * 5 * 7 + 25 * 5 * 6)                 /* 版 1 の長さ、1307B */
/* 版 2 は記録をビットで詰めるので、長さは中身で変わる。VMU の見出しと絵 1 枚 (640B) を足して、1408B までなら 4 ブロック。
   全部の表が埋まっても普通の値なら収まる (docs/MODES.md)。どんな値でも SAVE_MAX = 5 ブロックに収まる */
#define SAVE_VMU    640
#define SAVE_MAX    (5 * 512 - SAVE_VMU)
#define SAVE_BLOCKS(n) ((n) <= 4 * 512 - SAVE_VMU ? 4 : 5)                        /* 長さ n の 1 ファイルのブロック数。短くても 4: 後で記録が増えた時に場所が無い、とならないように */

typedef enum {
    SAVE_OK, SAVE_SHORT, SAVE_MAGIC,
    SAVE_NEWER,                                                                   /* 新しい版のデータ。上書きしないこと */
    SAVE_LENGTH, SAVE_CRC, SAVE_RANGE
} SaveErr;

void    save_default(SaveData *d);
size_t  save_encode(const SaveData *d, uint8_t *buf, size_t cap);                 /* 書いた長さ。値が範囲外か cap 不足なら 0 */
SaveErr save_decode(SaveData *d, const uint8_t *buf, size_t len);                 /* 失敗時は d を変えない。len は後ろの詰め物を含んでよい */
/* 2 つのファイルから使う方を選ぶ。0/1 = d に読んだ方、-1 = 両方だめ (d は初期値)。
   a / b は NULL 可。ea / eb に個別の結果 (NULL のファイルは SAVE_SHORT)。 */
int     save_pick(SaveData *d, const uint8_t *a, size_t alen, const uint8_t *b, size_t blen, SaveErr *ea, SaveErr *eb);

int     save_lower_better(int stage);                                             /* 1 = 小さいほど上位 (時間を競うステージ) */
/* n 件の表 (SAVE_PLACES か SAVE_RANKS) の順位 0..n-1 に入れてその順位を返す。入らなければ -1。同点は先の記録が上 (0x7C890、0x7CA20) */
int     save_insert(SaveRec *table, int n, const SaveRec *r, int lower_better);
int     save_cleared(const SaveData *d, int stage);
int     save_open(const SaveData *d, int stage);                                  /* 選べるステージか */
/* 開放段階 0..4: 1 目的地一覧、2 特別な乗り物、3 ANOTHER DAY、4 都市を問わず全運転手 */
int     save_level(const SaveData *d);

/* ---- Dreamcast (src/dc/save.c)。port 0..3、unit 1..2。1 秒前後止まりうるので描画と音楽の流し込みとは別の場面で呼ぶこと ---- */
typedef enum {
    SV_OK, SV_NOCARD,
    SV_NONE,                                                                      /* セーブがまだない。d は初期値 */
    SV_BROKEN,                                                                    /* ファイルはあるが両方壊れている。d は初期値 */
    SV_NEWER,                                                                     /* 新しい版がある。書き込みは拒否する */
    SV_FULL,                                                                      /* 空きが足りない。1 回目に 4、2 回目にさらに 4 ブロック使う (まれに 5)。前のセーブには触っていない */
    SV_IO,
    SV_CHANGED } SaveVmu;                                                         /* 書く直前の確認が断った: 調べた後でカードが替わった。何も書いていない */
SaveVmu save_vmu_load(int port, int unit, SaveData *d);
/* 書く直前、最後に読み直した中身 (st が SV_OK の時だけ old が有効) を見て 0 を返すと書かずに SV_CHANGED。NULL = 確認なし */
extern int (*save_vmu_check)(SaveVmu st, const SaveData *old);
/* 古い方か壊れた方のファイルに書いて読み直す。成功すると d->serial が進む。icon は 32x32 4bpp、pal は ARGB4444 */
SaveVmu save_vmu_store(int port, int unit, SaveData *d, const uint16_t pal[16], const uint8_t icon[512]);
#endif
