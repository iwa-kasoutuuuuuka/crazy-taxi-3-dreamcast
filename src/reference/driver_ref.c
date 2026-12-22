/* 運転手の身振り。番地は default.xbe。説明: docs/DETAIL.md */
#include <math.h>
#include <string.h>
#include "driver_ref.h"
#include "driver_vtab.h"
extern const uint8_t pgKind[107];
#define NONE 0xFFFFFFFFu
#define P(i) (&g->p[g->who[i]])
static const uint32_t LOOK[8] = { 0x9D5D0, 0x9E564, 0xA3424, 0xA13A8, 0xA03D8, 0xA2364, 0xA4354, 0x9F480 };        /* 1B45F0 団体を1人ずつ見る */
static const uint32_t TURN[2][8] = { { 0x28638, 0x28E60, 0x2C164, 0x2ABC4, 0x2A004, 0x2B680, 0x2CA90, 0x2973C }, { 0x2D4C0, 0x2E7EC, 0x34AC0, 0x32184, 0x30D04, 0x335B4, 0x35DEC, 0x2FAB4 } };     /* 1B46D8 1B46B8 */

static void play(DrMan *d, uint32_t m, float t, float blend) {                                               /* 960F0。speed は残る */
    if (blend > 0 && d->motion != NONE) { d->next = m; d->next_time = t; d->blend = 0; d->step = 1.f / blend; d->blending = 1; }
    else { d->motion = m; d->time = t; d->blending = 0; }
    d->done = 0;
}
static void advance(DrMan *d) {                                                                              /* 95F00 */
    int n;
    if (d->motion == NONE) return;
    if (d->blending) { d->blend += d->step; if (d->blend >= 1) { d->motion = d->next; d->time = d->next_time; d->blending = 0; } return; }
    if ((n = d->frames(d->user, d->motion)) < 1) { d->done = 1; return; }
    if (!d->done) d->time += d->speed;
    if (d->time >= (float)(n - 1)) { d->done = 1; d->time = (float)(n - 1); }                                /* 運転手の速さは負にならない */
}
static void go(DrMan *d, int state) { d->state = state; d->sub = 0; }
static float limit(float t, float lo, float hi) { return t > hi ? hi : t < lo ? lo : t; }
static float wheel(int steer, int back) { return back ? limit(30.f - (float)steer * .006893382f, .1f, 58.9f) : limit(20.f - (float)steer * .004595588f, .1f, 38.9f); }     /* 8CB30 8CB80 */
static int bearing(const PgCar *c, const float *q) {                                                         /* 8CF50: 車の向きから見た角度。車のX軸の側が正 */
    float f[2] = { c->m[2][0], c->m[2][2] }, v[2] = { q[0] - c->m[3][0], q[2] - c->m[3][2] }, l = sqrtf(f[0] * f[0] + f[1] * f[1]), k = v[0] * v[0] + v[1] * v[1], a; int r;
    if (l > 0) { f[0] /= l; f[1] /= l; }
    if (k < 1e-6f) { v[0] = f[0]; v[1] = f[1]; } else { k = 1.f / sqrtf(k); v[0] *= k; v[1] *= k; }
    a = f[0] * v[0] + f[1] * v[1]; r = (int)(acosf(a > 1 ? 1 : a < -1 ? -1 : a) * 10430.378f);
    return v[0] * c->m[0][0] + v[1] * c->m[0][2] < 0 ? -r : r;
}
static int dir8(const PgCar *c, const float *q) { return ((bearing(c, q) + 0x1000) >> 13) & 7; }
static float headTime(int a) { return a > 0 ? limit((float)(0x6150 - a) * .001204239f, 0, 1e9f) : limit(30.f - (float)a * .001410504f, 30.f, 59.f); }       /* A52AC の時刻 = 首の向き */

