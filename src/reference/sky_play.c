/* sky_play.c - sky_play.h を見る */
#include <string.h>
#include "sky_play.h"

void skyRecord(CxEvents *e, uint32_t tick, const Fly *f, const Boats *b, int32_t *was) {
    if (!tick) *was = -1;
    if (*was == -1 && f->timer != -1) cxeAdd(e, tick, CXE_HELI); else if (*was != -1 && f->timer == -1) cxeAdd(e, tick, CXE_HELI_OFF);
    *was = f->timer; if (f->plane && f->aim) cxePoint(e, tick, f->aim == 2 ? CXE_TURN : CXE_PLANE, f->point);
    if (tick && b && b->city && b->timer == 1) cxeAdd(e, tick, CXE_SHIP);
}
static void fill(SkyKey *k, int32_t step, const Fly *f, const Boats *b) { k->step = step; k->plane = f->plane; k->frame = f->frame; k->seed = f->seed; memcpy(k->f, f, sizeof k->f); memcpy(k->b, b, sizeof k->b); }
void skyKeep(SkyKept *r, uint32_t step, const Fly *f, const Boats *b) {
    if (!r->k || r->cap < 1) return;
    if (r->n >= r->cap) { r->head = (r->head + 1) % r->cap; r->n--; }
    fill(&r->k[(r->head + r->n++) % r->cap], (int32_t)step, f, b);
}
const SkyKey *skyFrom(const SkyKept *r, uint32_t first) {
    int i; for (i = r->n - 1; i >= 0; i--) { const SkyKey *k = &r->k[(r->head + i) % r->cap]; if ((uint32_t)k->step <= first + 1) return k; }
    return NULL;
}
_Static_assert(sizeof(SkyKey) == 512 && sizeof(int32_t) == sizeof(float), "RPYK of the replay files: another shape needs another version there");
static int real(const float *f, int n) { uint32_t u; while (n--) { memcpy(&u, f++, 4); if ((u & 0x7f800000u) == 0x7f800000u || !(f[-1] > -2e6f && f[-1] < 2e6f)) return 0; } return 1; }
static int within(const int32_t *v, int n) { while (n--) { if (*v < -400000000 || *v > 400000000) return 0; v++; } return 1; }
int skyKeyOk(const SkyKey *k, int city) {
    Fly f; Boats b, z; if (city < 0 || city > 2 || k->step < 0 || k->step > 0x1000000 || k->plane < 0 || k->plane > 1) return 0;
    memset(&f, 0, sizeof f); memcpy(&f, k->f, sizeof k->f); boatInit(&z, city); b = z; memcpy(&b, k->b, sizeof k->b);
    return f.city == city && f.timer >= -1 && f.timer <= k->step && f.air.seg >= 0 && f.air.seg <= k->step && real(f.pos, 3) && real(f.vel, 3) && real(&f.lift, 1) && within(f.rot, 3) && within(f.rate, 2) && within(&f.rotor, 1)
        && real(&f.air.t, 1) && real(f.air.key[0], 48) && real(f.air.last, 3) && real(f.air.dir, 3) && real(f.air.coef[0], 12) && within(f.air.pose, 3)
        && b.city == city && b.first == z.first && b.n == z.n && real(b.moved[0], BOAT_PUSH * 2) && real(b.at, 3) && real(b.vel, 3) && real(&b.turn, 1) && real(&b.throttle, 1) && real(&b.screw, 1) && within(b.rot, 3) && within(&b.angle, 1) && b.timer >= 0 && b.timer <= k->step;
}
static void take(SkyPlay *p) {
    int i;
    if (p->keys >= p->cap) { for (i = 0; i < p->cap / 2; i++) p->key[i] = p->key[i * 2]; p->keys = p->cap / 2; p->every *= 2; }      /* 普通の記録(8分)では起きない。以後、戻した時に飛行機の道筋が少し変わりうる */
    fill(&p->key[p->keys++], p->at, &p->f, &p->b);
}
static void back(SkyPlay *p, int n) {                       /* n ステップを済ませた所か、それより前の、最も近い所へ */
    int lo = 0, hi = p->keys; const FlyPath rail = p->f.rail;       /* コースターの客はカメラで決まるので、戻さない */
    while (lo < hi) { int m = (lo + hi) >> 1; if (p->key[m].step <= n) lo = m + 1; else hi = m; }
    if (!lo) { const int again = p->at > 0; flyInit(&p->f, p->city, p->seed); boatInit(&p->b, p->city); if (again) p->f.rail = rail; p->at = 0; return; }
    { const SkyKey *k = &p->key[lo - 1]; p->at = k->step; p->f.plane = k->plane; p->f.frame = k->frame; p->f.seed = k->seed; memcpy(&p->f, k->f, sizeof k->f); memcpy(&p->b, k->b, sizeof k->b); }
}
static void note(SkyPlay *p, int k, int id, int at) { if (p->evs < SKY_EVENTS) { p->ev[p->evs].step = k; p->ev[p->evs].at = (uint16_t)at; p->ev[p->evs++].id = (uint16_t)id; } }
static void one(SkyPlay *p, const float car[3], const float ahead[3], int below, const float eye[3]) {
    const int k = ++p->at, heli = p->f.timer, seg = p->f.air.seg, had = p->f.plane; int lo = 0, hi = p->evs, change = 0, aim = 0;
    p->f.told = p->b.told = 0;
    if (k <= p->known) {
        p->f.told = heli == -1 ? 1 : 2; p->b.told = 1;
        while (lo < hi) { int m = (lo + hi) >> 1; if (p->ev[m].step < k) lo = m + 1; else hi = m; }
        for (; lo < p->evs && p->ev[lo].step == k; lo++) { if (p->ev[lo].id == CXE_HELI) p->f.told = 2; else if (p->ev[lo].id == CXE_HELI_OFF) p->f.told = 1; else if (p->ev[lo].id == CXE_SHIP) p->b.told = 2; else { aim = p->ev[lo].id == CXE_TURN ? 2 : 1; memcpy(p->f.point, p->w + p->ev[lo].at, 12); } }
        if (p->w) { p->f.told |= 4; p->f.aim = aim; }
    }
    flyStep(&p->f, car, ahead, below, eye); boatStep(&p->b, car);
    if ((heli == -1) != (p->f.timer == -1)) { change = 1; if (k > p->known) note(p, k, heli == -1 ? CXE_HELI : CXE_HELI_OFF, 0); }
    if (p->city && p->b.timer == 1 && k > 1) { change = 1; if (k > p->known) note(p, k, CXE_SHIP, 0); }
    if (p->f.air.seg != seg || p->f.plane != had) change = 1;
    if (k > p->known) p->known = k;
    p->horn |= p->b.horn;
    if ((!p->keys || p->key[p->keys - 1].step < k) && ((change && p->every == SKY_EVERY) || k - (p->keys ? p->key[p->keys - 1].step : 0) >= p->every)) take(p);
}
int skyOpen(SkyPlay *p, int city, uint32_t seed, uint32_t first, const uint32_t *ev, int n, const SkyKey *from, void *mem, size_t bytes, void (*idle)(void)) {
    static const float far_[3] = { 1e6f, 0, 1e6f }, up[3] = { 0, 1e6f, 0 }, z[3] = { 0, 0, 1.f }; int i;
    memset(p, 0, sizeof *p); if (!mem || city < 0 || city > 2 || (first > 0x20000 && !from)) return 0;
    p->city = city; p->seed = seed; p->key = mem; p->cap = (int32_t)(bytes / sizeof(SkyKey)); if (p->cap > SKY_KEYS) p->cap = SKY_KEYS;
    if (p->cap < 2) return 0;
    p->every = SKY_EVERY;
    if (ev && n > 0 && cxeOk(ev, n)) {
        for (i = 0; i < n; i++) { const int id = (int)(ev[i] & 255); if (id >= CXE_HELI && id <= CXE_TURN && (!from || (int)(ev[i] >> 8) + 1 > from->step)) note(p, (int)(ev[i] >> 8) + 1, id, i + 1); i += CXE_MORE(id); }
        p->w = ev;
        p->known = 0x7fffffff;
    }
    back(p, 0);
    if (from) { p->key[0] = *from; p->keys = 1; back(p, from->step); }
    if (first) {                                            /* 残っていない初めの部分 */
        if (p->w) while (p->at < (int)first) { one(p, far_, z, 0, up); if (idle && !(p->at & 511)) idle(); }
        else for (; p->at < (int)first; p->at++) { if (idle && !(p->at & 511)) idle(); p->f.told = 1 | 8; p->b.told = 1; flyStep(&p->f, far_, z, 0, up); boatStep(&p->b, far_); }      /* 飛行機は first から新しく飛ぶ */
        if (p->known < p->at) p->known = p->at;
        if (!p->keys || p->key[p->keys - 1].step < p->at) take(p);
    }
    return 1;
}
void skyGo(SkyPlay *p, uint32_t tick, const float car[3], const float ahead[3], int below, const float eye[3], Fly *f, Boats *b) {
    static const float up[3] = { 0, 1e6f, 0 }; const int n = (int)tick + 1, forward = n > p->at;
    p->horn = 0; if (b && forward && p->at) memcpy(p->b.moved, b->moved, sizeof b->moved);
    if (!forward) back(p, n);
    while (p->at < n) one(p, car, ahead, below, p->at == n - 1 ? eye : up);
    if (!forward) p->horn = 0;
    *f = p->f; f->told = 0; if (b) { memcpy(b, &p->b, offsetof(Boats, hit)); b->told = 0; }
}
