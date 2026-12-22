/* dest.h - 街の MAP の画面: 目的地の一覧、地図、写真 (元の画面 8、0x71330)。説明: docs/DEST.md
 * 素材は tools/dc/convert_dest.py の dest.pak (メニューの間だけ、VRAM 90 KB、色表は使わない) と、HUD と同じ land_*.bin。
 * 描く関数は ui_begin と ui_end の間で呼ぶ (半透明リストだけに出る)。 */
#ifndef DEST_H
#define DEST_H
#include <stddef.h>

int  dest_load_file(const char *fn);                              /* 1=成功。描画中のフレームが終わってから呼ぶ。読み込み済みなら何もしない */
int  dest_load_mem(const void *image, size_t size);               /* 32バイト境界。読み込み後は捨ててよい */
void dest_free(void);
int  dest_loaded(void);
int  dest_count(int city);                                        /* 35 / 40 / 35 */
int  dest_number(int city, int row);                              /* 一覧の行 -> 目的地の番号 (land_*.bin と ui_data.h の並び) */
#define DEST_PHOTO(city, d) (((city) + 1) * 100 + (d))            /* hud_landmark と ui_photo に渡す番号。HUD の番号 (0..39) と重ならない */
void dest_draw(int city, int row, int blink, float photo_x);      /* 背景と下の案内以外の全部。blink = 0..60。写真は読み込めた時だけ出る */
#endif
