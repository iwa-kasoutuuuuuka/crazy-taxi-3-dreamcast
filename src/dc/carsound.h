/* Sounds of the player's car on top of audio.c: engine layers, tyre and road loops, gear, brake, hop, landing, hits.
   Rules and tables come from default.xbe and the car files; see docs/AUDIO.md. No disc reads, no malloc. */
#ifndef CT3_CARSOUND_H
#define CT3_CARSOUND_H
#include <stdint.h>
#include "audio.h"

#define CARSOUND_2D 128         /* volume (of 255) for sounds without a position: the original gives them 6 dB less than 3D sounds and music */

typedef struct {
    int   steps;                /* 1/60 s steps since the last call; 0 = nothing happens */
    int   paused;               /* 1: engine and loops stop and come back afterwards; short sounds play to their end */
    /* fields of `Car` (src/reference/physics_ref.c) after the last step */
    float rpm, speed, brake;    /* 17C, 180 (units/step, signed), 140 */
    float vel;                  /* length of vel (120) */
    float slipF, slipR;         /* 1A4, 1B0 */
    int   state, gear;          /* 058, 144 (0 = reverse) */
    int   dash, hop;            /* 3D4, 3E0 */
    int   yaw, roll, heading;   /* rot[1], rot[2], 110; 65536 = full turn */
    int   attr[4];              /* w[i].attr */
    uint32_t hit;               /* 020 drive_info_t.knock of every step since the last call, ORed together (bit = surface attribute, 31 wall or pillar that makes a noise) */
    int   roof;                 /* 1: something is above the car (0x2234E0 bit 0); 0 if unknown */
    int   water;                /* 1: the car is over open water (0x2234E0 bit 2, `water` in docs/FX.md) */
} carsound_in;

const char *carsound_bank(int car);     /* file with the engine sounds of car 0..14 ("eng_axel.snd"), NULL if there is none */
void carsound_init(aud_bank *drive, aud_bank *engine, int car);  /* banks may be NULL: those sounds are left out */
void carsound_step(const carsound_in *in);                       /* game thread, after every 1/60 s step: all but the engine. steps = 1, hit of this step only */
void carsound_frame(const carsound_in *in);                      /* game thread, once per frame: the engine; without carsound_step since the last call also the rest */
void carsound_stop(void);                                        /* before the banks are freed (aud_bank_free ends the short sounds) */

/* Sound at `pos` heard from the car (the original's listener): volume and pan for aud_play/aud_volume/aud_pan.
   rot: v_world = v * rot + car (drive_pose). Right of the car is -X. */
void carsound_3d(const float pos[3], const float car[3], float rot[3][3], int *vol, int *pan);

extern int carsound_track;                                       /* 0..127: the setting for effects as the engine gets it, 0x1C090 */

/* parts of the above, open for tests */
int carsound_value(int car, const carsound_in *in, int frame);                  /* 0x1C3C0: 0..254 */
int carsound_layer(int car, int prog, int layer, int x, int *wave, int *cb, int *pitch);  /* 1 = sounding; cb in 1/100 dB, pitch in 1/4096 octave; -1 = no such layer */
#endif
