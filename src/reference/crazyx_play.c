/* crazyx_play.c - crazyx_play.h を見る */
#include <math.h>
#include <string.h>
#include "crazyx_play.h"

/* ================= 記録 ================= */
static uint32_t word(uint32_t tick, int id) { return tick << 8 | (uint32_t)(id & 255); }
void cxeAdd(CxEvents *e, uint32_t tick, int id) { if (e->n < CXE_WORDS - (id != CXE_END)) e->w[e->n++] = word(tick, id); }      /* 最後の1語は終わりのために残す */
void cxePoint(CxEvents *e, uint32_t tick, int id, const float at[3]) { if (e->n + 4 >= CXE_WORDS - 48) return; e->w[e->n++] = word(tick, id); memcpy(e->w + e->n, at, 12); e->n += 3; }
void cxeCar(CxEvents *e, uint32_t tick, const float pos[3], const float vel[3]) {
    if (e->n + 7 >= CXE_WORDS - 48) return;                             /* 残りは当たりだけのために。その時の破片は、記録の車の速度で飛ぶ */
    e->w[e->n++] = word(tick, CXE_CAR); memcpy(e->w + e->n, pos, 12); memcpy(e->w + e->n + 3, vel, 12); e->n += 6;
}
void cxeDrop(CxEvents *e, uint32_t tick) {
    int i = 0; while (i < e->n && e->w[i] >> 8 < tick) i += 1 + CXE_MORE(e->w[i] & 255);
    if (i > e->n) i = e->n;
    memmove(e->w, e->w + i, (size_t)(e->n - i) * sizeof *e->w); e->n -= i;
}
int cxeOk(const uint32_t *w, int n) {
    uint32_t t = 0; int i, k, more;
    if (n < 0 || n > CXE_WORDS) return 0;
    for (i = 0; i < n; i++) {
        if (w[i] >> 8 < t) return 0;
        t = w[i] >> 8;
        if ((more = CXE_MORE(w[i] & 255)) != 0) {
            if (n - i <= more) return 0;
            for (k = 1; k <= more; k++) { float f; memcpy(&f, &w[i + k], 4); if ((w[i + k] >> 23 & 255) == 255 || !(f > -1e6f && f < 1e6f)) return 0; }
            i += more;
        }
    }
    return 1;
}
uint32_t cxeWhen(const uint32_t *w, int n, int id) {
    int i; for (i = 0; i < n; i++) { if ((w[i] & 255) == (uint32_t)id) return (w[i] >> 8) + 1; i += CXE_MORE(w[i] & 255); }
    return 0;
}

/* ================= 控え ================= */
typedef struct { int n, left, started, value, spawn, spawn_i, why; float dist; uint32_t rnd, crt; int frame, logs; } Keep;
static void take(CxPlay *p, const CxObjs *b) {
    const uint32_t need = (uint32_t)(sizeof(Keep) + (size_t)b->n * sizeof(CxObj)); Keep k; int i;
    while (p->keys >= CXP_KEYS || p->used + need > p->cap) {        /* 一杯: 1つおきに捨てて、間隔を倍にする */
        uint32_t to = 0; int j = 0; if (p->keys < 4) return;
        for (i = 1; i < p->keys; i += 2) {
            uint32_t len = (i + 1 < p->keys ? p->key[i + 1].off : p->used) - p->key[i].off;
            memmove(p->mem + to, p->mem + p->key[i].off, len); p->key[j].step = p->key[i].step; p->key[j++].off = to; to += len;
        }
        p->keys = j; p->used = to; p->every *= 2; if (p->at % p->every) return;
    }
    k.n = b->n; k.left = b->left; k.started = b->started; k.value = b->value; k.spawn = b->spawn; k.spawn_i = b->spawn_i; k.why = b->why; k.dist = b->dist; k.rnd = b->rnd; k.crt = b->crt; k.frame = b->frame; k.logs = b->logs;
    p->key[p->keys].step = p->at; p->key[p->keys++].off = p->used; memcpy(p->mem + p->used, &k, sizeof k); memcpy(p->mem + p->used + sizeof k, b->o, (size_t)b->n * sizeof(CxObj)); p->used += need;
}
static void back(CxPlay *p, CxObjs *b, int n) {                     /* n ステップ目をこれから計算できる、最も近い所へ */
    int lo = 0, hi = p->keys; Keep k;
    while (lo < hi) { int m = (lo + hi) >> 1; if (p->key[m].step < n) lo = m + 1; else hi = m; }
    if (!lo) { cxo_init(b, p->stage, p->w, p->seed); p->at = 0; return; }
    memcpy(&k, p->mem + p->key[lo - 1].off, sizeof k); memcpy(b->o, p->mem + p->key[lo - 1].off + sizeof k, (size_t)k.n * sizeof(CxObj)); p->at = p->key[lo - 1].step;
    b->n = k.n; b->left = k.left; b->started = k.started; b->value = k.value; b->spawn = k.spawn; b->spawn_i = k.spawn_i; b->why = k.why; b->dist = k.dist; b->rnd = k.rnd; b->crt = k.crt; b->frame = k.frame; b->logs = k.logs;
}

