#ifndef STAGE_SOUND_H
#define STAGE_SOUND_H
/* Sounds of the Crazy X stages (0x03......): crazyx.snd in sound RAM, the hum of the UFO, the crowd and its cheers as streams from main RAM.
   All of it is loaded only for the stages that use it. The PC build has no sound. */
#include "drive.h"
#include "crazyx_ref.h"
#ifdef CT3_HOST
#define stage_sound_load(s) ((void)(s))
#define stage_sound_step(g, x, o) ((void)(g), (void)(x), (void)(o))
#define stage_sound_frame(d) ((void)(d))
#define stage_sound_stop() ((void)0)
#else
void stage_sound_load(int stage);   /* original stage number (CxStage.stage), -1 = none: gives the memory back. Reads the disc: while loading, before sound_scene */
void stage_sound_step(const CxGame *g, const CxOut *x, const GameOut *o);   /* after every cx_step2 */
void stage_sound_frame(const drive_info_t *d);      /* once per picture; NULL = pause, results, menus: silent */
void stage_sound_stop(void);        /* before loading */
#endif
#endif
