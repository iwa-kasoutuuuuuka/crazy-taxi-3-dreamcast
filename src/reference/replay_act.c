/* replay_act.c - replay_act.h と docs/REPLAY2.md を参照
 * 区画: RpaBlock、車 x snap、出来事の列。出来事の1バイト目:
 *   00ssssss 点 / 01ssssss 点とランプ / 10ssssss 消える / 11000000 時刻を進める(可変長) / 11000001 現れる / 11nnnnnn 時刻を n-1 進める
 * 点 = 等速で予測した位置との差 x3 と、向きの差(転がる車は四元数4バイト)。位置は 1/2 単位、向きは 1/1024 周。 */
#include "replay_act.h"
#include <math.h>
#include <string.h>
_Static_assert(sizeof(RpaBlock) == 20, "file layout");
#define AT(m, c, h, i) rpaBlock(m, c, h, i)
#define YAW 1023
const uint8_t *rpaBlock(const uint8_t *mem, uint32_t cap, uint32_t head, uint32_t i) { uint32_t k = head + i; return mem + (size_t)(k >= cap ? k - cap : k) * RPA_BLOCK; }
static int32_t yawDiff(int32_t a, int32_t b) { return ((a - b + 512) & YAW) - 512; }
static int32_t half(float f) { union { float f; uint32_t u; } b; b.f = f; if((b.u & 0x7f800000u) == 0x7f800000u) return 0; f = f > 1e6f ? 1e6f : f < -1e6f ? -1e6f : f; return (int32_t)(f * 2.f + (f < 0 ? -.5f : .5f)); }
static int32_t guess(int32_t k, int32_t o, int32_t dt, int32_t t) { return dt > 0 ? k + (k - o) * t / dt : k; }     /* 等速 */

/* ---- 回転: fwd, up <-> 四元数 / 127 */
static void toQ(const RpaCar *c, int8_t q[4]) {
    const float *f = c->fwd, *u = c->up; float r[3] = { u[1]*f[2] - u[2]*f[1], u[2]*f[0] - u[0]*f[2], u[0]*f[1] - u[1]*f[0] }, v[4], n; int i;      /* 行 = 右、上、前 */
    float t = r[0] + u[1] + f[2];
    if(t > 0) { v[3] = t + 1; v[0] = u[2] - f[1]; v[1] = f[0] - r[2]; v[2] = r[1] - u[0]; }
    else if(r[0] > u[1] && r[0] > f[2]) { v[0] = 1 + r[0] - u[1] - f[2]; v[1] = r[1] + u[0]; v[2] = r[2] + f[0]; v[3] = u[2] - f[1]; }
    else if(u[1] > f[2]) { v[1] = 1 + u[1] - r[0] - f[2]; v[0] = r[1] + u[0]; v[2] = u[2] + f[1]; v[3] = f[0] - r[2]; }
    else { v[2] = 1 + f[2] - r[0] - u[1]; v[0] = r[2] + f[0]; v[1] = u[2] + f[1]; v[3] = r[1] - u[0]; }
    n = v[0]*v[0] + v[1]*v[1] + v[2]*v[2] + v[3]*v[3]; n = n > 1e-6f && n < 1e6f ? 127.f / sqrtf(n) : 0;
    for(i = 0; i < 4; i++) { float x = v[i] * n; q[i] = (int8_t)(int)(x < 0 ? x - .5f : x + .5f); }
    if(!n) q[3] = 127;
}
static void fromQ(const float v[4], float f[3], float u[3]) {
    float n = v[0]*v[0] + v[1]*v[1] + v[2]*v[2] + v[3]*v[3], s; if(!(n > 1.f)) { f[0] = f[1] = 0; f[2] = 1; u[0] = u[2] = 0; u[1] = 1; return; }
    s = 2.f / n;
    f[0] = s*(v[0]*v[2] + v[1]*v[3]); f[1] = s*(v[1]*v[2] - v[0]*v[3]); f[2] = 1 - s*(v[0]*v[0] + v[1]*v[1]);
    u[0] = s*(v[0]*v[1] - v[2]*v[3]); u[1] = 1 - s*(v[0]*v[0] + v[2]*v[2]); u[2] = s*(v[1]*v[2] + v[0]*v[3]);
}

