#ifndef DRIVE_H
#define DRIVE_H
#include <stdint.h>
#include <stddef.h>
#include "ride.h"
#ifdef CT3_COL2
#define DRIVE_HEAD 192
#define DRIVE_EXT "cl2"
#else
#define DRIVE_HEAD 160
#define DRIVE_EXT "col"
#endif
/* Player car: original physics (src/reference/physics_ref.c) at 60 steps/s. */
int  drive_load(void *file, size_t cap, size_t len);        /* file must have room for drive_need() bytes */
int  drive_load_at(void *file, size_t cap, size_t len, void *cache, size_t cacheBytes);     /* the room for decoded cells somewhere else: two pieces find a place where one of 1.1 to 1.8 MB does not */
size_t drive_need(const void *head);                        /* buffer size, from the first DRIVE_HEAD bytes; 0 = wrong file */
size_t drive_cache(const void *head);                       /* how much of it is that room, 0 = it cannot be apart */
int  drive_walls(const void *file, size_t len);              /* .wal file, stays in memory; 0 = wrong file */
int  drive_hits(void);                                      /* steps with a wall or pole hit since the start */
void drive_camera(float eye[3], float target[3], float *roll);  /* original chase camera (docs/CAMERA.md), 60 degrees vertical */
/* other cars (src/reference/traffic_ref.c): moved by drive_step, hit the player */
int  drive_traffic(const void *trf, size_t len, uint32_t seed);     /* .trf file, stays in memory; NULL = no traffic; again = start over */
const void *drive_cars(void);                               /* const Traffic *, or NULL */
/* people and street furniture (src/reference/{peds,props}_ref.c), table from a .prp file, stays in memory; NULL = none. After drive_walls. */
int  drive_people(const void *table, size_t len, void *wal);
int  drive_region(const float p[3]);                        /* part of the city this place is in, -1 = none; drive_region_seen: 1 = the car is in it or it can be seen from there (0x2234F0). For game_regions */
int  drive_region_seen(int region);
int  drive_ped_view(void *out, int max);                    /* PedDraw[] / PropDraw[] of this moment */
int  drive_prop_view(void *out, int max, const float eye[3]);
int  drive_bus_hit(void);                                /* in the last step the taxi struck the double-decker with this TfCar.serial (0x771C9); -1 = none */
const float *drive_sound_pos(void);                         /* of the last drive_sound() if that was a line of a pedestrian (0x01......) */
void drive_half(void);                                     /* Traffic.half: right after drive_traffic() */
int  drive_dust(void);                                      /* 1 = a prop of kind 16 fell to pieces in a cloud of dust since the last call (80A50) */
int  drive_boards(const float (**at)[2][3]);             /* its boards, up to 8: place and speed of each; once */
unsigned drive_sound(void);                                 /* next sound of a prop or a pedestrian since the last step, 0 = no more */
/* Crazy X, second group (docs/CRAZYX2.md). In place of the traffic, like drive_rush: falling cars of 1-D; parked cars of 3-A, 3-B, S-S, after drive_traffic */
int  drive_fall(uint32_t seed);
void drive_fall_clock(int c);                               /* CxOut.clock, every step */
int  drive_placed(int city);
void drive_traffic_ease(int n);                             /* CxOut.dens */
void drive_slow(void);                                      /* CxOut.slow: hit by a log */
void drive_floor(int mode, const uint8_t on[4], const float push[4][2]);      /* CxOut.floor, .on, .push: moving floors, used by the next step */
int  drive_ground_n(void *unused, const float p[3], float tol, float *y, float n[3]);    /* these two are the CxWorld of cx_bind */
unsigned drive_sweep(void *unused, float p[3], float d[3], float radius);
void drive_props_far(float make, float drop, float draw);   /* distances of the street furniture until the next drive_people */
int  drive_pin(void);                                       /* 2-F: number of a pin that fell in the last step, -1 = no more */
int  drive_rush(uint32_t seed);                             /* oncoming cars of Crazy X 1-F instead of the city traffic; drive_traffic(NULL,0,0) ends it */
void drive_traffic_level(const int v[4]);                   /* prog_traffic(): how the gaps between cars shrink with time */
void drive_riders(int carry, int n);                        /* a customer is on the way (car +5C == 2); people in the car */
const char *drive_profile(void);                            /* microseconds per step since the last call: car, groups, people, traffic, hits, moves, and cells unpacked */
/* trams and trains (src/reference/rail_ref.c): table from a .ral file, stays in memory; after every drive_traffic, which ends them. In LV also the river */
void drive_rail(const void *lines, size_t len);
void drive_rail_layer(int layer);                           /* 0x223590, SMALL APPLE */
const void *drive_rails(void);                              /* const Rail *, or NULL */
const void *drive_boats(void);                              /* const Boats *, or NULL */
void drive_blow(float pos[3], float ahead[3]);              /* the car as fly_ref.c wants it */
int  drive_passed(float *closing);                          /* since the last call: 1 = near miss (its speed), -1 = crash that ends a combo, 0 */
unsigned drive_noise(const float **pos);                     /* 0x10200xx: a car going by close, or a horn; the place moves with the car. 0 = none */
unsigned drive_clash(float pos[3]);                         /* number and place of the sound of this step's hit against another car, 0 = none */
void drive_start(int car, const float pos[3], const float ahead[3]);
void drive_tilt(int pitch, int roll);                       /* right after drive_start: the car stands on a slope (table of 0x1FB00) */
int  drive_step(int steer, int accel, int brake, int d, int r, int hop);  /* 0..255, held buttons; 1 = fell out, was put back */
void drive_pose(float pos[3], float rot[3][3]);             /* v_world = v * rot + pos */
void drive_ride(ride_in *in);                                /* vehicles 12..14: everything but customer, boarding, lamps */
void drive_wheel(int i, float pos[3], float rot[3][3]);     /* wheel centre in world space */
/* everything effects, rules and sounds want to know about the car after a step */
typedef struct {
    float pos[3], vel[3], speed, rpm, accel, brake, slip[2], ground_y, contact[4][3], tread[4][2];   /* slip: front, rear axle; contact: under each wheel; tread: x, z where the tyres touched before this step */
    int state, heading, rot[3], yaw_rate, steer, gear, dash, dash_left, hop, grounded, has_ground, attr[4];
    unsigned hit;                                           /* this step: bit 31 wall, 30 pole, 1..23 vehicle types */
    unsigned knock;                                         /* this step: bit n = the body touched ground or walls of attribute n, bit 31 = a wall or pole that makes a noise (0x43390) */
} drive_info_t;
void drive_info(drive_info_t *d);
int  drive_knock(int i, float at[3]);                       /* i-th place where the car struck something in this step: number of sparks, 0 = no more */
unsigned drive_touch(void);                                 /* this step: bit n = the body touched ground or walls of attribute n, bit 31 = another car rubs along the side (rumble.h) */
void drive_hold(int on);                                    /* 1 = the car must stand still (customer getting in, time up), 2 = the same, but the engine answers the gas (countdown, state 3 of 0x23035) */
int  drive_ground(float x, float y, float z, float *out);   /* ground at or near y; 0 = none */
int  drive_ground_kind(void *unused, const float p[3], float *out);     /* the same below p: attribute, -1 = none */
void *drive_col2(void);                                     /* Col2 * for prpGroundCol2 */
int  drive_ray(void *unused, const float from[3], const float d[3]);        /* 1 = a wall or ground between from and from + d */
float drive_kmh(void);
float drive_speed(void);
int  drive_ray_at(void *unused, const float from[3], const float d[3], float at[3]);   /* the same with the place of the hit */
void drive_camera_state(float eye[3], float eyeVel[3], float eyeGoal[3], float target[3], float targetVel[3], float targetGoal[3], float *roll);   /* roll: 65536 = full turn */
void drive_camera_hold(int on);                             /* 1 = the chase camera stands still while another one is shown */
int  drive_steer(void);                                     /* 65536 = full turn */
int  drive_reverse(void);
int  drive_gear(void);                                      /* 0 reverse, 1..5 */
int  drive_state(void);                                     /* 2 dash, 4 drift */
int  drive_grounded(void);
int  drive_attr(void);
#endif
