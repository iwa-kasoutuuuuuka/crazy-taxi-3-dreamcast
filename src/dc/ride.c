/* ride.c - see ride.h.  Addresses are those of default.xbe. */
#include "ride.h"
#include <math.h>
#include <string.h>
#define DEG (6.28318531f / 360.f)
#define A16 (6.28318531f / 65536.f)
#define M_(m) ((const float (*)[3])(m))

static const float WHEEL[3][4][2] = {   /* x, z; 0x1BDF80, 0x1BDFEC, 0x1BE058.  Order +X front, -X front, +X rear, -X rear */
    { { 7.5f, 13.6f }, { -7.5f, 13.6f }, { 8.5f, -11.f }, { -8.5f, -11.f } },
    { { 10.3f, 5.1f }, { -10.3f, 5.1f }, { 10.3f, -5.1f }, { -10.3f, -5.1f } },
    { { 8.25f, 12.5f }, { -8.25f, 12.5f }, { 8.5f, -12.1f }, { -8.5f, -12.1f } } };
/* 0x12D630, 0x12D670, 0x12D6B8: body, wheels (12: front, -, rear, rear), sign vacant / occupied, lamps day / night / off */
static const uint8_t OBJ[3][10] = { { 0, 8, 8, 8, 9, 7, 6, 11, 12, 11 }, { 0, 10, 11, 12, 13, 9, 8, 14, 15, 14 }, { 2, 3, 4, 5, 6, 8, 7, 0, 1, 0 } };

static void rows(float cx, float sx, float cy, float sy, float cz, float sz, float x, float y, float z, ct_mtx r) {     /* Rx * Ry * Rz, then the shift */
    r[0][0] = cy * cz; r[0][1] = cy * sz; r[0][2] = -sy;
    r[1][0] = sx * sy * cz - cx * sz; r[1][1] = sx * sy * sz + cx * cz; r[1][2] = sx * cy;
    r[2][0] = cx * sy * cz + sx * sz; r[2][1] = cx * sy * sz - sx * cz; r[2][2] = cx * cy;
    r[3][0] = x; r[3][1] = y; r[3][2] = z;
}
static void turn(float x, float y, const float at[3], const ct_mtx parent, ct_mtx out) {
    ct_mtx r; rows(cosf(x), sinf(x), cosf(y), sinf(y), 1, 0, at[0], at[1], at[2], r); ct_mul(M_(r), parent, out);
}
static void euler(const float d[3], const float at[3], const ct_mtx parent, ct_mtx out) {
    ct_mtx r; rows(cosf(d[0] * DEG), sinf(d[0] * DEG), cosf(d[1] * DEG), sinf(d[1] * DEG), cosf(d[2] * DEG), sinf(d[2] * DEG), at[0], at[1], at[2], r); ct_mul(M_(r), parent, out);
}
static void shift(float x, float y, float z, const ct_mtx parent, ct_mtx out) {
    float t[3]; int j; for (j = 0; j < 3; j++) t[j] = x * parent[0][j] + y * parent[1][j] + z * parent[2][j] + parent[3][j];
    memmove(out, parent, sizeof(ct_mtx)); memcpy(out[3], t, sizeof t);
}

/* ---------------------------------------------------------------- one frame */
static const uint32_t GAIT[3][5] = {    /* slow, medium, fast, reverse, boarding */
    { 0xEF4, 0x1758, 0x1E90, 0x2820, 0x2F80 }, { 0x3640, 0x4108, 0x4B80, 0x5710, 0x6110 }, { 0x23FF48, 0x24072C, 0x23F00C, 0x240F10, 0x23F7DC } };
static const float LIMIT[3][2] = { { 4.2f, 8.2f }, { 2.4f, 8.4f }, { 2.4f, 8.4f } };                    /* 0x1B4708, 0x1B4710; 0x1B472C, 0x1B4734 */
static const uint32_t HORSE[2][3] = { { 0x23DD94, 0x23EE44, 0x23EC7C }, { 0x23E508, 0x23EF28, 0x23ED60 } };    /* 0x1BB15; backwards 0x1BB42 */