/* ================= 記録 */
typedef struct { uint8_t *p; int n, max, over; } Out;
static void put(Out *o, int b) { if(o->n < o->max) o->p[o->n++] = (uint8_t)b; else o->over = 1; }
static void num(Out *o, int32_t v) { uint32_t z = (uint32_t)v << 1 ^ (uint32_t)(v >> 31); while(z > 127) { put(o, (int)(z & 127) | 128); z >>= 7; } put(o, (int)z); }
static uint8_t *cur(const RpaRec *r) { return (uint8_t *)(uintptr_t)AT(r->mem, r->cap, r->head, r->count - 1); }
static void restart(RpaSlot *s, int32_t t) { int i; memcpy(s->key, s->prev, sizeof s->key); memcpy(s->kq, s->pq, 4); memcpy(s->old, s->key, sizeof s->old); s->kt = t; s->dt = 0; s->flags = s->now; for(i = 0; i < 4; i++) { s->lo[i] = -1e9f; s->hi[i] = 1e9f; } }
static void car(Out *o, int slot, const RpaSlot *s, const int32_t org[3]) {          /* s->prev の位置で */
    int i; put(o, slot); put(o, s->type | (s->now & 7) << 5); put(o, (s->variant + 1) | (s->now >> 3) << 4); put(o, s->color + 1);
    for(i = 0; i < 3; i++) num(o, s->prev[i] - org[i]);
    if(s->now & RPA_FREE) for(i = 0; i < 4; i++) put(o, (uint8_t)s->pq[i]); else { put(o, s->prev[3] & 255); put(o, s->prev[3] >> 8 & 3); }
}
static void clock(RpaRec *r, Out *o, uint32_t t) {
    uint32_t d = t - r->at; if(!d) return;
    if(d <= 62) put(o, (int)(0xc0 | (d + 1))); else { put(o, 0xc0); num(o, (int32_t)d); }
    r->at = t;
}
static void point(RpaRec *r, Out *o, int slot, uint32_t t) {         /* 前の標本を点にする */
    RpaSlot *s = &r->s[slot]; const RpaBlock *b = (const RpaBlock *)(const void *)cur(r); int32_t tb = (int32_t)(t - b->first), d = tb - s->kt, k[4]; int i, lamp = s->now != s->flags;
    clock(r, o, t); put(o, slot | (lamp ? 0x40 : 0)); if(lamp) put(o, s->now);
    for(i = 0; i < 3; i++) num(o, s->prev[i] - guess(s->key[i], s->old[i], s->dt, d));
    if(s->now & RPA_FREE) for(i = 0; i < 4; i++) put(o, (uint8_t)s->pq[i]); else num(o, yawDiff(s->prev[3], s->key[3]));
    memcpy(k, s->key, sizeof k); restart(s, tb); if(d > 0) { memcpy(s->old, k, sizeof k); s->dt = d; }
    r->keys++;
}
static void begin(RpaRec *r, uint32_t t) {                            /* 新しい区画。今いる車を t の位置で書く */
    RpaBlock *b; Out o; int i;
    if(r->count < r->cap) r->count++; else { r->head = r->head + 1 >= r->cap ? 0 : r->head + 1; r->dropped++; }
    b = (RpaBlock *)(void *)cur(r); memset(b, 0, RPA_BLOCK); b->first = t; r->at = t;
    for(i = 0; i < RPA_MAX; i++) if(r->s[i].on) { memcpy(b->org, r->s[i].prev, 12); break; }
    o.p = (uint8_t *)b; o.n = sizeof *b; o.max = RPA_BLOCK - 80; o.over = 0;
    for(i = 0; i < RPA_MAX; i++) if(r->s[i].on) { int n = o.n; car(&o, i, &r->s[i], b->org); if(o.over) { o.over = 0; o.n = n; memset(o.p + n, 0, (size_t)(RPA_BLOCK - n)); r->s[i].on = 0; r->lost++; continue; } b->snap++; restart(&r->s[i], 0); }
    r->used = o.n; b->bytes = (uint16_t)o.n;
}
/* 1回の標本。車を何回かに分けて見られるように、途中の状態を持つ。結果は一度に見た時と同じ */
static struct {
    RpaRec *r; const RpaCar *c; float eye[3]; uint32_t t, at, keys, news, lost; Out o; int n, i, next, ngone, used, kept, quota;
    uint8_t gone[RPA_MAX], took[RPA_MAX * 2], on[RPA_MAX]; RpaSlot keep[RPA_MAX];
} J;
int rpaRecInit(RpaRec *r, void *mem, size_t bytes) {
    if(J.r == r) J.r = NULL;
    memset(r, 0, sizeof *r); if(!mem || (uintptr_t)mem & 3 || bytes / RPA_BLOCK < 2) return 0;
    r->mem = mem; r->cap = (uint32_t)(bytes / RPA_BLOCK); return (int)r->cap;
}
static void first(RpaRec *r) {
    J.o.p = cur(r); J.o.n = r->used; J.o.max = RPA_BLOCK; J.o.over = 0; J.i = J.next = J.ngone = 0; memset(J.took, 0, sizeof J.took);
}
static void look(RpaRec *r, int most) {                               /* most = 見る車の数 */
    const RpaCar *const c = J.c; const float *const eye = J.eye; const int n = J.n; int k, next = J.next; uint8_t *const took = J.took;
    const RpaBlock *b = (const RpaBlock *)(const void *)cur(r); const int32_t tb = (int32_t)(J.t - b->first);
    for(; J.i < RPA_MAX && most > 0; J.i++) {
        const int i = J.i;
        RpaSlot *s = &r->s[i]; int32_t q[4]; int8_t qq[4] = { 0, 0, 0, 0 }; int fl, need; float tol[4], d, x;
        if(!s->on) continue;
        most--;
        if(next < n && c[next].id == s->id) k = next; else for(k = 0; k < n; k++) if(c[k].id == s->id) break;      /* 番号は1台に1つ。たいてい前の車の次に居る */
        if(k == n) { if((int32_t)(r->last - b->first) > s->kt) point(r, &J.o, i, r->last); J.gone[J.ngone++] = (uint8_t)i; s->on = 0; continue; }
        took[k] = 1; next = k + 1; fl = c[k].flags & 31; d = 0;
        for(int j = 0; j < 3; j++) { q[j] = half(c[k].pos[j]); x = c[k].pos[j] - eye[j]; d += x * x; }
        d = sqrtf(d); x = d * (1.f / 120.f); x = x > 1.f ? x < 8.f ? x : 8.f : 1.f; tol[0] = tol[1] = tol[2] = 2.f * x; tol[3] = 6.f + 1.f * x;      /* 1/2 単位、1/1024 周: 0.1〜0.8m、2.5〜5度 */
        if(fl & RPA_FREE) { toQ(&c[k], qq); q[3] = 0; }
        else { x = atan2f(c[k].fwd[0], c[k].fwd[2]) * (1024.f / 6.2831853f); q[3] = (int32_t)(x < 0 ? x - .5f : x + .5f) & YAW; }
        /* 前の点から今の位置まで直線にしてよいか */
        need = fl != s->flags || tb - s->kt > 250 || ((fl & RPA_FREE) && tb - s->kt > 2);
        for(int j = 0; j < 4 && !need; j++) { float sl = (float)(j < 3 ? q[j] - s->key[j] : yawDiff(q[3], s->key[3])) / (float)(tb - s->kt); need = sl < s->lo[j] || sl > s->hi[j]; }
        if(need) { s->now = (uint8_t)fl; if((fl ^ s->flags) & RPA_FREE) { memcpy(s->pq, qq, 4); if(!(fl & RPA_FREE)) s->prev[3] = q[3]; } point(r, &J.o, i, r->last); }
        for(int j = 0; j < 4; j++) {
            float w = 1.f / (float)(tb - s->kt), v = (float)(j < 3 ? q[j] - s->key[j] : yawDiff(q[3], s->key[3])), a = (v - tol[j]) * w, e = (v + tol[j]) * w;
            if(a > s->lo[j]) s->lo[j] = a;
            if(e < s->hi[j]) s->hi[j] = e;
        }
        memcpy(s->prev, q, sizeof q); memcpy(s->pq, qq, 4);
    }
    J.next = next;
}
static int last(RpaRec *r) {                                          /* 消えた車と新しい車。0 = 区画に入らない */
    const RpaCar *const c = J.c; const uint32_t t = J.t; const int n = J.n; int i, k; Out o = J.o;
    const RpaBlock *b = (const RpaBlock *)(const void *)cur(r); const int32_t tb = (int32_t)(t - b->first);
    for(i = 0; i < J.ngone; i++) { clock(r, &o, t); put(&o, 0x80 | J.gone[i]); }
    for(k = 0; k < n && !o.over; k++) if(!J.took[k]) {
        RpaSlot *s; for(i = 0; i < RPA_MAX && r->s[i].on; i++) {}
        if(i == RPA_MAX) { r->lost++; break; }
        s = &r->s[i]; memset(s, 0, sizeof *s); s->on = 1; s->id = c[k].id; s->type = c[k].type & 31; s->variant = c[k].variant < -1 ? -1 : c[k].variant > 14 ? 14 : c[k].variant; s->color = c[k].color < -1 ? -1 : c[k].color > 254 ? 254 : c[k].color; s->now = c[k].flags & 31;
        for(int j = 0; j < 3; j++) s->prev[j] = half(c[k].pos[j]);
        if(s->now & RPA_FREE) toQ(&c[k], s->pq); else { float x = atan2f(c[k].fwd[0], c[k].fwd[2]) * (1024.f / 6.2831853f); s->prev[3] = (int32_t)(x < 0 ? x - .5f : x + .5f) & YAW; }
        clock(r, &o, t); put(&o, 0xc1); car(&o, i, s, b->org); restart(s, tb); r->news++;
    }
    if(o.over) return 0;
    r->used = o.n; ((RpaBlock *)(void *)cur(r))->bytes = (uint16_t)o.n; return 1;
}
static void finish(RpaRec *r) {
    if(J.r != r) return;
    J.r = NULL;
    look(r, RPA_MAX);
    if(!last(r) && J.kept) {
        for(int i = 0; i < RPA_MAX; i++) if(J.on[i]) r->s[i] = J.keep[i]; else r->s[i].on = 0;
        r->at = J.at; r->keys = J.keys; r->news = J.news; r->lost = J.lost; memset(cur(r) + J.used, 0, (size_t)(RPA_BLOCK - J.used));
        begin(r, r->last); first(r); look(r, RPA_MAX); last(r);
    }
    r->last = J.t;
}
void rpaRecStart(RpaRec *r, uint32_t tick, const float eye[3], const RpaCar *c, int n) {
    uint32_t t = tick / RPA_STEP;
    if(J.r) finish(J.r);
    if(!r->mem || tick % RPA_STEP) return;
    if(r->have && t != r->last + 1) { int i; if(t <= r->last) return; for(i = 0; i < RPA_MAX; i++) r->s[i].on = 0; r->have = 0; }     /* 間が空いた */
    if(!r->have) { begin(r, t); r->last = t; r->have = 1; }
    if(n < 0) n = 0;
    int live = 0, i; for(i = 0; i < RPA_MAX; i++) live += r->s[i].on;
    if(t - ((const RpaBlock *)(const void *)cur(r))->first > 30000) begin(r, r->last);
    J.r = r; J.t = t; J.c = c; J.n = n > RPA_MAX * 2 ? RPA_MAX * 2 : n; memcpy(J.eye, eye, sizeof J.eye); J.quota = live / 3 + 1; first(r);
    J.kept = r->used + 40 + (n + live) * 24 > RPA_BLOCK;              /* 1台は多くて 24 バイト。入らないかもしれない: 戻せるように写しておく(空きの中身は読まれない) */
    if(J.kept) { J.at = r->at; J.keys = r->keys; J.news = r->news; J.lost = r->lost; J.used = r->used; for(i = 0; i < RPA_MAX; i++) if((J.on[i] = r->s[i].on) != 0) J.keep[i] = r->s[i]; }
}
void rpaRecMore(RpaRec *r) { if(J.r != r) return; if(J.i < RPA_MAX) look(r, J.quota); else finish(r); }
void rpaRecFlush(RpaRec *r) { finish(r); }
void rpaRecTick(RpaRec *r, uint32_t tick, const float eye[3], const RpaCar *c, int n) { rpaRecStart(r, tick, eye, c, n); finish(r); }
void rpaRecEnd(RpaRec *r) { finish(r); if(r->mem && r->have) { int i; begin(r, r->last); for(i = 0; i < RPA_MAX; i++) r->s[i].on = 0; r->have = 0; } }

