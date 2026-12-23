/* Crazy Taxi 3 (Xbox default.xbe) 路面電車と列車の参照実装。番地は元コード、定数は元コードの値。検証: tools/rail_check.py。説明: docs/RAIL.md
 *
 * 遠くの編成は線の上の番号だけで進み(railSpawn 0x4CEF0)、自車から3000以内で実体になる。先頭 0x4C650 が自分で走り、後ろの車両 0x4B6E0 は前の車両の位置だけで決まる。
 * 省いたもの: 0x75EF0(すれ違い。呼ぶ側が一般車と同じ throughFrame を使う)、色と乱数の消費 0x76090 の後半。
 * 元と違う所: 線の上の「半径 d の点」を二分法でなく2次式で解く。折り返しで車両を入れ替える時、hit.o は自分の向きを指したままにする(元は相手の向きを指す)。
 */
#include <math.h>
#include <string.h>
#include "rail_ref.h"

#define A2R 9.58738e-05f
#define R2A 10430.378f

static const float railSpeed[16] = {.8333333f,1.157407f,1.851852f,2.777778f,3.472222f,4.166667f,4.62963f,5.555555f,6.481482f,7.407407f,8.333333f};     /* 0x18A780 */
typedef struct { int16_t a, b; } Stop;
typedef struct { int16_t from, to; } Signal;
static const Stop stops[3][RAIL_LINES][7] = {        /* 0x1C90F4.. {手前, 止まる点} */
    {{{601,608},{0,4},{296,303},{304,308}}},
    {{{640,672},{10,42},{299,331},{351,383}}, {{644,676},{10,42},{301,333},{353,385}}},
    {{{629,667},{827,868},{1078,1116},{1239,1279},{1534,1572},{1750,1788},{1983,2022}}, {{0,37},{232,270},{448,486},{746,787},{910,948},{1145,1186},{1362,1400}}}};
static const Signal signals[RAIL_LINES][2] = {{{215,281},{425,491}}, {{86,152},{558,624}}};      /* LV の踏切。通る間、道 146 と 143 の終わりをふさぐ */
static const struct { uint8_t lines, trains, type, cars, nStop, jump; int16_t gap; float half, top; uint32_t start, loop, brake; } conf[3] = {     /* 0x192B70 */
    {1, 4, 35, 1, 4, 1, 150, 46.f, 1.388889f, 0xa0026, 0x90006, 0},
    {2, 1, 36, 6, 4, 1, 0, 84.f, 4.166667f, 0xa0024, 0x90005, 0xa0021},
    {2, 4, 39, 6, 7, 0, 500, 84.f, 4.166667f, 0xa0024, 0x90004, 0xa0021}};
static const float axle[3] = {26.5f, 50.f, 45.f};       /* 0x12BB14 */

