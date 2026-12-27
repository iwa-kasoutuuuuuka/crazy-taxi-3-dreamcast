/* fx.h - effects around the player car: shadow, smoke, flames, skid marks, sparks, water, rings, head lamps (docs/FX.md).
 * Data: build/data/fx.pak (tools/dc/convert_fx.py).  Units as in the game: 10 = about 1 m, one step = 1/60 s, 65536 = full turn. */
#ifndef FX_H
#define FX_H
#include <kos.h>

typedef struct {
    float pos[3];                   /* contact point: wheel centre (drive_wheel) - wheel radius * rot[1]; in the air anything finite */
    int   attr;                     /* surface under the wheel, -1 = in the air (Wheel.attr) */
    float slip;                     /* slip ratio of its axle (Car.slipF / slipR) */
} fx_wheel_t;

enum { FX_HITS = 4 };
typedef struct {
    float pos[3], rot[3][3];        /* body as drawn: v_world = v * rot + pos (drive_pose) */
    float vel[3], speed;            /* movement per step; forward speed */
    int   heading, yaw, roll;       /* Car.heading, rot[1], rot[2] */
    int   dash, dash_left, hop;     /* Car.dash (2 dash, 4 drift), dashT = steps left, hop (4 = in the jump) */
    int   car;                      /* 0..14, for the exhaust pipes */
    int   nhit, sparks[FX_HITS]; float hit[FX_HITS][3];     /* where the car struck something in this step, and how many sparks the original makes there (drive_knock) */
    int   lamps;                    /* 1 = head lamps on (night) */
    int   water; float water_y;     /* 1 = water here, height of its surface */
    int   has_ground; float ground_y;   /* ground under the car, used while it is in the air; 0 = keep the last known height */
    fx_wheel_t w[4];                /* 0 front +X, 1 front -X, 2 rear +X, 3 rear -X */
} fx_car_t;

int  fx_load_file(const char *fn);                      /* 0 = failed, nothing kept; the effects then draw untextured parts only */
int  fx_load_mem(const void *image, size_t size);       /* 32-byte aligned image, may be freed afterwards */
void fx_free(void);                                     /* after pvr_wait_ready() */
void fx_cloud(const float at[3]);                       /* a guest of 3-B, S-S appears: smoke in the car, at = place seen from the car (0x99070) */
void fx_dust(const float pos[3], const float vel[3]);  /* 47760, kind 2: a board of a broken scaffold, three of four raise dust (80C96) */
void fx_reset(void);                                    /* new game, car put back on the road */
void fx_gpu(float ms);                                  /* what the last picture cost the graphics chip: a jump burns smaller where little is left */
void fx_quality(int q);                                 /* 0 low, 1 normal (default), 2 particle counts of the original */

void fx_step(const fx_car_t *c);                        /* once per physics step */

/* Once per drawn frame, before the calls below.  view: KOS matrix, WORLD -> X = 320 w + focal * right, Y = 240 w - focal * up, unused, w
 * (the matrix given to scenery_begin); right / up: camera axes, unit length. */
void fx_begin(const matrix_t view, const float eye[3], const float right[3], const float up[3]);
/* Markers and extra shadows of this frame, any time between fx_begin and fx_draw. */
/* Waiting customer: GNear.pos, radius, color.  height: NULL = flat, else ground heights at the 12 corners pos + radius * (cos, sin)(i * 30 degrees) in x, z;
 * the original takes the ground there when it is within 10 of pos (585e0) and keeps it, so look them up once.  Must stay valid until fx_draw. */
void fx_ring(const float pos[3], float radius, uint32_t argb, const float *height);
/* 97ca0: the ring that turns over a waiting customer, in the colour of rgb, with a sign that faces the camera: n = 1 "$", 2..4 = so many people.  pos = its middle, turn 65536 = once round, scale 1 or .5 */
void fx_coin(const float pos[3], int n, uint32_t rgb, uint32_t turn, float scale);
void fx_dest(const float (*poly)[3], int n, uint32_t frame);                    /* destination outline; poly must stay valid until fx_draw */
/* 587d0: the arrow over the destination.  tri: ui_arrow_model(); pos = its middle, dir = unit vector it points along, roll in radians */
void fx_arrow(const float (*tri)[4][3], int n, const float pos[3], const float dir[3], float roll, float scale, const float rgb[3]);
void fx_plume(const float at[3], float w, float h, int tile, uint32_t argb);     /* volcano: tile 0..3 smoke, w and h half its size; -1 - n: picture n of the flame, w half its width, h its height */
void fx_fire(const float pos[3], float size);                                   /* 333a0: a burning fire, foot at pos, 5 * size wide, 7.2 * size high */
void fx_bubble(const float pos[3], float size, float alpha);                     /* 35f40: a bubble behind a screw of the cruising ship, 1 across; 33850: of the whale, 2 to 4 */
void fx_shadow(const float pos[3], float fx, float fz, float half_w, float half_l);  /* flat shadow, (fx, fz) = unit forward direction */
/* Inside the open TRANSLUCENT list.  Sends at most max_verts entries of 32 bytes, returns the number sent.  XMTRX is overwritten. */
int  fx_draw(pvr_dr_state_t *dr, int max_verts);
extern void (*fx_mark)(int kind);                       /* called by fx_draw() between its groups, if set */
int  fx_draw_solid(pvr_dr_state_t *dr, int max_verts);      /* the same for the open OPAQUE list, before it: sparks */

extern int fx_pixels, fx_skipped;   /* last fx_draw: estimated translucent pixels, primitives left out by a limit */
extern int fx_live, fx_live_max;    /* particles now / most since fx_reset */
#endif