/* ================= 再生 */
typedef struct { const uint8_t *p; int n, end, bad; } In;
static int get(In *s) { if(s->n < s->end) return s->p[s->n++]; s->bad = 1; return 0; }
static int32_t gnum(In *s) { uint32_t z = 0; int k = 0, b; do { b = get(s); if(k < 28) z |= (uint32_t)(b & 127) << k; k += 7; } while(b & 128 && k < 35); return (int32_t)(z >> 1) ^ -(int32_t)(z & 1); }
static const RpaBlock *blk(const RpaPlay *p, uint32_t i) { return (const RpaBlock *)(const void *)AT(p->mem, p->cap, p->head, i); }
static int32_t lim(int64_t v) { return v > 4000000 ? 4000000 : v < -4000000 ? -4000000 : (int32_t)v; }      /* 壊れた値でもあふれない */
int rpaOpen(RpaPlay *p, const uint8_t *mem, uint32_t cap, uint32_t head, uint32_t count) {
    uint32_t i; memset(p, 0, sizeof *p); if(!mem || !count || count > cap || head >= cap || (uintptr_t)mem & 3) return 0;
    p->mem = mem; p->cap = cap; p->head = head; p->cached = 0xffffffffu;
    for(i = 0; i < count; i++) { const RpaBlock *b = blk(p, i); if(b->bytes < sizeof *b || b->bytes > RPA_BLOCK || b->snap > RPA_MAX || b->first > 0x3ffffffu || (i && b->first < blk(p, i - 1)->first)) return 0; for(int k = 0; k < 3; k++) if(b->org[k] > 4000000 || b->org[k] < -4000000) return 0; }
    p->count = count; return 1;
}
static int gcar(In *s, const RpaBlock *b, RpaKey *k, RpaLife *l) {
    int a, i; memset(k, 0, sizeof *k); memset(l, 0, sizeof *l);
    l->slot = (uint8_t)(get(s) & 63); a = get(s); l->type = (uint8_t)(a & 31); k->flags = (uint8_t)(a >> 5); a = get(s); l->variant = (int8_t)((a & 15) - 1); k->flags |= (uint8_t)((a >> 4 & 3) << 3); l->color = (int16_t)(get(s) - 1);
    for(i = 0; i < 3; i++) k->p[i] = lim((int64_t)b->org[i] + gnum(s));
    if(k->flags & RPA_FREE) for(i = 0; i < 4; i++) k->q[i] = (int8_t)(uint8_t)get(s); else { k->p[3] = get(s); k->p[3] |= (get(s) & 3) << 8; }
    k->next = -1; l->end = -1; return !s->bad;
}
static void decode(RpaPlay *p, uint32_t bi) {
    const RpaBlock *b = blk(p, bi); In s; int16_t live[RPA_MAX], before[RPA_MAX]; int i; int32_t t = 0; RpaKey k; RpaLife l;
    if(p->cached == bi) return;
    p->cached = bi; p->nkey = p->nlife = 0; for(i = 0; i < RPA_MAX; i++) live[i] = before[i] = -1;
    s.p = (const uint8_t *)b; s.n = sizeof *b; s.end = b->bytes; s.bad = 0;
#define ADD(tt) do { if(p->nkey >= RPA_KEYS || p->nlife >= RPA_LIVES) return; k.t = (uint16_t)(tt); l.first = l.last = (int16_t)p->nkey; p->key[p->nkey++] = k; live[l.slot] = (int16_t)p->nlife; before[l.slot] = -1; p->life[p->nlife++] = l; } while(0)
    for(i = 0; i < b->snap; i++) { if(!gcar(&s, b, &k, &l)) return; ADD(0); }
    while(s.n < s.end && !s.bad) {
        int op = get(&s), slot = op & 63;
        if(op == 0xc0) { int32_t d = gnum(&s); t = d < 0 || d > 60000 - t ? 60000 : t + d; continue; }
        if(op == 0xc1) { if(!gcar(&s, b, &k, &l)) return; if(live[l.slot] >= 0) p->life[live[l.slot]].end = (int16_t)(t > 32000 ? 32000 : t); ADD(t); continue; }
        if(op > 0xc1) { t += slot - 1; if(t > 60000) t = 60000; continue; }
        if(live[slot] < 0) return;                                    /* 壊れている */
        { RpaLife *L = &p->life[live[slot]]; const RpaKey *a = &p->key[L->last], *z = before[slot] >= 0 ? &p->key[before[slot]] : a;
          if(op & 0x80) { L->end = (int16_t)(t > 32000 ? 32000 : t); live[slot] = -1; continue; }
          k = *a; k.next = -1; k.t = (uint16_t)t; if(op & 0x40) k.flags = (uint8_t)(get(&s) & 31);
          { int32_t dt = a->t - z->t, d = t - a->t; for(i = 0; i < 3; i++) k.p[i] = lim((int64_t)(dt > 0 ? a->p[i] + (int64_t)(a->p[i] - z->p[i]) * d / dt : a->p[i]) + gnum(&s)); }
          if(k.flags & RPA_FREE) { for(i = 0; i < 4; i++) k.q[i] = (int8_t)(uint8_t)get(&s); if(!(a->flags & RPA_FREE)) k.p[3] = 0; } else k.p[3] = (k.p[3] + gnum(&s)) & YAW;
          if(s.bad || p->nkey >= RPA_KEYS) return;
          before[slot] = k.t > a->t ? L->last : -1;            /* 同じ時刻に書き直した点の後は、速さなしで予測する(記録側と同じ) */
          p->key[L->last].next = (int16_t)p->nkey; L->last = (int16_t)p->nkey; p->key[p->nkey++] = k; }
    }
    /* 次の区画の始めの位置へつなぐ */
    if(bi + 1 < p->count && !s.bad) {
        const RpaBlock *n = blk(p, bi + 1); uint32_t d = n->first - b->first; In q; q.p = (const uint8_t *)n; q.n = sizeof *n; q.end = n->bytes; q.bad = 0;
        if(d <= 60000) for(i = 0; i < n->snap; i++) {
            if(!gcar(&q, n, &k, &l) || p->nkey >= RPA_KEYS) return;
            if(live[l.slot] < 0 || p->life[live[l.slot]].type != l.type) continue;
            { RpaLife *L = &p->life[live[l.slot]]; if(d <= p->key[L->last].t) continue; k.t = (uint16_t)d; p->key[L->last].next = (int16_t)p->nkey; L->last = (int16_t)p->nkey; p->key[p->nkey++] = k; }
        }
    }
}
int rpaAt(RpaPlay *p, float tick, RpaCar *out, int max) {
    uint32_t lo = 0, hi; float t = tick * (1.f / RPA_STEP); int i, n = 0;
    if(!p->count || !(t >= (float)blk(p, 0)->first) || !(t < (float)blk(p, p->count - 1)->first + 1.f)) return 0;
    hi = p->count - 1; while(lo < hi) { uint32_t m = (lo + hi + 1) >> 1; if((float)blk(p, m)->first <= t) lo = m; else hi = m - 1; }
    decode(p, lo); t -= (float)blk(p, lo)->first;
    for(i = 0; i < p->nlife && n < max; i++) {
        const RpaLife *l = &p->life[i]; const RpaKey *a = &p->key[l->first], *b; RpaCar *c = &out[n]; float u, dt; int j, guard = 0;
        if(t < (float)a->t || (l->end >= 0 && t >= (float)l->end)) continue;
        while(a->next >= 0 && (float)p->key[a->next].t <= t && guard++ < RPA_KEYS) a = &p->key[a->next];
        b = a->next >= 0 ? &p->key[a->next] : a; dt = (float)(b->t - a->t); u = dt > 0 ? (t - (float)a->t) / dt : 0;
        memset(c, 0, sizeof *c); c->id = l->slot; c->type = l->type; c->color = l->color; c->variant = l->variant; c->flags = a->flags; n++;
        for(j = 0; j < 3; j++) { c->pos[j] = ((float)a->p[j] + (float)(b->p[j] - a->p[j]) * u) * .5f; c->vel[j] = dt > 0 ? (float)(b->p[j] - a->p[j]) * .5f / (dt * RPA_STEP) : 0; }
        if(a->flags & RPA_FREE) {
            const int8_t *q = b->flags & RPA_FREE ? b->q : a->q; float v[4], g = 0; for(j = 0; j < 4; j++) g += (float)a->q[j] * (float)q[j];
            for(j = 0; j < 4; j++) v[j] = (float)a->q[j] * (1.f - u) + (float)q[j] * (g < 0 ? -u : u);
            fromQ(v, c->fwd, c->up);
        } else { float y = ((float)a->p[3] + (b->flags & RPA_FREE ? 0 : (float)yawDiff(b->p[3], a->p[3]) * u)) * (6.2831853f / 1024.f); c->fwd[0] = sinf(y); c->fwd[2] = cosf(y); c->up[1] = 1.f; }
    }
    return n;
}