/* ---- 乗る時のあいさつ (8BA80) */
static uint32_t pick(PgWorld *w, const uint16_t t[2]) { uint32_t r = pgRand(w); return t[1] ? DV_ID[t[0] + r % t[1]] : 0; }
static void hello(PgWorld *w, const PgGroup *g) {
    int n = g->count, i, j, up = 0, k = pgKind[P(0)->type] + (g->fl & 0x100 ? 4 : 0), mood, t = 0; const uint32_t *q; uint32_t id;
    for (i = 0; i < n; i++) up += (P(i)->fl & 0x2000) != 0;                                                  /* よけさせられた人が半分より多ければ怒っている (9DE00) */
    mood = up > n / 2 ? 2 : 1;
    pgEmit(w, PG_EV_STOP, 0, 0, 3, 0, 0);
    if (n < 2) {
        if ((id = pick(w, DV_SOLO[w->driver][mood])) != 0) pgEmit(w, PG_EV_DRIVER, 0, 0, id, 0, 0);
        pgEmit(w, PG_EV_WAIT, 0, 0, 0, 0, 0);
        w->special = P(0)->type == 106; if ((id = pick(w, DV_ONE[k][mood])) != 0) pgEmit(w, PG_EV_PASS3D, 0, 0, id, 0, P(0)->hip);
        w->special = 0; return;
    }
    { const uint16_t *s = DV_MANY[k][mood]; uint32_t r = pgRand(w); int ord[PG_PARTY]; q = DV_GROUP[s[1] ? s[0] + r % s[1] : 0];
      if ((id = pick(w, DV_PARTY[w->driver][mood])) != 0) pgEmit(w, PG_EV_DRIVER, 0, 0, id, 0, 0);
      pgEmit(w, PG_EV_WAIT, 0, 0, 0, 0, 0);
      for (i = 0; i < n; i++) ord[i] = i;
      for (i = 0; i < n - 1; i++) for (j = i + 1; j < n; j++) if ((int)q[2 * ord[i] + 1] > (int)q[2 * ord[j] + 1]) { int x = ord[i]; ord[i] = ord[j]; ord[j] = x; }     /* 82870 の並べ替え */
      w->special = P(0)->type == 106;
      for (j = 0; j < n; j++) { i = ord[j]; if ((int)q[2 * i + 1] != t) { pgEmit(w, PG_EV_DELAY, 0, 0, q[2 * i + 1] - (uint32_t)t, 0, 0); t = (int)q[2 * i + 1]; } if (q[2 * i] && q[2 * i] != NONE) pgEmit(w, PG_EV_PASS3D, i, 0, q[2 * i], 0, P(i)->hip); }
      w->special = 0; }
}

/* ---- 状態 4: 乗る客を見る (1B473C) */
static int aboard4(const PgGroup *g, const PgPerson *p) { return g->state > 3 || (g->state == 3 && p->sub >= 4); }       /* もう車に飛び乗っている */
static void board(DrMan *d, PgWorld *w, const PgGroup *g, const float *eye) {
    int i, k; float t;
    if (!g && d->sub && d->sub != 10 && d->sub != 7 && d->sub != 8) { go(d, DR_STEER); return; }             /* 元は客が消えることを考えていない */
    switch (d->sub) {
    case 0:                                                                                                  /* 8DB30 */
        if (!g) { d->sub = 7; break; }
        if (g->state != 3) { if (g->state > 3) go(d, DR_STEER); break; }
        d->sub = g->first <= 1 ? 7 : 1; if (d->voices) hello(w, g);
        break;
    case 1:                                                                                                  /* 8DC10 団体: 8方向に分ける */
        memset(d->seen, 0, sizeof d->seen); for (i = 0; i < g->count; i++) d->seen[dir8(&w->car, P(i)->m[3])]++;
        d->look = d->who = 0; d->sub++; break;
    case 2: {                                                                                                /* 8DCA0 人の居る方向を順に見る */
        int c = d->look; do { k = (12 - c) & 7; c++; } while (c < 8 && !d->seen[k]);
        d->look = c; if (c > 8 || d->seen[k] <= 0) { d->sub = 4; break; }
        if (!d->who) { play(d, LOOK[k], 0, 0); d->who++; } else play(d, LOOK[k], 45, 8);
        d->speed = 1.25f; d->sub++; break; }
    case 3: if (!d->blending && d->time >= 55) d->sub--; if (!d->frames(d->user, d->motion)) d->sub = 5; break;      /* 8DD70 */
    case 4: if (d->done) d->sub++; break;
    case 5: {                                                                                                /* 8DDB0 一番遠い人へ首を向ける */
        float b = 0, e; k = -1; for (i = 0; i < g->count; i++) { const float *q = P(i)->m[3], *c = w->car.pos; e = (c[0] - q[0]) * (c[0] - q[0]) + (c[1] - q[1]) * (c[1] - q[1]) + (c[2] - q[2]) * (c[2] - q[2]); if (e > b) { b = e; k = i; } }
        if (k < 0) { go(d, DR_STEER); break; }
        play(d, 0xA52AC, headTime(bearing(&w->car, P(k)->m[3])), 10); d->who = k; d->speed = 0; d->sub++; break; }
    case 6:                                                                                                  /* 8DF80 */
        t = 0; if (d->who >= g->count) { go(d, DR_STEER); break; }
        if (!d->blending) { t = (headTime(bearing(&w->car, P(d->who)->m[3])) - d->time) * .1f + d->time; play(d, 0xA52AC, t, 5); d->speed = 0; }
        if (aboard4(g, P(d->who))) { play(d, t < 30 ? 0x37E70 : 0x3865C, 0, 10); d->speed = 1; d->sub = 10; }
        break;
    case 7:                                                                                                  /* 8E0E0 1人: 体ごと向く */
        if (g) { play(d, TURN[g->result ? 1 : 0][dir8(&w->car, P(0)->m[3])], 0, 10); d->sub++; } else { play(d, TURN[0][dir8(&w->car, eye)], 0, 10); d->sub = 10; }
        d->speed = 1.25f; break;
    case 8:                                                                                                  /* 8E1A0 */
        if (!d->done) break;
        if (!g) { go(d, DR_STEER); break; }
        if (aboard4(g, P(0)) || (g->state == 3 && P(0)->sub >= 3)) k = (P(0)->fl & 0x4000) != 0; else k = bearing(&w->car, P(0)->m[3]) > 0;
        play(d, k ? 0x37168 : 0x37800, 0, 10); d->speed = 0; d->sub++; break;
    case 9:                                                                                                  /* 8E260 客の動きに合わせて首を回す */
        if (!d->blending) { int n = d->frames(d->user, d->motion); t = (float)(n * bearing(&w->car, P(0)->m[3])) / (d->motion == 0x37168 ? 15045.f : 11686.f); if (t < 0) t = 0; else if (t >= (float)n) t = (float)n - 1; d->speed = 0; d->time += (t - d->time) * .1f; }
        if (aboard4(g, P(0))) { play(d, d->motion == 0x37168 || d->next == 0x37168 ? 0x37E70 : 0x3865C, 0, 0); d->speed = 1; d->sub++; }
        break;
    case 10: if (d->done) go(d, DR_STEER); break;                                                            /* 8E670 */
    }
}
static void events(DrMan *d, const PgWorld *w) {                                                             /* 8D590 8D690 8D6B0 8D750 8D7C0 */
    int i;
    for (i = 0; i < w->nev; i++) {
        const PgEvent *e = &w->ev[i];
        switch (e->op) {
        case PG_EV_BOARD: go(d, DR_BOARD); break;
        case PG_EV_TIP: go(d, DR_TIP); break;
        case PG_EV_FAREWELL: go(d, DR_BYE); d->bye = e->id; d->after = e->id2; break;
        case PG_EV_LATE: go(d, DR_LATE); break;
        case PG_EV_NUDGE: go(d, DR_NUDGE); d->who = e->slot & 1; break;
        }
    }
}

