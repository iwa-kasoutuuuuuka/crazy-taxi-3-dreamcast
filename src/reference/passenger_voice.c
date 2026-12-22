/* 客と運転手の声の選び方 (default.xbe 0x826F0-0x82B60, 0x8AB30-0x8C630)。番号だけを選び、鳴らすのは src/dc/voice.c。説明: docs/PASSENGER.md */
#include "passenger_ref.h"
#include "passenger_vtab.h"
extern const uint8_t pgKind[107];
typedef const uint16_t Tab[2]; typedef const uint32_t Pair[2];
#define P(i) (&g->p[g->who[i]])

uint32_t pgRand(PgWorld *w) { w->rng = w->rng * 0x41C64E6Du + 0x3039u; return (w->rng >> 16) & 0x7FFF; }      /* 965E0 の式。元は乱数が3系統ある */
void pgEmit(PgWorld *w, int op, int slot, int seat, uint32_t id, uint32_t id2, const float *at) {
    PgEvent *e; if (w->nev >= PG_EVENTS) { w->lost++; return; }
    e = &w->ev[w->nev++]; e->op = (uint8_t)op; e->slot = (uint8_t)slot; e->seat = (uint8_t)seat; e->special = (uint8_t)w->special; e->id = id; e->id2 = id2; e->at = at;
}
static uint32_t one(Tab t, uint32_t r) { return t[1] ? VI[t[0] + r % t[1]] : 0; }
static uint32_t pick(PgWorld *w, Tab t) { return one(t, pgRand(w)); }
static Pair *grp(Tab t, uint32_t r) { return (Pair *)VG[t[1] ? t[0] + r % t[1] : 0]; }
static void put(PgWorld *w, int i, uint32_t id, int delay, int seat, const float *at) { w->pend[i].id = id; w->pend[i].delay = delay; w->pend[i].seat = (uint8_t)seat; w->pend[i].at = at; w->pend[i].is3d = at != 0; }
static void drv(PgWorld *w, uint32_t id) { if (id) pgEmit(w, PG_EV_DRIVER, 0, 0, id, 0, 0); }
static void stop(PgWorld *w, int mask) { pgEmit(w, PG_EV_STOP, 0, 0, (uint32_t)mask, 0, 0); }
static void wait(PgWorld *w) { pgEmit(w, PG_EV_WAIT, 0, 0, 0, 0, 0); }
static void flush(PgWorld *w, const PgGroup *g, int n) {                                                     /* 82B60, 82870 */
    int i, j, t = 0;
    w->special = P(0)->type == 106;
    for (i = 0; i < n - 1; i++) for (j = i + 1; j < n; j++) if (w->pend[i].delay > w->pend[j].delay) { PgPend x = w->pend[i]; w->pend[i] = w->pend[j]; w->pend[j] = x; }
    for (i = 0; i < n; i++) {
        if (w->pend[i].delay != t) { pgEmit(w, PG_EV_DELAY, 0, 0, (uint32_t)(w->pend[i].delay - t), 0, 0); t = w->pend[i].delay; }
        if (w->pend[i].id && w->pend[i].id != 0xFFFFFFFFu) pgEmit(w, w->pend[i].is3d ? PG_EV_PASS3D : PG_EV_PASS, i, w->pend[i].seat, w->pend[i].id, 0, w->pend[i].at);
    }
    w->special = 0;
}
static int kind(const PgGroup *g, const PgPerson *p) { return pgKind[p->type] + (g->fl & 0x100 ? 4 : 0); }

