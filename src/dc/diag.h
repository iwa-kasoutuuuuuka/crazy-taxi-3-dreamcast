/* diag.h - what a run on the console can tell with nothing but a photo of the TV (docs/DIAG.md).
 * Both triggers held + D-pad: up = numbers over the picture, down = pages, left = hardware check, right = the measuring run.
 * Sits on top of crash.c. Needs the --wrap list of the Makefile. The PC build and the finished version (make FINAL=1: CT3_FINAL, final.c) have empty versions. */
#ifndef DIAG_H
#define DIAG_H
#include <stdint.h>

enum { DIAG_STAGE = 3, DIAG_PLACES };           /* places: 0 ac, 1 lv, 2 sa, 3 = a Crazy X stage */
typedef struct {                                /* counters of the game, once a second */
    int place; const char *name; int pos[3], verts, tris, dropped, pending, failed, seg, kmh, cars, things, people, step_us, music_ms, held, pvrerr, late;
    int pvr[6];                                 /* pvrerr by kind, ASIC events 0x0200 to 0x0205: ISP memory, strip halt, vertex buffer full, tile lists full, illegal data, input overflow */
} diag_sec_t;
typedef struct {
    void (*tick)(void);                         /* called every 1/60 s while a page is open: keeps music and disc thread going */
    void (*gpu_idle)(void);                     /* returns when no picture is being drawn */
    void (*mute)(int on);                       /* music off for the sound test, and back */
    void (*note)(const char *s);                /* the line of text at the bottom of the picture */
} diag_calls_t;

enum { DIAG_H_POS, DIAG_H_ROT = 3, DIAG_H_SUS = 6, DIAG_H_GROUND = 10, DIAG_H_EYE, DIAG_H_AT = 14, DIAG_H_ROLL = 17, DIAG_H_TIME, DIAG_H_N };      /* what is in it; TIME = the clock of the scenery, 1/60 s */
enum { DIAG_NO_OP = 1, DIAG_NO_PT = 2, DIAG_NO_TR = 4, DIAG_ORDER = 8, DIAG_CLIP = 16, DIAG_NEAR = 32 };     /* diag_var */

#if defined CT3_HOST || defined CT3_FINAL
#ifdef CT3_HOST
#define diag_start() ((void)0)
#define diag_boot(s) ((void)0)
#define diag_stop(t, d) exit(1)
#else
void diag_start(void);                          /* final.c */
void diag_boot(const char *step);
#define diag_stop(t, d) crash_stop(t, d)
#define diag_opened(fn, f) (f)
#define diag_disc(sector, cnt, us, err) ((void)(us))
#define diag_pvr_err(kind) 1
#endif
#define diag_quiet() ((void)0)
#define diag_ready(c) ((void)(c))
#define diag_load(on, place) ((void)0)
#define diag_break() ((void)0)
#define diag_thread(t, name) ((void)(t))
#define diag_waited(us) ((void)(us))
#define diag_second(s) ((void)(s))
#define diag_pad(in) ((void)(in))
#define diag_draw(dr) ((void)(dr))
#define diag_bench_on() 0
#define diag_bench_next(c, s) ((void)(c), (void)(s), 0)
#define diag_jump 0
#define diag_test 0
#define diag_hold ((const float *)0)
#define diag_clock 0
#ifndef diag_var                                /* tests of the switches set their own */
#define diag_var 0
#endif
#define diag_test_step(at) ((void)(at), 0)
#define diag_test_frame(us, step) ((void)0)
#define diag_test_disc(when) ((void)0)
#define diag_note(s, buf, stride) 0
#define diag_mark(kind) ((void)0)
#define diag_mark_car(x, z) ((void)0)
static int diag_driving __attribute__((unused));
#else
#include <kos.h>
void diag_start(void);                          /* first line of main(), before pvr_init: black screen with the build number */
void diag_boot(const char *step);               /* name of the step that begins now, shown with its time; NULL = the first picture follows */
void diag_quiet(void);                          /* nothing to the serial port any more, the log in RAM goes on */
void diag_ready(const diag_calls_t *c);         /* everything is set up */
void diag_load(int on, int place);              /* 1 = a place is being loaded, 0 = driving begins */
void diag_break(void);                          /* the picture before this one was a cut, a film or a new round: the time since then is no late picture */
void diag_second(const diag_sec_t *s);          /* once a second, outside a scene */
extern int diag_driving;                       /* 1 = the player drives: L+R with left or right is steering */
void diag_pad(cont_state_t *in);                /* once a frame, outside a scene, right after reading the controller; opens the pages, hides its own buttons */
void diag_draw(pvr_dr_state_t *dr);             /* inside the opaque list */
void diag_stop(const char *title, const char *detail) __noreturn;    /* cannot go on: the crash screen */
int  diag_bench_on(void);
int  diag_bench_next(int *city, int *stage);    /* the next part, stage -1 = the city; 0 = finished, the result has been shown */
file_t diag_opened(const char *fn, file_t f);   /* gdrom.c: every file opened; returns f */
void diag_disc(int sector, int cnt, uint32_t us, int err);      /* gdrom.c: every command to the drive */
extern int diag_jump;                           /* 1 = leave the drive or the menu now, the benchmark goes on */
extern int diag_var;                            /* how the pictures of the measuring run differ from the normal ones, to find what raises the PVR errors; 0 outside of it */
extern volatile uint32_t pvr_kind[6];           /* viewer.c: error interrupts of the PVR by kind, the real ones */
int  diag_pvr_err(int kind);                    /* in the error interrupt, 0..5: 1 = a real one, its place is noted; 0 = the false alarm of a change of the tile lists */
extern int diag_test;                           /* 1 = the measuring run drives: one step in every picture, nothing adapts itself to the load */
extern const float *diag_hold;                   /* set by diag_test_step: the car hangs still in a recorded picture (M_HOLD of measure_data.h); NULL = it drives */
extern int diag_clock;                          /* with diag_hold: the clock of the scenery (fire, water), one step on in every picture, from the recorded moment */
int  diag_test_step(const float **at);          /* before every step of it: 1 = put the car on at[0..2], looking along at[3], at[4]; 2 = the step after that; 0 = full throttle; -1 = wait for the start of the round */
void diag_test_frame(uint32_t us, uint32_t step);       /* after every picture of it: what it cost the processor, without waiting; its game step */
void diag_test_disc(int when);                  /* 0 = a picture begins, 1 and 2 = before and after its wait for the graphics chip: what the disc thread took */
void diag_mark_car(int x, int z);               /* the translucent list of a picture begins, the camera is there */
void diag_mark(int kind);                       /* what comes now: 1 scenery, 2 cars, 3 things, 4 people, 5 city, 6 rings, shadows .., 7 bubbles and wake, 8 smoke, 9 letters */
int  diag_note(const char *s, uint16_t *buf, int stride);       /* note_text(): 1 = one of its own lines, drawn into buf */
extern uint32_t diag_wait_us;
extern kthread_t *diag_disc_thd;
static inline void diag_thread(kthread_t *t, const char *name) { if(t) { thd_set_label(t, name); diag_disc_thd = t; } }        /* for the list on the crash screen */
static inline void diag_waited(uint32_t us) { diag_wait_us += us; }     /* time spent waiting for the graphics chip */
#endif
#endif