void drInit(DrMan *d, int (*frames)(void *, uint32_t), void *user) {
    memset(d, 0, sizeof *d); d->frames = frames; d->user = user; d->next = d->p_next = NONE; d->time = d->p_time = 20; d->state = DR_STEER; d->sub = 1; d->empty = -1; d->voices = 1;
}
void drEmpty(DrMan *d) { d->empty = 0; }
void drStep(DrMan *d, PgWorld *w, int steer, int gear, const float eye[3]) {
    const PgGroup *g = w->aboard; float v = w->car.speed; int s;
    events(d, w);
    if (d->empty >= 0 && ++d->empty > 105) { d->empty = -1; if (!g && (d->state == DR_STEER || d->state == DR_REVERSE)) go(d, DR_WAVE); }
    s = d->sub;
    switch (d->state) {
    case DR_STEER:                                                                                           /* 8D8F0。0番は再生せず、時刻がハンドルの角度 */
        if (!s) { play(d, 0, wheel(steer, 0), 15); d->speed = 0; d->sub++; }
        if (!d->blending) { d->time += (wheel(steer, 0) - d->time) * .075f; if (!gear && v < .1f) go(d, DR_REVERSE); }
        break;
    case DR_REVERSE:                                                                                         /* 8D9B0 */
        if (!s) { play(d, 0x74C, wheel(steer, 1), 15); d->speed = 0; d->sub++; }
        if (!d->blending) d->time += (wheel(steer, 1) - d->time) * .075f;
        if (gear && v > -.1f) go(d, DR_STEER);
        break;
    case DR_WAVE: if (!s) { play(d, 0x27048, 0, 5); d->speed = 1; if (d->voices) pgDriverTalk(w, 1); d->sub++; } if (d->done) go(d, DR_STEER); break;      /* 8DA60 */
    case DR_BOARD: board(d, w, g, eye); break;
    case DR_TIP: if (!s) { play(d, 0x38E20, 0, 0); d->speed = 1; d->sub++; } if (d->done) go(d, DR_STEER); break;                                          /* 8E3D0 */
    case DR_BYE:                                                                                             /* 8E490 8E500 8E670 */
        if (!s) { play(d, d->bye, 0, 15); d->speed = d->bye == 0x3FF94 || d->bye == 0x408D4 ? 1.8f : 1; d->sub++; }
        else if (d->done) { if (s == 1 && d->after != NONE) { play(d, d->after, 15, 15); d->speed = 1; d->sub++; } else go(d, DR_STEER); }
        break;
    case DR_LATE: if (!s) { play(d, 0x39878, 0, 10); d->speed = 1.5f; if (d->voices) pgDriverTalk(w, 0); d->sub++; } else if (d->done) go(d, DR_STEER); break;     /* 8E550 8E5A0 */
    case DR_NUDGE: if (!s) { play(d, d->who ? 0x6FC8 : 0x6868, 20, 20); d->speed = 1; d->sub++; } else if (d->done) go(d, DR_STEER); break;               /* 8E600 8E670 */
    }
    d->p_motion = d->motion; d->p_time = d->time; d->p_next = d->blending ? d->next : NONE; d->p_next_time = d->next_time; d->p_blend = d->blending ? d->blend : 0;     /* 8C750: 描いてから進める */
    advance(d);
}
