/* Crazy Taxi 3 (Xbox default.xbe) の歩行者の参照実装。番地は元コード、定数は元コードの値。検証: tools/peds_check.py
 * 流れ(0x246xx): 自車 → 客 → 小物の組 0x7FBA0 → 歩行者 0x749F0 → 他車 → 衝突 0x272A0 → 小物の更新。歩行者は衝突の一覧に入らない(車は当たらない)。 */
#include <math.h>
#include <string.h>
#include "peds_ref.h"
#define A2R 9.58738e-05f

const uint32_t pedMotion[20] = {0x1AA90,0x1B2A0,0x1B9C0,0x1C07C,0x1C620,0x1CB10,0x1D000,0x1D4F0,0x1D9E0,0x1DED0,0x1E500,0x1E9F0,0x1EEE0,0x1F3D0,0x1F8C0,0x1FDB0, 0x220AC,0x231A4,0x2429C,0x254FC};
static const uint8_t frames[20] = {81,81,81,71,2,2,2,2,2,76,2,2,2,2,2,2, 121,121,121,121};
static const float slide[2] = {-45.448032f, 45.448032f};            /* よける動きの CH0 の、終わり - 始め */
/* 出現する人物の種類。kind ごと(1A3400, 1CE308)、待機の動きの候補(1A34B0, 1A34A0, 1CE318)。組2と3の最後の4個は、元コードが表の外を読んだ値 */
static const uint8_t kindN[4] = {13,1,1,1}, kindT[4][13] = {{1,2,3,4,5,6,7,8,9,10,11,13,14},{0},{12},{18}};
static const uint8_t cat[19] = {0,0,0,0,0,1,1,1,2,2,2,2,3,3,3,3,0,0,2}, catN[4] = {12,8,12,12};
static const uint8_t catM[4][12] = {{0,1,2,3,4,5,6,7,8,9,10,11},{0,1,10,11,12,13,14,15},{0,1,2,5,6,9,10,11,0,1,2,3},{0,1,2,3,5,7,8,9,12,8,12,12}};
/* 声 1A3500, 1CE390, 1CE380 */
static const uint8_t voiceC[19] = {0,0,0,0,0,1,1,1,2,2,2,2,3,3,3,3,0,0,2};

static int rnd(Peds *p) { p->rng = p->rng*0x41c64e6du + 0x3039u; return (int)(p->rng >> 16 & 0x7fff); }     /* 0x74590 */
static float d2(const PrpVec *a, const PrpVec *b) { float x = a->x - b->x, y = a->y - b->y, z = a->z - b->z; return x*x + y*y + z*z; }
static int look(Peds *p, const PrpVec *q, float tol, float *y, PrpVec *n) { p->groundCalls++; return p->ground(p->user, q, tol, y, n); }
/* 0x8A9E0: 法線から、影を寝かせる向き */
static PrpVec slopeOf(PrpVec n) {
    PrpVec s = {1.f, 0, 0}; float k, l; if (n.y > .999999f) return s;
    k = 1.f / n.y; s.x = n.x; s.z = n.z; s.y = -(n.x*n.x + n.z*n.z) * k; l = s.x*s.x + s.y*s.y + s.z*s.z; l = l > 0 ? k / sqrtf(l) : 0; s.x *= l; s.y *= l; s.z *= l; return s;
}