/* ================= 再生 ================= */
static int hitStage(int s) { return s == 1 || s == 2 || s == 4 || s == 6 || s == 10; }
static void one(CxPlay *p, CxObjs *b, const float pos[3], const float vel[3]) {
    CxCar c; const int k = ++p->at, on = !p->end || k <= p->end; int lo = 0, hi = p->hits, i;
    memset(&c, 0, sizeof c); memcpy(c.pos, pos, 12); memcpy(c.vel, vel, 12); b->nsound = b->nfx = 0;
    if (k == 1) cxo_begin(b); else if (p->stage == 10 && (on || k == p->end + 1)) cxo_logs(b);
    if (k <= p->known) {
        while (lo < hi) { int m = (lo + hi) >> 1; if (p->hit[m].step < k) lo = m + 1; else hi = m; }
        b->told = 1; b->nhit = 0;
        for (i = lo; i < p->hits && p->hit[i].step == k && b->nhit < CXO_HIT; i++) {
            CxpHit *h = &p->hit[i]; if (!h->have) { memcpy(h->pos, pos, 12); memcpy(h->vel, vel, 12); h->have = 1; }
            memcpy(c.pos, h->pos, 12); memcpy(c.vel, h->vel, 12); b->hit[b->nhit++] = h->id;
        }
        cxo_step(b, &c, on ? 1 : 3, on);
    } else {
        b->told = 0; cxo_step(b, &c, on ? 1 : 3, on); p->known = k;
        for (i = 0; i < b->nhit && p->hits < CXP_HITS; i++) { CxpHit *h = &p->hit[p->hits++]; h->step = k; h->id = b->hit[i]; h->have = 1; memcpy(h->pos, pos, 12); memcpy(h->vel, vel, 12); }
    }
    if (k % p->every == 0 && (!p->keys || p->key[p->keys - 1].step < k)) take(p, b);
}
int cxpOpen(CxPlay *p, CxObjs *b, int stage, const CxWorld *w, uint32_t seed, uint32_t first, const uint32_t *ev, int n, void *mem, size_t bytes) {
    int i; static const float O[3] = {0, 0, 0};
    memset(p, 0, sizeof *p); p->stage = stage; p->w = w; p->seed = seed; p->first = (int32_t)first; p->mem = mem; p->cap = mem ? (uint32_t)bytes : 0; p->every = CXP_EVERY;
    if (ev && n > 0 && cxeOk(ev, n)) {
        for (i = 0; i < n; i++) {
            const int id = (int)(ev[i] & 255), k = (int)(ev[i] >> 8) + 1;
            if (id < CXE_HITS) { if (p->hits < CXP_HITS) { CxpHit *h = &p->hit[p->hits++]; h->step = k; h->id = (uint8_t)id; } }
            else if (id == CXE_CAR) { if (p->hits) { CxpHit *h = &p->hit[p->hits - 1]; memcpy(h->pos, ev + i + 1, 12); memcpy(h->vel, ev + i + 4, 12); h->have = 1; } i += 6; }
            else if (id == CXE_END) p->end = k - 1;
            else i += CXE_MORE(id);
        }
        p->known = 0x7fffffff;
    } else if (first && hitStage(stage)) return 0;
    if (first > 36000) return 0;                                     /* 10分。壊れた値で止まらないように */
    back(p, b, 1); while (p->at < p->first) one(p, b, O, O);          /* 残っていない初めの部分 */
    return 1;
}
void cxpGo(CxPlay *p, CxObjs *b, uint32_t tick, const float pos[3], const float vel[3]) {
    const int n = (int)tick + 1, was = p->at; int from, i;
    p->nsound = 0; if (n <= p->at) back(p, b, n);
    from = p->at;
    while (p->at < n) {
        float q[3], v[3], t = p->at >= was ? (float)(p->at + 1 - from) / (float)(n - from) : 1.f;     /* 早送り: 間の車は直線で */
        for (i = 0; i < 3; i++) { q[i] = was ? p->pos[i] + (pos[i] - p->pos[i]) * t : pos[i]; v[i] = was ? p->vel[i] + (vel[i] - p->vel[i]) * t : vel[i]; }
        b->nodraw = p->at < n - 1; one(p, b, q, v); b->nodraw = 0;
        if (p->at > was) for (i = 0; i < b->nsound && p->nsound < CXO_SND; i++) p->sound[p->nsound++] = b->sound[i];
    }
    memcpy(p->pos, pos, 12); memcpy(p->vel, vel, 12);
}

