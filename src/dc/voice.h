/* voice.h - lines of the customers, the driver and the announcer, on top of audio.h. No KOS calls, no malloc. docs/PASSENGER.md
 * Files: pass.vox (customers and announcer, tools/dc/convert_voice.py) and drv_NAME.vox of the driver, opened by the caller with aud_vox_open.
 * Two threads: vo_io() reads the disc and belongs to the disc thread; everything else to the game thread. */
#ifndef DC_VOICE_H
#define DC_VOICE_H
#include "audio.h"
#include "../reference/passenger_ref.h"

enum { VO_QUEUE = 40, VO_HEAR = 8, VO_CALLS = 4 };    /* waiting lines and marks; lines, horns and passing cars in the street at the same time, as the 8 channels of the original (0x825E0) */
enum { VO_WHO_DRIVER = 1, VO_WHO_PASS = 2, VO_WHO_INFO = 4, VO_WHO_STREET = 8, VO_WHO_NOISE = 16 };     /* the first three as in PG_EV_STOP */
typedef struct { uint8_t op, seat, n; uint16_t age; uint32_t id; const float *at; float pos[3]; } VoItem;      /* n: lines spoken together with this one */
typedef struct { int h; uint8_t who, seat; const float *at; float pos[3]; int vol, age; } VoPlay;
typedef struct {
    aud_bank *speech, *driver;
    VoItem q[VO_QUEUE]; int nq, gap;                /* gap: frames since the last line of the queue began */
    VoPlay on[2 + PG_PARTY + VO_HEAR]; VoItem info, street[VO_CALLS];     /* street: calls that wait, id 0 = free */
   
    volatile int job; aud_bank *volatile job_bank; volatile uint32_t job_id; int job_for;    /* 0 none, 1 asked, 2 loaded, 3 failed */
    float car[3], rot[3][3]; int aboard, level;     /* level: of vo_noise */
    uint32_t st_played, st_late, st_missing, st_full;   /* begun, given up after waiting, not in the file, queue full */
} Voice;

/* index = driver 0..11: file name of the archive (0x1D2368) */
extern const char *const vo_driver_file[12];

void vo_init(Voice *v, aud_bank *speech, aud_bank *driver);     /* either may be NULL: those lines are skipped. The disc thread must not be inside vo_io */
void vo_events(Voice *v, const PgWorld *w);                     /* after every pasStep */
int  vo_game(Voice *v, uint32_t id);                            /* one entry of GameOut.sound: 1 = it was an announcer line (0x01......), 0 = an effect: sound_play(id) */
void vo_street(Voice *v, uint32_t id, const float pos[3]);       /* a pedestrian calls out there (Peds.sound); left out while VO_CALLS such lines wait */
void vo_frame(Voice *v, int steps, const float car[3], const float rot[3][3], int aboard);   /* Once per picture after aud_update; the listener is the car (x, y, z axis) */
int  vo_wants(const Voice *v);                                  /* 1 = wake the disc thread */
void vo_io(Voice *v);                                           /* disc thread: at most one line, up to 32 KB in reads of 16 KB */
void vo_noise(Voice *v, uint32_t id, const float *pos, int level);  /* level 0..255; a car there (0x10200xx): from the lines kept in RAM; ends early only when a line needs its place */
void vo_stop(Voice *v, int who);                                /* sum of VO_WHO_*; 31 = all */
int  vo_driver_busy(const Voice *v);                            /* PgCar.driver_talks */
int  vo_pass_busy(const Voice *v);                              /* PgCar.pass_talks */
#endif
