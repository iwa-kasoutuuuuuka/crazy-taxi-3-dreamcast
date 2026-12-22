/* 1-F の車。出現 0x86690、動き 0x76580(どちらも default.xbe)。車の物理は traffic_ref.c の関数をそのまま使う */
#include "traffic_ref.c"
#include "crazyx_rush.h"
#include "crazyx_rush_tab.h"

int rushInit(Traffic *t, TfGround ground, void *user, uint32_t seed) {
    int i; if (!ground) return 0;
    memset(t, 0, sizeof *t); t->ground = ground; t->user = user; t->seed = seed; t->radius = 10000.f; t->maxCars = TF_MAX;     /* 87476 */
    for (i = 0; i < TF_MAX; i++) t->freeList[i] = (uint8_t)(TF_MAX - 1 - i);
    t->nFree = TF_MAX; return 1;
}
#ifndef TF_NO_TRAILER
static void rushTrailer(Traffic *t, TfCar *c) {        /* 0x4CA40 から線の処理を除いたもの */
    TfCar *a = carNew(t, 25 + (rnd(t) & 1), 0, vadd(c->pos, vmul(c->o.fwd, -132.f))); if (!a) return;
    a->owner = (int)(c - t->car); a->o = c->o; a->hit.o = &a->o; a->normal = c->normal; a->flags |= TF_TRAILER;
}
#endif
void rushSpawn(Traffic *t, const float pos[3], int yaw) {      /* 0x86690: 起点ごとに1フレーム1台、鎖をたどって出す */
    uint32_t *at = t->seg[0][0]; int w;
    if (!t->frame) t->player = t->center = vv(pos[0], pos[1], pos[2]);
    for (w = 0; w < 5; w++) {
        TfVec d = vsub(t->center, vv(xwave[w].pos[0], xwave[w].pos[1], xwave[w].pos[2])); int k = (int)at[w], type, y; TfCar *c;
        if (!(sqrtf(vdot(d, d)) < t->radius + 30.f + xwave[w].add)) { at[w] = 0; continue; }
        if (k >= xwave[w].n) continue;
        at[w]++; k += xwave[w].first;
        if (xwave[w].kind == 22) type = (int)((0x17161617u >> (xrush[k].num & 3)*8) & 255);       /* 86c8a */
        else { const uint8_t *q = tfCat[xwave[w].kind == 20 ? 8 : xwave[w].kind == 21 ? 13 : 7]; type = rnd(t) % q[1] + q[0]; }
        y = ((rnd(t) << 4) & 0x3ff) + xrush[k].yaw;                                                /* 77ea0 */
        c = carNew(t, type, 0, vv(xrush[k].pos[0], xrush[k].pos[1], xrush[k].pos[2])); if (!c) continue;
        c->flags |= TF_PARKED; carReady(t, c); place(t, c, &y); c->hit.pos = c->pos;
#ifndef TF_NO_TRAILER
        if (type == 24) rushTrailer(t, c);
#endif
    }
    t->frame++; t->player = vv(pos[0], pos[1], pos[2]); t->center = vv(pos[0] + 225.f*sinf(ang(yaw)), pos[1], pos[2] + 225.f*cosf(ang(yaw)));
}
static void rushDrive(TfCar *c, TfVec p, TfVec v, int on) {    /* 0x76580 */
    TfVec e = vsub(c->pos, p); float dist = sqrtf(vdot(e, e)), d, m = c->maxAccel, inc; const float s = 4.62963f; int a;       /* 表示80km/h */
    c->target = c->dir > 0 && c->stuck >= 0 ? vadd(p, vmul(v, dist*.05f)) : vmix(c->target, .7f, c->pos, .3f);                /* 自車の行き先を狙う */
    c->flags &= ~TF_PARKED; if (!on || !(dist < 3000.f)) return;
    c->wantSpeed = s; c->steer += steerTo(c, &a); c->flags &= ~TF_BRAKE; c->reason = 0;
    if ((c->hit.hit & 1) && (c->o.lateral > .05f || c->o.lateral < -.1f)) c->hitTimer = 180;
    if (c->hitTimer > 0) { c->hitTimer--; c->accel = c->brake = 0; return; }
    if (c->dir > 0) {
        if (c->accel*2.f > fabsf(c->speed)) c->stuck++; else if (c->stuck > 0) c->stuck--; else if (c->stuck < 0) c->stuck++;
        if (c->stuck > 120) c->dir = -1;
        if (a < 0) a = -a;
        c->reason = a > 0x1000 ? 3 : a > 0xd00 ? 2 : a > 0xa00 ? 1 : 0;
    } else { if (!c->stuck) { c->dir = 1; c->stuck = -180; } c->stuck--; c->reason = 6; }
    d = fabsf(s - c->speed); c->brake = 0; inc = m*.03f; if (inc > .0015f) inc = .0015f;
    if (s >= c->speed) { if (m + m > c->accel) c->accel += inc; }
    else if (d < .6944444f) c->accel *= .5f;
    else { c->accel = 0; if (d > 1.388889f) c->brake = m*.5f; }
    if (m + m < c->accel) c->accel = m;
}
static void rushRoll(TfCar *c) {                       /* 0x16E30。前進中、向きを変えた時の速度は外向きに足す(17046: 速度>=0 なら -0.1 = 0x12D5A8) */
    if (c->steer) {
        float ax = tfType[c->type].axle, r = ax / tanf(ang(c->steer)), s, k; int w = (int)(atan2f(c->speed, fabsf(r)) * R2A); TfVec d;
        if (r < 0) w = -w;
        s = sinf(ang(w)); k = cosf(ang(w)); d = vadd(vmul(vcross(c->o.up, c->o.fwd), ax*s), vmul(c->o.fwd, ax*k - ax));
        c->pos = vadd(c->pos, d); c->vel = vadd(c->vel, vmul(d, c->speed < 0 ? .1f : -.1f)); rotY(&c->o, w);
    }
    c->vel = vadd(c->vel, vmul(c->o.fwd, c->accel));
}
static int rushCar(Traffic *t, TfCar *c, TfVec p, TfVec v, int on) {   /* 0x77820。moveCar と同じで、運転だけ違う */
    TfVec v0 = c->vel;
    if (!(c->flags & TF_TUMBLE) && vdot(c->o.angVel, c->o.angVel) > 9e-6f) c->o.angVel = vv(0, 0, 0);     /* 75c31: この車は当てられても転がらない(印 0x80) */
    status(t, c); if (!(c->flags & TF_ALIVE)) return 0;
    if (!(c->flags & TF_TUMBLE)) rushDrive(c, p, v, on);
    c->pos = c->hit.pos; c->vel = c->hit.disp;
    if (c->flags & TF_DYNAMIC) {
        c->vel.y -= .1143333f;
        if (!(c->flags & TF_TUMBLE) && c->contacts > 0) rushRoll(c);
        c->pos = vadd(c->pos, c->vel);
        if (!onGround(t, c)) return 0;
        if (c->contacts > 0) grip(c);
        c->vel = vmul(c->vel, .9998f); settle(c, vsub(c->vel, v0));
    }
    c->speed = vdot(c->vel, c->o.fwd); c->wheel += c->speed*.2f; if (c->wheel > 6.2831853f) c->wheel -= 6.2831853f; else if (c->wheel < 0) c->wheel += 6.2831853f;
    c->hit.pos = c->pos; c->hit.disp = c->vel; c->o.near50 = 0; return 1;
}
static int rushTow(Traffic *t, TfCar *c) {             /* moveTrailer から線の処理を除いたもの(簡略版) */
    TfCar *a = &t->car[c->owner]; TfVec h, d, n, r; float y;
    if (!(a->flags & TF_ALIVE) || a->type != 24) return 0;
    h = vadd(a->pos, vmul(a->o.fwd, -32.f)); d = c->pos; c->o.angVel = vv(0, 0, 0);
    if (ground(t, c, d, 30.f, &y, &n) != -1) { d.y = y; c->normal = n; c->groundY = y; }
    c->o.fwd = vnorm(vsub(h, d)); d = vsub(vsub(h, vmul(c->o.fwd, 100.f)), c->pos); c->vel = d; c->pos = vadd(c->pos, d);
    r = vnorm(vcross(c->normal, c->o.fwd)); c->o.up = vcross(c->o.fwd, r); c->speed = a->speed; c->wheel = a->wheel;
    c->flags = (c->flags & ~TF_BRAKE) | (a->flags & TF_BRAKE); c->hit.pos = c->pos; c->hit.disp = c->vel; return 1;
}
void rushMove(Traffic *t, const float pos[3], const float vel[3], int on) {
    TfVec p = vv(pos[0], pos[1], pos[2]), v = vv(vel[0], vel[1], vel[2]); int k;
    for (k = 0; k < t->count; ) { TfCar *c = &t->car[t->order[k]]; if (c->owner >= 0 ? rushTow(t, c) : rushCar(t, c, p, v, on)) k++; else { c->flags &= ~TF_ALIVE; carFree(t, k); } }
}