/* ================= 2-F のピン ================= */
static const float PIN0[3] = { -8192.f, -4096.f, -14336.f };           /* 場所の範囲: 0〜16383 をこれに足す */
static void toQuat(const float f[3], const float u[3], float q[4]) {   /* x軸 = up×fwd */
    const float r[3] = { u[1]*f[2] - u[2]*f[1], u[2]*f[0] - u[0]*f[2], u[0]*f[1] - u[1]*f[0] }, t = r[0] + u[1] + f[2]; float s; int i;
    if (t > 0) { q[3] = t + 1.f; q[0] = u[2] - f[1]; q[1] = f[0] - r[2]; q[2] = r[1] - u[0]; }
    else if (r[0] > u[1] && r[0] > f[2]) { q[0] = 1.f + r[0] - u[1] - f[2]; q[1] = r[1] + u[0]; q[2] = r[2] + f[0]; q[3] = u[2] - f[1]; }
    else if (u[1] > f[2]) { q[1] = 1.f - r[0] + u[1] - f[2]; q[0] = r[1] + u[0]; q[2] = u[2] + f[1]; q[3] = f[0] - r[2]; }
    else { q[2] = 1.f - r[0] - u[1] + f[2]; q[0] = r[2] + f[0]; q[1] = u[2] + f[1]; q[3] = r[1] - u[0]; }
    s = q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]; s = s > 1e-12f ? 1.f / sqrtf(s) : 0; for (i = 0; i < 4; i++) q[i] *= s;
    if (s == 0) q[3] = 1.f;
}
static void fromQuat(const float q[4], PinPose *o) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    o->up[0] = 2*(x*y - w*z); o->up[1] = 1 - 2*(x*x + z*z); o->up[2] = 2*(y*z + w*x); o->fwd[0] = 2*(x*z + w*y); o->fwd[1] = 2*(y*z - w*x); o->fwd[2] = 1 - 2*(x*x + y*y);
}
static PinKey pack(const PinPose *p, uint32_t tick, int pin) {
    PinKey k; float q[4], s; int i, b = 0; uint32_t v = 0; k.t = (uint16_t)(tick > 0xffff ? 0xffff : tick); k.pin = (uint16_t)pin;
    for (i = 0; i < 3; i++) { float x = (p->pos[i] - PIN0[i]) * 4.f + .5f; k.p[i] = (uint16_t)(!(x > 0) ? 0 : x > 65535.f ? 65535 : (int)x); }
    toQuat(p->fwd, p->up, q); for (i = 1; i < 4; i++) if (fabsf(q[i]) > fabsf(q[b])) b = i;
    s = q[b] < 0 ? -1.f : 1.f;
    for (i = 0; i < 4; i++) if (i != b) { int n = (int)(q[i]*s*722.f + 512.5f); v = v << 10 | (uint32_t)(n < 0 ? 0 : n > 1023 ? 1023 : n); }      /* 小さい3つは ±0.7071 まで */
    v |= (uint32_t)b << 30; k.q[0] = (uint16_t)v; k.q[1] = (uint16_t)(v >> 16); return k;
}
static void unpack(const PinKey *k, float p[3], float q[4]) {
    const uint32_t v = k->q[0] | (uint32_t)k->q[1] << 16; const int b = (int)(v >> 30); int i, n = 20; float s = 1.f;
    for (i = 0; i < 3; i++) p[i] = (float)k->p[i]*.25f + PIN0[i];
    for (i = 0; i < 4; i++) if (i != b) { q[i] = (float)((int)(v >> n & 1023) - 512)*(1.f/722.f); s -= q[i]*q[i]; n -= 10; }
    q[b] = s > 0 ? sqrtf(s) : 0;
}
static void between(const PinKey *a, const PinKey *b, float t, float p[3], float q[4]) {
    float p2[3], q2[4], u = b->t > a->t ? (t - (float)a->t) / (float)(b->t - a->t) : 1.f, d, s; int i;
    unpack(a, p, q); unpack(b, p2, q2); u = u < 0 ? 0 : u > 1.f ? 1.f : u;
    for (i = 0; i < 3; i++) p[i] += (p2[i] - p[i])*u;
    d = q[0]*q2[0] + q[1]*q2[1] + q[2]*q2[2] + q[3]*q2[3]; s = d < 0 ? -1.f : 1.f;
    for (i = 0; i < 4; i++) q[i] += (q2[i]*s - q[i])*u;
    d = q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]; d = d > 1e-6f ? 1.f / sqrtf(d) : 0; for (i = 0; i < 4; i++) q[i] *= d;
}
static int samePlace(const PinKey *a, const PinKey *b) { return !memcmp(a->p, b->p, sizeof a->p) && !memcmp(a->q, b->q, sizeof a->q); }
static int nearPlace(const PinKey *a, const PinKey *b) {               /* 静まりかけの震え */
    float p[3], q[4], p2[3], q2[4], d; unpack(a, p, q); unpack(b, p2, q2); d = fabsf(q[0]*q2[0] + q[1]*q2[1] + q[2]*q2[2] + q[3]*q2[3]);
    return fabsf(p[0] - p2[0]) < .4f && fabsf(p[1] - p2[1]) < .4f && fabsf(p[2] - p2[2]) < .4f && d > .9998f;
}
void pinRecInit(PinRec *r, void *mem, size_t bytes) { memset(r, 0, sizeof *r); r->k = mem; r->cap = mem ? (int32_t)(bytes / sizeof(PinKey)) : 0; if (r->cap > PIN_POINTS) r->cap = PIN_POINTS; }
static void key(PinRec *r, PinKey k) { if (r->n < r->cap) r->k[r->n++] = k; else r->lost++; }
void pinRecTick(PinRec *r, uint32_t tick, const PinPose p[PIN_MAX]) {
    int i, j;
    if (!r->cap || tick > 0xffff) return;
    for (i = 0; i < PIN_MAX; i++) {
        PinKey c; if (!p[i].there) continue;
        c = pack(&p[i], tick, i);
        if (!r->s[i].seen) { r->s[i].seen = r->s[i].still = 1; r->s[i].last = c; continue; }
        if (r->s[i].still) {                                            /* 止まっている。last = 最後に見た所 */
            if (nearPlace(&r->s[i].last, &c)) { r->s[i].last.t = c.t; continue; }
            key(r, r->s[i].last); r->s[i].still = 0; r->s[i].pend[0] = c; r->s[i].npend = 1; continue;
        }
        j = r->s[i].npend;
        if (samePlace(&r->s[i].pend[j - 1], &c) || (j > 1 && nearPlace(&r->s[i].pend[j - 1], &c) && nearPlace(&r->s[i].pend[j - 2], &c))) { r->s[i].last = r->s[i].pend[j - 1]; key(r, r->s[i].last); r->s[i].last.t = c.t; r->s[i].still = 1; r->s[i].npend = 0; continue; }
        if (j < PIN_PEND) for (j = 0; j < r->s[i].npend; j++) {
            float a[3], qa[4], b[3], qb[4], d; between(&r->s[i].last, &c, (float)r->s[i].pend[j].t, a, qa); unpack(&r->s[i].pend[j], b, qb);
            d = fabsf(qa[0]*qb[0] + qa[1]*qb[1] + qa[2]*qb[2] + qa[3]*qb[3]);
            if (d < .9914f || (a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2]) > 4.f) break;      /* 15度、20 cm */
        }
        else j = -1;
        if (j < r->s[i].npend) { r->s[i].last = r->s[i].pend[r->s[i].npend - 1]; key(r, r->s[i].last); r->s[i].npend = 0; }
        r->s[i].pend[(int)r->s[i].npend++] = c;
    }
}
void pinRecEnd(PinRec *r) { int i; for (i = 0; i < PIN_MAX; i++) if (r->s[i].npend) { key(r, r->s[i].pend[r->s[i].npend - 1]); r->s[i].npend = 0; } }

