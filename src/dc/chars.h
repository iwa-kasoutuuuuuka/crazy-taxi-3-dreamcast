/* chars.h - Crazy Taxi 3 people for the Dreamcast: rigid parts, FCV motions, two-bone IK.
 * Formats and tables: docs/CHARS.md.  Writer: tools/dc/convert_chars.py.  C99, no KOS, no malloc; files must stay in memory, 4-byte aligned
 * (32-byte aligned for a .pak whose vertices go straight to the TA).
 * Matrices are 4 rows of 3 floats (x, y, z axis, translation), row vectors: world = x*m[0] + y*m[1] + z*m[2] + m[3]. */
#ifndef CHARS_H
#define CHARS_H
#include <stddef.h>
#include <stdint.h>
#include "ctpack.h"

#define CT_NODES 16
#define CT_MAX_CH 57                    /* people use 39, 51 or 57 channels */
#define CT_NO_PART 0xFFFFu
enum { CT_RIG_IK51 = 0, CT_RIG_IK57 = 1, CT_RIG_FK39 = 2, CT_RIG_OTHER = 3 };
typedef float ct_mtx[4][3];

/* ---- motion sets (.mot) */
typedef struct { uint32_t magic; uint16_t version, count; uint32_t size, dir_offset, data_offset, reserved[3]; } ct_mot_header;
typedef struct { uint32_t id, offset; uint16_t frames; uint8_t channels, rig; uint32_t size; } ct_motion;     /* id = offset in the game's motion RAM */
typedef struct { const uint8_t *base; const ct_motion *dir; int count; } ct_motions;
int  ct_motions_open(ct_motions *s, const void *file, size_t size);              /* 1 = ok; checks every directory entry */
const ct_motion *ct_motion_find(const ct_motions *s, uint32_t id);               /* NULL if absent */
/* t in frames (the game adds 1.0 per 60 Hz frame at speed 1), wrapped into [0, frames).  Evaluates channels 0..max_ch-1, returns how many.
 * Positions in model units, rotations in degrees.  max_ch = 30 skips the legs. */
int  ct_motion_eval(const ct_motions *s, const ct_motion *m, float t, int max_ch, float *out);
void ct_motion_blend(float *a, const float *b, float w, int n, int rig);         /* a = a*(1-w) + b*w, rotations the short way (0x95940) */

/* ---- pose: channels -> 16 node matrices; the figure origin maps through root (NULL = identity) */
void ct_pose(const float *ch, int n, int rig, const ct_mtx *root, ct_mtx node[CT_NODES]);  /* n < 51 with an IK rig: legs are left out */
void ct_ik2(const ct_mtx *parent, const float at[3], const float target[3], const float pole[3], float l1, float l2, ct_mtx upper, ct_mtx lower);
                                                                                 /* at: joint in the parent; target, pole and the parent in one frame */
void ct_hands(const float *ch, int n, uint8_t sel[2]);                           /* hand shapes 0..3 of A and B */

/* ---- figures (chars.map + .pak) */
typedef struct {
    char     name[8], pack[8];
    uint16_t type;                      /* game figure type */
    uint8_t  variants, rig, cities, reserved0;  /* colour variant mask; CT_RIG_IK51 or CT_RIG_FK39 (same values as ct_motion.rig); bit 0 AC, 1 LV, 2 SA */
    uint16_t bank;
    uint32_t run_motion;                /* 0xFFFFFFFF = none */
    uint16_t node[CT_NODES], hand[8];   /* object index in the bank, CT_NO_PART = nothing.  hand: 4 shapes of A, 4 of B */
    uint32_t reserved1;
} ct_figure;
typedef struct { uint32_t magic; uint16_t version, record_size; uint32_t count, reserved; } ct_map_header;
typedef struct { const ct_figure *f; const uint8_t *pak; const ctpk_dir_t *dir; int16_t node[CT_NODES], hand[8]; } ct_char;   /* chunk numbers, -1 = nothing */
const ct_figure *ct_figure_find(const void *map, size_t size, const char *name);
int  ct_char_open(ct_char *c, const ct_figure *f, const void *pak, size_t size); /* number of parts found; 0 = bad file, < 0 = parts missing */
typedef struct { const ctpk_dir_t *dir; const ctpk_chunk_t *chunk; const ct_mtx *node; } ct_part;
/* Parts to draw for a pose.  sel from ct_hands (NULL = shape 0).  mask: bit i = node i (CT_UPPER_BODY when legs were not evaluated). */
#define CT_UPPER_BODY 0x01FEu
int  ct_char_parts(const ct_char *c, const ct_mtx node[CT_NODES], const uint8_t sel[2], uint32_t mask, ct_part out[CT_NODES]);
void ct_part_matrix(const ct_part *p, ct_mtx out);                               /* takes the s16 vertex positions of the chunk directly */

/* ---- people in the car (0x8D1D0, 0x97740): v_car = v_figure * seat; the car origin is the drawn body's origin */
#define CT_CARS 15                      /* 0..11 taxis of drivers 0..11, 12..14 special vehicles */
/* The original has two numbers for a driver. Taxi, voice file, records: 0 ANGEL BIXBITE VENUS ZAX, 4 SLASH ICEMAN CINNAMON HOT-D, 8 AXEL B.D.JOE GENA GUS.
 * Person (figure dNN.pak, seat, tables of lines; order of the menu): 0 AXEL.., 4 SLASH.., 8 ANGEL... 0x24220, 0x8D3E4, table 0x1B4630 (its values are the person + 1) */
static inline int ct_person(int taxi) { return taxi < 4 ? taxi + 8 : taxi < 8 ? taxi : taxi - 8; }
void ct_driver_seat(int car, int person, ct_mtx out);
void ct_passenger_seat(int car, int seat, ct_mtx out);                           /* seat 0 rear middle, 1 rear right, 2 rear left, 3 front, 4 and 5 rear */
void ct_mul(const ct_mtx a, const ct_mtx b, ct_mtx out);                         /* out = a * b, a first; out may be a or b */

/* ---- which motion the driver plays (cars 0..11) */
#define CT_MOT_STEER   0x0u             /* the time is the steering position */
#define CT_MOT_REVERSE 0x74Cu
float ct_steer_time(int steer, int reverse);                                     /* steer = physics steering angle C.steer (65536 = full turn) */
#endif
