/* 客が乗り降りする間のカメラ。番地は default.xbe。説明: docs/DETAIL.md
 * 元にあって使われない組み合わせは入れていない: 視点 9 の 1番 (8FBD0 915B0)、視点 10 の 1番と 4番 (90360 90C00)、視点 11 (90E70)。 */
#include <math.h>
#include <string.h>
#include "pass_cam.h"
#define P(i) (&c->g->p[c->g->who[i]])
static void local(const PgCar *m, float x, float y, float z, float o[3]) { for (int j = 0; j < 3; j++) o[j] = m->m[3][j] + m->m[0][j] * x + m->m[1][j] * y + m->m[2][j] * z; }
static void put(PassCam *c, const float eye[3], const float target[3]) { memcpy(c->v.eye, eye, 12); memcpy(c->v.target, target, 12); c->v.roll = 0; memset(c->v.eye_v, 0, 12); memset(c->v.target_v, 0, 12); c->v.roll_v = 0; }     /* 15370 の次の 15470 は速さを 0 にする */
static void aim(PassCam *c, const float eye[3], const float target[3]) { memcpy(c->v.eye_goal, eye, 12); memcpy(c->v.target_goal, target, 12); c->v.roll_goal = 0; }     /* 15470 */
static void gain(PassCam *c, float k, float keep) { c->eye_k[0] = c->target_k[0] = k; c->eye_k[1] = c->target_k[1] = keep; }                                          /* 155F0 15610 */
static float flat(float v[3]) { float l; v[1] = 0; l = sqrtf(v[0] * v[0] + v[2] * v[2]); if (l > 0) { v[0] /= l; v[2] /= l; } return l; }                                 /* AA150 */

static void apply(PassCam *c) {                                                                              /* 15D30 */
    PcView *v = &c->v; int j;
    for (j = 0; j < 3; j++) {
        v->eye_v[j] = v->eye_v[j] * c->eye_k[1] + (v->eye_goal[j] - v->eye[j]) * c->eye_k[0]; v->eye[j] += v->eye_v[j];
        v->target_v[j] = v->target_v[j] * c->target_k[1] + (v->target_goal[j] - v->target[j]) * c->target_k[0]; v->target[j] += v->target_v[j];
    }
    v->roll_v = (float)(int)(v->roll_v * .125f + (float)(int16_t)((int)v->roll_goal - (int)v->roll) * .125f); v->roll = (float)(((int)v->roll + (int)v->roll_v) & 0xFFFF);      /* 65536 = 1周、近い側へ */
}
static void begin(PassCam *c, int view, const PgGroup *g, const PcView *now) {
    if (!c->view) { memcpy(c->save_eye, now->eye, 12); memcpy(c->save_target, now->target, 12); c->v = *now; c->eye_k[0] = .43f; c->eye_k[1] = .1f; c->target_k[0] = .78f; c->target_k[1] = .28f; }     /* 91090。それまでは追従カメラの強さ */
    c->view = view; c->var = c->step = c->count = c->who = 0; c->g = g;
}
void pcInit(PassCam *c, PcRay ray, PrpGround ground, void *user) { memset(c, 0, sizeof *c); c->ray = ray; c->ground = ground; c->user = user; c->rng = 1; }
void pcBoard(PassCam *c, const PgGroup *g, const PcView *now) { if (c->view == 0 || c->view == 10) { begin(c, 9, g, now); c->var = g->first > 1; } }
void pcAlight(PassCam *c, const PgGroup *g, const PcView *now) { if (c->view == 0) begin(c, 10, g, now); }

