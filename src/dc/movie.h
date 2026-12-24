/* Full-screen movies and in-game screens for the Dreamcast port. Files (.ctm) come from tools/dc/convert_movie.py; docs/MOVIE.md.
   The picture is a VQ texture: the CPU only copies table numbers, the PowerVR does the rest. Sound goes through audio.c. */
#ifndef CT3_MOVIE_H
#define CT3_MOVIE_H
#include <stdint.h>
#include <stddef.h>
#include <kos.h>

typedef struct movie movie_t;

/* ---- the simple way: plays one file and returns. Makes its own scenes and its own reading thread.
   Before the call: pvr_init and (for sound) aud_init done, no scene open, nothing else reading the disc, music stopped. */
enum { MOVIE_END = 0, MOVIE_SKIPPED = 1, MOVIE_FAILED = -1 };
typedef struct {
    uint32_t skip;              /* CONT_* buttons that stop the movie, 0 = cannot be stopped */
    int vol;                    /* sound 0..255 */
    float x, y, w, h;           /* place on the screen, w = 0: 0,0,640,480 as in the original */
    void (*tick)(void);         /* called once per frame (watchdog), may be NULL */
    int frames;                 /* stop after this many pictures, 0 = play all (the demo cuts two of its movies: docs/MOVIE.md) */
    int cue; void (*on_cue)(void);      /* called once when that picture is reached, NULL = nothing */
    void *(*take)(size_t n); void (*give)(void *p);     /* where the data that is read ahead goes, on 32 bytes: asked for less and less, down to 256 KB. NULL = memalign, all of it */
    void (*share)(int on);      /* 1: enough is read ahead, others may have the drive; 0: this film needs it. NULL = it reads whenever there is room */
    void (*over)(int step);     /* drawn over the picture, inside the translucent list; step = 1/60 s since the film began. NULL = nothing */
} movie_opts;
int movie_play(const char *path, const movie_opts *o);
/* From tick: 1 = the picture and the sound of movie_play stand still, 0 = they go on from there (the lid was open: nothing of it is left out). After more than
   12 s the rest is silent, the sound chip cannot begin in the middle (audio.c, pump) */
void movie_pause(int on);

/* ---- the parts, for a game loop of its own */
movie_t *movie_open(const char *path, int vol);         /* reads the header and the sound; NULL = missing, damaged or no memory */
movie_t *movie_open_mem(const void *data, uint32_t len);/* whole file in RAM (32-byte aligned, stays the caller's), no sound, repeats forever */
int  movie_fill(movie_t *m);    /* one disc read of at most 32 KB. 1 = read, 0 = nothing to do, -1 = error, may be called again. May run in another thread */
int  movie_room(const movie_t *m);                      /* 1 = movie_fill would read now */
/* Once per screen frame after pvr_wait_ready() and before pvr_scene_begin(): decodes what is due and loads the texture.
   0 = running, 1 = over, -1 = error. */
int  movie_frame(movie_t *m);
int  movie_shown(const movie_t *m);                     /* number of the picture in the texture, -1 = none yet */
void movie_draw(movie_t *m, float x, float y, float w, float h, float z, uint32_t argb);        /* into the open OP list */
void movie_close(movie_t *m);   /* not while movie_fill runs. Nothing may still draw the texture (pvr_wait_render_done) */

/* the texture that is valid for the next scene; changes from frame to frame */
typedef struct { pvr_ptr_t ptr; uint32_t fmt; int tw, th, w, h; } movie_tex;
int  movie_texture(const movie_t *m, movie_tex *t);     /* 0 = ok */

typedef struct { uint32_t shown, dropped, late, waits, dec_us, dec_max, load_us, load_max, ram, vram, lowest; } movie_stat;
void movie_stats(const movie_t *m, movie_stat *s);      /* dropped: decoded, not shown; late: screen frames without data; lowest: bytes left in the ring */
extern movie_stat movie_last;   /* of the last movie_play */
extern int movie_rgb565;        /* 1 = colour tables are changed to RGB565 when loaded (if YUV422 with VQ fails on the real machine) */
#endif
