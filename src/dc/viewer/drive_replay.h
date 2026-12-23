/* replays of the player's car (docs/REPLAY.md); the functions are at the end of drive.c and in src/reference/replay_glue.h */
#ifndef DRIVE_REPLAY_H
#define DRIVE_REPLAY_H
#include "replay_ref.h"
#include "crazyx_play.h"
void drive_replay_get(RpyCar *o);                           /* after drive_step: what rpyRecTick wants */
int  drive_acts_get(RpaCar *o, int max);                    /* the cars around, for rpaRecTick */
void drive_pins_get(PinPose o[PIN_MAX]);                   /* 2-F: the pins now, for pinRecTick */
void drive_replay_knocks(const RpyPlay *p, float was);      /* after drive_replay_step: what the car touched since the time was: drive_knock and the sound */
void drive_replay_pins(PinPlay *p, float tick);             /* after drive_replay_step: the recorded pins. p = NULL: they fall as the replay's own physics has it */
void drive_replay_acts(RpaPlay *p, float tick);             /* before drive_replay_step: the recorded cars of that moment. p = NULL: none in the file, ordinary traffic instead */
int  drive_rail_get(RptAt o[RPT_CH]);                       /* after drive_step: the trains, for rptRecTick. 0 = no line here */
void drive_replay_rail(RptPlay *p, float tick);             /* like drive_replay_acts. NULL: the trains run on their own */
void drive_replay_step(const RpyCar *q, int cut);           /* instead of drive_step; drive_start before the next real drive */
void drive_replay_camera(RpyCam *k, const RpyCar *q, const RpyPlay *p, float eye[3], float target[3], float *roll, float *fov);     /* once after each drive_replay_step */
#endif