/* ================= 線路の上の物 */
_Static_assert(sizeof(RptKey) == 8, "file layout");
static const RptKey *rk(const RptKey *k, uint32_t cap, uint32_t head, uint32_t i) { i += head; return &k[i >= cap ? i - cap : i]; }
int rptRecInit(RptRec *r, void *mem, size_t bytes, int len0, int len1) {
    memset(r, 0, sizeof *r); if(!mem || (uintptr_t)mem & 3 || bytes / sizeof(RptKey) < RPT_PRE * 2) return 0;
    r->k = mem; r->cap = (uint32_t)(bytes / sizeof(RptKey)); r->len[0] = len0; r->len[1] = len1; return 1;
}
static void rkey(RptRec *r, int ch, uint32_t t, int fl, int32_t v) {
    uint32_t i; if(r->count < r->cap) r->count++; else { r->head = r->head + 1 >= r->cap ? 0 : r->head + 1; r->lost++; }
    i = r->head + r->count - 1; if(i >= r->cap) i -= r->cap;
    r->k[i].at = t << 8 | (uint32_t)fl << 4 | (uint32_t)ch; r->k[i].v = (uint32_t)v;
}
static int32_t apart(int turn, int32_t a, int32_t b) { return turn ? (int32_t)(int16_t)(uint16_t)(b - a) : b - a; }
void rptRecTick(RptRec *r, uint32_t tick, const RptAt in[RPT_CH]) {
    const uint32_t t = tick / RPA_STEP; int ch, pass;
    if(!r->k || tick % RPA_STEP || t > 0xffffffu || (r->count && t <= r->last && r->have)) return;
    if(r->have && t != r->last + 1) for(ch = 0; ch < RPT_CH; ch++) if(r->c[ch].on) { rkey(r, ch, r->last, RPT_GONE, 0); r->c[ch].on = 0; }
    for(pass = 0; pass < 2; pass++) for(ch = 0; ch < RPT_CH; ch++) {        /* 先に1つ前の時刻の点、次に今の時刻の点: 書いた順がいつも時刻の順になる */
        __typeof__(&r->c[0]) c = &r->c[ch]; const RptAt *n = &in[ch]; const int turn = n->turn != 0; const int32_t len = ch < 8 ? r->len[ch >> 2] * RPT_ONE : 0;
        const int32_t d = c->on && n->on && c->turn == turn ? apart(turn, c->pv, n->v) : 0, near = turn ? 4 * 256 : 3 * RPT_ONE;
        const int join = c->on && n->on && !turn && !c->turn && d < 0 && d + len < near && d + len >= 0, cut = c->on && !join && (!n->on || c->turn != turn || d > near || d < -near);
        if(!pass) {
            int need = join || cut; float w, x, tol = turn ? 48.f : 40.f;
            if(!c->on || (int32_t)t <= c->t) continue;
            w = 1.f / (float)((int32_t)t - c->t);
            if(!need) { x = (float)apart(turn, c->v, n->v) * w; need = x < c->lo || x > c->hi || (turn && (int32_t)t - c->t > 250); }
            if(need && (int32_t)r->last > c->t) { rkey(r, ch, r->last, c->turn ? RPT_TURN : 0, c->pv); c->v = c->pv; c->t = (int32_t)r->last; c->lo = -1e9f; c->hi = 1e9f; w = 1.f; }
            if(join || cut) continue;
            x = (float)apart(turn, c->v, n->v); if((x - tol) * w > c->lo) c->lo = (x - tol) * w;
            if((x + tol) * w < c->hi) c->hi = (x + tol) * w;
        } else {
            if(!n->on) { if(c->on) rkey(r, ch, t, RPT_GONE, 0); c->on = c->seen = 0; continue; }
            if(!c->on && ++c->seen < 2) continue;                     /* 出てすぐ消える列車(線の端で8フレームごとに起きる)で輪を使い切らない */
            if(!c->on || cut || join) { rkey(r, ch, t, (turn ? RPT_TURN : 0) | (join ? RPT_JOIN : RPT_NEW), n->v); c->on = 1; c->turn = turn; c->v = n->v; c->t = (int32_t)t; c->lo = -1e9f; c->hi = 1e9f; }
            c->pv = n->v;
        }
    }
    r->last = t; r->have = 1;
}
void rptRecEnd(RptRec *r) { int ch; if(!r->k || !r->have) return; for(ch = 0; ch < RPT_CH; ch++) if(r->c[ch].on) { if((int32_t)r->last > r->c[ch].t) rkey(r, ch, r->last, r->c[ch].turn ? RPT_TURN : 0, r->c[ch].pv); r->c[ch].on = 0; } r->have = 0; }
uint32_t rptCut(const RptRec *r, uint32_t first, RptKey pre[RPT_PRE], uint32_t *skip) {
    int32_t a[RPT_CH], u[RPT_CH]; uint32_t i, n = 0, x; int ch;
    for(ch = 0; ch < RPT_CH; ch++) a[ch] = u[ch] = -1;
    for(i = 0; i < r->count; i++) { const RptKey *k = rk(r->k, r->cap, r->head, i); if(k->at >> 8 > first) break; ch = (int)(k->at & 15); if(k->at >> 4 & RPT_GONE) a[ch] = u[ch] = -1; else { a[ch] = (int32_t)i; if(!(k->at >> 4 & RPT_TURN)) u[ch] = (int32_t)i; } }
    *skip = i;
    for(x = 0; x < i; x++) for(ch = 0; ch < RPT_CH; ch++) if((int32_t)x == a[ch] || (int32_t)x == u[ch]) { pre[n] = *rk(r->k, r->cap, r->head, x); pre[n].at = (pre[n].at & ~(uint32_t)(RPT_JOIN << 4)) | RPT_NEW << 4; n++; break; }     /* 時刻の順のまま */
    return n;
}
int rptOpen(RptPlay *p, const RptKey *k, uint32_t cap, uint32_t head, uint32_t count, int len0, int len1) {
    uint32_t i, was = 0; memset(p, 0, sizeof *p); if(!k || (uintptr_t)k & 3 || !count || count > cap || head >= cap || len0 < 1 || len1 < 0) return 0;
    for(i = 0; i < count; i++) { const RptKey *q = rk(k, cap, head, i); const uint32_t t = q->at >> 8, ch = q->at & 15, fl = q->at >> 4 & 15;
        if(t < was || ch >= RPT_CH || (ch >= 8 && !(fl & (RPT_TURN | RPT_GONE))) || (ch < 8 && !(fl & (RPT_TURN | RPT_GONE)) && q->v >= (uint32_t)(ch < 4 ? len0 : len1) * RPT_ONE)) return 0;
        was = t; }
    p->k = k; p->cap = cap; p->head = head; p->count = count; p->len[0] = len0; p->len[1] = len1; p->was = -1.f; return 1;
}
void rptAt(RptPlay *p, float tick, RptAt out[RPT_CH]) {
    const float t = tick * (1.f / RPA_STEP); int ch;
    memset(out, 0, sizeof *out * RPT_CH); if(!p->count) return;
    if(t < p->was) { p->pos = 0; memset(p->c, 0, sizeof p->c); }              /* 戻る時は始めから数え直す */
    p->was = t;
    for(; p->pos < p->count; p->pos++) {
        const RptKey *k = rk(p->k, p->cap, p->head, p->pos); __typeof__(&p->c[0]) c = &p->c[k->at & 15]; if((float)(k->at >> 8) > t) break;
        c->b = 0; if(k->at >> 4 & RPT_GONE) { c->a = c->u = 0; continue; }
        c->a = (int32_t)p->pos + 1; if(!(k->at >> 4 & RPT_TURN)) c->u = c->a;
    }
    for(ch = 0; ch < RPT_CH; ch++) {
        __typeof__(&p->c[0]) c = &p->c[ch]; const RptKey *a, *b; RptAt *o = &out[ch]; int turn; int32_t d; float dt, f; const int32_t len = ch < 8 ? p->len[ch >> 2] * RPT_ONE : 0;
        if(!c->a) continue;
        if(!c->b) { uint32_t i; for(i = (uint32_t)c->a; i < p->count && (int)(rk(p->k, p->cap, p->head, i)->at & 15) != ch; i++) {} c->b = i < p->count ? (int32_t)i + 1 : -1; }
        a = rk(p->k, p->cap, p->head, (uint32_t)c->a - 1); turn = (int)(a->at >> 6 & 1); o->on = 1; o->turn = turn; o->v = (int32_t)a->v; if(c->u) o->hold = rk(p->k, p->cap, p->head, (uint32_t)c->u - 1)->v; else if(turn && ch < 8) { o->on = 0; continue; }
        if(c->b < 0) continue;
        b = rk(p->k, p->cap, p->head, (uint32_t)c->b - 1); if(b->at >> 4 & (RPT_NEW | RPT_GONE) || (int)(b->at >> 6 & 1) != turn) continue;
        dt = (float)((b->at >> 8) - (a->at >> 8)); if(!(dt > 0)) continue;
        d = apart(turn, (int32_t)a->v, (int32_t)b->v); if(b->at >> 4 & RPT_JOIN) d += len;
        f = (t - (float)(a->at >> 8)) / dt; o->rate = (float)d / (dt * RPA_STEP); o->v += (int32_t)((float)d * (f > 1.f ? 1.f : f)); if(turn) o->v &= 0xffff; else if(o->v >= len) o->v -= len;
    }
}
