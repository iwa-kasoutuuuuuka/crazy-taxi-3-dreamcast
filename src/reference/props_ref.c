/* Crazy Taxi 3 (Xbox default.xbe) の街路の小物(箱、新聞入れ、机、パラソルなど)の参照実装。番地は元コード、定数は元コードの値。
 * 検証: tools/peds_check.py。車との衝突そのものは hit_ref.c(hitFrame)が行い、ここは当たった後の動きと壊れ方。
 * 省いたもの: 音、種類17,19(CRAZY X だけ)の得点、種類16の土けむり 0x47760、種類25の炎の粒 0x330A0。 */
#include <math.h>
#include <string.h>
#include "props_ref.h"
#define A2R 9.58738e-05f
#define FMAX 3.402823466e38f
typedef PrpVec V3;

static V3 vv(float x, float y, float z) { V3 r; r.x = x; r.y = y; r.z = z; return r; }
static V3 add(V3 a, V3 b) { return vv(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 sub(V3 a, V3 b) { return vv(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 mul(V3 a, float s) { return vv(a.x*s, a.y*s, a.z*s); }
static float dot(V3 a, V3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static V3 cross(V3 a, V3 b) { return vv(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x); }
static const PrpType *types(const Props *p) { return (const PrpType *)prp_at(p->h, p->h->oType); }
static uint16_t model(const Props *p, int type, int var) { return ((const uint16_t *)prp_at(p->h, p->h->oModel))[types(p)[type].model + var]; }

/* 局所の軸 r(右) u(上) f(前)。元の行列の行 0,1,2 */
typedef struct { V3 r, u, f; } Axes;
static Axes axes(const PropOrient *o) { Axes a; a.u = o->up; a.f = o->fwd; a.r = cross(a.u, a.f); return a; }
static V3 rot(const Axes *a, V3 v) { return add(add(mul(a->r, v.x), mul(a->u, v.y)), mul(a->f, v.z)); }
static void spin(V3 *a, V3 *b, int ang) { float t = (float)(ang & 0xffff) * A2R, s = sinf(t), c = cosf(t); V3 o = *a; *a = add(mul(o, c), mul(*b, s)); *b = sub(mul(*b, c), mul(o, s)); }
static void rotX(Axes *a, int g) { spin(&a->u, &a->f, g); }         /* 0x12170 */
static void rotY(Axes *a, int g) { spin(&a->f, &a->r, g); }         /* 0x121E0 */
static void rotZ(Axes *a, int g) { spin(&a->r, &a->u, g); }         /* 0x14ED0 */
/* 0x16950: 単位ベクトル k の周りに回す */
static V3 turn(V3 v, V3 k, float s, float c) { return add(add(mul(v, c), mul(cross(k, v), s)), mul(k, dot(k, v) * (1.f - c))); }
static int look(Props *p, const V3 *q, float *y) { int a; p->groundCalls++; a = p->ground(p->user, q, 10.f, y, &p->lastN); return a; }
static void event(Props *p, int kind, uint32_t snd, const Prop *q) { PropEvent *e; if (p->nEvent >= PROP_EVENTS) return; e = &p->event[p->nEvent++]; e->kind = kind; e->sound = snd; e->pos = q->hit.pos; e->type = q->type; }

static V3 slopeOf(V3 n) {           /* 0x8A9E0 */
    V3 s; float k, k2; if (n.y > .999999f || n.y == 0) return vv(1.f, 0, 0);
    k = 1.f / n.y; s = vv(n.x, -(n.x*n.x + n.z*n.z) * k, n.z); k2 = dot(s, s); return k2 > 0 ? mul(s, k / sqrtf(k2)) : vv(1.f, 0, 0);
}
int propsInit(Props *p, const void *table, size_t len, PrpGround ground, void *user, PropWalls walls, void *wallUser) {
    memset(p, 0, sizeof *p); if (!prp_ok(table, len) || !ground) return 0;
    p->h = (const PrpHead *)table; p->ground = ground; p->user = user; p->walls = walls; p->wallUser = wallUser;
    p->make2 = 3240000.f; p->drop = 2000.f; p->draw = 1000.f; p->perFrame = 1; propsReset(p); return 1;
}
void propsReset(Props *p) { int i; p->rng = 1; p->nact = p->nEvent = p->alive = p->frags = 0; p->lastN = vv(0, 1.f, 0); for (i = 0; i < PROP_MAX; i++) p->prop[i].state = -1; }

/* 0x7EC50 */
static void make(Props *p, Prop *q, uint32_t item, int group) {
    const PrpItem *it = (const PrpItem *)prp_at(p->h, p->h->oItem) + item; const PrpType *t = &types(p)[it->type]; Axes a = {{1.f,0,0},{0,1.f,0},{0,0,1.f}};
    memset(q, 0, sizeof *q); q->hit.pos = vv(it->x, it->y, it->z); q->hit.o = &q->o; q->hit.cls = t->cls; rotY(&a, it->angle); rotX(&a, t->pitch); q->o.fwd = a.f; q->o.up = a.u;
    q->state = t->state; q->type = it->type; q->variant = it->variant; q->chunk = model(p, it->type, it->variant); q->group = (int16_t)group; q->item = item; q->slope = vv(1.f, 0, 0); q->groundY = it->y;
}
void propsRemake(Props *p, Prop *q) { make(p, q, q->item, q->group); }
/* 0x7FBA0, 0x7FB10 */
void propsGroups(Props *p, const V3 *car) {
    const PrpGroup *g = (const PrpGroup *)prp_at(p->h, p->h->oGroup); int i, j, k, n = (int)p->h->groups;
    for (i = 0; i < n; i++) {
        V3 d = sub(vv(g[i].x, g[i].y, g[i].z), *car); int at = 0;
        if (!(dot(d, d) < p->make2)) continue;
        for (j = 0; j < p->nact && p->act[j].group != i; j++) {}
        if (j < p->nact) continue;
        for (k = 0; k < p->nact; k++) { if (p->act[k].first - at >= g[i].count) break; at = p->act[k].first + p->act[k].count; }     /* act は first の順 */
        if (p->nact == PROP_GROUPS || at + g[i].count > PROP_SLOTS) { p->waits++; continue; }
        memmove(&p->act[k+1], &p->act[k], (size_t)(p->nact - k) * sizeof p->act[0]); p->nact++;
        p->act[k].group = (int16_t)i; p->act[k].first = (int16_t)at; p->act[k].count = (int16_t)g[i].count;
        for (j = 0; j < g[i].count; j++) p->prop[at + j].state = -1;
    }
}
/* 使っている枠の終わり。組は first の順に並び、組の外の枠は全部 -1。破片は空きの一番前へ作るので、作った数より後ろには無い */
int propsSlots(const Props *p) { return p->nact ? p->act[p->nact - 1].first + p->act[p->nact - 1].count : 0; }
static int fragEnd(const Props *p) { return PROP_SLOTS + (p->fragSeq < PROP_FRAGS ? p->fragSeq : PROP_FRAGS); }
int propsHitList(Props *p, PropHit **out, int max) { int i, n = 0, a = propsSlots(p), b = fragEnd(p); for (i = 0; i < b && n < max; i++) if (i == a && a < PROP_SLOTS) i = PROP_SLOTS - 1; else if (p->prop[i].state >= 0) { p->prop[i].hit.o = &p->prop[i].o; out[n++] = &p->prop[i].hit; } return n; }

/* 破片を1個。枠が無ければ一番古い物を捨てる */
static Prop *frag(Props *p, const Prop *src, int type, int var) {
    int i, best = 0; uint32_t age = 0; Prop *q;
    for (i = 0; i < PROP_FRAGS; i++) { if (p->prop[PROP_SLOTS + i].state < 0) { best = i; break; } if ((uint32_t)p->fragSeq - p->fragAge[i] > age) { age = (uint32_t)p->fragSeq - p->fragAge[i]; best = i; } }
    q = &p->prop[PROP_SLOTS + best]; if (q->state >= 0) p->dropped++;
    *q = *src; q->hit.o = &q->o; q->hit.hit = q->hit.near = q->hit.group = 0; q->hit.cls = 25; q->type = (uint8_t)type; q->chunk = model(p, type, var); q->group = -1; q->item = 0; p->fragAge[best] = (uint32_t)p->fragSeq++; return q;
}
static void become(Props *p, Prop *q, int type, int var, float up) { q->type = (uint8_t)type; q->chunk = model(p, type, var); q->hit.pos = add(q->hit.pos, mul(q->o.up, up)); }
static float rnd(Props *p) { p->rng = p->rng*0x41c64e6du + 0x3039u; return (float)(p->rng >> 16 & 0x7fff) * 3.051758e-05f - .5f; }        /* 0x50140 */

/* 種類ごとの壊れ方(表 +10 の関数)。速度の急な変化か、当たったかで決まる */
static void breaks(Props *p, Prop *q) {
    const PrpFrag *F = (const PrpFrag *)prp_at(p->h, p->h->oFrag); V3 d = sub(q->hit.vel, q->prev); float d2 = dot(d, d); Axes a = axes(&q->o); Prop *n; int i, k, t = q->type;
    switch (t) {
    case 6:                                                         /* 0x7FF60 新聞入れ: 前後に割れる */
        q->prev = q->hit.vel; if (!(d2 > 4.f)) return;
        for (i = 0; i < 2; i++) { n = frag(p, q, 30, q->variant); if (i) n->o.fwd = mul(n->o.fwd, -1.f); n->hit.pos = add(n->hit.pos, mul(n->o.fwd, 1.8f)); }
        break;
    case 8: case 14:                                                /* 0x800B0 積んだ箱、0x802F0 積んだ筒: 触れたら崩れる */
        if (!q->hit.hit) return;
        k = t == 8 ? (q->variant < 3 ? 3 : 8) : 4 + 2*q->variant;
        for (i = 0; i < k; i++) {
            const PrpFrag *f = &F[q->variant*8 + i]; n = frag(p, q, t == 8 ? 0 : 13, 0); n->hit.pos = add(n->hit.pos, rot(&a, vv(f->x, f->y, f->z)));
            if (t == 8) { Axes b = a; rotY(&b, (int)f->angle); n->o.fwd = b.f; n->o.up = b.u; }
        }
        break;
    case 10:                                                        /* 0x804C0 パラソルの机: 机と傘に分かれる */
        q->prev = q->hit.vel; if (!(d2 > 4.f) && !(q->o.up.y < .7f)) return;
        n = frag(p, q, 2, 0); n->hit.pos = add(n->hit.pos, mul(n->o.up, -8.f)); event(p, PROP_EV_BREAK, 0, q); become(p, q, 7, 0, 11.f); return;
    case 11:                                                        /* 0x80620 */
        if (!(d2 > 4.f)) return;
        n = frag(p, q, 31, 0); n->hit.pos = add(n->hit.pos, mul(n->o.up, 12.f)); event(p, PROP_EV_BREAK, 0, q); become(p, q, dot(a.r, d) > 0 ? 32 : 33, 0, 0); q->prev = q->hit.vel; return;
    case 15: case 22:                                               /* 0x807A0, 0x808F0: 上下に分かれる */
        if (!(d2 > 4.f) && !(t == 22 && q->o.up.y < .7f)) return;
        n = frag(p, q, t == 15 ? 34 : 37, 0); n->hit.pos = add(n->hit.pos, mul(n->o.up, 8.f)); event(p, PROP_EV_BREAK, 0, q); become(p, q, t == 15 ? 35 : 38, 0, -8.f); q->prev = q->hit.vel; return;
    case 16:                                                        /* 0x80A50 */
        if (!(d2 > 4.f)) return;
        for (i = 0; i < 8; i++) {
            const PrpFrag *f = &F[64 + i]; float x, y, z; n = frag(p, q, 36, 0); n->hit.pos = add(n->hit.pos, rot(&a, vv(f->x, f->y, f->z)));
            if (i > 3) { Axes b = a; rotZ(&b, 0xe0b7); rotY(&b, (int)f->angle); n->o.fwd = b.f; n->o.up = b.u; }
            x = rnd(p); y = rnd(p); z = rnd(p); n->hit.vel = add(n->hit.vel, vv(x, y, z));
        }
        break;
    case 25:                                                        /* 0x80EF0 たき火 */
        if (!q->hit.hit) return;
        for (i = 0; i < 10; i++) { const PrpFrag *f = &F[72 + i]; Axes b = a; n = frag(p, q, 39, 0); n->hit.pos = add(n->hit.pos, rot(&a, vv(f->x, f->y, f->z))); rotZ(&b, 0xc001); n->o.fwd = b.f; n->o.up = b.u; }
        break;
    case 26: case 27: case 28: case 29:                             /* 0x81100, 0x811D0, 0x812A0, 0x81370: 形が変わる */
        if (!(d2 > (t == 29 ? 1.f : 4.f))) return;
        event(p, PROP_EV_BREAK, 0, q); become(p, q, t + 14, q->variant, 8.f); q->prev = q->hit.vel; return;
    default: return;
    }
    event(p, PROP_EV_BREAK, 0, q); q->state = -2;
}
/* 0x7EF60 */
static void step(Props *p, Prop *q) {
    const PrpType *t = &types(p)[q->type]; const PrpVert *v = (const PrpVert *)prp_at(p->h, p->h->oVert) + t->vert; PropHit *h = &q->hit; V3 *w = &q->o.angVel, sum = vv(0, 0, 0), at, N, R, U, S, T; Axes a; float l = sqrtf(dot(*w, *w)), y, low = 0, d, k, e; int i, n = 0, weight = 0, seen = 0, same = 0;
    if (h->hit) { q->state = 1; h->group = 0; if (h->hit & 1 && h->push > .01f) event(p, PROP_EV_HIT, t->sound, q); }
    if (l <= .001f && q->state == 5) { h->vel = *w = q->prev = vv(0, 0, 0); q->state = 0; h->group = 1; }      /* 落ち着いた */
    if (!q->state) return;
    a = axes(&q->o); at = h->pos;
    if (l > .001f) { V3 u = mul(*w, 1.f / l); float s = sinf(l), c = cosf(l); a.r = turn(a.r, u, s, c); a.u = turn(a.u, u, s, c); a.f = turn(a.f, u, s, c); }
    q->o.fwd = a.f; q->o.up = a.u;
    h->vel = mul(h->vel, .98f); *w = mul(*w, .96f); h->vel.y -= .1666667f; h->pos = add(h->pos, h->vel);
    if (p->walls) p->walls(p->wallUser, &h->pos, t->radius);
    T = vv(0, 0, 0);
    for (i = 0; i < t->nvert; i++, v++) {
        V3 c = rot(&a, vv(v->x, v->y, v->z)), g;
        if (v->r < 0) {                                             /* 円盤の一番低い点。元コードは動かす前の位置を使う */
            c = add(c, at); g = cross(a.u, cross(a.u, vv(0, 1.f, 0))); d = dot(g, g); if (d > 0) c = add(c, mul(g, -v->r / sqrtf(d)));
        } else { c.y -= v->r; T = c; same = 0; if (c.y > 0) continue; c = add(c, h->pos); }
        T = c; same = 1; if (look(p, &c, &y) == -1) continue;
        d = c.y - y; if (d < 0) { sum = add(sum, c); if (d < low) low = d; n++; weight = (int32_t)((uint32_t)weight + (uint32_t)v->weight); }       /* wraps: type 25 of the original reads past its table */
        q->groundY = y; q->slope = p->lastN; seen = 1;
    }
    if (seen) q->slope = slopeOf(q->slope);
    if (n) {
        if (same) p->groundCalls++; else look(p, &T, &y);           /* 直前に調べた点なら、答えは同じ */
        N = p->lastN;                                               /* 元コードのまま: 最後に調べた点の下の法線を代表に使う */
        R = sub(mul(sum, 1.f / (float)n), h->pos); h->pos.y -= low; U = add(cross(*w, R), h->vel); d = -dot(U, N);
        if (!(d > 0)) q->state = 1;
        else if (q->state < 3) {                                    /* 跳ねる */
            k = dot(N, R); k = sqrtf(fabsf(dot(R, R) - k*k)) * t->spin; S = mul(add(U, mul(N, d)), .01f); e = 1.6f * d;
            h->vel = add(h->vel, sub(mul(N, (1.f - k) * e), S)); *w = add(*w, cross(R, sub(mul(N, k * e / t->mass), S))); q->state++;
        } else {                                                    /* 止まりかけ */
            h->vel = sub(h->vel, U); *w = add(*w, cross(R, mul(U, -.3333333f / t->mass))); if (weight > 2) { *w = mul(*w, .9f); q->state = 5; }
        }
    }
    breaks(p, q);
}
/* 0x7F9C0 と 0x7FE90 / 0x7FED0 */
void propsStep(Props *p, const V3 *car) {
    const PrpGroup *G = (const PrpGroup *)prp_at(p->h, p->h->oGroup); int j, i, live;
    p->nEvent = 0; p->alive = p->frags = 0;
    for (j = 0; j < p->nact; j++) {
        const PrpGroup *g = &G[p->act[j].group]; Prop *q = &p->prop[p->act[j].first]; V3 d = sub(vv(g->x, g->y, g->z), *car);
        for (i = live = 0; i < g->count; i++) if (q[i].state >= 0) { if (q[i].hit.dist > p->drop) q[i].state = -1; else { step(p, &q[i]); live++; } }
        p->alive += live;
        if (dot(d, d) < p->make2) { int n = p->perFrame; if (live < g->count) for (i = 0; i < g->count && n > 0; i++) if (q[i].state == -1) { make(p, &q[i], (uint32_t)g->first + (uint32_t)i, p->act[j].group); n--; } }
        else if (!live) { for (i = 0; i < g->count; i++) q[i].state = -1; p->nact--; memmove(&p->act[j], &p->act[j+1], (size_t)(p->nact - j) * sizeof p->act[0]); j--; }
    }
    for (i = PROP_SLOTS; i < fragEnd(p); i++) {                     /* 今壊れてできた物も同じフレームに動かす(元は一覧の最後へ足す) */
        Prop *q = &p->prop[i]; if (q->state < 0) continue;
        if (q->hit.dist > 1800.f) { q->state = -1; continue; }
        if ((q->type == 30 || q->type == 36) && q->state == 5 && dot(q->o.angVel, q->o.angVel) < .0004f) q->hit.cls = 29;       /* 軽い破片は、止まったら当たらなくなる */
        step(p, q); p->frags++;
    }
    if (p->alive > p->peak) p->peak = p->alive;
    if (p->frags > p->fragPeak) p->fragPeak = p->frags;
}
int propsVisible(const Props *p, const V3 *cam, PropDraw *out, int max) {
    int i, n = 0, s = propsSlots(p), e = fragEnd(p);
    for (i = 0; i < e && n < max; i++) {
        const Prop *q = &p->prop[i]; PropDraw *o = &out[n]; Axes a; V3 d; const V3 *r[4]; int k;
        if (i == s && s < PROP_SLOTS) { i = PROP_SLOTS - 1; continue; }
        if (q->state < 0 || q->chunk == PRP_NOCHUNK) continue;
        if (cam) { d = sub(q->hit.pos, *cam); if (dot(d, d) >= p->draw * p->draw) continue; } else if (q->hit.dist >= p->draw) continue;
        a = axes(&q->o); r[0] = &a.r; r[1] = &a.u; r[2] = &a.f; r[3] = &q->hit.pos;
        for (k = 0; k < 4; k++) { o->m[k][0] = r[k]->x; o->m[k][1] = r[k]->y; o->m[k][2] = r[k]->z; }
        o->chunk = q->chunk; o->type = q->type; o->moving = q->state != 0; o->groundY = q->groundY; o->slope = q->slope; n++;
    }
    return n;
}
void propShadow(const Prop *q, float m[4][3]) {                     /* 0x7F16D..0x7F1D9 */
    float l = q->slope.x*q->slope.x + q->slope.z*q->slope.z, k = l > 0 ? 1.f / sqrtf(l) : 0;
    m[0][0] = q->slope.x; m[0][1] = q->slope.y; m[0][2] = q->slope.z; m[1][0] = 0; m[1][1] = 1.f; m[1][2] = 0; m[2][0] = -k*q->slope.z; m[2][1] = 0; m[2][2] = k*q->slope.x;
    m[3][0] = q->hit.pos.x; m[3][1] = q->groundY + .1f; m[3][2] = q->hit.pos.z;
}

/* ---- .wal: "CTWL" minx minz nx count size nwall npole nlist npoint | 壁32B | 柱28B | 点 | 格子u16 | 一覧u16 */
typedef struct { char id[4]; int32_t minx, minz, nx, count; float size; int32_t nwall, npole, nlist, npoint; } WalHead;
typedef struct { float nx, nz, x, z, d, top, bottom, len; } Wall;
typedef struct { float pad[2], x, z, r, top, bottom; } Pole;
void propsWalls(void *user, V3 *pos, float r) {
    const WalHead *h = (const WalHead *)user; const Wall *w = (const Wall *)(const void *)(h + 1); const Pole *o = (const Pole *)(const void *)(w + h->nwall);
    const uint16_t *grid = (const uint16_t *)(const void *)((const uint8_t *)(o + h->npole) + 6*h->npoint), *l = grid + h->count; float inv = 1.f / h->size, best[3] = {-FMAX, FMAX, FMAX}, nx[3] = {0}, nz[3] = {0}, d, dep, x, z; int i, k, nw, np;
    i = ((int)floorf(pos->z*inv) - h->minz) * h->nx - h->minx + (int)floorf(pos->x*inv); if (i < 0 || i >= h->count || grid[i] == 0xffff) return;
    l += 2*grid[i]; nw = l[0]; np = l[1]; l += 2;
    for (i = 0; i < nw; i++) {                                      /* 0x27BF0 */
        const Wall *c = &w[l[i]]; float along; if (c->top < pos->y || c->bottom - r > pos->y) continue;
        d = c->nx*pos->x + c->nz*pos->z + c->d; if (!(d < r && d > -r)) continue;
        along = (c->x - pos->x)*c->nz - (c->z - pos->z)*c->nx;
        if (along < 0) { if (!(along > -r)) continue; x = pos->x - c->x; z = pos->z - c->z; d = sqrtf(x*x + z*z); if (!(d < r)) continue; dep = r - d; k = 2; d = d > 0 ? 1.f/d : 0; x *= d; z *= d; }     /* 端 */
        else { if (!(along < c->len)) continue; dep = r - d; x = c->nx; z = c->nz; k = dep > r; }
        if (k ? dep < best[k] : dep > best[0]) { best[k] = dep; nx[k] = x; nz[k] = z; }
    }
    k = best[0] > 0 ? 0 : best[1] < 2.f*r ? 1 : best[2] < r ? 2 : -1;       /* 表側の一番深い壁、裏側の一番浅い壁、端 */
    if (k >= 0) { pos->x += nx[k]*best[k]; pos->z += nz[k]*best[k]; }
    for (i = 0; i < np; i++) {                                      /* 0x27D30 */
        const Pole *c = &o[l[nw + i]]; if (c->top < pos->y || c->bottom - r > pos->y) continue;
        x = pos->x - c->x; z = pos->z - c->z; d = sqrtf(x*x + z*z); if (!(r + c->r > d)) continue;
        dep = r + c->r - d; d = d > 0 ? 1.f/d : 0; pos->x += x*d*dep; pos->z += z*d*dep; return;
    }
}