void pvStreet(PgWorld *w, PgPerson *p, int what) {
    int k = pgKind[p->type]; uint32_t id = 0;
    if (what == PV_EVADE) id = pick(w, V_EVADE[k]);
    else if (what == PV_NOTICE) { if (p->index > 1) return; id = pick(w, p->index ? V_NOTICE1[k] : V_NOTICE0[k]); }
    else { uint32_t r = pgRand(w); if (p->index > 1) return; id = one(p->index ? V_LEFT1[k] : V_LEFT0[k], r); }
    if (id) { w->special = p->type == 106; pgEmit(w, PG_EV_WORLD, 0, 0, id, 0, p->m[3]); w->special = 0; }
}
int pvPlaceNamed(const PgWorld *w, int dest) { return V_PLACE[w->city][dest][0] != 0; }
void pvDest(PgWorld *w, PgGroup *g) {
    int k = kind(g, P(0)), n = g->count, i; const uint32_t *t = V_PLACE[w->city][g->dest]; uint32_t id = 0;
    if (t[0] || k < 4) { id = t[k + 1]; if (id && !(pgRand(w) & 3)) id = 0; }
    if (!id) id = pick(w, V_DEST[k]);
    put(w, 0, id, 0, P(0)->seat, 0);
    if (n > 1) { Pair *q = grp(G_DEST[k], pgRand(w)); for (i = 0; i < n - 1; i++) put(w, i + 1, q[i][0], (int)q[i][1], P(i + 1)->seat, 0); }
    flush(w, g, n); wait(w);
}
/* 先頭の人は first、ほかは2人組なら other を delay 遅れで、3人以上は組の表 */
static void party(PgWorld *w, PgGroup *g, Tab first, Tab other, int delay, Tab group, int64_t fixed) {
    int i, n = g->count; Pair *q = 0;
    if (n > 2) q = grp(group, fixed >= 0 ? (uint32_t)fixed : pgRand(w));
    for (i = 0; i < n; i++) {
        PgPerson *p = P(i); uint32_t r = fixed >= 0 ? (uint32_t)fixed : (!p->index || n <= 2) ? pgRand(w) : 0;
        if (!p->index) put(w, i, one(first, r), 0, p->seat, 0);
        else if (n <= 2) put(w, i, one(other, r), delay, p->seat, 0);
        else { put(w, i, q[0][0], (int)q[0][1], p->seat, 0); q++; }
    }
    flush(w, g, n); wait(w);
}
void pvScare(PgWorld *w, PgGroup *g, int e) {
    uint32_t r = pgRand(w); int k = kind(g, P(0)); if (w->car.pass_talks || e < 0) return;
    if (e == 2) { put(w, 0, one(V_SCARE[k * 4 + 2], r), 0, 0, 0); put(w, 1, one(V_SCARE[k * 4 + 3], r), 5, 0, 0); flush(w, g, 2); wait(w); return; }
    party(w, g, V_SCARE[k * 4 + e], V_SCARE2[k * 2 + e], 5, G_SCARE[k * 2 + e], r);
}
void pvPoint(PgWorld *w, PgGroup *g, int dir) { int k = kind(g, P(0)); stop(w, 2); party(w, g, V_POINT[k * 8 + dir], V_POINT2[k], 0, G_POINT[k], -1); }
void pvTip(PgWorld *w, PgGroup *g, int t) {
    uint32_t r = pgRand(w); int k = kind(g, P(0)); t = t < 0 ? 0 : t > 2 ? 2 : t; if (w->car.pass_talks) return;
    party(w, g, V_TIP[k * 4 + t], V_TIP2[k * 3 + t], 10, G_TIP[k * 3 + t], r);
}
void pvLate(PgWorld *w, PgGroup *g, int what) {
    int k = kind(g, P(0)), i, n = g->count;
    if (what == 0) { stop(w, 2); party(w, g, V_LATE[k * 2], V_LATE2[k * 2], 20, G_LATE[k * 2], -1); }
    else if (what == 1) { uint32_t r = pgRand(w); if (w->car.pass_talks) return; party(w, g, V_LATE[k * 2 + 1], V_LATE2[k * 2 + 1], 30, G_LATE[k * 2 + 1], r); }
    else {
        stop(w, 2);
        if (n == 1 && k >= 4) put(w, 0, pick(w, V_FLEE4[k & 3]), 0, 0, 0);
        else { Pair *q = grp(G_FLEE[k], pgRand(w)); for (i = 0; i < n; i++) put(w, i, q[i][0], (int)q[i][1], P(i)->seat, 0); }
        flush(w, g, n); wait(w);
    }
}
void pvDriver(PgWorld *w, int what, int solo) {
    int d = w->driver; drv(w, pick(w, what == PV_D_DEST ? D_DEST[d * 2 + (solo != 0)] : what == PV_D_POINT ? D_POINT[d] : what == PV_D_SCARE ? D_SCARE[d] : D_TIP[d]));
}
void pvBump(PgWorld *w, int k) { uint32_t r = pgRand(w); if (!w->car.driver_talks && k >= 0 && k < 3) drv(w, one(D_BUMP[w->driver * 3 + k], r)); }
void pgDriverTalk(PgWorld *w, int empty) {
    uint32_t id; if (empty) { if (!w->aboard) drv(w, pick(w, D_EMPTY[w->driver])); return; }
    id = pick(w, D_AAE00[w->driver]);
    if (w->driver == 6 && id == 0x2000044) { PgGroup *g = w->aboard; id = g && g->count == 1 ? 0x2000044u | (~(P(0)->fl >> 10) & 1) : 0x2000046u; }
    drv(w, id);
}
void pvAlight(PgWorld *w, PgGroup *g, int crazy) {                                                           /* 8BBC0 8BE90 8C170 8C3B0 8C460 */
    PgPerson *a = P(0); int k = kind(g, a), d = w->driver, n = g->count, i, known = a->type >= 60 && !(g->fl & 0x100); const uint32_t *t; Pair *q, *q2; uint32_t r, r2, id;
    t = a->type >= 60 ? T_SLOW[a->type - 60] : T_SLOW[0];
    stop(w, 3);
    if (g->result == 0) {
        drv(w, pick(w, D_SPEEDY[d])); wait(w); r = pgRand(w); r2 = pgRand(w);
        if (known) { Pair *s = r2 & 1 ? T_SPEEDYA : T_SPEEDYB; id = s[a->type - 60][pgRand(w) & 1]; } else id = one(V_SPEEDY[k], r); put(w, 0, id, 0, 0, a->hip);
        if (n <= 1) { flush(w, g, 1); wait(w); drv(w, pick(w, D_SPEEDY1[d])); return; }
        q = grp(G_SPEEDYA[k], pgRand(w)); q2 = grp(G_SPEEDYB[k], pgRand(w));
        for (i = 0; i < n - 1; i++) put(w, i + 1, q[i][0], (int)q[i][1] + 60, P(i + 1)->seat, 0);
        flush(w, g, n); wait(w); drv(w, pick(w, D_SPEEDYG[d])); wait(w);
        for (i = 0; i < n - 1; i++) put(w, i + 1, q2[i][0], (int)q2[i][1], 0, P(i + 1)->hip);                 /* 元もここでは鳴らし始めない(次の 82B60 まで表に残るだけ) */
    } else if (g->result == 1) {
        drv(w, pick(w, D_NORMAL[d])); wait(w);
        if (n <= 1) { put(w, 0, pick(w, V_NORMAL[k]), 0, 0, a->hip); flush(w, g, 1); wait(w); drv(w, pick(w, D_NORMAL1[d])); return; }
        q = grp(G_NORMALA[k], pgRand(w)); q2 = grp(G_NORMALB[k], pgRand(w)); id = pick(w, V_NORMAL[k]);
        if (n == 2) { put(w, 0, id, 0, 0, a->hip); flush(w, g, 1); }
        else { put(w, n - 1, id, 0, 0, a->hip); for (i = 0; i < n - 1; i++) put(w, i, q[i][0], (int)q[i][1] + 40, P(i + 1)->seat, 0); flush(w, g, n); }
        wait(w); drv(w, pick(w, D_NORMALG[d])); wait(w);
        for (i = 0; i < n - 1; i++) put(w, i, q2[i][0], (int)q2[i][1], P(i + 1)->seat, 0);
        flush(w, g, n - 1);
    } else if (crazy && n > 1) {
        drv(w, pick(w, D_SLOWG[d])); wait(w); r = pgRand(w); put(w, 0, known ? t[r & 1] : one(V_SLOWX[k], r), 0, 0, a->hip);
        q = grp(G_SLOWA[k], pgRand(w)); for (i = 0; i < n - 1; i++) put(w, i + 1, q[i][0], (int)q[i][1] + 60, P(i + 1)->seat, 0);
        flush(w, g, n); wait(w); drv(w, pick(w, D_SLOWG2[d])); wait(w);
        q = grp(G_SLOWB[k], pgRand(w)); for (i = 0; i < n - 1; i++) put(w, i, q[i][0], (int)q[i][1], P(i + 1)->seat, 0);
        flush(w, g, n - 1);
    } else if (crazy) { put(w, 0, pick(w, V_SLOWX[k]), 0, 0, a->hip); flush(w, g, 1); wait(w); drv(w, pick(w, D_SLOWX[d])); }
    else {
        drv(w, pick(w, D_SLOW[d])); wait(w); r = pgRand(w); put(w, 0, known ? t[r & 1] : one(V_SLOW[k], r), 0, 0, a->hip); flush(w, g, 1);
        if (D_SLOW2[d][1]) { wait(w); drv(w, pick(w, D_SLOW2[d])); }
    }
}