static float wrap(float t) { if (t > 59.f) t = fmodf(t, 60.f); if (t < 0) t += 60.f; return t; }        /* 0x95FC2: every motion here has 60 frames */
static float around(float a) { a = fmodf(a, 6.28318531f); return a < 0 ? a + 6.28318531f : a; }
static void play(ride_t *r, uint32_t m, float t, float frames) {                                        /* 0x960F0 */
    if (r->cur.motion) { r->next.motion = m; r->next.t = t; r->blend = 0; r->dblend = 1.f / frames; } else { r->cur.motion = m; r->cur.t = t; r->blend = -1; }
}
void ride_init(ride_t *r, int car) { memset(r, 0, sizeof *r); r->car = RIDE_IS(car) ? car : 12; r->mode = -1; r->blend = -1; r->rate = 1; }

void ride_step(ride_t *r, const ride_in *in) {
    static const float RATE[3] = { .595238f, .304878f, .1838235f };
    int k = r->car - 12, mode, first = 0, dir = in->speed > .1f ? 1 : in->speed < -.1f ? -1 : 0; float v = fabsf(in->speed), top = k ? 3.5f : 3.f;
    if (r->blend >= 0 && (r->blend += r->dblend) >= .9999f) { r->cur = r->next; r->blend = -1; }         /* 0x95F55 */
    r->spin[0] = around(r->spin[0] + in->rpm[0] * (6.28318531f / 3600.f)); r->spin[1] = around(r->spin[1] + in->rpm[1] * (6.28318531f / 3600.f));
    if (k == 1) { r->hood += in->customer == 1 || in->customer == 3 || in->customer == 4 ? 1 : -1; if (r->hood < 0) r->hood = 0; if (r->hood > 20) r->hood = 20; }
    if (k == 2) {                                                                                       /* 0x1BAC6: also stopping starts the walk again */
        if (dir != r->dir || !r->horse.motion) { const uint32_t *m = HORSE[dir < 0]; r->horse.motion = m[0]; r->bar[0].motion = m[1]; r->bar[1].motion = m[2]; r->horse.t = 0; }
        r->dir = dir; r->hrate = dir ? v * .83333333f : 0; if (r->hrate > 20.f) r->hrate = 20.f;
        r->horse_t = r->horse.t;                                                                        /* the horse shows the old time, the bars the new one (0x1BCAA) */
        r->horse.t = wrap(r->horse.t + r->hrate); r->bar[0].t = r->bar[1].t = r->horse.t;
    }
    /* driver: 0x8F420, 0x8F590, 0x8F7A0 drive; 0x8E910, 0x8F6A0, 0x8EF50 reverse; 0x8F530, 0x8F740, 0x8F8A0 boarding */
    mode = in->boarding ? 2 : r->want == 2 ? 0 : r->want;
    if (mode != r->mode) { first = 1; r->mode = mode; r->gait = r->over = 0; play(r, GAIT[k][mode == 0 ? 0 : mode + 2], 0, mode == 2 || (mode == 0 && k == 0) ? 20.f : 10.f); }
    else if (mode == 0) {
        int up = r->gait < 2 && in->speed > LIMIT[k][r->gait], down = r->gait > 0 && in->speed < LIMIT[k][r->gait - 1];
        if (k == 0) r->rate = in->speed * RATE[r->gait]; else if (k == 1) r->rate = in->speed * .4166667f;                         /* 14 keeps the rate it had */
        if (!up && !down) r->over = 0;
        else if (++r->over > 16) { r->gait += up ? 1 : -1; play(r, GAIT[k][r->gait], k == 2 ? r->horse.t : r->cur.t, 20.f); }    /* over stays: the next step needs one frame */
    }
    if (mode == 2) r->rate = 1;
    if (mode == 1) r->rate = k ? v * 1.4583333f : v * .7142857f;
    if (r->rate < 0) r->rate = 0;
    if ((mode == 0 || k == 0) && r->rate > top) r->rate = top;
    r->want = mode;                                                                                     /* a change shows one frame later */
    if (mode == 0 && in->gear == 0 && in->speed < .1f && r->blend < 0) r->want = 1;
    if (mode == 1 && in->gear != 0 && r->blend < 0) r->want = 0;
    if (k == 2 && mode == 0 && !first) r->cur.t = r->horse.t;
    r->crank = r->pose_t = r->cur.t;                                                                              /* 0x8F4DB: before the time goes on */
    if (r->blend < 0) r->cur.t = wrap(r->cur.t + r->rate);
    else if (mode == 0) r->crank = r->pose_t = r->cur.t = r->next.t = wrap(r->cur.t + r->rate);                     /* both keep step while they are mixed */
    if (mode == 1) r->crank = 59.f - (r->blend + r->dblend >= .9999f ? r->next.t : r->cur.t);
    if (mode == 2) r->crank = 0;
}

