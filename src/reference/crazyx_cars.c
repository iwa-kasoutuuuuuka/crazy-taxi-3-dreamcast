/* 置かれた車 0x86690 と 1-D の降る車 0x61C50。番地は default.xbe。物理は traffic_ref.c の関数をそのまま使う */
#include "crazyx_rush.c"
#include "crazyx_cars.h"
#include "crazyx_cars_tab.h"

void carsInit(CxCars *w, int city) { memset(w, 0, sizeof *w); w->city = city; }
static int catType(Traffic *t, int k) { return rnd(t) % tfCat[k][1] + tfCat[k][0]; }                       /* 85e10 */
static int mixType(Traffic *t, int row) { int k = tfMix[t->city][row][rnd(t) & 15]; return catType(t, k); }        /* 85e30 */
/* 78710: 止まっている車を1台置く。flip=0 なら向きが半分の確率で逆になる */
static TfCar *carPut(Traffic *t, CxCars *w, int type, int wave, int line, TfVec p, int yaw, int flip) {
    int q = rnd(t) << 4, k; TfCar *c;
    if (t->count >= t->maxCars) return 0;
    if (type >= TF_TYPES) { w->skipped++; return 0; }                                /* 27..34: traffic_ref に無い型 */
    if (type >= 24) q &= ~0x8000;
    if ((q & 0x8000) || !t->h || line >= t->h->lines) line = 0;                      /* AC の線 284..288 は .trf に無い: 走り出さずに止まったまま [仮] */
    c = carNew(t, type, line, p); if (!c) return 0;
    k = yaw + (flip ? q & 0x3ff : q & 0x83ff); c->flags |= TF_PARKED | TF_PLACED; c->reason = wave; c->brake = .01f;
    place(t, c, &k); c->flags |= TF_ALIVE; c->pos.y = c->groundY; c->hit.pos = c->pos;
#ifndef TF_NO_TRAILER
    if (type == 24) rushTrailer(t, c);
#endif
    return c;
}
void carsSpawn(Traffic *t, CxCars *w, const float pos[3], const float vel[3], int yaw) {
    TfVec at = t->frame ? t->center : vv(pos[0], pos[1], pos[2]); int k, n, r, first = xcity[w->city][0];
    tfSpawn(t, pos, vel, yaw);
    for (k = 0; k < xcity[w->city][1]; k++) {
        TfVec d = vsub(at, vv(xstart[first+k].pos[0], xstart[first+k].pos[1], xstart[first+k].pos[2])), p; int i = xstart[first+k].first, line = xstart[first+k].line, y, type = -1, flip = 0; float lim = t->radius + 30.f + xstart[first+k].add;
        if (!(vdot(d, d) < lim*lim)) { w->at[k] = 0; continue; }                     /* 離れたら最初から */
        n = w->at[k]; if (n >= xstart[first+k].n) continue;
        w->at[k]++; i += n; p = vv(xcar[i].pos[0], xcar[i].pos[1], xcar[i].pos[2]); y = xcar[i].yaw;
#define ONE(m, l) (r = rnd(t) & (m), r < (l))
        switch (xstart[first+k].kind) {
        case 1: if (ONE(7, 4)) type = mixType(t, 2); break;
        case 2: if (ONE(3, 1)) type = catType(t, 11); break;
        case 3: type = mixType(t, 0); break;
        case 4: if (ONE(7, 6)) type = mixType(t, 0); break;
        case 5: if (ONE(7, 4)) type = mixType(t, 0); break;
        case 6: if (ONE(3, 1)) type = mixType(t, 0); break;
        case 7: if (ONE(7, 1)) type = mixType(t, 0); break;
        case 8: if (ONE(7, 6)) type = catType(t, 8); break;
        case 9: if (ONE(7, 3)) type = catType(t, 8); break;
        case 10: if (ONE(3, 1)) type = catType(t, 8); break;
        case 11: if (ONE(7, 6)) type = catType(t, 13); break;
        case 12: if (ONE(3, 1)) type = catType(t, 13); break;
        case 13: if (ONE(7, 6)) type = t->city == 2 ? 22 : t->city == 1 ? 20 : 19; flip = 1; break;
        case 14: type = catType(t, t->city == 1 ? 16 : 15); flip = 1; break;
        case 15: type = 24; break;
        case 16: if (ONE(7, 4)) type = 24; flip = 1; break;
        case 17: if (n < 4) { if (ONE(7, 6)) type = 9 + n; } else if (ONE(7, 3)) type = catType(t, 8); flip = 1; break;
        case 18: if (!(n & 1) && ONE(7, 6)) {                                        /* 牽く物(出さない)と、次の場所に車 */
            type = catType(t, 17); carPut(t, w, type, k, line, p, y, 1); type = catType(t, 12); if (n + 1 < xstart[first+k].n) { p = vv(xcar[i+1].pos[0], xcar[i+1].pos[1], xcar[i+1].pos[2]); y = xcar[i+1].yaw; } else type = -1; } flip = 1; break;
        case 19: type = catType(t, 18); break;
        default: break;
        }
#undef ONE
        if (type >= 0) carPut(t, w, type, k, line, p, y, flip);
    }
}
static int placedCar(Traffic *t, CxCars *w, TfCar *c) {                              /* 78210 */
    TfVec v0 = c->vel, d = vsub(t->center, c->pos); float lim = t->radius + 30.f; int on = c->reason >= 0 && w->at[c->reason] != 0;
    if (!on) { if (c->reason >= 0) lim *= .7f; if (!(vdot(d, d) < lim*lim)) return 0; }      /* 7825e: 起点が範囲内の間は消さない */
    c->flags |= TF_KEEP; status(t, c); c->flags &= ~TF_KEEP;
    if (c->line) pullOut(t, c);
    c->pos = c->hit.pos; c->vel = c->hit.disp;
    if (c->flags & TF_DYNAMIC) {
        c->vel.y -= .1143333f; c->pos = vadd(c->pos, c->vel);
        if (!onGround(t, c)) return 0;
        if (c->contacts > 0) grip(c);
        c->vel = vmul(c->vel, .9998f); settle(c, vsub(c->vel, v0));
    }
    c->speed = vdot(c->vel, c->o.fwd); c->hit.pos = c->pos; c->hit.disp = c->vel; c->o.near50 = 0; return 1;
}
void carsMove(Traffic *t, CxCars *w) {
    int k;
    for (k = 0; k < t->count; ) {
        TfCar *c = &t->car[t->order[k]]; int ok;
        if (c->owner >= 0) ok = (t->car[c->owner].flags & TF_PLACED) && (t->car[c->owner].flags & TF_PARKED) ? rushTow(t, c) : t->h ? moveTrailer(t, c) : rushTow(t, c);
        else ok = (c->flags & TF_PLACED) && (c->flags & TF_PARKED) ? placedCar(t, w, c) : moveCar(t, c);
        if (ok) k++; else { c->flags &= ~TF_ALIVE; carFree(t, k); }
    }
}
int fallInit(Traffic *t, CxCars *w, TfGround ground, void *user, uint32_t seed) { carsInit(w, 3); if (!rushInit(t, ground, user, seed)) return 0; t->radius = 2000.f; return 1; }
void fallSpawn(Traffic *t, CxCars *w, const float pos[3], const float vel[3], int yaw, int clock) {
    TfVec p = vv(pos[0], pos[1], pos[2]), d = vv(vel[0]*.5f, 0, vel[2]*.5f - .5f), a; TfCar *c;
    t->frame++; t->player = p; t->center = vv(pos[0] + 225.f*sinf(ang(yaw)), pos[1], pos[2] + 225.f*cosf(ang(yaw)));
    if (!clock || --w->timer >= 0) return;
    w->timer = clock == 2 ? 127 : pos[2] <= -8000.f ? (rnd(t) & 7) + 3 : rnd(t) & 15;
    if (d.x == 0 && d.z == 0) d.z = -1.f;
    a = vadd(p, vmul(vnorm(d), 1700.f)); a = vmix(vadd(p, vmul(vnorm(a), 1700.f)), .4f, a, .6f);
    a.x += ((float)rnd(t)*3.0517578e-05f*2.f - 1.f)*200.f; a.z += ((float)rnd(t)*3.0517578e-05f*2.f - 1.f)*170.f; a.y += 300.f;
    c = carPut(t, w, rnd(t) % 7 + 9, -1, 0, a, 0, 0); if (!c) return;
    c->o.angVel.x += ((float)rnd(t)*3.0517578e-05f*2.f - 1.f)*.1f; c->o.angVel.y += ((float)rnd(t)*3.0517578e-05f*2.f - 1.f)*.1f; c->o.angVel.z += ((float)rnd(t)*3.0517578e-05f*2.f - 1.f)*.1f;
    c->hit.disp.z += 10.f; c->vel.z = c->hit.disp.z; c->pos = c->hit.pos = a;
}