static TfVec vv(float x, float y, float z) { TfVec v; v.x = x; v.y = y; v.z = z; return v; }
static TfVec vadd(TfVec a, TfVec b) { return vv(a.x+b.x, a.y+b.y, a.z+b.z); }
static TfVec vsub(TfVec a, TfVec b) { return vv(a.x-b.x, a.y-b.y, a.z-b.z); }
static TfVec vmul(TfVec a, float s) { return vv(a.x*s, a.y*s, a.z*s); }
static float vdot(TfVec a, TfVec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static TfVec vnorm(TfVec a) { float d = vdot(a, a); return d > 0 ? vmul(a, 1.f/sqrtf(d)) : a; }
static int headingTo(TfVec d) { return (int)(atan2f(d.x, d.z) * R2A); }

/* ---- 線。traffic_ref.c と同じ計算を、この表に対して行う */
static TfVec pt(const Rail *r, int line, int i) {
    const RailLine *l = &r->line[line]; const int16_t *p = (const int16_t *)((const char *)r->h + l->pointOff) + 3*i;
    return vv(l->org[0] + p[0]*l->scale, l->org[1] + p[1]*l->scale, l->org[2] + p[2]*l->scale);
}
void railPoint(const Rail *r, int line, int i, TfVec *out) { *out = pt(r, line, i); }
static float dist2(const Rail *r, int line, int i, TfVec p) { TfVec d = vsub(p, pt(r, line, i)); return vdot(d, d); }
static void norm(const Rail *r, int *line, int *idx) {      /* 0x3B1E0 */
    while (*idx < 0) { *line = r->line[*line].prev; *idx += r->line[*line].n; }
    while (*idx >= r->line[*line].n) { *idx -= r->line[*line].n; *line = r->line[*line].next; }
}
static float nearest(const Rail *r, int mode, int line, int32_t *idx, TfVec p) {     /* 0x3A7A0 の mode 1, 2 */
    int n = r->line[line].n, i, f = *idx, b = f; float d, df = dist2(r, line, f, p), db = df;
    if (mode == 2) for (;;) { i = b - 1 < 0 ? n - 1 : b - 1; if (!(db > (d = dist2(r, line, i, p)))) break; db = d; b = i; }
    for (;;) { i = f + 1 < n ? f + 1 : 0; if (!(df > (d = dist2(r, line, i, p)))) break; df = d; f = i; }
    if (mode == 2 && db < df) { *idx = b; return db; }
    *idx = f; return df;
}
static void track(const Rail *r, int32_t *line, int32_t *idx, TfVec p) {     /* 0x3AF70 の mode 2 */
    float best = nearest(r, 2, *line, idx, p), d; int32_t j; int l = *line, i = *idx, old, guard = 0;
    while (i == 0 && guard++ < 8) {
        old = l; l = r->line[l].prev; if (l == old) break;
        j = r->line[l].n - 1; d = nearest(r, 2, l, &j, p); if (best > d) { best = d; *line = l; *idx = j; }
        i = j;
    }
    while (i == r->line[l].n - 1 && guard++ < 16) {
        old = l; l = r->line[l].next; if (l == old) break;
        j = 0; d = nearest(r, 2, l, &j, p); if (best > d) { best = d; *line = l; *idx = j; }
        i = j;
    }
}
static void mark(Rail *r, int line, int i) { r->occ[line][i >> 5] |= 1u << (i & 31); }
static uint32_t occupied(const Rail *r, int line, int i, int n) {      /* 0x86010。n < 32 */
    uint32_t o = 0; int k;
    for (k = 0; k <= n; k++) { if (r->occ[line][i >> 5] >> (i & 31) & 1) o |= 1u << k; if (++i >= r->line[line].n) { i = 0; line = r->line[line].next; } }
    return o;
}
static TfVec along(const Rail *r, int dir, float dist, TfVec from, int32_t line, int32_t idx) {     /* 0x4B4B0: from から距離 dist の、線の上の点 */
    TfVec a, b, d, e; float d2 = dist*dist, A, B, C, q; int l, i, guard = 0;
    track(r, &line, &idx, from); b = pt(r, line, idx); l = line; i = idx;
    do { a = b; i += dir; norm(r, &l, &i); b = pt(r, l, i); d = vsub(b, from); } while (vdot(d, d) <= d2 && guard++ < 64);
    e = vsub(b, a); d = vsub(a, from); A = vdot(e, e); B = vdot(d, e); C = vdot(d, d) - d2; q = B*B - A*C;
    if (A <= 0 || C >= 0 || q <= 0) return a;
    q = (sqrtf(q) - B)/A; return vadd(a, vmul(e, q > 1.f ? 1.f : q));
}

static void say(Rail *r, uint32_t sound, TfVec at) { if (r->says < RAIL_SAYS) { r->say[r->says].sound = sound; r->say[r->says++].pos = at; } }
static int ground(Rail *r, TfVec p, float tol, float *y, TfVec *n) { return r->ground ? r->ground(r->user, &p, tol, y, n) : -1; }

/* ---- 出現 0x4CD40, 0x4C4A0 */
static void carNew(Rail *r, TfCar *c, int type, int line, int idx) {
    int32_t n = c->serial; memset(c, 0, sizeof *c); c->serial = n + 1; c->type = type; c->line = line; c->idx = idx; c->color = c->variant = c->owner = -1; c->mass = 10000.f; c->dir = 1;
    c->pos = pt(r, line, idx); c->pos.y += 1.f; c->groundY = c->pos.y; c->normal = c->o.up = vv(0, 1, 0); c->o.fwd = vv(0, 0, 1);
    c->flags = TF_ALIVE | TF_DYNAMIC | TF_INHIT | (r->city ? TF_LIGHTS : 0u); c->hit.type = type < 36 ? 17 : type < 39 ? 19 : 18; c->hit.o = &c->o; c->hit.pos = c->pos;
}
static void face(TfCar *c, TfVec f) {       /* 0x17E10: 左右は水平のまま、前を f へ */
    float h = sqrtf(f.x*f.x + f.z*f.z); c->o.fwd = f; c->o.up = h > 0 ? vv(-f.x*f.y/h, h, -f.z*f.y/h) : vv(0, 1, 0);
}
static RailTrain *create(Rail *r, int line, int slot, int idx) {
    RailTrain *t = 0; TfCar *c; int k, l, i; float y; TfVec n;
    for (k = 0; k < RAIL_LIVE; k++) if (r->live[k].line < 0) { t = &r->live[k]; break; }
    if (!t) return 0;
    t->line = line; t->slot = slot; t->n = conf[r->city].cars; t->state = 0; r->l[line].train[slot] = k;
    c = t->car; carNew(r, c, conf[r->city].type, line, idx); c->maxAccel = 1000.f/c->mass*.01f + .06f;
    l = line; i = idx + 1; norm(r, &l, &i); c->target = pt(r, l, i); c->o.fwd = vsub(c->target, vsub(c->pos, vv(0, 1.f, 0)));      /* 元は長さを1にしない(約30)。そのため最初の1歩だけ約1点ぶん進み、動き出しに弾みが付く */
    if ((k = ground(r, c->pos, 30.f, &y, &n)) == -1 || k == 12) c->flags &= ~TF_ALIVE; else { c->normal = n; c->groundY = y; c->contacts = 5; }     /* 0x76430 */
    { TfVec u = c->normal, f = c->o.fwd, s = vv(u.y*f.z - u.z*f.y, u.z*f.x - u.x*f.z, u.x*f.y - u.y*f.x); c->o.up = u; c->o.fwd = vv(s.y*u.z - s.z*u.y, s.z*u.x - s.x*u.z, s.x*u.y - s.y*u.x); }
    c->flags |= TF_ALIVE; mark(r, line, idx);
    for (k = 1; k < t->n; k++) {
        l = line; i = idx - (int)(conf[r->city].half*2.f*.03333334f*(float)k); norm(r, &l, &i);
        carNew(r, t->car + k, t->car->type + (k == t->n - 1 ? 2 : 1), line, i); t->car[k].o = c->o; mark(r, line, i); if (i + 1 < r->line[line].n) mark(r, line, i + 1);
    }
    return t;
}
static void removeTrain(Rail *r, int line, int slot) { int k = r->l[line].train[slot]; if (k >= 0) { r->live[k].line = -1; r->l[line].train[slot] = -1; } }

/* ---- 速さ 0x4B1B0 */
static void control(Rail *r, TfCar *c) {
    int before = c->reason, reason = 0, k; const Stop *s = stops[r->city][c->line]; int32_t *w = r->l[c->line].wait; float want, d, m = c->maxAccel;
    if (c->hit.near & 0xf7ffffu) reason = 5;
    else {
        uint32_t o = occupied(r, c->line, c->idx, 10) >> 1;
        if (o & 0x1f) reason = 4;
        else {
            if (o) reason = 3;
            for (k = 0; k < conf[r->city].nStop; k++) if (c->idx > s[k].a && c->idx < s[k].b) {
                if (w[k] > 0) { if (c->idx >= s[k].b - 2) { w[k]--; reason = 4; } else reason = c->idx >= s[k].b - 10 ? 3 : 1; }
                if (c->idx < s[k].a + 2) w[k] = 300;
            }
        }
    }
    c->reason = reason; c->steer = 0; want = railSpeed[r->line[c->line].speed & 15];
    if (reason == 1) want *= .6f; else if (reason == 2) want *= .4f; else if (reason == 3) want = .462963f; else if (reason) want = 0;
    c->brake = 0; c->wantSpeed = want; d = fabsf(want - c->speed);
    if (want == 0) { c->accel = 0; c->brake = m; }
    else {
        if (want >= c->speed) { if (m + m > c->accel) { float q = m*.03f; c->accel += q > .001f ? .001f : q; } }
        else if (d < .2314815f) c->accel *= .5f;
        else { c->accel = 0; if (d > .462963f) c->brake = m*.5f; }
        if (m + m < c->accel) c->accel = m;
    }
    if (c->hit.dist < 1000.f && conf[r->city].brake && reason != before) say(r, conf[r->city].brake + (reason - before >= 3 ? 2 : reason > before ? 1 : 0), c->pos);
}
/* ---- LV の終点。前後の車両を入れ替えて向きを変える 0x4C140 */
static void reverse(Rail *r, RailTrain *t) {
    TfCar *c = t->car; int p, k; const Stop *s = stops[1][t->car->line];
    if (r->city != 1) return;
    for (p = 0; p < 4; p += 2) {
        if (c->idx < s[p].b - 2 || c->idx >= s[p].b || c->speed > .000462963f) continue;
        r->l[c->line].wait[p + 1] = 300;
        for (k = 0; k <= t->n/2; k++) {     /* 元のとおり1回多い。まん中の2両は元へ戻る */
            TfCar *a = c + k, *b = c + t->n - 1 - k; TfHit h = a->hit; TfOrient o = a->o; TfVec q = a->pos;
            a->hit = b->hit; b->hit = h; a->o = b->o; b->o = o; a->pos = b->pos; b->pos = q; a->hit.o = &a->o; b->hit.o = &b->o;
            a->idx = b->idx = s[p + 1].a; nearest(r, 1, a->line, &a->idx, a->pos); nearest(r, 1, b->line, &b->idx, b->pos);
            if (!k) { c->vel = c->hit.disp = vv(0, 0, 0); c->o.fwd = vmul(c->o.fwd, -1.f); }
        }
    }
}
/* ---- AC の転車台 */
static int angStep(int a, int b) { int d = b - a; if (d >= 0x8000 || d <= -0x8000) d += b > a ? -0x10000 : 0x10000; d = (int)((float)d*.5f); return d < -24 ? -24 : d > 24 ? 24 : d; }     /* 0x50210 */
static void tables(Rail *r, TfVec p) {      /* 0x4A880 */
    int i, k; r->turned = -1;
    for (i = 0; i < r->tables; i++) {
        RailTable *b = &r->table[i]; TfVec d = vsub(p, b->at); const Stop *s = stops[0][0] + i*2; int q;
        b->busy = -1; if (vdot(d, d) >= 9000000.f) { b->angle = b->goal; b->turning = 0; continue; }
        for (k = 0; k < RAIL_SLOTS; k++) if (r->l[0].train[k] >= 0) { q = r->l[0].idx[k]; if ((q >= s[0].a - 10 && q <= s[0].b) || (q >= s[1].a && q <= s[1].b)) b->busy = r->l[0].train[k]; }
        q = angStep(b->angle, b->goal); if (q >= 24 || q <= -24) b->angle += q; else b->angle = b->goal;
        if (q) r->turned = i;
    }
}
static int onTable(Rail *r, RailTrain *t, TfVec *front, TfVec *rear) {     /* 0x4ABA0。1 = 台と一緒に回っている */
    TfCar *c = t->car; int i;
    for (i = 0; i < r->tables; i++) {
        RailTable *b = &r->table[i]; const Stop *s = stops[0][0] + i*2; int32_t *w = r->l[0].wait + i*2;
        if (b->busy != (int)(t - r->live)) continue;
        if (b->turning) {
            if (b->goal != b->angle) {
                float a = (float)((b->angle - headingTo(c->o.fwd)) & 0xffff)*A2R, sn = sinf(a), cs = cosf(a); TfVec q[2]; int k;
                w[0] = 300; c->vel = vv(0, 0, 0); q[0] = vadd(c->pos, vmul(c->o.fwd, axle[0])); q[1] = vsub(c->pos, vmul(c->o.fwd, axle[0]));
                for (k = 0; k < 2; k++) { TfVec d = vsub(q[k], b->at); q[k] = vadd(b->at, vv(d.x*cs + d.z*sn, d.y, d.z*cs - d.x*sn)); }
                *front = q[0]; *rear = q[1]; return 1;
            }
            c->idx = s[1].a; w[1] = 300; b->angle += 0x8000; b->goal = b->angle; b->flip = (b->flip - 1) & 1; nearest(r, 1, c->line, &c->idx, c->pos); b->turning = 0;
        } else if (c->idx >= s[0].a - 10 && c->idx < s[0].a + 2) {
            b->goal = headingTo(vsub(pt(r, c->line, s[0].b), b->at)); if (c->idx >= s[0].a && b->goal != b->angle) mark(r, c->line, s[0].b);
        } else if (c->idx >= s[0].a + 2 && c->idx < s[0].b - 2) {
            b->angle = b->goal = headingTo(vsub(pt(r, c->line, s[0].b), b->at)); w[0] = 300;
        } else if (c->idx >= s[0].b - 2 && c->idx < s[0].b && c->speed <= .000462963f) {
            b->turning = 5; b->goal = headingTo(vsub(pt(r, c->line, s[1].a + 5), b->at)); w[1] = 300;
        }
    }
    return 0;
}

/* ---- 先頭 0x4C650 と後ろの車両 0x4B6E0 */
static void settle(Rail *r, TfCar *c, TfVec front, TfVec rear) {
    float y; TfVec n; c->pos = vmul(vadd(front, rear), .5f);
    if (ground(r, c->pos, 10.f, &y, &n) != -1) {
        c->normal = n; c->groundY = y;
        if (n.y > .99999f) c->vel.y *= -.3f; else c->vel = vsub(c->vel, vmul(n, 1.3f*vdot(c->vel, n)));     /* 0x177A0 */
    }
    face(c, vnorm(vsub(front, rear)));
}
static void drive(TfCar *c) {       /* 0x16E30 と 0x171A0 のうち、舵0・転がり無しで残る部分 */
    TfOrient *o = &c->o; TfVec s, l, f = vv(0, 0, 0); float v2, ax;
    c->vel = vadd(c->vel, vmul(o->fwd, c->accel));
    s = vv(o->up.y*o->fwd.z - o->up.z*o->fwd.y, o->up.z*o->fwd.x - o->up.x*o->fwd.z, o->up.x*o->fwd.y - o->up.y*o->fwd.x);
    l = vv(vdot(s, c->vel), vdot(o->up, c->vel), vdot(o->fwd, c->vel)); v2 = l.x*l.x + l.z*l.z; if (v2 <= 0) return;
    if (v2 < .0001f) { f = l; l = vv(0, 0, 0); }
    else if (c->brake != 0) { if (c->brake*c->brake < v2) f = vmul(l, c->brake/sqrtf(vdot(l, l))); else { f = l; l = vv(0, 0, 0); } }
    ax = fabsf(l.x); if (ax < 1.f) f.x += l.x*.9f; else { ax *= .4f; if (ax > .1f) ax = .1f; f.x += l.x > 0 ? ax : -ax; }
    f.x += l.x*.015f; f.z += l.z*.015f; c->vel = vsub(c->vel, vadd(vadd(vmul(s, f.x), vmul(o->up, f.y)), vmul(o->fwd, f.z)));
}
static void toHit(TfCar *c) { c->hit.pos = c->pos; c->hit.disp = c->vel; c->o.angVel = vv(0, 0, 0); c->o.near50 = 0; }
static void lead(Rail *r, RailTrain *t) {
    TfCar *c = t->car; float ax = axle[r->city]; TfVec front, rear;
    control(r, c); reverse(r, t);
    c->vel.y -= .1143333f; if (c->contacts > 0) { c->contacts--; drive(c); }
    c->vel = vmul(c->vel, .9998f); c->speed = vdot(c->vel, c->o.fwd);
    if (!onTable(r, t, &front, &rear)) { front = along(r, 1, c->speed + ax, c->pos, c->line, c->idx); rear = along(r, -1, ax*2.f, front, c->line, c->idx); }
    settle(r, c, front, rear); c->contacts = 5; nearest(r, 2, c->line, &c->idx, c->pos); toHit(c);
    c->wheel += c->speed*.2f; if (c->wheel > 6.2831853f) c->wheel -= 6.2831853f;
    if (!r->city) { if (!c->laneTimer) { say(r, 0xa0025 + (uint32_t)r->frame % 3u, c->pos); r->seed = r->seed*0x41c64e6du + 0x3039u; c->laneTimer = (int32_t)(r->seed >> 16 & 0x177); } else c->laneTimer--; }     /* 鐘 */
}
static void follow(Rail *r, TfCar *c, const TfCar *a) {
    float half = conf[r->city].half, ax = axle[r->city]; TfVec from = vsub(a->pos, vmul(a->o.fwd, half)), old = c->pos, front, rear;
    c->flags = a->flags; c->brake = a->brake; c->reason = a->reason;
    front = along(r, -1, half - ax, from, c->line, a->idx); rear = along(r, -1, ax*2.f, front, c->line, c->idx);
    settle(r, c, front, rear); c->vel = vsub(c->pos, old); track(r, &c->line, &c->idx, c->pos); c->speed = a->speed; c->wheel = a->wheel; toHit(c);
}

/* ---- 入口 */
int railInit(Rail *r, const void *ral, size_t len, Traffic *t, TfGround ground_, void *user) {
    const RailHead *h = (const RailHead *)ral; const RailLine *l; int i, k; int32_t serial[RAIL_LIVE][RAIL_CARS];
    for (i = 0; i < RAIL_LIVE; i++) for (k = 0; k < RAIL_CARS; k++) serial[i][k] = r->live[i].car[k].serial;
    memset(r, 0, sizeof *r);
    for (i = 0; i < RAIL_LIVE; i++) { r->live[i].line = -1; for (k = 0; k < RAIL_CARS; k++) r->live[i].car[k].serial = serial[i][k] + 1; }
    if (len < sizeof *h || memcmp(h->magic, "CTRL", 4) || h->size > len || h->city < 0 || h->city > 2 || h->lines != conf[h->city].lines || h->size < sizeof *h + (size_t)h->lines*sizeof *l) return 0;
    l = (const RailLine *)(h + 1);
    for (i = 0; i < h->lines; i++) if (l[i].n < 64 || l[i].n > RAIL_OCC*32 || l[i].next >= h->lines || l[i].prev >= h->lines || l[i].pointOff & 1 || l[i].pointOff > h->size || (h->size - l[i].pointOff)/6 < l[i].n || stops[h->city][i][conf[h->city].nStop - 1].b > l[i].n) return 0;
    r->h = h; r->line = l; r->t = t; r->ground = ground_; r->user = user; r->city = h->city; r->turned = -1; r->seed = 1;
    for (i = 0; i < h->lines; i++) { for (k = 0; k < 7; k++) r->l[i].wait[k] = 300; for (k = 0; k < RAIL_SLOTS; k++) { r->l[i].idx[k] = k*conf[r->city].gap; r->l[i].train[k] = -1; } }
    if (!r->city) {
        r->tables = 2; r->table[0].at = vv(5300, 1370.2f, 3100); r->table[1].at = vv(5150, -1049.8f, 11530);
        r->table[0].angle = r->table[0].goal = 0x8000; r->table[1].angle = r->table[1].goal = 0xe000; r->table[0].busy = r->table[1].busy = -1;
    }
    return 1;
}
void railSpawn(Rail *r, const float player[3], int hidden) {
    int line, k, q, s, step; TfVec p = vv(player[0], player[1], player[2]);
    if (!r->h) return;
    r->says = 0; r->frame++; memset(r->occ, 0, sizeof r->occ);
    for (q = 0; q < RAIL_LIVE; q++) if (r->live[q].line >= 0) for (k = 0; k < r->live[q].n; k++) {      /* 0x19D70 の先頭 */
        int l = r->live[q].car[k].line, i = r->live[q].car[k].idx; mark(r, l, i); i--; norm(r, &l, &i); mark(r, l, i);
    }
    for (line = 0; line < r->h->lines; line++) {
        __typeof__(&r->l[0]) l = &r->l[line]; int n = r->line[line].n, trains = conf[r->city].trains; float best = 3.402823466e38f, d;
        step = ++l->counter > (int)(30.f/conf[r->city].top); if (step) l->counter = 0;
        for (q = 0, s = l->near; q < trains; q++, s++) {
            if (s >= trains) s = 0;
            if (l->train[s] < 0) {
                int gap = l->idx[s + 1 < trains ? s + 1 : 0] - l->idx[s]; if (gap < 0) gap += n;
                if (gap >= conf[r->city].gap) {
                    int i = l->idx[s] + step; const Stop *c = stops[r->city][line]; if (i >= n) i -= n;
                    if (conf[r->city].jump) for (k = 0; k < conf[r->city].nStop; k += 2) {      /* 折り返しの先へ移る */
                        int a = c[k].b - 2, b = c[k + 1].a; if (c[k].b < b ? i >= a && i <= b : i >= a || i <= b) i = c[k + 1].b - 2;
                    }
                    l->idx[s] = i;
                }
                mark(r, line, l->idx[s]);
            } else l->idx[s] = r->live[l->train[s]].car[0].idx;
            if (r->city == 1) for (k = 0; k < 2; k++) if (l->idx[s] > signals[line][k].from && l->idx[s] < signals[line][k].to && r->t) { tfMark(r->t, 146, -2); tfMark(r->t, 143, -2); }
            d = dist2(r, line, l->idx[s], p); if (d < best) { best = d; l->near = s; }
            if (!hidden && d < 9000000.f) { if (l->train[s] < 0 && create(r, line, s, l->idx[s])) for (k = 0; k < 7; k++) l->wait[k] = 300; }
            else removeTrain(r, line, s);
        }
    }
    if (!r->city) {
        if (r->t && tfOccupied(r->t, 2, 250, 3)) mark(r, 0, 13);        /* 下の交差点: 道 2 と 14 が線路を横切る */
        if (occupied(r, 0, 308, 14) && r->t) tfMark(r->t, 14, -2);
    }
    tables(r, p);
}
void railMove(Rail *r) {
    int q, k; if (!r->h) return;
    for (q = 0; q < RAIL_LIVE; q++) if (r->live[q].line >= 0) { lead(r, &r->live[q]); for (k = 1; k < r->live[q].n; k++) follow(r, &r->live[q].car[k], &r->live[q].car[k - 1]); }
}
/* ---- リプレイ */
void railGet(const Rail *r, RptAt out[RPT_CH]) {
    int line, s, i; memset(out, 0, sizeof *out*RPT_CH); if (!r->h) return;
    for (line = 0; line < r->h->lines; line++) for (s = 0; s < conf[r->city].trains; s++) {
        int k = r->l[line].train[s], a, b, l; const TfCar *c; RptAt *o = &out[line*4 + s]; TfVec p, d; float f, u, best = 3.402823466e38f; if (k < 0) continue;
        c = r->live[k].car; o->on = 1;
        for (i = 0; i < r->tables; i++) if (r->table[i].busy == k && r->table[i].turning && r->table[i].goal != r->table[i].angle) { o->turn = 1; o->v = headingTo(c->o.fwd) & 0xffff; }
        if (o->turn) continue;
        for (i = -1; i < 1; i++) {      /* 一番近い点の前と後ろの、近い方の線分 */
            l = line; a = c->idx + i; norm(r, &l, &a); b = a + 1; norm(r, &l, &b); p = pt(r, line, a); d = vsub(pt(r, line, b), p); f = vdot(d, d); if (!(f > 0)) continue;
            f = vdot(vsub(c->pos, p), d)/f; f = f < 0 ? 0 : f > .999f ? .999f : f; p = vsub(vadd(p, vmul(d, f)), c->pos); u = vdot(p, p); if (u < best) { best = u; o->v = a*RPT_ONE + (int32_t)(f*(float)RPT_ONE); }
        }
    }
    for (i = 0; i < r->tables; i++) { out[8 + i].on = out[8 + i].turn = 1; out[8 + i].v = (r->table[i].angle + (r->table[i].flip ? 0x8000 : 0)) & 0xffff; }
}
void railPlay(Rail *r, const RptAt in[RPT_CH]) {
    int line, s, i, k; if (!r->h) return;
    r->says = 0; r->frame++; r->turned = -1;
    for (line = 0; line < r->h->lines; line++) for (s = 0; s < RAIL_SLOTS; s++) {
        const RptAt *o = &in[line*4 + s]; RailTrain *t; TfCar *c; int u = o->turn ? (int)o->hold : o->v, n = r->line[line].n, l = line, d; TfVec q, front, rear; float ax = axle[r->city];
        if (!o->on || s >= conf[r->city].trains) { removeTrain(r, line, s); continue; }
        i = u/RPT_ONE; if (i < 0 || i >= n) i = 0;
        r->l[line].idx[s] = i; if (r->l[line].train[s] >= 0) { d = i - r->live[r->l[line].train[s]].car[0].idx; if (d < 0) d = -d; if (d > n - d) d = n - d; if (d > 4) removeTrain(r, line, s); }      /* 時刻が飛んだ、LV の折り返し: 作り直す */
        if (r->l[line].train[s] < 0 && !create(r, line, s, i)) continue;
        t = &r->live[r->l[line].train[s]]; c = t->car; k = i + 1; norm(r, &l, &k); q = pt(r, line, i); q = vadd(q, vmul(vsub(pt(r, line, k), q), (float)(u - i*RPT_ONE)*(1.f/RPT_ONE)));
        c->idx = i; c->vel = vv(0, 0, 0); front = along(r, 1, ax, q, line, i); rear = along(r, -1, ax*2.f, front, line, i);
        if (o->turn && r->tables) {     /* 転車台の上: 止まった所の姿勢を、台の中心のまわりに回す */
            const RailTable *b = r->table; TfVec e[2]; float a, sn, cs; q = vsub(q, r->table[0].at); front = vsub(front, r->table[0].at); rear = vsub(rear, r->table[0].at);
            if (vdot(q, q) > 1e6f) { TfVec z = vsub(r->table[0].at, r->table[1].at); b++; front = vadd(front, z); rear = vadd(rear, z); }
            a = (float)((o->v - headingTo(vsub(front, rear))) & 0xffff)*A2R; sn = sinf(a); cs = cosf(a); e[0] = front; e[1] = rear;
            for (k = 0; k < 2; k++) e[k] = vadd(b->at, vv(e[k].x*cs + e[k].z*sn, e[k].y, e[k].z*cs - e[k].x*sn));
            front = e[0]; rear = e[1];
        }
        settle(r, c, front, rear); if (o->turn) c->vel = vv(0, 0, 0); c->speed = o->turn ? 0 : o->rate*(30.f/RPT_ONE); c->vel = vmul(c->o.fwd, c->speed); nearest(r, 2, line, &c->idx, c->pos); toHit(c);
        c->wheel += c->speed*.2f; c->wheel -= 6.2831853f*floorf(c->wheel*(1.f/6.2831853f));
        for (k = 1; k < t->n; k++) follow(r, &t->car[k], &t->car[k - 1]);
        if (r->city == 1) for (k = 0; k < 2; k++) if (i > signals[line][k].from && i < signals[line][k].to && r->t) { tfMark(r->t, 146, -2); tfMark(r->t, 143, -2); }
    }
    for (i = 0; i < r->tables; i++) if (in[8 + i].on) { r->table[i].angle = r->table[i].goal = in[8 + i].v; r->table[i].flip = r->table[i].turning = 0; r->table[i].busy = -1; }
}
int railSound(const Rail *r, const float ear[3], const RailTrain **t, const TfCar **c) {
    int q, k; float best = 1000000.f, d; TfVec e = vv(ear[0], ear[1], ear[2]); *t = 0; *c = 0;
    if (!r->h) return 0;
    for (q = 0; q < RAIL_LIVE; q++) if (r->live[q].line >= 0 && r->live[q].car[0].speed > conf[r->city].top*.16f) for (k = 0; k < r->live[q].n; k++) {
        TfVec v = vsub(r->live[q].car[k].pos, e); d = vdot(v, v); if (d < best) { best = d; *t = &r->live[q]; *c = &r->live[q].car[k]; }
    }
    return *c ? (int)conf[r->city].loop : 0;
}