/* ---------------------------------------------------------------- parts */
void ride_body(const ride_t *r, const ride_in *in, ct_mtx out) {
    float y = RIDE_BODY_Y, d = in->sus[0] + in->sus[1] - in->sus[2] - in->sus[3];
    if (r->car == 13 && d > 0) y += d * 1.4f;                                                           /* the pram tips back */
    shift(0, y, 0, M_(in->car), out);
}
typedef struct { ride_part *p; int n; } list;
static float (*add(list *l, int obj, int blend))[3] { ride_part *p = &l->p[l->n++]; p->object = (uint16_t)obj; p->blend = (uint16_t)blend; return p->m; }
static const float O3[3] = { 0, 0, 0 };

static int bar(const ct_motions *s, const ride_clip *c, const ct_mtx root, ct_mtx out) {                /* 0x95100 */
    const ct_motion *m = ct_motion_find(s, c->motion); float ch[6];
    if (!m || ct_motion_eval(s, m, c->t, 6, ch) < 6) return 0;
    euler(ch + 3, ch, root, out); return 1;
}
static void horse(const ct_motions *s, const ride_clip *c, float t, const ct_mtx root, list *l) {       /* 0x94D30 */
    static const struct { uint8_t obj, pos, rot; } P[4] = { { 17, 12, 15 }, { 15, 21, 24 }, { 12, 33, 36 }, { 10, 42, 45 } };      /* upper legs; the lower one is obj + 1, rot + 3 */
    static const float KNEE[2][3] = { { 3.9352f, 0, 0 }, { 4.2744f, 0, 0 } };
    const ct_motion *m = ct_motion_find(s, c->motion); float ch[CT_MAX_CH]; ct_mtx b; int i;
    if (!m || ct_motion_eval(s, m, t, 51, ch) < 51) return;
    euler(ch + 3, ch, root, b); euler(ch + 6, O3, M_(b), add(l, 14, 0));
    for (i = 0; i < 4; i++) { float (*u)[3] = add(l, P[i].obj, 0); euler(ch + P[i].rot, ch + P[i].pos, root, u); euler(ch + P[i].rot + 3, KNEE[i >> 1], M_(u), add(l, P[i].obj + 1, 0)); }
}
int ride_parts(const ride_t *r, const ride_in *in, const ct_motions *s, ride_part out[RIDE_MAX]) {
    int k = r->car - 12, i; const uint8_t *o = OBJ[k]; list l; ct_mtx body, base, t; float at[3];
    l.p = out; l.n = 0; ride_body(r, in, body); shift(0, -RIDE_BODY_Y, 0, M_(body), base);              /* the wheels hang on the car, for 13 on the tipped one */
    memcpy(add(&l, o[0], 0), body, sizeof body);
    memcpy(add(&l, o[in->customer ? 6 : 5], 1), body, sizeof body);
    memcpy(add(&l, o[in->lamps < 0 ? 7 : in->lamps ? 8 : 9], 1), body, sizeof body);
    if (k == 0) {
        float a = r->crank * 6.f * DEG; at[0] = 0; at[2] = WHEEL[0][0][1];
        at[1] = in->radius - .7f - (in->sus[0] + in->sus[1]) * .5f;
        turn(r->spin[0], (float)((in->steer[0] + in->steer[1]) >> 1) * A16, at, M_(base), add(&l, o[1], 0));
        at[0] = 0; at[1] = 2.8276f; at[2] = 6.0833f; turn(a, 0, at, M_(body), t); memcpy(add(&l, 1, 0), t, sizeof t);                     /* crank 0x8C800 */
        at[0] = 2.3f; at[1] = 1.43f; at[2] = 0; turn(-a, 0, at, M_(t), add(&l, 4, 0)); at[0] = -2.3f; at[1] = -1.43f; turn(-a, 0, at, M_(t), add(&l, 5, 0));
    }
    if (k == 1) memcpy(add(&l, 1 + (r->hood / 5 > 4 ? 4 : r->hood / 5), 0), body, sizeof body);
    if (k == 2) { static const float H[3] = { 0, 0, 8.5f }; turn(0, 3.14159265f, H, M_(body), t); horse(s, &r->horse, r->horse_t, M_(t), &l); for (i = 0; i < 2; i++) if (bar(s, &r->bar[i], M_(t), out[l.n].m)) add(&l, 19 + i, 0); }
    for (i = k == 0 ? 2 : 0; i < 4; i++) {
        at[0] = WHEEL[k][i][0]; at[1] = in->radius - .7f - in->sus[i] - (k == 2 && i < 2 ? .55f : 0); at[2] = WHEEL[k][i][1];
        turn(r->spin[i >> 1], k == 1 ? (float)in->steer[i] * A16 : 0, at, M_(base), add(&l, o[1 + i], 0));
    }
    return l.n;
}

