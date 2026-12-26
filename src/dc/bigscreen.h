#ifndef BIGSCREEN_H
#define BIGSCREEN_H
/* The big screens in the streets of LV and SA (docs/MISC.md chapter C).  The film (scr_lv.ctm, scr_sa.ctm, 128x128, 15 pictures/s, 10 s, no sound)
   is read once while the city is loading and stays in main memory (about 0.5 MB): nothing is read while driving, no thread, no further VRAM.
   It is played into the texture of the city pack that all screens of a city share, in place, and only while one of them can be seen. */
#include <stddef.h>
#include <stdint.h>
/* After the textures of the city are in VRAM and before the first chunk is fixed (cd_fix_chunk).  *tcw: word of the pack's texture table, changed
   to the film's format on success.  vram, bytes: the memory of that texture.  0 = nothing changed, the screens show the still picture of the pack */
int  bigscreen_open(const char *path, int city, uint32_t *tcw, void *vram, uint32_t bytes);
/* bigscreen_open reads only the first BIGSCREEN_FIRST bytes: the first picture stands still until the rest is there. more(1), the disc thread while driving: reads 64 KB of it;
   returns 0 when there was nothing to do. more(0): is there anything to do?  Not while bigscreen_close runs */
#define BIGSCREEN_FIRST (64 * 1024)
int  bigscreen_more(int go);
void bigscreen_close(void);                                 /* before the texture is given back */
/* once per frame: steps = 1/60 s since the last call (0 = pause); decodes one picture at most */
void bigscreen_frame(const float eye[3], const float fwd[3], int steps);
/* between pvr_dr_finish() and pvr_scene_finish(): then no picture that is being rendered can start using half a texture.  Never waits: a picture with a new table has to stay
   while the graphics chip draws, then bigscreen_late() is 1 and it is called again before the next picture is begun, while nothing is drawn */
void bigscreen_upload(void);
int  bigscreen_late(void);
extern void *(*bigscreen_room)(size_t n); extern void (*bigscreen_free)(void *p);       /* where the film lies, on 32 bytes. NULL = memalign, free */
#define BIGSCREEN_BYTES 6144                                /* VRAM needed: table 256 * 8, indices 64 * 64 */
int  bigscreen_source(int city);                            /* source_index of the texture in the pack (entry of the original .art), -1 = the city has none */
typedef struct { uint32_t pictures, loads, waits, dec_us, dec_max, load_us, load_max, ram; } bigscreen_stat;
extern bigscreen_stat bigscreen_st;
#endif
