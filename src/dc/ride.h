/* ride.h - the hidden vehicles 12 (rickshaw), 13 (pram), 14 (horse carriage): moving parts and the driver's motions.
 * Tables, addresses and what is still unverified: docs/CARS12.md.  C99, no KOS, no malloc.  Data: carNN.pak + ride.mot (tools/dc/convert_cars12.py).
 * Matrices as in chars.h (row vectors, 4 rows of 3).  Object n of the car's bank has chunk id n << 12 | 1 (ctpk_dir_t.object_index = n). */
#ifndef RIDE_H
#define RIDE_H
#include "chars.h"
#define RIDE_IS(car)  ((car) >= 12 && (car) <= 14)
#define RIDE_MAX 24                     /* most parts of one vehicle */
#define RIDE_BODY_Y (-1.2f)             /* the body is drawn this far below the physics origin (0xBF99999A; taxis -2.3) */

typedef struct {                        /* the car after a physics step */
    ct_mtx car;                         /* axes and PHYSICS ORIGIN (0x21C8A4), without RIDE_BODY_Y */
    float sus[4], radius, rpm[2], speed;/* Car.w[i].sus, .radius, .axleF .axleR, .speed */
    int   steer[4], gear;               /* Car.w[i].steer (65536 = full turn), .gear (0 = reverse) */
    int   customer;                     /* Car +5C: 0 vacant, 1 getting in, 2 on board, 3 and 4 getting out */
    int   boarding;                     /* 1 = the driver waits for a customer who is getting in or out */
    int   lamps;                        /* 0x1BDF70: -1 day, 0 off, 1 night */
} ride_in;
typedef struct { uint32_t motion; float t; } ride_clip;
typedef struct {
    int car;
    float spin[2];                      /* front, rear axle, radians */
    int hood;                           /* 13: 0..20 */
    int dir; float hrate, horse_t; ride_clip horse, bar[2];                  /* 14 */
    int mode, want, gait, over;         /* driver: 0 drive, 1 reverse, 2 boarding; next frame's; speed step 0..2; frames beyond its limit */
    float crank, pose_t, rate, blend, dblend; ride_clip cur, next;                 /* blend >= 0: cur -> next */
} ride_t;
typedef struct { uint16_t object, blend; ct_mtx m; } ride_part;     /* blend: 1 = drawn with the transparent parts in the game */

void ride_init(ride_t *r, int car);
void ride_step(ride_t *r, const ride_in *in);                       /* once per 1/60 s */
int  ride_parts(const ride_t *r, const ride_in *in, const ct_motions *s, ride_part out[RIDE_MAX]);
/* Driver: returns the channels for ct_pose/ct_hands (0 = motion missing), *rig and the root matrix.
 * ground_y: height of the ground under root's origin (see ride_feet), NULL = none within 5 units */
int  ride_driver(const ride_t *r, const ride_in *in, const ct_motions *s, const float *ground_y, float ch[CT_MAX_CH], int *rig, ct_mtx root);
void ride_feet(const ride_t *r, const ride_in *in, float at[3]);    /* the point under which ride_driver wants the ground (car 13 walks) */
void ride_body(const ride_t *r, const ride_in *in, ct_mtx out);     /* 0x21C8F0: frame of the body, the driver and the passengers */
#endif