/* ---------------------------------------------------------------- driver */
void ride_feet(const ride_t *r, const ride_in *in, float at[3]) {
    ct_mtx seat, body, m; ct_driver_seat(r->car, 0, seat); ride_body(r, in, body); ct_mul(M_(seat), M_(body), m); memcpy(at, m[3], 12);
}
int ride_driver(const ride_t *r, const ride_in *in, const ct_motions *s, const float *ground_y, float ch[CT_MAX_CH], int *rig, ct_mtx root) {
    const ct_motion *m = ct_motion_find(s, r->cur.motion), *q; ct_mtx seat, body; float b[CT_MAX_CH]; int n, i;
    if (!m) return 0;
    n = ct_motion_eval(s, m, r->pose_t, CT_MAX_CH, ch); *rig = m->rig;
    if (r->blend >= 0 && (q = ct_motion_find(s, r->next.motion)) != NULL) { i = ct_motion_eval(s, q, r->next.t, CT_MAX_CH, b); if (i < n) n = i; ct_motion_blend(ch, b, r->blend, n, *rig); }
    ct_driver_seat(r->car, 0, seat); ride_body(r, in, body); ct_mul(M_(seat), M_(body), root);
    if (r->car == 13) {                                                                                 /* 0x8F020, 0x8C9B0: feet on the ground, hands on the handle */
        ct_mtx grip; float p[3], h[3]; int j;
        shift(0, 7.8f, -2.856f, M_(root), grip);
        if (ground_y) { float d = root[3][1] - *ground_y; if (d > 8.f) d = 8.f; if (d < -8.f) d = -8.f; shift(0, -d, 0, M_(root), root); }
        for (j = 0; j < 3; j++) p[j] = grip[3][j] - root[3][j];
        for (j = 0; j < 3; j++) h[j] = p[0] * root[j][0] + p[1] * root[j][1] + p[2] * root[j][2];
        ch[16] = h[1]; ch[17] = h[2] + .7f; if (r->mode != 1) { ch[25] = h[1]; ch[26] = h[2] + .7f; }     /* backwards one hand is free */
    }
    return n;
}