int pinOpen(PinPlay *p, const void *mem, uint32_t n) {
    const PinKey *k = mem; uint32_t i; int j, at = 0;
    memset(p, 0, sizeof *p); if (!mem || !n || n > PIN_POINTS) return 0;
    for (i = 0; i < n; i++) if (k[i].pin >= PIN_MAX) return 0;
    for (j = 0; j < PIN_MAX; j++) {
        p->first[j] = p->at[j] = (int16_t)at;
        for (i = 0; i < n; i++) if (k[i].pin == j) { if (at > p->first[j] && k[p->order[at - 1]].t > k[i].t) return 0; p->order[at++] = (uint16_t)i; }
    }
    p->first[PIN_MAX] = (int16_t)at; p->k = k; p->n = (int32_t)n; return 1;
}
int pinAt(PinPlay *p, int pin, float tick, PinPose *o) {
    int a = p->first[pin], e = p->first[pin + 1], i = p->at[pin]; float q[4];
    if (a == e || tick < (float)p->k[p->order[a]].t) return 0;
    while (i + 1 < e && (float)p->k[p->order[i + 1]].t <= tick) i++;
    while (i > a && (float)p->k[p->order[i]].t > tick) i--;
    p->at[pin] = (int16_t)i; between(&p->k[p->order[i]], &p->k[p->order[i + 1 < e ? i + 1 : i]], tick, o->pos, q); fromQuat(q, o); o->there = 1; return 1;
}