int pedsInit(Peds *p, const void *table, size_t len, PrpGround ground, void *user) {
    memset(p, 0, sizeof *p); if (!prp_ok(table, len) || !ground) return 0;
    p->h = (const PrpHead *)table; p->ground = ground; p->user = user; p->region = -1; p->load = -1; p->rng = 1; p->max = PED_MAX; p->full2 = 90000.f; p->drop2 = 2250000.f; pedsReset(p); return 1;
}
/* 0x73D00: 0x240C0 と 0x24840(走行の始め、RETRY、リプレイの場面の切り替え)から。乱数は出現のたびに種を入れるので、戻さなくても同じ */
void pedsReset(Peds *p) {
    int i; p->region = -1; p->load = -1; p->nvis = p->cursor = p->phase = p->voice = p->target = p->count = p->peak = 0; p->sound = 0;
    for (i = 0; i < PED_SPAWNERS; i++) p->sp[i].region = -1;
    for (i = 0; i < PED_MAX; i++) p->ped[i].type = -1;
}
/* 0x2E2E0, 0x2DC70: 車の居る地区と、そこから見える地区 */
int pedsRegionAt(const Peds *p, const PrpVec *c) {
    const PrpHead *h = p->h; const uint16_t *ix = (const uint16_t *)prp_at(h, h->oIndex); const int16_t *l; int i = (int)((c->x - h->minx)/h->sx), j = (int)((c->z - h->minz)/h->sz), n;
    i = i < 0 ? 0 : i > 9 ? 9 : i; j = j < 0 ? 0 : j > 9 ? 9 : j;
    for (l = (const int16_t *)prp_at(h, h->oList) + ix[i*10 + j]; *l != -1; l++) {      /* 0x2DD50: 四角形の内側(辺の上も) */
        const float *q = (const float *)prp_at(h, h->oQuad) + *l*8; float ax = q[6] - c->x, az = q[7] - c->z;
        for (n = 0; n < 4; n++) { float bx = q[2*n] - c->x, bz = q[2*n+1] - c->z; if (bz*ax - bx*az < 0) break; ax = bx; az = bz; }
        if (n == 4) return *l;
    }
    return -1;
}
void pedsRegion(Peds *p, const PrpVec *c) {
    const PrpHead *h = p->h; const uint16_t *ix = (const uint16_t *)prp_at(h, h->oIndex); const int16_t *l; int r = pedsRegionAt(p, c);
    if (r >= 0) p->region = r;                              /* 地区の外では前の地区のまま */
    p->nvis = 0; if (p->region < 0) return;
    for (l = (const int16_t *)prp_at(h, h->oList) + ix[100 + p->region]; *l != -1 && p->nvis < PED_VISIBLE; l++) p->vis[p->nvis++] = *l;
}
int pedsSeen(const Peds *p, int r) { int i; if (r == p->region) return 1; for (i = 0; i < p->nvis; i++) if (p->vis[i] == r) return 1; return 0; }
/* 0x73D90: 見える地区を1フレームに1つずつ、出現点の表へ読む */
void pedsLoad(Peds *p) {
    const uint16_t *first = (const uint16_t *)prp_at(p->h, p->h->oFirst); int r, i, k, n = 0;
    if (++p->load >= PED_VISIBLE || p->load >= p->nvis) { p->load = -1; r = p->region; } else r = p->vis[p->load];
    if (r < 0) return;
    for (i = 0; i < PED_SPAWNERS; i++) { if (p->sp[i].region == r) return; n += p->sp[i].region == -1; }
    if (first[r+1] - first[r] >= n) { if (first[r+1] > first[r]) p->load--; return; }
    for (i = 0, k = first[r]; k < first[r+1]; k++) {
        while (p->sp[i].region != -1) i++;
        p->sp[i].region = r; p->sp[i].rec = (const PrpSpawn *)prp_at(p->h, p->h->oSpawn) + k; p->sp[i].active = 0;
    }
}
/* 0x745E0: 出現。300 < 車までの距離 < 1500 の出現点から、1フレームに1か所 */
int pedsSpawn(Peds *p, const PedInput *in) {
    int t, k, i = 0, n, done = 0;
    for (t = 0; t < 25; t++, p->cursor = p->cursor + 1 < PED_SPAWNERS ? p->cursor + 1 : 0) {
        PedSpawner *s = &p->sp[p->cursor]; const PrpSpawn *r = s->rec; PrpVec at; float d;
        if (s->region == -1 || s->active) continue;
        if (!pedsSeen(p, s->region)) { s->region = -1; continue; }
        at.x = r->x; at.y = r->y; at.z = r->z; d = d2(&in->car, &at); if (!(d > 90000.f && d < 2250000.f)) continue;
        n = (r->density - in->aboard/2 + 2)/2; if (n <= 0 || n >= 8) continue;
        p->rng = r->seed;
        for (k = 0; k < n; k++) {
            Ped *q; float v; PrpVec g = {0, 1.f, 0}; int m;
            while (i < p->max && p->ped[i].type != -1) i++;
            if (i >= p->max) { p->overflow++; break; }
            q = &p->ped[i]; memset(q, 0, sizeof *q);
            v = (float)rnd(p) * r->spread * 3.051758e-05f + 5.f; q->pos.x = r->x + ((float)rnd(p) * 3.051758e-05f < .5f ? -v : v); q->pos.y = r->y;
            v = (float)rnd(p) * r->spread * 3.051758e-05f + 5.f; q->pos.z = r->z + ((float)rnd(p) * 3.051758e-05f < .5f ? -v : v);
            look(p, &q->pos, 15.f, &q->pos.y, &g); q->home = q->pos; q->slope = slopeOf(g); q->angle = in->heading; q->spawner = p->cursor;
            q->type = kindT[r->kind & 3][rnd(p) % kindN[r->kind & 3]]; m = cat[q->type]; q->idx = q->idle = catM[m][rnd(p) % catN[m]];
            q->frames = frames[q->idx]; q->speed = 1.f; q->dist2 = 1e6f; q->status = 4; q->shadow = 1; s->active++; done = 1;
        }
        if (k == n || done) return 1;
    }
    return 0;
}
static void drop(Peds *p, Ped *q) { p->sp[q->spawner].active--; q->type = -1; }
/* 0x74280 */
static int status(const Peds *p, Ped *q, const PedInput *in) {
    q->dist2 = d2(&in->car, &q->pos);
    if (q->dist2 < p->full2) return 1;
    if (q->dist2 > p->drop2) return 0;
    if (d2(&in->cam, &q->pos) < p->full2) return 2;
    return q->dist2 > 1210000.f ? 3 : 4;
}
/* 0x73E80: 向きと動きを1フレーム進める */
static void animate(const Peds *p, Ped *q) {
    uint32_t d = (uint32_t)(p->target - q->angle) & 0xffff; int end;
    q->angle = (q->angle - (int)(d < 0x8000 ? (float)d * -.04f : (float)(0xffff - d) * .04f)) & 0xffff;
    q->time += q->speed; end = q->time > (float)q->frames - 1.f;
    if (q->falling) q->vel.y -= .04083333f; else q->vel.y = 0;
    if (!q->set) { if (end) q->time -= (float)q->frames - 1.f; if (q->falling) q->pos.y += q->vel.y; return; }
    if (end) { float s = slide[q->idx], a = (float)q->angle * A2R; q->vel.x = s * cosf(a); q->vel.z = -s * sinf(a); }
    q->pos.x += q->vel.x; q->pos.y += q->vel.y; q->pos.z += q->vel.z;
    if (end) { q->speed = 1.f; q->set = 0; q->idx = q->idle; q->frames = frames[q->idx]; q->time = 0; q->vel.x = q->vel.z = 0; }
}
/* 使っている枠の終わり。空きの一番前へ置くので、番号は一度に居た数より小さい。peak は前のフレームの終わりまでの値で、そのあと増えるのは7人まで */
static int pedEnd(const Peds *p) { return p->peak + 8 < PED_MAX ? p->peak + 8 : PED_MAX; }
/* 0x749F0 */
void pedsStep(Peds *p, const PedInput *in) {
    float v = fabsf(in->speed) * 30.f, base = in->speed < 0 ? 6400.f : 900.f, factor = fabsf((float)in->rRoll) / 384.f; int i, d, end = pedEnd(p);
    pedsRegion(p, &in->car); p->sound = 0; if (p->region < 0) return;
    if (!pedsSpawn(p, in)) pedsLoad(p);
    if (factor < 1.f) factor = 1.f;
    for (i = p->phase & 3; i < end; i += 4) {           /* 1人につき4フレームに1回 */
        Ped *q = &p->ped[i]; PrpVec g, n = {0, 1.f, 0}; float y = 0; int a;
        if (q->type == -1) continue;
        q->status = (uint8_t)status(p, q, in);
        if (q->status == 3) q->pos = q->home;
        else {                                              /* 0x744A0: 車の進む向きと、車から見た人の向き */
            float x = q->pos.x - in->car.x, h = q->pos.y - in->car.y, z = q->pos.z - in->car.z, l = x*x + h*h + z*z, c; l = l > 0 ? 1.f / sqrtf(l) : 0; x *= l; z *= l;
            c = sinf((float)(in->heading & 0xffff) * A2R) * x + cosf((float)(in->heading & 0xffff) * A2R) * z;
            if (c*c*c * (v*v) * .5f + base > factor * q->dist2 && h*h < 400.f && !q->set) {     /* よける */
                float yaw = (float)(in->yaw & 0xffff) * A2R; int right = cosf(yaw)*x - sinf(yaw)*z > 0;     /* 0x743B0 */
                if (c > .93f && in->rYaw > 0x300) right = !(in->speed > 0);
                else if (c > .93f && in->rYaw < -0x300) right = in->speed > 0;
                q->set = 1; q->idx = (uint8_t)right; q->frames = frames[16 + right]; q->time = 10.f; q->speed = 2.f;
                if (!p->voice || rnd(p) & 1) {
                    int k = voiceC[q->type]; p->sound = k < 2 ? 0x1030046u + (uint32_t)(rnd(p) % 6) : 0x103004Cu + (uint32_t)(rnd(p) % 5); p->soundPos = q->pos; p->voice = 40;
                }
            }
        }
        g.x = q->pos.x + 2.f*q->vel.x; g.y = q->pos.y - .1225f; g.z = q->pos.z + 2.f*q->vel.z; a = look(p, &g, 15.f, &y, &n);
        if (a == -1 || a == 2 || a == 6) { drop(p, q); continue; }
        if (q->pos.y <= y) { q->pos.y = y; q->vel.y = 0; q->falling = 0; } else { q->falling = 1; if (q->vel.y > -.1633333f) q->vel.y = -.1633333f; }
        q->shadow = a == 1 || a == 3 || a == 8 || a == 9 || a == 10; if (q->shadow) q->slope = slopeOf(n);
    }
    if (p->voice > 0) p->voice--;
    d = (in->heading - in->yaw) & 0xffff;                   /* 皆が向く先: 車体の向きと進む向きの中間 */
    p->target = (d < 0x8000 ? (int)((float)d * .5f + (float)in->yaw) : (int)((float)(0xffff - d) * .5f + (float)in->heading)) & 0xffff;
    p->count = 0;
    for (i = 0; i < end; i++) if (p->ped[i].type != -1) {
        animate(p, &p->ped[i]); if (p->ped[i].status == 0) { drop(p, &p->ped[i]); continue; }
        p->count++;
    }
    if (p->count > p->peak) p->peak = p->count;
    p->phase++;
}
static void turn(float m[4][3], float s, float c, const PrpVec *t) {
    m[0][0] = c; m[0][1] = 0; m[0][2] = -s; m[1][0] = 0; m[1][1] = 1.f; m[1][2] = 0; m[2][0] = s; m[2][1] = 0; m[2][2] = c; m[3][0] = t->x; m[3][1] = t->y; m[3][2] = t->z;
}
int pedsVisible(const Peds *p, const PedInput *in, PedDraw *out, int max) {
    const uint16_t *bill = (const uint16_t *)prp_at(p->h, p->h->oBill); int i, n = 0, end = pedEnd(p);
    for (i = 0; i < end && n < max; i++) {
        const Ped *q = &p->ped[i]; PedDraw *o = &out[n]; float x, z, l;
        if (q->type == -1) continue;
        o->type = q->type; o->motion = pedMotion[(q->set ? 16 : 0) + q->idx]; o->time = q->time; o->slope = q->slope;
        if (q->status == 1 || q->status == 2) {             /* 0x74140 */
            float a = (float)q->angle * A2R; turn(o->m, sinf(a), cosf(a), &q->pos); o->flags = q->shadow ? PED_FULL_SHADOW : 0; o->chunk = bill[15]; n++; continue;
        }
        x = q->pos.x - in->cam.x; z = q->pos.z - in->cam.z; l = x*x + z*z; if (!(l > 0) || !((x*in->camFwdX + z*in->camFwdZ) > .2f * sqrtf(l))) continue;
        turn(o->m, -in->camFwdX, -in->camFwdZ, &q->pos); o->flags = PED_BILLBOARD; o->chunk = q->type < 15 ? bill[q->type] : PRP_NOCHUNK; n++;
    }
    return n;
}
/* 0x1B4478: 2人の場所、0x1B4538: コートの中心(半径 150)、高さは全部 932 */
static const int16_t pairAt[PAIRS][4] = {{-8602,1076,-8552,1299},{-8388,1135,-8427,1239},{-8262,1072,-8238,1295},{-8067,1092,-8101,1302},{-8596,1481,-8548,1638},{-8385,1455,-8439,1668},{-8270,1453,-8229,1640},{-8114,1477,-8054,1650}};
static const int16_t pairMid[PAIRS][2] = {{-8570,1190},{-8410,1190},{-8250,1190},{-8090,1190},{-8570,1560},{-8410,1560},{-8250,1560},{-8090,1560}};
static const uint32_t pairM[4][2] = {{0x20948,0x202A0},{0x2152C,0x202A0},{0x202A0,0x2152C},{0x202A0,0x20948}};     /* 0x1F8D34 */
static void pairSet(PedPair *q, int i) { q->t = 30 * (i & 1); q->phase = i / 2 & 3; q->motion[0] = pairM[q->phase][0]; q->motion[1] = pairM[q->phase][1]; }     /* 0x8A530 */
void pairsInit(PedPair p[PAIRS]) { int i; for (i = 0; i < PAIRS; i++) pairSet(&p[i], i); }
void pairsStep(PedPair p[PAIRS], const PrpVec *c, const PrpVec *v, int (*seen)(const float *, float)) {      /* 0x8A640 */
    int i;
    for (i = 0; i < PAIRS; i++) {
        PedPair *q = &p[i]; const int16_t *a = pairAt[i]; float x = (float)pairMid[i][0], z = (float)pairMid[i][1];
        if (q->phase == -1) { if (++q->t > 60) q->phase = -2; continue; }
        if (q->phase < 0) { float m[3] = {x, 932.f, z}; if (!seen(m, 1.f)) pairSet(q, i); continue; }
        if (++q->t == 60) { q->t = 0; q->phase = (q->phase + 1) & 3; q->motion[0] = pairM[q->phase][0]; q->motion[1] = pairM[q->phase][1]; }
        x = c->x + 30.f*v->x - x; z = c->z + 30.f*v->z - z; if (!(x*x + z*z < 22500.f)) continue;
        q->motion[0] = c->x - (float)a[0] > 0 ? 0x254FC : 0x2429C; q->motion[1] = c->x - (float)a[2] < 0 ? 0x254FC : 0x2429C;     /* 0x1B45B8 */
        q->t = 0; q->phase = -1;
    }
}
int pairsVisible(const PedPair p[PAIRS], const PrpVec *cam, float far, PedDraw *o, int max) {
    int i, k, n = 0;
    for (i = 0; i < 2*PAIRS && n < max; i++) {
        PrpVec t; float x, z; if (p[i/2].phase < -1) continue;
        k = i & 1; t.x = (float)pairAt[i/2][2*k]; t.y = 932.f; t.z = (float)pairAt[i/2][2*k + 1]; x = t.x - cam->x; z = t.z - cam->z; if (x*x + z*z > far*far) continue;
        memset(&o[n], 0, sizeof o[n]); turn(o[n].m, 0, k ? 1.f : -1.f, &t); o[n].type = 15 + (k ? 0 : i/2 & 1); o[n].motion = p[i/2].motion[k]; o[n].time = (float)p[i/2].t; o[n].chunk = PRP_NOCHUNK; o[n].flags = (uint8_t)(i << 2); n++;
    }
    return n;
}
void pedShadow(const PedDraw *d, float hx, float hz, float m[4][3]) {       /* 0x741DC..0x74262 */
    float k = 1.f / sqrtf(d->slope.x*d->slope.x + d->slope.z*d->slope.z); int i;
    m[0][0] = d->slope.x; m[0][1] = d->slope.y; m[0][2] = d->slope.z; m[1][0] = 0; m[1][1] = 1.f; m[1][2] = 0; m[2][0] = -k*d->slope.z; m[2][1] = 0; m[2][2] = k*d->slope.x;
    for (i = 0; i < 3; i++) m[3][i] = d->m[3][i] + hx*d->m[0][i] + hz*d->m[2][i];
    m[3][1] += .2f;
}