static void back(PassCam *c, float k) { aim(c, c->save_eye, c->save_target); gain(c, k, 0); if (c->g->done) c->view = 0; }      /* 91CA0 91D30。91110: 追従カメラは保存した値のまま待っている */
static void solo(PassCam *c, const PgCar *car) {                                                             /* 912B0 駆け寄る客越しに車を見る */
    const PgPerson *p = P(0); const float *q = p->m[3]; float h, v[3], e[3], t[3], d[3], y; PrpVec at, n; int j;
    v[0] = q[0] - p->home[0]; v[2] = q[2] - p->home[2]; h = sqrtf(v[0] * v[0] + v[2] * v[2]) * .375f; if (!(h >= 0)) h = 0;
    h += 12.5f;
    for (j = 0; j < 3; j++) v[j] = car->m[3][j] - q[j];
    flat(v); for (j = 0; j < 3; j++) e[j] = car->m[3][j] + v[j] * 25.f;
    at.x = e[0]; at.y = e[1]; at.z = e[2];
    e[1] = c->ground(c->user, &at, 10.f, &y, &n) != -1 && fabsf(c->v.eye[1] - y) < 20.f ? y : car->m[3][1] - 2.7f;
    e[1] += h; t[0] = q[0]; t[2] = q[2]; t[1] = q[1] + (h * .4f < 10.f ? 10.f : h * .4f);
    for (j = 0; j < 3; j++) d[j] = e[j] - t[j];
    if (c->ray) c->ray(c->user, t, d, e);
    aim(c, e, t); gain(c, .15f, 0);
    if (p->sub >= 2) { c->count = 0; c->step++; }
}
static void party(PassCam *c, const PgCar *car) {                                                            /* 8FEE0 車を四隅のどれかから見下ろす */
    static const float X[4][2] = { { 45, 35 }, { 45, -35 }, { -45, 35 }, { -45, -35 } };
    float t[3], e[3], d[3], at[3]; int i, j, k;
    local(car, 0, 15, -10, t); c->rng = c->rng * 0x41C64E6Du + 0x3039u; k = (int)(c->rng >> 16 & 3);
    for (i = 0; i < 4; i++, k = (k + 1) & 3) {
        local(car, X[k][0], 10, X[k][1], e); for (j = 0; j < 3; j++) d[j] = e[j] - t[j];
        if (c->ray && c->ray(c->user, t, d, at)) continue;
        put(c, e, t); aim(c, e, t); c->v.eye_v[1] = .25f; c->eye_k[0] = 0; c->eye_k[1] = 1; c->step++; return;       /* ゆっくり上がる */
    }
    c->step = 4;
}
static void last(PassCam *c, const PgCar *car) {                                                             /* 91A10 遅れている人の後ろから */
    const PgGroup *g = c->g; float far = 0, v[3], e[3], t[3], l, y; int i, j, k = 0; PrpVec at, n;
    if (g->state > 3) { c->step = 4; return; }
    for (i = 0; i < g->count; i++) if (P(i)->sub < 4) { for (l = 0, j = 0; j < 3; j++) { float x = car->m[3][j] - P(i)->m[3][j]; l += x * x; } l = sqrtf(l); if (l > far) { far = l; k = i; } }
    if (far < 20.f) { c->step = 4; return; }
    for (j = 0; j < 3; j++) v[j] = P(k)->m[3][j] - car->m[3][j];
    l = flat(v) + 15.f; for (j = 0; j < 3; j++) e[j] = car->m[3][j] + v[j] * l;
    at.x = e[0]; at.y = e[1]; at.z = e[2]; if (c->ground(c->user, &at, 10.f, &y, &n) != -1) e[1] = y;
    e[1] += 10.f; for (j = 0; j < 3; j++) t[j] = car->m[3][j] + car->m[1][j] * 15.f;
    put(c, e, t); aim(c, e, t); c->step++;
}
static void leave(PassCam *c, const PgCar *car, int slow) {                                                  /* 90740 909D0 開くドアの斜め後ろ */
    const PgPerson *p = P(c->who < c->g->count ? c->who : 0); float s = p->fl & 0x4000 ? 1.f : -1.f, e[3], t[3];
    if (slow) { local(car, s * -22.3f, 30, -37.5f, e); local(car, s * 2.f, 8.5f, 3.f, t); } else { local(car, s * -18.f, 30, -45, e); local(car, s * 15.f, 7.5f, -6.5f, t); }
    aim(c, e, t); gain(c, .1f, .4f); c->step++;
}
int pcStep(PassCam *c, const PgCar *car, int busy) {
    const PgGroup *g = c->g; int i, in = 0;
    if (!c->view) return 0;
    if (!busy) { c->view = 0; return 0; }
    apply(c);
    if (c->view == 9 && !c->var) switch (c->step) {
    case 0: if (g->state > 2) c->step++; break;                                                              /* 8FB90 */
    case 1: solo(c, car); break;
    case 2: if (++c->count >= 40) c->step++; break;                                                          /* 8FBB0 */
    default: back(c, .075f);
    }
    else if (c->view == 9) switch (c->step) {
    case 0: party(c, car); break;
    case 1: for (i = 0; i < g->count; i++) in |= P(i)->sub >= 4; if (g->state > 3 || (g->state >= 2 && in) || g->done) c->step++; break;                                /* 90230 */
    case 2: last(c, car); break;
    case 3: for (in = 1, i = 0; i < g->count; i++) in &= P(i)->sub >= 4; if (g->state > 3) c->step = 4; else if (in || g->done) c->step++; break;                       /* 90280 */
    default: back(c, .15f);
    }
    else if (!c->var) {                                                                                      /* 902D0 */
        if (g->state == 9) {
            for (i = 0; i < g->count && !(P(i)->fl & 0x100); i++) { }
            c->who = i < g->count ? i : 0; c->var = g->result == 2 && (g->count > 1 || (P(c->who)->fl & 0x10000)) ? 3 : 2;
        }
    } else switch (c->step) {
    case 0: leave(c, car, c->var == 3); break;
    case 1: if (g->timer < (c->var == 3 ? 40 : 30) || g->done) c->step++; break;                             /* 90E50 90BE0 */
    default: back(c, .075f);
    }
    return c->view != 0;
}
